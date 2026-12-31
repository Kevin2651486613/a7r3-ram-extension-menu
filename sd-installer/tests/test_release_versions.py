"""Regression tests for the upstream memory-injection release selector.

The app bundles the newest stable Release (currently v3.6.0), accepts renamed
assets by matching their SHA-256 against upstream's sd_card/ files, and when
online automatically uses the newest stable release; offline it keeps the last
successfully applied/bundled release.
"""
from __future__ import annotations

import base64
import hashlib
import json
import shutil
import struct
import tempfile
import unittest
from pathlib import Path

from app.core import release_versions as rv
from app.core.release_versions import ReleaseVersionManager, ReleaseVersionError, describe_release
from app.core.sd_manager import load_payload, sha256_file

APP_DIR = Path(__file__).resolve().parents[1]
BUNDLED_PAYLOAD = APP_DIR / "build" / "runtime" / "payload"
SEED_PATH = APP_DIR / "build" / "runtime" / "release_catalog_seed.json"
V34_SHA = "8ba4197c74916834d18aff0425644ec8675b5e0e8d257dcb92732f6b029d2bac"
V36_SHA = "6461ed675ae99a7e9aabed65de52269bd4cc0a9e146a7d7f5da0fb7a154c37e4"
V36_FL4_SHA = "fe303b5959e16aa87ad7f5593342f5ce632f358a1834ec46a24218b59de121ee"


def arm_elf(e_type: int, size: int, seed: int) -> bytes:
    data = bytearray(size)
    data[0:4] = b"\x7fELF"
    data[4] = 1
    data[5] = 1
    data[6] = 1
    struct.pack_into("<HH", data, 16, e_type, 40)
    for i in range(32, min(size, 128)):
        data[i] = (seed * 37 + i * 11) & 0xFF
    return bytes(data)


def _asset(name: str, data: bytes, tag: str) -> dict:
    return {"name": name, "size": len(data), "sha256": hashlib.sha256(data).hexdigest(),
            "url": f"https://github.com/{rv.REPO}/releases/download/{tag}/{name}"}


def make_fake_release(tag: str, version: str, *, seed: int = 5) -> tuple[dict, dict[str, bytes]]:
    files = {
        "demo_native_tab7_ram.so": arm_elf(3, 8192 + seed, seed),
        "a7r3_fl4.ko": arm_elf(1, 2048 + seed, seed + 1),
        "a7r3_lut_probe.ko": arm_elf(1, 1024 + seed, seed + 2),
        "a7r3_dma.ko": arm_elf(1, 1024 + seed, seed + 3),
        "default-18.bin": b"FAKE-LUT18" * 20,
        "a7r3-log-rec709.zplook": b"FAKE-LOG-LUT" * 20,
    }
    rel = {"tag": tag, "version": version, "name": f"fake release {tag}",
           "published_at": "2026-12-30T00:00:00Z",
           "assets": [_asset(name, data, tag) for name, data in files.items()]}
    return rel, files


