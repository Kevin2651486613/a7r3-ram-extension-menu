"""Optional automatic updater for the logical upstream repository overlay.

The app never writes into the PyInstaller bundle. Instead it keeps a private
copy of the upstream worker root + SD payload in
``%LOCALAPPDATA%/A7R3SDTool/upstream``. At startup (or from the UI) it can
check GitHub `main`, download allow-listed upstream files, verify their Git
blob SHA before staging, rebuild the SD payload manifest, and atomically swap
the overlay. Everything is local; the camera and SD card are never touched by
this module.

Rollback for an update failure is handled inside this module. Auto-updating
is intentionally limited to a conservative allow-list and mirrors the policy
of the official desktop updater, with the addition of camera_dump helpers
needed by the persistent-entry tool.
"""
from __future__ import annotations

import copy
import hashlib
import json
import os
import shutil
import struct
import time
import urllib.error
import urllib.parse
import urllib.request
from datetime import datetime
from pathlib import Path
from typing import Any, Callable

from . import runtime
from .driver_patch import (
    patch_installer_session_wrapper,
    patch_installer_tmpfs_guard,
    patch_nf10_backup_tmpfs,
    patch_preload_write_ram_retry,
    patch_preload_write_tmpfs,
    patch_sidecar_failure_patterns,
    patch_terminal_shell_resync,
    patch_win_usb_driver,
)
from .sd_manager import ALLOWED_LUT_FILES, PROTECTED_EXT_FILES, _safe_rel, load_payload

REPO = "Kevin2651486613/a7r3-ram-extension-menu"
BRANCH = "main"
API_BASE = "https://api.github.com"
RAW_BASE = "https://raw.githubusercontent.com"
CACHE_SECONDS = 3600
REQUIRED_PAYLOAD = (
    "A7R3EXT/PLUGIN.SO",
    "A7R3EXT/FL4.KO",
    "A7R3EXT/LUT_PRB.KO",
    "LUT/default-18.bin",
    "LUT/a7r3-log-rec709.zplook",
)
TEXT_SUFFIXES = (".py", ".bat", ".txt", ".md", ".json", ".c", ".h")
CAMERA_TOOL = "tools/install_persistent_entry.py"
WIN_USB_DRIVER = "tools/win_usb_driver.py"


class UpstreamUpdateError(RuntimeError):
    """Update failed; existing overlay/current version is still intact."""


def git_blob_sha(data: bytes, rel: str = "") -> str:
    """SHA-1 Git blob id. Text files are normalised to LF like Git does."""
    if rel.lower().endswith(TEXT_SUFFIXES):
        data = data.replace(b"\r\n", b"\n")
    return hashlib.sha1(f"blob {len(data)}\0".encode() + data).hexdigest()


def update_wanted(path: str) -> bool:
    """Conservative allow-list of logical upstream repo files the app may use."""
    p = path.replace("\\", "/")
    if p.startswith("/") or ".." in p.split("/"):
        return False
    if p.startswith("sd_card/"):
        return True
    # The app bundles loader v1.2 (it expands the 1 MiB /tmp_bt tmpfs before
    # writing a >1 MiB plugin). Never replace it with upstream main's older
    # loader through the automatic overlay; only a new app build updates it.
    if p == "prebuilt/a7r3_loader_preload.so":
        return False
    if p.startswith("prebuilt/"):
        return True
    if p.startswith("tools/camera_dump/"):
        return p.endswith((".py", ".elf", ".ld"))
    if p.startswith("tools/win_driver/"):
        return p == "tools/win_driver/wdi-simple.exe"
    if p.startswith("tools/"):
        rest = p[len("tools/"):]
        return "/" not in rest and rest.endswith((".py", ".json"))
    return False


