from __future__ import annotations

import hashlib
import json
import os
import shutil
import time
import uuid
from dataclasses import dataclass, field
from datetime import datetime
from pathlib import Path, PurePosixPath
from typing import Any, Callable, Iterable

SCHEMA_VERSION = 1
PAYLOAD_MANIFEST_NAME = "payload_manifest.json"
MANAGED_EXT_DIR = "A7R3EXT"
MANAGED_LUT_DIR = "LUT"
ALLOWED_LUT_FILES = {
    "default-18.bin",
    "a7r3-log-rec709.zplook",
}
# User-generated LUT packs (from the LUT workbench / online LUT repository)
# are written through a separate one-file payload. This name is accepted by
# the transactional writer but is NEVER part of the bundled/upstream payload.
USER_LUT_PACK = "custom-cubes.zplook"
PROTECTED_EXT_FILES = {
    "CONFIG.CFG",
    "DCAL.CFG",
    "DEXP_IDX.TXT",
}
CHUNK_SIZE = 1024 * 1024

LogCallback = Callable[[str], None]


class SDCardError(RuntimeError):
    """Base error for safe, actionable storage failures."""


class PayloadError(SDCardError):
    """The bundled payload is missing or failed its integrity check."""


class TargetError(SDCardError):
    """The selected target cannot be used safely."""


class ConflictError(SDCardError):
    """Files changed since the backup, so rollback was not started."""


class InstallFailed(SDCardError):
    """An install failed after it had started; attributes report recovery."""

    def __init__(self, message: str, *, backup_id: str | None = None,
                 rolled_back: bool | None = None,
                 rollback_error: str | None = None):
        super().__init__(message)
        self.backup_id = backup_id
        self.rolled_back = rolled_back
        self.rollback_error = rollback_error


def sha256_file(path: Path) -> str:
    digest = hashlib.sha256()
    with path.open("rb") as fh:
        while True:
            block = fh.read(CHUNK_SIZE)
            if not block:
                break
            digest.update(block)
    return digest.hexdigest()


def _now_iso() -> str:
    return datetime.now().astimezone().isoformat(timespec="seconds")


def _new_id() -> str:
    return datetime.now().strftime("%Y%m%d-%H%M%S") + "-" + uuid.uuid4().hex[:6]


def _safe_rel(rel: str) -> str:
    """Validate a payload path before it is allowed to touch the card."""
    if not isinstance(rel, str) or not rel.strip():
        raise PayloadError("清单中存在空的文件路径")
    if "\\" in rel or "\x00" in rel:
        raise PayloadError(f"清单路径格式非法：{rel!r}")
    pure = PurePosixPath(rel)
    if pure.is_absolute() or any(part in ("", ".", "..") for part in pure.parts):
        raise PayloadError(f"清单路径越界：{rel!r}")
    if len(pure.parts) != 2:
        raise PayloadError(f"清单只允许 A7R3EXT/ 或 LUT/ 的顶层文件：{rel}")
    directory, name = pure.parts
    if directory == MANAGED_EXT_DIR:
        if name.upper() in PROTECTED_EXT_FILES:
            raise PayloadError(f"清单试图覆盖受保护的用户配置：{rel}")
        return f"{MANAGED_EXT_DIR}/{name}"
    if directory == MANAGED_LUT_DIR:
        if name.lower() not in ALLOWED_LUT_FILES and name.lower() != USER_LUT_PACK:
            raise PayloadError(f"清单包含不受支持的 LUT 文件名：{rel}")
        return f"{MANAGED_LUT_DIR}/{name}"
    raise PayloadError(f"清单试图写入受管理目录以外的位置：{rel}")


def _paths_equal(paths: Iterable[str]) -> bool:
    return len({p.lower() for p in paths}) == len(list(paths))


def _write_json_atomic(path: Path, data: dict[str, Any]) -> None:
    tmp = path.with_name(path.name + f".tmp-{uuid.uuid4().hex[:8]}")
    with tmp.open("w", encoding="utf-8", newline="\n") as fh:
        json.dump(data, fh, ensure_ascii=False, indent=2)
        fh.write("\n")
        fh.flush()
        os.fsync(fh.fileno())
    os.replace(tmp, path)


def _copy_with_hash(src: Path, dst: Path, expected_sha: str) -> int:
    """Hash-verified, atomic single-file write. The destination is never
    truncated in place: data goes to a sibling temp file first."""
    dst.parent.mkdir(parents=True, exist_ok=True)
    tmp = dst.with_name(f".{dst.name}.a7r3tmp-{uuid.uuid4().hex[:8]}")
    digest = hashlib.sha256()
    size = 0
    try:
        with src.open("rb") as fin, tmp.open("wb") as fout:
            while True:
                block = fin.read(CHUNK_SIZE)
                if not block:
                    break
                fout.write(block)
                digest.update(block)
                size += len(block)
            fout.flush()
            os.fsync(fout.fileno())
        actual = digest.hexdigest()
        if actual != expected_sha:
            raise SDCardError(
                f"写入时源文件校验失败：{src.name}（实际 {actual[:12]}…，期望 {expected_sha[:12]}…）"
            )
        os.replace(tmp, dst)
        return size
    finally:
        try:
            tmp.unlink(missing_ok=True)
        except OSError:
            pass


