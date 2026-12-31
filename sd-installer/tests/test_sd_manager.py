from __future__ import annotations

import json
import os
import shutil
import tempfile
import unittest
from pathlib import Path
from unittest import mock

from app.core import sd_manager as sm
from app.core.sd_manager import (
    ConflictError,
    InstallFailed,
    SDCardManager,
    SDCardError,
    TargetError,
    load_payload,
)

APP_DIR = Path(__file__).resolve().parents[1]
PAYLOAD = APP_DIR / "build" / "runtime" / "payload"


class SDCardManagerTests(unittest.TestCase):
    def setUp(self) -> None:
        self.tmp = Path(tempfile.mkdtemp(prefix="a7r3-sdtest-"))
        self.card = self.tmp / "card"
        self.card.mkdir()
        self.backups = self.tmp / "backups"
        self.mgr = SDCardManager(PAYLOAD, self.backups, allow_test_targets=True,
                                  test_target=str(self.card))
        self.payload = load_payload(PAYLOAD)

    def tearDown(self) -> None:
        shutil.rmtree(self.tmp, ignore_errors=True)

    def _write(self, rel: str, data: bytes) -> None:
        p = self.card / rel
        p.parent.mkdir(parents=True, exist_ok=True)
        p.write_bytes(data)

    def _read(self, rel: str) -> bytes:
        return (self.card / rel).read_bytes()

    def _assert_payload_current(self) -> None:
        for f in self.payload["files"]:
            self.assertEqual(sm.sha256_file(self.card / f["path"]), f["sha256"], f["path"])

    def test_payload_manifest_is_complete_and_safe(self) -> None:
        self.assertEqual(len(self.payload["files"]), 10)
        paths = [f["path"] for f in self.payload["files"]]
        self.assertIn("A7R3EXT/PLUGIN.SO", paths)
        self.assertIn("LUT/default-18.bin", paths)
        self.assertIn("LUT/a7r3-log-rec709.zplook", paths)
        self.assertNotIn("LUT/custom-cubes.zplook", paths)
        self.assertNotIn("custom-cubes.zplook", sm.ALLOWED_LUT_FILES)
        self.assertEqual(self.payload["source_commit"], "eac81a5c8debfd827cb3aa32ff965517214c4dd0")
        self.assertEqual(sm.sha256_file(PAYLOAD / "A7R3EXT" / "PLUGIN.SO"),
                         "6461ed675ae99a7e9aabed65de52269bd4cc0a9e146a7d7f5da0fb7a154c37e4")
        manifest = json.loads((PAYLOAD / "payload_manifest.json").read_text(encoding="utf-8"))
        self.assertEqual(manifest.get("memory_plugin_version"), "3.6.1")
        self.assertEqual(manifest.get("memory_plugin_tag"), "v3.6.1")

    def test_first_install_preserves_user_files(self) -> None:
        self._write("A7R3EXT/CONFIG.CFG", b"my menu settings\n")
        self._write("A7R3EXT/DCAL.CFG", b"legacy calibration\n")
        self._write("A7R3EXT/DEXP_IDX.TXT", b"double exposure index\n")
        self._write("LUT/my-film.zplook", b"user pack")
        self._write("LUT/custom-cubes.zplook", b"user-owned pack")
        self._write("DCIM/100MSDCF/DSC00001.ARW", b"not a real raw, but user data")
        self._write("SHUTTER_SFX/my.wav", b"RIFF-user")
        result = self.mgr.install(self.card)
        self.assertEqual(result["status"], "installed")
        self.assertEqual(result["added"], 10)
        self.assertEqual(result["updated"], 0)
        self.assertEqual(result["written"], 10)
        self.assertIsNotNone(result["backup_id"])
        self._assert_payload_current()
        self.assertEqual(self._read("A7R3EXT/CONFIG.CFG"), b"my menu settings\n")
        self.assertEqual(self._read("A7R3EXT/DCAL.CFG"), b"legacy calibration\n")
        self.assertEqual(self._read("A7R3EXT/DEXP_IDX.TXT"), b"double exposure index\n")
        self.assertEqual(self._read("LUT/my-film.zplook"), b"user pack")
        self.assertEqual(self._read("LUT/custom-cubes.zplook"), b"user-owned pack")
        self.assertEqual(self._read("DCIM/100MSDCF/DSC00001.ARW"), b"not a real raw, but user data")
        self.assertEqual(self._read("SHUTTER_SFX/my.wav"), b"RIFF-user")
        backups = self.mgr.list_backups()
        self.assertEqual(len(backups), 1)
        self.assertEqual(backups[0]["status"], "committed")
        self.assertEqual(backups[0]["added"], 10)
        self.assertEqual(self.mgr.get_backup(result["backup_id"])["entries"][0]["applied"], True)

    def test_second_install_is_a_noop(self) -> None:
        first = self.mgr.install(self.card)
        second = self.mgr.install(self.card)
        self.assertEqual(second["status"], "already_current")
        self.assertEqual(second["backup_id"], None)
        self.assertEqual(second["unchanged"], 10)
        self.assertEqual(len(self.mgr.list_backups()), 1)

    def test_upgrade_and_rollback_returns_to_previous_install(self) -> None:
        first = self.mgr.install(self.card)
        old_plugin = b"OLD-PLUGIN-FROM-V1" + b"\0" * 64
        old_lut = b"OLD-DEFAULT-LUT" + b"\0" * 32
        self._write("A7R3EXT/PLUGIN.SO", old_plugin)
        self._write("LUT/default-18.bin", old_lut)
        second = self.mgr.install(self.card)
        self.assertEqual(second["status"], "installed")
        self.assertEqual(second["added"], 0)
        self.assertEqual(second["updated"], 2)
        self.assertEqual(second["unchanged"], 8)
        self.assertEqual(second["written"], 2)
        self._assert_payload_current()
        self.assertNotEqual(second["backup_id"], first["backup_id"])

        rb2 = self.mgr.rollback(second["backup_id"], self.card)
        self.assertEqual(rb2["actions"], 2)
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO"), old_plugin)
        self.assertEqual(self._read("LUT/default-18.bin"), old_lut)
        # The seven files unaffected by the second install stay at v1.
        for rel in ("A7R3EXT/FL4.KO", "A7R3EXT/DUALHUD.BIN", "A7R3EXT/LUT_PRB.KO",
                    "A7R3EXT/README.txt", "LUT/a7r3-log-rec709.zplook"):
            self.assertTrue((self.card / rel).is_file())

        # The second backup only owns the two files it replaced. Rolling it
        # back restores those two to the state seen at that install; a user
        # who had manually changed them in between keeps those changes. The
        # earlier full-install backup now conflicts with that divergence and
        # must not delete unrelated files behind the user's back.
        with self.assertRaises(ConflictError):
            self.mgr.rollback(first["backup_id"], self.card)
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO"), old_plugin)
        self.assertEqual(self._read("LUT/default-18.bin"), old_lut)
        self.assertTrue((self.card / "A7R3EXT/FL4.KO").is_file())

        # A completed backup cannot be applied again.
        with self.assertRaises(SDCardError):
            self.mgr.rollback(first["backup_id"], self.card)

    def test_user_edits_are_not_destroyed_by_rollback(self) -> None:
        result = self.mgr.install(self.card)
        self._write("A7R3EXT/PLUGIN.SO", b"user-replaced-this")
        self._write("A7R3EXT/CONFIG.CFG", b"keep me")
        with self.assertRaises(ConflictError) as ctx:
            self.mgr.rollback(result["backup_id"], self.card)
        self.assertIn("A7R3EXT/PLUGIN.SO", str(ctx.exception))
        # Conflict was detected before deleting any of the other 9 files.
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO"), b"user-replaced-this")
        self.assertTrue((self.card / "A7R3EXT/FL4.KO").is_file())
        self.assertTrue((self.card / "LUT/default-18.bin").is_file())
        self.assertEqual(self._read("A7R3EXT/CONFIG.CFG"), b"keep me")

    def test_existing_old_card_pack_is_upgraded_and_restored(self) -> None:
        # Simulate the old workspace pack's stale files plus user data.
        self._write("A7R3EXT/PLUGIN.SO", b"old plugin")
        self._write("A7R3EXT/FL4.KO", b"old fl4")
        self._write("A7R3EXT/CONFIG.CFG", b"preserve")
        self._write("LUT/existing.zplook", b"preserve")
        plan = self.mgr.plan_install(self.card)
        self.assertEqual(len(plan["operations"]), 10)
        result = self.mgr.install(self.card)
        self.assertEqual(result["updated"], 2)
        self.assertEqual(result["added"], 8)
        self._assert_payload_current()
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO")[:4], b"\x7fELF")
        self.mgr.rollback(result["backup_id"], self.card)
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO"), b"old plugin")
        self.assertEqual(self._read("A7R3EXT/FL4.KO"), b"old fl4")
        self.assertFalse((self.card / "A7R3EXT/LUT_PRB.KO").exists())
        self.assertEqual(self._read("A7R3EXT/CONFIG.CFG"), b"preserve")
        self.assertEqual(self._read("LUT/existing.zplook"), b"preserve")

    def test_write_failure_auto_rolls_back_even_the_broken_file(self) -> None:
        self._write("A7R3EXT/PLUGIN.SO", b"original plugin bytes")
        self._write("A7R3EXT/CONFIG.CFG", b"settings")
        original_copy = sm._copy_with_hash
        calls = {"n": 0}

        def flaky(src: Path, dst: Path, expected_sha: str) -> int:
            calls["n"] += 1
            if calls["n"] == 2:
                # Simulate a failure immediately AFTER the destination file
                # was written, before the success checkpoint was recorded.
                original_copy(src, dst, expected_sha)
                raise OSError("simulated card write failure")
            return original_copy(src, dst, expected_sha)

        with mock.patch.object(sm, "_copy_with_hash", side_effect=flaky):
            with self.assertRaises(InstallFailed) as ctx:
                self.mgr.install(self.card)
        self.assertTrue(ctx.exception.rolled_back, ctx.exception.rollback_error)
        self.assertEqual(self._read("A7R3EXT/PLUGIN.SO"), b"original plugin bytes")
        self.assertEqual(self._read("A7R3EXT/CONFIG.CFG"), b"settings")
        for rel in ("A7R3EXT/FL4.KO", "LUT/default-18.bin", "A7R3EXT/A7R3_DMA.KO"):
            self.assertFalse((self.card / rel).exists(), rel)
        backup = self.mgr.get_backup(ctx.exception.backup_id)
        self.assertEqual(backup["status"], "rolled_back")
        # No temp files left behind.
        leftovers = list(self.card.rglob("*.a7r3tmp-*"))
        self.assertEqual(leftovers, [])

    def test_interrupted_rollback_is_retryable(self) -> None:
        for f in self.payload["files"]:
            self._write(f["path"], b"v0:" + f["path"].encode())
        result = self.mgr.install(self.card)
        original_copy = sm._copy_with_hash
        calls = {"n": 0}

        def flaky(src: Path, dst: Path, expected_sha: str) -> int:
            calls["n"] += 1
            if calls["n"] == 2:
                raise OSError("simulated failure during rollback")
            return original_copy(src, dst, expected_sha)

        with mock.patch.object(sm, "_copy_with_hash", side_effect=flaky):
            with self.assertRaises(SDCardError):
                self.mgr.rollback(result["backup_id"], self.card)
        # At least one file was restored; the rest are still resumable.
        backup = self.mgr.get_backup(result["backup_id"])
        self.assertEqual(backup["status"], "recovery_required")
        # Retrying must be allowed and must finish the remaining files.
        retry = self.mgr.rollback(result["backup_id"], self.card)
        self.assertGreater(retry["actions"], 0)
        for f in self.payload["files"]:
            self.assertEqual(self._read(f["path"]), b"v0:" + f["path"].encode(), f["path"])
        self.assertEqual(self.mgr.get_backup(result["backup_id"])["status"], "restored")
        with self.assertRaises(SDCardError):
            self.mgr.rollback(result["backup_id"], self.card)

    def test_plan_reports_existing_structure_conflict(self) -> None:
        self._write("A7R3EXT", b"a file, not a folder")
        with self.assertRaises(TargetError):
            self.mgr.plan_install(self.card)
        # Nothing was written to the card.
        self.assertEqual(self._read("A7R3EXT"), b"a file, not a folder")
        self.assertFalse((self.card / "LUT").exists())

    def test_production_mode_rejects_arbitrary_folder(self) -> None:
        strict = SDCardManager(PAYLOAD, self.backups, allow_test_targets=False)
        with self.assertRaises(TargetError):
            strict.plan_install(self.card)
        # Real volumes are actually enumerated on Windows, and C: is never
        # listed. This exercises the ctypes path that a camera-only test
        # environment initially missed.
        drives = strict.list_drives()
        letters = {d["letter"] for d in drives}
        self.assertNotIn("C:", letters)
        for d in drives:
            self.assertRegex(d["root"], r"^[A-Z]:\\$")
            self.assertFalse(d.get("read_only"))
            if not d["is_removable"]:
                self.assertGreaterEqual(d["total_bytes"], 4 * 1024 ** 3)
        # On this connected-camera workspace, Windows exposes L:/M: as the
        # two card volumes and N: as read-only PMHOME. Keep this conditional
        # so the suite still runs on machines without the camera attached.
        if os.name == "nt" and Path("N:\\").exists():
            self.assertIn("L:", letters)
            self.assertIn("M:", letters)
            self.assertNotIn("N:", letters)

    def test_windows_volume_query_has_real_capacity(self) -> None:
        if os.name != "nt":
            self.skipTest("Windows-only ctypes check")
        system = os.environ.get("SystemDrive", "C:") + "\\"
        info = sm._win_volume_info(system)
        self.assertEqual(info["drive_type"], 3)
        self.assertGreater(info["total_bytes"], 0)
        self.assertTrue(info["filesystem"])

    def test_readonly_volume_is_rejected_even_if_selected_by_letter(self) -> None:
        if os.name != "nt" or not Path("N:\\").exists():
            self.skipTest("live camera PMHOME read-only volume is not attached")
        if not sm._win_volume_info("N:\\").get("read_only"):
            self.skipTest("N: is not reported read-only on this machine")
        strict = SDCardManager(PAYLOAD, self.backups, allow_test_targets=False)
        with self.assertRaises(TargetError):
            strict.plan_install("N:\\")

    def test_strict_target_cannot_be_system_drive(self) -> None:
        strict = SDCardManager(PAYLOAD, self.backups, allow_test_targets=False)
        with self.assertRaises(TargetError):
            strict.plan_install("C:\\")

    def test_payload_path_traversal_and_protected_files_are_rejected(self) -> None:
        bad_root = self.tmp / "bad-payload"
        (bad_root / "A7R3EXT").mkdir(parents=True)
        (bad_root / "A7R3EXT" / "PLUGIN.SO").write_bytes(b"x")
        for rel in ("../escape.bin", "A7R3EXT/CONFIG.CFG", "LUT/user.zplook", "/absolute.bin"):
            manifest = {
                "payload_version": "bad",
                "files": [{"path": rel, "size": 1, "sha256": "0" * 64}],
            }
            (bad_root / "payload_manifest.json").write_text(json.dumps(manifest), encoding="utf-8")
            with self.assertRaises(sm.PayloadError) as ctx:
                load_payload(bad_root)
            self.assertTrue(str(ctx.exception))

    def test_payload_hash_mismatch_blocks_install(self) -> None:
        bad_root = self.tmp / "tampered-payload"
        shutil.copytree(PAYLOAD, bad_root)
        (bad_root / "A7R3EXT" / "FL4.KO").write_bytes(b"tampered")
        with self.assertRaises(sm.PayloadError) as ctx:
            load_payload(bad_root)
        self.assertIn("FL4.KO", str(ctx.exception))

    def test_backup_ids_cannot_escape_backup_dir(self) -> None:
        with self.assertRaises(SDCardError):
            self.mgr.rollback("../foo", self.card)
        with self.assertRaises(SDCardError):
            self.mgr.rollback("foo/bar", self.card)


if __name__ == "__main__":
    unittest.main(verbosity=2)