def apply_camera_tool_patches(repo_root: str | os.PathLike[str]) -> bool:
    """Apply the staging overlays needed by the frozen worker.

    1. Camera backups go to A7R3_CAMERA_BACKUP_DIR (persistent, not _MEIPASS).
    2. Upstream main calls con.get_im_pid(..., require_pid_158=False), but its
       console get_im_pid() does not accept that keyword; without this fix a
       real-camera read-only check fails with TypeError.
    3. Driver binding must survive the camera switching USB mode while
       wdi-simple is running (Service Mode 0336 -> Mass Storage 0BFF), keep a
       60 s pending-install timeout, and retry the service session after a
       driver-mode transition.
    4. /tmp_bt must be a writable RAM tmpfs before the nf10 backup helper,
       RAM self-test or nflasha5 backup writes to it. Sony's BTUtils only
       mounts /tmp_bt when Bluetooth is enabled; otherwise it stays on the
       read-only rootfs and the upload fails with "Read-only file system".
    5. Tighten the sidecar failure classifier: the old ``ELF`` pattern matched
       "im.elf" in status logs and reported unrelated failures as a plugin
       verification error.

    Raises UpstreamUpdateError if a future upstream version changes these
    call sites so that the patches can no longer be applied automatically.
    """
    root = Path(repo_root)
    installer = root / CAMERA_TOOL
    if not installer.is_file():
        raise UpstreamUpdateError(f"missing {CAMERA_TOOL} in {root}")
    original = installer.read_text(encoding="utf-8")
    updated = original
    needle = 'BACKUP_DIR = REPO_DIR / "build" / "camera_dump"'
    replacement = (
        '# A7R3-SD-Installer build overlay: keep camera backups outside the\n'
        '# PyInstaller temporary directory / read-only bundle.\n'
        'import os as _a7r3_os\n'
        'BACKUP_DIR = REPO_DIR / "build" / "camera_dump"\n'
        '_a7r3_backup_override = _a7r3_os.environ.get("A7R3_CAMERA_BACKUP_DIR")\n'
        'if _a7r3_backup_override:\n'
        '    BACKUP_DIR = Path(_a7r3_backup_override)'
    )
    if "A7R3_CAMERA_BACKUP_DIR" not in updated:
        if needle not in updated:
            raise UpstreamUpdateError("upstream BACKUP_DIR call site changed; cannot apply backup overlay")
        updated = updated.replace(needle, replacement, 1)
    incompatible = "con.get_im_pid(sh, force=False, require_pid_158=False)"
    if incompatible in updated:
        updated = updated.replace(incompatible, "con.get_im_pid(sh, force=False)")
    if "require_pid_158=False" in updated:
        raise UpstreamUpdateError("upstream persistent-entry tool still has an incompatible get_im_pid call")
    if "A7R3_CAMERA_BACKUP_DIR" not in updated:
        raise UpstreamUpdateError("camera backup overlay was not applied")
    try:
        updated = patch_installer_session_wrapper(updated)
        updated = patch_installer_tmpfs_guard(updated)
    except ValueError as exc:
        raise UpstreamUpdateError(str(exc)) from exc
    if updated != original:
        installer.write_text(updated, encoding="utf-8", newline="\n")

    driver = root / WIN_USB_DRIVER
    if not driver.is_file():
        raise UpstreamUpdateError(f"missing {WIN_USB_DRIVER} in {root}")
    driver_original = driver.read_text(encoding="utf-8")
    try:
        driver_updated = patch_win_usb_driver(driver_original)
    except ValueError as exc:
        raise UpstreamUpdateError(str(exc)) from exc
    if driver_updated != driver_original:
        driver.write_text(driver_updated, encoding="utf-8", newline="\n")

    changed = updated != original or driver_updated != driver_original
    for rel, patcher in (
        ("tools/camera_dump/nf10_backup.py", patch_nf10_backup_tmpfs),
        ("tools/camera_dump/preload_write.py", patch_preload_write_tmpfs),
        ("tools/camera_dump/preload_write.py", patch_preload_write_ram_retry),
        ("tools/ram_loader/terminal_shell.py", patch_terminal_shell_resync),
        ("desktop/backend/sidecar.py", patch_sidecar_failure_patterns),
    ):
        target = root / rel
        if not target.is_file():
            raise UpstreamUpdateError(f"missing {rel} in {root}")
        before = target.read_text(encoding="utf-8")
        try:
            after = patcher(before)
        except ValueError as exc:
            raise UpstreamUpdateError(str(exc)) from exc
        if after != before:
            target.write_text(after, encoding="utf-8", newline="\n")
            changed = True
    # 6. Keep the sidecar's self-check in sync with the prebuilt plugin that
    #    ships in this build/update (upstream sometimes bumps the binary before
    #    updating its EXPECTED_SO_SHA256 constant).
    prebuilt_so = root / "prebuilt" / "demo_native_tab7_ram.so"
    sidecar = root / "desktop" / "backend" / "sidecar.py"
    if prebuilt_so.is_file() and sidecar.is_file():
        import re as _re
        actual = hashlib.sha256(prebuilt_so.read_bytes()).hexdigest()
        before = sidecar.read_text(encoding="utf-8")
        after = _re.sub(r'EXPECTED_SO_SHA256\s*=\s*"[0-9a-fA-F]{64}"',
                        f'EXPECTED_SO_SHA256 = "{actual}"', before, count=1)
        if after != before:
            sidecar.write_text(after, encoding="utf-8", newline="\n")
            changed = True
    # 7. Keep the installer and sidecar self-checks in sync with the bundled
    #    persistent-entry loader (v1.2 expands the 1 MiB /tmp_bt tmpfs).
    prebuilt_loader = root / "prebuilt" / "a7r3_loader_preload.so"
    if prebuilt_loader.is_file():
        import re as _re
        actual_loader = hashlib.sha256(prebuilt_loader.read_bytes()).hexdigest()
        preload_write = root / "tools" / "camera_dump" / "preload_write.py"
        if preload_write.is_file():
            before = preload_write.read_text(encoding="utf-8")
            after, count = _re.subn(
                r'LIB_SHA\s*=\s*"[0-9a-fA-F]{64}"',
                f'LIB_SHA = "{actual_loader}"',
                before,
                count=1,
            )
            if count != 1:
                raise UpstreamUpdateError(
                    "preload_write.LIB_SHA changed; cannot sync the bundled loader hash"
                )
            if after != before:
                preload_write.write_text(after, encoding="utf-8", newline="\n")
                changed = True
        if sidecar.is_file():
            before = sidecar.read_text(encoding="utf-8")
            after, count = _re.subn(
                r'EXPECTED_LOADER_SHA256\s*=\s*"[0-9a-fA-F]{64}"',
                f'EXPECTED_LOADER_SHA256 = "{actual_loader}"',
                before,
                count=1,
            )
            if count != 1:
                raise UpstreamUpdateError(
                    "sidecar.EXPECTED_LOADER_SHA256 changed; cannot sync the bundled loader hash"
                )
            if after != before:
                sidecar.write_text(after, encoding="utf-8", newline="\n")
                changed = True
    return changed