def _delete_if_exists(path: Path) -> None:
    try:
        path.unlink()
    except FileNotFoundError:
        pass


def _is_under(path: Path, root: Path) -> bool:
    try:
        path.resolve().relative_to(root.resolve())
        return True
    except ValueError:
        return False


# ---------------------------------------------------------------------------
# Windows drive discovery. Kept in this module so it can be tested without Qt.
# ---------------------------------------------------------------------------

def _win_volume_info(root: str) -> dict[str, Any]:
    import ctypes
    from ctypes import wintypes

    k32 = ctypes.windll.kernel32
    drive_type = int(k32.GetDriveTypeW(str(root)))
    label_buf = ctypes.create_unicode_buffer(261)
    fs_buf = ctypes.create_unicode_buffer(261)
    serial = wintypes.DWORD(0)
    max_component = wintypes.DWORD(0)
    flags = wintypes.DWORD(0)
    ok_vol = bool(k32.GetVolumeInformationW(
        str(root), label_buf, len(label_buf), ctypes.byref(serial),
        ctypes.byref(max_component), ctypes.byref(flags), fs_buf, len(fs_buf),
    ))
    # ctypes.wintypes does not expose ULONGLONG on all Python builds (it is
    # missing on Python 3.13 here); use the native c_ulonglong type instead.
    avail = ctypes.c_ulonglong(0)
    total = ctypes.c_ulonglong(0)
    total_free = ctypes.c_ulonglong(0)
    ok_space = bool(k32.GetDiskFreeSpaceExW(
        str(root), ctypes.byref(avail), ctypes.byref(total), ctypes.byref(total_free),
    ))
    return {
        "drive_type": drive_type,
        "label": label_buf.value if ok_vol else "",
        "filesystem": fs_buf.value if ok_vol else "",
        # Some cameras/readers expose a zero serial. Treat that as "unknown"
        # rather than pretending every such card has the same identity.
        "serial": f"{serial.value:08X}" if ok_vol and serial.value else "",
        "read_only": bool(flags.value & 0x00080000) if ok_vol else False,
        "free_bytes": int(avail.value) if ok_space else 0,
        "total_bytes": int(total.value) if ok_space else 0,
    }


def _real_drives() -> list[dict[str, Any]]:
    if os.name != "nt":
        return []
    import ctypes

    k32 = ctypes.windll.kernel32
    wanted = (ctypes.c_wchar * 512)()
    length = k32.GetLogicalDriveStringsW(len(wanted) - 1, wanted)
    if not length:
        return []
    roots = [x for x in wanted[:length].split("\x00") if x]
    system_drive = os.path.normcase(os.environ.get("SystemDrive", "C:").rstrip("\\") + "\\")
    out: list[dict[str, Any]] = []
    for root in roots:
        # GetLogicalDriveStringsW already returns "X:\\". Avoid appending a
        # second slash: it made the system-drive comparison fail and leaked
        # C: into the candidate list.
        root_abs = os.path.abspath(root)
        if not root_abs.endswith("\\"):
            root_abs += "\\"
        if os.path.normcase(root_abs) == system_drive:
            continue
        try:
            info = _win_volume_info(root_abs)
        except Exception:
            continue
        # 2 = removable, 3 = fixed. Network/optical/ramdisk are not SD cards.
        if info["drive_type"] not in (2, 3):
            continue
        if info["total_bytes"] <= 0 or not info["filesystem"]:
            continue
        # Exclude read-only virtual volumes such as Sony's PMHOME (N:).
        if info.get("read_only"):
            continue
        # Fixed volumes hidden from normal Explorer can be EFI/recovery
        # partitions assigned letters (seen in this workspace as S:/T:).
        # Never offer tiny system partitions as SD-card candidates.
        if info["drive_type"] == 3:
            if info["total_bytes"] < 4 * 1024 ** 3:
                continue
            if info["label"].strip().upper() in ("ESP_EFI", "SYSTEM", "RECOVERY"):
                continue
        if info["filesystem"].upper() == "CDFS":
            continue
        out.append({
            "root": root_abs,
            "letter": root_abs[:2].upper(),
            "drive_type": "removable" if info["drive_type"] == 2 else "fixed",
            "is_removable": info["drive_type"] == 2,
            "label": info["label"],
            "filesystem": info["filesystem"],
            "serial": info["serial"],
            "free_bytes": info["free_bytes"],
            "total_bytes": info["total_bytes"],
            "read_only": False,
            "test_mode": False,
        })
    out.sort(key=lambda d: (0 if d["is_removable"] else 1, d["root"].upper()))
    return out


