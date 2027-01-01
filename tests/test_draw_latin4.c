#include <assert.h>
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "src/core/a7r3_draw_latin4.h"

#define RGBA(r, g, b, a) \
    ((uint16_t)((((unsigned)(r) & 0xFu) << 12) | \
                (((unsigned)(g) & 0xFu) << 8)  | \
                (((unsigned)(b) & 0xFu) << 4)  | \
                ((unsigned)(a) & 0xFu)))

static int g_checks = 0;
#define CHECK(cond) do { \
    g_checks++; \
    if (!(cond)) { \
        fprintf(stderr, "FAIL line %d: %s\n", __LINE__, #cond); \
        return 1; \
    } \
} while (0)

/* Synthetic packed 4-bit alpha glyphs:
 * ' ' : 0x0, adv=4
 * 'A' : 3x3 (9 px -> 5 bytes, odd pixel count + trailing nibble=0x0)
 * 'B' : 4x2 (8 px -> 4 bytes, even pixel count, xoff=-1, yoff=-1 descender test)
 * '?' : 2x2 (4 px -> 2 bytes, solid 0xF)
 * '±' : 3x1 (3 px -> 2 bytes, high/low/high, yoff=-2)
 */
static const uint8_t k_syn_alpha[] = {
    /* 'A' at offset 0 (3x3 = 9 px): [15, 8, 0,  4, 15, 2,  1, 0, 12] + pad 0 */
    0xF8u, 0x04u, 0xF2u, 0x10u, 0xC0u,
    /* 'B' at offset 5 (4x2 = 8 px): [10, 5, 15, 0,  0, 15, 5, 10] */
    0xA5u, 0xF0u, 0x0Fu, 0x5Au,
    /* '?' at offset 9 (2x2 = 4 px): all 15 */
    0xFFu, 0xFFu,
    /* '±' at offset 11 (3x1 = 3 px): [15, 7, 15] + pad 0 */
    0xF7u, 0xF0u,
};

static const struct a7r3_l4_glyph k_syn_glyphs[] = {
    { 0x0020u, 0u, 0u,  0,  0, 4u, 0u,  0u },
    { 0x0041u, 3u, 3u,  0, -3, 5u, 0u,  0u }, /* A */
    { 0x0042u, 4u, 2u, -1, -1, 6u, 0u,  5u }, /* B: spans y=-1..0 (descender) */
    { 0x003Fu, 2u, 2u,  0, -2, 3u, 0u,  9u }, /* ? */
    { 0x00B1u, 3u, 1u,  0, -2, 4u, 0u, 11u }, /* ± */
    { 0x0058u, 2u, 2u,  0, -2, 3u, 0u, 99u }, /* X: deliberately corrupt data_off */
};

static const struct a7r3_l4_font k_syn_font = {
    4u, 1u, 3u, 6u, (uint32_t)sizeof(k_syn_alpha), k_syn_glyphs, k_syn_alpha
};

static void fill_buf(uint16_t *p, size_t n, uint16_t v)
{
    size_t i;
    for (i = 0; i < n; i++) p[i] = v;
}

