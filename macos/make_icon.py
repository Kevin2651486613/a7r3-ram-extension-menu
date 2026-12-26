#!/usr/bin/env python3
"""Render the A7R3 Injector app icon (Claude-orange palette).

Requires Pillow and numpy.  Usage:
    python3 macos/make_icon.py [OUTPUT.png]
"""
from __future__ import annotations

import pathlib
import sys

import numpy as np
from PIL import Image, ImageColor, ImageDraw, ImageFilter, ImageOps

SIZE = 1024
SS = 2                      # supersampling factor for crisp edges
W = SIZE * SS


def rgb(hex_value: str) -> tuple[int, int, int]:
    return ImageColor.getrgb(hex_value)


def rounded_mask(box: tuple[float, float, float, float], radius: float) -> Image.Image:
    mask = Image.new("L", (W, W), 0)
    ImageDraw.Draw(mask).rounded_rectangle(
        [round(v * SS) for v in box], radius=round(radius * SS), fill=255
    )
    return mask


def background_layer() -> Image.Image:
    """Warm Claude-orange squircle with a soft top-left light."""
    yy, xx = np.mgrid[0:W, 0:W].astype(np.float32)
    xx /= W - 1
    yy /= W - 1
    t = np.clip(0.52 * xx + 0.60 * yy, 0.0, 1.0)

    top = np.array(rgb("#E9916D"), dtype=np.float32)
    bottom = np.array(rgb("#C25C3B"), dtype=np.float32)
    layer = top[None, None, :] + (bottom - top)[None, None, :] * t[..., None]

    # Soft glow toward the upper-left keeps the flat orange from feeling dull.
    glow = np.exp(-(((xx - 0.30) / 0.48) ** 2 + ((yy - 0.22) / 0.42) ** 2))
    light = np.array((255, 221, 196), dtype=np.float32)
    layer = layer + (light - layer) * (glow * 0.20)[..., None]

    # A tiny amount of deterministic grain avoids banding in the gradient.
    rng = np.random.default_rng(20261226)
    layer += rng.normal(0.0, 0.55, (W, W, 1)).astype(np.float32)
    layer = np.clip(layer, 0, 255).astype(np.uint8)

    rgba = Image.fromarray(layer, "RGB").convert("RGBA")
    rgba.putalpha(rounded_mask((92, 80, 932, 920), 208))
    return rgba


def draw_icon_glyph() -> Image.Image:
    """Cream camera silhouette; an ivory down-arrow inside the lens means inject."""
    glyph = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    d = ImageDraw.Draw(glyph)

    # Camera body and viewfinder hump.
    body_box = (228, 386, 796, 738)
    hump_box = (392, 306, 632, 462)
    body_fill = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    gradient = Image.linear_gradient("L").resize((W, W), Image.Resampling.BICUBIC)
    warmed = ImageOps.colorize(gradient, black="#FFFCF7", white="#FBE9D8").convert("RGBA")
    mask = Image.new("L", (W, W), 0)
    md = ImageDraw.Draw(mask)
    md.rounded_rectangle([round(v * SS) for v in body_box], radius=round(78 * SS), fill=255)
    md.rounded_rectangle([round(v * SS) for v in hump_box], radius=round(54 * SS), fill=255)
    warmed.putalpha(mask)
    body_fill.alpha_composite(warmed)
    # Subtle warm shading at the lower edge of the camera.
    shade = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shade)
    sd.rounded_rectangle([round(228 * SS), round(680 * SS), round(796 * SS), round(738 * SS)], radius=round(60 * SS), fill=(181, 95, 67, 30))
    shade.putalpha(Image.composite(shade.getchannel("A"), Image.new("L", (W, W), 0), mask))
    body_fill.alpha_composite(shade)
    glyph.alpha_composite(body_fill)

    # Small status lamp on the body shoulder.
    d = ImageDraw.Draw(glyph)
    d.ellipse([round(736 * SS), round(414 * SS), round(766 * SS), round(444 * SS)], fill=rgb("#D97757") + (255,))

    # Lens: deep espresso disc, a thin cream ring, and the down-arrow.
    cx, cy = 512, 562
    d.ellipse([round((cx - 132) * SS), round((cy - 132) * SS), round((cx + 132) * SS), round((cy + 132) * SS)], fill=rgb("#2A211D") + (255,))
    ring_r = 108
    d.ellipse([round((cx - ring_r) * SS), round((cy - ring_r) * SS), round((cx + ring_r) * SS), round((cy + ring_r) * SS)], outline=rgb("#FFDCC8") + (255,), width=round(9 * SS))
    # Down arrow (shaft + head), centred on the lens.
    arrow = rgb("#FFF8F0") + (255,)
    d.rounded_rectangle([round((cx - 16) * SS), round(500 * SS), round((cx + 16) * SS), round(588 * SS)], radius=round(15 * SS), fill=arrow)
    d.polygon([(round(458 * SS), round(574 * SS)), (round(566 * SS), round(574 * SS)), (round(512 * SS), round(638 * SS))], fill=arrow)
    return glyph


def render_icon() -> Image.Image:
    # Soft drop shadow behind the rounded tile.
    shadow = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    sd = ImageDraw.Draw(shadow)
    sd.rounded_rectangle((92, 80 + 20, 932, 920 + 20), radius=208, fill=(44, 24, 14, 95))
    shadow = shadow.filter(ImageFilter.GaussianBlur(28))

    canvas = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    canvas.alpha_composite(shadow)
    background = background_layer()
    # Hairline inner rim adds a little glassy definition to the tile edge.
    rim = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    ImageDraw.Draw(rim).rounded_rectangle(
        [round(v * SS) for v in (101, 89, 923, 911)], radius=round(200 * SS),
        outline=(255, 255, 255, 46), width=round(3 * SS)
    )
    background.alpha_composite(rim)
    canvas.alpha_composite(background.resize((SIZE, SIZE), Image.Resampling.LANCZOS))

    glyph = draw_icon_glyph()
    # Drop shadow for the camera glyph.
    a = glyph.getchannel("A").filter(ImageFilter.GaussianBlur(round(15 * SS)))
    a = a.point(lambda v: int(v * 0.26))
    gs = Image.new("RGBA", (W, W), (73, 32, 15, 0))
    gs.putalpha(a)
    gs_shift = Image.new("RGBA", (W, W), (0, 0, 0, 0))
    gs_shift.alpha_composite(gs, (0, round(12 * SS)))
    down = Image.new("RGBA", (SIZE, SIZE), (0, 0, 0, 0))
    down.alpha_composite(gs_shift.resize((SIZE, SIZE), Image.Resampling.LANCZOS))
    canvas.alpha_composite(down)
    canvas.alpha_composite(glyph.resize((SIZE, SIZE), Image.Resampling.LANCZOS))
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
