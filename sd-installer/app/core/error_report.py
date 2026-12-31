"""Automatic error reporting client (desktop side).

Collects the error + recent logs, computer/Windows information, camera
information and context, redacts secrets/user names, writes a local pending
queue and uploads asynchronously to the merged LUT-repo backend:

    POST {runtime.ERROR_REPORT_URL}/api/v1/error-reports

Upload failures never block or break the application. Reports are retried on
the next launch while kept in %LOCALAPPDATA%/A7R3SDTool/error_reports/pending.
"""
from __future__ import annotations

import hashlib
import json
import locale
import logging
import os
import platform
import re
import shutil
import socket
import sys
import threading
import time
import traceback
import urllib.error
import urllib.request
import uuid
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from . import runtime

log = logging.getLogger("a7r3sd.error_report")

MAX_LOGS_CHARS = 65536
MAX_TRACEBACK_CHARS = 16384
MAX_ERROR_MESSAGE = 2000
MAX_CONTEXT_BYTES = 32 * 1024
MAX_MACHINE_BYTES = 8 * 1024
MAX_CAMERA_BYTES = 4 * 1024
MAX_BODY_BYTES = 512 * 1024
MAX_PENDING_FILES = 20
PENDING_MAX_AGE_SEC = 7 * 24 * 3600
DEDUPE_WINDOW_SEC = 600
MAX_REPORTS_PER_RUN = 10

PROCESS_START = time.monotonic()
_SESSION_ID = str(uuid.uuid4())
_enabled = True
_FLUSH_LOCK = threading.Lock()
_FLUSHING = False
_RECENT_FINGERPRINTS: dict[str, float] = {}
_REPORT_COUNT = 0
_HOOKS_INSTALLED = False
_CAMERA_INFO: dict[str, Any] = {
    "connected": False,
    "model": "",
    "firmware": "",
    "build": "",
    "serial": "",
    "usb_pid": "",
    "usb_mode": "",
    "driver": "",
}


class ReportTemporaryError(RuntimeError):
    """Server unavailable / network error; keep the report in the queue."""


class ReportRetryLater(ReportTemporaryError):
    def __init__(self, retry_after: int = 60):
        super().__init__(f"rate limited; retry after {retry_after}s")
        self.retry_after = retry_after


class ReportPermanentError(RuntimeError):
    """4xx rejection other than 429; do not retry the same report."""


def set_enabled(enabled: bool) -> None:
    global _enabled
    _enabled = bool(enabled)


def is_enabled() -> bool:
    if not _enabled:
        return False
    if os.environ.get("A7R3_SD_DISABLE_ERROR_REPORT", "").strip().lower() in ("1", "true", "yes", "on"):
        return False
    if runtime.test_mode_enabled():
        return False
    return bool(str(getattr(runtime, "ERROR_REPORT_URL", "")).strip()
                and str(getattr(runtime, "ERROR_REPORT_INGEST_KEY", "")).strip())


def now_iso() -> str:
    return datetime.now().astimezone().isoformat(timespec="seconds")


def error_report_dir() -> Path:
    return runtime.data_dir() / "error_reports"


def pending_dir() -> Path:
    return error_report_dir() / "pending"


def _write_bytes_atomic(path: Path, data: bytes) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    tmp = path.with_name(f".{path.name}.tmp-{os.getpid()}-{threading.get_ident()}")
    with tmp.open("wb") as fh:
        fh.write(data)
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, path)


def install_id() -> str:
    path = error_report_dir() / "install_id.txt"
    try:
        value = path.read_text(encoding="utf-8").strip()
        uuid.UUID(value)
        return value
    except Exception:
        value = str(uuid.uuid4())
        try:
            _write_bytes_atomic(path, (value + "\n").encode("utf-8"))
        except Exception:
            pass
        return value


