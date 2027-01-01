#ifndef A7R3_LATIN4_NO_EMBEDDED_FONTS
#define A7R3_LATIN4_DEFINE_TABLES
#endif

#include "a7r3_draw_latin4.h"

#ifdef A7R3_LATIN4_DEFINE_TABLES
#undef A7R3_LATIN4_DEFINE_TABLES
#endif

#include <limits.h>
#include <stddef.h>

static int l4_is_cont(uint8_t b)
{
    return (b >= 0x80u && b <= 0xBFu);
}

/*
 * Strict RFC 3629 UTF-8 decoder:
 * - Returns 0x0020..0x007E or 0x00B1 when valid and supported.
 * - Valid unsupported multi-byte codepoints consume the full sequence (single '?').
 * - Invalid/overlong/surrogate/truncated bytes consume 1 byte without reading past '\0'.
 */
static uint32_t l4_decode_utf8(const uint8_t **pp)
{
    const uint8_t *p = *pp;
    uint8_t b0 = p[0];

    if (b0 < 0x80u) {
        *pp = p + 1;
        return b0;
    }

    if (b0 >= 0xC2u && b0 <= 0xDFu) {
        uint8_t b1 = p[1];
        if (l4_is_cont(b1)) {
            *pp = p + 2;
            return (((uint32_t)(b0 & 0x1Fu)) << 6) | (uint32_t)(b1 & 0x3Fu);
        }
        *pp = p + 1;
        return 0xFFFDu;
    }

    if (b0 >= 0xE0u && b0 <= 0xEFu) {
        uint8_t b1 = p[1];
        if (l4_is_cont(b1)) {
            uint8_t b2 = p[2];
            int overlong = (b0 == 0xE0u && b1 < 0xA0u);
            int surrogate = (b0 == 0xEDu && b1 >= 0xA0u);
            if (!overlong && !surrogate && l4_is_cont(b2)) {
                *pp = p + 3;
                return 0xFFFDu;
            }
        }
        *pp = p + 1;
        return 0xFFFDu;
    }

    if (b0 >= 0xF0u && b0 <= 0xF4u) {
        uint8_t b1 = p[1];
        if (l4_is_cont(b1)) {
            uint8_t b2 = p[2];
            int overlong = (b0 == 0xF0u && b1 < 0x90u);
            int too_high = (b0 == 0xF4u && b1 >= 0x90u);
            if (!overlong && !too_high && l4_is_cont(b2)) {
                uint8_t b3 = p[3];
                if (l4_is_cont(b3)) {
                    *pp = p + 4;
                    return 0xFFFDu;
                }
            }
        }
        *pp = p + 1;
        return 0xFFFDu;
    }

    *pp = p + 1;
    return 0xFFFDu;
}

static const struct a7r3_l4_glyph *l4_find_exact(const struct a7r3_l4_font *font, uint32_t cp)
{
    uint32_t i;

    if (font->glyph_count == A7R3_L4_GLYPH_COUNT) {
        if (cp >= A7R3_L4_CP_FIRST && cp <= A7R3_L4_CP_LAST) {
            uint32_t idx = cp - A7R3_L4_CP_FIRST;
            if (font->glyphs[idx].cp == cp) {
                return &font->glyphs[idx];
            }
        } else if (cp == A7R3_L4_CP_PM) {
            if (font->glyphs[A7R3_L4_GLYPH_COUNT - 1u].cp == cp) {
                return &font->glyphs[A7R3_L4_GLYPH_COUNT - 1u];
            }
        }
    }

    for (i = 0u; i < font->glyph_count; i++) {
        if (font->glyphs[i].cp == cp) {
            return &font->glyphs[i];
        }
    }
    return NULL;
}

static const struct a7r3_l4_glyph *l4_lookup_glyph(const struct a7r3_l4_font *font, uint32_t cp)
{
    const struct a7r3_l4_glyph *g;

    if (!font->glyphs || font->glyph_count == 0u) {
        return NULL;
    }

    g = l4_find_exact(font, cp);
    if (g) {
        return g;
    }
    return l4_find_exact(font, (uint32_t)'?');
}

