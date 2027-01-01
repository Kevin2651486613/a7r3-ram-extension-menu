from __future__ import annotations

import importlib.util
import json
import tempfile
import unittest
from pathlib import Path


ROOT = Path(__file__).resolve().parents[1]
GENERATOR_PATH = ROOT / "tools" / "gen_i18n.py"
SPEC = importlib.util.spec_from_file_location("a7r3_gen_i18n", GENERATOR_PATH)
assert SPEC is not None and SPEC.loader is not None
gen_i18n = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(gen_i18n)


class GeneratorValidationTests(unittest.TestCase):
    def setUp(self) -> None:
        self.temp_dir = tempfile.TemporaryDirectory()
        self.catalog_dir = Path(self.temp_dir.name)

    def tearDown(self) -> None:
        self.temp_dir.cleanup()

    def write_catalog(self, locale: str, messages: dict[str, str]) -> None:
        path = self.catalog_dir / f"{locale}.json"
        path.write_text(
            json.dumps(
                {"locale": locale, "messages": messages},
                ensure_ascii=False,
                indent=2,
            ) + "\n",
            encoding="utf-8",
        )

    def write_pair(self, zh: dict[str, str], en: dict[str, str]) -> None:
        self.write_catalog("zh_CN", zh)
        self.write_catalog("en_US", en)

    def test_valid_pair_and_literal_percent(self) -> None:
        messages = {
            "MSG_TEST_TITLE": "Title",
            "MSG_TEST_RATE": "100%",
            "MSG_TEST_SCAN_ROW_ONE": "%u files",
        }
        self.write_pair(messages, messages)
        output = gen_i18n.validate_and_render(self.catalog_dir)
        self.assertIn("MSG_TEST_TITLE", output)
        self.assertIn('"100%"', output)
        self.assertIn('"%u files"', output)

    def test_duplicate_json_key_is_rejected(self) -> None:
        zh = (
            '{"locale":"zh_CN","messages":'
            '{"MSG_TEST_TITLE":"One","MSG_TEST_TITLE":"Two"}}'
        )
        (self.catalog_dir / "zh_CN.json").write_text(zh, encoding="utf-8")
        self.write_catalog("en_US", {"MSG_TEST_TITLE": "Title"})
        with self.assertRaisesRegex(ValueError, "Duplicate JSON key"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_locale_mismatch_is_rejected(self) -> None:
        self.write_catalog("zh_CN", {"MSG_TEST_TITLE": "Title"})
        self.write_catalog("en_US", {"MSG_TEST_TITLE": "Title"})
        path = self.catalog_dir / "en_US.json"
        doc = json.loads(path.read_text(encoding="utf-8"))
        doc["locale"] = "en_GB"
        path.write_text(json.dumps(doc), encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "expected locale"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_missing_or_extra_translation_key_is_rejected(self) -> None:
        self.write_pair(
            {"MSG_TEST_TITLE": "Title", "MSG_TEST_GUIDE": "Guide"},
            {"MSG_TEST_TITLE": "Title"},
        )
        with self.assertRaisesRegex(ValueError, "missing keys"):
            gen_i18n.validate_and_render(self.catalog_dir)

        self.write_pair(
            {"MSG_TEST_TITLE": "Title"},
            {"MSG_TEST_TITLE": "Title", "MSG_TEST_GUIDE": "Guide"},
        )
        with self.assertRaisesRegex(ValueError, "extra keys"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_invalid_message_id_is_rejected(self) -> None:
        self.write_pair({"msg_lower": "Title"}, {"msg_lower": "Title"})
        with self.assertRaisesRegex(ValueError, "invalid message ID"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_invalid_utf8_file_is_rejected(self) -> None:
        (self.catalog_dir / "zh_CN.json").write_bytes(b"\xff")
        self.write_catalog("en_US", {"MSG_TEST_TITLE": "Title"})
        with self.assertRaisesRegex(ValueError, "invalid UTF-8 file"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_control_character_is_rejected(self) -> None:
        self.write_pair(
            {"MSG_TEST_TITLE": "Title\u0001"},
            {"MSG_TEST_TITLE": "Title\u0001"},
        )
        with self.assertRaisesRegex(ValueError, "disallowed control"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_utf8_byte_budget_is_enforced(self) -> None:
        long_value = "é" * 81
        self.write_pair(
            {"MSG_TEST_TITLE": long_value},
            {"MSG_TEST_TITLE": long_value},
        )
        with self.assertRaisesRegex(ValueError, "exceeds budget"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_scan_templates_require_one_matching_percent_u(self) -> None:
        self.write_pair(
            {"MSG_TEST_SCAN_ROW_ONE": "%u files"},
            {"MSG_TEST_SCAN_ROW_ONE": "Found files"},
        )
        with self.assertRaisesRegex(ValueError, "placeholder mismatch"):
            gen_i18n.validate_and_render(self.catalog_dir)

        self.write_pair(
            {"MSG_TEST_SCAN_ROW_ONE": "Found files"},
            {"MSG_TEST_SCAN_ROW_ONE": "Found files"},
        )
        with self.assertRaisesRegex(ValueError, "exactly one %u"):
            gen_i18n.validate_and_render(self.catalog_dir)

    def test_unsupported_scan_format_specifier_is_rejected(self) -> None:
        self.write_pair(
            {"MSG_TEST_SCAN_ROW_ONE": "%u files"},
            {"MSG_TEST_SCAN_ROW_ONE": "%s files"},
        )
        with self.assertRaisesRegex(ValueError, "unsupported format specifier"):
            gen_i18n.validate_and_render(self.catalog_dir)


if __name__ == "__main__":
    unittest.main()
