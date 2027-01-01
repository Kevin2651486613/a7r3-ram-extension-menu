from __future__ import annotations

import sys
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
TOOLS = ROOT / "tools"
sys.path.insert(0, str(TOOLS))

import build_addon  # noqa: E402


class FeatureProfileManifestTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls) -> None:
        cls.manifest = build_addon.load_manifest()

    def test_i18n_source_is_registered_in_both_build_paths(self) -> None:
        manifest_sources = self.manifest.get("core_sources", [])
        self.assertIn("src/core/a7r3_i18n.c", manifest_sources)

        build_core_names = {path.name for path in build_addon.CORE_SRCS}
        self.assertIn("a7r3_i18n.c", build_core_names)

    def test_all_four_profiles_resolve_and_reference_existing_sources(self) -> None:
        profiles = self.manifest.get("profiles", {})
        self.assertEqual({"full", "photo", "video", "lite"}, set(profiles.keys()))

        feature_map = {
            entry["id"]: entry
            for entry in self.manifest.get("features", [])
        }

        for profile_name, requested in profiles.items():
            with self.subTest(profile=profile_name):
                enabled, _auto_added, _disabled = build_addon.resolve_features(
                    self.manifest, list(requested)
                )
                self.assertTrue(enabled)

                source_paths = list(self.manifest.get("core_sources", []))
                for feature_id in enabled:
                    for source in feature_map[feature_id].get("sources", []):
                        source_paths.append(source)

                for relative_path in source_paths:
                    with self.subTest(profile=profile_name, source=relative_path):
                        self.assertTrue(
                            (ROOT / relative_path).is_file(),
                            f"Missing build source: {relative_path}",
                        )

    def test_feature_dependencies_reference_known_ids(self) -> None:
        known = {entry["id"] for entry in self.manifest.get("features", [])}
        for entry in self.manifest.get("features", []):
            for dependency in entry.get("requires", []):
                with self.subTest(feature=entry["id"], dependency=dependency):
                    self.assertIn(dependency, known)


if __name__ == "__main__":
    unittest.main()