static int test_synthetic_core(void)
{
    enum { GUARD = 16, W = 12, H = 8, STRIDE = 16 };
    uint16_t backing[GUARD + STRIDE * H + GUARD];
    uint16_t *buf = backing + GUARD;
    const uint16_t CANARY = 0xBEEFu;
    size_t i;
    int mw, dw;

    /* 1. Odd-width nibble extraction & opaque blending (matches a7r3_draw_alpha4_s) */
    fill_buf(backing, sizeof(backing) / sizeof(backing[0]), CANARY);
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 15));
    dw = a7r3_l4_draw_s(buf, STRIDE, W, H, 1, 5, &k_syn_font, "A", RGBA(15, 0, 15, 15));
    CHECK(dw == 5);
    CHECK(buf[2 * STRIDE + 1] == RGBA(15, 0, 15, 15)); /* cov=15 */
    CHECK(buf[2 * STRIDE + 2] == RGBA(8, 0, 8, 15));   /* (15*8+7)/15 = 8 */
    CHECK(buf[2 * STRIDE + 3] == RGBA(0, 0, 0, 15));   /* cov=0 untouched */
    CHECK(buf[3 * STRIDE + 1] == RGBA(4, 0, 4, 15));   /* cov=4 */
    CHECK(buf[3 * STRIDE + 2] == RGBA(15, 0, 15, 15)); /* cov=15 */
    CHECK(buf[3 * STRIDE + 3] == RGBA(2, 0, 2, 15));   /* cov=2 */
    CHECK(buf[4 * STRIDE + 1] == RGBA(1, 0, 1, 15));   /* cov=1 */
    CHECK(buf[4 * STRIDE + 3] == RGBA(12, 0, 12, 15)); /* cov=12 (9th px, high nibble) */
    /* Stride padding cols [W..STRIDE-1] & guards must remain untouched */
    for (i = 0; i < GUARD; i++) {
        CHECK(backing[i] == CANARY);
        CHECK(backing[GUARD + STRIDE * H + i] == CANARY);
    }
    for (i = 0; i < H; i++) {
        CHECK(buf[i * STRIDE + W] == RGBA(0, 0, 0, 15));
        CHECK(buf[i * STRIDE + STRIDE - 1] == RGBA(0, 0, 0, 15));
    }

    /* 2. Transparent backing (ba=0) preserves straight alpha (no black halo) */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 0));
    dw = a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 5, &k_syn_font, "A", RGBA(15, 10, 5, 15));
    CHECK(dw == 5);
    CHECK(buf[2 * STRIDE + 0] == RGBA(15, 10, 5, 15));
    CHECK(buf[2 * STRIDE + 1] == RGBA(15, 10, 5, 8));
    CHECK(buf[2 * STRIDE + 2] == RGBA(0, 0, 0, 0));

    /* 3. Semi-transparent backing (ba=8) + partial cov (7) -> valid Porter-Duff */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 15, 8));
    dw = a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 3, &k_syn_font, "\xC2\xB1", RGBA(15, 0, 0, 15));
    CHECK(dw == 4);
    /* s_w=7*15=105, d_w=8*8=64, oa_num=169 -> oa=(169+7)/15=11, r=round(15*105/169)=9, b=round(15*64/169)=6 */
    CHECK(buf[1 * STRIDE + 1] == RGBA(9, 0, 6, 11));
    /* fg with partial alpha fa=7 over opaque white cov=15 -> a=7 */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 15));
    a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 3, &k_syn_font, "?", RGBA(15, 15, 15, 7));
    CHECK(buf[1 * STRIDE + 0] == RGBA(7, 7, 7, 15));

    /* 4. Negative bearing (B xoff=-1, yoff=-1), space advance, measure == draw */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 0));
    mw = a7r3_l4_measure_w(&k_syn_font, " B");
    dw = a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 5, &k_syn_font, " B", RGBA(15, 15, 0, 15));
    CHECK(mw == 10 && dw == 10);
    CHECK(buf[4 * STRIDE + 3] == RGBA(15, 15, 0, 10)); /* B(0,0) lands at x=4-1=3, y=5-1=4 */
    CHECK(buf[5 * STRIDE + 4] == RGBA(15, 15, 0, 15)); /* B(1,1) descender at x=4, y=5 */

    /* 5. Centered & right-aligned helpers */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 0));
    CHECK(a7r3_l4_draw_centered_s(buf, STRIDE, W, H, 6, 4, &k_syn_font, "A", RGBA(15, 15, 15, 15)) == 5);
    /* cap=3 -> base_y = 4 + (3+1)/2 = 6; start_x = 6 - 5/2 = 4; top = 6-3 = 3 */
    CHECK(buf[3 * STRIDE + 4] == RGBA(15, 15, 15, 15));
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 0));
    CHECK(a7r3_l4_draw_right_s(buf, STRIDE, W, H, 10, 5, &k_syn_font, "A", RGBA(15, 15, 15, 15)) == 5);
    CHECK(buf[2 * STRIDE + 5] == RGBA(15, 15, 15, 15));

    /* 6. Strict UTF-8 decoder & fallback parity (measure == draw) */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xC2\xB1") == 4);             /* ± */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xC3\xA9") == 3);             /* é -> single '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xE2\x86\x92") == 3);         /* → -> single '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xC2\xB7") == 3);             /* · -> single '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xF0\x9F\x98\x80") == 3);     /* emoji -> single '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xC0\xB1") == 6);             /* overlong -> 2x '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xE0\x9F\xBF") == 9);         /* overlong 3B -> 3x '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xED\xA0\x80") == 9);         /* surrogate -> 3x '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xF4\x90\x80\x80") == 12);    /* >U+10FFFF -> 4x '?' */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xC2") == 3);                 /* truncated 2B */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\xE2\x86") == 6);             /* truncated 3B */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\x80\xBF") == 6);             /* stray continuations */
    CHECK(a7r3_l4_measure_w(&k_syn_font, "\x01\x0A\x7F") == 9);         /* control chars */
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 5, &k_syn_font, "\xE2\x86\x92", RGBA(15, 0, 0, 15)) == 3);

    /* 7. Corrupt data_off skipped safely without crashing or drawing */
    fill_buf(buf, (size_t)STRIDE * H, RGBA(0, 0, 0, 0));
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, 0, 5, &k_syn_font, "X", RGBA(15, 0, 0, 15)) == 3);
    for (i = 0; i < (size_t)STRIDE * H; i++) CHECK(buf[i] == 0);

    /* 8. Clipping, invalid params, extreme origins, canaries */
    CHECK(a7r3_l4_draw_s(NULL, STRIDE, W, H, 0, 5, &k_syn_font, "A", 0xFFFFu) == 0);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, 0, H, 0, 5, &k_syn_font, "A", 0xFFFFu) == 0);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, -1, 0, 5, &k_syn_font, "A", 0xFFFFu) == 0);
    CHECK(a7r3_l4_draw_s(buf, W - 1, W, H, 0, 5, &k_syn_font, "A", 0xFFFFu) == 0);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, -1, 1, &k_syn_font, "A", 0xFFFFu) == 5);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, W - 1, H + 1, &k_syn_font, "A", 0xFFFFu) == 5);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, INT_MIN, INT_MIN, &k_syn_font, "A", 0xFFFFu) == 5);
    CHECK(a7r3_l4_draw_s(buf, STRIDE, W, H, INT_MAX, INT_MAX, &k_syn_font, "A", 0xFFFFu) == 5);
    CHECK(a7r3_l4_draw_right_s(buf, STRIDE, W, H, INT_MIN, 5, &k_syn_font, "A", 0xFFFFu) == 5);
    CHECK(a7r3_l4_draw_centered_s(buf, STRIDE, W, H, INT_MAX, INT_MIN, &k_syn_font, "A", 0xFFFFu) == 5);
    for (i = 0; i < GUARD; i++) {
        CHECK(backing[i] == CANARY);
        CHECK(backing[GUARD + STRIDE * H + i] == CANARY);
    }

    return 0;
}