def _write_bytes_atomic(path: Path, data: bytes) -> None:
    tmp = path.with_name(f".{path.name}.tmp-{os.getpid()}-{int(time.time() * 1000)}")
    tmp.parent.mkdir(parents=True, exist_ok=True)
    with tmp.open("wb") as fh:
        fh.write(data)
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, path)


def _write_json_atomic(path: Path, data: dict[str, Any]) -> None:
    _write_bytes_atomic(path, (json.dumps(data, ensure_ascii=False, indent=2) + "\n").encode("utf-8"))


def _check_arm_elf(path: Path, e_type: int, label: str) -> None:
    try:
        data = path.read_bytes()
    except Exception as exc:
        raise UpstreamUpdateError(f"cannot read {label}: {exc}") from exc
    if len(data) < 52 or data[:4] != b"\x7fELF":
        raise UpstreamUpdateError(f"{label} is not an ELF binary")
    if data[4] != 1 or data[5] != 1:
        raise UpstreamUpdateError(f"{label} is not 32-bit little-endian ELF")
    got_type, machine = struct.unpack_from("<HH", data, 16)
    if got_type != e_type or machine != 40:
        raise UpstreamUpdateError(f"{label} has wrong ELF type/arch (type={got_type}, machine={machine})")


def _is_under(path: Path, root: Path) -> bool:
    try:
        path.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


def default_updater() -> "UpstreamUpdater":
    bundled_meta = runtime.load_meta()
    blobs_path = runtime.runtime_root() / "upstream_blobs.json"
    try:
        bundled_blobs = {str(k): str(v) for k, v in json.loads(blobs_path.read_text(encoding="utf-8")).items()}
    except Exception:
        bundled_blobs = None
    return UpstreamUpdater(
        runtime.worker_root(), runtime.payload_root(), runtime.data_dir() / "upstream",
        app_version=runtime.APP_VERSION, base_commit=str(bundled_meta.get("upstream_commit", "")),
        base_payload_version=str(bundled_meta.get("payload_version", "")), bundled_blobs=bundled_blobs,
    )


