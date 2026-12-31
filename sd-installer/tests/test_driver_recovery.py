"""Regression tests for real-camera driver binding recovery (v0.2.2)."""
from __future__ import annotations

import importlib.util
import sys
import tempfile
import types
import unittest
from pathlib import Path
from unittest import mock

APP_DIR = Path(__file__).resolve().parents[1]
RUNTIME_REPO = APP_DIR / "build" / "runtime" / "repo"


def _dev(pid: int, service: str = "", status: str = "OK", present: bool = True) -> dict:
    return {
        "vid": 0x054C,
        "pid": pid,
        "instance_id": f"USB\\VID_054C&PID_{pid:04X}\\TEST",
        "status": status,
        "status_upper": status.upper(),
        "present": present,
        "class_name": "",
        "friendly_name": "",
        "service": service,
        "service_lower": service.lower(),
    }


class FakeTime:
    def __init__(self) -> None:
        self.now = 1000.0

    def time(self) -> float:
        return self.now

    def sleep(self, seconds: float) -> None:
        self.now += max(0.0, float(seconds))


class DriverRecoveryTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="a7r3-driver-test-")
        self.addCleanup(self.tmp.cleanup)
        self.dummy_exe = Path(self.tmp.name) / "wdi-simple.exe"
        self.dummy_exe.write_bytes(b"dummy")
        source = RUNTIME_REPO / "tools" / "win_usb_driver.py"
        self.assertTrue(source.is_file(), f"missing patched runtime driver: {source}")
        spec = importlib.util.spec_from_file_location("_a7r3_test_win_usb_driver", source)
        self.mod = importlib.util.module_from_spec(spec)
        assert spec and spec.loader
        spec.loader.exec_module(self.mod)
        self.mod.require_admin = lambda *a, **k: None
        self.mod.WDI_SIMPLE_EXE = self.dummy_exe
        self.mod._HIDDEN_SUBPROCESS_KW = {}
        self.mod.time = FakeTime()
        self.mod._device_problem_code = lambda _inst: 39

    def _run_install(self, state: dict, on_wdi) -> int:
        self.mod.list_sony_pnp_devices = lambda present_only=True: list(state["devs"])

        def fake_run(cmd, **kwargs):
            state.setdefault("calls", []).append(list(cmd))
            if cmd and str(cmd[0]).lower().endswith("wdi-simple.exe"):
                pid = int(cmd[cmd.index("--pid") + 1], 16)
                state.setdefault("wdi", []).append(pid)
                return on_wdi(pid, cmd)
            return types.SimpleNamespace(returncode=0, stdout="", stderr="")

        with mock.patch.object(self.mod.subprocess, "run", side_effect=fake_run):
            return self.mod.install_libusb0_for_pid(0x054C, 0x0336, "Sony Service Mode (Temp libusb)")

    def test_target_switches_from_service_mode_to_msc_during_install(self) -> None:
        state = {"devs": [_dev(0x0336, "", "OK")]}

        def on_wdi(pid: int, cmd: list[str]):
            if pid == 0x0336:
                # Camera leaves Service Mode while wdi-simple is running.
                state["devs"] = [_dev(0x0BFF, "", "OK")]
            elif pid == 0x0BFF:
                state["devs"] = [_dev(0x0BFF, "libusb0", "OK")]
            return types.SimpleNamespace(returncode=0, stdout="wdi-ok", stderr="")

        bound = self._run_install(state, on_wdi)
        self.assertEqual(bound, 0x0BFF)
        self.assertEqual(state["wdi"], [0x0336, 0x0BFF])
        wdi_cmds = [c for c in state["calls"] if str(c[0]).lower().endswith("wdi-simple.exe")]
        self.assertEqual(wdi_cmds[0][wdi_cmds[0].index("--timeout") + 1], "60000")

    def test_same_pid_binds_after_driver_install(self) -> None:
        state = {"devs": [_dev(0x0336, "", "Error")]}

        def on_wdi(pid: int, cmd: list[str]):
            state["devs"] = [_dev(0x0336, "libusb0", "OK")]
            return types.SimpleNamespace(returncode=0, stdout="", stderr="")

        bound = self._run_install(state, on_wdi)
        self.assertEqual(bound, 0x0336)
        self.assertEqual(state["wdi"], [0x0336])

    def test_persistent_unbound_retries_and_reports_problem_code(self) -> None:
        state = {"devs": [_dev(0x0336, "", "Error")]}

        def on_wdi(pid: int, cmd: list[str]):
            return types.SimpleNamespace(returncode=0, stdout="installed package", stderr="")

        with self.assertRaises(RuntimeError) as ctx:
            self._run_install(state, on_wdi)
        text = str(ctx.exception)
        self.assertIn("ProblemCode=39", text)
        self.assertIn("0x054c:0x0336", text)
        self.assertEqual(len(state["wdi"]), 3)

    def test_wdi_nonzero_exit_is_reported(self) -> None:
        state = {"devs": [_dev(0x0336, "", "OK")]}

        def on_wdi(pid: int, cmd: list[str]):
            return types.SimpleNamespace(returncode=1, stdout="boom", stderr="err")

        with self.assertRaises(RuntimeError) as ctx:
            self._run_install(state, on_wdi)
        self.assertIn("exit=", str(ctx.exception))
        self.assertIn("boom", str(ctx.exception))
        self.assertEqual(len(state["wdi"]), 1)

    def test_service_mode_callback_clears_seen_pid_on_mode_change(self) -> None:
        self.mod.list_sony_pnp_devices = lambda present_only=True: [_dev(0x0336, "", "OK")]
        self.mod.is_windows = lambda: True
        self.mod.is_admin = lambda: True
        self.mod.install_libusb0_for_pid = lambda *a, **k: 0x0BFF
        seen: set[int] = set()
        with self.assertRaises(RuntimeError) as ctx:
            self.mod.ensure_service_mode_driver_ready(seen)
        self.assertIn("Service Mode 切换到", str(ctx.exception))
        self.assertNotIn(0x0336, seen)

    def test_service_mode_callback_clears_seen_pid_on_install_error(self) -> None:
        self.mod.list_sony_pnp_devices = lambda present_only=True: [_dev(0x0336, "", "OK")]
        self.mod.is_windows = lambda: True
        self.mod.is_admin = lambda: True

        def boom(*a, **k):
            raise RuntimeError("driver install failed")

        self.mod.install_libusb0_for_pid = boom
        seen: set[int] = set()
        with self.assertRaises(RuntimeError):
            self.mod.ensure_service_mode_driver_ready(seen)
        self.assertNotIn(0x0336, seen)