#ifndef A7R3_LATIN4_NO_EMBEDDED_FONTS
static int test_embedded_atlas(void)
{
    const struct a7r3_l4_font *fonts[4] = {
        &g_a7r3_l4_title_15b, &g_a7r3_l4_body_13r,
        &g_a7r3_l4_num_13b,   &g_a7r3_l4_ui_11s
    };
    uint16_t canvas[160 * 32];
    size_t fi, gi;
    int w_15000k;

    for (fi = 0; fi < 4; fi++) {
        const struct a7r3_l4_font *f = fonts[fi];
        CHECK(f->glyph_count == A7R3_L4_GLYPH_COUNT);
        CHECK(f->cap_height > 0u && f->alpha_packed != NULL && f->alpha_size > 0u);
        for (gi = 0; gi < 95; gi++) {
            CHECK(f->glyphs[gi].cp == (uint16_t)(0x20u + gi));
        }
        CHECK(f->glyphs[95].cp == 0x00B1u);
        fill_buf(canvas, sizeof(canvas) / sizeof(canvas[0]), RGBA(0, 0, 0, 15));
        CHECK(a7r3_l4_draw_s(canvas, 160, 160, 32, 4, 20, f, "H0\xC2\xB1", 0xFFFFu) ==
              a7r3_l4_measure_w(f, "H0\xC2\xB1"));
    }

    w_15000k = a7r3_l4_measure_w(&g_a7r3_l4_num_13b, "15000K");
    printf("Embedded atlas measured: 15000K (num_13b) = %d px (old g_wb_asc_glyphs = 73 px)\n", w_15000k);
    CHECK(w_15000k <= 68);
    return 0;
}
#endif

int main(void)
{
    if (test_synthetic_core() != 0) {
        return 1;
    }
#ifndef A7R3_LATIN4_NO_EMBEDDED_FONTS
    if (test_embedded_atlas() != 0) {
        return 1;
    }
#endif
    printf("ALL LATIN4 HOST TESTS PASSED (%d checks)\n", g_checks);
    return 0;
}