class UpstreamUpdater:
    def __init__(self, bundled_root: str | os.PathLike[str],
                 bundled_payload: str | os.PathLike[str],
                 overlay_dir: str | os.PathLike[str], *,
                 app_version: str, base_commit: str, base_payload_version: str = "",
                 bundled_blobs: dict[str, str] | None = None,
                 repo: str = REPO, branch: str = BRANCH,
                 api_base: str = API_BASE, raw_base: str = RAW_BASE,
                 http_get_json: Callable[..., tuple[Any, str | None]] | None = None,
                 fetch_bytes: Callable[[str], bytes] | None = None,
                 timeout: float = 25.0):
        self.bundled_root = Path(bundled_root).resolve()
        self.bundled_payload = Path(bundled_payload).resolve()
        self.overlay_dir = Path(overlay_dir).resolve()
        self.root = self.overlay_dir / "root"
        self.payload = self.overlay_dir / "payload"
        self.state_file = self.overlay_dir / "state.json"
        self.app_version = app_version
        self.base_commit = base_commit
        self.base_payload_version = base_payload_version
        self.repo = repo
        self.branch = branch
        self.api_base = api_base.rstrip("/")
        self.raw_base = raw_base.rstrip("/")
        self.timeout = timeout
        self._get_json = http_get_json or self._default_get_json
        self._fetch = fetch_bytes or self._default_fetch_bytes
        self.bundled_blobs = dict(bundled_blobs) if bundled_blobs is not None else self._compute_blobs(self.bundled_root)
        # Optional hook called after the overlay payload is rebuilt from
        # upstream main, while the update transaction can still roll back.
        # The app uses it to re-apply the selected GitHub Release memory plugin
        # (so main's unreleased/blocked plugin never becomes active).
        self.payload_postprocess: Callable[..., Any] | None = None

    # ------------------------------------------------------------- helpers
    @staticmethod
    def _compute_blobs(root: Path) -> dict[str, str]:
        out: dict[str, str] = {}
        if not root.is_dir():
            return out
        for p in root.rglob("*"):
            if p.is_file():
                rel = p.relative_to(root).as_posix()
                if update_wanted(rel) and rel != CAMERA_TOOL:
                    try:
                        out[rel] = git_blob_sha(p.read_bytes(), rel)
                    except OSError:
                        pass
        return out

    def _read_state(self) -> dict[str, Any]:
        try:
            data = json.loads(self.state_file.read_text(encoding="utf-8"))
            return data if isinstance(data, dict) else {}
        except Exception:
            return {}

    def _write_state(self, state: dict[str, Any]) -> None:
        state["updated_at"] = datetime.now().astimezone().isoformat(timespec="seconds")
        _write_json_atomic(self.state_file, state)

    def _state(self) -> dict[str, Any]:
        st = self._read_state()
        st.setdefault("schema", 1)
        st.setdefault("applied_blobs", dict(self.bundled_blobs))
        st.setdefault("files", {})
        return st

    def _guard_overlay_cleanup(self) -> None:
        if self.overlay_dir.name != "upstream":
            raise UpstreamUpdateError("refusing to modify an overlay dir not named 'upstream'")
        if len(self.overlay_dir.parts) < 3:
            raise UpstreamUpdateError("refusing to modify a filesystem-root overlay dir")

    # ---------------------------------------------------------- overlay init
    def ensure_overlay(self) -> dict[str, Any]:
        """Create/refresh the private overlay from the bundled runtime.

        On app-version or bundled-commit changes the overlay is reset to the
        new bundled base; a later automatic update will re-apply upstream
        changes. Within one app version, applied updates survive restarts.
        """
        self._guard_overlay_cleanup()
        state = self._read_state()
        valid = (
            bool(state.get("overlay_ready"))
            and state.get("app_version") == self.app_version
            and state.get("base_commit") == self.base_commit
            and (self.root / "tools" / "install_persistent_entry.py").is_file()
            and (self.root / "sd_card" / "A7R3EXT" / "PLUGIN.SO").is_file()
            and (self.payload / "payload_manifest.json").is_file()
        )
        if valid:
            try:
                load_payload(self.payload)
            except Exception:
                valid = False
        if not valid:
            self._rebuild_from_bundled()
            state = self._read_state()
        else:
            # Make sure manual/bundled patches are still in place even if the
            # overlay was edited or restored from an older backup.
            apply_camera_tool_patches(self.root)
        return state

    def _rebuild_from_bundled(self) -> None:
        self._guard_overlay_cleanup()
        if not (self.bundled_root / "tools" / "install_persistent_entry.py").is_file():
            raise UpstreamUpdateError(f"bundled worker root is incomplete: {self.bundled_root}")
        if not (self.bundled_payload / "payload_manifest.json").is_file():
            raise UpstreamUpdateError(f"bundled payload is incomplete: {self.bundled_payload}")
        if self.overlay_dir.exists():
            shutil.rmtree(self.overlay_dir)
        self.overlay_dir.mkdir(parents=True, exist_ok=True)
        shutil.copytree(self.bundled_root, self.root, ignore=shutil.ignore_patterns(
            "__pycache__", "*.pyc", ".git", "update-state.json", ".update-*"))
        shutil.copytree(self.bundled_payload, self.payload)
        apply_camera_tool_patches(self.root)
        now = datetime.now().astimezone().isoformat(timespec="seconds")
        state = {
            "schema": 1,
            "overlay_ready": True,
            "app_version": self.app_version,
            "base_commit": self.base_commit,
            "base_payload_version": self.base_payload_version,
            "applied_sha": self.base_commit,
            "applied_short": self.base_commit[:7],
            "applied_date": "",
            "applied_subject": "",
            "applied_blobs": dict(self.bundled_blobs),
            "files": {},
            "checked_sha": "",
            "created_at": now,
            "last_checked_at": "",
            "last_updated_at": "",
            "last_error": "",
        }
        self._write_state(state)

    # ------------------------------------------------------------- effective
    def overlay_ok(self) -> bool:
        st = self._read_state()
        if not (st.get("overlay_ready") and st.get("app_version") == self.app_version
                and st.get("base_commit") == self.base_commit):
            return False
        return (self.root / "tools" / "install_persistent_entry.py").is_file() and \
               (self.root / "sd_card" / "A7R3EXT" / "PLUGIN.SO").is_file()

    def active_payload_root(self) -> Path:
        if self.overlay_ok():
            try:
                load_payload(self.payload)
                return self.payload
            except Exception:
                pass
        return self.bundled_payload

    def active_worker_root(self) -> Path:
        return self.root if self.overlay_ok() else self.bundled_root

    def effective_meta(self, bundled_meta: dict[str, Any]) -> dict[str, Any]:
        meta = copy.deepcopy(bundled_meta)
        st = self._read_state()
        payload_root = self.active_payload_root()
        manifest_file = payload_root / "payload_manifest.json"
        try:
            manifest = json.loads(manifest_file.read_text(encoding="utf-8"))
        except Exception:
            manifest = {}
        if payload_root == self.payload and manifest:
            sha = str(manifest.get("source_commit") or st.get("applied_sha") or "")
            meta.update({
                "upstream_commit": sha,
                "upstream_commit_short": sha[:7] if sha else "unknown",
                "upstream_commit_date": str(manifest.get("source_commit_date") or ""),
                "upstream_commit_subject": str(manifest.get("source_commit_subject") or st.get("applied_subject") or ""),
                "payload_version": str(manifest.get("payload_version") or ""),
                "payload_files": len(manifest.get("files") or []),
                "payload_total_bytes": sum(int(f.get("size", 0)) for f in (manifest.get("files") or [])),
                "auto_updated": bool(sha and sha != self.base_commit),
            })
            for f in manifest.get("files") or []:
                if f.get("path") == "A7R3EXT/PLUGIN.SO":
                    meta["plugin_sha256"] = f.get("sha256", "")
                    meta["plugin_size"] = int(f.get("size", 0))
            root = self.active_worker_root()
            loader = root / "prebuilt" / "a7r3_loader_preload.so"
            if loader.is_file():
                meta["loader_size"] = loader.stat().st_size
                meta["loader_sha256"] = hashlib.sha256(loader.read_bytes()).hexdigest()
            rr = root / "sd_card"
            if (rr / "LUT" / "default-18.bin").is_file():
                meta["payload_version"] = str(manifest.get("payload_version") or meta.get("payload_version"))
        try:
            active_manifest = json.loads((payload_root / "payload_manifest.json").read_text(encoding="utf-8"))
        except Exception:
            active_manifest = {}
        if isinstance(active_manifest, dict):
            for key in ("memory_plugin_version", "memory_plugin_tag", "memory_plugin_sha256",
                        "memory_plugin_source", "payload_version"):
                if active_manifest.get(key):
                    meta[key] = active_manifest.get(key)
            if active_manifest.get("memory_plugin_size") is not None:
                meta["memory_plugin_size"] = int(active_manifest.get("memory_plugin_size") or 0)
        meta["upstream_checked_short"] = str(st.get("checked_sha") or "")[:7]
        meta["upstream_checked_sha"] = str(st.get("checked_sha") or "")
        meta["upstream_last_checked"] = str(st.get("last_checked_at") or "")
        meta["upstream_last_updated"] = str(st.get("last_updated_at") or "")
        meta["upstream_last_error"] = str(st.get("last_error") or "")
        return meta

    # ------------------------------------------------------------ payload build
    @staticmethod
    def _swap_payload_dir(new_dir: Path, dest: Path) -> None:
        old = dest.with_name(dest.name + ".old")
        if old.exists():
            shutil.rmtree(old)
        if dest.exists():
            os.replace(dest, old)
        try:
            os.replace(new_dir, dest)
        except Exception:
            if old.exists() and not dest.exists():
                os.replace(old, dest)
            raise
        if old.exists():
            shutil.rmtree(old, ignore_errors=True)

    def build_payload_from_root(self, root: Path, dest: Path, *, sha: str, date: str,
                                subject: str) -> str:
        """Build a fresh SD payload dir from overlay root using bundled user assets."""
        sd = root / "sd_card"
        ext = sd / "A7R3EXT"
        lut = sd / "LUT"
        if not ext.is_dir():
            raise UpstreamUpdateError("upstream sd_card/A7R3EXT directory is missing after update")
        tmp = dest.with_name(dest.name + ".new")
        if tmp.exists():
            shutil.rmtree(tmp)
        (tmp / "A7R3EXT").mkdir(parents=True, exist_ok=True)
        (tmp / "LUT").mkdir(parents=True, exist_ok=True)
        # 1) main files supplied by upstream sd_card (direct children only)
        for p in sorted(ext.iterdir(), key=lambda x: x.name.lower()):
            if not p.is_file():
                continue
            if p.name.upper() in PROTECTED_EXT_FILES or p.name.lower() == "readme.txt":
                continue
            _safe_rel(f"A7R3EXT/{p.name}")
            shutil.copyfile(p, tmp / "A7R3EXT" / p.name)
        # 2) Only the two upstream built-in LUT files are managed. Any
        #    custom-cubes entry in a future upstream snapshot is ignored and
        #    never bundled or overwritten by this app.
        for p in sorted(lut.iterdir(), key=lambda x: x.name.lower()) if lut.is_dir() else []:
            if not p.is_file() or p.name.lower() not in ALLOWED_LUT_FILES:
                continue
            shutil.copyfile(p, tmp / "LUT" / p.name)
        readme_src = self.bundled_payload / "A7R3EXT" / "README.txt"
        if readme_src.is_file():
            shutil.copyfile(readme_src, tmp / "A7R3EXT" / "README.txt")
        # 3) fail-closed integrity/architecture checks
        for rel in REQUIRED_PAYLOAD:
            if not (tmp / rel).is_file():
                raise UpstreamUpdateError(f"upstream update removed or omitted required payload file: {rel}")
        _check_arm_elf(tmp / "A7R3EXT" / "PLUGIN.SO", 3, "PLUGIN.SO")
        plugin_size = (tmp / "A7R3EXT" / "PLUGIN.SO").stat().st_size
        if plugin_size <= 4096 or plugin_size > 2 * 1024 * 1024 - 1:
            raise UpstreamUpdateError(f"PLUGIN.SO size out of supported range: {plugin_size}")
        for ko in ("FL4.KO", "LUT_PRB.KO", "A7R3_DMA.KO"):
            p = tmp / "A7R3EXT" / ko
            if p.is_file():
                _check_arm_elf(p, 1, ko)
        # 4) manifest
        files = []
        for p in sorted(tmp.rglob("*"), key=lambda x: x.relative_to(tmp).as_posix().lower()):
            if not p.is_file() or p.name == "payload_manifest.json":
                continue
            rel = p.relative_to(tmp).as_posix()
            _safe_rel(rel)
            files.append({"path": rel, "size": p.stat().st_size,
                          "sha256": hashlib.sha256(p.read_bytes()).hexdigest()})
        manifest = {
            "schema": 1,
            "payload_version": f"上游自动更新 · main@{sha[:7]}",
            "source_commit": sha,
            "source_commit_date": date,
            "source_commit_subject": subject,
            "created_at": datetime.now().astimezone().isoformat(timespec="seconds"),
            "files": files,
        }
        _write_json_atomic(tmp / "payload_manifest.json", manifest)
        load_payload(tmp)  # validate with the exact installer policy
        self._swap_payload_dir(tmp, dest)
        return manifest["payload_version"]

    # ------------------------------------------------------------- network
    @staticmethod
    def _headers(etag: str | None = None) -> dict[str, str]:
        h = {
            "User-Agent": "A7R3-SD-Installer-updater/0.2",
            "Accept": "application/vnd.github+json",
            "X-GitHub-Api-Version": "2022-11-28",
        }
        if etag:
            h["If-None-Match"] = etag
        return h

    def _default_get_json(self, url: str, etag: str | None = None) -> tuple[Any, str | None]:
        last_exc: Exception | None = None
        for attempt in range(3):
            req = urllib.request.Request(url, headers=self._headers(etag))
            try:
                with urllib.request.urlopen(req, timeout=self.timeout) as resp:
                    return json.loads(resp.read().decode("utf-8")), resp.headers.get("ETag")
            except urllib.error.HTTPError as exc:
                if exc.code == 304:
                    return None, etag
                if exc.code >= 500 and attempt < 2:
                    last_exc = exc
                else:
                    raise
            except (urllib.error.URLError, TimeoutError, OSError) as exc:
                last_exc = exc
            if attempt < 2:
                time.sleep(1.0 * (attempt + 1))
        if last_exc is not None:
            raise last_exc
        raise RuntimeError("GitHub request failed without an exception")

    def _default_fetch_bytes(self, url: str) -> bytes:
        last_exc: Exception | None = None
        for attempt in range(3):
            try:
                req = urllib.request.Request(url, headers={"User-Agent": self._headers()["User-Agent"]})
                with urllib.request.urlopen(req, timeout=max(self.timeout, 40)) as resp:
                    return resp.read()
            except (urllib.error.URLError, TimeoutError, OSError) as exc:
                last_exc = exc
                if attempt < 2:
                    time.sleep(1.0 * (attempt + 1))
        if last_exc is not None:
            raise last_exc
        raise RuntimeError("GitHub download failed without an exception")

    @staticmethod
    def error_text(prefix: str, exc: Exception) -> str:
        headers = getattr(exc, "headers", None) or getattr(exc, "hdrs", None)
        try:
            if headers is not None and getattr(exc, "code", None) == 403:
                reset_ts = int(headers.get("X-RateLimit-Reset") or 0)
                if reset_ts:
                    mins = max(1, int((reset_ts - time.time()) / 60) + 1)
                    return f"{prefix}：GitHub 匿名接口访问频率受限，约 {mins} 分钟后可重试；当前版本继续可用。"
        except Exception:
            pass
        if isinstance(exc, urllib.error.URLError):
            return f"{prefix}：无法连接 GitHub（{exc.reason}）；可离线使用当前版本，稍后重试。"
        return f"{prefix}：{exc}"

    def _plan_from_entries(self, sha: str, date: str, subject: str,
                           entries: dict[str, dict[str, Any]]) -> dict[str, Any]:
        st = self._state()
        applied_blobs = st.get("applied_blobs") or {}
        changed: list[dict[str, Any]] = []
        for rel in sorted(entries):
            if not update_wanted(rel):
                continue
            ent = entries[rel]
            if applied_blobs.get(rel) == ent.get("sha"):
                continue
            changed.append({"path": rel, "size": int(ent.get("size", 0)), "blob_sha": str(ent.get("sha", ""))})
        return {
            "sha": sha, "short": sha[:7], "date": date, "subject": subject,
            "changed": changed, "up_to_date": not changed,
            "total_size": sum(c["size"] for c in changed),
        }

    def check_plan(self, force: bool = False, log: Callable[[str], None] | None = None) -> dict[str, Any]:
        self.ensure_overlay()
        state = self._state()
        cache = state.get("check_cache") or {}
        now = time.time()
        cached_entries = None
        if cache.get("entries") and cache.get("sha"):
            cached_entries = {p: {"sha": v[0], "size": v[1]} for p, v in cache["entries"].items()}
            if (not force and cache.get("checked_at_ts")
                    and now - float(cache.get("checked_at_ts") or 0) < CACHE_SECONDS):
                plan = self._plan_from_entries(state.get("sha") or cache["sha"],
                                               cache.get("date", ""), cache.get("subject", ""),
                                               cached_entries)
                plan["from_cache"] = True
                return plan
        commit_url = f"{self.api_base}/repos/{self.repo}/commits/{self.branch}"
        commit, c_etag = self._get_json(commit_url, cache.get("commits_etag"))
        if commit is None:
            if not cache.get("sha"):
                raise UpstreamUpdateError("GitHub returned 304 without a cached commit")
            sha = cache["sha"]
            date = cache.get("date", "")
            subject = cache.get("subject", "")
        else:
            sha = str(commit.get("sha") or "")
            if not sha:
                raise UpstreamUpdateError("GitHub commit response had no SHA")
            cinfo = commit.get("commit") or {}
            date = str(((cinfo.get("committer") or {}).get("date")) or ((cinfo.get("author") or {}).get("date")) or "")
            subject = str(((cinfo.get("message") or "").splitlines() or [""])[0])
        tree_url = f"{self.api_base}/repos/{self.repo}/git/trees/{sha}?recursive=1"
        tree_etag_arg = cache.get("tree_etag") if sha == cache.get("sha") else None
        tree, t_etag = self._get_json(tree_url, tree_etag_arg)
        if tree is None:
            entries = cached_entries or {}
        else:
            entries = {}
            for e in tree.get("tree") or []:
                if e.get("type") != "blob":
                    continue
                rel = str(e.get("path") or "")
                if update_wanted(rel):
                    entries[rel] = {"sha": str(e.get("sha") or ""), "size": int(e.get("size", 0))}
        state = self._state()
        state["check_cache"] = {
            "checked_at_ts": now,
            "commits_etag": c_etag or cache.get("commits_etag"),
            "tree_etag": t_etag or cache.get("tree_etag"),
            "sha": sha, "date": date, "subject": subject,
            "entries": {p: [v["sha"], v["size"]] for p, v in entries.items()},
        }
        state["checked_sha"] = sha
        state["checked_short"] = sha[:7]
        state["checked_date"] = date
        state["checked_subject"] = subject
        state["last_checked_at"] = datetime.now().astimezone().isoformat(timespec="seconds")
        state["last_error"] = ""
        self._write_state(state)
        plan = self._plan_from_entries(sha, date, subject, entries)
        plan["from_cache"] = False
        if log:
            if plan["changed"]:
                log(f"[更新] GitHub 最新提交 {plan['short']}，发现 {len(plan['changed'])} 个仓库文件可更新")
            else:
                log(f"[更新] 上游仓库已是最新（GitHub 提交 {plan['short']}）")
        return plan

    # --------------------------------------------------------------- apply
    def _safe_backup_cleanup(self, stamp: str) -> None:
        backups = self.overlay_dir / "backups"
        if not backups.is_dir():
            return
        dirs = sorted([p for p in backups.iterdir() if p.is_dir()], key=lambda p: p.name)
        for old in dirs[:-6]:
            try:
                shutil.rmtree(old)
            except OSError:
                pass

    def check_and_apply(self, force: bool = False,
                        log: Callable[[str], None] | None = None) -> dict[str, Any]:
        def say(msg: str) -> None:
            if log:
                log(msg)

        self.ensure_overlay()
        try:
            plan = self.check_plan(force=force, log=log)
        except Exception as exc:
            msg = self.error_text("检查上游更新失败", exc)
            st = self._state()
            st["last_error"] = msg
            st["last_checked_at"] = datetime.now().astimezone().isoformat(timespec="seconds")
            self._write_state(st)
            raise UpstreamUpdateError(msg) from exc
        if not plan["changed"]:
            return {"updated": False, "up_to_date": True, "sha": plan["sha"], "short": plan["short"],
                    "date": plan["date"], "subject": plan["subject"], "files": [],
                    "from_cache": plan.get("from_cache", False)}
        stamp = datetime.now().strftime("%Y%m%d-%H%M%S") + f"-{os.getpid()}"
        staging = self.overlay_dir / "staging" / stamp
        backup = self.overlay_dir / "backups" / stamp
        applied: list[str] = []
        payload_swapped = False
        old_payload_backup = backup / "payload"
        state = self._state()
        self._guard_overlay_cleanup()
        try:
            # Phase 1: download + blob verification. Live files untouched.
            for item in plan["changed"]:
                rel = item["path"]
                if not update_wanted(rel):
                    raise UpstreamUpdateError(f"blocked non-allowlisted update path: {rel}")
                url = f"{self.raw_base}/{self.repo}/{plan['sha']}/{urllib.parse.quote(rel)}"
                say(f"[更新] 下载 {rel} …")
                data = self._fetch(url)
                if git_blob_sha(data, rel) != item["blob_sha"]:
                    raise UpstreamUpdateError(f"下载文件 Git blob 校验失败：{rel}")
                _write_bytes_atomic(staging / "files" / rel, data)
                say(f"[更新] 已下载并校验 {rel}（{len(data):,} 字节）")
            # Phase 2: backup changed local files + old payload.
            for item in plan["changed"]:
                rel = item["path"]
                target = self.root / rel
                if target.is_file():
                    bak = backup / "files" / rel
                    bak.parent.mkdir(parents=True, exist_ok=True)
                    shutil.copyfile(target, bak)
            if self.payload.is_dir():
                backup.mkdir(parents=True, exist_ok=True)
                shutil.copytree(self.payload, old_payload_backup)
            # Phase 3: apply files, re-patch camera tool, rebuild payload.
            for item in plan["changed"]:
                rel = item["path"]
                staged_file = staging / "files" / rel
                target = self.root / rel
                _write_bytes_atomic(target, staged_file.read_bytes())
                applied.append(rel)
                say(f"[更新] 已替换 {rel}")
            # Verify bytes from disk BEFORE our camera-tool patches modify one
            # of the replaced files.
            for item in plan["changed"]:
                rel = item["path"]
                target = self.root / rel
                if git_blob_sha(target.read_bytes(), rel) != item["blob_sha"]:
                    raise UpstreamUpdateError(f"写入后校验失败：{rel}")
            apply_camera_tool_patches(self.root)
            # Builds into a sibling, validates architecture + manifest, then
            # atomically swaps into self.payload.
            self.build_payload_from_root(self.root, self.payload, sha=plan["sha"],
                                         date=plan["date"], subject=plan["subject"])
            payload_swapped = True
            if self.payload_postprocess is not None:
                self.payload_postprocess(self.payload, say)
        except Exception as exc:
            # Restore any live files replaced in this transaction.
            for rel in reversed(applied):
                target = self.root / rel
                bak = backup / "files" / rel
                try:
                    if bak.is_file():
                        _write_bytes_atomic(target, bak.read_bytes())
                    elif target.exists():
                        target.unlink()
                except Exception as rb_exc:
                    msg = f"更新失败且恢复 {rel} 失败：{rb_exc}"
                    state["last_error"] = msg
                    self._write_state(state)
                    raise UpstreamUpdateError(msg) from exc
            if payload_swapped:
                try:
                    if old_payload_backup.is_dir():
                        restore_tmp = self.payload.with_name(self.payload.name + ".restore")
                        if restore_tmp.exists():
                            shutil.rmtree(restore_tmp)
                        shutil.copytree(old_payload_backup, restore_tmp)
                        self._swap_payload_dir(restore_tmp, self.payload)
                except Exception as rb_exc:
                    state["last_error"] = f"恢复旧 payload 失败: {rb_exc}"
                    self._write_state(state)
                    raise UpstreamUpdateError(str(rb_exc)) from exc
            try:
                apply_camera_tool_patches(self.root)
            except Exception:
                pass
            msg = f"更新失败，已恢复原版本：{exc}"
            state["last_error"] = msg
            self._write_state(state)
            raise UpstreamUpdateError(msg) from exc
        finally:
            shutil.rmtree(staging, ignore_errors=True)
        # Phase 4: commit metadata only after live files + payload succeeded.
        now = datetime.now().astimezone().isoformat(timespec="seconds")
        state = self._state()
        applied_blobs = dict(state.get("applied_blobs") or {})
        files = dict(state.get("files") or {})
        for item in plan["changed"]:
            rel = item["path"]
            target = self.root / rel
            if not target.is_file():
                raise UpstreamUpdateError(f"post-update verification failed, missing file: {rel}")
            applied_blobs[rel] = item["blob_sha"]
            files[rel] = hashlib.sha256(target.read_bytes()).hexdigest()
        platform_meta = {}
        for rel in ("A7R3EXT/PLUGIN.SO", "A7R3EXT/FL4.KO", "A7R3EXT/LUT_PRB.KO"):
            f = self.payload / rel
            if f.is_file():
                platform_meta[rel] = {"bytes": f.stat().st_size,
                                      "sha256": hashlib.sha256(f.read_bytes()).hexdigest()}
        state.update({
            "applied_sha": plan["sha"],
            "applied_short": plan["short"],
            "applied_date": plan["date"],
            "applied_subject": plan["subject"],
            "applied_blobs": applied_blobs,
            "files": files,
            "checked_sha": plan["sha"],
            "checked_short": plan["short"],
            "checked_date": plan["date"],
            "checked_subject": plan["subject"],
            "last_checked_at": now,
            "last_updated_at": now,
            "last_error": "",
            "payload_snapshot": platform_meta,
        })
        self._write_state(state)
        self._safe_backup_cleanup(stamp)
        say(f"[更新] 完成：已更新 {len(applied)} 个仓库文件并重建 SD 资源清单（main@{plan['short']}）")
        return {
            "updated": True, "up_to_date": False, "sha": plan["sha"], "short": plan["short"],
            "date": plan["date"], "subject": plan["subject"],
            "files": [c["path"] for c in plan["changed"]],
            "payload_version": f"上游自动更新 · main@{plan['short']}",
        }