# --------------------------------------------------------------------- redaction
_USER_DIR_RE = [
    (re.compile(r"(?i)([A-Za-z]:\\Users\\)[^\\\s\"'<>|]+"), r"\1<USER>"),
    (re.compile(r"(?i)(/home/)[^/\s\"'<>]+"), r"\1<USER>"),
    (re.compile(r"(?i)(/Users/)[^/\s\"'<>]+"), r"\1<USER>"),
]
_SECRET_PATTERNS = [
    (re.compile(r"(?i)(sharecode=)[^&\s\"'<>]+"), r"\1***"),
    (re.compile(r"(?i)\b(er_live_)[A-Za-z0-9_\-]+"), r"\1***"),
    (re.compile(r"(?i)\b((?:password|passwd|pwd|token|access_token|refresh_token|api_key|apikey|secret|authorization|x-app-key)\s*[:=]\s*)[^\s,;\"']+"), r"\1***"),
    (re.compile(r'(?i)("(?:password|passwd|token|access_token|api_key|apikey|secret|authorization|x-app-key|sharecode)"\s*:\s*")[^"]*(")'), r"\1***\2"),
]


def redact_text(text: Any) -> str:
    s = str(text if text is not None else "")
    for env_name in ("LOCALAPPDATA", "APPDATA", "USERPROFILE"):
        val = os.environ.get(env_name)
        if val:
            s = re.sub(re.escape(val), f"%{env_name}%", s, flags=re.IGNORECASE)
    for rx, repl in _USER_DIR_RE:
        s = rx.sub(repl, s)
    for rx, repl in _SECRET_PATTERNS:
        s = rx.sub(repl, s)
    return s


_SENSITIVE_KEYS = ("password", "passwd", "token", "secret", "api_key", "apikey", "authorization", "sharecode")


def redact_obj(value: Any, depth: int = 0) -> Any:
    if depth > 6:
        return None
    if isinstance(value, dict):
        out: dict[str, Any] = {}
        for i, (k, v) in enumerate(value.items()):
            if i >= 80:
                break
            key = str(k)
            if any(s in key.lower() for s in _SENSITIVE_KEYS):
                out[key] = "***"
            else:
                out[key] = redact_obj(v, depth + 1)
        return out
    if isinstance(value, (list, tuple)):
        return [redact_obj(v, depth + 1) for v in list(value)[:80]]
    if isinstance(value, str):
        return redact_text(value)[:4000]
    if isinstance(value, (int, float, bool)) or value is None:
        return value
    return redact_text(value)[:4000]


def _tail_lines(text: str, max_lines: int = 200) -> list[str]:
    if not text:
        return []
    lines = text.splitlines()
    return lines[-max_lines:]


def tail_text(text: Any, max_lines: int = 200) -> str:
    return "\n".join(_tail_lines(redact_text(text), max_lines))


# --------------------------------------------------------------------- machine
def _reg_value(root, subkey: str, value_name: str) -> str:
    try:
        import winreg
        with winreg.OpenKey(root, subkey) as key:
            return str(winreg.QueryValueEx(key, value_name)[0])
    except Exception:
        return ""