def _test_drive(root: Path) -> dict[str, Any]:
    info = {"drive_type": 3, "label": "", "filesystem": "", "serial": "",
            "free_bytes": 0, "total_bytes": 0}
    try:
        import shutil as _shutil
        usage = _shutil.disk_usage(root)
        info.update(free_bytes=usage.free, total_bytes=usage.total)
        if os.name == "nt":
            actual = _win_volume_info(root.anchor or str(root))
            info.update(serial=actual.get("serial") or "", label="自动化测试目标")
        info.update(filesystem="测试文件夹（模拟）", label="自动化测试目标")
    except Exception:
        info.update(filesystem="测试文件夹（模拟）", label="自动化测试目标")
    return {
        "root": str(root),
        "letter": "TEST",
        "drive_type": "test",
        "is_removable": False,
        "label": info["label"] or "自动化测试目标",
        "filesystem": info["filesystem"] or "测试文件夹（模拟）",
        "serial": info["serial"] or "",
        "free_bytes": int(info["free_bytes"]),
        "total_bytes": int(info["total_bytes"]),
        "read_only": False,
        "test_mode": True,
    }


def _drive_for_root(root: Path) -> dict[str, Any]:
    info = _win_volume_info(str(root))
    drive_type = info["drive_type"]
    if drive_type in (4, 5, 6, 0, 1):
        raise TargetError("目标不是可写入的本地存储设备")
    return {
        "root": str(root),
        "letter": (str(root)[:2].upper() if len(str(root)) >= 2 else "?"),
        "drive_type": "removable" if drive_type == 2 else "fixed",
        "is_removable": drive_type == 2,
        "label": info["label"],
        "filesystem": info["filesystem"],
        "serial": info["serial"],
        "free_bytes": info["free_bytes"],
        "total_bytes": info["total_bytes"],
        "read_only": bool(info.get("read_only")),
        "test_mode": False,
    }


def _disk_usage_for(root: Path) -> tuple[int, int]:
    try:
        usage = shutil.disk_usage(str(root))
        return int(usage.free), int(usage.total)
    except OSError:
        return 0, 0


# ---------------------------------------------------------------------------
# Payload verification
# ---------------------------------------------------------------------------

def load_payload(payload_root: str | os.PathLike[str]) -> dict[str, Any]:
    root = Path(payload_root).resolve()
    manifest_path = root / PAYLOAD_MANIFEST_NAME
    if not manifest_path.is_file():
        raise PayloadError(f"缺少随包文件清单：{manifest_path}")
    try:
        manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    except Exception as exc:
        raise PayloadError(f"随包文件清单无法解析：{exc}") from exc
    raw_files = manifest.get("files")
    if not isinstance(raw_files, list) or not raw_files:
        raise PayloadError("随包文件清单为空，拒绝写入")
    files: list[dict[str, Any]] = []
    seen: list[str] = []
    for item in raw_files:
        if not isinstance(item, dict):
            raise PayloadError("随包文件清单条目格式错误")
        rel = _safe_rel(str(item.get("path", "")))
        seen.append(rel)
        expected_sha = str(item.get("sha256", "")).lower()
        expected_size = item.get("size")
        if len(expected_sha) != 64 or any(c not in "0123456789abcdef" for c in expected_sha):
            raise PayloadError(f"随包清单中 {rel} 的 SHA-256 格式非法")
        if not isinstance(expected_size, int) or expected_size < 0:
            raise PayloadError(f"随包清单中 {rel} 的文件大小非法")
        src = root / rel
        if not src.is_file():
            raise PayloadError(f"随包资源缺失：{rel}")
        if not _is_under(src, root):
            raise PayloadError(f"随包资源路径越界：{rel}")
        actual_size = src.stat().st_size
        if actual_size != expected_size:
            raise PayloadError(f"随包资源大小不一致：{rel}（{actual_size} ≠ {expected_size}）")
        actual_sha = sha256_file(src)
        if actual_sha != expected_sha:
            raise PayloadError(
                f"随包资源 SHA-256 校验失败：{rel}（实际 {actual_sha[:12]}…，期望 {expected_sha[:12]}…）"
            )
        files.append({
            "path": rel,
            "size": expected_size,
            "sha256": actual_sha,
            "source": str(src),
        })
    if not _paths_equal(seen):
        raise PayloadError("随包清单存在重复（不区分大小写）的文件路径")
    return {
        "root": str(root),
        "payload_version": str(manifest.get("payload_version", "unknown")),
        "source_commit": str(manifest.get("source_commit", "")),
        "source_commit_date": str(manifest.get("source_commit_date", "")),
        "created_at": str(manifest.get("created_at", "")),
        "files": files,
        "total_size": sum(f["size"] for f in files),
    }


# ---------------------------------------------------------------------------
# Manager
# ---------------------------------------------------------------------------

