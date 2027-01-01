/*
 * Sony A7R III (ILCE-7RM3, FW 3.10) — Modular Real-Time Optical & DoF HUD
 *
 * 100% pure-RAM, strictly O_RDONLY /dev/mem pread64 telemetry (zero RTOS writes,
 * zero hooks, zero floating-point, zero libgcc helpers).
 *
 * Hardware-verified FW 3.10 physical addresses (PA = av-cam.bin VA - 0x60000000):
 *   PA 0x0431D288 (u32 LE): 1/64-EV linear subject distance in 0.1 mm (10000 = 1.000 m)
 *   PA 0x0461179C (u16 LE): optical magnification * 32768 (0 at infinity)
 *   PA 0x046117AE (u16 LE): live nominal focal length in 0.1 mm (280 = 28.0 mm)
 *   PA 0x04643788 (u16 LE): selected shooting aperture us_Iris1 (N = 2^((v-4096)/512))
 *   PA 0x045F81D4 (u8)    : APS-C / Super35 flag (0 = FF CoC 30 um, nonzero = S35 20 um)
 */
#include "a7r3_dof_hud.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_draw_latin4.h"
#include "a7r3_pb_focus.h"
#include "a7r3_menu_touch.h"
#include "a7r3_disp_state.h"
#include "a7r3_dual_hud.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_double_exp.h"
#include "a7r3_radial_menu.h"
#include "a7r3_af_limit.h"

#define DOF_SYS_PREAD64       180L

#define PA_OPT_DIST_01MM      0x0431D288u
#define PA_OPT_BLOCK_179C     0x0461179Cu /* 20 bytes: +0x00 mag_q15, +0x12 focal_01mm */
#define PA_OPT_IRIS_TARGET    0x04643788u
#define PA_OPT_APSC_FLAG      0x045F81D4u

#define OPT_DIST_INF_01MM     100000000u
#define OPT_MM_INF            0xFFFFFFFFu
#define OPT_COC_FF_UM         30u
#define OPT_COC_APSC_UM       20u

#define DOF_POLL_MS           65u         /* ~15 Hz */
#define DOF_MAX_W             ((int)A7R3_FB_DOFHUD_MAX_W)
#define DOF_MAX_H             ((int)A7R3_FB_DOFHUD_MAX_H)

/* RGBA4444 palette */
#define COL_TRANSP            0x0000u
#define COL_WHITE             A7R3_RGBA4444(0xF, 0xF, 0xF, 0xF)
#define COL_LABEL             A7R3_RGBA4444(0xA, 0xB, 0xC, 0xF)
#define COL_DOF_NORM          A7R3_RGBA4444(0xE, 0xF, 0xF, 0xF)
#define COL_EMERALD           A7R3_RGBA4444(0x3, 0xF, 0x9, 0xF)
#define COL_GREEN_BAR         A7R3_RGBA4444(0x2, 0xD, 0x6, 0xF)
#define COL_GOLD              A7R3_RGBA4444(0xF, 0xC, 0x2, 0xF)
#define COL_ORANGE            A7R3_RGBA4444(0xF, 0x9, 0x3, 0xF)
#define COL_HALO              A7R3_RGBA4444(0x0, 0x0, 0x0, 0xD)
#define COL_PILL_BG           A7R3_RGBA4444(0x0, 0x0, 0x1, 0xB)
#define COL_PILL_BDR          A7R3_RGBA4444(0xE, 0xE, 0xF, 0x4)
#define COL_PILL_BDR_INF      A7R3_RGBA4444(0x3, 0xE, 0x9, 0x9)
#define COL_SEP_PILL          A7R3_RGBA4444(0xD, 0xE, 0xF, 0x4)
#define COL_SEP_OUTLINE       A7R3_RGBA4444(0xF, 0xF, 0xF, 0x7)
#define COL_TRACK_BG          A7R3_RGBA4444(0xF, 0xF, 0xF, 0x4)
#define COL_TRACK_BACKDROP    A7R3_RGBA4444(0x0, 0x0, 0x0, 0x8)
#define COL_TICK_TXT          A7R3_RGBA4444(0xD, 0xE, 0xF, 0xD)

struct dof_calc {
    uint8_t  valid;
    uint8_t  is_inf;
    uint8_t  is_far_inf;
    uint8_t  apsc_mode;
    uint16_t focal_01mm;
    uint16_t f_num_x100;
    uint16_t mag_x1000;
    uint16_t mag_inv_x10;
    uint32_t dist_mm;
    uint32_t hyperfocal_mm;
    uint32_t near_mm;
    uint32_t far_mm;
};

struct dof_slot_item {
    int slot_w;
    uint16_t color;
    uint8_t  is_dof_inf;
    uint8_t  is_dist_inf;
    char label[4];
    char value[20];
};

static int g_mem_fd = -1;
static volatile int g_ready;
static volatile int g_enabled;
static volatile int g_pos   = A7R3_DOFHUD_POS_TOP;
static volatile int g_style = A7R3_DOFHUD_STYLE_OUTLINE;
static volatile int g_mask  = (int)A7R3_DOFHUD_MASK_DEFAULT;
static volatile int g_dirty_cfg;

static int g_shown;
static unsigned g_last_poll_ms;

/* Cached last rendered state to skip redundant redraws */
static int      g_last_valid;
static uint32_t g_last_dist_01mm;
static uint16_t g_last_focal_01mm;
static uint16_t g_last_iris;
static uint16_t g_last_mag_q15;
static uint8_t  g_last_apsc;
static int      g_last_pos;
static int      g_last_style;
static int      g_last_mask;
static int      g_last_left_bar;

static uint16_t g_buf[A7R3_FB_DOFHUD_MAX_PIXELS];

/* =========================================================================
 * Freestanding integer & syscall helpers (zero libgcc, zero float)
 * ========================================================================= */

