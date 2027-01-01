#!/usr/bin/env python3
"""Generate deterministic packed 4-bit alpha Latin atlas from temporary Source Sans Pro OTFs.

REMINDER: Do NOT commit tools/i18n/SourceSansPro-*.otf.
Delete all temporary .otf files once src/core/a7r3_latin4_font.h is generated and verified.

Usage:
    python tools/gen_latin4_atlas.py
    python tools/gen_latin4_atlas.py --check
    python tools/gen_latin4_atlas.py --mode ss2 --preview-png build/latin4_preview_ss2.png
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from pathlib import Path
from typing import Dict, List, Tuple

from PIL import Image, ImageDraw, ImageFont, features

ROOT = Path(__file__).resolve().parents[1]
FONT_DIR = ROOT / "tools" / "i18n"
EN_JSON = FONT_DIR / "en_US.json"
OUT_H = ROOT / "src" / "core" / "a7r3_latin4_font.h"

# Printable ASCII U+0020..U+007E (95) + U+00B1 '±' (1) = 96 codepoints.
CODEPOINTS: List[int] = list(range(0x20, 0x7F)) + [0x00B1]
assert len(CODEPOINTS) == 96

EXPECTED_SHA256: Dict[str, str] = {
    "SourceSansPro-Regular.otf":  "0F2E883207335EB98298D4E5669B76300424F836D9787C9F2A4FF7EEB9EBCA44",
    "SourceSansPro-Semibold.otf": "FCAB4121355CB759955C3B79EA2FF45D1A2D7E370A4BEF1B6AF71A7C0AB31B98",
    "SourceSansPro-Bold.otf":     "4511E0CC630E7EC5A186F938E63A9C6A836488CA259273A96CBCAED4388B0D99",
}


def sha256_file(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(65536), b""):
            h.update(chunk)
    return h.hexdigest().upper()


def crop_and_quantize(a8: List[int], mw: int, mh: int, ox: int, oy: int, adv: int) -> Dict:
    a4 = [(v * 15 + 127) // 255 for v in a8]
    min_x, min_y = mw, mh
    max_x, max_y = -1, -1
    for y in range(mh):
        row = y * mw
        for x in range(mw):
            if a4[row + x]:
                if x < min_x:
                    min_x = x
                if x > max_x:
                    max_x = x
                if y < min_y:
                    min_y = y
                if y > max_y:
                    max_y = y
    if max_x < 0:
        return {"w": 0, "h": 0, "xoff": 0, "yoff": 0, "xadvance": adv, "pixels": []}
    cw = max_x - min_x + 1
    ch = max_y - min_y + 1
    pixels: List[int] = []
    for y in range(min_y, max_y + 1):
        row = y * mw
        pixels.extend(a4[row + min_x : row + max_x + 1])
    xoff = ox + min_x
    yoff = oy + min_y
    assert 0 <= cw <= 255 and 0 <= ch <= 255
    assert -128 <= xoff <= 127 and -128 <= yoff <= 127
    assert 0 <= adv <= 255
    return {"w": cw, "h": ch, "xoff": xoff, "yoff": yoff, "xadvance": adv, "pixels": pixels}


def pack_alpha4(pixels: List[int]) -> bytes:
    out = bytearray((len(pixels) + 1) // 2)
    for i in range(0, len(pixels), 2):
        hi = pixels[i] & 0x0F
        lo = (pixels[i + 1] & 0x0F) if (i + 1) < len(pixels) else 0
        out[i >> 1] = (hi << 4) | lo
    return bytes(out)


def build_face(c_name: str, otf_path: Path, px_size: int, mode: str) -> Dict:
    font_1x = ImageFont.truetype(str(otf_path), px_size)
    ascent, descent = font_1x.getmetrics()
    font_2x = ImageFont.truetype(str(otf_path), px_size * 2) if mode == "ss2" else None
    asc2, desc2 = font_2x.getmetrics() if font_2x else (0, 0)

    glyphs: List[Dict] = []
    packed_blob = bytearray()

    for cp in CODEPOINTS:
        ch = chr(cp)
        adv = int(round(font_1x.getlength(ch)))
        if mode == "direct":
            mask, (ox, oy) = font_1x.getmask2(ch, mode="L", anchor="ls")
            mw, mh = mask.size
            if mw == 0 or mh == 0:
                g = {"w": 0, "h": 0, "xoff": 0, "yoff": 0, "xadvance": adv, "pixels": []}
            else:
                g = crop_and_quantize(list(mask), mw, mh, ox, oy, adv)
        else:
            pad = max(16, px_size * 2)
            if pad & 1:
                pad += 1
            base = pad + asc2 + 8
            if base & 1:
                base += 1
            img_w = (pad * 2 + max(px_size * 4, asc2 * 3))
            img_h = base + desc2 + 16
            if img_w & 1:
                img_w += 1
            if img_h & 1:
                img_h += 1
            img = Image.new("L", (img_w, img_h), 0)
            draw = ImageDraw.Draw(img)
            draw.text((pad, base), ch, font=font_2x, fill=255, anchor="ls")
            small = img.resize((img_w // 2, img_h // 2), Image.Resampling.LANCZOS)
            g = crop_and_quantize(list(small.tobytes()), small.width, small.height,
                                  -(pad // 2), -(base // 2), adv)

        data_off = len(packed_blob) if g["pixels"] else 0
        if g["pixels"]:
            packed_blob.extend(pack_alpha4(g["pixels"]))
        g["cp"] = cp
        g["data_off"] = data_off
        glyphs.append(g)

    if not packed_blob:
        packed_blob.append(0)

    h_glyph = next(g for g in glyphs if g["cp"] == ord("H"))
    cap_height = max(1, abs(h_glyph["yoff"])) if h_glyph["h"] > 0 else max(1, ascent)

    return {
        "c_name": c_name,
        "otf_name": otf_path.name,
        "px_size": px_size,
        "mode": mode,
        "ascent": max(0, min(255, ascent)),
        "descent": max(0, min(255, abs(descent))),
        "cap_height": max(1, min(255, cap_height)),
        "glyphs": glyphs,
        "alpha": bytes(packed_blob),
        "by_cp": {g["cp"]: g for g in glyphs},
    }


def measure_w(face: Dict, text: str) -> int:
    by_cp = face["by_cp"]
    q = by_cp[ord("?")]
    total = 0
    for ch in text:
        g = by_cp.get(ord(ch), q)
        total += g["xadvance"]
    return total


def format_hex_lines(data: bytes, per_line: int = 16) -> List[str]:
    lines: List[str] = []
    for i in range(0, len(data), per_line):
        chunk = data[i : i + per_line]
        lines.append("    " + ", ".join(f"0x{b:02x}u" for b in chunk) + ",")
    return lines


def render_header(faces: List[Dict], otf_hashes: Dict[str, str], mode: str) -> str:
    ft_ver = "unknown"
    try:
        ft_ver = features.version("freetype2") or "unknown"
    except Exception:
        pass

    lines: List[str] = [
        "#ifndef A7R3_LATIN4_FONT_H",
        "#define A7R3_LATIN4_FONT_H",
        "",
        "/* AUTO-GENERATED by tools/gen_latin4_atlas.py -- do not edit manually.",
        f" * Mode: {mode} | Repertoire: U+0020..U+007E + U+00B1 (96 glyphs)",
        f" * FreeType: {ft_ver} | Packing: row-major 4-bit alpha, 2 px/byte (high nibble first)",
    ]
    for name in sorted(otf_hashes):
        lines.append(f" * Source: {name} SHA-256={otf_hashes[name]}")
    lines.extend([
        " * NOTE: Source .otf files are temporary staging assets and must NOT be committed.",
        " */",
        "",
        "#include \"a7r3_draw_latin4.h\"",
        "",
    ])

    for face in faces:
        lines.append(f"extern const struct a7r3_l4_font {face['c_name']};")

    lines.extend([
        "",
        "#ifdef A7R3_LATIN4_DEFINE_TABLES",
        "",
    ])

    for face in faces:
        n = face["c_name"]
        lines.append(f"/* {n}: {face['otf_name']} @ {face['px_size']} px ({mode}) */")
        lines.append(f"static const uint8_t {n}_alpha[{len(face['alpha'])}] = {{")
        lines.extend(format_hex_lines(face["alpha"]))
        lines.append("};")
        lines.append("")
        lines.append(f"static const struct a7r3_l4_glyph {n}_glyphs[{len(face['glyphs'])}] = {{")
        for g in face["glyphs"]:
            cp = g["cp"]
            lbl = "±" if cp == 0x00B1 else (chr(cp) if 0x20 <= cp <= 0x7E else "?")
            lbl = lbl.replace("*/", "* /")
            lines.append(
                f"    {{ 0x{cp:04x}u, {g['w']:2d}u, {g['h']:2d}u, "
                f"{g['xoff']:3d}, {g['yoff']:3d}, {g['xadvance']:2d}u, 0u, {g['data_off']:5d}u }}, /* {lbl} */"
            )
        lines.append("};")
        lines.append("")
        lines.append(f"const struct a7r3_l4_font {n} = {{")
        lines.append(
            f"    {face['ascent']}u, {face['descent']}u, {face['cap_height']}u, "
            f"{len(face['glyphs'])}u, (uint32_t)sizeof({n}_alpha), {n}_glyphs, {n}_alpha"
        )
        lines.append("};")
        lines.append("")

    lines.extend([
        "#endif /* A7R3_LATIN4_DEFINE_TABLES */",
        "",
        "#endif /* A7R3_LATIN4_FONT_H */",
        "",
    ])
    return "\n".join(lines)


def load_en_catalog() -> Dict[str, str]:
    data = json.loads(EN_JSON.read_text(encoding="utf-8"))
    if "messages" in data and isinstance(data["messages"], dict):
        return data["messages"]
    return {k: v for k, v in data.items() if k.startswith("MSG_") and isinstance(v, str)}


def print_size_report(faces: List[Dict]) -> None:
    print("\n=== Packed Latin4 Atlas .rodata Estimate (ARMv7-A) ===")
    total = 0
    for f in faces:
        g_bytes = len(f["glyphs"]) * 12  # sizeof(struct a7r3_l4_glyph) == 12
        a_bytes = len(f["alpha"])
        s_bytes = 16                     # sizeof(struct a7r3_l4_font) == 16
        sub = g_bytes + a_bytes + s_bytes
        total += sub
        print(
            f"  {f['c_name']:22s} ({f['px_size']:2d}px {f['mode']:6s})  "
            f"asc={f['ascent']:2d} desc={f['descent']:2d} cap={f['cap_height']:2d}  "
            f"glyphs={g_bytes:4d}B  alpha={a_bytes:5d}B  total={sub:5d}B"
        )
    print(f"  TOTAL (4 faces): {total} B (compare unpacked a7r3_lut_view_font_en.h: 43,688 B)\n")


def print_fit_report(faces_by_key: Dict[str, Dict], cat: Dict[str, str]) -> int:
    def g(k: str, fallback: str = "") -> str:
        return cat.get(k, fallback)

    def check(surface: str, label: str, face_key: str, text: str, budget: int, hard: int = 0) -> bool:
        w = measure_w(faces_by_key[face_key], text)
        if w <= budget:
            tag = "OK   "
            ok = True
        elif hard and w <= hard:
            tag = "TIGHT"
            ok = False
        else:
            tag = "OVER "
            ok = False
        hard_s = f" (hard {hard})" if hard else ""
        print(f"  [{tag}] {surface:22s} | {face_key:6s} | {w:3d}/{budget:3d}px{hard_s:11s} | {label}: {text!r}")
        return ok

    def check_pair(surface: str, label: str, lk: str, lt: str, rk: str, rt: str,
                   gap: int, budget: int) -> bool:
        lw = measure_w(faces_by_key[lk], lt)
        rw = measure_w(faces_by_key[rk], rt)
        comb = lw + gap + rw
        tag = "OK   " if comb <= budget else "OVER "
        print(f"  [{tag}] {surface:22s} | {lk}+{rk:3s} | {comb:3d}/{budget:3d}px (L={lw},R={rw}) | {label}: {lt!r} + {rt!r}")
        return comb <= budget

    print("=== Layout Fit Check (actual tools/i18n/en_US.json strings) ===")
    issues = 0

    # Display Cal (168x416)
    for ok in [
        check("DCAL-001 header", "MSG_DCAL_TITLE", "title", g("MSG_DCAL_TITLE"), 92, 100),
        check("DCAL-006 row+val", "Color Temp (+10=34)", "body", g("MSG_DCAL_TEMP"), 94),
        check("DCAL-008 row+val", "Saturation (+10=34)", "body", g("MSG_DCAL_SAT"), 94),
        check("DCAL-010..012", "R/G/B Gain (+10=34)", "body", g("MSG_DCAL_RGAIN"), 94),
        check("DCAL-014 footer", "MSG_DCAL_HINT", "ui", g("MSG_DCAL_HINT"), 156, 164),
    ]:
        issues += 0 if ok else 1

    # Focus Bracket (168x260)
    for ok in [
        check("FBV-001 header", "MSG_FBV_TITLE", "title", g("MSG_FBV_TITLE"), 152, 160),
        check("FBV-002..003", "Start", "body", g("MSG_FBV_START"), 136),
        check("FBV-004/006", "Shots", "body", g("MSG_FBV_SHOTS"), 104),
        check_pair("FBV-008+009", "Dir + Near-Far", "body", g("MSG_FBV_DIR"), "body", g("MSG_FBV_NEAR_FAR"), 8, 136),
        check_pair("FBV-008+010", "Dir + Far-Near", "body", g("MSG_FBV_DIR"), "body", g("MSG_FBV_FAR_NEAR"), 8, 136),
        check_pair("FBV-008+011", "Dir + Around",   "body", g("MSG_FBV_DIR"), "body", g("MSG_FBV_AROUND"), 8, 136),
        check_pair("FBV-008+009 alt", "Dir. + Near-Far", "body", "Dir.", "body", g("MSG_FBV_NEAR_FAR"), 8, 136),
        check("FBV-012 footer", "MSG_FBV_HINT", "ui", g("MSG_FBV_HINT"), 160, 164),
    ]:
        issues += 0 if ok else 1

    # Radial Menu (216x216 ring + 640x480 configurator)
    for key in ["MSG_RAD_NONE", "MSG_RAD_DEXP", "MSG_RAD_CAL", "MSG_RAD_FB",
                "MSG_RAD_WAVE", "MSG_RAD_WB", "MSG_RAD_MASK", "MSG_RAD_LEXP"]:
        issues += 0 if check("RAD ring sector", key, "ui", g(key), 40, 48) else 1
    for lit in ["LUT", "4:3", "B14"]:
        issues += 0 if check("RAD ring literal", lit, "ui", lit, 40, 48) else 1
    issues += 0 if check("RAD-012 hub L1", "MSG_RAD_TITLE", "ui", g("MSG_RAD_TITLE"), 44, 52) else 1
    issues += 0 if check("RAD-013 hub L2", "MSG_RAD_ON", "ui", g("MSG_RAD_ON"), 32, 40) else 1
    issues += 0 if check("RAD-014 hub L2", "MSG_RAD_OFF", "ui", g("MSG_RAD_OFF"), 32, 40) else 1
    issues += 0 if check("RAD-015 cfg title", "MSG_RAD_CFG_TITLE", "title", g("MSG_RAD_CFG_TITLE"), 500) else 1
    issues += 0 if check("RAD-016 cfg Done", "MSG_RAD_CFG_DONE", "body", g("MSG_RAD_CFG_DONE"), 62) else 1
    issues += 0 if check("RAD-017 cfg hint", "MSG_RAD_CFG_HINT", "ui", g("MSG_RAD_CFG_HINT"), 616) else 1

    # WB Ext (168x416 sidebar + 74x88 HUD + 80x100 sampling box)
    issues += 0 if check("WB-001 header", "MSG_WB_TITLE", "title", g("MSG_WB_TITLE"), 92) else 1
    issues += 0 if check("WB-002 footer", "MSG_WB_HINT", "ui", g("MSG_WB_HINT"), 156, 164) else 1
    issues += 0 if check("WB-003 pill", "1/2", "ui", "1/2", 30, 34) else 1
    issues += 0 if check("WB-004 pill", "2/2", "ui", "2/2", 30, 34) else 1

    wb_pairs = [
        ("WB P1 Mode+Kelvin", g("MSG_WB_MODE"),   "body", g("MSG_WB_M_KLVN")),
        ("WB P1 Mode+Stock",  g("MSG_WB_MODE"),   "body", g("MSG_WB_M_OFF")),
        ("WB P1 Ext+15000K",  g("MSG_WB_KELVIN"), "num",  "15000K"),
        ("WB P1 Tint++10",    g("MSG_WB_TINT"),   "num",  "+10"),
        ("WB P1 Lock+S1",     g("MSG_WB_LOCK"),   "body", g("MSG_WB_L_S1")),
        ("WB P1 Lock+Locked", g("MSG_WB_LOCK"),   "body", g("MSG_WB_L_ON")),
        ("WB P1 Damp+V.Slow", g("MSG_WB_DAMP"),   "body", g("MSG_WB_D_VSL")),
        ("WB P1 Damp+Freeze", g("MSG_WB_DAMP"),   "body", g("MSG_WB_D_FRZ")),
        ("WB P1 Box+Off",     g("MSG_WB_BOX"),    "body", g("MSG_WB_OFF")),
        ("WB P2 WP+40%",      g("MSG_WB_WP"),     "num",  "40%"),
        ("WB P2 Warm++20%",   g("MSG_WB_WARM"),   "num",  "+20%"),
        ("WB P2 MidGM++10",   g("MSG_WB_MID_GM"), "num",  "+10"),
        ("WB P2 Cool++20%",   g("MSG_WB_COOL"),   "num",  "+20%"),
        ("WB P2 Clamp+High",  g("MSG_WB_CLAMP"),  "body", g("MSG_WB_HIGH")),
        ("WB P2 Sample+Run",  g("MSG_WB_SAMPLE"), "body", g("MSG_WB_EXEC")),
    ]
    for lbl, lt, rk, rt in wb_pairs:
        issues += 0 if check_pair("WB row combo", lbl, "body", lt, rk, rt, 6, 134) else 1

    # HUD pill 74x88 (72px inner)
    for k in ["MSG_WB_M_MON", "MSG_WB_M_KLVN", "MSG_WB_M_RAW", "MSG_WB_M_BIAS", "MSG_WB_L_ON"]:
        issues += 0 if check("WB HUD Row1", k, "ui", g(k), 64, 70) else 1
    issues += 0 if check("WB-043 HUD 15000K", "15000K (num)", "num", "15000K", 68, 72) else 1
    issues += 0 if check("WB-043 HUD 5500K",  "5500K (num)",  "num", "5500K",  68, 72) else 1

    # Sampling box header 80x19 (72px hard inner, <=64px target)
    for k in ["MSG_WB_BX_HOLD", "MSG_WB_BX_MOVE", "MSG_WB_BX_OK", "MSG_WB_BX_DARK"]:
        issues += 0 if check("WB-037..040 box", k, "ui", g(k), 64, 72) else 1
    print("  -- Split-error candidates for new MSG_WB_BX_ERR (choose <=64px):")
    for cand in ["Sample Err", "Error", "Err"]:
        check("WB-040b candidate", "split err", "ui", cand, 64, 72)

    print(f"=== Fit Check Summary: {issues} item(s) over target budget ===\n")
    return issues


def draw_preview_png(faces_by_key: Dict[str, Dict], cat: Dict[str, str], out_png: Path) -> None:
    samples = [
        ("title", cat.get("MSG_DCAL_TITLE", "Display Cal")),
        ("title", cat.get("MSG_FBV_TITLE", "Focus Bracket")),
        ("title", cat.get("MSG_WB_TITLE", "WB Ext")),
        ("title", cat.get("MSG_RAD_CFG_TITLE", "Radial Menu Setup")),
        ("body",  "Direction  Near-Far  Far-Near  Around"),
        ("body",  "AWB Damping  V.Slow  Freeze  Locked"),
        ("body",  "White Point  Sample Now  Sample Box"),
        ("num",   "1500K  5500K  15000K  +10  -20%  ±50%"),
        ("ui",    "LUT D-Exp Cal Brk Wave WB 4:3 B14 Mask L-Exp Empty"),
        ("ui",    "Hold WB  Moving  WB OK  Too Dark  Sample Err  Error  Err"),
        ("ui",    cat.get("MSG_DCAL_HINT", "")),
        ("ui",    cat.get("MSG_FBV_HINT", "")),
        ("ui",    cat.get("MSG_WB_HINT", "")),
        ("ui",    "".join(chr(c) for c in range(0x20, 0x7F)) + "±"),
    ]
    w, row_h = 460, 22
    img = Image.new("RGB", (w, 16 + len(samples) * row_h), (18, 20, 24))
    px = img.load()
    y_cursor = 14
    for fkey, text in samples:
        face = faces_by_key[fkey]
        by_cp = face["by_cp"]
        q = by_cp[ord("?")]
        pen_x = 10
        base_y = y_cursor + face["cap_height"]
        for ch in text:
            g = by_cp.get(ord(ch), q)
            gw, gh = g["w"], g["h"]
            pix = g["pixels"]
            for gy in range(gh):
                dy = base_y + g["yoff"] + gy
                if 0 <= dy < img.height:
                    for gx in range(gw):
                        dx = pen_x + g["xoff"] + gx
                        if 0 <= dx < w:
                            a = pix[gy * gw + gx]
                            if a:
                                br, bg, bb = px[dx, dy]
                                px[dx, dy] = (
                                    (245 * a + br * (15 - a) + 7) // 15,
                                    (245 * a + bg * (15 - a) + 7) // 15,
                                    (245 * a + bb * (15 - a) + 7) // 15,
                                )
            pen_x += g["xadvance"]
        y_cursor += row_h

    out_png.parent.mkdir(parents=True, exist_ok=True)
    big = img.resize((w * 3, img.height * 3), Image.Resampling.NEAREST)
    big.save(out_png)
    print(f"[gen_latin4_atlas] Wrote 3x preview: {out_png}")


def main() -> int:
    ap = argparse.ArgumentParser()
    ap.add_argument("--check", action="store_true", help="Fail if output header differs.")
    ap.add_argument("--mode", choices=("direct", "ss2"), default="ss2")
    ap.add_argument("--title-px", type=int, default=15)
    ap.add_argument("--body-px",  type=int, default=13)
    ap.add_argument("--num-px",   type=int, default=13)
    ap.add_argument("--ui-px",    type=int, default=11)
    ap.add_argument("--skip-hash-check", action="store_true")
    ap.add_argument("--preview-png", type=Path, default=None)
    ap.add_argument("--no-report", action="store_true")
    args = ap.parse_args()

    otf_hashes: Dict[str, str] = {}
    for fname, expected in EXPECTED_SHA256.items():
        p = FONT_DIR / fname
        if not p.is_file():
            print(f"[gen_latin4_atlas] ERROR: missing staged font {p}", file=sys.stderr)
            return 2
        actual = sha256_file(p)
        if not args.skip_hash_check and actual != expected:
            print(f"[gen_latin4_atlas] ERROR: SHA-256 mismatch for {fname}: {actual} != {expected}", file=sys.stderr)
            return 2
        otf_hashes[fname] = actual

    specs: List[Tuple[str, str, str, int]] = [
        ("title", "g_a7r3_l4_title_15b", "SourceSansPro-Bold.otf",     args.title_px),
        ("body",  "g_a7r3_l4_body_13r",  "SourceSansPro-Regular.otf",  args.body_px),
        ("num",   "g_a7r3_l4_num_13b",   "SourceSansPro-Bold.otf",     args.num_px),
        ("ui",    "g_a7r3_l4_ui_11s",    "SourceSansPro-Semibold.otf", args.ui_px),
    ]
    faces: List[Dict] = []
    faces_by_key: Dict[str, Dict] = {}
    for key, cname, fname, px in specs:
        f = build_face(cname, FONT_DIR / fname, px, args.mode)
        faces.append(f)
        faces_by_key[key] = f

    content = render_header(faces, otf_hashes, args.mode)
    out_bytes = content.encode("utf-8")

    if args.check:
        if not OUT_H.is_file():
            print(f"[gen_latin4_atlas] FAIL: {OUT_H} does not exist", file=sys.stderr)
            return 1
        cur_bytes = OUT_H.read_bytes()
        if cur_bytes != out_bytes:
            print(f"[gen_latin4_atlas] FAIL: {OUT_H} differs from regenerated output", file=sys.stderr)
            return 1
        print(f"[gen_latin4_atlas] OK: {OUT_H} matches regenerated output ({len(out_bytes)} B)")
    else:
        OUT_H.write_bytes(out_bytes)
        print(f"[gen_latin4_atlas] Wrote {OUT_H} ({len(out_bytes)} B)")

    if not args.no_report:
        print_size_report(faces)
        cat = load_en_catalog()
        print_fit_report(faces_by_key, cat)

    if args.preview_png is not None:
        draw_preview_png(faces_by_key, load_en_catalog(), args.preview_png)

    return 0


if __name__ == "__main__":
    raise SystemExit(main())