/* Exact rounded division num / den for 0 <= num <= 15 * den, zero libcalls. */
static uint32_t l4_div_u4_round(uint32_t num, uint32_t den)
{
    uint32_t q = 0u;
    uint32_t rem = num + (den >> 1);
    uint32_t d;

    d = den << 3;
    if (rem >= d) { rem -= d; q |= 8u; }
    d = den << 2;
    if (rem >= d) { rem -= d; q |= 4u; }
    d = den << 1;
    if (rem >= d) { rem -= d; q |= 2u; }
    if (rem >= den) { q |= 1u; }
    return (q > 15u) ? 15u : q;
}

static uint16_t l4_blend_rgba4444(uint16_t bg, uint16_t fg, uint32_t cov)
{
    uint32_t fa = (uint32_t)(fg & 0x0Fu);
    uint32_t a = (fa == 0x0Fu) ? cov : ((fa * cov + 7u) / 15u);
    uint32_t fr, fg_g, fb;
    uint32_t br, bg_g, bb, ba;
    uint32_t ia, r, g_c, b;

    if (a == 0u) {
        return bg;
    }

    fr   = (uint32_t)((fg >> 12) & 0x0Fu);
    fg_g = (uint32_t)((fg >> 8)  & 0x0Fu);
    fb   = (uint32_t)((fg >> 4)  & 0x0Fu);

    ba   = (uint32_t)(bg & 0x0Fu);
    if (a == 0x0Fu) {
        return (uint16_t)((fr << 12) | (fg_g << 8) | (fb << 4) | 0x0Fu);
    }
    if (ba == 0u) {
        /* Transparent backing (e.g., overlay ring/box): avoid black halo. */
        return (uint16_t)((fr << 12) | (fg_g << 8) | (fb << 4) | a);
    }

    br   = (uint32_t)((bg >> 12) & 0x0Fu);
    bg_g = (uint32_t)((bg >> 8)  & 0x0Fu);
    bb   = (uint32_t)((bg >> 4)  & 0x0Fu);
    ia   = 15u - a;

    if (ba == 0x0Fu) {
        /* Matches a7r3_draw_alpha4_s identically on opaque panels. */
        r   = (fr * a + br * ia + 7u) / 15u;
        g_c = (fg_g * a + bg_g * ia + 7u) / 15u;
        b   = (fb * a + bb * ia + 7u) / 15u;
        return (uint16_t)((r << 12) | (g_c << 8) | (b << 4) | 0x0Fu);
    }

    /* Straight-alpha Porter-Duff src-over on semi-transparent backing. */
    {
        uint32_t s_w = a * 15u;
        uint32_t d_w = ba * ia;
        uint32_t oa_num = s_w + d_w;
        uint32_t oa = (oa_num + 7u) / 15u;

        r   = l4_div_u4_round(fr * s_w + br * d_w, oa_num);
        g_c = l4_div_u4_round(fg_g * s_w + bg_g * d_w, oa_num);
        b   = l4_div_u4_round(fb * s_w + bb * d_w, oa_num);
        if (oa > 15u) {
            oa = 15u;
        }
        return (uint16_t)((r << 12) | (g_c << 8) | (b << 4) | oa);
    }
}

static void l4_blit_glyph(uint16_t *buf, int stride, int cw, int ch,
                          int64_t pen_x, int64_t baseline_y,
                          const struct a7r3_l4_font *font,
                          const struct a7r3_l4_glyph *g, uint16_t fg)
{
    int64_t px_x, px_y;
    int64_t gx0, gy0, gx1, gy1, gx, gy;
    uint32_t n_px, n_bytes;

    if (g->w == 0u || g->h == 0u || !font->alpha_packed) {
        return;
    }

    n_px = (uint32_t)g->w * (uint32_t)g->h;
    n_bytes = (n_px + 1u) >> 1;
    if (g->data_off > font->alpha_size || n_bytes > font->alpha_size - g->data_off) {
        return;
    }

    px_x = pen_x + (int64_t)g->xoff;
    px_y = baseline_y + (int64_t)g->yoff;
    if (px_x >= (int64_t)cw || px_y >= (int64_t)ch ||
        px_x + (int64_t)g->w <= 0 || px_y + (int64_t)g->h <= 0) {
        return;
    }

    gx0 = (px_x < 0) ? -px_x : 0;
    gy0 = (px_y < 0) ? -px_y : 0;
    gx1 = (px_x + (int64_t)g->w > (int64_t)cw) ? ((int64_t)cw - px_x) : (int64_t)g->w;
    gy1 = (px_y + (int64_t)g->h > (int64_t)ch) ? ((int64_t)ch - px_y) : (int64_t)g->h;

    for (gy = gy0; gy < gy1; gy++) {
        int dy = (int)(px_y + gy);
        uint16_t *row = buf + (size_t)dy * (size_t)stride;
        uint32_t g_row_off = (uint32_t)gy * (uint32_t)g->w;

        for (gx = gx0; gx < gx1; gx++) {
            uint32_t p_idx = g_row_off + (uint32_t)gx;
            uint8_t packed = font->alpha_packed[g->data_off + (p_idx >> 1)];
            uint32_t cov = (p_idx & 1u) ? (uint32_t)(packed & 0x0Fu) : (uint32_t)(packed >> 4);
            if (cov != 0u) {
                int dx = (int)(px_x + gx);
                row[dx] = l4_blend_rgba4444(row[dx], fg, cov);
            }
        }
    }
}