static long dof_pread(int fd, uint32_t pa, void *buf, uint32_t len)
{
    register long r7 __asm__("r7") = DOF_SYS_PREAD64;
    register long r0 __asm__("r0") = (long)fd;
    register long r1 __asm__("r1") = (long)buf;
    register long r2 __asm__("r2") = (long)len;
    register long r3 __asm__("r3") = 0;
    register long r4 __asm__("r4") = (long)pa;
    register long r5 __asm__("r5") = 0;
    __asm__ volatile("svc #0"
                     : "+r"(r0)
                     : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5)
                     : "memory");
    return r0;
}

static uint32_t dof_udiv32(uint32_t num, uint32_t den, uint32_t *out_rem)
{
    uint32_t q = 0u;
    uint32_t bit = 1u;

    if (den == 0u) {
        if (out_rem) *out_rem = 0u;
        return 0xFFFFFFFFu;
    }
    while ((den & 0x80000000u) == 0u && (den << 1) <= num) {
        den <<= 1;
        bit <<= 1;
    }
    while (bit) {
        if (num >= den) {
            num -= den;
            q |= bit;
        }
        den >>= 1;
        bit >>= 1;
    }
    if (out_rem) *out_rem = num;
    return q;
}

static uint32_t dof_udiv64_32(uint64_t num, uint32_t den)
{
    uint64_t rem = 0u;
    uint64_t q = 0u;
    int i;

    if (den == 0u)
        return 0xFFFFFFFFu;
    for (i = 63; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= (uint64_t)den) {
            rem -= (uint64_t)den;
            q |= (1ULL << i);
        }
    }
    return (q > 0xFFFFFFFFULL) ? 0xFFFFFFFFu : (uint32_t)q;
}

