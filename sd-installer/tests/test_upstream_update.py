from __future__ import annotations

import hashlib
import json
import shutil
import struct
import tempfile
import unittest
import urllib.parse
from pathlib import Path

from app.core import upstream_update as uu
from app.core.sd_manager import load_payload
from app.core.upstream_update import (
    UpstreamUpdateError,
    UpstreamUpdater,
    apply_camera_tool_patches,
    git_blob_sha,
    update_wanted,
)

INSTALLER_TEXT = '''#!/usr/bin/env python3
from pathlib import Path
BACKUP_DIR = REPO_DIR / "build" / "camera_dump"
_orig_open_service_session = con.open_service_session
def _open_service_session_guarded(force=False, on_wait_senser=None, **kw):
    cb = on_wait_senser or (_wait_for_senser if con.is_windows_host() else None)
    return _orig_open_service_session(force=force, on_wait_senser=cb, **kw)
def collect(sh):
    return con.get_im_pid(sh, force=False, require_pid_158=False)
def read_nflasha5_head64(backend, sh) -> bytes:
    """Dump first 64 B of /dev/nflasha5 into /tmp_bt (tmpfs) and verify MD5 over USB."""
    mounts = sh("/bin/busybox cat /proc/mounts 2>/dev/null || true", timeout=30)
    return b""
'''

WIN_USB_DRIVER_TEXT = '''#!/usr/bin/env python3
SENSER_PIDS = (0x0336, 0x02A9)
def install_libusb0_for_pid(vid, pid, device_name, timeout=120):
    return None

def ensure_camera_driver_for_entry():
    return {}

def ensure_service_mode_driver_ready(seen_pids=None):
    return False

def restore_all_sony_drivers(verbose=True):
    return {}

class SonyDriverGuard:
    pass
'''

NF10_BACKUP_TEXT = '''#!/usr/bin/env python3
def upload_helper(sh, elf: bytes) -> None:
    local_md5 = hashlib.md5(elf).hexdigest()
    return None
'''

PRELOAD_WRITE_TEXT = '''#!/usr/bin/env python3
import hashlib
import re
import sys

LIB_SHA = "0000000000000000000000000000000000000000000000000000000000000000"
RAM_LIB = "/tmp_bt/a7r3pre_test.so"


def hex_cmds(data, mode, target):
    yield from ()


def camera_md5(sh, path):
    return ""


def run_stage(sh, stage: str) -> dict:
    lib = b""
    if stage == "ram":
        want_md5 = hashlib.md5(lib).hexdigest()
        got = None
        for attempt in range(2):
            cmd = f": > {RAM_LIB}"; assert_cmd(cmd); sh(cmd, timeout=30)
            for cmd in hex_cmds(lib, "append", RAM_LIB):
                assert_cmd(cmd); sh(cmd, timeout=60)
            got = camera_md5(sh, RAM_LIB)
            if got == want_md5:
                break
            print(f"[*] RAM 自检上传校验不一致 (attempt={attempt + 1}, got={got}, want={want_md5})，重试一次...")
        result = {"ram_md5_ok": got == want_md5}
        return result
    return {}
'''

TERMINAL_SHELL_TEXT = '''#!/usr/bin/env python3
import time

_WRITE_CHUNK = 48


def _write_terminal_chunked(dev, payload: bytes) -> None:
    for off in range(0, len(payload), _WRITE_CHUNK):
        if off + _WRITE_CHUNK < len(payload):
            time.sleep(0.002)


def shell_command(dev, cmd: str, timeout: float = 15) -> str:
    tail = buf[-160:].decode("utf-8", errors="replace")
    raise TimeoutError(f"Service terminal command timed out after {timeout}s (cmd={cmd_clean!r}, tail={tail!r})")
'''

SIDECAR_TEXT = '''#!/usr/bin/env python3
EXPECTED_LOADER_SHA256 = "0000000000000000000000000000000000000000000000000000000000000000"
FAILURE_PATTERNS = [
    (r"ELF|SHA-256.*不一致|指纹校验失败|MISMATCH|校验.*未通过|insmod.*失败",
     "插件文件校验未通过",
     "随附的插件文件可能已损坏或被替换，出于安全原因程序将拒绝继续使用。",
     "请重新安装本应用（请勿混用来源不明的插件文件），然后重试。"),
]
'''


