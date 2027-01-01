#!/usr/bin/env python3
"""Render the A7R3 Injector app icon: the title-bar SealMark (white 拓 on orange).

Requires Pillow and macOS Songti SC Black. Usage:
    python3 macos/make_icon.py [OUTPUT.png]
"""
from __future__ import annotations

import pathlib
import sys

from PIL import Image, ImageDraw, ImageFilter, ImageFont

SIZE = 1024
SS = 2
W = SIZE * SS

# Matches Theme.accent (light) and Theme.sealInk in macos/Theme.swift.
ACCENT = "#C0452A"
SEAL_INK = "#FFF6EC"
TILE = (92, 80, 932, 920)
RADIUS = 208
FONT_PATH = "/System/Library/Fonts/Supplemental/Songti.ttc"
FONT_INDEX = 0  # Songti SC Black, same face as STSongti-SC-Black in the UI.


def render_icon() -> Image.Image:
    shadow = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    ImageDraw.Draw(shadow).rounded_rectangle(
        (TILE[0], TILE[1] + 20, TILE[2], TILE[3] + 20),
        radius=RADIUS,
        fill=(44, 24, 14, 95),
    )
    shadow = shadow.filter(ImageFilter.GaussianBlur(28))

    canvas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    canvas.alpha_composite(shadow)

    tile = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    draw = ImageDraw.Draw(tile)
    draw.rounded_rectangle(
        [round(v * SS) for v in TILE], radius=round(RADIUS * SS), fill=ACCENT
    )

    font = ImageFont.truetype(
        FONT_PATH, round((TILE[2] - TILE[0]) * 0.56 * SS), index=FONT_INDEX
    )
    cx = (TILE[0] + TILE[2]) / 2 * SS
    cy = (TILE[1] + TILE[3]) / 2 * SS
    box = draw.textbbox((0, 0), "拓", font=font)
    x = cx - (box[2] - box[0]) / 2 - box[0]
    y = cy - (box[3] - box[1]) / 2 - box[1]
    draw.text((x, y), "拓", font=font, fill=SEAL_INK)

    canvas.alpha_composite(tile.resize((SIZE, SIZE), Image.Resampling.LANCZOS))
    return canvas


def main() -> int:
    out = pathlib.Path(sys.argv[1]) if len(sys.argv) > 1 else pathlib.Path(__file__).with_name("AppIcon.png")
    out.parent.mkdir(parents=True, exist_ok=True)
    icon = render_icon()
    icon.save(out, "PNG")
    print(f"Wrote {out} ({out.stat().st_size} bytes)")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())
