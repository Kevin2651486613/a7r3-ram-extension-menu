"""Tests for the LUT workbench, reserved LUT repo client, and feature page."""
from __future__ import annotations

import hashlib
import json
import os
import tempfile
import threading
import unittest
import urllib.parse
from http.server import BaseHTTPRequestHandler, ThreadingHTTPServer
from pathlib import Path

from app.core import lut_repo, lut_tools, upstream_features
from app.core.sd_manager import SDCardManager


def cube_text() -> str:
    lines = ["LUT_3D_SIZE 2"]
    for b in (0.0, 1.0):
        for g in (0.0, 1.0):
            for r in (0.0, 1.0):
                lines.append(f"{r} {g} {b}")
    return "\n".join(lines) + "\n"


class LutToolsTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="a7r3-lut-test-")
        self.addCleanup(self.tmp.cleanup)
        self.root = Path(self.tmp.name)
        self.cubes = self.root / "input"
        self.cubes.mkdir()
        (self.cubes / "my_slog3_film.cube").write_text(cube_text(), encoding="utf-8")
        (self.cubes / "hlg_test.cube").write_text(cube_text(), encoding="utf-8")
        (self.cubes / "neutral.cube").write_text(cube_text(), encoding="utf-8")

    def test_detect_source_and_stage(self) -> None:
        self.assertEqual(lut_tools.detect_lut_source(self.cubes / "my_slog3_film.cube"), "slog3")
        self.assertEqual(lut_tools.detect_lut_source(self.cubes / "hlg_test.cube"), "hlg")
        self.assertEqual(lut_tools.detect_lut_source(self.cubes / "neutral.cube"), "std")
        found, skipped = lut_tools.collect_cube_files([self.cubes])
        self.assertEqual(len(found), 3)
        self.assertEqual(skipped, [])
        records = lut_tools.stage_cube_files(found, self.root / "staged")
        self.assertEqual({r["source"] for r in records}, {"slog3", "hlg", "std"})
        self.assertTrue((self.root / "staged" / "slog3" / "my_slog3_film.cube").is_file())
        override = lut_tools.stage_cube_files([self.cubes / "neutral.cube"], self.root / "override", source_override="slog2")
        self.assertEqual(override[0]["source"], "slog2")
        self.assertTrue((self.root / "override" / "slog2" / "neutral.cube").is_file())

    def test_build_custom_payload_install_and_rollback(self) -> None:
        pack = self.root / "custom-cubes.zplook"
        pack.write_bytes(lut_tools.ZPLOOK_MAGIC + b"pack-data")
        built = lut_tools.build_custom_lut_payload(pack, self.root / "payload")
        self.assertEqual(built["manifest"]["files"][0]["path"], "LUT/custom-cubes.zplook")
        card = self.root / "card"
        (card / "LUT").mkdir(parents=True)
        old = b"OLD-CUSTOM-PACK"
        (card / "LUT" / "custom-cubes.zplook").write_bytes(old)
        backups = self.root / "backups"
        manager = SDCardManager(self.root / "payload", backups, allow_test_targets=True, test_target=str(card))
        result = manager.install(str(card))
        self.assertEqual(result["updated"], 1)
        self.assertEqual((card / "LUT" / "custom-cubes.zplook").read_bytes(), pack.read_bytes())
        self.assertEqual((card / "LUT" / "custom-cubes.zplook").read_bytes()[:8], b"ZPLOOK01")
        restored = manager.rollback(result["backup_id"], str(card))
        self.assertEqual(restored["status"], "restored")
        self.assertEqual((card / "LUT" / "custom-cubes.zplook").read_bytes(), old)


class _RepoHandler(BaseHTTPRequestHandler):
    pack = b"ZPLOOK01" + b"repo-pack"
    manifest: dict = {}
    packs_all: list[dict] | None = None
    tamper = False

    def log_message(self, fmt, *args):
        return

    def do_GET(self):
        if self.path.startswith("/api/v1/lut/packs"):
            if self.packs_all is not None:
                parsed = urllib.parse.urlsplit(self.path)
                query = urllib.parse.parse_qs(parsed.query)
                page = max(1, int((query.get("page") or ["1"])[0]))
                page_size = max(1, min(48, int((query.get("page_size") or ["24"])[0])))
                start = (page - 1) * page_size
                body = json.dumps({
                    "schema": 1, "total": len(self.packs_all), "page": page,
                    "page_size": page_size,
                    "packs": self.packs_all[start:start + page_size],
                }).encode("utf-8")
            else:
                body = json.dumps(self.manifest).encode("utf-8")
            ctype = "application/json"
        elif self.path == "/files/demo.zplook":
            body = self.pack + (b"X" if self.tamper else b"")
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


class LutRepoTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = tempfile.TemporaryDirectory(prefix="a7r3-lut-repo-test-")
        self.addCleanup(self.tmp.cleanup)
        pack = b"ZPLOOK01" + b"repo-pack"
        self.manifest = {
            "schema": 1,
            "packs": [{
                "id": "demo", "name": "Demo Pack", "author": "Tester",
                "description": "demo", "format": "zplook", "source": "std",
                "download_url": "/files/demo.zplook",
                "sha256": hashlib.sha256(pack).hexdigest(),
                "size_bytes": len(pack), "version": "1.0",
                "download_count": 3,
            }],
        }
        handler = type("Handler", (_RepoHandler,), {"pack": pack, "manifest": self.manifest, "tamper": False})
        self.handler = handler
        self.server = ThreadingHTTPServer(("127.0.0.1", 0), handler)
        self.thread = threading.Thread(target=self.server.serve_forever, daemon=True)
        self.thread.start()
        self.base = f"http://127.0.0.1:{self.server.server_address[1]}"

    def tearDown(self) -> None:
        self.server.shutdown()
        self.server.server_close()

    def test_list_and_download_verified_pack(self) -> None:
        client = lut_repo.LutRepositoryClient(self.base)
        packs = client.list_packs()
        self.assertEqual(len(packs), 1)
        self.assertEqual(packs[0]["id"], "demo")
        self.assertEqual(packs[0]["download_count"], 3)
        self.assertTrue(packs[0]["download_url"].endswith("/files/demo.zplook"))
        info = client.download_pack(packs[0], Path(self.tmp.name) / "dl")
        self.assertEqual(info["format"], "zplook")
        self.assertTrue(Path(info["path"]).is_file())
        self.assertEqual(Path(info["path"]).read_bytes()[:8], b"ZPLOOK01")

    def test_list_all_packs_fetches_every_page_with_download_count(self):
        self.handler.packs_all = [
            {
                "id": f"p{i}", "name": f"Pack {i}", "author": "Tester",
                "format": "zplook", "source": "std",
                "download_url": f"/files/p{i}.zplook", "sha256": "a" * 64,
                "size_bytes": 10, "download_count": i,
                "updated_at": f"2026-12-{20 + i:02d}T00:00:00+08:00", "looks_count": 1,
            }
            for i in range(5)
        ]
        client = lut_repo.LutRepositoryClient(self.base)
        packs = client.list_all_packs(page_size=2)
        self.assertEqual([p["id"] for p in packs], ["p0", "p1", "p2", "p3", "p4"])
        self.assertEqual([p["download_count"] for p in packs], [0, 1, 2, 3, 4])

    def test_list_all_packs_stops_at_empty_page_and_handles_page_size_limit(self):
        self.handler.packs_all = [
            {
                "id": f"q{i}", "name": f"Pack {i}", "format": "zplook",
                "download_url": f"/files/q{i}.zplook", "sha256": "b" * 64,
                "size_bytes": 10, "download_count": 0,
            }
            for i in range(3)
        ]
        client = lut_repo.LutRepositoryClient(self.base)
        # page_size > 48 is clamped by the client (and server) to 48.
        packs = client.list_all_packs(page_size=999, max_packs=2)
        self.assertEqual([p["id"] for p in packs], ["q0", "q1"])

    def test_tampered_download_is_rejected(self) -> None:
        self.handler.tamper = True
        client = lut_repo.LutRepositoryClient(self.base)
        packs = client.list_packs()
        with self.assertRaises(lut_repo.LutRepoError):
            client.download_pack(packs[0], Path(self.tmp.name) / "dl")
        self.handler.tamper = False

    def test_missing_url_is_not_configured(self) -> None:
        self.assertIsNone(lut_repo.LutRepositoryClient.from_environment(""))

    def test_builtin_repo_url_shape(self) -> None:
        from app.core import runtime
        self.assertIn("a7r3-lut-repo.app.workbuddy.host", runtime.DEFAULT_LUT_REPO_URL)
        self.assertIn("sharecode=LR7RR62PQS", runtime.DEFAULT_LUT_REPO_URL)
        self.assertIn("x=https%3A%2F%2Fa7r3-lut-repo.app.workbuddy.host%7CLR7RR62PQS:", runtime.DEFAULT_LUT_REPO_URL)
        self.assertTrue(runtime.LUT_REPO_UPLOAD_URL.endswith("/upload?sharecode=LR7RR62PQS"))


class FeaturesTests(unittest.TestCase):
    def test_bundled_manifest_and_html(self) -> None:
        data = upstream_features.bundled_features()
        self.assertIsNotNone(data)
        self.assertGreaterEqual(len(data["features"]), 20)
        html = upstream_features.build_features_html(data)
        self.assertIn("上游功能一览", html)
        self.assertIn("自定义 LUT", html)

    def test_manifest_normalisation(self) -> None:
        data = upstream_features._normalise_manifest({
            "features": [{"id": "x", "name_zh": "测试功能", "description_zh": "说明", "category": "tab3"}],
            "profiles": {"full": ["x"]},
        })
        self.assertEqual(len(data["features"]), 1)
        self.assertEqual(data["features"][0]["category"], "tab3")
        self.assertEqual(data["profiles"]["full"], 1)


if __name__ == "__main__":
    unittest.main(verbosity=2)