class SDCardManager:
    """Transactional, backup-first writer for A7R3 SD-card payloads.

    The manager only ever touches files listed in the supplied payload manifest
    under A7R3EXT/ and the managed LUT files (two built-ins plus the explicit
    user LUT pack). It never formats a card, deletes photos, or rewrites
    CONFIG.CFG / DCAL.CFG / DEXP_IDX.TXT.
    """

    def __init__(self, payload_root: str | os.PathLike[str],
                 backup_root: str | os.PathLike[str], *,
                 allow_test_targets: bool = False, test_target: str | None = None):
        self.payload_root = Path(payload_root)
        self.backup_root = Path(backup_root)
        self.allow_test_targets = allow_test_targets
        self.test_target = Path(test_target).resolve() if test_target else None
        self._payload = load_payload(self.payload_root)

    # -- metadata ---------------------------------------------------------
    def payload_info(self) -> dict[str, Any]:
        data = dict(self._payload)
        data["files"] = [{k: f[k] for k in ("path", "size", "sha256")} for f in data["files"]]
        return data

    def list_drives(self) -> list[dict[str, Any]]:
        drives = _real_drives()
        if self.allow_test_targets and self.test_target is not None:
            if self.test_target.exists() and self.test_target.is_dir():
                drives.insert(0, _test_drive(self.test_target))
        return drives

    # -- target checks ----------------------------------------------------
    def _target_info(self, target_root: str | os.PathLike[str]) -> dict[str, Any]:
        if not target_root:
            raise TargetError("尚未选择存储卡")
        raw = Path(target_root)
        if not raw.exists():
            raise TargetError("所选存储卡根目录不存在，请重新插卡并刷新")
        if not raw.is_dir():
            raise TargetError("所选目标不是文件夹或磁盘根目录")
        root = raw.resolve()
        is_drive_root = (len(root.parts) == 1 and str(root).endswith(":\\")) or (
            os.name == "nt" and len(str(root)) == 3 and str(root)[1:] == ":\\"
        )
        is_test = self.allow_test_targets and self.test_target is not None and root == self.test_target
        if is_test:
            info = _test_drive(root)
            free, total = _disk_usage_for(root)
            info["free_bytes"] = free or info["free_bytes"]
            info["total_bytes"] = total or info["total_bytes"]
            info["root"] = str(root)
            return info
        if not is_drive_root:
            raise TargetError("为保护数据，正式模式只允许选择存储卡盘符根目录（例如 E:\\）")
        system_root = Path(os.environ.get("SystemDrive", "C:") + "\\").resolve()
        if root == system_root:
            raise TargetError("禁止写入 Windows 系统盘")
        info = _drive_for_root(root)
        if info.get("read_only"):
            raise TargetError("所选存储卡或分区处于只读/写保护状态，无法写入")
        info["root"] = str(root)
        return info

    @staticmethod
    def _display_target(info: dict[str, Any]) -> str:
        if info.get("test_mode"):
            return "测试目标 · " + Path(info["root"]).name
        label = f" · {info['label']}" if info.get("label") else ""
        return f"{info['root']}{label}"
    # -- planning ---------------------------------------------------------
    def _scan_target(self, target: Path, files: list[dict[str, Any]]) -> dict[str, Any]:
        exists: list[dict[str, Any]] = []
        unchanged: list[dict[str, Any]] = []
        conflicts: list[str] = []
        ext_dir = target / MANAGED_EXT_DIR
        lut_dir = target / MANAGED_LUT_DIR
        for d in (ext_dir, lut_dir):
            if d.exists() and not d.is_dir():
                conflicts.append(str(d.name))
        for entry in files:
            dst = target / entry["path"]
            if dst.exists() and dst.is_dir():
                conflicts.append(entry["path"])
                continue
            if dst.exists():
                digest = sha256_file(dst)
                if digest == entry["sha256"]:
                    unchanged.append({"path": entry["path"], "sha256": digest, "size": entry["size"]})
                else:
                    exists.append({"path": entry["path"], "exists": True,
                                   "sha256": digest, "size": dst.stat().st_size})
            else:
                exists.append({"path": entry["path"], "exists": False})
        return {
            "exists": exists,
            "unchanged": unchanged,
            "conflicts": conflicts,
        }

    def plan_install(self, target_root: str | os.PathLike[str]) -> dict[str, Any]:
        info = self._target_info(target_root)
        target = Path(info["root"])
        scan = self._scan_target(target, self._payload["files"])
        if scan["conflicts"]:
            raise TargetError("目标中存在与预期文件同名的文件夹或异常结构：" + "、".join(scan["conflicts"]))
        ops = scan["exists"]
        to_write = sum(f["size"] for f in self._payload["files"])  # temp copy per changed file
        needed = sum(
            f["size"] for f in self._payload["files"]
            if any(op["path"] == f["path"] for op in ops)
        )
        # Every changed file is staged in a sibling temp while the old one
        # still exists, so reserve the full new payload size plus 10%+64KiB.
        reserve = int(needed * 1.10) + 64 * 1024 if ops else 0
        if reserve and info.get("total_bytes") and info["free_bytes"] < reserve:
            raise TargetError(
                f"存储卡空间不足：需要约 {reserve / 1048576:.2f} MB，可用 {info['free_bytes'] / 1048576:.2f} MB"
            )
        return {
            "target": info,
            "target_display": self._display_target(info),
            "payload_version": self._payload["payload_version"],
            "source_commit": self._payload["source_commit"],
            "files_total": len(self._payload["files"]),
            "payload_total_bytes": self._payload["total_size"],
            "operations": [
                {
                    "path": op["path"],
                    "action": "update" if op.get("exists") else "add",
                    "old_sha256": op.get("sha256"),
                    "old_size": op.get("size", 0),
                    "new_sha256": next(f["sha256"] for f in self._payload["files"] if f["path"] == op["path"]),
                }
                for op in ops
            ],
            "unchanged": [{"path": u["path"], "sha256": u["sha256"]} for u in scan["unchanged"]],
            "preserved": sorted(PROTECTED_EXT_FILES),
            "test_mode": bool(info.get("test_mode")),
        }

    # -- manifest helpers -------------------------------------------------
    def _backup_dir(self, backup_id: str) -> Path:
        if not backup_id or any(c not in "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ-_" for c in backup_id):
            raise SDCardError("备份编号格式非法")
        path = (self.backup_root / backup_id).resolve()
        if not _is_under(path, self.backup_root):
            raise SDCardError("备份路径越界")
        return path

    @staticmethod
    def _read_manifest(path: Path) -> dict[str, Any]:
        try:
            return json.loads((path / "manifest.json").read_text(encoding="utf-8"))
        except Exception as exc:
            raise SDCardError(f"备份清单损坏：{path.name}（{exc}）") from exc

    @staticmethod
    def _update_manifest(backup_dir: Path, manifest: dict[str, Any], **changes: Any) -> None:
        manifest.update(changes)
        manifest["updated_at"] = _now_iso()
        _write_json_atomic(backup_dir / "manifest.json", manifest)

    def _backup_payload_file(self, backup_dir: Path, rel: str) -> Path:
        dest = backup_dir / "files" / rel
        dest.parent.mkdir(parents=True, exist_ok=True)
        return dest

    # -- install ----------------------------------------------------------
    def install(self, target_root: str | os.PathLike[str],
                log: LogCallback | None = None,
                progress: Callable[[int, int, str], None] | None = None) -> dict[str, Any]:
        def say(msg: str) -> None:
            if log:
                log(msg)

        def tick(done: int, total: int, label: str) -> None:
            if progress:
                progress(done, total, label)

        plan = self.plan_install(target_root)
        info = plan["target"]
        target = Path(info["root"])
        ops = plan["operations"]
        result = {
            "target": info,
            "target_display": plan["target_display"],
            "payload_version": plan["payload_version"],
            "source_commit": plan["source_commit"],
            "added": sum(1 for o in ops if o["action"] == "add"),
            "updated": sum(1 for o in ops if o["action"] == "update"),
            "unchanged": len(plan["unchanged"]),
            "total_files": plan["files_total"],
            "backup_id": None,
        }
        if not ops:
            say("存储卡上的受管理文件已与随包版本完全一致，无需写入。")
            tick(1, 1, "当前卡已是最新版本")
            result["status"] = "already_current"
            return result

        self.backup_root.mkdir(parents=True, exist_ok=True)
        backup_id = _new_id()
        staging = self.backup_root / f".staging-{backup_id}"
        final_dir = self._backup_dir(backup_id)
        manifest: dict[str, Any] = {
            "schema": SCHEMA_VERSION,
            "id": backup_id,
            "kind": "install",
            "status": "preparing",
            "created_at": _now_iso(),
            "updated_at": _now_iso(),
            "target_root": str(target),
            "target_display": plan["target_display"],
            "volume": {
                "label": info.get("label", ""),
                "serial": info.get("serial", ""),
                "filesystem": info.get("filesystem", ""),
                "is_removable": bool(info.get("is_removable")),
            },
            "test_mode": bool(plan["test_mode"]),
            "payload_version": plan["payload_version"],
            "source_commit": plan["source_commit"],
            "entries": [],
        }
        source_by_path = {f["path"]: Path(f["source"]) for f in self._payload["files"]}
        say(f"准备写入 {plan['target_display']}：新增 {result['added']}、更新 {result['updated']}、无需改动 {result['unchanged']}。")
        try:
            staging.mkdir(parents=True, exist_ok=False)
            # 1) Snapshot every file we are about to add/update. No target
            #    byte is touched until this backup is complete and durable.
            for op in ops:
                rel = op["path"]
                dst = target / rel
                entry: dict[str, Any] = {
                    "path": rel,
                    "existed": op["action"] == "update",
                    "old_sha256": op.get("old_sha256"),
                    "old_size": op.get("old_size", 0),
                    "new_sha256": op["new_sha256"],
                    "new_size": next(f["size"] for f in self._payload["files"] if f["path"] == rel),
                    "backup_file": None,
                    "applied": False,
                    "reverted": False,
                }
                if op["action"] == "update":
                    current_sha = sha256_file(dst)
                    if current_sha != op["old_sha256"]:
                        raise ConflictError(f"文件在预检后被修改：{rel}，未写入任何内容")
                    bfile = self._backup_payload_file(staging, rel)
                    shutil.copyfile(dst, bfile)
                    if sha256_file(bfile) != current_sha:
                        raise SDCardError(f"备份文件读回校验失败：{rel}，未写入任何内容")
                    entry["backup_file"] = f"files/{rel}"
                manifest["entries"].append(entry)
            _write_json_atomic(staging / "manifest.json", manifest)
            os.replace(staging, final_dir)
            self._update_manifest(final_dir, manifest, status="applying")
            say(f"已备份将被替换的文件（备份编号 {backup_id}），开始原子写入。")
            tick(0, len(manifest["entries"]), "备份完成，开始写入")

            # 2) Write each file through a sibling temp file, verify the hash
            #    from disk, and checkpoint the journal after each file.
            completed = 0
            for entry in manifest["entries"]:
                rel = entry["path"]
                dst = target / rel
                src = source_by_path[rel]
                say(f"写入 {rel} …")
                _copy_with_hash(src, dst, entry["new_sha256"])
                if sha256_file(dst) != entry["new_sha256"]:
                    raise SDCardError(f"写入后读回校验失败：{rel}")
                entry["applied"] = True
                self._update_manifest(final_dir, manifest)
                completed += 1
                tick(completed, len(manifest["entries"]), f"已校验 {rel}")
                say(f"校验通过 {rel}（{entry['new_size']:,} 字节）")

            # 3) Full destination verification, including files that were
            #    already current before this transaction.
            say("正在校验整包的 SHA-256 …")
            for f in self._payload["files"]:
                dst = target / f["path"]
                if not dst.is_file() or sha256_file(dst) != f["sha256"]:
                    raise SDCardError(f"整包回读校验失败：{f['path']}")
            self._update_manifest(final_dir, manifest, status="committed",
                                  completed_at=_now_iso(),
                                  counts={"added": result["added"], "updated": result["updated"],
                                          "unchanged": result["unchanged"]})
            result.update(status="installed", backup_id=backup_id,
                          backup_path=str(final_dir), written=completed)
            tick(len(manifest["entries"]), len(manifest["entries"]), "整包 SHA-256 校验通过")
            say(f"完成：{completed} 个文件已写入并通过 SHA-256 校验。备份位于 {final_dir}")
            return result
        except Exception as exc:
            # If staging exists, no target file was touched yet.
            if staging.exists():
                shutil.rmtree(staging, ignore_errors=True)
                raise ConflictError(str(exc)) from exc
            # Target may be partially updated: undo only files this
            # transaction changed, leaving concurrently modified files alone.
            try:
                say("写入出现异常，正在按备份回退本次改动 …")
                rb = self._rollback_entries(final_dir, manifest, target, log=log)
                status = "rolled_back" if not rb["conflicts"] else "recovery_required"
                self._update_manifest(final_dir, manifest, status=status,
                                      error=str(exc), rollback=rb,
                                      rolled_back_at=_now_iso())
                raise InstallFailed(
                    f"写入失败，已自动回退本次改动：{exc}" if not rb["conflicts"]
                    else f"写入失败，且以下文件无法自动回退：{'、'.join(rb['conflicts'])}（{exc}）",
                    backup_id=backup_id, rolled_back=not rb["conflicts"],
                    rollback_error="; ".join(rb.get("errors", [])) or None,
                ) from exc
            except InstallFailed:
                raise
            except Exception as rollback_exc:
                self._update_manifest(final_dir, manifest, status="recovery_required",
                                      error=str(exc), rollback_error=str(rollback_exc))
                raise InstallFailed(
                    f"写入失败：{exc}；自动回退也失败：{rollback_exc}。请在“备份与回滚”中重试修复。",
                    backup_id=backup_id, rolled_back=False, rollback_error=str(rollback_exc),
                ) from rollback_exc

    # -- rollback helpers -------------------------------------------------
    @staticmethod
    def _current_state(dst: Path) -> tuple[bool, str | None]:
        if not dst.exists():
            return False, None
        if not dst.is_file():
            return True, "DIRECTORY"
        return True, sha256_file(dst)

    def _rollback_entries(self, backup_dir: Path, manifest: dict[str, Any], target: Path,
                          log: LogCallback | None = None) -> dict[str, Any]:
        def say(msg: str) -> None:
            if log:
                log(msg)

        actions: list[tuple[dict[str, Any], str]] = []
        conflicts: list[str] = []
        errors: list[str] = []
        # Preflight all entries before deleting/restoring anything. This makes
        # a retry safe after an interrupted recovery.
        for entry in manifest["entries"]:
            dst = target / entry["path"]
            exists, digest = self._current_state(dst)
            if digest == "DIRECTORY":
                conflicts.append(entry["path"])
                continue
            if exists and digest == entry["new_sha256"]:
                actions.append((entry, "restore" if entry["existed"] else "delete"))
            elif exists and entry["existed"] and digest == entry["old_sha256"]:
                continue  # already restored (e.g. a retried rollback)
            elif not exists:
                if entry["existed"]:
                    actions.append((entry, "restore"))
                else:
                    continue  # added file is already gone
            else:
                conflicts.append(entry["path"])
        if conflicts:
            say("以下文件在安装后被改动，未执行回滚：" + "、".join(conflicts))
            return {"conflicts": conflicts, "errors": errors, "actions": 0}

        completed = 0
        try:
            for entry, action in reversed(actions):
                dst = target / entry["path"]
                if action == "delete":
                    say(f"移除本次新增的 {entry['path']}")
                    _delete_if_exists(dst)
                else:
                    bfile = backup_dir / entry["backup_file"]
                    if not bfile.is_file() or sha256_file(bfile) != entry["old_sha256"]:
                        raise SDCardError(f"备份副本缺失或校验失败：{entry['path']}")
                    say(f"恢复 {entry['path']}")
                    _copy_with_hash(bfile, dst, entry["old_sha256"])
                entry["reverted"] = True
                self._update_manifest(backup_dir, manifest)
                completed += 1
        except Exception as exc:
            errors.append(str(exc))
            say(f"回退中断：{exc}（可重试，已完成 {completed}/{len(actions)}）")
            return {"conflicts": [], "errors": errors, "actions": completed}

        # Final state verification.
        for entry in manifest["entries"]:
            exists, digest = self._current_state(target / entry["path"])
            if entry["existed"]:
                if not exists or digest != entry["old_sha256"]:
                    conflicts.append(entry["path"])
            else:
                if exists:
                    conflicts.append(entry["path"])
        return {"conflicts": conflicts, "errors": errors, "actions": completed}

    def rollback(self, backup_id: str, target_root: str | os.PathLike[str], *,
                 allow_different_card: bool = False,
                 log: LogCallback | None = None) -> dict[str, Any]:
        def say(msg: str) -> None:
            if log:
                log(msg)

        backup_dir = self._backup_dir(backup_id)
        manifest_path = backup_dir / "manifest.json"
        if not manifest_path.is_file():
            raise SDCardError(f"找不到备份：{backup_id}")
        manifest = self._read_manifest(backup_dir)
        status = manifest.get("status")
        if status == "restored" or status == "rolled_back":
            raise SDCardError("该备份已经回滚过；如需重新写入，请直接再做一次 SD 卡写入")
        if status not in ("committed", "applying", "recovery_required"):
            raise SDCardError(f"该备份当前状态为“{status}”，无法执行回滚")
        info = self._target_info(target_root)
        target = Path(info["root"])
        saved_serial = str((manifest.get("volume") or {}).get("serial", "")).upper()
        current_serial = str(info.get("serial", "")).upper()
        if saved_serial and current_serial and saved_serial != current_serial and not allow_different_card:
            raise ConflictError("当前存储卡与备份时不是同一张卡（卷序列号不同）。请插回原卡，或明确勾选“不是同一张卡”后再回滚")
        if manifest.get("test_mode") and not info.get("test_mode"):
            raise TargetError("测试备份只能回滚到测试目标")
        actions_preview: list[str] = []
        for entry in manifest["entries"]:
            dst = target / entry["path"]
            exists, digest = self._current_state(dst)
            if digest == "DIRECTORY":
                actions_preview.append(entry["path"])
            elif exists and digest == entry["new_sha256"]:
                actions_preview.append(entry["path"])
            elif exists and entry["existed"] and digest == entry["old_sha256"]:
                continue
            elif not exists:
                if entry["existed"]:
                    actions_preview.append(entry["path"])
            else:
                actions_preview.append(entry["path"])
        # Run the same preflight as the mutation path; this also produces
        # exact conflict diagnostics before any file is changed.
        plan = self.plan_rollback(backup_id, target_root, allow_different_card=allow_different_card)
        if plan["conflicts"]:
            raise ConflictError("以下文件在安装后被再次修改，未执行回滚：" + "、".join(plan["conflicts"]))
        say(f"开始从备份 {backup_id} 回滚 {plan['action_count']} 个文件到 {self._display_target(info)} …")
        rb = self._rollback_entries(backup_dir, manifest, target, log=log)
        if rb["conflicts"] or rb["errors"]:
            self._update_manifest(backup_dir, manifest, status="recovery_required",
                                  rollback=rb, error="; ".join(rb["errors"]) or "文件状态冲突")
            raise SDCardError(
                "回滚未完成：" + ("、".join(rb["conflicts"]) or "; ".join(rb["errors"]))
                + "。已完成的部分是安全的；处理冲突后可在“备份与回滚”中重试。"
            )
        # For an install transaction this is a rollback; for an interrupted
        # install it is recovery. Both return the card to its original state.
        final_status = "restored" if status in ("committed", "recovery_required") else "rolled_back"
        self._update_manifest(backup_dir, manifest, status=final_status,
                              rolled_back_at=_now_iso(), rollback=rb)
        say(f"回滚完成：{rb['actions']} 个文件已恢复到安装前状态。")
        return {
            "status": "restored",
            "backup_id": backup_id,
            "target": info,
            "target_display": self._display_target(info),
            "actions": rb["actions"],
            "restored_at": _now_iso(),
        }

    def plan_rollback(self, backup_id: str, target_root: str | os.PathLike[str], *,
                      allow_different_card: bool = False) -> dict[str, Any]:
        backup_dir = self._backup_dir(backup_id)
        if not (backup_dir / "manifest.json").is_file():
            raise SDCardError(f"找不到备份：{backup_id}")
        manifest = self._read_manifest(backup_dir)
        if manifest.get("status") in ("restored", "rolled_back"):
            raise SDCardError("该备份已经回滚过")
        if manifest.get("status") not in ("committed", "applying", "recovery_required"):
            raise SDCardError(f"该备份当前状态为“{manifest.get('status')}”，无法回滚")
        info = self._target_info(target_root)
        target = Path(info["root"])
        saved_serial = str((manifest.get("volume") or {}).get("serial", "")).upper()
        current_serial = str(info.get("serial", "")).upper()
        serial_mismatch = bool(saved_serial and current_serial and saved_serial != current_serial)
        if serial_mismatch and not allow_different_card:
            raise ConflictError("当前存储卡与备份时不是同一张卡（卷序列号不同）")
        if manifest.get("test_mode") and not info.get("test_mode"):
            raise TargetError("测试备份只能回滚到测试目标")
        actions: list[dict[str, Any]] = []
        conflicts: list[str] = []
        for entry in manifest["entries"]:
            dst = target / entry["path"]
            exists, digest = self._current_state(dst)
            if digest == "DIRECTORY":
                conflicts.append(entry["path"])
                continue
            if exists and digest == entry["new_sha256"]:
                actions.append({"path": entry["path"], "action": "restore" if entry["existed"] else "delete"})
            elif exists and entry["existed"] and digest == entry["old_sha256"]:
                continue
            elif not exists:
                if entry["existed"]:
                    actions.append({"path": entry["path"], "action": "restore"})
            else:
                conflicts.append(entry["path"])
        return {
            "backup_id": backup_id,
            "status": manifest.get("status"),
            "target": info,
            "target_display": self._display_target(info),
            "actions": actions,
            "action_count": len(actions),
            "conflicts": conflicts,
            "serial_mismatch": serial_mismatch,
            "backup_target": manifest.get("target_display", ""),
            "payload_version": manifest.get("payload_version", ""),
            "created_at": manifest.get("created_at", ""),
            "test_mode": bool(manifest.get("test_mode")),
        }

    # -- backup browsing --------------------------------------------------
    def list_backups(self) -> list[dict[str, Any]]:
        if not self.backup_root.is_dir():
            return []
        out: list[dict[str, Any]] = []
        for child in self.backup_root.iterdir():
            if not child.is_dir() or child.name.startswith("."):
                continue
            if not (child / "manifest.json").is_file():
                continue
            try:
                m = self._read_manifest(child)
            except SDCardError:
                continue
            entries = m.get("entries") or []
            out.append({
                "id": m.get("id", child.name),
                "status": m.get("status", "unknown"),
                "created_at": m.get("created_at", ""),
                "target_display": m.get("target_display", ""),
                "volume_label": (m.get("volume") or {}).get("label", ""),
                "volume_serial": (m.get("volume") or {}).get("serial", ""),
                "payload_version": m.get("payload_version", ""),
                "source_commit": m.get("source_commit", ""),
                "file_count": len(entries),
                "added": sum(1 for e in entries if not e.get("existed")),
                "updated": sum(1 for e in entries if e.get("existed")),
                "backup_bytes": sum(e.get("old_size", 0) for e in entries),
                "error": m.get("error", ""),
                "test_mode": bool(m.get("test_mode")),
            })
        out.sort(key=lambda b: b.get("created_at", ""), reverse=True)
        return out

    def get_backup(self, backup_id: str) -> dict[str, Any]:
        backup_dir = self._backup_dir(backup_id)
        if not (backup_dir / "manifest.json").is_file():
            raise SDCardError(f"找不到备份：{backup_id}")
        m = self._read_manifest(backup_dir)
        entries = [
            {k: e.get(k) for k in ("path", "existed", "old_size", "new_size", "old_sha256",
                                   "new_sha256", "applied", "reverted")}
            for e in m.get("entries", [])
        ]
        return {
            "id": m.get("id", backup_id),
            "kind": m.get("kind", "install"),
            "status": m.get("status", "unknown"),
            "created_at": m.get("created_at", ""),
            "updated_at": m.get("updated_at", ""),
            "target_display": m.get("target_display", ""),
            "volume": m.get("volume", {}),
            "payload_version": m.get("payload_version", ""),
            "source_commit": m.get("source_commit", ""),
            "entries": entries,
            "error": m.get("error", ""),
            "test_mode": bool(m.get("test_mode")),
        }
