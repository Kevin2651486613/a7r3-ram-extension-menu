"""Regression tests for the /tmp_bt tmpfs guard and failure classification (v0.3.4).

Without these fixes a camera whose Bluetooth is off (or Airplane Mode is on)
never has /tmp_bt mounted by Sony's BTUtils. The backup helper upload then
fails with "Read-only file system", the terminal shell exits before printing
its end marker (TimeoutError after 60 s), and the old sidecar failure matcher
reported that as "插件文件校验未通过" because the log contains "im.elf".
"""
from __future__ import annotations

import hashlib
import importlib.util
import re
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

APP_DIR = Path(__file__).resolve().parents[1]
RUNTIME_REPO = APP_DIR / "build" / "runtime" / "repo"


def _load_module(name: str, path: Path):
    spec = importlib.util.spec_from_file_location(name, path)
    mod = importlib.util.module_from_spec(spec)
    assert spec and spec.loader
    spec.loader.exec_module(mod)
    return mod


class FakeCameraTerminal:
    """Tiny BusyBox-service-terminal simulator for the nf10 helper upload."""

    def __init__(self, *, mounted: bool = False, dir_ok: bool = True, avail_kb: int = 15000,
                 mount_type: str = "tmpfs") -> None:
        self.mounted = mounted
        self.mount_type = mount_type
        self.dir_ok = dir_ok
        self.avail_kb = avail_kb
        self.calls: list[str] = []
        self.files: dict[str, bytearray] = {}
        self.readonly_errors: list[str] = []

    def _mounts(self) -> str:
        if not self.mounted:
            return ""
        return f"none /tmp_bt {self.mount_type} rw,size=16384k 0 0\n"

    def __call__(self, cmd: str, timeout: float = 15) -> str:
        cmd = cmd.strip()
        self.calls.append(cmd)
        if cmd == "/bin/busybox grep ' /tmp_bt ' /proc/mounts":
            return self._mounts()
        if cmd == "if [ -d /tmp_bt ]; then echo DIR_OK; fi":
            return "DIR_OK\n" if self.dir_ok else "\n"
        if cmd == "mount -t tmpfs -o size=16M none /tmp_bt":
            self.mounted = True
            self.mount_type = "tmpfs"
            return ""
        if cmd == "mount -o remount,size=16M /tmp_bt":
            return ""
        if cmd == "/bin/busybox df -k /tmp_bt 2>/dev/null || true":
            return ("Filesystem 1K-blocks Used Available Use% Mounted on\n"
                    f"none 16384 100 {self.avail_kb} 1% /tmp_bt\n")
        if cmd == ": > /tmp_bt/nf10h":
            if not self.mounted or self.mount_type != "tmpfs":
                self.readonly_errors.append(cmd)
                return "ash: can't create /tmp_bt/nf10h: Read-only file system\n"
            self.files["/tmp_bt/nf10h"] = bytearray()
            return ""
        m = re.fullmatch(r"echo -ne '((?:\\x[0-9a-f]{2})+)' >> /tmp_bt/nf10h", cmd)
        if m:
            if not self.mounted or self.mount_type != "tmpfs":
                self.readonly_errors.append(cmd)
                raise TimeoutError("service terminal printed no end marker")
            self.files["/tmp_bt/nf10h"].extend(
                bytes(int(h, 16) for h in re.findall(r"\\x([0-9a-f]{2})", m.group(1)))
            )
            return ""
        if cmd == "/bin/busybox chmod 755 /tmp_bt/nf10h":
            return ""
        if cmd == "/bin/busybox md5sum /tmp_bt/nf10h":
            data = bytes(self.files.get("/tmp_bt/nf10h", b""))
            return f"{hashlib.md5(data).hexdigest()}  /tmp_bt/nf10h\n"
        raise AssertionError(f"unexpected camera command: {cmd!r}")


class TmpfsGuardTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        path = RUNTIME_REPO / "tools" / "camera_dump" / "nf10_backup.py"
        assert path.is_file(), f"missing staged patched nf10_backup.py: {path}"
        cls.nf10 = _load_module("_a7r3_test_nf10_backup", path)
        cls.elf = b"\x7fELF" + bytes(range(1, 90))

    def test_unmounted_tmpbt_is_mounted_before_upload(self) -> None:
        sh = FakeCameraTerminal(mounted=False)
        self.nf10.upload_helper(sh, self.elf)
        mount_at = sh.calls.index("mount -t tmpfs -o size=16M none /tmp_bt")
        create_at = sh.calls.index(": > /tmp_bt/nf10h")
        self.assertLess(mount_at, create_at)
        self.assertEqual(sh.readonly_errors, [])
        self.assertEqual(bytes(sh.files["/tmp_bt/nf10h"]), self.elf)
        # Only /tmp_bt is touched; the helper upload never writes /etc or NAND.
        self.assertFalse(any("/etc/" in c or "/dev/nflasha" in c for c in sh.calls))

    def test_existing_tmpfs_is_remounted_not_remounted_as_tmpfs(self) -> None:
        sh = FakeCameraTerminal(mounted=True)
        self.nf10.upload_helper(sh, self.elf)
        self.assertIn("mount -o remount,size=16M /tmp_bt", sh.calls)
        self.assertNotIn("mount -t tmpfs -o size=16M none /tmp_bt", sh.calls)
        self.assertEqual(sh.readonly_errors, [])
        self.assertEqual(bytes(sh.files["/tmp_bt/nf10h"]), self.elf)

    def test_non_tmpfs_mount_refuses_before_any_write(self) -> None:
        sh = FakeCameraTerminal(mounted=True, mount_type="squashfs")
        with self.assertRaises(RuntimeError) as ctx:
            self.nf10.upload_helper(sh, self.elf)
        self.assertIn("不是 tmpfs", str(ctx.exception))
        self.assertFalse(any("nf10h" in c for c in sh.calls))

    def test_missing_tmpbt_directory_refuses_before_any_write(self) -> None:
        sh = FakeCameraTerminal(mounted=False, dir_ok=False)
        with self.assertRaises(RuntimeError) as ctx:
            self.nf10.upload_helper(sh, self.elf)
        self.assertIn("/tmp_bt 目录不存在", str(ctx.exception))
        self.assertNotIn("mount -t tmpfs -o size=16M none /tmp_bt", sh.calls)
        self.assertFalse(any("nf10h" in c for c in sh.calls))

    def test_low_tmpfs_space_refuses_before_any_write(self) -> None:
        sh = FakeCameraTerminal(mounted=True, avail_kb=10)
        with self.assertRaises(RuntimeError) as ctx:
            self.nf10.upload_helper(sh, self.elf)
        self.assertIn("可用内存空间不足", str(ctx.exception))
        self.assertFalse(any("nf10h" in c for c in sh.calls))


class PreloadRamStageGuardTests(unittest.TestCase):
    def test_ram_stage_calls_tmpfs_guard_before_writing(self) -> None:
        path = RUNTIME_REPO / "tools" / "camera_dump" / "preload_write.py"
        mod = _load_module("_a7r3_test_preload_write", path)
        tmp = tempfile.TemporaryDirectory(prefix="a7r3-preload-test-")
        self.addCleanup(tmp.cleanup)
        lib = Path(tmp.name) / "lib.so"
        lib.write_bytes(b"TEST-LIB")

        class StopHere(Exception):
            pass

        calls: list[tuple] = []

        def fake_guard(sh, need):
            calls.append((sh, need))
            raise StopHere()

        fake_nf10 = types.SimpleNamespace(ensure_tmpfs_ready=fake_guard)
        sh = object()
        mod.LIB = lib
        mod.LIB_SHA = hashlib.sha256(b"TEST-LIB").hexdigest()
        with mock.patch.dict(sys.modules, {"nf10_backup": fake_nf10}):
            with self.assertRaises(StopHere):
                mod.run_stage(sh, "ram")
        self.assertEqual(len(calls), 1)
        self.assertIs(calls[0][0], sh)
        self.assertGreaterEqual(calls[0][1], 65536)

    def test_installer_reads_nflasha5_only_after_tmpfs_guard(self) -> None:
        path = RUNTIME_REPO / "tools" / "install_persistent_entry.py"
        text = path.read_text(encoding="utf-8")
        guard_at = text.index("nf10_backup.ensure_tmpfs_ready(sh, 65536)")
        mounts_at = text.index('mounts = sh("/bin/busybox cat /proc/mounts', guard_at)
        self.assertLess(guard_at, mounts_at)


