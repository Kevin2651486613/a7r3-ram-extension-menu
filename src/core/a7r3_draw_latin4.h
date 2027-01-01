#ifndef A7R3_DRAW_LATIN4_H
#define A7R3_DRAW_LATIN4_H

#include <stdint.h>

/*
 * Packed 4-bit alpha Latin text renderer (Phase 3 shared OSD core).
 *
 * Separate from src/core/a7r3_draw.{h,c} so existing Chinese alpha4 bitmaps
 * (a7r3_draw_alpha4_s) and fixed 5x7 ASCII (a7r3_draw_text_ascii_s) stay untouched.
 *
 * Packing: row-major, 2 pixels per byte, byte-aligned per glyph.
 *   even linear pixel index (y * w + x) -> high nibble (byte >> 4)
 *   odd  linear pixel index (y * w + x) -> low  nibble (byte & 0x0Fu)
 *   trailing nibble when (w * h) is odd is zero-padded.
 *
 * Repertoire: printable ASCII U+0020..U+007E (95) + U+00B1 '±' (1) = 96 glyphs.
 * Any other codepoint or malformed/overlong/truncated UTF-8 sequence maps to '?'.
 */

#define A7R3_L4_CP_FIRST    0x20u
#define A7R3_L4_CP_LAST     0x7Eu
#define A7R3_L4_CP_PM       0x00B1u
#define A7R3_L4_GLYPH_COUNT 96u

struct a7r3_l4_glyph {
    uint16_t cp;
    uint8_t  w;
    uint8_t  h;
    int8_t   xoff;      /* left bearing relative to pen x */
    int8_t   yoff;      /* top offset relative to baseline_y (negative = above) */
    uint8_t  xadvance;  /* horizontal pen advance in px */
    uint8_t  _pad;
    uint32_t data_off;  /* byte offset into alpha_packed */
};

struct a7r3_l4_font {
    uint8_t  ascent;       /* px above baseline (positive) */
    uint8_t  descent;      /* px below baseline (positive magnitude) */
    uint8_t  cap_height;   /* px above baseline of 'H' for vertical centering */
    uint8_t  glyph_count;  /* 96 for standard atlas */
    uint32_t alpha_size;   /* byte length of alpha_packed for bounds checks */
    const struct a7r3_l4_glyph *glyphs;
    const uint8_t *alpha_packed;
};

#ifndef A7R3_LATIN4_NO_EMBEDDED_FONTS
#include "a7r3_latin4_font.h"
#endif

/* Measure total advance width in px using the exact decoder/lookup as drawing. */
int a7r3_l4_measure_w(const struct a7r3_l4_font *font, const char *utf8);

/*
 * Draw UTF-8 string into an RGBA4444 buffer of size (cw, ch) with row stride.
 * Rejects NULL pointers, non-positive dimensions, or stride < cw (returns 0).
 * Handles transparent (ba=0), opaque (ba=15), and intermediate RGBA4444 backgrounds
 * with zero heap allocation and zero runtime integer division libcalls.
 * Returns total advance width (clamped to INT_MAX).
 */
int a7r3_l4_draw_s(uint16_t *buf, int stride, int cw, int ch,
                   int x, int baseline_y,
                   const struct a7r3_l4_font *font, const char *utf8, uint16_t fg);

/* Center horizontally on cx and visually center cap height on cy. */
int a7r3_l4_draw_centered_s(uint16_t *buf, int stride, int cw, int ch,
                            int cx, int cy,
                            const struct a7r3_l4_font *font, const char *utf8, uint16_t fg);

/* Right-align string so its measured advance ends at right_x. */
int a7r3_l4_draw_right_s(uint16_t *buf, int stride, int cw, int ch,
                         int right_x, int baseline_y,
                         const struct a7r3_l4_font *font, const char *utf8, uint16_t fg);

#endif /* A7R3_DRAW_LATIN4_H */