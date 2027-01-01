#!/usr/bin/env python3
"""Generate and validate runtime i18n C tables from tools/i18n/*.json.

Phase 1 established the immutable runtime tables and language API. Phase 2
expands the catalogs to cover v3.4 Tab 7, video preset, LUT and shutter-SFX UI
strings. Only explicitly named scan-template IDs accept %u format placeholders.
"""

from __future__ import annotations

import argparse
import json
import re
import sys
from pathlib import Path
from typing import Dict, List, Tuple

REPO_ROOT = Path(__file__).resolve().parent.parent
DEFAULT_CATALOG_DIR = REPO_ROOT / "tools" / "i18n"
DEFAULT_OUT_H = REPO_ROOT / "src" / "core" / "a7r3_i18n_table.h"

LOCALES: List[Tuple[str, str]] = [
    ("zh_CN", "A7R3_LANG_ZH"),
    ("en_US", "A7R3_LANG_EN"),
]

# Byte-length budgets matching camera fixed buffers / UI contexts (excluding NUL).
DEFAULT_BUDGET_BYTES = 160
SUFFIX_BUDGETS: List[Tuple[str, int]] = [
    ("_SCAN_ROW_ONE", 31),
    ("_SCAN_ROW_OTHER", 31),
    ("_SCAN_POPUP_ONE", 63),
    ("_SCAN_POPUP_OTHER", 63),
    ("_TITLE", 48),
    ("_GUIDE", 160),
    ("_OPT_ZH", 31),
    ("_OPT_EN", 31),
]

MSG_ID_RE = re.compile(r"^MSG_[A-Z0-9_]+$")
FORMAT_KEY_SUFFIXES = ("_SCAN_ROW_ONE", "_SCAN_ROW_OTHER", "_SCAN_POPUP_ONE", "_SCAN_POPUP_OTHER")


def _is_format_key(msg_id: str) -> bool:
    return msg_id.endswith(FORMAT_KEY_SUFFIXES)


def _no_dup_pairs_hook(pairs: List[Tuple[str, object]]) -> Dict[str, object]:
    out: Dict[str, object] = {}
    for k, v in pairs:
        if k in out:
            raise ValueError(f"Duplicate JSON key detected: {k!r}")
        out[k] = v
    return out


def _budget_for_id(msg_id: str) -> int:
    for suffix, limit in SUFFIX_BUDGETS:
        if msg_id.endswith(suffix):
            return limit
    return DEFAULT_BUDGET_BYTES


def _extract_placeholders(text: str, ctx: str, strict: bool = True) -> List[str]:
    """Validate placeholders in format templates; ordinary UI strings may contain literal percent signs."""
    if not strict:
        return []
    tokens: List[str] = []
    i = 0
    n = len(text)
    while i < n:
        if text[i] == "%":
            if i + 1 >= n:
                raise ValueError(f"{ctx}: trailing bare '%' in {text!r}")
            nxt = text[i + 1]
            if nxt == "%":
                i += 2
                continue
            if nxt == "u":
                tokens.append("%u")
                i += 2
                continue
            raise ValueError(f"{ctx}: unsupported format specifier '%{nxt}' in {text!r}")
        i += 1
    return tokens


def _validate_utf8_and_chars(text: str, ctx: str) -> bytes:
    if not isinstance(text, str):
        raise ValueError(f"{ctx}: value must be a string, got {type(text).__name__}")
    try:
        raw = text.encode("utf-8", errors="strict")
    except UnicodeEncodeError as exc:
        raise ValueError(f"{ctx}: invalid UTF-8 string ({exc})") from exc
    for ch in text:
        code = ord(ch)
        if code < 0x20 and ch != "\n":
            raise ValueError(f"{ctx}: disallowed control character U+{code:04X}")
        if code == 0x7F:
            raise ValueError(f"{ctx}: disallowed DEL character")
    return raw


def _load_catalog(path: Path, expected_locale: str) -> Dict[str, str]:
    try:
        raw_bytes = path.read_bytes()
        raw_text = raw_bytes.decode("utf-8", errors="strict")
    except UnicodeDecodeError as exc:
        raise ValueError(f"{path}: invalid UTF-8 file ({exc})") from exc

    doc = json.loads(raw_text, object_pairs_hook=_no_dup_pairs_hook)
    if not isinstance(doc, dict):
        raise ValueError(f"{path}: root must be a JSON object")
    if doc.get("locale") != expected_locale:
        raise ValueError(f"{path}: expected locale {expected_locale!r}, got {doc.get('locale')!r}")
    msgs = doc.get("messages")
    if not isinstance(msgs, dict) or not msgs:
        raise ValueError(f"{path}: 'messages' must be a non-empty object")

    out: Dict[str, str] = {}
    for k, v in msgs.items():
        if not MSG_ID_RE.match(k):
            raise ValueError(f"{path}: invalid message ID {k!r} (expected MSG_[A-Z0-9_]+)")
        raw_v = _validate_utf8_and_chars(v, f"{path}:{k}")
        budget = _budget_for_id(k)
        if len(raw_v) > budget:
            raise ValueError(
                f"{path}:{k}: UTF-8 byte length {len(raw_v)} exceeds budget {budget} ({v!r})"
            )
        out[k] = v  # type: ignore[assignment]
    return out