class SessionRetryTests(unittest.TestCase):
    def setUp(self) -> None:
        for p in (RUNTIME_REPO / "tools", RUNTIME_REPO / "tools" / "camera_dump",
                  RUNTIME_REPO / "tools" / "vendor"):
            if str(p) not in sys.path:
                sys.path.insert(0, str(p))
        spec = importlib.util.spec_from_file_location(
            "_a7r3_test_installer", RUNTIME_REPO / "tools" / "install_persistent_entry.py"
        )
        self.inst = importlib.util.module_from_spec(spec)
        assert spec and spec.loader
        spec.loader.exec_module(self.inst)

    def test_session_wrapper_retries_after_timeout_and_rebinds(self) -> None:
        calls: list[str] = []

        def fake_open(force=False, on_wait_senser=None, **kw):
            calls.append("open")
            if calls.count("open") == 1:
                raise RuntimeError("Timed out waiting for Service Mode (25s)")
            return ("ctx", "backend", "sh")

        import win_usb_driver
        original_rebind = win_usb_driver.ensure_camera_driver_for_entry
        win_usb_driver.ensure_camera_driver_for_entry = lambda: calls.append("rebind")
        self.inst._orig_open_service_session = fake_open
        try:
            with mock.patch.object(self.inst.time, "sleep", lambda _s: None):
                result = self.inst._open_service_session_guarded(on_wait_senser=lambda: None)
        finally:
            win_usb_driver.ensure_camera_driver_for_entry = original_rebind
        self.assertEqual(result, ("ctx", "backend", "sh"))
        self.assertEqual(calls, ["open", "rebind", "open"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