def collect_machine_info() -> dict[str, Any]:
    os_name = platform.system() or "unknown"
    os_version = platform.version() or "unknown"
    os_build = ""
    os_edition = ""
    manufacturer = ""
    model = ""
    cpu = ""
    total_ram_mb = 0
    screen = "unknown"
    admin = False
    try:
        if os.name == "nt":
            ver = sys.getwindowsversion()
            if ver.major == 10 and ver.build >= 22000:
                os_name = "Windows 11"
            elif ver.major == 10:
                os_name = "Windows 10"
            else:
                os_name = f"Windows {ver.major}.{ver.minor}"
            os_version = f"{ver.major}.{ver.minor}.{ver.build}"
            import winreg
            cv = r"SOFTWARE\Microsoft\Windows NT\CurrentVersion"
            os_edition = _reg_value(winreg.HKEY_LOCAL_MACHINE, cv, "ProductName") or _reg_value(
                winreg.HKEY_LOCAL_MACHINE, cv, "EditionID")
            ubr = _reg_value(winreg.HKEY_LOCAL_MACHINE, cv, "UBR")
            os_build = f"{ver.build}.{ubr}" if ubr else str(ver.build)
            bios = r"HARDWARE\DESCRIPTION\System\BIOS"
            manufacturer = _reg_value(winreg.HKEY_LOCAL_MACHINE, bios, "SystemManufacturer")
            model = _reg_value(winreg.HKEY_LOCAL_MACHINE, bios, "SystemProductName")
            cpu = _reg_value(winreg.HKEY_LOCAL_MACHINE,
                             r"HARDWARE\DESCRIPTION\System\CentralProcessor\0", "ProcessorNameString").strip()
            try:
                import ctypes
                from ctypes import wintypes

                class MEMORYSTATUSEX(ctypes.Structure):
                    _fields_ = [
                        ("dwLength", wintypes.DWORD), ("dwMemoryLoad", wintypes.DWORD),
                        ("ullTotalPhys", ctypes.c_ulonglong), ("ullAvailPhys", ctypes.c_ulonglong),
                        ("ullTotalPageFile", ctypes.c_ulonglong), ("ullAvailPageFile", ctypes.c_ulonglong),
                        ("ullTotalVirtual", ctypes.c_ulonglong), ("ullAvailVirtual", ctypes.c_ulonglong),
                        ("ullAvailExtendedVirtual", ctypes.c_ulonglong),
                    ]
                mem = MEMORYSTATUSEX()
                mem.dwLength = ctypes.sizeof(MEMORYSTATUSEX)
                if ctypes.windll.kernel32.GlobalMemoryStatusEx(ctypes.byref(mem)):
                    total_ram_mb = int(mem.ullTotalPhys // (1024 * 1024))
                w = ctypes.windll.user32.GetSystemMetrics(0)
                h = ctypes.windll.user32.GetSystemMetrics(1)
                if w and h:
                    screen = f"{w}x{h}"
                admin = bool(ctypes.windll.shell32.IsUserAnAdmin())
            except Exception:
                pass
        elif sys.platform == "darwin":
            os_name = "macOS"
    except Exception:
        pass
    arch = platform.machine() or os.environ.get("PROCESSOR_ARCHITECTURE") or "unknown"
    try:
        locale_name = locale.getlocale()[0] or ""
    except Exception:
        locale_name = ""
    if not locale_name:
        try:
            from PySide6.QtCore import QLocale
            locale_name = QLocale.system().name().replace("_", "-")
        except Exception:
            locale_name = "unknown"
    try:
        tz_name = datetime.now().astimezone().tzname() or time.tzname[0] or "unknown"
    except Exception:
        tz_name = "unknown"
    sys_drive = os.environ.get("SystemDrive", "C:") + os.sep
    try:
        drive_free_mb = int(shutil.disk_usage(sys_drive).free // (1024 * 1024))
    except Exception:
        drive_free_mb = 0
    result = {
        "os_name": os_name[:64],
        "os_version": os_version[:64],
        "os_build": str(os_build)[:64],
        "os_edition": str(os_edition)[:64],
        "architecture": str(arch)[:16],
        "hostname": str(socket.gethostname() or platform.node() or "unknown")[:128],
        "manufacturer": str(manufacturer or "unknown")[:128],
        "model": str(model or "unknown")[:128],
        "cpu": str(cpu or "unknown")[:160],
        "cpu_cores": int(os.cpu_count() or 0),
        "total_ram_mb": int(total_ram_mb),
        "system_drive_free_mb": int(drive_free_mb),
        "screen": screen[:32],
        "locale": str(locale_name).replace("_", "-")[:32],
        "timezone": str(tz_name)[:32],
        "admin": bool(admin),
    }
    return result


# --------------------------------------------------------------------- camera
def reset_camera_info() -> None:
    _CAMERA_INFO.update({"connected": False, "model": "", "firmware": "", "build": "",
                         "serial": "", "usb_pid": "", "usb_mode": "", "driver": ""})


def update_camera_info(line: Any) -> None:
    s = str(line or "")
    if not s:
        return
    try:
        m = re.search(r"\b(ILCE-[A-Z0-9]+)\b", s, re.IGNORECASE)
        if m:
            _CAMERA_INFO["model"] = m.group(1).upper()[:64]
            _CAMERA_INFO["connected"] = True
        m = re.search(r"\(build\s+([0-9A-Za-z_.\-]+)\)", s)
        if m:
            _CAMERA_INFO["build"] = m.group(1)[:128]
            if m.group(1).startswith("37113"):
                _CAMERA_INFO["firmware"] = "v3.10"
        m = re.search(r"(?:固件|firmware)\s*[:：=]?\s*(v?\d+\.\d+)", s, re.IGNORECASE)
        if m:
            fw = m.group(1)
            _CAMERA_INFO["firmware"] = (fw if fw.lower().startswith("v") else "v" + fw)[:64]
        m = re.search(r"0x054[cC]:0x([0-9A-Fa-f]{4})", s)
        if not m:
            m = re.search(r"\bPID\s*[=:]\s*0x([0-9A-Fa-f]{4})\b", s)
        if m:
            pid = m.group(1).upper()
            _CAMERA_INFO["usb_pid"] = pid
            _CAMERA_INFO["usb_mode"] = "service" if pid in ("0336", "02A9") else ("msc" if pid == "0BFF" else "unknown")
        low = s.lower()
        if "libusb-win32" in low or "libusb0" in low:
            _CAMERA_INFO["driver"] = "libusb0"
        elif "usbstor" in low or "原生存储驱动" in s or "原生 usbstor" in low:
            _CAMERA_INFO["driver"] = "USBSTOR"
        m = re.search(r"(?:serial|序列号)\s*[:：#=]?\s*([A-Za-z0-9\-]{4,64})", s, re.IGNORECASE)
        if m:
            _CAMERA_INFO["serial"] = m.group(1)[:64]
    except Exception:
        pass


def update_camera_info_from_lines(lines: Any) -> None:
    try:
        for line in list(lines)[-120:]:
            update_camera_info(line)
    except Exception:
        pass


def collect_camera_info() -> dict[str, Any]:
    values = dict(_CAMERA_INFO)
    values["connected"] = bool(values.get("connected"))
    for k, maxlen in (("model", 64), ("firmware", 64), ("build", 128), ("serial", 64),
                      ("usb_pid", 16), ("usb_mode", 16), ("driver", 64)):
        values[k] = str(values.get(k) or "")[:maxlen]
    return values


# --------------------------------------------------------------------- logs/report
def _read_app_log_tail(max_lines: int = 200) -> list[str]:
    try:
        path = runtime.log_dir() / "app.log"
        if not path.is_file():
            return []
        size = path.stat().st_size
        with path.open("rb") as fh:
            if size > 192 * 1024:
                fh.seek(size - 192 * 1024)
            data = fh.read()
        return _tail_lines(data.decode("utf-8", errors="replace"), max_lines)
    except Exception:
        return []


def _collect_logs(extra_log: str = "") -> tuple[dict[str, Any], bool]:
    parts: list[str] = []
    app_lines = _read_app_log_tail(200)
    if app_lines:
        parts.append("=== app.log (tail) ===\n" + "\n".join(app_lines))
    extra_lines = _tail_lines(str(extra_log or ""), 200)
    if extra_lines:
        parts.append("=== operation log (tail) ===\n" + "\n".join(extra_lines))
    text = redact_text("\n".join(parts))
    truncated = False
    if len(text) > MAX_LOGS_CHARS:
        text = text[-MAX_LOGS_CHARS:]
        truncated = True
    return {"source": "app.log + operation log", "truncated": truncated,
            "line_count": len(text.splitlines()), "text": text}, truncated


def _fit_json_obj(obj: dict[str, Any], limit: int) -> dict[str, Any]:
    obj = dict(obj)
    while obj:
        raw = json.dumps(obj, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
        if len(raw) <= limit:
            break
        largest = max(obj, key=lambda k: len(json.dumps(obj[k], ensure_ascii=False)))
        # Shorten large strings first, then drop the key.
        val = obj[largest]
        if isinstance(val, str) and len(val) > 256:
            obj[largest] = val[: max(256, len(val) // 2)]
        elif isinstance(val, dict) and val:
            obj[largest] = {}
        elif isinstance(val, list) and val:
            obj[largest] = val[: max(1, len(val) // 2)]
        else:
            obj.pop(largest, None)
    return obj


def _fingerprint(kind: str, component: str, error_type: str, message: str, stage: str) -> str:
    norm = re.sub(r"0x[0-9a-fA-F]+|\d+", "#", (message or "")[:500])
    basis = "|".join([kind, component, error_type, norm, stage])
    return "sha256:" + hashlib.sha256(basis.encode("utf-8")).hexdigest()[:48]


def build_report(
    *, kind: str, message: str, component: str = "unknown", severity: str = "error",
    stage: str = "", code: str = "", exc_type: str = "", traceback_text: str = "",
    user_facing_title: str = "", extra_log: str = "", context: dict[str, Any] | None = None,
) -> dict[str, Any]:
    kind = (str(kind or "other_error").strip() or "other_error")[:64]
    component = (str(component or "unknown").strip() or "unknown")[:64]
    if severity not in ("fatal", "error", "warning"):
        severity = "error"
    raw_message = str(message if message is not None else "")
    if not raw_message.strip():
        raw_message = "unknown error"
    message_s = redact_text(raw_message)[:MAX_ERROR_MESSAGE]
    tb_s = redact_text(traceback_text or "")[:MAX_TRACEBACK_CHARS]
    title_s = redact_text(user_facing_title or raw_message)[:500]
    kind_tail = f"{kind}.{stage}" if stage else kind
    logs, _ = _collect_logs(extra_log)
    machine = _fit_json_obj(collect_machine_info(), MAX_MACHINE_BYTES)
    camera = collect_camera_info()
    ctx = redact_obj(context or {})
    if not isinstance(ctx, dict):
        ctx = {}
    ctx = _fit_json_obj(ctx, MAX_CONTEXT_BYTES)
    try:
        from PySide6 import __version__ as qt_version  # type: ignore
    except Exception:
        qt_version = ""
    app = {
        "name": "A7R3-SD-Installer",
        "version": str(runtime.APP_VERSION),
        "channel": "release" if runtime.is_frozen() else "dev",
        "install_id": install_id(),
        "session_id": _SESSION_ID,
        "uptime_sec": int(max(0, time.monotonic() - PROCESS_START)),
        "frozen": bool(runtime.is_frozen()),
        "python": platform.python_version()[:32],
        "qt": str(qt_version)[:32],
    }
    report = {
        "schema_version": 1,
        "report_id": str(uuid.uuid4()),
        "created_at": now_iso(),
        "app": app,
        "machine": machine,
        "camera": camera,
        "error": {
            "kind": kind, "severity": severity, "component": component,
            "stage": str(stage or "")[:64], "code": str(code or "")[:64],
            "type": str(exc_type or "")[:128], "message": message_s,
            "user_facing_title": title_s, "traceback": tb_s,
            "fingerprint": _fingerprint(kind, component, str(exc_type or ""), raw_message, str(stage or "")),
        },
        "context": ctx,
        "logs": logs,
    }
    # Hard body-size guard (logs dominate; shrink from the beginning).
    while len(json.dumps(report, ensure_ascii=False, separators=(",", ":")).encode("utf-8")) > MAX_BODY_BYTES:
        text = report["logs"]["text"]
        if len(text) <= 1024:
            break
        report["logs"]["text"] = text[len(text) // 8:]
        report["logs"]["truncated"] = True
        report["logs"]["line_count"] = len(report["logs"]["text"].splitlines())
    return report


# --------------------------------------------------------------------- queue/upload
def _prune_pending() -> None:
    pdir = pending_dir()
    if not pdir.is_dir():
        return
    now = time.time()
    files = sorted(pdir.glob("*.json"), key=lambda p: p.stat().st_mtime, reverse=True)
    fresh: list[Path] = []
    for p in files:
        try:
            if now - p.stat().st_mtime > PENDING_MAX_AGE_SEC:
                p.unlink(missing_ok=True)
            else:
                fresh.append(p)
        except Exception:
            continue
    for old in fresh[MAX_PENDING_FILES:]:
        try:
            old.unlink(missing_ok=True)
        except Exception:
            pass


def enqueue_report(report: dict[str, Any]) -> Path:
    _prune_pending()
    pdir = pending_dir()
    pdir.mkdir(parents=True, exist_ok=True)
    rid = re.sub(r"[^A-Za-z0-9._-]", "_", str(report.get("report_id") or uuid.uuid4()))
    path = pdir / f"{rid}.json"
    _write_bytes_atomic(path, (json.dumps(report, ensure_ascii=False, separators=(",", ":")) + "\n").encode("utf-8"))
    return path


def report_url() -> str:
    base = str(getattr(runtime, "ERROR_REPORT_URL", "") or "").strip()
    if not base:
        return ""
    # WorkBuddy gateway base may contain ?sharecode=...&x=...:
    if "?" in base:
        return base + "/api/v1/error-reports"
    return base.rstrip("/") + "/api/v1/error-reports"


def _post_report(report: dict[str, Any]) -> dict[str, Any]:
    url = report_url()
    key = str(getattr(runtime, "ERROR_REPORT_INGEST_KEY", "") or "").strip()
    if not url or not key:
        raise ReportPermanentError("error report endpoint/key is not configured")
    body = json.dumps(report, ensure_ascii=False, separators=(",", ":")).encode("utf-8")
    machine = report.get("machine") or {}
    headers = {
        "Content-Type": "application/json; charset=utf-8",
        "X-App-Key": key,
        "User-Agent": f"A7R3-SD-Installer/{runtime.APP_VERSION} ({machine.get('os_name', 'Windows')})",
        "Accept": "application/json",
    }
    req = urllib.request.Request(url, data=body, method="POST", headers=headers)
    try:
        with urllib.request.urlopen(req, timeout=12) as resp:
            status = int(resp.status)
            raw = resp.read(65536)
    except urllib.error.HTTPError as exc:
        status = int(exc.code)
        raw = b""
        try:
            raw = exc.read(4096)
        except Exception:
            pass
        if status == 429:
            try:
                retry = int(str(exc.headers.get("Retry-After") or "60").strip())
            except Exception:
                retry = 60
            raise ReportRetryLater(max(1, retry)) from exc
        if status >= 500:
            raise ReportTemporaryError(f"server error HTTP {status}") from exc
        detail = raw.decode("utf-8", errors="replace")[:300]
        raise ReportPermanentError(f"HTTP {status}: {detail}") from exc
    except (urllib.error.URLError, TimeoutError, OSError) as exc:
        raise ReportTemporaryError(f"network error: {exc}") from exc
    try:
        parsed = json.loads(raw.decode("utf-8")) if raw else {}
    except Exception:
        parsed = {}
    if 200 <= status < 300 and (not isinstance(parsed, dict) or parsed.get("ok") is not False):
        return parsed if isinstance(parsed, dict) else {"ok": True}
    raise ReportTemporaryError(f"unexpected response HTTP {status}")


def flush_pending(client: Callable[[dict[str, Any]], Any] | None = None,
                  *, max_items: int = 10) -> dict[str, int]:
    """Try uploading queued reports. Never raises for per-report failures."""
    stats = {"sent": 0, "kept": 0, "dropped": 0}
    pdir = pending_dir()
    if not pdir.is_dir():
        return stats
    _prune_pending()
    sender = client or _post_report
    files = sorted(pdir.glob("*.json"), key=lambda p: p.stat().st_mtime)
    for path in files[:max_items]:
        try:
            report = json.loads(path.read_text(encoding="utf-8"))
        except Exception:
            try:
                path.unlink(missing_ok=True)
            except Exception:
                pass
            stats["dropped"] += 1
            continue
        try:
            sender(report)
            try:
                path.unlink(missing_ok=True)
            except Exception:
                pass
            stats["sent"] += 1
        except ReportPermanentError as exc:
            log.warning("error report rejected permanently; dropping queued file: %s", exc)
            try:
                path.unlink(missing_ok=True)
            except Exception:
                pass
            stats["dropped"] += 1
        except ReportRetryLater as exc:
            log.info("error report rate limited; will retry later (%ss)", exc.retry_after)
            stats["kept"] += 1
            break
        except Exception as exc:
            log.info("error report upload failed (kept in queue): %s", exc)
            stats["kept"] += 1
            break
    stats["kept"] += max(0, len(files) - max_items)
    return stats


def _flush_worker() -> None:
    global _FLUSHING
    try:
        if is_enabled():
            flush_pending()
    except Exception:
        log.debug("error report flush failed", exc_info=True)
    finally:
        _FLUSHING = False


def flush_pending_async() -> None:
    global _FLUSHING
    if not is_enabled():
        return
    if not pending_dir().is_dir():
        return
    with _FLUSH_LOCK:
        if _FLUSHING:
            return
        _FLUSHING = True
    threading.Thread(target=_flush_worker, name="error-report-flush", daemon=True).start()


def report_error(
    kind: str, message: str, *, component: str = "unknown", severity: str = "error",
    stage: str = "", code: str = "", exc_type: str = "", traceback_text: str = "",
    user_facing_title: str = "", extra_log: str = "", context: dict[str, Any] | None = None,
    background: bool = True, client: Callable[[dict[str, Any]], Any] | None = None,
) -> str | None:
    """Build, queue and (by default asynchronously) upload one error report.

    De-duplicates identical fingerprints for 10 minutes and caps reports per
    process; never raises to the caller.
    """
    global _REPORT_COUNT
    try:
        if not is_enabled():
            return None
        fingerprint = _fingerprint(kind, component, exc_type, message, stage)
        now = time.monotonic()
        last = _RECENT_FINGERPRINTS.get(fingerprint)
        if last is not None and now - last < DEDUPE_WINDOW_SEC:
            return None
        if _REPORT_COUNT >= MAX_REPORTS_PER_RUN:
            return None
        report = build_report(
            kind=kind, message=message, component=component, severity=severity,
            stage=stage, code=code, exc_type=exc_type, traceback_text=traceback_text,
            user_facing_title=user_facing_title, extra_log=extra_log, context=context,
        )
        enqueue_report(report)
        _RECENT_FINGERPRINTS[fingerprint] = now
        _REPORT_COUNT += 1
        if background:
            flush_pending_async()
        else:
            flush_pending(client)
        return str(report["report_id"])
    except Exception:
        log.warning("failed to prepare error report", exc_info=True)
        return None


def install_exception_hooks() -> None:
    """Install sys/threading exception hooks (idempotent)."""
    global _HOOKS_INSTALLED
    if _HOOKS_INSTALLED:
        return
    _HOOKS_INSTALLED = True
    original_sys_hook = sys.excepthook

    def _sys_hook(exc_type, exc_value, exc_tb):
        try:
            if not issubclass(exc_type, KeyboardInterrupt):
                text = "".join(traceback.format_exception(exc_type, exc_value, exc_tb))
                in_main = threading.current_thread() is threading.main_thread()
                report_error(
                    "unhandled_exception", f"{exc_type.__name__}: {exc_value}",
                    component="gui" if in_main else "background_thread", severity="fatal",
                    stage="uncaught_exception", exc_type=exc_type.__name__,
                    traceback_text=text, user_facing_title="未捕获异常", extra_log=text,
                )
        except Exception:
            pass
        try:
            original_sys_hook(exc_type, exc_value, exc_tb)
        except Exception:
            pass

    def _thread_hook(args):
        try:
            text = "".join(traceback.format_exception(args.exc_type, args.exc_value, args.exc_traceback))
            report_error(
                "unhandled_exception", f"{args.exc_type.__name__}: {args.exc_value}",
                component="background_thread", severity="fatal", stage="uncaught_exception",
                exc_type=args.exc_type.__name__, traceback_text=text,
                user_facing_title="后台线程未捕获异常", extra_log=text,
            )
        except Exception:
            pass
        original = getattr(threading, "__excepthook__", None)
        if original is not None:
            try:
                original(args)
            except Exception:
                pass

    sys.excepthook = _sys_hook
    try:
        threading.excepthook = _thread_hook
    except Exception:
        pass
