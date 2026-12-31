from __future__ import annotations

import sys
import unittest
from pathlib import Path
from unittest import mock

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "tools"))

import build_addon  # noqa: E402
import ci_compile_modules  # noqa: E402


class CiCompileModulePlanTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = build_addon.load_manifest()
        cls.plans = {
            plan["profile"]: plan
            for plan in ci_compile_modules.profile_plan(cls.manifest)
        }

    def test_all_four_profiles_are_covered(self) -> None:
        self.assertEqual({"full", "photo", "video", "lite"}, set(self.plans))

    def test_profile_source_matrix_is_manifest_derived(self) -> None:
        expected = {
            "full": set(ci_compile_modules.TARGET_SOURCES),
            "photo": {
                "src/core/a7r3_i18n.c",
                "src/modules/a7r3_native_tab7.c",
                "src/modules/a7r3_shutter_sfx.c",
                "src/modules/a7r3_lut.c",
            },
            "video": {
                "src/core/a7r3_i18n.c",
                "src/modules/a7r3_native_tab7.c",
                "src/modules/a7r3_shutter_sfx.c",
                "src/modules/a7r3_lut.c",
                "src/modules/a7r3_video_mod.c",
            },
            "lite": {
                "src/core/a7r3_i18n.c",
                "src/modules/a7r3_native_tab7.c",
                "src/modules/a7r3_shutter_sfx.c",
            },
        }
        for profile, sources in expected.items():
            with self.subTest(profile=profile):
                self.assertEqual(sources, set(self.plans[profile]["sources"]))

    def test_profile_compile_case_count_is_seventeen(self) -> None:
        self.assertEqual(17, sum(len(plan["sources"]) for plan in self.plans.values()))

    def test_feature_defines_cover_enabled_and_disabled_features(self) -> None:
        feature_map = {entry["id"]: entry for entry in self.manifest["features"]}
        for profile, plan in self.plans.items():
            with self.subTest(profile=profile):
                enabled, _added, disabled = build_addon.resolve_features(
                    self.manifest, self.manifest["profiles"][profile]
                )
                expected = {
                    *(f"-D{feature_map[fid]['macro']}=1" for fid in enabled),
                    *(f"-D{feature_map[fid]['macro']}=0" for fid in disabled),
                }
                self.assertEqual(expected, set(plan["defines"]))

    def test_undefined_symbol_watchlist_is_diagnostic_only(self) -> None:
        self.assertTrue(ci_compile_modules._watchlisted("__aeabi_uidiv"))
        self.assertTrue(ci_compile_modules._watchlisted("__atomic_load_4"))
        self.assertFalse(ci_compile_modules._watchlisted("a7r3_config_get"))

    def test_clang_warning_compat_flag_is_added_only_when_supported(self) -> None:
        flag = "-Wno-error=unused-but-set-global"
        with mock.patch.object(build_addon.subprocess, "run") as run:
            run.return_value.returncode = 0
            self.assertEqual([flag], build_addon.clang_warning_compat_flags("clang"))
            self.assertIn("-Werror=unknown-warning-option", run.call_args.args[0])
            self.assertIn(flag, run.call_args.args[0])

            run.return_value.returncode = 1
            self.assertEqual([], build_addon.clang_warning_compat_flags("clang"))

    def test_main_resolves_relative_output_dir_for_both_pipeline_stages(self) -> None:
        relative_output = Path("build") / "relative_ci_obj_diag"
        expected_output = relative_output.resolve()
        argv = ["ci_compile_modules.py", "--out-dir", str(relative_output)]

        with (
            mock.patch.object(sys, "argv", argv),
            mock.patch.object(
                ci_compile_modules, "_tool", side_effect=["llvm-readelf", "llvm-size"]
            ),
            mock.patch.object(ci_compile_modules, "run_diagnostics", return_value=[]) as run,
            mock.patch.object(ci_compile_modules, "write_summary", return_value="summary") as summary,
        ):
            self.assertEqual(0, ci_compile_modules.main())

        self.assertEqual(expected_output, run.call_args.args[0])
        self.assertEqual(expected_output, summary.call_args.args[1])


if __name__ == "__main__":
    unittest.main()