static int l4_measure_i64_to_int(int64_t total)
{
    if (total <= 0) {
        return 0;
    }
    return (total > (int64_t)INT_MAX) ? INT_MAX : (int)total;
}

int a7r3_l4_measure_w(const struct a7r3_l4_font *font, const char *utf8)
{
    const uint8_t *p;
    int64_t total = 0;

    if (!font || !utf8 || !font->glyphs || font->glyph_count == 0u) {
        return 0;
    }

    p = (const uint8_t *)utf8;
    while (*p != 0u) {
        uint32_t cp = l4_decode_utf8(&p);
        const struct a7r3_l4_glyph *g = l4_lookup_glyph(font, cp);
        if (g) {
            total += (int64_t)g->xadvance;
        }
    }
    return l4_measure_i64_to_int(total);
}

static int l4_draw_impl(uint16_t *buf, int stride, int cw, int ch,
                        int64_t start_x, int64_t baseline_y,
                        const struct a7r3_l4_font *font, const char *utf8, uint16_t fg)
{
    const uint8_t *p;
    int64_t pen_x = start_x;
    int64_t total = 0;

    if (!buf || !font || !utf8 || !font->glyphs || font->glyph_count == 0u) {
        return 0;
    }
    if (stride <= 0 || cw <= 0 || ch <= 0 || stride < cw) {
        return 0;
    }

    p = (const uint8_t *)utf8;
    while (*p != 0u) {
        uint32_t cp = l4_decode_utf8(&p);
        const struct a7r3_l4_glyph *g = l4_lookup_glyph(font, cp);
        if (g) {
            l4_blit_glyph(buf, stride, cw, ch, pen_x, baseline_y, font, g, fg);
            pen_x += (int64_t)g->xadvance;
            total += (int64_t)g->xadvance;
        }
    }
    return l4_measure_i64_to_int(total);
}

int a7r3_l4_draw_s(uint16_t *buf, int stride, int cw, int ch,
                   int x, int baseline_y,
                   const struct a7r3_l4_font *font, const char *utf8, uint16_t fg)
{
    return l4_draw_impl(buf, stride, cw, ch, (int64_t)x, (int64_t)baseline_y, font, utf8, fg);
}

int a7r3_l4_draw_centered_s(uint16_t *buf, int stride, int cw, int ch,
                            int cx, int cy,
                            const struct a7r3_l4_font *font, const char *utf8, uint16_t fg)
{
    int64_t w;
    int64_t base_y;

    if (!buf || !font || !utf8 || stride <= 0 || cw <= 0 || ch <= 0 || stride < cw) {
        return 0;
    }

    w = (int64_t)a7r3_l4_measure_w(font, utf8);
    base_y = (int64_t)cy + (int64_t)((font->cap_height + 1u) >> 1);
    return l4_draw_impl(buf, stride, cw, ch, (int64_t)cx - (w / 2), base_y, font, utf8, fg);
}

int a7r3_l4_draw_right_s(uint16_t *buf, int stride, int cw, int ch,
                         int right_x, int baseline_y,
                         const struct a7r3_l4_font *font, const char *utf8, uint16_t fg)
{
    int64_t w;

    if (!buf || !font || !utf8 || stride <= 0 || cw <= 0 || ch <= 0 || stride < cw) {
        return 0;
    }

    w = (int64_t)a7r3_l4_measure_w(font, utf8);
    return l4_draw_impl(buf, stride, cw, ch, (int64_t)right_x - w, (int64_t)baseline_y,
                        font, utf8, fg);
}