class FakeRamTerminal:
    """Simulated camera terminal for the RAM-only preload upload."""

    RAM = "/tmp_bt/a7r3pre_test.so"

    def __init__(self, fail_at_chunk: int | None = None) -> None:
        self.fail_at_chunk = fail_at_chunk
        self.appends = 0
        self.calls: list[str] = []
        self.files: dict[str, bytearray] = {}

    def __call__(self, cmd: str, timeout: float = 15) -> str:
        cmd = cmd.strip()
        self.calls.append(cmd)
        if cmd == f": > {self.RAM}":
            self.files[self.RAM] = bytearray()
            return ""
        m = re.fullmatch(r"echo -ne '((?:\\x[0-9a-f]{2})+)' >> " + re.escape(self.RAM), cmd)
        if m:
            self.appends += 1
            if self.fail_at_chunk is not None and self.appends == self.fail_at_chunk:
                raise TimeoutError("Service terminal command timed out after 60s")
            self.files[self.RAM].extend(
                bytes(int(h, 16) for h in re.findall(r"\\x([0-9a-f]{2})", m.group(1)))
            )
            return ""
        if cmd == f"/bin/busybox md5sum {self.RAM}":
            data = bytes(self.files.get(self.RAM, b""))
            return f"{hashlib.md5(data).hexdigest()}  {self.RAM}\n"
        if cmd == f"LD_PRELOAD={self.RAM} /bin/busybox echo PRELOAD_OK":
            return "PRELOAD_OK\n"
        if cmd == f"/bin/busybox rm -f {self.RAM}":
            self.files.pop(self.RAM, None)
            return ""
        raise AssertionError(f"unexpected camera command: {cmd!r}")


class PreloadRamUploadRetryTests(unittest.TestCase):
    def _run(self, sh):
        path = RUNTIME_REPO / "tools" / "camera_dump" / "preload_write.py"
        mod = _load_module("_a7r3_test_preload_write_retry", path)
        tmp = tempfile.TemporaryDirectory(prefix="a7r3-preload-retry-")
        self.addCleanup(tmp.cleanup)
        lib = Path(tmp.name) / "lib.so"
        lib.write_bytes(b"TEST-LIB")
        mod.LIB = lib
        mod.LIB_SHA = hashlib.sha256(b"TEST-LIB").hexdigest()
        fake_nf10 = types.SimpleNamespace(ensure_tmpfs_ready=lambda sh, n: None)
        with mock.patch.dict(sys.modules, {"nf10_backup": fake_nf10}):
            return mod.run_stage(sh, "ram")

    def test_ram_upload_restarts_from_scratch_after_timeout(self) -> None:
        sh = FakeRamTerminal(fail_at_chunk=1)
        result = self._run(sh)
        self.assertTrue(result["ram_md5_ok"])
        self.assertEqual(result["ram_run_output"], "PRELOAD_OK")
        self.assertEqual(result["ram_upload_attempts"], 2)
        # The retry truncates the RAM file again and only ever touches /tmp_bt.
        self.assertEqual(sh.calls.count(f": > {sh.RAM}"), 2)
        self.assertFalse(any("/etc/" in c or "/dev/nflasha" in c for c in sh.calls))

    def test_ram_upload_gives_up_after_three_timeouts(self) -> None:
        class AlwaysFailing(FakeRamTerminal):
            def __call__(self, cmd: str, timeout: float = 15) -> str:
                self.calls.append(cmd.strip())
                if cmd.strip() == f": > {self.RAM}":
                    return ""
                raise TimeoutError("Service terminal command timed out after 60s")

        sh = AlwaysFailing()
        with self.assertRaises(TimeoutError):
            self._run(sh)
        self.assertEqual(sh.calls.count(f": > {sh.RAM}"), 3)


