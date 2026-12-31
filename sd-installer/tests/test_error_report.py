"""Tests for the automatic error-reporting client (v0.3.6)."""
from __future__ import annotations

import hashlib
import importlib.util
import json
import os
import sys
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from app.core import error_report, runtime
from app.core.error_report import (
    ReportPermanentError,
    ReportRetryLater,
    ReportTemporaryError,
    build_report,
    collect_camera_info,
    collect_machine_info,
    enqueue_report,
    flush_pending,
    pending_dir,
    redact_text,
    report_url,
)

APP_DIR = Path(__file__).resolve().parents[1]
BACKEND_ER = APP_DIR.parent / "lut_repo_app" / "er_core.py"


class ErrorReportTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="a7r3-er-test-"))
        self.addCleanup(lambda: __import__("shutil").rmtree(self.tmp, ignore_errors=True))
        self.logs = self.tmp / "logs"
        self.logs.mkdir(parents=True)
        (self.logs / "app.log").write_text(
            "2026-12-30 01:00:00 INFO start C:\\Users\\alice\\AppData\\Local\\x\n"
            "sharecode=LR7RR62PQS token=abc123 secret stuff\n"
            "er_live_TESTKEY0000000000000000000000\n",
            encoding="utf-8",
        )
        self.patches = [
            mock.patch.object(runtime, "data_dir", return_value=self.tmp),
            mock.patch.object(runtime, "log_dir", return_value=self.logs),
            mock.patch.object(runtime, "test_mode_enabled", return_value=False),
            mock.patch.dict(os.environ, {}, clear=False),
        ]
        for p in self.patches:
            p.start()
            self.addCleanup(p.stop)
        os.environ.pop("A7R3_SD_DISABLE_ERROR_REPORT", None)
        error_report.set_enabled(True)
        error_report._REPORT_COUNT = 0
        error_report._RECENT_FINGERPRINTS.clear()
        error_report._CAMERA_INFO.update({"connected": False, "model": "", "firmware": "", "build": "",
                                          "serial": "", "usb_pid": "", "usb_mode": "", "driver": ""})

    def test_merged_production_endpoint_is_configured(self) -> None:
        self.assertEqual(
            runtime.ERROR_REPORT_URL,
            "https://a7r3-lut-repo.app.workbuddy.host/?sharecode=LR7RR62PQS"
            "&x=https%3A%2F%2Fa7r3-lut-repo.app.workbuddy.host%7CLR7RR62PQS:",
        )
        self.assertEqual(runtime.ERROR_REPORT_INGEST_KEY,
                         os.environ.get("A7R3_ERROR_REPORT_INGEST_KEY", "").strip())
        url = report_url()
        self.assertEqual(
            url,
            runtime.ERROR_REPORT_URL + "/api/v1/error-reports",
        )
        with mock.patch.object(runtime, "ERROR_REPORT_URL", "https://example.test/api/"):
            self.assertEqual(report_url(), "https://example.test/api/api/v1/error-reports")

    def test_build_report_is_accepted_by_real_backend_validator(self) -> None:
        report = build_report(
            kind="camera_operation_failed",
            message="TimeoutError: Service terminal command timed out after 60s "
                    "(cmd=': > /tmp_bt/nf10h') in C:\\Users\\alice\\AppData\\Local\\app.log",
            component="camera_worker", stage="camera_install", code="CAMERA_TIMEOUT",
            exc_type="TimeoutError", user_facing_title="相机操作失败",
            traceback_text="File C:\\Users\\alice\\x.py\nsharecode=LR7RR62PQS\nTimeoutError",
            extra_log="worker: C:\\Users\\alice\\Temp\\out.log token=abc123\nline2",
            context={"view": "camera", "action": "persistent_entry.install",
                     "password": "should-redact", "nested": {"token": "secret-token"},
                     "memory_plugin_version": "3.4", "upstream": {"main_commit": "0586279"}},
        )
        # Redaction before upload.
        dumped = json.dumps(report, ensure_ascii=False)
        self.assertNotIn("alice", dumped)
        self.assertNotIn("LR7RR62PQS", dumped)
        self.assertNotIn("abc123", dumped)
        self.assertNotIn("should-redact", dumped)
        self.assertNotIn("secret-token", dumped)
        self.assertNotIn("er_live_TESTKEY0000000000000000000000", dumped)
        self.assertIn("C:\\Users\\<USER>", report["error"]["message"])
        self.assertEqual(report["error"]["kind"], "camera_operation_failed")
        self.assertEqual(report["app"]["name"], "A7R3-SD-Installer")
        self.assertEqual(report["app"]["version"], runtime.APP_VERSION)
        self.assertEqual(report["schema_version"], 1)
        self.assertEqual(len(report["report_id"]), 36)
        self.assertTrue(report["logs"]["text"])
        self.assertLessEqual(len(json.dumps(report, ensure_ascii=False).encode("utf-8")), 512 * 1024)
        if not BACKEND_ER.is_file():
            self.skipTest("merged lut_repo_app/er_core.py not present")
        spec = importlib.util.spec_from_file_location("_merged_er_core", BACKEND_ER)
        assert spec and spec.loader
        er_core = importlib.util.module_from_spec(spec)
        spec.loader.exec_module(er_core)
        validated = er_core.validate_report(report)  # must not raise
        self.assertEqual(validated["error"]["kind"], "camera_operation_failed")
        self.assertEqual(validated["app"]["install_id"], report["app"]["install_id"])

    def test_machine_and_camera_fields(self) -> None:
        machine = collect_machine_info()
        for key in ("os_name", "os_version", "architecture", "hostname", "cpu", "screen",
                    "locale", "timezone", "admin", "cpu_cores", "total_ram_mb"):
            self.assertIn(key, machine)
        self.assertTrue(machine["os_name"])
        self.assertTrue(machine["architecture"])
        error_report.update_camera_info("检测到机身型号信息: ILCE-7RM3 (build 37113_08.2019110603)")
        error_report.update_camera_info("0x054C:0x0336 已绑定临时 libusb-win32 驱动")
        error_report.update_camera_info("serial: S01-ABC1234")
        cam = collect_camera_info()
        self.assertTrue(cam["connected"])
        self.assertEqual(cam["model"], "ILCE-7RM3")
        self.assertEqual(cam["firmware"], "v3.10")
        self.assertEqual(cam["build"], "37113_08.2019110603")
        self.assertEqual(cam["usb_pid"], "0336")
        self.assertEqual(cam["usb_mode"], "service")
        self.assertEqual(cam["driver"], "libusb0")
        self.assertEqual(cam["serial"], "S01-ABC1234")

    def test_queue_flush_success_failure_and_rate_limit(self) -> None:
        r1 = build_report(kind="other_error", message="one", component="gui")
        r2 = build_report(kind="other_error", message="two", component="gui")
        enqueue_report(r1)
        enqueue_report(r2)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 2)
        sent: list[dict] = []
        stats = flush_pending(lambda r: sent.append(r))
        self.assertEqual(stats["sent"], 2)
        self.assertEqual(len(sent), 2)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 0)

        # Temporary failure keeps the queued report for a later launch.
        r3 = build_report(kind="other_error", message="three", component="gui")
        enqueue_report(r3)

        def temp_fail(_r):
            raise ReportTemporaryError("offline")

        stats = flush_pending(temp_fail)
        self.assertEqual(stats["sent"], 0)
        self.assertEqual(stats["kept"], 1)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 1)
        stats = flush_pending(lambda r: {"ok": True})
        self.assertEqual(stats["sent"], 1)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 0)

        # Permanent 4xx rejection drops the file; 429 keeps it.
        r4 = build_report(kind="other_error", message="four", component="gui")
        enqueue_report(r4)

        def bad(_r):
            raise ReportPermanentError("HTTP 400")

        self.assertEqual(flush_pending(bad)["dropped"], 1)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 0)
        r5 = build_report(kind="other_error", message="five", component="gui")
        enqueue_report(r5)

        def limited(_r):
            raise ReportRetryLater(120)

        stats = flush_pending(limited)
        self.assertEqual(stats["kept"], 1)
        self.assertEqual(len(list(pending_dir().glob("*.json"))), 1)

    def test_report_error_dedupes_and_respects_disable(self) -> None:
        sent: list[dict] = []
        # The production ingest key is never committed; enable reporting for this
        # test with a synthetic key.
        with mock.patch.object(runtime, "ERROR_REPORT_INGEST_KEY", "er_live_TESTKEY0000000000000000000000"):
            rid = error_report.report_error("other_error", "unique-message-1", component="gui",
                                            background=False, client=lambda r: sent.append(r))
            self.assertIsNotNone(rid)
            self.assertEqual(len(sent), 1)
            rid2 = error_report.report_error("other_error", "unique-message-1", component="gui",
                                             background=False, client=lambda r: sent.append(r))
            self.assertIsNone(rid2)  # same fingerprint within 10 minutes
            error_report.set_enabled(False)
            rid3 = error_report.report_error("other_error", "unique-message-2", component="gui",
                                             background=False, client=lambda r: sent.append(r))
            self.assertIsNone(rid3)
            error_report.set_enabled(True)
            with mock.patch.dict(os.environ, {"A7R3_SD_DISABLE_ERROR_REPORT": "1"}):
                self.assertIsNone(error_report.report_error("other_error", "unique-message-3",
                                                            component="gui", background=False,
                                                            client=lambda r: sent.append(r)))

    def test_redaction_helpers(self) -> None:
        text = ("C:\\Users\\bob\\AppData\\Local\\A7R3SDTool\\logs\\app.log "
                "sharecode=ABCD1234 password=hunter2 X-App-Key: er_live_abcdef0123456789")
        out = redact_text(text)
        for secret in ("bob", "ABCD1234", "hunter2", "er_live_abcdef"):
            self.assertNotIn(secret, out)
        self.assertIn("<USER>", out)

    def test_exception_hook_reports_unhandled_exception(self) -> None:
        calls: list[dict] = []
        with mock.patch.object(error_report, "report_error",
                               side_effect=lambda *a, **k: calls.append({"args": a, **k})):
            old_hook = sys.excepthook
            try:
                # force a fresh install of the hooks for this test, restoring after
                error_report._HOOKS_INSTALLED = False
                error_report.install_exception_hooks()
                try:
                    raise ValueError("boom-test")
                except ValueError:
                    sys.excepthook(*sys.exc_info())
            finally:
                sys.excepthook = old_hook
                error_report._HOOKS_INSTALLED = False
        self.assertTrue(calls)
        self.assertEqual(calls[0]["args"][0], "unhandled_exception")
        self.assertIn("boom-test", calls[0]["args"][1])


if __name__ == "__main__":
    unittest.main(verbosity=2)