class ReleasePolicyTests(unittest.TestCase):
    def test_default_v36_and_plain_selectable_versions(self) -> None:
        v36 = describe_release({
            "tag": "v3.6.1", "version": "3.6.1", "name": "v3.6.1", "assets": [
                {"name": "PLUGIN.SO", "path": "A7R3EXT/PLUGIN.SO", "size": 1086500, "sha256": V36_SHA},
                {"name": "FL4.KO", "path": "A7R3EXT/FL4.KO", "size": 47272, "sha256": V36_FL4_SHA},
            ],
        })
        self.assertTrue(v36["selectable"])
        self.assertTrue(v36["auto_target"])
        self.assertEqual(v36["policy_label"], "默认版本")
        self.assertNotIn("Bug", v36["display_label"])
        self.assertNotIn("屏蔽", v36["display_label"])
        # v3.4 is still selectable and an auto target candidate, but no longer default.
        v34 = describe_release(rv.pinned_release("3.4"))
        self.assertFalse(v34["blocked"])
        self.assertTrue(v34["selectable"])
        self.assertTrue(v34["auto_target"])
        self.assertEqual(v34["policy_label"], "可选版本")
        # v3.3 is an ordinary manually selectable version: no bug/blocked labels.
        v33 = describe_release(rv.pinned_release("3.3"))
        self.assertFalse(v33["blocked"])
        self.assertTrue(v33["selectable"])
        self.assertFalse(v33["auto_target"])
        self.assertEqual(v33["policy_label"], "可选版本")
        for text in (v33["policy_label"], v33["display_label"]):
            self.assertNotIn("Bug", text)
            self.assertNotIn("屏蔽", text)
            self.assertNotIn("不要用", text)
        v32 = describe_release(rv.pinned_release("3.2"))
        self.assertTrue(v32["selectable"])
        self.assertFalse(v32["auto_target"])
        self.assertEqual(v32["policy_label"], "可选版本")

    def test_old_versions_are_shown_but_not_selectable(self) -> None:
        for version in ("3.0", "3.1"):
            rel = {"tag": f"v{version}", "version": version, "name": version, "published_at": "",
                   "assets": [{"name": "demo_native_tab7_ram.so", "path": "A7R3EXT/PLUGIN.SO",
                               "size": 10, "sha256": "a" * 64,
                               "url": "https://github.com/x/y/releases/download/v3.0/x"}]}
            desc = describe_release(rel)
            self.assertFalse(desc["selectable"])
            self.assertEqual(desc["policy_status"], "too_old")
            self.assertNotIn("Bug", desc["policy_label"])

    def test_v33_pinned_assets_are_verified_and_manually_selectable(self) -> None:
        rel = rv.pinned_release("3.3")
        rv._verify_pinned_release(rel)  # must not raise: v3.3 is a usable pinned release
        desc = describe_release(rel)
        self.assertTrue(desc["selectable"])
        self.assertFalse(desc["auto_target"])
        bad = json.loads(json.dumps(rel))
        bad["assets"][0]["sha256"] = "0" * 64
        with self.assertRaises(ReleaseVersionError):
            rv._verify_pinned_release(bad)

    def test_normalize_filters_draft_prerelease_and_non_version_tags(self) -> None:
        base = {"tag_name": "v9.9", "draft": False, "prerelease": False,
                "name": "v9.9", "published_at": "2026-12-30T00:00:00Z",
                "assets": [{"name": "demo_native_tab7_ram.so", "size": 123, "digest": "sha256:" + "b" * 64,
                            "browser_download_url": "https://github.com/x/y/releases/download/v9.9/demo_native_tab7_ram.so"}]}
        self.assertIsNone(rv.normalize_release({**base, "draft": True}))
        self.assertIsNone(rv.normalize_release({**base, "prerelease": True}))
        self.assertIsNone(rv.normalize_release({**base, "tag_name": "desktop-preview-0.1.2"}))
        rel = rv.normalize_release(base)
        self.assertIsNotNone(rel)
        assert rel is not None
        self.assertEqual(rel["version"], "9.9")
        self.assertEqual(rel["assets"][0]["sha256"], "b" * 64)
        self.assertEqual(rel["assets"][0]["size"], 123)

    def test_dynamic_repo_mapping_supports_renamed_assets(self) -> None:
        plugin = arm_elf(3, 8192 + 3, 3)
        fl4 = arm_elf(1, 2048 + 4, 4)
        unrelated = b"not-on-sd-card"
        raw = {
            "tag_name": "v9.1.0", "draft": False, "prerelease": False, "name": "v9.1.0",
            "published_at": "2026-12-30T00:00:00Z",
            "assets": [
                {"name": "RenamedMain.SO", "size": len(plugin),
                 "digest": "sha256:" + hashlib.sha256(plugin).hexdigest(),
                 "browser_download_url": f"https://github.com/{rv.REPO}/releases/download/v9.1.0/RenamedMain.SO"},
                {"name": "RenamedCompanion.KO", "size": len(fl4),
                 "digest": "sha256:" + hashlib.sha256(fl4).hexdigest(),
                 "browser_download_url": f"https://github.com/{rv.REPO}/releases/download/v9.1.0/RenamedCompanion.KO"},
                {"name": "unused_tool.exe", "size": len(unrelated),
                 "digest": "sha256:" + hashlib.sha256(unrelated).hexdigest(),
                 "browser_download_url": "https://github.com/example/unused.exe"},
            ],
        }
        blob_plugin = "b" + "1" * 39
        blob_fl4 = "b" + "2" * 39

        def fake_get_json(url: str):
            if "/git/trees/" in url:
                return {"tree": [
                    {"path": "sd_card/A7R3EXT/PLUGIN.SO", "type": "blob", "sha": blob_plugin},
                    {"path": "sd_card/A7R3EXT/FL4.KO", "type": "blob", "sha": blob_fl4},
                    {"path": "sd_card/README.md", "type": "blob", "sha": "skip"},
                ]}
            if url.endswith(blob_plugin):
                return {"encoding": "base64", "content": base64.b64encode(plugin).decode()}
            if url.endswith(blob_fl4):
                return {"encoding": "base64", "content": base64.b64encode(fl4).decode()}
            raise AssertionError(url)

        rel = rv.normalize_release(raw)
        self.assertIsNotNone(rel)
        assert rel is not None
        rel = rv._enrich_release_from_repo(rel, fake_get_json)
        by_name = {a["name"]: a for a in rel["assets"]}
        self.assertEqual(set(by_name), {"RenamedMain.SO", "RenamedCompanion.KO"})
        self.assertEqual(by_name["RenamedMain.SO"]["path"], "A7R3EXT/PLUGIN.SO")
        self.assertEqual(by_name["RenamedCompanion.KO"]["path"], "A7R3EXT/FL4.KO")
        self.assertEqual(rv.plugin_asset(rel)["name"], "RenamedMain.SO")
        self.assertTrue(describe_release(rel)["selectable"])

    def test_bundled_payload_is_latest_v36_and_valid(self) -> None:
        manifest = json.loads((BUNDLED_PAYLOAD / "payload_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest.get("memory_plugin_version"), "3.6.1")
        self.assertEqual(manifest.get("memory_plugin_tag"), "v3.6.1")
        self.assertEqual(manifest.get("memory_plugin_sha256"), V36_SHA)
        self.assertEqual(manifest.get("memory_plugin_asset"), "PLUGIN.SO")
        self.assertEqual(manifest.get("memory_plugin_source"), "bundled")
        payload = load_payload(BUNDLED_PAYLOAD)
        by_path = {f["path"]: f for f in payload["files"]}
        self.assertEqual(by_path["A7R3EXT/PLUGIN.SO"]["sha256"], V36_SHA)
        self.assertEqual(by_path["A7R3EXT/PLUGIN.SO"]["size"], 1086500)
        self.assertEqual(by_path["A7R3EXT/FL4.KO"]["sha256"], V36_FL4_SHA)
        self.assertEqual(by_path["A7R3EXT/FL4.KO"]["size"], 47272)
        self.assertEqual(by_path["A7R3EXT/A7R3_DMA.KO"]["size"], 10512)
        self.assertNotIn("LUT/custom-cubes.zplook", by_path)
        self.assertEqual(len(payload["files"]), 10)
        self.assertEqual(payload["total_size"], 1217309)
        self.assertEqual(sha256_file(BUNDLED_PAYLOAD / "A7R3EXT/PLUGIN.SO"), V36_SHA)


class _ManagerFixture(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="a7r3-release-test-"))
        self.addCleanup(shutil.rmtree, self.tmp, True)
        self.bundled = BUNDLED_PAYLOAD
        self.overlay = self.tmp / "overlay"
        self.overlay.mkdir(parents=True)
        shutil.copytree(self.bundled, self.overlay / "payload")
        self.v37, self.files37 = make_fake_release("v3.7", "3.7", seed=5)
        self.v38, self.files38 = make_fake_release("v3.8", "3.8", seed=8)
        self.catalog = [self.v38, self.v37, rv.pinned_release("3.3"),
                        rv.pinned_release("3.4"), rv.pinned_release("3.2")]
        self.seed = self.tmp / "seed.json"
        self.seed.write_text(json.dumps({"releases": self.catalog}), encoding="utf-8")
        self.fetch_map = {}
        for rel, files in ((self.v37, self.files37), (self.v38, self.files38)):
            for a in rel["assets"]:
                self.fetch_map[a["url"]] = files[a["name"]]

    def _manager(self, *, get_json=None, fetch_bytes=None, now=None) -> ReleaseVersionManager:
        return ReleaseVersionManager(
            self.overlay, self.bundled, seed_path=self.seed,
            get_json=get_json or (lambda url: self.catalog),
            fetch_bytes=fetch_bytes or (lambda url: self.fetch_map[url]),
            now=now or (lambda: 1000.0),
        )


class ReleaseManagerApplyTests(_ManagerFixture):
    def test_online_auto_updates_to_newest_stable(self) -> None:
        logs: list[str] = []
        mgr = self._manager()
        mgr.ensure_ready()
        self.assertEqual(mgr.current_applied_info()["version"], "3.6.1")
        res = mgr.check_auto_update(force=True, log=logs.append)
        self.assertTrue(res["updated"], res)
        self.assertEqual(res["from_version"], "3.6.1")
        self.assertEqual(res["to_version"], "3.8")
        info = mgr.current_applied_info()
        self.assertEqual(info["version"], "3.8")
        self.assertEqual(info["tag"], "v3.8")
        self.assertEqual(info["source"], "auto")
        self.assertEqual(info["plugin_size"], len(self.files38["demo_native_tab7_ram.so"]))
        self.assertEqual(info["plugin_sha256"],
                         hashlib.sha256(self.files38["demo_native_tab7_ram.so"]).hexdigest())
        self.assertEqual((self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes(),
                         self.files38["demo_native_tab7_ram.so"])
        self.assertEqual((self.overlay / "payload/A7R3EXT/FL4.KO").read_bytes(),
                         self.files38["a7r3_fl4.ko"])
        payload = load_payload(self.overlay / "payload")
        self.assertEqual(len(payload["files"]), 10)
        self.assertTrue(any("v3.6.1 → v3.8" in line for line in logs), logs)
        self.assertFalse(any("Bug" in line or "屏蔽" in line for line in logs), logs)
        # Never touched the bundled payload or any SD card.
        self.assertEqual(sha256_file(self.bundled / "A7R3EXT/PLUGIN.SO"), V36_SHA)
        again = mgr.check_auto_update(force=True)
        self.assertFalse(again["updated"], again)
        self.assertEqual(again["current_version"], "3.8")

    def test_auto_never_downgrades_to_older_pinned_versions(self) -> None:
        cat = [rv.pinned_release("3.3"), rv.pinned_release("3.4"), rv.pinned_release("3.2")]
        mgr = self._manager(get_json=lambda url: cat)
        mgr.ensure_ready()
        res = mgr.check_auto_update(force=True)
        self.assertFalse(res["updated"])
        self.assertEqual(res["current_version"], "3.6.1")
        self.assertEqual(mgr.current_applied_info()["version"], "3.6.1")

    def test_online_auto_updates_even_after_manual_choice(self) -> None:
        mgr = self._manager()
        mgr.ensure_ready()
        auto = mgr.check_auto_update(force=True)
        self.assertEqual(auto["to_version"], "3.8")
        res = mgr.apply_version("3.7", source="manual")
        self.assertTrue(res["updated"])
        self.assertEqual(mgr.current_applied_info()["version"], "3.7")
        self.assertEqual(mgr.current_selection()["selection_source"], "manual")
        self.assertEqual((self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes(),
                         self.files37["demo_native_tab7_ram.so"])
        updated = mgr.check_auto_update(force=True)
        self.assertTrue(updated["updated"], updated)
        self.assertEqual(updated["current_version"], "3.8")
        self.assertEqual(mgr.current_applied_info()["version"], "3.8")
        self.assertEqual(mgr.current_selection()["selection_source"], "auto")

    def test_auto_upgrade_rejects_tampered_download_and_keeps_current(self) -> None:
        def tampered(url: str) -> bytes:
            data = self.fetch_map[url]
            if url.endswith("demo_native_tab7_ram.so") and "/v3.8/" in url:
                return b"X" + data[1:]
            return data
        logs: list[str] = []
        mgr = self._manager(fetch_bytes=tampered)
        mgr.ensure_ready()
        res = mgr.check_auto_update(force=True, log=logs.append)
        self.assertFalse(res["updated"])
        self.assertIn("SHA-256", res.get("auto_error") or "")
        self.assertEqual(mgr.current_applied_info()["version"], "3.6.1")
        self.assertEqual((self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes(),
                         (self.bundled / "A7R3EXT/PLUGIN.SO").read_bytes())
        self.assertFalse((self.overlay / "release_assets/v3.8/demo_native_tab7_ram.so").exists())

    def test_offline_seed_does_not_trigger_download_or_switch(self) -> None:
        def no_network(url: str):
            raise OSError("network is down")
        mgr = self._manager(get_json=no_network)
        mgr.ensure_ready()
        cat = mgr.catalog(allow_network=True)
        self.assertEqual(cat["source"], "seed")
        self.assertTrue(cat["error"])
        self.assertEqual([r["version"] for r in cat["releases"]],
                         ["3.8", "3.7", "3.4", "3.3", "3.2"])
        res = mgr.check_auto_update(force=True)
        self.assertFalse(res["updated"])
        self.assertEqual(res["current_version"], "3.6.1")
        self.assertEqual(mgr.current_applied_info()["version"], "3.6.1")

    def test_enforce_payload_reapplies_after_main_update_rebuild(self) -> None:
        mgr = self._manager()
        mgr.ensure_ready()
        res = mgr.check_auto_update(force=True)
        self.assertEqual(res["to_version"], "3.8")
        # Simulate UpstreamUpdater rebuilding the payload from main's sd_card:
        # the private payload is replaced with the bundled 3.6 payload, which
        # must not stick while the selection is v3.8.
        shutil.rmtree(self.overlay / "payload")
        shutil.copytree(self.bundled, self.overlay / "payload")
        self.assertEqual(mgr.current_applied_info()["version"], "3.6.1")
        self.assertEqual(mgr.current_selection()["selected_version"], "3.8")
        out = mgr.enforce_current_payload()
        self.assertTrue(out["changed"], out)
        self.assertEqual(mgr.current_applied_info()["version"], "3.8")
        self.assertEqual((self.overlay / "payload/A7R3EXT/PLUGIN.SO").read_bytes(),
                         self.files38["demo_native_tab7_ram.so"])
        self.assertFalse(mgr.enforce_current_payload()["changed"])

    def test_refresh_catalog_returns_plain_versions(self) -> None:
        mgr = self._manager()
        mgr.ensure_ready()
        cat = mgr.refresh_catalog()
        by_ver = {r["version"]: r for r in cat["releases"]}
        self.assertTrue(by_ver["3.3"]["selectable"])
        self.assertFalse(by_ver["3.3"]["auto_target"])
        self.assertFalse(by_ver["3.3"]["blocked"])
        self.assertEqual(by_ver["3.3"]["policy_label"], "可选版本")
        self.assertTrue(by_ver["3.8"]["auto_target"])
        self.assertEqual(cat["source"], "github")
        self.assertEqual(cat["current"]["version"], "3.6.1")
        # Second call within TTL uses cache and does not invoke the network.
        called = {"n": 0}

        def count(url: str):
            called["n"] += 1
            return self.catalog
        mgr2 = self._manager(get_json=count)
        mgr2.catalog(allow_network=True)
        self.assertEqual(called["n"], 0)


if __name__ == "__main__":
    unittest.main(verbosity=2)