def _c_escape(text: str) -> str:
    out: List[str] = ['"']
    for ch in text:
        if ch == "\\":
            out.append("\\\\")
        elif ch == '"':
            out.append('\\"')
        elif ch == "\n":
            out.append("\\n")
        else:
            out.append(ch)
    out.append('"')
    return "".join(out)


def validate_and_render(catalog_dir: Path) -> str:
    catalogs: Dict[str, Dict[str, str]] = {}
    for loc_name, _ in LOCALES:
        catalogs[loc_name] = _load_catalog(catalog_dir / f"{loc_name}.json", loc_name)

    base_name = LOCALES[0][0]
    base_keys = list(catalogs[base_name].keys())
    base_set = set(base_keys)

    for loc_name, _ in LOCALES[1:]:
        cur_set = set(catalogs[loc_name].keys())
        missing = sorted(base_set - cur_set)
        extra = sorted(cur_set - base_set)
        if missing:
            raise ValueError(f"{loc_name}: missing keys vs {base_name}: {missing}")
        if extra:
            raise ValueError(f"{loc_name}: extra keys vs {base_name}: {extra}")

    for msg_id in base_keys:
        strict = _is_format_key(msg_id)
        ref_ph = _extract_placeholders(catalogs[base_name][msg_id], f"{base_name}:{msg_id}", strict=strict)
        if strict and ref_ph != ["%u"]:
            raise ValueError(f"{msg_id}: format templates must contain exactly one %u placeholder")
        for loc_name, _ in LOCALES[1:]:
            cur_ph = _extract_placeholders(catalogs[loc_name][msg_id], f"{loc_name}:{msg_id}", strict=strict)
            if cur_ph != ref_ph:
                raise ValueError(
                    f"{msg_id}: placeholder mismatch ({base_name}={ref_ph} vs {loc_name}={cur_ph})"
                )

    lines: List[str] = [
        "/* AUTO-GENERATED by tools/gen_i18n.py — DO NOT EDIT MANUALLY.",
        " * Committed alongside tools/i18n/ JSON catalogs so builds do not require Python.",
        " */",
        "#ifndef A7R3_I18N_TABLE_H",
        "#define A7R3_I18N_TABLE_H",
        "",
        "enum a7r3_lang {",
    ]
    for idx, (_, macro) in enumerate(LOCALES):
        lines.append(f"    {macro} = {idx},")
    lines += [
        "    A7R3_LANG_COUNT",
        "};",
        "",
        "enum a7r3_msg_id {",
    ]
    for idx, msg_id in enumerate(base_keys):
        lines.append(f"    {msg_id} = {idx},")
    lines += [
        "    A7R3_MSG_COUNT",
        "};",
        "",
        "#ifdef A7R3_I18N_DEFINE_TABLES",
        "static const char *const g_a7r3_i18n_tbl[A7R3_LANG_COUNT][A7R3_MSG_COUNT] = {",
    ]
    for loc_name, macro in LOCALES:
        lines.append(f"    [{macro}] = {{")
        for msg_id in base_keys:
            lines.append(f"        [{msg_id}] = {_c_escape(catalogs[loc_name][msg_id])},")
        lines.append("    },")
    lines += [
        "};",
        "#endif /* A7R3_I18N_DEFINE_TABLES */",
        "",
        "#endif /* A7R3_I18N_TABLE_H */",
        "",
    ]
    return "\n".join(lines)


def main() -> int:
    ap = argparse.ArgumentParser(description="Validate and generate A7R3 runtime i18n tables.")
    ap.add_argument("--catalog-dir", type=Path, default=DEFAULT_CATALOG_DIR)
    ap.add_argument("--out", type=Path, default=DEFAULT_OUT_H)
    ap.add_argument("--check", action="store_true", help="Fail if output file differs.")
    args = ap.parse_args()

    try:
        rendered = validate_and_render(args.catalog_dir)
    except Exception as exc:
        print(f"[gen_i18n] ERROR: {exc}", file=sys.stderr)
        return 1

    if args.check:
        if not args.out.is_file():
            print(f"[gen_i18n] ERROR: missing generated file {args.out}", file=sys.stderr)
            return 1
        existing = args.out.read_text(encoding="utf-8")
        if existing != rendered:
            print(f"[gen_i18n] ERROR: {args.out} is out of date; re-run tools/gen_i18n.py", file=sys.stderr)
            return 1
        print(f"[gen_i18n] OK: {args.out} matches {args.catalog_dir}")
        return 0

    args.out.parent.mkdir(parents=True, exist_ok=True)
    args.out.write_text(rendered, encoding="utf-8", newline="\n")
    print(f"[gen_i18n] Wrote {args.out}")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