static uint16_t rd_le16(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static uint16_t iris_to_f100(uint16_t us_iris)
{
    static const uint16_t k_exp2_q15[64] = {
        32768u, 33125u, 33486u, 33850u, 34219u, 34591u, 34968u, 35349u,
        35734u, 36123u, 36516u, 36914u, 37316u, 37722u, 38133u, 38548u,
        38968u, 39392u, 39821u, 40255u, 40693u, 41136u, 41584u, 42037u,
        42495u, 42958u, 43426u, 43899u, 44377u, 44860u, 45348u, 45842u,
        46341u, 46846u, 47356u, 47871u, 48393u, 48920u, 49452u, 49991u,
        50535u, 51085u, 51642u, 52204u, 52773u, 53347u, 53928u, 54515u,
        55109u, 55709u, 56316u, 56929u, 57549u, 58176u, 58809u, 59450u,
        60097u, 60751u, 61413u, 62082u, 62758u, 63441u, 64132u, 64830u
    };
    uint32_t d, oct, idx, rem, lo, hi, frac, f100;

    if (us_iris < 4096u || us_iris > 8192u)
        return 0u;
    d = (uint32_t)(us_iris - 4096u);
    oct = d >> 9;
    idx = (d >> 3) & 63u;
    rem = d & 7u;
    lo = (uint32_t)k_exp2_q15[idx];
    hi = (idx == 63u) ? 65536u : (uint32_t)k_exp2_q15[idx + 1u];
    frac = lo + (((hi - lo) * rem + 4u) >> 3);
    f100 = ((frac * 100u + 16384u) >> 15) << oct;
    return (f100 > 65535u) ? 65535u : (uint16_t)f100;
}

static void calc_dof(uint32_t dist_01mm, uint16_t focal_01mm,
                     uint16_t iris_target, uint16_t mag_q15,
                     uint8_t apsc_mode, struct dof_calc *out)
{
    uint32_t f_01, f_mm, f100, coc_um, denom, h_mm, d_mm, d_minus_f;
    uint64_t f_sq_num;

    out->valid = 0u;
    out->is_inf = 0u;
    out->is_far_inf = 0u;
    out->apsc_mode = apsc_mode ? 1u : 0u;
    out->focal_01mm = focal_01mm;
    out->f_num_x100 = iris_to_f100(iris_target);
    out->mag_x1000 = (uint16_t)(((uint32_t)mag_q15 * 1000u + 16384u) >> 15);
    out->mag_inv_x10 = (mag_q15 > 0u)
        ? (uint16_t)dof_udiv64_32(327680ULL + ((uint64_t)mag_q15 >> 1), (uint32_t)mag_q15)
        : 0u;
    out->dist_mm = OPT_MM_INF;
    out->hyperfocal_mm = 0u;
    out->near_mm = 0u;
    out->far_mm = OPT_MM_INF;

    f_01 = (uint32_t)focal_01mm;
    f100 = (uint32_t)out->f_num_x100;
    coc_um = out->apsc_mode ? OPT_COC_APSC_UM : OPT_COC_FF_UM;
    if (f_01 == 0u || f100 == 0u)
        return;

    f_sq_num = (uint64_t)f_01 * (uint64_t)f_01 * 1000ULL;
    denom = f100 * coc_um;
    f_mm = dof_udiv32(f_01 + 5u, 10u, NULL);
    h_mm = dof_udiv64_32(f_sq_num + ((uint64_t)denom >> 1), denom) + f_mm;
    out->hyperfocal_mm = h_mm;
    out->valid = 1u;

    if (dist_01mm == 0u || dist_01mm >= OPT_DIST_INF_01MM) {
        out->is_inf = 1u;
        out->is_far_inf = 1u;
        out->dist_mm = OPT_MM_INF;
        out->near_mm = h_mm;
        out->far_mm = OPT_MM_INF;
        return;
    }

    d_mm = dof_udiv32(dist_01mm + 5u, 10u, NULL);
    out->dist_mm = d_mm;
    d_minus_f = (d_mm > f_mm) ? (d_mm - f_mm) : 0u;

    out->near_mm = dof_udiv64_32(
        (uint64_t)h_mm * (uint64_t)d_mm + ((uint64_t)(h_mm + d_minus_f) >> 1),
        h_mm + d_minus_f);

    if (d_minus_f < h_mm) {
        uint32_t fden = h_mm - d_minus_f;
        out->far_mm = dof_udiv64_32(
            (uint64_t)h_mm * (uint64_t)d_mm + ((uint64_t)fden >> 1),
            fden);
        if (out->far_mm >= 999000u)
            out->is_far_inf = 1u;
    } else {
        out->far_mm = OPT_MM_INF;
        out->is_far_inf = 1u;
    }
}

/* =========================================================================
 * String formatting helpers (zero snprintf / libc)
 * ========================================================================= */

static char *app_ch(char *p, char *end, char c)
{
    if (p < end) *p++ = c;
    return p;
}

static char *app_str(char *p, char *end, const char *s)
{
    while (p < end && *s)
        *p++ = *s++;
    return p;
}

static char *app_uint(char *p, char *end, uint32_t v)
{
    char tmp[12];
    int n = 0;

    if (v == 0u)
        return app_ch(p, end, '0');
    while (v > 0u && n < 12) {
        uint32_t r = 0u;
        v = dof_udiv32(v, 10u, &r);
        tmp[n++] = (char)('0' + r);
    }
    while (n > 0 && p < end)
        *p++ = tmp[--n];
    return p;
}

static char *app_uint_pad2(char *p, char *end, uint32_t v)
{
    uint32_t d1, d0;
    if (v >= 100u) v = 99u;
    d1 = dof_udiv32(v, 10u, &d0);
    p = app_ch(p, end, (char)('0' + d1));
    p = app_ch(p, end, (char)('0' + d0));
    return p;
}

/* Format distance in mm as "0.45m" / "2.00m" / "12.5m" / "120m" (with_unit=0 omits trailing 'm'). */
static char *fmt_dist_mm(char *p, char *end, uint32_t mm, int with_unit)
{
    if (mm == OPT_MM_INF || mm >= 999000u)
        return p; /* caller renders infinity glyph */

    if (mm < 10000u) {
        /* < 10.00 m -> X.XX */
        uint32_t cm = dof_udiv32(mm + 5u, 10u, NULL);
        uint32_t m_int, m_frac;
        m_int = dof_udiv32(cm, 100u, &m_frac);
        p = app_uint(p, end, m_int);
        p = app_ch(p, end, '.');
        p = app_uint_pad2(p, end, m_frac);
    } else if (mm < 100000u) {
        /* 10.0 .. 99.9 m -> XX.X */
        uint32_t dm = dof_udiv32(mm + 50u, 100u, NULL);
        uint32_t m_int, m_frac;
        m_int = dof_udiv32(dm, 10u, &m_frac);
        p = app_uint(p, end, m_int);
        p = app_ch(p, end, '.');
        p = app_ch(p, end, (char)('0' + m_frac));
    } else {
        /* >= 100 m -> XXX */
        uint32_t m_int = dof_udiv32(mm + 500u, 1000u, NULL);
        p = app_uint(p, end, m_int);
    }
    if (with_unit)
        p = app_ch(p, end, 'm');
    return p;
}

/* =========================================================================
 * Low-level RGBA4444 pixel & glyph drawing (supports transparent outline mode)
 * ========================================================================= */

static void px_blend(uint16_t *buf, int w, int h, int x, int y, uint16_t fg)
{
    uint32_t a, fr, fg_g, fb, ba, br, bg_g, bb, ia, r, g_c, b;
    uint16_t bg;

    if (x < 0 || y < 0 || x >= w || y >= h)
        return;
    a = (uint32_t)(fg & 0x0Fu);
    if (a == 0u)
        return;
    if (a == 0x0Fu) {
        buf[y * w + x] = fg;
        return;
    }
    bg = buf[y * w + x];
    ba = (uint32_t)(bg & 0x0Fu);
    if (ba == 0u) {
        buf[y * w + x] = fg;
        return;
    }
    fr   = (uint32_t)((fg >> 12) & 0x0Fu);
    fg_g = (uint32_t)((fg >> 8)  & 0x0Fu);
    fb   = (uint32_t)((fg >> 4)  & 0x0Fu);
    br   = (uint32_t)((bg >> 12) & 0x0Fu);
    bg_g = (uint32_t)((bg >> 8)  & 0x0Fu);
    bb   = (uint32_t)((bg >> 4)  & 0x0Fu);
    ia   = 15u - a;

    /* Straight-alpha src-over onto semi-transparent/opaque backing */
    {
        uint32_t out_a = a + ((ba * ia + 7u) >> 4);
        if (out_a > 15u) out_a = 15u;
        r   = (fr * a + br * ia + 7u) >> 4;
        g_c = (fg_g * a + bg_g * ia + 7u) >> 4;
        b   = (fb * a + bb * ia + 7u) >> 4;
        if (r > 15u) r = 15u;
        if (g_c > 15u) g_c = 15u;
        if (b > 15u) b = 15u;
        buf[y * w + x] = A7R3_RGBA4444(r, g_c, b, out_a);
    }
}

static void fill_rrect(uint16_t *buf, int cw, int ch,
                       int x0, int y0, int rw, int rh, uint16_t col, int round_r)
{
    int x, y;
    for (y = 0; y < rh; y++) {
        int inset = 0;
        if (round_r >= 2) {
            if (y == 0 || y == rh - 1) inset = 2;
            else if (y == 1 || y == rh - 2) inset = 1;
        } else if (round_r == 1) {
            if (y == 0 || y == rh - 1) inset = 1;
        }
        for (x = inset; x < rw - inset; x++)
            px_blend(buf, cw, ch, x0 + x, y0 + y, col);
    }
}

static void stroke_rrect(uint16_t *buf, int cw, int ch,
                         int x0, int y0, int rw, int rh, uint16_t col)
{
    int x, y;
    for (x = 2; x < rw - 2; x++) {
        px_blend(buf, cw, ch, x0 + x, y0, col);
        px_blend(buf, cw, ch, x0 + x, y0 + rh - 1, col);
    }
    for (y = 2; y < rh - 2; y++) {
        px_blend(buf, cw, ch, x0, y0 + y, col);
        px_blend(buf, cw, ch, x0 + rw - 1, y0 + y, col);
    }
    /* Rounded 45-deg corners */
    px_blend(buf, cw, ch, x0 + 1,      y0 + 1,      col);
    px_blend(buf, cw, ch, x0 + rw - 2, y0 + 1,      col);
    px_blend(buf, cw, ch, x0 + 1,      y0 + rh - 2, col);
    px_blend(buf, cw, ch, x0 + rw - 2, y0 + rh - 2, col);
}

/* Crisp 15x9 bold infinity glyph (matches 15px SourceSansPro-Bold weight) */
static const uint16_t k_inf_rows[9] = {
    0x1E3Cu, /* ..XXXX...XXXX.. */
    0x3366u, /* .XX..XX.XX..XX. */
    0x61C3u, /* XX....XXX....XX */
    0x60C3u, /* XX.....XX....XX */
    0x6083u, /* XX.....X.....XX */
    0x60C3u, /* XX.....XX....XX */
    0x61C3u, /* XX....XXX....XX */
    0x3366u, /* .XX..XX.XX..XX. */
    0x1E3Cu  /* ..XXXX...XXXX.. */
};

static void draw_inf_raw(uint16_t *buf, int cw, int ch, int x0, int y0, uint16_t col)
{
    int r, c;
    for (r = 0; r < 9; r++) {
        uint16_t bits = k_inf_rows[r];
        for (c = 0; c < 15; c++) {
            if (bits & (uint16_t)(1u << (14 - c)))
                px_blend(buf, cw, ch, x0 + c, y0 + r, col);
        }
    }
}

static void draw_inf_glyph(uint16_t *buf, int cw, int ch,
                           int x0, int baseline_y, uint16_t col, int outline)
{
    int y0 = baseline_y - 9;
    if (outline) {
        draw_inf_raw(buf, cw, ch, x0 - 1, y0,     COL_HALO);
        draw_inf_raw(buf, cw, ch, x0 + 1, y0,     COL_HALO);
        draw_inf_raw(buf, cw, ch, x0,     y0 - 1, COL_HALO);
        draw_inf_raw(buf, cw, ch, x0,     y0 + 1, COL_HALO);
        draw_inf_raw(buf, cw, ch, x0 - 1, y0 - 1, COL_HALO);
        draw_inf_raw(buf, cw, ch, x0 + 1, y0 + 1, COL_HALO);
    }
    draw_inf_raw(buf, cw, ch, x0, y0, col);
}

/* Smaller 11x7 infinity glyph for the 13px scale bar tick label */
static const uint16_t k_inf_sm_rows[7] = {
    0x039Cu, /* ..XXX..XXX. */
    0x0666u, /* .XX..XX..XX */
    0x0432u, /* .X....XX..X */
    0x0432u, /* .X....XX..X */
    0x0432u, /* .X....XX..X */
    0x0666u, /* .XX..XX..XX */
    0x039Cu  /* ..XXX..XXX. */
};

static void draw_inf_small(uint16_t *buf, int cw, int ch, int x0, int y0, uint16_t col)
{
    int r, c;
    for (r = 0; r < 7; r++) {
        uint16_t bits = k_inf_sm_rows[r];
        for (c = 0; c < 11; c++) {
            if (bits & (uint16_t)(1u << (10 - c)))
                px_blend(buf, cw, ch, x0 + c, y0 + r, col);
        }
    }
}

static void draw_l4_text(uint16_t *buf, int cw, int ch, int x, int baseline_y,
                         const struct a7r3_l4_font *font, const char *s,
                         uint16_t col, int outline)
{
    if (!s || !s[0])
        return;
    if (outline) {
        a7r3_l4_draw_s(buf, cw, cw, ch, x - 1, baseline_y,     font, s, COL_HALO);
        a7r3_l4_draw_s(buf, cw, cw, ch, x + 1, baseline_y,     font, s, COL_HALO);
        a7r3_l4_draw_s(buf, cw, cw, ch, x,     baseline_y - 1, font, s, COL_HALO);
        a7r3_l4_draw_s(buf, cw, cw, ch, x,     baseline_y + 1, font, s, COL_HALO);
        a7r3_l4_draw_s(buf, cw, cw, ch, x - 1, baseline_y - 1, font, s, COL_HALO);
        a7r3_l4_draw_s(buf, cw, cw, ch, x + 1, baseline_y + 1, font, s, COL_HALO);
    }
    a7r3_l4_draw_s(buf, cw, cw, ch, x, baseline_y, font, s, col);
}

/* =========================================================================
 * Integer log2 Q8 scale-bar mapping (0.18 m .. 80 m -> 0..94% width, INF -> 100%)
 * ========================================================================= */

static uint32_t log2_q8(uint32_t v)
{
    /* round(256 * log2(1 + k/16)) for k = 0..16 */
    static const uint16_t k_log2_tab[17] = {
        0u, 22u, 43u, 64u, 82u, 100u, 117u, 134u,
        150u, 165u, 179u, 193u, 206u, 219u, 232u, 244u, 256u
    };
    uint32_t msb = 0u, tmp = v;
    uint32_t norm, idx, rem, lo, hi, frac;

    if (v <= 1u)
        return 0u;
    while (tmp >= 2u) {
        tmp >>= 1;
        msb++;
    }
    /* Normalize v to Q8 mantissa in [256..511] */
    if (msb >= 8u)
        norm = v >> (msb - 8u);
    else
        norm = v << (8u - msb);
    norm &= 0xFFu;
    idx = norm >> 4;
    rem = norm & 0x0Fu;
    lo = (uint32_t)k_log2_tab[idx];
    hi = (uint32_t)k_log2_tab[idx + 1u];
    frac = lo + (((hi - lo) * rem + 8u) >> 4);
    return (msb << 8) + frac;
}

static int dist_mm_to_bar_x(uint32_t mm, int x0, int bar_w)
{
    /* log2_q8(180) = 1918, log2_q8(80000) = 4170, span = 2252 */
    uint32_t lg, num, eff_w;

    if (mm == OPT_MM_INF || mm >= 80000u)
        return x0 + bar_w;
    if (mm <= 180u)
        return x0;
    lg = log2_q8(mm);
    if (lg <= 1918u)
        return x0;
    if (lg >= 4170u)
        return x0 + bar_w;
    eff_w = dof_udiv32((uint32_t)bar_w * 94u, 100u, NULL);
    num = (lg - 1918u) * eff_w;
    return x0 + (int)dof_udiv32(num, 2252u, NULL);
}

/* =========================================================================
 * Modular Auto-Fit Layout & Render Engine (1:1 with approved preview)
 * ========================================================================= */

static int build_items(const struct dof_calc *d, int mask, struct dof_slot_item out[5])
{
    int n = 0;

    if (mask & (1 << A7R3_DOFHUD_BIT_FOCAL)) {
        struct dof_slot_item *it = &out[n++];
        uint32_t f_mm = dof_udiv32((uint32_t)d->focal_01mm + 5u, 10u, NULL);
        char *p = it->value;
        char *e = it->value + sizeof(it->value) - 1u;
        it->slot_w = d->apsc_mode ? 74 : 52;
        it->color = COL_WHITE;
        it->is_dof_inf = 0u;
        it->is_dist_inf = 0u;
        it->label[0] = '\0';
        p = app_uint(p, e, f_mm);
        p = app_str(p, e, d->apsc_mode ? "mm S35" : "mm");
        *p = '\0';
    }

    if (mask & (1 << A7R3_DOFHUD_BIT_DIST)) {
        struct dof_slot_item *it = &out[n++];
        char *p = it->value;
        char *e = it->value + sizeof(it->value) - 1u;
        it->slot_w = 58;
        it->color = d->is_inf ? COL_EMERALD : COL_WHITE;
        it->is_dof_inf = 0u;
        it->is_dist_inf = d->is_inf ? 1u : 0u;
        it->label[0] = 'D';
        it->label[1] = ' ';
        it->label[2] = '\0';
        if (!d->is_inf)
            p = fmt_dist_mm(p, e, d->dist_mm, 1);
        *p = '\0';
    }

    if (mask & (1 << A7R3_DOFHUD_BIT_DOF)) {
        struct dof_slot_item *it = &out[n++];
        char *p = it->value;
        char *e = it->value + sizeof(it->value) - 1u;
        it->slot_w = 80;
        it->color = d->is_far_inf ? COL_EMERALD : COL_DOF_NORM;
        it->is_dof_inf = d->is_far_inf ? 1u : 0u;
        it->is_dist_inf = 0u;
        it->label[0] = '\0';
        if (d->is_far_inf) {
            p = fmt_dist_mm(p, e, d->near_mm, 1);
            p = app_ch(p, e, '-');
        } else {
            p = fmt_dist_mm(p, e, d->near_mm, 0);
            p = app_ch(p, e, '-');
            p = fmt_dist_mm(p, e, d->far_mm, 1);
        }
        *p = '\0';
    }

    if (mask & (1 << A7R3_DOFHUD_BIT_HYPER)) {
        struct dof_slot_item *it = &out[n++];
        char *p = it->value;
        char *e = it->value + sizeof(it->value) - 1u;
        it->slot_w = 58;
        it->color = COL_GOLD;
        it->is_dof_inf = 0u;
        it->is_dist_inf = 0u;
        it->label[0] = 'H';
        it->label[1] = ' ';
        it->label[2] = '\0';
        p = fmt_dist_mm(p, e, d->hyperfocal_mm, 1);
        *p = '\0';
    }

    if (mask & (1 << A7R3_DOFHUD_BIT_MAG)) {
        struct dof_slot_item *it = &out[n++];
        char *p = it->value;
        char *e = it->value + sizeof(it->value) - 1u;
        it->slot_w = 44;
        it->color = (d->mag_x1000 >= 200u) ? COL_ORANGE : COL_LABEL;
        it->is_dof_inf = 0u;
        it->is_dist_inf = 0u;
        it->label[0] = '\0';
        if (d->mag_x1000 >= 50u && d->mag_inv_x10 > 0u) {
            uint32_t whole, frac;
            whole = dof_udiv32((uint32_t)d->mag_inv_x10, 10u, &frac);
            p = app_str(p, e, "1:");
            p = app_uint(p, e, whole);
            p = app_ch(p, e, '.');
            p = app_ch(p, e, (char)('0' + frac));
        } else if (d->mag_x1000 >= 5u) {
            uint32_t x100 = dof_udiv32((uint32_t)d->mag_x1000 + 5u, 10u, NULL);
            p = app_str(p, e, "0.");
            p = app_uint_pad2(p, e, x100);
            p = app_ch(p, e, 'x');
        } else {
            p = app_str(p, e, "0.00x");
        }
        *p = '\0';
    }

    return n;
}

static int calc_row_w(const struct dof_slot_item *items, int start, int count, int sep_w)
{
    int i, w = 0;
    if (count <= 0)
        return 0;
    for (i = 0; i < count; i++)
        w += items[start + i].slot_w;
    w += (count - 1) * sep_w;
    return w;
}

static void render_and_stage(const struct dof_calc *d, int pos, int style, int mask, int left_bar)
{
    struct dof_slot_item items[5];
    int n_items;
    int has_bar = (mask & (1 << A7R3_DOFHUD_BIT_BAR)) ? 1 : 0;
    int outline = (style == A7R3_DOFHUD_STYLE_OUTLINE) ? 1 : 0;

    int pad_x = 8;
    const int pad_y = 4;
    int sep_w = 10;
    const int line_h = 20;
    const int bar_h = 25;

    int safe_x, safe_w, max_inner_w;
    int row_w = 0, inner_w = 0;
    int box_w, box_h, box_x, box_y;
    int text_h, bar_gap;
    int cur_y;
    unsigned i, total_px;

    n_items = build_items(d, mask, items);
    if (n_items == 0 && !has_bar)
        return;

    if (pos == A7R3_DOFHUD_POS_BOTTOM) {
        if (left_bar) {
            safe_x = 92;
            safe_w = 356; /* x=92..448: clears PP OFF (<=86) and CISO (>=452), fits all 5 items in 1 row */
        } else {
            safe_x = 104;
            safe_w = 432; /* auto-centered when DISP hides side icons */
        }
    } else {
        safe_x = 106;
        safe_w = 428;     /* x=106..534: top safe band y=86, clears HI+ & metering & top 2 rows */
    }

    /* Always keep all enabled items on ONE crisp single row; tighten separator/padding only if S35+all-5 */
    if (n_items > 0) {
        int raw_w = calc_row_w(items, 0, n_items, sep_w);
        max_inner_w = safe_w - pad_x * 2;
        if (raw_w > max_inner_w && n_items > 1) {
            sep_w = 6;
            pad_x = 6;
            raw_w = calc_row_w(items, 0, n_items, sep_w);
        }
        /* Tighten individual slot widths only if an extreme S35+5-item combo still slightly exceeds */
        max_inner_w = safe_w - pad_x * 2;
        if (raw_w > max_inner_w) {
            int k, excess = raw_w - max_inner_w;
            for (k = 0; k < n_items && excess > 0; k++) {
                int rem_items = n_items - k;
                int cut = (int)dof_udiv32((uint32_t)(excess + rem_items - 1),
                                          (uint32_t)rem_items, NULL);
                if (items[k].slot_w > 34) {
                    int max_cut = items[k].slot_w - 34;
                    if (cut > max_cut) cut = max_cut;
                    items[k].slot_w -= cut;
                    excess -= cut;
                }
            }
            raw_w = calc_row_w(items, 0, n_items, sep_w);
        }
        row_w = raw_w;
        inner_w = row_w;
    }

    max_inner_w = safe_w - pad_x * 2;
    if (has_bar) {
        int min_bar_w = (max_inner_w < 280) ? max_inner_w : 280;
        if (inner_w < min_bar_w)
            inner_w = min_bar_w;
    }

    box_w = inner_w + pad_x * 2;
    if (box_w > safe_w) box_w = safe_w;
    if (box_w > DOF_MAX_W) box_w = DOF_MAX_W;
    /* Keep even width for clean 32-bit surface transfers */
    box_w = (box_w + 1) & ~1;
    if (box_w > DOF_MAX_W) box_w = DOF_MAX_W;

    text_h = (n_items > 0) ? line_h : 0;
    bar_gap = (n_items > 0 && has_bar) ? 4 : 0;
    box_h = pad_y * 2 + text_h + bar_gap + (has_bar ? bar_h : 0);
    if (box_h > DOF_MAX_H) box_h = DOF_MAX_H;

    box_x = safe_x + ((safe_w - box_w) >> 1);
    box_x &= ~1;
    box_y = (pos == A7R3_DOFHUD_POS_BOTTOM) ? (418 - box_h) : 86;
    if (box_y < 0) box_y = 0;

    /* Clear staging canvas to 100% transparent */
    total_px = (unsigned)box_w * (unsigned)box_h;
    for (i = 0u; i < total_px; i++)
        g_buf[i] = COL_TRANSP;

    /* Pill mode background + subtle rounded border */
    if (!outline) {
        fill_rrect(g_buf, box_w, box_h, 0, 0, box_w, box_h, COL_PILL_BG, 2);
        stroke_rrect(g_buf, box_w, box_h, 0, 0, box_w, box_h,
                     d->is_far_inf ? COL_PILL_BDR_INF : COL_PILL_BDR);
    }

    /* Render single crisp 15px bold text row */
    cur_y = pad_y;
    if (n_items > 0) {
        const struct a7r3_l4_font *font = &g_a7r3_l4_title_15b;
        int cx = (box_w - row_w) >> 1;
        int cy = cur_y + (line_h >> 1);
        int baseline_y = cy + ((int)font->cap_height >> 1);
        int j;

        for (j = 0; j < n_items; j++) {
            const struct dof_slot_item *it = &items[j];
            int slot_center = cx + (it->slot_w >> 1);

            if (it->is_dist_inf) {
                int wl = a7r3_l4_measure_w(font, it->label);
                int total_w = wl + 15;
                int sx = slot_center - (total_w >> 1);
                draw_l4_text(g_buf, box_w, box_h, sx, baseline_y,
                             font, it->label, COL_LABEL, outline);
                draw_inf_glyph(g_buf, box_w, box_h, sx + wl, baseline_y, COL_EMERALD, outline);
            } else if (it->is_dof_inf) {
                int w1 = a7r3_l4_measure_w(font, it->value);
                int total_w = w1 + 16;
                int sx = slot_center - (total_w >> 1);
                draw_l4_text(g_buf, box_w, box_h, sx, baseline_y,
                             font, it->value, COL_WHITE, outline);
                draw_inf_glyph(g_buf, box_w, box_h, sx + w1 + 1, baseline_y, COL_EMERALD, outline);
            } else if (it->label[0] != '\0') {
                int wl = a7r3_l4_measure_w(font, it->label);
                int wv = a7r3_l4_measure_w(font, it->value);
                int sx = slot_center - ((wl + wv) >> 1);
                draw_l4_text(g_buf, box_w, box_h, sx, baseline_y,
                             font, it->label, COL_LABEL, outline);
                draw_l4_text(g_buf, box_w, box_h, sx + wl, baseline_y,
                             font, it->value, it->color, outline);
            } else {
                int wv = a7r3_l4_measure_w(font, it->value);
                int sx = slot_center - (wv >> 1);
                draw_l4_text(g_buf, box_w, box_h, sx, baseline_y,
                             font, it->value, it->color, outline);
            }

            cx += it->slot_w;
            if (j < n_items - 1) {
                int sep_x = cx + (sep_w >> 1);
                if (outline) {
                    fill_rrect(g_buf, box_w, box_h, sep_x - 1, cy - 7, 3, 14, COL_HALO, 0);
                    fill_rrect(g_buf, box_w, box_h, sep_x,     cy - 6, 1, 12, COL_SEP_OUTLINE, 0);
                } else {
                    fill_rrect(g_buf, box_w, box_h, sep_x,     cy - 6, 1, 12, COL_SEP_PILL, 0);
                }
                cx += sep_w;
            }
        }
        cur_y += line_h;
    }

    /* Render optional logarithmic visual DoF scale bar */
    if (has_bar) {
        int bx = pad_x;
        int bw = box_w - pad_x * 2;
        int by = cur_y + bar_gap;
        int track_y = by + 5;
        int track_h = 6;
        int x_near, x_far, seg_w, x_focus;
        int tick_y = track_y + 17;

        if (outline)
            fill_rrect(g_buf, box_w, box_h, bx - 3, by, bw + 6, bar_h, COL_TRACK_BACKDROP, 2);

        /* Base track */
        fill_rrect(g_buf, box_w, box_h, bx, track_y, bw, track_h, COL_TRACK_BG, 1);

        /* Green in-focus DoF segment */
        x_near = dist_mm_to_bar_x(d->near_mm, bx, bw);
        x_far  = dist_mm_to_bar_x(d->far_mm, bx, bw);
        seg_w  = x_far - x_near;
        if (seg_w < 4) seg_w = 4;
        if (x_near + seg_w > bx + bw) seg_w = bx + bw - x_near;
        fill_rrect(g_buf, box_w, box_h, x_near, track_y, seg_w, track_h,
                   d->is_far_inf ? COL_EMERALD : COL_GREEN_BAR, 1);

        /* Gold hyperfocal tick H */
        if (d->hyperfocal_mm > 0u && d->hyperfocal_mm < 80000u) {
            int x_h = dist_mm_to_bar_x(d->hyperfocal_mm, bx, bw);
            fill_rrect(g_buf, box_w, box_h, x_h - 1, track_y - 3, 2, track_h + 6, COL_GOLD, 0);
        }

        /* Crisp white focus needle */
        x_focus = dist_mm_to_bar_x(d->dist_mm, bx, bw);
        if (x_focus > bx + bw - 2) x_focus = bx + bw - 2;
        fill_rrect(g_buf, box_w, box_h, x_focus - 1, track_y - 4, 3, track_h + 8, COL_WHITE, 0);

        /* Scale ticks: 0.3, 1m, 3m, 10m, INF (crisp 13px bold) */
        {
            static const uint32_t k_tick_mm[4] = { 300u, 1000u, 3000u, 10000u };
            static const char *const k_tick_lbl[4] = { "0.3", "1m", "3m", "10m" };
            int ti;
            for (ti = 0; ti < 4; ti++) {
                int tx = dist_mm_to_bar_x(k_tick_mm[ti], bx, bw);
                int tw = a7r3_l4_measure_w(&g_a7r3_l4_num_13b, k_tick_lbl[ti]);
                int lx = (ti == 0) ? tx : (tx - (tw >> 1));
                if (lx < bx) lx = bx;
                a7r3_l4_draw_s(g_buf, box_w, box_w, box_h, lx, tick_y,
                               &g_a7r3_l4_num_13b, k_tick_lbl[ti], COL_TICK_TXT);
            }
            draw_inf_small(g_buf, box_w, box_h, bx + bw - 11, track_y + 9,
                           d->is_far_inf ? COL_EMERALD : COL_TICK_TXT);
        }
    }

    if (a7r3_fb_dof_hud_set(box_x, box_y, box_w, box_h, g_buf) == 0) {
        g_shown = 1;
        a7r3_fb_overlay_pump();
    }
}

static void dof_hide(void)
{
    if (g_shown) {
        a7r3_fb_dof_hud_hide();
        a7r3_fb_overlay_pump();
        g_shown = 0;
        g_last_valid = 0;
    }
}

/* =========================================================================
 * Public API
 * ========================================================================= */

int a7r3_dof_hud_install(void)
{
    if (g_ready)
        return 0;
    g_mem_fd = a7r3_open("/dev/mem", A7R3_O_RDONLY, 0);
    if (g_mem_fd < 0) {
        a7r3_log_str("SDK_DOFHUD=OPEN_FAIL\n");
        return -1;
    }
    g_shown = 0;
    g_last_valid = 0;
    g_last_poll_ms = 0u;
    g_ready = 1;
    a7r3_dsb();
    a7r3_log_str("SDK_DOFHUD_OK\n");
    return 0;
}

void a7r3_dof_hud_remove(void)
{
    g_enabled = 0;
    a7r3_dsb();
    dof_hide();
    if (g_mem_fd >= 0) {
        a7r3_close(g_mem_fd);
        g_mem_fd = -1;
    }
    g_ready = 0;
    a7r3_dsb();
}

void a7r3_dof_hud_reset(void)
{
    g_enabled = 0;
    g_pos = A7R3_DOFHUD_POS_TOP;
    g_style = A7R3_DOFHUD_STYLE_OUTLINE;
    g_mask = (int)A7R3_DOFHUD_MASK_DEFAULT;
    g_dirty_cfg = 1;
    a7r3_dsb();
}

void a7r3_dof_hud_tick(void)
{
    unsigned now;
    int en, pos, style, mask, left_bar, dirty;
    uint8_t b_dist[4], b_blk[20], b_iris[2], b_apsc[1];
    uint32_t dist_01mm;
    uint16_t focal_01mm, iris_target, mag_q15;
    uint8_t  apsc_mode;
    struct dof_calc d;

    if (!g_ready || g_mem_fd < 0)
        return;

    en = g_enabled;
    mask = g_mask & (int)A7R3_DOFHUD_MASK_ALL;

    /* Hide cleanly when disabled, empty mask, or outside live-view */
    if (!en || mask == 0 ||
        !a7r3_pb_focus_is_liveview() ||
        a7r3_dual_hud_get_lcd_mode() == 6 ||
        a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() ||
        a7r3_menu_touch_wb_open() ||
        a7r3_lut_view_is_open() ||
        a7r3_display_cal_is_view_open() ||
        a7r3_dexp_browser_is_open() ||
        a7r3_radial_menu_is_open() ||
        a7r3_radial_menu_is_cfg_open() ||
        a7r3_af_limit_is_open()) {
        dof_hide();
        return;
    }

    now = a7r3_now_ms();
    if (g_shown && (unsigned)(now - a7r3_fb_last_ioctl_ms()) >= 120u)
        a7r3_fb_overlay_pump();

    if (g_shown && !g_dirty_cfg && (unsigned)(now - g_last_poll_ms) < DOF_POLL_MS)
        return;
    g_last_poll_ms = now;

    if (dof_pread(g_mem_fd, PA_OPT_DIST_01MM,   b_dist, 4u)  != 4L ||
        dof_pread(g_mem_fd, PA_OPT_BLOCK_179C,  b_blk,  20u) != 20L ||
        dof_pread(g_mem_fd, PA_OPT_IRIS_TARGET, b_iris, 2u)  != 2L ||
        dof_pread(g_mem_fd, PA_OPT_APSC_FLAG,   b_apsc, 1u)  != 1L) {
        return;
    }

    dist_01mm   = rd_le32(b_dist);
    mag_q15     = rd_le16(b_blk + 0x00);
    focal_01mm  = rd_le16(b_blk + 0x12);
    iris_target = rd_le16(b_iris);
    apsc_mode   = b_apsc[0] ? 1u : 0u;

    calc_dof(dist_01mm, focal_01mm, iris_target, mag_q15, apsc_mode, &d);
    if (!d.valid) {
        /* Unchipped manual lens or sleeping camera: stay cleanly hidden */
        dof_hide();
        return;
    }

    pos = g_pos;
    style = g_style;
    left_bar = a7r3_disp_has_left_bar() ? 1 : 0;

    dirty = (!g_shown || !g_last_valid || g_dirty_cfg ||
             dist_01mm != g_last_dist_01mm ||
             focal_01mm != g_last_focal_01mm ||
             iris_target != g_last_iris ||
             mag_q15 != g_last_mag_q15 ||
             apsc_mode != g_last_apsc ||
             pos != g_last_pos ||
             style != g_last_style ||
             mask != g_last_mask ||
             left_bar != g_last_left_bar);

    if (!dirty)
        return;

    g_dirty_cfg = 0;
    g_last_valid = 1;
    g_last_dist_01mm = dist_01mm;
    g_last_focal_01mm = focal_01mm;
    g_last_iris = iris_target;
    g_last_mag_q15 = mag_q15;
    g_last_apsc = apsc_mode;
    g_last_pos = pos;
    g_last_style = style;
    g_last_mask = mask;
    g_last_left_bar = left_bar;

    render_and_stage(&d, pos, style, mask, left_bar);
}

int a7r3_dof_hud_is_ready(void)
{
    return g_ready ? 1 : 0;
}

int a7r3_dof_hud_get_enabled(void)
{
    return g_enabled ? 1 : 0;
}

void a7r3_dof_hud_set_enabled(int on)
{
    g_enabled = on ? 1 : 0;
    g_dirty_cfg = 1;
    a7r3_dsb();
}

int a7r3_dof_hud_get_pos(void)
{
    return g_pos;
}

void a7r3_dof_hud_set_pos(int pos)
{
    if (pos < 0 || pos >= A7R3_DOFHUD_POS_COUNT)
        pos = A7R3_DOFHUD_POS_TOP;
    g_pos = pos;
    g_dirty_cfg = 1;
    a7r3_dsb();
}

int a7r3_dof_hud_get_style(void)
{
    return g_style;
}

void a7r3_dof_hud_set_style(int style)
{
    if (style < 0 || style >= A7R3_DOFHUD_STYLE_COUNT)
        style = A7R3_DOFHUD_STYLE_OUTLINE;
    g_style = style;
    g_dirty_cfg = 1;
    a7r3_dsb();
}

int a7r3_dof_hud_get_mask(void)
{
    return g_mask & (int)A7R3_DOFHUD_MASK_ALL;
}

void a7r3_dof_hud_set_mask(int mask)
{
    g_mask = mask & (int)A7R3_DOFHUD_MASK_ALL;
    g_dirty_cfg = 1;
    a7r3_dsb();
}

int a7r3_dof_hud_get_item(int bit)
{
    if (bit < 0 || bit > A7R3_DOFHUD_BIT_BAR)
        return 0;
    return (g_mask & (1 << bit)) ? 1 : 0;
}

void a7r3_dof_hud_set_item(int bit, int on)
{
    if (bit < 0 || bit > A7R3_DOFHUD_BIT_BAR)
        return;
    if (on)
        g_mask |= (1 << bit);
    else
        g_mask &= ~(1 << bit);
    g_dirty_cfg = 1;
    a7r3_dsb();
}
