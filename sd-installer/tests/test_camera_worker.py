from __future__ import annotations

import json
import os
import shutil
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from PySide6.QtCore import QCoreApplication, QTimer

from app.core import runtime
from app.core.camera_worker import CameraWorker
from app.ui.main_window import extract_camera_summary

FAKE_SIDECAR = r'''
import json, sys
for line in sys.stdin:
    line = line.strip()
    if not line:
        continue
    req = json.loads(line)
    params = req.get("params") or {}
    action = params.get("action", "")
    print(json.dumps({"type": "event", "event": "ready", "data": {"methods": ["persistent_entry"]}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "  /etc/A7R3PRE.SO   : 已就绪 (最新 md5=abc)"}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "  /etc/ld.so.preload: 已启用 (md5=def, 内容='/etc/A7R3PRE.SO\\n')"}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "  /etc/a7r3_off     : 不存在 (正常)"}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "  /dev/nflasha5 64B : 全零 (WBI 已禁用，正常)"}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "  im.elf (PID=158)  : 已加载当前版本"}}), flush=True)
    print(json.dumps({"type": "event", "event": "log", "data": {"line": "PARAMS " + json.dumps(params, ensure_ascii=False)}}), flush=True)
    if action == "restore":
        print(json.dumps({"type": "event", "event": "log", "data": {"line": "ERROR in persistent_entry: simulated camera failure"}}), flush=True)
        print(json.dumps({"id": req.get("id"), "type": "response", "ok": True, "result": {
            "exit_code": 2, "action": action, "output_tail": "simulated tail",
            "failure": {"title": "相机未连接", "reason": "未检测到有效主进程", "suggestion": "检查数据线"}}}), flush=True)
    else:
        print(json.dumps({"id": req.get("id"), "type": "response", "ok": True, "result": {
            "exit_code": 0, "action": action, "output_tail": "done"}}), flush=True)
    break
'''


class CameraWorkerTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.app = QCoreApplication.instance() or QCoreApplication([])

    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="a7r3-camtest-"))
        self.root = self.tmp / "root"
        self.backup = self.tmp / "backups"
        (self.root / "desktop" / "backend").mkdir(parents=True)
        self.script = self.root / "desktop" / "backend" / "sidecar.py"
        self.script.write_text(FAKE_SIDECAR, encoding="utf-8")

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _run(self, action: str, **params) -> tuple[dict | None, str | None, list[str]]:
        done: dict = {"result": None, "error": None}
        loop = self.app
        worker = CameraWorker()
        logs: list[str] = []
        loop_guard = {"ticks": 0}

        def stop_finished(result: dict) -> None:
            done["result"] = result
            worker_thread_quit(worker)

        def stop_failed(message: str) -> None:
            done["error"] = message
            worker_thread_quit(worker)

        poll = QTimer()
        poll.setInterval(20)

        def tick() -> None:
            loop_guard["ticks"] += 1
            if loop_guard["ticks"] > 500 and done["result"] is None and done["error"] is None:
                done["error"] = "test timeout"
                poll.stop()
                loop.quit()

        poll.timeout.connect(tick)
        poll.start()
        worker.log.connect(logs.append)
        worker.finished.connect(stop_finished)
        worker.failed.connect(stop_failed)

        def worker_thread_quit(_worker=None) -> None:
            poll.stop()
            QTimer.singleShot(0, loop.quit)

        with mock.patch.object(runtime, "worker_executable", return_value=self.tmp / "missing.exe"), \
                mock.patch.object(runtime, "worker_script", return_value=self.script), \
                mock.patch.object(runtime, "worker_root", return_value=self.root), \
                mock.patch.object(runtime, "data_dir", return_value=self.tmp), \
                mock.patch.object(runtime, "camera_backup_root", return_value=self.backup):
            worker.run(action, **params)
            loop.exec()
        return done["result"], done["error"], logs

    def test_install_request_is_bridged_with_authorization_flags(self) -> None:
        result, error, logs = self._run(
            "install", approved_flash=True, skip_backup=True, reboot=True, restore_after=True,
        )
        self.assertIsNone(error)
        self.assertIsNotNone(result)
        self.assertEqual(result["exit_code"], 0)
        joined = "\n".join(logs)
        self.assertIn("PARAMS", joined)
        self.assertIn('"approved_flash": true', joined)
        self.assertIn('"skip_backup": true', joined)
        self.assertIn('"reboot": true', joined)
        self.assertIn("全零", joined)
        summary = extract_camera_summary(logs)
        self.assertEqual(len(summary), 5)
        self.assertTrue(any("/etc/A7R3PRE.SO" in s and "已就绪" in s for s in summary))

    def test_nonzero_exit_surfaces_actionable_failure(self) -> None:
        result, error, logs = self._run("restore", approved_flash=True)
        self.assertIsNone(result)
        self.assertIsNotNone(error)
        self.assertIn("退出码 2", error)
        self.assertIn("相机未连接", error)

    def test_check_is_not_given_flash_permission_by_default(self) -> None:
        result, error, logs = self._run("check")
        self.assertIsNone(error)
        self.assertIsNotNone(result)
        joined = "\n".join(logs)
        self.assertIn('"approved_flash": false', joined)
        self.assertIn('"action": "check"', joined)

    def test_unknown_action_is_rejected_without_starting_process(self) -> None:
        worker = CameraWorker()
        errors: list[str] = []
        worker.failed.connect(errors.append)
        worker.run("format_disk")
        self.assertEqual(len(errors), 1)
        self.assertIn("未知相机操作", errors[0])

    def test_summary_parser_keeps_last_five_status_lines(self) -> None:
        lines = [
            "  /etc/A7R3PRE.SO   : 缺失",
            "noise",
            "  /etc/ld.so.preload: 缺失",
            "  /etc/a7r3_off     : 不存在 (正常)",
            "  /dev/nflasha5 64B : 全零 (WBI 已禁用，正常)",
            "  im.elf (PID=158)  : 未加载 (需冷重启)",
            "  /etc/A7R3PRE.SO   : 已就绪 (最新 md5=abc)",
            "  /etc/ld.so.preload: 已启用 (md5=def, 内容='/etc/A7R3PRE.SO\\n')",
        ]
        summary = extract_camera_summary(lines)
        self.assertEqual(len(summary), 5)
        self.assertTrue(any("已就绪" in s for s in summary))
        self.assertTrue(any("已启用" in s for s in summary))


if __name__ == "__main__":
    unittest.main(verbosity=2)