class TerminalShellResyncTests(unittest.TestCase):
    def test_timeout_resyncs_terminal_without_retrying_command(self) -> None:
        path = RUNTIME_REPO / "tools" / "ram_loader" / "terminal_shell.py"
        mod = _load_module("_a7r3_test_terminal_shell", path)

        class SilentTerminal:
            def __init__(self) -> None:
                self.writes: list[bytes] = []

            def writeTerminal(self, data: bytes) -> None:
                self.writes.append(bytes(data))

            def readTerminal(self) -> bytes:
                return b""

        dev = SilentTerminal()
        with self.assertRaises(TimeoutError):
            mod.shell_command(dev, "echo TEST", timeout=0.2)
        self.assertEqual(dev.writes.count(b"\x03"), 2)
        self.assertEqual(dev.writes.count(b"\n"), 2)
        self.assertIn(b"echo TEST", b"".join(dev.writes))


class SidecarFailureClassificationTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        path = RUNTIME_REPO / "desktop" / "backend" / "sidecar.py"
        assert path.is_file(), f"missing staged patched sidecar.py: {path}"
        cls.sidecar = _load_module("_a7r3_test_sidecar", path)

    def test_readonly_tmpbt_is_not_reported_as_plugin_verification_failure(self) -> None:
        log = (
            "[+] 本地入口库校验通过: C:\\Users\\x\\a7r3_loader_preload.so (sha256=bdc0cf60...)\n"
            "  im.elf (PID=158) : 未加载 (需冷重启)\n"
            "[*] 步骤 1/4: 完整读回备份 /dev/nflasha10（仅写 /tmp_bt 内存，零闪存写入）...\n"
            "Traceback (most recent call last):\n"
            "  File \"tools/install_persistent_entry.py\", line 357, in cmd_install\n"
            "    nf10_backup.upload_helper(sh, helper.read_bytes())\n"
            "TimeoutError: Service terminal command timed out after 60s "
            "(cmd=': > /tmp_bt/nf10h', tail='ash: can\\'t create /tmp_bt/nf10h: Read-only file system')\n"
        )
        failure = self.sidecar.explain_failure(log)
        self.assertEqual(failure["title"], "相机临时内存不可写（/tmp_bt 未就绪）")
        self.assertNotIn("插件文件校验", failure["title"] + failure["reason"])

    def test_log_with_im_elf_does_not_trigger_plugin_pattern(self) -> None:
        log = (
            "/etc/A7R3PRE.SO : 缺失\n"
            "/etc/ld.so.preload : 缺失\n"
            "im.elf (PID=158) : 未加载 (需冷重启)\n"
            "TimeoutError: Service terminal command timed out after 60s\n"
        )
        failure = self.sidecar.explain_failure(log)
        self.assertEqual(failure["title"], "相机响应超时")

    def test_plain_status_log_with_im_elf_is_not_a_plugin_error(self) -> None:
        failure = self.sidecar.explain_failure("im.elf (PID=158) : 未加载 (需冷重启)")
        self.assertNotEqual(failure["title"], "插件文件校验未通过")
        self.assertEqual(failure["title"], "操作未成功")

    def test_real_bad_elf_is_still_reported_as_plugin_failure(self) -> None:
        for text in (
            "AssertionError: not ELF",
            "AssertionError: not ELF32 little-endian",
            "RuntimeError: 内核模块不是有效 ELF: foo.ko",
            "SHA-256 不一致: got=abc expected=def",
        ):
            failure = self.sidecar.explain_failure(text)
            self.assertEqual(failure["title"], "插件文件校验未通过", text)


if __name__ == "__main__":
    unittest.main(verbosity=2)