def arm_elf(e_type: int, size: int, seed: int) -> bytes:
    data = bytearray(size)
    data[0:4] = b"\x7fELF"
    data[4] = 1  # 32-bit
    data[5] = 1  # little endian
    data[6] = 1
    struct.pack_into("<HH", data, 16, e_type, 40)
    for i in range(32, min(size, 128)):
        data[i] = (seed * 37 + i * 11) & 0xFF
    return bytes(data)


def base_repo_files() -> dict[str, bytes]:
    return {
        "tools/install_persistent_entry.py": INSTALLER_TEXT.encode(),
        "tools/win_usb_driver.py": WIN_USB_DRIVER_TEXT.encode(),
        "tools/camera_dump/nf10_backup.py": NF10_BACKUP_TEXT.encode(),
        "tools/camera_dump/preload_write.py": PRELOAD_WRITE_TEXT.encode(),
        "tools/ram_loader/terminal_shell.py": TERMINAL_SHELL_TEXT.encode(),
        "desktop/backend/sidecar.py": SIDECAR_TEXT.encode(),
        "tools/other_tool.py": b"VERSION = 1\n",
        "tools/win_driver/wdi-simple.exe": b"WDI-V1",
        "tools/camera_dump/nf10_dump.elf": b"HELPER-V1",
        "prebuilt/a7r3_loader_preload.so": b"LOADER-V1" * 100,
        "sd_card/A7R3EXT/PLUGIN.SO": arm_elf(3, 8192, 1),
        "sd_card/A7R3EXT/FL4.KO": arm_elf(1, 2048, 2),
        "sd_card/A7R3EXT/LUT_PRB.KO": arm_elf(1, 1024, 3),
        "sd_card/A7R3EXT/README.txt": b"UPSTREAM README (must not be shipped verbatim)\n",
        "sd_card/LUT/default-18.bin": b"LUT-18-V1" * 100,
        "sd_card/LUT/a7r3-log-rec709.zplook": b"LOG-REC-V1" * 100,
        "sd_card/LUT/custom-cubes.zplook": b"UPSTREAM-CUSTOM-MUST-NOT-WIN" * 10,
        "docs/README.md": b"docs v1\n",
        ".github/workflows/evil.yml": b"not allowed\n",
    }


def write_manifest(root: Path, version: str, source_commit: str, source_date: str,
                   source_subject: str) -> None:
    files = []
    for p in sorted(root.rglob("*")):
        if p.is_file() and p.name != "payload_manifest.json":
            rel = p.relative_to(root).as_posix()
            files.append({"path": rel, "size": p.stat().st_size,
                          "sha256": hashlib.sha256(p.read_bytes()).hexdigest()})
    manifest = {
        "schema": 1, "payload_version": version, "source_commit": source_commit,
        "source_commit_date": source_date, "source_commit_subject": source_subject,
        "created_at": "2026-12-29T00:00:00+08:00", "files": files,
    }
    (root / "payload_manifest.json").write_text(json.dumps(manifest, ensure_ascii=False, indent=2),
                                               encoding="utf-8")


def make_bundled(temp: Path) -> tuple[Path, Path, dict[str, bytes]]:
    initial = base_repo_files()
    root = temp / "bundled_repo"
    root.mkdir()
    for rel, data in initial.items():
        p = root / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)
    apply_camera_tool_patches(root)
    payload = temp / "bundled_payload"
    (payload / "A7R3EXT").mkdir(parents=True)
    (payload / "LUT").mkdir(parents=True)
    for rel in ("A7R3EXT/PLUGIN.SO", "A7R3EXT/FL4.KO", "A7R3EXT/LUT_PRB.KO",
                "LUT/default-18.bin", "LUT/a7r3-log-rec709.zplook"):
        shutil.copyfile(root / "sd_card" / rel, payload / rel)
    (payload / "A7R3EXT/README.txt").write_bytes(b"APP CORRECTED README\n")
    write_manifest(payload, "base payload", "0" * 40, "2026-12-26T00:00:00+08:00", "base")
    return root, payload, initial


