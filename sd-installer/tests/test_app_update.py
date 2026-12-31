"""Tests for application self-update manifest, verification and download."""
from __future__ import annotations

import hashlib
import json
import tempfile
import threading
import unittest
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from app.core import app_update
from app.core import runtime


class _Handler(BaseHTTPRequestHandler):
    manifest: dict = {}
    exe: bytes = b""
    tamper = False

    def log_message(self, fmt, *args):
        return

    def do_GET(self):
        if self.path.startswith("/update.json"):
            body = json.dumps(self.manifest).encode("utf-8")
            ctype = "application/json"
        elif self.path.startswith("/release/new.exe"):
            body = self.exe + (b"X" if self.tamper else b"")
            ctype = "application/octet-stream"
        else:
            self.send_response(404)
            self.end_headers()
            return
        self.send_response(200)
        self.send_header("Content-Type", ctype)
        self.send_header("Content-Length", str(len(body)))
        self.end_headers()
        self.wfile.write(body)


class AppUpdateTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="a7r3-app-update-test-")
        self.addCleanup(self.tmp.cleanup)
        self.exe = b"FAKE-NEW-EXE-" * 100
        self.manifest = {
            "schema": 1,
            "version": "99.0.0",
            "exe_url": "/release/new.exe",
            "sha256": hashlib.sha256(self.exe).hexdigest(),
            "size_bytes": len(self.exe),
            "notes": "test release",
        }
        self.handler = type("H", (_Handler,), {"manifest": self.manifest, "exe": self.exe, "tamper": False})
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), self.handler)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.base = f"http://127.0.0.1:{self.server.server_address[1]}"

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()

    def test_version_compare(self) -> None:
        self.assertGreater(app_update.parse_version("0.3.1"), app_update.parse_version("0.3.0"))
        self.assertEqual(app_update.parse_version("v0.3.1"), (0, 3, 1))
        self.assertEqual(app_update.parse_version(""), (0,))

    def test_check_and_download_verified_update(self) -> None:
        info = app_update.check_for_app_update(f"{self.base}/update.json")
        self.assertTrue(info["available"])
        self.assertEqual(info["latest"], "99.0.0")
        self.assertTrue(info["exe_url"].startswith(self.base + "/release/new.exe"))
        downloaded = app_update.download_update(info, Path(self.tmp.name) / "dl")
        self.assertEqual(Path(downloaded["path"]).read_bytes(), self.exe)
        self.assertEqual(downloaded["sha256"], self.manifest["sha256"])

    def test_tampered_download_is_rejected(self) -> None:
        self.handler.tamper = True
        info = app_update.check_for_app_update(f"{self.base}/update.json")
        with self.assertRaises(app_update.AppUpdateError):
            app_update.download_update(info, Path(self.tmp.name) / "dl")
        self.handler.tamper = False

    def test_relative_url_keeps_sharecode(self) -> None:
        url = app_update._with_sharecode("https://host/release/x.exe", "https://host/update.json?sharecode=ABC")
        self.assertIn("sharecode=ABC", url)

    def test_current_version_is_not_available(self) -> None:
        self.handler.manifest = dict(self.manifest, version=runtime.APP_VERSION)
        info = app_update.check_for_app_update(f"{self.base}/update.json")
        self.assertFalse(info["available"])


if __name__ == "__main__":
    unittest.main(verbosity=2)