def tree_entries(files: dict[str, bytes]) -> list[dict]:
    return [{"path": rel, "mode": "100644", "type": "blob", "sha": git_blob_sha(data, rel),
             "size": len(data)} for rel, data in files.items()]


class UpstreamUpdaterTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="a7r3-updtest-"))
        self.bundled_root, self.bundled_payload, self.initial = make_bundled(self.tmp)
        self.base_blobs = {rel: git_blob_sha(data, rel) for rel, data in self.initial.items()
                           if update_wanted(rel)}
        self.initial_commit = "0" * 40
        self.overlay = self.tmp / "upstream"
        self.updater = self._make_updater({rel: data for rel, data in self.initial.items()})
        self.updater.ensure_overlay()
        # The test needs deterministic "no update" state at the initial commit.
        st = self.updater._state()
        st["applied_sha"] = self.initial_commit
        st["applied_blobs"] = dict(self.base_blobs)
        self.updater._write_state(st)

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _make_updater(self, remote: dict[str, bytes], *, fetch=None) -> UpstreamUpdater:
        commit_sha = "a" * 40
        tree = tree_entries(remote)

        def get_json(url: str, etag=None):
            if "/commits/" in url:
                return {
                    "sha": commit_sha,
                    "commit": {"committer": {"date": "2026-12-29T01:00:00+08:00"},
                               "author": {"date": "2026-12-29T01:00:00+08:00"},
                               "message": "test upstream update\n\nbody"},
                }, '"commit-etag"'
            if "/git/trees/" in url:
                return {"sha": "tree-sha", "tree": tree, "truncated": False}, '"tree-etag"'
            raise AssertionError(url)

        def default_fetch(url: str) -> bytes:
            prefix = f"{uu.RAW_BASE}/{uu.REPO}/{commit_sha}/"
            rel = urllib.parse.unquote(url[len(prefix):])
            return remote[rel]

        return UpstreamUpdater(
            self.bundled_root, self.bundled_payload, self.overlay,
            app_version="0.2.0", base_commit=self.initial_commit, base_payload_version="base payload",
            bundled_blobs=dict(self.base_blobs), repo=uu.REPO, branch="main",
            http_get_json=get_json, fetch_bytes=fetch or default_fetch,
        )

    def updated_remote(self) -> dict[str, bytes]:
        remote = {rel: data for rel, data in self.initial.items()}
        remote["sd_card/A7R3EXT/PLUGIN.SO"] = arm_elf(3, 8192, 7)
        remote["sd_card/A7R3EXT/FL4.KO"] = arm_elf(1, 2048, 9)
        remote["sd_card/LUT/default-18.bin"] = b"LUT-18-V2" * 100
        remote["sd_card/LUT/custom-cubes.zplook"] = b"UPSTREAM-CHANGED-CUSTOM-MUST-BE-IGNORED" * 5
        remote["sd_card/A7R3EXT/README.txt"] = b"UPSTREAM README V2\n"
        remote["tools/other_tool.py"] = b"VERSION = 2\n"
        remote["tools/camera_dump/preload_write.py"] = (
            "# updated camera dump helper v2\n" + PRELOAD_WRITE_TEXT
        ).encode()
        remote["prebuilt/a7r3_loader_preload.so"] = b"LOADER-V2" * 100
        remote["docs/README.md"] = b"docs v2 must be ignored\n"
        remote["desktop/backend/evil.py"] = b"must be ignored\n"
        remote["tools/evil.exe"] = b"must be ignored\n"
        return remote

    def test_patched_camera_tool_does_not_cause_perpetual_updates(self) -> None:
        # Base remote tree equals the initial upstream files. Even though our
        # overlay's install_persistent_entry.py is patched, no change is planned.
        self.assertIn("_a7r3_os", (self.overlay / "root/tools/install_persistent_entry.py").read_text(encoding="utf-8"))
        driver = (self.overlay / "root/tools/win_usb_driver.py").read_text(encoding="utf-8")
        self.assertIn("A7R3-SD-Installer driver-binding recovery v1", driver)
        self.assertIn('"--timeout", "60000"', driver)
        plan = self.updater.check_plan(force=True)
        self.assertTrue(plan["up_to_date"], plan["changed"])
        self.assertEqual(plan["changed"], [])

    def test_auto_update_applies_verified_files_rebuilds_payload_and_keeps_patches(self) -> None:
        remote = self.updated_remote()
        updater = self._make_updater(remote)
        plan = updater.check_plan(force=True)
        paths = {c["path"] for c in plan["changed"]}
        self.assertEqual(paths, {
            "sd_card/A7R3EXT/PLUGIN.SO", "sd_card/A7R3EXT/FL4.KO",
            "sd_card/LUT/default-18.bin", "sd_card/LUT/custom-cubes.zplook",
            "sd_card/A7R3EXT/README.txt", "tools/other_tool.py",
            "tools/camera_dump/preload_write.py",
        })
        self.assertNotIn("tools/install_persistent_entry.py", paths)
        self.assertNotIn("docs/README.md", paths)
        self.assertNotIn(".github/workflows/evil.yml", paths)
        self.assertNotIn("desktop/backend/evil.py", paths)
        self.assertNotIn("tools/evil.exe", paths)

        logs: list[str] = []
        result = updater.check_and_apply(force=True, log=logs.append)
        self.assertTrue(result["updated"])
        self.assertEqual(result["sha"], "a" * 40)
        root = self.overlay / "root"
        self.assertEqual((root / "tools/other_tool.py").read_bytes(), b"VERSION = 2\n")
        preload_write = (root / "tools/camera_dump/preload_write.py").read_text(encoding="utf-8")
        self.assertIn("# updated camera dump helper v2", preload_write)
        self.assertIn("A7R3-SD-Installer tmpfs guard v1", preload_write)
        # The bundled v1.2 loader is pinned; upstream main's older loader must
        # not overwrite it through the automatic overlay.
        self.assertEqual((root / "prebuilt/a7r3_loader_preload.so").read_bytes(), b"LOADER-V1" * 100)
        self.assertFalse((root / "desktop/backend/evil.py").exists())
        self.assertFalse((root / "tools/evil.exe").exists())
        self.assertEqual((root / "docs/README.md").read_bytes(), b"docs v1\n")

        patched = (root / "tools/install_persistent_entry.py").read_text(encoding="utf-8")
        self.assertIn("A7R3_CAMERA_BACKUP_DIR", patched)
        self.assertNotIn("require_pid_158", patched)
        self.assertIn("con.get_im_pid(sh, force=False)", patched)
        self.assertIn("A7R3-SD-Installer session-retry v1", patched)
        self.assertIn("nf10_backup.ensure_tmpfs_ready(sh, 65536)", patched)
        nf10 = (root / "tools/camera_dump/nf10_backup.py").read_text(encoding="utf-8")
        self.assertIn("def ensure_tmpfs_ready", nf10)
        self.assertIn("ensure_tmpfs_ready(sh, max(65536, len(elf) + 65536))", nf10)
        sidecar = (root / "desktop/backend/sidecar.py").read_text(encoding="utf-8")
        self.assertIn("A7R3-SD-Installer failure-classification v1", sidecar)
        self.assertNotIn('(r"ELF|SHA-256', sidecar)
        driver = (root / "tools/win_usb_driver.py").read_text(encoding="utf-8")
        self.assertIn("A7R3-SD-Installer driver-binding recovery v1", driver)
        self.assertIn("A7R3-SD-Installer service-mode recovery v1", driver)
        self.assertIn('"--timeout", "60000"', driver)

        payload = self.overlay / "payload"
        info = load_payload(payload)
        self.assertEqual(info["source_commit"], "a" * 40)
        self.assertIn("main@aaaaaaa", info["payload_version"])
        by_path = {f["path"]: f["sha256"] for f in info["files"]}
        self.assertEqual(by_path["A7R3EXT/PLUGIN.SO"], hashlib.sha256(remote["sd_card/A7R3EXT/PLUGIN.SO"]).hexdigest())
        self.assertEqual(by_path["A7R3EXT/FL4.KO"], hashlib.sha256(remote["sd_card/A7R3EXT/FL4.KO"]).hexdigest())
        self.assertEqual(by_path["LUT/default-18.bin"], hashlib.sha256(remote["sd_card/LUT/default-18.bin"]).hexdigest())
        # Our accurate README is preserved, and private/custom LUT packs are
        # never shipped—even when a future upstream snapshot changes custom-cubes.
        self.assertFalse((payload / "LUT/custom-cubes.zplook").exists())
        self.assertEqual((payload / "A7R3EXT/README.txt").read_bytes(), b"APP CORRECTED README\n")

        self.assertEqual(updater.active_payload_root(), payload.resolve())
        meta = updater.effective_meta({"upstream_commit_short": "0", "payload_version": "bundled"})
        self.assertEqual(meta["upstream_commit_short"], "aaaaaaa")
        self.assertTrue(meta["auto_updated"])
        self.assertEqual(meta["payload_files"], 6)

        # Second check with the same remote tree must be a no-op.
        again = updater.check_and_apply(force=True)
        self.assertFalse(again["updated"])
        self.assertTrue(again["up_to_date"])

    def test_tampered_download_aborts_before_any_live_change(self) -> None:
        remote = self.updated_remote()
        bad_rel = "sd_card/A7R3EXT/FL4.KO"
        old_fl4 = (self.overlay / "root" / bad_rel).read_bytes()
        old_manifest = (self.overlay / "payload/payload_manifest.json").read_bytes()
        old_state = self.updater.state_file.read_bytes()

        def tampered(url: str) -> bytes:
            prefix = f"{uu.RAW_BASE}/{uu.REPO}/{'a' * 40}/"
            rel = urllib.parse.unquote(url[len(prefix):])
            if rel == bad_rel:
                return b"TAMPERED" + remote[rel][8:]
            return remote[rel]

        updater = self._make_updater(remote, fetch=tampered)
        with self.assertRaises(UpstreamUpdateError) as ctx:
            updater.check_and_apply(force=True)
        self.assertIn("校验失败", str(ctx.exception))
        self.assertEqual((self.overlay / "root" / bad_rel).read_bytes(), old_fl4)
        self.assertEqual((self.overlay / "payload/payload_manifest.json").read_bytes(), old_manifest)
        self.assertEqual((self.overlay / "root/tools/other_tool.py").read_bytes(), b"VERSION = 1\n")
        # The failure may update check-log metadata, but applied_sha/hash stay.
        st = updater._state()
        self.assertEqual(st["applied_sha"], self.initial_commit)
        self.assertEqual(st["applied_blobs"][bad_rel], self.base_blobs[bad_rel])
        self.assertTrue(st["last_error"])
        self.assertEqual(updater.active_payload_root(), payload_old := (self.overlay / "payload").resolve())
        self.assertEqual(old_manifest, (payload_old / "payload_manifest.json").read_bytes())

    def test_upstream_driver_change_reapplies_recovery_patch(self) -> None:
        remote = self.updated_remote()
        remote["tools/win_usb_driver.py"] = WIN_USB_DRIVER_TEXT.replace(
            "return None", "return 'upstream-changed'"
        ).encode()
        updater = self._make_updater(remote)
        result = updater.check_and_apply(force=True)
        self.assertTrue(result["updated"])
        driver = (self.overlay / "root/tools/win_usb_driver.py").read_text(encoding="utf-8")
        self.assertIn("A7R3-SD-Installer driver-binding recovery v1", driver)
        self.assertIn("A7R3-SD-Installer service-mode recovery v1", driver)
        self.assertIn('"--timeout", "60000"', driver)
        self.assertNotIn("upstream-changed", driver)
        again = updater.check_and_apply(force=True)
        self.assertFalse(again["updated"])
        self.assertTrue(again["up_to_date"])

    def test_invalid_elf_update_rolls_back_files_and_payload(self) -> None:
        remote = self.updated_remote()
        remote["sd_card/A7R3EXT/FL4.KO"] = b"NOT-AN-ELF" * 200
        old_fl4 = (self.overlay / "root/sd_card/A7R3EXT/FL4.KO").read_bytes()
        old_tool = (self.overlay / "root/tools/other_tool.py").read_bytes()
        old_manifest = (self.overlay / "payload/payload_manifest.json").read_bytes()
        updater = self._make_updater(remote)
        with self.assertRaises(UpstreamUpdateError) as ctx:
            updater.check_and_apply(force=True)
        self.assertIn("ELF", str(ctx.exception))
        self.assertEqual((self.overlay / "root/sd_card/A7R3EXT/FL4.KO").read_bytes(), old_fl4)
        self.assertEqual((self.overlay / "root/tools/other_tool.py").read_bytes(), old_tool)
        self.assertEqual((self.overlay / "payload/payload_manifest.json").read_bytes(), old_manifest)
        st = updater._state()
        self.assertEqual(st["applied_sha"], self.initial_commit)
        self.assertEqual(st["applied_blobs"]["tools/other_tool.py"], self.base_blobs["tools/other_tool.py"])
        # Overlay must still be usable after rollback.
        self.assertEqual(updater.active_payload_root(), (self.overlay / "payload").resolve())
        self.assertEqual(load_payload(self.overlay / "payload")["source_commit"], self.initial_commit)

    def test_payload_postprocess_hook_is_called_after_rebuild(self) -> None:
        updater = self._make_updater(self.updated_remote())
        seen: list[Path] = []

        def hook(payload_path, log=None):
            seen.append(Path(payload_path))
            (Path(payload_path) / "postprocess.marker").write_text("ok", encoding="utf-8")

        updater.payload_postprocess = hook
        result = updater.check_and_apply(force=True)
        self.assertTrue(result["updated"])
        self.assertEqual(seen, [updater.payload.resolve()])
        self.assertTrue((self.overlay / "payload" / "postprocess.marker").is_file())
        self.assertEqual(updater.active_payload_root(), (self.overlay / "payload").resolve())

    def test_payload_postprocess_failure_rolls_back_payload(self) -> None:
        updater = self._make_updater(self.updated_remote())
        old_plugin = (self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes()
        old_manifest = (self.overlay / "payload/payload_manifest.json").read_bytes()
        old_state = updater._state()

        def hook(payload_path, log=None):
            raise RuntimeError("postprocess boom")

        updater.payload_postprocess = hook
        with self.assertRaises(UpstreamUpdateError) as ctx:
            updater.check_and_apply(force=True)
        self.assertIn("postprocess boom", str(ctx.exception))
        self.assertEqual((self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes(), old_plugin)
        self.assertEqual((self.overlay / "payload/payload_manifest.json").read_bytes(), old_manifest)
        self.assertEqual(updater._state()["applied_sha"], old_state["applied_sha"])
        self.assertEqual(updater.active_payload_root(), (self.overlay / "payload").resolve())

    def test_allow_list_blocks_arbitrary_repository_paths(self) -> None:
        for path in ("docs/README.md", "desktop/backend/sidecar.py", ".github/workflows/x.yml",
                     "tools/evil.exe", "src/core/a7r3_sys.c", "../escape.py", "sd_card/../../evil"):
            self.assertFalse(update_wanted(path), path)
        for path in ("sd_card/A7R3EXT/PLUGIN.SO",
                     "tools/install_persistent_entry.py", "tools/camera_dump/preload_write.py"):
            self.assertTrue(update_wanted(path), path)
        self.assertFalse(update_wanted("prebuilt/a7r3_loader_preload.so"))

    def test_error_text_for_rate_limit_is_actionable(self) -> None:
        class FakeHTTPError(Exception):
            code = 403
            headers = {"X-RateLimit-Reset": str(int(uu.time.time()) + 300)}

        msg = uu.UpstreamUpdater.error_text("检查更新失败", FakeHTTPError())
        self.assertIn("频率受限", msg)
        self.assertIn("当前版本继续可用", msg)


if __name__ == "__main__":
    unittest.main(verbosity=2)
