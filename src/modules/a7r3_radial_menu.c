#include "a7r3_radial_menu.h"
#include "a7r3_radial_menu_font.h"
#include "a7r3_features.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_draw_latin4.h"
#include "a7r3_i18n.h"
#include "a7r3_input.h"
#include "a7r3_menu_touch.h"
#include "a7r3_pb_focus.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_focus_bracket_view.h"
#include "a7r3_focus_bracket.h"
#include "a7r3_lv_wave.h"
#include "a7r3_double_exp.h"
#include "a7r3_wb_ext.h"
#include "a7r3_aspect43.h"
#include "a7r3_bulb14.h"
#include "a7r3_frame_mask.h"
#include "a7r3_long_exp.h"
#include "a7r3_config.h"

/*
 * Circular quick menu (176x176 Sony Alpha glass ring) +
 * Full-screen 640x480 visual 8-slot customizer (center ring, 4 left boxes,
 * 4 right boxes connected via crisp leader lines to each sector).
 *
 *  slot index: 0 top, 1 top-right, 2 right, 3 bottom-right,
 *              4 bottom, 5 bottom-left, 6 left, 7 top-left
 */

#define RAD_W 216
#define RAD_H 216
#define RAD_X 212   /* (640-216)/2 */
#define RAD_Y 132   /* (480-216)/2 */

#define RAD_LONG_MS 450u

/* Doubled coordinates (dx2 = 2*x - (W-1)): radius R -> squared threshold 4*R*R */
#define RAD_OUT2        (4 * 106 * 106)
#define RAD_ARC2        (4 * 101 * 101)
#define RAD_INNER2      (4 * 36 * 36)
#define RAD_GAP_OUT2    (4 * 32 * 32)
#define RAD_HUB_RIM2    (4 * 30 * 30)
#define RAD_HUB2        (4 * 28 * 28)

#define COL_TRANSPARENT A7R3_RGBA4444(0, 0, 0, 0)
#define COL_HUB         A7R3_RGBA4444(1, 1, 2, 0xf)
#define COL_HUB_RIM     A7R3_RGBA4444(5, 5, 6, 0xe)
#define COL_SEL         A7R3_RGBA4444(0xf, 0xa, 0x2, 0xf) /* Sony Alpha orange-amber */
#define COL_SEL_HI      A7R3_RGBA4444(0xf, 0xd, 0x6, 0xf)
#define COL_SEL_FILL_IN A7R3_RGBA4444(5, 3, 1, 0xf)
#define COL_SEL_FILL_OT A7R3_RGBA4444(6, 4, 1, 0xf)
#define COL_ACT_IN      A7R3_RGBA4444(2, 2, 3, 0xe)
#define COL_ACT_OT      A7R3_RGBA4444(3, 3, 4, 0xe)
#define COL_ACT_RIM     A7R3_RGBA4444(6, 6, 7, 0xd)
#define COL_EMPTY_FILL  A7R3_RGBA4444(1, 1, 2, 0x8)
#define COL_DIS_FILL    A7R3_RGBA4444(1, 1, 2, 0xa)
#define COL_TEXT        A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf)
#define COL_TEXT_DIM    A7R3_RGBA4444(7, 7, 8, 0xc)
#define COL_TITLE       A7R3_RGBA4444(0xc, 0xc, 0xd, 0xf)
#define COL_DOT_ON      A7R3_RGBA4444(4, 15, 7, 0xf)
#define COL_DOT_AMBER   A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf)
#define COL_DOT_CYAN    A7R3_RGBA4444(4, 13, 15, 0xf)
#define COL_DOT_OFF     A7R3_RGBA4444(5, 5, 6, 0xc)

/* Default 8-slot mapping (includes AWB enhancement on bottom-right slot 3) */
static const uint8_t k_default_slots[8] = {
    A7R3_RAD_ACT_LUT,   /* 0 top */
    A7R3_RAD_ACT_DEXP,  /* 1 top-right */
    A7R3_RAD_ACT_CAL,   /* 2 right */
    A7R3_RAD_ACT_WB,    /* 3 bottom-right */
    A7R3_RAD_ACT_FB,    /* 4 bottom */
    A7R3_RAD_ACT_NONE,  /* 5 bottom-left */
    A7R3_RAD_ACT_WAVE,  /* 6 left */
    A7R3_RAD_ACT_NONE,  /* 7 top-left */
};

/* Box layout inside 640x480 configurator:
 * Left 4 boxes (col 0): slots 7, 6, 5, 4
 * Right 4 boxes (col 1): slots 0, 1, 2, 3
 * All 8 leader lines use exact horizontal + 45-degree chamfer geometry. */
#define CFG_BOX_W      152
#define CFG_BOX_H      54
#define CFG_BOX_PITCH  78
#define CFG_BOX_Y0     96
#define CFG_LEFT_X     12
#define CFG_RIGHT_X    (640 - 12 - CFG_BOX_W) /* 476 */
#define CFG_RING_CX    320
#define CFG_RING_CY    240

static const uint8_t k_cfg_col_slot[2][4] = {
    { 7u, 6u, 5u, 4u }, /* left column top..bottom */
    { 0u, 1u, 2u, 3u }, /* right column top..bottom */
};

/* Sector glyph positions inside 216x216 ring (midline R=70 around 108,108) */
static const int k_slot_lbl_x[8] = { 108, 158, 178, 158, 108,  58,  38,  58 };
static const int k_slot_lbl_y[8] = {  38,  58, 108, 158, 178, 158, 108,  58 };
static const int k_slot_dot_y[8] = {  52,  72, 122, 172, 192, 172, 122,  72 };

/* Outer-ring anchor offsets (R=106 around CFG_RING_CX, CFG_RING_CY) */
static const int k_ring_ax[8] = {    0,   75,  106,   75,    0,  -75, -106,  -75 };
static const int k_ring_ay[8] = { -106,  -75,    0,   75,  106,   75,    0,  -75 };

static int g_installed;
static int g_ready;
static int g_shortcut_mode = A7R3_RADIAL_SHORTCUT_OFF;
static int g_trigger_mode = A7R3_RAD_TRIG_KEY_RELEASE;
static uint8_t g_slots[8];

static volatile int g_open;
static volatile int g_latched_open;
static volatile int g_latch_released_once;
static volatile int g_hold_down;
static volatile int g_hold_fired;
static volatile unsigned g_hold_key;
static volatile unsigned g_hold_start_ms;
static volatile unsigned g_short_reinject_key;
static volatile int g_sel = -1;
static volatile int g_sel_src;        /* 0 none, 1 joystick, 2 wheel */
static volatile unsigned g_joy_mask;
static volatile int g_finish_req;
static volatile int g_finish_sel = -1;
static int g_dirty;
static int g_last_wave_mode = A7R3_LV_WAVE_LUMA;

/* Full-screen visual 8-slot customizer state */
static volatile int g_cfg_open;
static volatile int g_cfg_dirty;
static volatile int g_cfg_close_req;
static volatile int g_cfg_step_req;
static volatile int g_cfg_col;        /* 0 left, 1 right */
static volatile int g_cfg_row;        /* 0..3 */
static volatile unsigned g_cfg_opened_ms;
static volatile int g_swallow_hold_up;
static volatile unsigned g_swallow_hold_key;
static struct a7r3_menu_exit_sm g_cfg_menu_exit;
static uint16_t g_img[RAD_W * RAD_H];
#define g_cfg_img a7r3_fb_shared_modal

static int radial_sector_of(int dx2, int dy2)
{
    int ax = (dx2 < 0) ? -dx2 : dx2;
    int ay = (dy2 < 0) ? -dy2 : dy2;

    if (dy2 < 0) {
        if (dx2 >= 0) {
            if (ax * 1000 < ay * 414) return 0;
            if (ay * 1000 < ax * 414) return 2;
            return 1;
        }
        if (ax * 1000 < ay * 414) return 0;
        if (ay * 1000 < ax * 414) return 6;
        return 7;
    }
    if (dx2 >= 0) {
        if (ay * 1000 < ax * 414) return 2;
        if (ax * 1000 < ay * 414) return 4;
        return 3;
    }
    if (ay * 1000 < ax * 414) return 6;
    if (ax * 1000 < ay * 414) return 4;
    return 5;
}

static const struct rad_glyph *act_glyph(int act)
{
    switch (act) {
    case A7R3_RAD_ACT_LUT:  return &RAD_GLYPH_LUT;
    case A7R3_RAD_ACT_DEXP: return &RAD_GLYPH_DEXP;
    case A7R3_RAD_ACT_CAL:  return &RAD_GLYPH_CAL;
    case A7R3_RAD_ACT_FB:   return &RAD_GLYPH_FB;
    case A7R3_RAD_ACT_WAVE: return &RAD_GLYPH_WAVE;
    case A7R3_RAD_ACT_WB:   return &RAD_GLYPH_WB;
    case A7R3_RAD_ACT_A43:  return &RAD_GLYPH_A43;
    case A7R3_RAD_ACT_B14:  return &RAD_GLYPH_B14;
    case A7R3_RAD_ACT_MASK: return &RAD_GLYPH_MASK;
    case A7R3_RAD_ACT_LEXP: return &RAD_GLYPH_LEXP;
    default:                return &RAD_GLYPH_NONE;
    }
}

static const char *act_tag(int act)
{
    switch (act) {
    case A7R3_RAD_ACT_LUT:  return "LIVE LUT";
    case A7R3_RAD_ACT_DEXP: return "DOUBLE EXP";
    case A7R3_RAD_ACT_CAL:  return "DISPLAY CAL";
    case A7R3_RAD_ACT_FB:   return "FOCUS BRK";
    case A7R3_RAD_ACT_WAVE: return "WAVEFORM";
    case A7R3_RAD_ACT_WB:   return "AWB EXT";
    case A7R3_RAD_ACT_A43:  return "4:3 CROP";
    case A7R3_RAD_ACT_B14:  return "14B BULB";
    case A7R3_RAD_ACT_MASK: return "FRAME MASK";
    case A7R3_RAD_ACT_LEXP: return "EXT SHUTTER";
    default:                return "EMPTY";
    }
}

static const char *act_label_en(int act)
{
    switch (act) {
    case A7R3_RAD_ACT_LUT:  return "LUT";
    case A7R3_RAD_ACT_DEXP: return a7r3_tr(MSG_RAD_DEXP);
    case A7R3_RAD_ACT_CAL:  return a7r3_tr(MSG_RAD_CAL);
    case A7R3_RAD_ACT_FB:   return a7r3_tr(MSG_RAD_FB);
    case A7R3_RAD_ACT_WAVE: return a7r3_tr(MSG_RAD_WAVE);
    case A7R3_RAD_ACT_WB:   return a7r3_tr(MSG_RAD_WB);
    case A7R3_RAD_ACT_A43:  return "4:3";
    case A7R3_RAD_ACT_B14:  return "B14";
    case A7R3_RAD_ACT_MASK: return a7r3_tr(MSG_RAD_MASK);
    case A7R3_RAD_ACT_LEXP: return a7r3_tr(MSG_RAD_LEXP);
    default:                return a7r3_tr(MSG_RAD_NONE);
    }
}

static int act_ready(int act)
{
    switch (act) {
    case A7R3_RAD_ACT_LUT:  return A7R3_FEAT_LUT ? a7r3_lut_view_is_ready() : 0;
    case A7R3_RAD_ACT_DEXP: return A7R3_FEAT_DOUBLE_EXP ? 1 : 0;
    case A7R3_RAD_ACT_CAL:  return A7R3_FEAT_DISPLAY_CAL ? a7r3_display_cal_is_ready() : 0;
    case A7R3_RAD_ACT_FB:   return A7R3_FEAT_FOCUS_BRACKET ? a7r3_focus_bracket_view_is_ready() : 0;
    case A7R3_RAD_ACT_WAVE: return A7R3_FEAT_LV_WAVE ? 1 : 0;
    case A7R3_RAD_ACT_WB:   return A7R3_FEAT_WB_EXT ? a7r3_wb_ext_is_ready() : 0;
    case A7R3_RAD_ACT_A43:  return A7R3_FEAT_ASPECT43 ? 1 : 0;
    case A7R3_RAD_ACT_B14:  return A7R3_FEAT_BULB14 ? 1 : 0;
    case A7R3_RAD_ACT_MASK: return A7R3_FEAT_FRAME_MASK ? 1 : 0;
    case A7R3_RAD_ACT_LEXP: return A7R3_FEAT_LONG_EXP ? 1 : 0;
    default:                return 0;
    }
}

static int act_on_state(int act)
{
    switch (act) {
    case A7R3_RAD_ACT_DEXP: return a7r3_dexp_get_enabled() ? 1 : 0;
    case A7R3_RAD_ACT_WAVE: return (a7r3_lv_wave_get_mode() != 0) ? 1 : 0;
    case A7R3_RAD_ACT_WB:   return (a7r3_wb_ext_get_mode() != 0) ? 1 : 0;
    case A7R3_RAD_ACT_A43:  return a7r3_aspect43_get_enabled() ? 1 : 0;
    case A7R3_RAD_ACT_B14:  return a7r3_bulb14_get_enabled() ? 1 : 0;
    case A7R3_RAD_ACT_MASK: return (a7r3_frame_mask_get_ratio() != 0) ? 1 : 0;
    case A7R3_RAD_ACT_LEXP: return (a7r3_long_exp_get_preset() != 0) ? 1 : 0;
    default:                return -1;
    }
}

static int radial_sector_is_active_slot(int sec)
{
    if (sec < 0 || sec >= 8)
        return 0;
    return (g_slots[sec] != A7R3_RAD_ACT_NONE);
}

static int radial_sector_ready(int sec)
{
    if (sec < 0 || sec >= 8)
        return 0;
    return act_ready((int)g_slots[sec]);
}

static void radial_draw_glyph_to(uint16_t *dst, int dw, int dh, int cx, int cy,
                                 const struct rad_glyph *g, uint16_t color)
{
    a7r3_draw_alpha4_s(dst, dw, dw, dh,
                       cx - ((int)g->w) / 2, cy - ((int)g->h) / 2,
                       (int)g->w, (int)g->h, g->alpha4, color);
}

static void radial_draw_dot_to(uint16_t *dst, int dw, int dh, int cx, int cy,
                               int r, uint16_t color)
{
    int dy, dx, r2 = r * r;
    for (dy = -r; dy <= r; dy++) {
        int yy = cy + dy;
        if (yy < 0 || yy >= dh) continue;
        for (dx = -r; dx <= r; dx++) {
            int xx = cx + dx;
            if (xx < 0 || xx >= dw) continue;
            if (dx * dx + dy * dy <= r2)
                dst[yy * dw + xx] = color;
        }
    }
}

static uint16_t radial_pixel_color(int dx2, int dy2, int sel, int src)
{
    int d2 = dx2 * dx2 + dy2 * dy2;
    int has_sel = (src != 0 && sel >= 0 && sel < 8);

    if (d2 > RAD_OUT2)
        return COL_TRANSPARENT;
    if (d2 <= RAD_HUB2)
        return COL_HUB;
    if (d2 <= RAD_HUB_RIM2)
        return has_sel ? COL_SEL : COL_HUB_RIM;
    if (d2 < RAD_INNER2)
        return COL_TRANSPARENT;

    {
        int sec = radial_sector_of(dx2, dy2);
        int is_act = radial_sector_is_active_slot(sec);
        int is_sel = (has_sel && sec == sel);
        int is_rdy = is_act ? radial_sector_ready(sec) : 0;

        if (radial_sector_of(dx2 + 3, dy2) != sec ||
            radial_sector_of(dx2 - 3, dy2) != sec ||
            radial_sector_of(dx2, dy2 + 3) != sec ||
            radial_sector_of(dx2, dy2 - 3) != sec)
            return COL_TRANSPARENT;

        if (!is_act) {
            if (is_sel)
                return (d2 > RAD_ARC2) ? COL_SEL : COL_SEL_FILL_IN;
            return (d2 > RAD_ARC2) ? A7R3_RGBA4444(3, 3, 4, 0x9) : COL_EMPTY_FILL;
        }

        if (is_sel) {
            if (d2 > RAD_ARC2)
                return COL_SEL;
            if (d2 < RAD_INNER2 + 4 * 2 * 36 ||
                radial_sector_of(dx2 + 5, dy2) != sec ||
                radial_sector_of(dx2 - 5, dy2) != sec ||
                radial_sector_of(dx2, dy2 + 5) != sec ||
                radial_sector_of(dx2, dy2 - 5) != sec)
                return COL_SEL_HI;
            return (d2 > 4 * 46 * 46) ? COL_SEL_FILL_OT : COL_SEL_FILL_IN;
        }

        if (!is_rdy)
            return (d2 > RAD_ARC2) ? A7R3_RGBA4444(3, 3, 4, 0xa) : COL_DIS_FILL;
        if (d2 > RAD_ARC2)
            return COL_ACT_RIM;
        return (d2 > 4 * 46 * 46) ? COL_ACT_OT : COL_ACT_IN;
    }
}

static uint16_t radial_blend_aa4(uint16_t c0, uint16_t c1, uint16_t c2, uint16_t c3)
{
    static const uint32_t k_inv[61] = {
        0u, 65536u, 32768u, 21846u, 16384u, 13108u, 10923u, 9363u, 8192u, 7282u,
        6554u, 5958u, 5462u, 5042u, 4682u, 4370u, 4096u, 3856u, 3641u, 3450u,
        3277u, 3121u, 2979u, 2850u, 2731u, 2622u, 2521u, 2428u, 2341u, 2260u,
        2185u, 2115u, 2048u, 1986u, 1928u, 1873u, 1821u, 1772u, 1725u, 1681u,
        1639u, 1599u, 1561u, 1525u, 1490u, 1457u, 1425u, 1395u, 1366u, 1338u,
        1311u, 1286u, 1261u, 1237u, 1214u, 1192u, 1171u, 1150u, 1130u, 1111u,
        1093u,
    };
    unsigned r = 0u, g = 0u, b = 0u, a = 0u;
    uint16_t cs[4] = { c0, c1, c2, c3 };
    int i;
    for (i = 0; i < 4; i++) {
        unsigned ai = cs[i] & 0xfu;
        a += ai;
        r += ((cs[i] >> 12) & 0xfu) * ai;
        g += ((cs[i] >> 8)  & 0xfu) * ai;
        b += ((cs[i] >> 4)  & 0xfu) * ai;
    }
    if (a == 0u)
        return COL_TRANSPARENT;
    if (a > 60u)
        a = 60u;
    {
        unsigned half = a >> 1;
        uint32_t inv = k_inv[a];
        r = ((r + half) * inv) >> 16;
        g = ((g + half) * inv) >> 16;
        b = ((b + half) * inv) >> 16;
    }
    a = (a + 2u) >> 2;
    if (r > 15u) r = 15u;
    if (g > 15u) g = 15u;
    if (b > 15u) b = 15u;
    if (a > 15u) a = 15u;
    return A7R3_RGBA4444(r, g, b, a);
}

static void radial_render_ring_buf(uint16_t *buf, int sel, int src, int show_empty_lbl)
{
    int use_en = (a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    int x, y, s;
    int has_sel = (src != 0 && sel >= 0 && sel < 8);

    for (y = 0; y < RAD_H; y++) {
        int dy2 = y * 2 - (RAD_H - 1);
        for (x = 0; x < RAD_W; x++) {
            int dx2 = x * 2 - (RAD_W - 1);
            int d2 = dx2 * dx2 + dy2 * dy2;
            if (d2 > (4 * 108 * 108)) {
                buf[y * RAD_W + x] = COL_TRANSPARENT;
                continue;
            }
            if (d2 > (4 * 26 * 26)) {
                uint16_t c0 = radial_pixel_color(dx2 - 1, dy2 - 1, sel, src);
                uint16_t c1 = radial_pixel_color(dx2 + 1, dy2 - 1, sel, src);
                uint16_t c2 = radial_pixel_color(dx2 - 1, dy2 + 1, sel, src);
                uint16_t c3 = radial_pixel_color(dx2 + 1, dy2 + 1, sel, src);
                buf[y * RAD_W + x] = radial_blend_aa4(c0, c1, c2, c3);
            } else {
                buf[y * RAD_W + x] = COL_HUB;
            }
        }
    }

    for (s = 0; s < 8; s++) {
        int act = (int)g_slots[s];
        uint16_t tc;
        if (act == A7R3_RAD_ACT_NONE && !show_empty_lbl)
            continue;
        tc = (act != A7R3_RAD_ACT_NONE && act_ready(act)) ? COL_TEXT : COL_TEXT_DIM;
        if (use_en)
            a7r3_l4_draw_centered_s(buf, RAD_W, RAD_W, RAD_H,
                                    k_slot_lbl_x[s], k_slot_lbl_y[s],
                                    &g_a7r3_l4_ui_11s, act_label_en(act), tc);
        else
            radial_draw_glyph_to(buf, RAD_W, RAD_H, k_slot_lbl_x[s], k_slot_lbl_y[s],
                                 act_glyph(act), tc);
        if (act != A7R3_RAD_ACT_NONE) {
            int st = act_on_state(act);
            if (st >= 0) {
                uint16_t dc = st ? ((act == A7R3_RAD_ACT_WAVE) ? COL_DOT_CYAN : COL_DOT_AMBER)
                                 : COL_DOT_OFF;
                radial_draw_dot_to(buf, RAD_W, RAD_H, k_slot_lbl_x[s], k_slot_dot_y[s], 2, dc);
            }
        }
    }

    if (has_sel) {
        int act = (int)g_slots[sel];
        int st = (act != A7R3_RAD_ACT_NONE) ? act_on_state(act) : -1;
        if (st >= 0) {
            if (use_en) {
                a7r3_l4_draw_centered_s(buf, RAD_W, RAD_W, RAD_H, 108, 102,
                                        &g_a7r3_l4_ui_11s, act_label_en(act), COL_SEL_HI);
                a7r3_l4_draw_centered_s(buf, RAD_W, RAD_W, RAD_H, 108, 117,
                                        &g_a7r3_l4_ui_11s,
                                        a7r3_tr(st ? MSG_RAD_ON : MSG_RAD_OFF),
                                        st ? COL_DOT_ON : COL_TEXT_DIM);
            } else {
                radial_draw_glyph_to(buf, RAD_W, RAD_H, 108, 102, act_glyph(act), COL_SEL_HI);
                radial_draw_glyph_to(buf, RAD_W, RAD_H, 108, 117, st ? &RAD_GLYPH_ON : &RAD_GLYPH_OFF,
                                     st ? COL_DOT_ON : COL_TEXT_DIM);
            }
        } else {
            if (use_en)
                a7r3_l4_draw_centered_s(buf, RAD_W, RAD_W, RAD_H, 108, 108,
                                        &g_a7r3_l4_ui_11s, act_label_en(act), COL_SEL_HI);
            else
                radial_draw_glyph_to(buf, RAD_W, RAD_H, 108, 108, act_glyph(act), COL_SEL_HI);
        }
    } else {
        if (use_en)
            a7r3_l4_draw_centered_s(buf, RAD_W, RAD_W, RAD_H, 108, 108,
                                    &g_a7r3_l4_ui_11s, a7r3_tr(MSG_RAD_TITLE), COL_TITLE);
        else
            radial_draw_glyph_to(buf, RAD_W, RAD_H, 108, 108, &RAD_GLYPH_TITLE, COL_TITLE);
    }
}

static int radial_render(void)
{
    radial_render_ring_buf(g_img, g_sel, g_sel_src, 0);
    a7r3_fb_panel_set(RAD_X, RAD_Y, RAD_W, RAD_H, g_img);
    return 0;
}

/* Bresenham leader line on 640x480 canvas */
static void cfg_draw_line(int x0, int y0, int x1, int y1, uint16_t col, int thick)
{
    int dx = (x1 > x0) ? (x1 - x0) : (x0 - x1);
    int dy = (y1 > y0) ? (y1 - y0) : (y0 - y1);
    int sx = (x0 < x1) ? 1 : -1;
    int sy = (y0 < y1) ? 1 : -1;
    int err = dx - dy;
    for (;;) {
        if (x0 >= 0 && x0 < (int)A7R3_FB_W && y0 >= 0 && y0 < (int)A7R3_FB_H) {
            g_cfg_img[y0 * (int)A7R3_FB_W + x0] = col;
            if (thick > 1) {
                if (x0 + 1 < (int)A7R3_FB_W) g_cfg_img[y0 * (int)A7R3_FB_W + x0 + 1] = col;
                if (y0 + 1 < (int)A7R3_FB_H) g_cfg_img[(y0 + 1) * (int)A7R3_FB_W + x0] = col;
            }
        }
        if (x0 == x1 && y0 == y1)
            break;
        {
            int e2 = err * 2;
            if (e2 > -dy) { err -= dy; x0 += sx; }
            if (e2 < dx)  { err += dx; y0 += sy; }
        }
    }
}

static void cfg_render(void)
{
    const int W = (int)A7R3_FB_W, H = (int)A7R3_FB_H;
    const uint16_t c_bg     = A7R3_RGBA4444(0x1, 0x1, 0x1, 0xf);
    const uint16_t c_hdr    = A7R3_RGBA4444(0x2, 0x2, 0x3, 0xf);
    const uint16_t c_card   = A7R3_RGBA4444(0x2, 0x2, 0x3, 0xf);
    const uint16_t c_sel_bg = A7R3_RGBA4444(0x4, 0x3, 0x1, 0xf);
    const uint16_t c_border = A7R3_RGBA4444(0x4, 0x4, 0x5, 0xf);
    const uint16_t c_line   = A7R3_RGBA4444(0x5, 0x5, 0x6, 0xf);
    const uint16_t c_amber  = A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf);
    const uint16_t c_txt    = A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf);
    const uint16_t c_dim    = A7R3_RGBA4444(0x9, 0x9, 0xa, 0xf);
    int use_en = (a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    int sel_slot = (int)k_cfg_col_slot[g_cfg_col & 1][g_cfg_row & 3];
    int col, row, x, y;

    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, 0, 0, W, H, c_bg);
    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, 0, 0, W, 52, c_hdr);
    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, 0, 52, W, 1, c_border);

    /* Title & Done button */
    if (use_en)
        a7r3_l4_draw_s(g_cfg_img, W, W, H,
                       20, 26 + (int)g_a7r3_l4_title_15b.cap_height / 2,
                       &g_a7r3_l4_title_15b, a7r3_tr(MSG_RAD_CFG_TITLE), c_txt);
    else
        a7r3_draw_alpha4_s(g_cfg_img, W, W, H, 20, 26 - (int)RAD_GLYPH_CFG_TITLE.h / 2,
                           (int)RAD_GLYPH_CFG_TITLE.w, (int)RAD_GLYPH_CFG_TITLE.h,
                           RAD_GLYPH_CFG_TITLE.alpha4, c_txt);
    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, W - 92, 12, 74, 28, A7R3_RGBA4444(0x3, 0x3, 0x4, 0xf));
    a7r3_draw_stroke_rect_s(g_cfg_img, W, W, H, W - 92, 12, 74, 28, 1, c_amber);
    if (use_en)
        a7r3_l4_draw_centered_s(g_cfg_img, W, W, H, W - 55, 26,
                                &g_a7r3_l4_body_13r, a7r3_tr(MSG_RAD_CFG_DONE), c_amber);
    else
        radial_draw_glyph_to(g_cfg_img, W, H, W - 55, 26, &RAD_GLYPH_CFG_DONE, c_amber);

    /* Render center 176x176 ring into g_img and composite onto center (opaque blend) */
    radial_render_ring_buf(g_img, sel_slot, 1, 1);
    {
        int rx0 = CFG_RING_CX - RAD_W / 2;
        int ry0 = CFG_RING_CY - RAD_H / 2;
        for (y = 0; y < RAD_H; y++) {
            for (x = 0; x < RAD_W; x++) {
                uint16_t sp = g_img[y * RAD_W + x];
                unsigned a = sp & 0xfu;
                if (a == 0u)
                    continue;
                if (a >= 14u) {
                    g_cfg_img[(ry0 + y) * W + (rx0 + x)] = sp | 0xfu;
                } else {
                    uint16_t dp = g_cfg_img[(ry0 + y) * W + (rx0 + x)];
                    unsigned ia = 15u - a;
                    unsigned r = ((((sp >> 12) & 0xfu) * a) + (((dp >> 12) & 0xfu) * ia)) / 15u;
                    unsigned g = ((((sp >> 8)  & 0xfu) * a) + (((dp >> 8)  & 0xfu) * ia)) / 15u;
                    unsigned b = ((((sp >> 4)  & 0xfu) * a) + (((dp >> 4)  & 0xfu) * ia)) / 15u;
                    g_cfg_img[(ry0 + y) * W + (rx0 + x)] = A7R3_RGBA4444(r, g, b, 0xfu);
                }
            }
        }
    }

    /* Draw horizontal + 45-deg chamfered leader lines (unselected behind selected) */
    for (col = 0; col < 2; col++) {
        for (row = 0; row < 4; row++) {
            int slot = (int)k_cfg_col_slot[col][row];
            int bx = col ? CFG_RIGHT_X : (CFG_LEFT_X + CFG_BOX_W);
            int by = CFG_BOX_Y0 + row * CFG_BOX_PITCH + CFG_BOX_H / 2;
            int ax = CFG_RING_CX + k_ring_ax[slot];
            int ay = CFG_RING_CY + k_ring_ay[slot];
            int dy = ay - by;
            int ady = (dy < 0) ? -dy : dy;
            int ex = col ? (ax + ady) : (ax - ady);
            int min_x = col ? (ax + 1) : (bx + 4);
            int max_x = col ? (bx - 4) : (ax - 1);
            if (slot == sel_slot)
                continue;
            if (ex < min_x) ex = min_x;
            if (ex > max_x) ex = max_x;
            cfg_draw_line(bx, by, ex, by, c_line, 1);
            cfg_draw_line(ex, by, ax, ay, c_line, 1);
            radial_draw_dot_to(g_cfg_img, W, H, ex, by, 1, c_line);
            radial_draw_dot_to(g_cfg_img, W, H, ax, ay, 3, c_line);
        }
    }
    /* Selected leader line on top in bright amber */
    {
        int bx = g_cfg_col ? CFG_RIGHT_X : (CFG_LEFT_X + CFG_BOX_W);
        int by = CFG_BOX_Y0 + g_cfg_row * CFG_BOX_PITCH + CFG_BOX_H / 2;
        int ax = CFG_RING_CX + k_ring_ax[sel_slot];
        int ay = CFG_RING_CY + k_ring_ay[sel_slot];
        int dy = ay - by;
        int ady = (dy < 0) ? -dy : dy;
        int ex = g_cfg_col ? (ax + ady) : (ax - ady);
        int min_x = g_cfg_col ? (ax + 1) : (bx + 4);
        int max_x = g_cfg_col ? (bx - 4) : (ax - 1);
        if (ex < min_x) ex = min_x;
        if (ex > max_x) ex = max_x;
        cfg_draw_line(bx, by, ex, by, c_amber, 2);
        cfg_draw_line(ex, by, ax, ay, c_amber, 2);
        radial_draw_dot_to(g_cfg_img, W, H, ex, by, 2, c_amber);
        radial_draw_dot_to(g_cfg_img, W, H, ax, ay, 4, c_amber);
    }

    /* Left 4 boxes (slots 7,6,5,4) and Right 4 boxes (slots 0,1,2,3) */
    for (col = 0; col < 2; col++) {
        for (row = 0; row < 4; row++) {
            int slot = (int)k_cfg_col_slot[col][row];
            int act = (int)g_slots[slot];
            int is_sel = (col == g_cfg_col && row == g_cfg_row);
            int bx = col ? CFG_RIGHT_X : CFG_LEFT_X;
            int by = CFG_BOX_Y0 + row * CFG_BOX_PITCH;
            char snum[8];
            const struct rad_glyph *gg = act_glyph(act);
            const char *tag = act_tag(act);

            a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, bx, by, CFG_BOX_W, CFG_BOX_H,
                                  is_sel ? c_sel_bg : c_card);
            a7r3_draw_stroke_rect_s(g_cfg_img, W, W, H, bx, by, CFG_BOX_W, CFG_BOX_H,
                                    is_sel ? 2 : 1, is_sel ? c_amber : c_border);
            /* Side accent bar pointing toward the ring */
            if (is_sel) {
                int bar_x = col ? bx : (bx + CFG_BOX_W - 4);
                a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, bar_x, by, 4, CFG_BOX_H, c_amber);
            }

            /* Slot number badge (S1..S8) */
            snum[0] = 'S';
            snum[1] = (char)('1' + slot);
            snum[2] = '\0';
            a7r3_draw_text_ascii_s(g_cfg_img, W, W, H, bx + 12, by + 10, snum,
                                   is_sel ? c_amber : c_dim, 1);

            /* English short tag */
            a7r3_draw_text_ascii_s(g_cfg_img, W, W, H, bx + 12, by + 33, tag,
                                   (act != A7R3_RAD_ACT_NONE) ? c_dim : A7R3_RGBA4444(5, 5, 6, 0xf), 1);

            /* Crisp Chinese glyph right-aligned (omitted on EN to avoid duplicating act_tag) */
            if (!use_en)
                radial_draw_glyph_to(g_cfg_img, W, H, bx + CFG_BOX_W - 36, by + CFG_BOX_H / 2,
                                     gg, (act != A7R3_RAD_ACT_NONE) ? c_txt : c_dim);
        }
    }

    /* Footer hint bar */
    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, 0, H - 38, W, 38, c_hdr);
    a7r3_draw_fill_rect_s(g_cfg_img, W, W, H, 0, H - 38, W, 1, c_border);
    if (use_en)
        a7r3_l4_draw_centered_s(g_cfg_img, W, W, H, W / 2, H - 19,
                                &g_a7r3_l4_ui_11s, a7r3_tr(MSG_RAD_CFG_HINT), c_dim);
    else
        radial_draw_glyph_to(g_cfg_img, W, H, W / 2, H - 19, &RAD_GLYPH_CFG_HINT, c_dim);

    a7r3_fb_pack_frame(g_cfg_img);
    a7r3_fb_present_full();
}

static void radial_execute(int sel)
{
    int act;
    if (sel < 0 || sel >= 8)
        return;
    act = (int)g_slots[sel];
    a7r3_log_hex("SDK_RADIAL_EXEC=", ((unsigned long)sel << 8) | (unsigned long)act);
    switch (act) {
    case A7R3_RAD_ACT_LUT:
        a7r3_lut_view_request_open_from_menu();
        break;
    case A7R3_RAD_ACT_DEXP: {
        int cur = a7r3_dexp_get_enabled();
        a7r3_dexp_set_enabled(cur ? 0 : 1);
        break;
    }
    case A7R3_RAD_ACT_CAL:
        a7r3_display_cal_request_open_from_menu();
        break;
    case A7R3_RAD_ACT_FB:
        a7r3_focus_bracket_view_request_open_from_menu();
        break;
    case A7R3_RAD_ACT_WAVE: {
        int cur = a7r3_lv_wave_get_mode();
        if (cur == 0) {
            int m = g_last_wave_mode;
            if (m < 1 || m >= A7R3_LV_WAVE_MODE_COUNT)
                m = A7R3_LV_WAVE_LUMA;
            a7r3_lv_wave_set_mode(m);
        } else {
            g_last_wave_mode = cur;
            a7r3_lv_wave_set_mode(0);
        }
        break;
    }
    case A7R3_RAD_ACT_WB:
        a7r3_wb_ext_request_open_from_menu();
        break;
    case A7R3_RAD_ACT_A43:
        a7r3_aspect43_set_enabled(!a7r3_aspect43_get_enabled());
        break;
    case A7R3_RAD_ACT_B14:
        a7r3_bulb14_set_enabled(!a7r3_bulb14_get_enabled());
        break;
    case A7R3_RAD_ACT_MASK:
        a7r3_frame_mask_set_ratio(a7r3_frame_mask_get_ratio() ? 0 : 1);
        break;
    case A7R3_RAD_ACT_LEXP:
        a7r3_long_exp_set_preset(a7r3_long_exp_get_preset() ? 0 : 1);
        break;
    default:
        break;
    }
}

static int radial_blocked(void)
{
    if (!a7r3_pb_focus_is_liveview())
        return 1;
    if (a7r3_menu_touch_menu_open() || a7r3_menu_touch_fn_open() ||
        a7r3_menu_touch_wb_open())
        return 1;
    if (a7r3_lut_view_is_open() || a7r3_display_cal_is_view_open() ||
        a7r3_focus_bracket_view_is_open() || a7r3_focus_bracket_is_running() ||
        a7r3_dexp_browser_is_open() || a7r3_wb_ext_is_view_open() ||
        a7r3_fb_panel_is_active() || g_cfg_open)
        return 1;
    return 0;
}

static unsigned radial_dir_bit(unsigned code)
{
    switch (code) {
    case A7R3_KEY_UP:    return 1u;
    case A7R3_KEY_RIGHT: return 2u;
    case A7R3_KEY_DOWN:  return 4u;
    case A7R3_KEY_LEFT:  return 8u;
    default:             return 0u;
    }
}

static unsigned radial_hat_to_mask(unsigned hw)
{
    unsigned m = 0u;
    if (hw & 1u) m |= 1u;
    if (hw & 2u) m |= 4u;
    if (hw & 4u) m |= 8u;
    if (hw & 8u) m |= 2u;
    return m;
}

static int radial_joy_sel(unsigned mask)
{
    switch (mask & 0xfu) {
    case 1u:  return 0;
    case 3u:  return 1;
    case 2u:  return 2;
    case 6u:  return 3;
    case 4u:  return 4;
    case 12u: return 5;
    case 8u:  return 6;
    case 9u:  return 7;
    default:  return -1;
    }
}

static int radial_decode_wheel(unsigned code, unsigned w1, unsigned w2, int *out_delta)
{
    int delta = 0;
    switch (code) {
    case A7R3_KEY_KURU_LEFT:
    case A7R3_KEY_WHEEL_LEFT:
    case A7R3_KEY_KURU2_LEFT:
    case A7R3_KEY_RING_LEFT:
    case A7R3_KEY_WHEEL2_LEFT:
    case A7R3_KEY_VG_WHEEL_LEFT:
    case A7R3_KEY_VG_WHEEL2_LEFT:
    case A7R3_KEY_WHEEL3_LEFT:
        delta = (w2 != 0u) ? -1 : 0;
        break;
    case A7R3_KEY_KURU_RIGHT:
    case A7R3_KEY_WHEEL_RIGHT:
    case A7R3_KEY_KURU2_RIGHT:
    case A7R3_KEY_RING_RIGHT:
    case A7R3_KEY_WHEEL2_RIGHT:
    case A7R3_KEY_VG_WHEEL_RIGHT:
    case A7R3_KEY_VG_WHEEL2_RIGHT:
    case A7R3_KEY_WHEEL3_RIGHT:
        delta = (w2 != 0u) ? 1 : 0;
        break;
    case A7R3_KEY_RING:
    case A7R3_KEY_RING2:
    case A7R3_KEY_WHEEL:
    case A7R3_KEY_VG_WHEEL:
    case A7R3_KEY_WHEEL2:
    case A7R3_KEY_VG_WHEEL2:
    case A7R3_KEY_KURU:
    case A7R3_KEY_KURU2:
    case A7R3_KEY_WHEEL3: {
        int raw = (w1 != 0u) ? (int)w1 : (int)w2;
        if (raw > 0) delta = 1;
        else if (raw < 0) delta = -1;
        break;
    }
    default:
        return 0;
    }
    if (out_delta) *out_delta = delta;
    return 1;
}

static void radial_open(void)
{
    g_open = 1;
    g_sel = -1;
    g_sel_src = 0;
    g_joy_mask = 0u;
    if (g_shortcut_mode == A7R3_RADIAL_SHORTCUT_JOY_CENTER) {
        g_latched_open = 1;
        g_latch_released_once = 0;
    } else {
        g_latched_open = 0;
        g_latch_released_once = 0;
    }
    g_dirty = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_RADIAL_OPEN=", g_latched_open ? 2UL : 1UL);
}

static volatile int g_cfg_tap_req;
static volatile int g_cfg_tap_x;
static volatile int g_cfg_tap_y;

static int radial_touch_cb(int x, int y, int phase, unsigned ms)
{
    (void)ms;
    if (!g_cfg_open)
        return 0;
    if (phase == 0 && !g_cfg_close_req) {
        g_cfg_tap_x = x;
        g_cfg_tap_y = y;
        g_cfg_tap_req = 1;
        a7r3_dsb();
    }
    return 1;
}

static void cfg_close_now(void)
{
    if (!g_cfg_open)
        return;
    g_cfg_open = 0;
    g_cfg_close_req = 0;
    g_cfg_dirty = 0;
    g_cfg_tap_req = 0;
    a7r3_fb_set_guard_active(0);
    a7r3_input_set_swallow(0, 0);
    a7r3_fb_restore_saved();
    a7r3_dsb();
}

static void cfg_handle_tap(int tx, int ty)
{
    int col, row;
    /* Top-right Done button */
    if (tx >= (int)A7R3_FB_W - 104 && ty <= 54) {
        g_cfg_close_req = 1;
        return;
    }
    /* Tap one of the 8 boxes */
    for (col = 0; col < 2; col++) {
        int bx = col ? CFG_RIGHT_X : CFG_LEFT_X;
        if (tx >= bx && tx < bx + CFG_BOX_W) {
            for (row = 0; row < 4; row++) {
                int by = CFG_BOX_Y0 + row * CFG_BOX_PITCH;
                if (ty >= by && ty < by + CFG_BOX_H) {
                    if (g_cfg_col == col && g_cfg_row == row) {
                        g_cfg_step_req = 1;
                    } else {
                        g_cfg_col = col;
                        g_cfg_row = row;
                    }
                    g_cfg_dirty = 1;
                    return;
                }
            }
        }
    }
    /* Tap center ring sector directly */
    {
        int dx2 = (tx - CFG_RING_CX) * 2;
        int dy2 = (ty - CFG_RING_CY) * 2;
        int d2 = dx2 * dx2 + dy2 * dy2;
        if (d2 >= RAD_INNER2 && d2 <= RAD_OUT2) {
            int sec = radial_sector_of(dx2, dy2);
            for (col = 0; col < 2; col++) {
                for (row = 0; row < 4; row++) {
                    if ((int)k_cfg_col_slot[col][row] == sec) {
                        if (g_cfg_col == col && g_cfg_row == row)
                            g_cfg_step_req = 1;
                        else {
                            g_cfg_col = col;
                            g_cfg_row = row;
                        }
                        g_cfg_dirty = 1;
                        return;
                    }
                }
            }
        }
    }
}

static int radial_key_cb(unsigned code, unsigned status)
{
    unsigned bit;

    if (!g_ready)
        return 0;

    if (g_cfg_open) {
        if (g_cfg_close_req)
            return 0; /* never swallow trailing releases while closing */
        if (status == 0u)
            return 0; /* always let key-up pass so Sony never latches a held key */
        if (code == A7R3_KEY_MENU || code == A7R3_KEY_C4 ||
            code == A7R3_KEY_S1 || code == A7R3_KEY_REMOTE_S1) {
            if ((unsigned)(a7r3_now_ms() - g_cfg_opened_ms) >= 450u)
                g_cfg_close_req = 1;
        } else if (code == A7R3_KEY_UP) {
            g_cfg_row = (g_cfg_row + 3) & 3;
            g_cfg_dirty = 1;
        } else if (code == A7R3_KEY_DOWN) {
            g_cfg_row = (g_cfg_row + 1) & 3;
            g_cfg_dirty = 1;
        } else if (code == A7R3_KEY_LEFT || code == A7R3_KEY_RIGHT) {
            g_cfg_col = g_cfg_col ? 0 : 1;
            g_cfg_dirty = 1;
        } else if (code == A7R3_KEY_ENTER) {
            g_cfg_step_req = 1;
        } else if (code == A7R3_KEY_WHEEL_LEFT || code == A7R3_KEY_KURU_LEFT || code == A7R3_KEY_KURU2_LEFT) {
            g_cfg_step_req = -1;
        } else if (code == A7R3_KEY_WHEEL_RIGHT || code == A7R3_KEY_KURU_RIGHT || code == A7R3_KEY_KURU2_RIGHT) {
            g_cfg_step_req = 1;
        }
        a7r3_dsb();
        return 1;
    }

    if (g_swallow_hold_up && code == g_swallow_hold_key) {
        if (status == 0u) {
            g_swallow_hold_up = 0;
            g_swallow_hold_key = 0u;
            a7r3_dsb();
        }
        return 1;
    }

    if (g_finish_req)
        return 1;

    if (g_open) {
        if (code == g_hold_key) {
            if (g_latched_open) {
                if (status == 0u && !g_latch_released_once) {
                    g_latch_released_once = 1;
                    g_hold_down = 0;
                    g_hold_fired = 0;
                    a7r3_dsb();
                    return 1;
                }
                if (status == 1u && g_latch_released_once) {
                    g_swallow_hold_key = code;
                    g_swallow_hold_up = 1;
                    g_hold_down = 0;
                    g_hold_fired = 0;
                    g_finish_sel = g_sel;
                    g_finish_req = 1;
                    a7r3_dsb();
                    return 1;
                }
                return (status != 0u) ? 1 : 0;
            }
            if (status == 0u) {
                g_hold_down = 0;
                g_hold_fired = 0;
                g_finish_sel = g_sel;
                g_finish_req = 1;
                a7r3_dsb();
            }
            return 1;
        }
        if (g_latched_open && status == 1u) {
            if (code == A7R3_KEY_ENTER) {
                g_swallow_hold_key = code;
                g_swallow_hold_up = 1;
                g_finish_sel = g_sel;
                g_finish_req = 1;
                a7r3_dsb();
                return 1;
            }
            if (code == A7R3_KEY_MENU || code == A7R3_KEY_C4 ||
                code == A7R3_KEY_S1 || code == A7R3_KEY_REMOTE_S1) {
                g_swallow_hold_key = code;
                g_swallow_hold_up = 1;
                g_finish_sel = -1;
                g_finish_req = 1;
                a7r3_dsb();
                return 1;
            }
        }
        if (code == 0x70f7u) {
            unsigned m = radial_hat_to_mask(status & 0xfu);
            g_joy_mask = m;
            if (m != 0u) {
                int s = radial_joy_sel(m);
                if (s >= 0) { g_sel = s; g_sel_src = 1; g_dirty = 1; }
                else if (g_sel_src == 1) { g_sel = -1; g_sel_src = 0; g_dirty = 1; }
            } else if (g_sel_src == 1) {
                if ((g_latched_open || g_trigger_mode == A7R3_RAD_TRIG_JOY_RELEASE) && g_sel >= 0) {
                    g_swallow_hold_key = g_hold_key;
                    g_swallow_hold_up = g_hold_down ? 1 : 0;
                    g_hold_down = 0;
                    g_hold_fired = 0;
                    g_finish_sel = g_sel;
                    g_finish_req = 1;
                } else {
                    g_sel = -1;
                    g_sel_src = 0;
                    g_dirty = 1;
                }
            }
            a7r3_dsb();
            return 1;
        }
        bit = radial_dir_bit(code);
        if (bit != 0u) {
            if (status != 0u) g_joy_mask |= bit;
            else g_joy_mask &= ~bit;
            if (g_joy_mask != 0u) {
                int s = radial_joy_sel(g_joy_mask);
                if (s >= 0) { g_sel = s; g_sel_src = 1; g_dirty = 1; }
            } else if (g_sel_src == 1) {
                if ((g_latched_open || g_trigger_mode == A7R3_RAD_TRIG_JOY_RELEASE) && g_sel >= 0) {
                    g_swallow_hold_key = g_hold_key;
                    g_swallow_hold_up = g_hold_down ? 1 : 0;
                    g_hold_down = 0;
                    g_hold_fired = 0;
                    g_finish_sel = g_sel;
                    g_finish_req = 1;
                } else {
                    g_sel = -1;
                    g_sel_src = 0;
                    g_dirty = 1;
                }
            }
            a7r3_dsb();
            return (status != 0u) ? 1 : 0; /* let key-up pass so Sony never latches nav keys */
        }
        return (status != 0u) ? 1 : 0; /* never swallow stray key-up events */
    }

    if (g_hold_down && code == g_hold_key) {
        if (status == 0u) {
            int fired = g_hold_fired;
            g_hold_down = 0;
            g_hold_fired = 0;
            if (!fired)
                g_short_reinject_key = g_hold_key;
            a7r3_dsb();
        }
        return 1;
    }

    if (a7r3_input_match_shortcut(g_shortcut_mode, code)) {
        if (status == 1u && !g_hold_down) {
            if (radial_blocked())
                return 0;
            g_hold_start_ms = a7r3_now_ms();
            g_hold_key = code;
            g_hold_fired = 0;
            g_hold_down = 1;
            a7r3_dsb();
            return 1;
        }
        return 0;
    }
    return 0;
}

static int radial_raw_cb(unsigned code, unsigned w1, unsigned w2)
{
    int delta = 0;

    if (!g_ready)
        return 0;
    if (g_cfg_open) {
        if (!radial_decode_wheel(code, w1, w2, &delta))
            return 0;
        if (delta == 0)
            return 0; /* never swallow wheel stop (w2==0) */
        g_cfg_step_req = (delta > 0) ? 1 : -1;
        return 1;
    }
    if (!g_open)
        return 0;
    if (!radial_decode_wheel(code, w1, w2, &delta))
        return 0;
    if (delta == 0)
        return 0; /* never swallow wheel stop (w2==0) — prevents 19Hz stuck repeat! */

    {
        int step = (delta > 0) ? 1 : -1;
        if (g_sel_src != 2) {
            int s = 0, tries;
            for (tries = 0; tries < 8; tries++) {
                if (radial_sector_is_active_slot(s) && radial_sector_ready(s))
                    break;
                s = (s + 1) & 7;
            }
            g_sel = s;
            g_sel_src = 2;
            g_dirty = 1;
        } else {
            int s = g_sel, tries;
            for (tries = 0; tries < 8; tries++) {
                s = (s + step) & 7;
                if (radial_sector_is_active_slot(s) && radial_sector_ready(s))
                    break;
            }
            g_sel = s;
            g_dirty = 1;
        }
        a7r3_dsb();
    }
    return 1;
}

int a7r3_radial_menu_install(void)
{
    unsigned i;
    if (g_installed)
        return 0;
    g_installed = 1;
    g_ready = 0;
    g_open = 0;
    g_latched_open = 0;
    g_latch_released_once = 0;
    g_cfg_open = 0;
    g_cfg_dirty = 0;
    g_cfg_close_req = 0;
    g_cfg_step_req = 0;
    g_cfg_opened_ms = 0u;
    g_swallow_hold_up = 0;
    g_swallow_hold_key = 0u;
    g_cfg_col = 1;
    g_cfg_row = 3; /* highlight new AWB slot by default */
    g_hold_down = 0;
    g_hold_fired = 0;
    g_hold_key = 0u;
    g_short_reinject_key = 0u;
    g_sel = -1;
    g_sel_src = 0;
    g_joy_mask = 0u;
    g_finish_req = 0;
    g_finish_sel = -1;
    g_dirty = 0;
    g_shortcut_mode = A7R3_RADIAL_SHORTCUT_OFF;
    for (i = 0u; i < 8u; i++)
        g_slots[i] = k_default_slots[i];

    a7r3_input_set_radial_key_cb(radial_key_cb);
    a7r3_input_set_radial_raw_cb(radial_raw_cb);
    a7r3_input_set_radial_touch_cb(radial_touch_cb);
    g_ready = 1;
    a7r3_log_hex("SDK_RADIAL_READY=", 1UL);
    return 0;
}

void a7r3_radial_menu_remove(void)
{
    if (!g_installed)
        return;
    a7r3_input_set_radial_key_cb(NULL);
    a7r3_input_set_radial_raw_cb(NULL);
    a7r3_input_set_radial_touch_cb(NULL);
    a7r3_menu_exit_cancel(&g_cfg_menu_exit);
    if (g_cfg_open)
        cfg_close_now();
    if (g_open)
        a7r3_fb_panel_hide();
    g_ready = 0;
    g_open = 0;
    g_latched_open = 0;
    g_latch_released_once = 0;
    g_hold_down = 0;
    g_hold_fired = 0;
    g_short_reinject_key = 0u;
    g_finish_req = 0;
    g_finish_sel = -1;
    g_shortcut_mode = A7R3_RADIAL_SHORTCUT_OFF;
    g_installed = 0;
    a7r3_dsb();
    a7r3_log_str("SDK_RADIAL_REMOVED=1\n");
}

int a7r3_radial_menu_is_ready(void) { return g_ready; }
int a7r3_radial_menu_is_open(void)  { return g_open; }
int a7r3_radial_menu_is_cfg_open(void) { return g_cfg_open; }
int a7r3_radial_menu_get_shortcut(void) { return g_shortcut_mode; }

void a7r3_radial_menu_set_shortcut(int mode)
{
    if (mode < 0 || mode >= A7R3_RADIAL_SHORTCUT_COUNT)
        mode = A7R3_RADIAL_SHORTCUT_OFF;
    g_shortcut_mode = mode;
    a7r3_dsb();
    a7r3_config_mark_dirty();
}

int a7r3_radial_menu_get_trigger(void)
{
    return g_trigger_mode;
}

void a7r3_radial_menu_set_trigger(int mode)
{
    g_trigger_mode = (mode == A7R3_RAD_TRIG_JOY_RELEASE)
                         ? A7R3_RAD_TRIG_JOY_RELEASE
                         : A7R3_RAD_TRIG_KEY_RELEASE;
    a7r3_dsb();
    a7r3_config_mark_dirty();
}

int a7r3_radial_menu_get_slot(int slot)
{
    if (slot < 0 || slot >= 8)
        return A7R3_RAD_ACT_NONE;
    return (int)g_slots[slot];
}

void a7r3_radial_menu_set_slot(int slot, int act)
{
    if (slot < 0 || slot >= 8)
        return;
    if (act < 0 || act >= A7R3_RAD_ACT_COUNT)
        act = A7R3_RAD_ACT_NONE;
    g_slots[slot] = (uint8_t)act;
    g_dirty = 1;
    g_cfg_dirty = 1;
    a7r3_dsb();
    a7r3_config_mark_dirty();
}

void a7r3_radial_menu_request_cfg_open(void)
{
    a7r3_menu_exit_begin(&g_cfg_menu_exit);
}

void a7r3_radial_menu_reset(void)
{
    unsigned i;
    a7r3_radial_menu_set_shortcut(A7R3_RADIAL_SHORTCUT_OFF);
    g_trigger_mode = A7R3_RAD_TRIG_KEY_RELEASE;
    for (i = 0u; i < 8u; i++)
        g_slots[i] = k_default_slots[i];
    g_dirty = 1;
    g_cfg_dirty = 1;
}

void a7r3_radial_menu_tick(void)
{
    unsigned now;

    if (!g_ready)
        return;
    now = a7r3_now_ms();

    if (a7r3_menu_exit_step(&g_cfg_menu_exit, now)) {
        a7r3_fb_overlay_hide();
        a7r3_fb_overlay_pump();
        a7r3_fb_save_native(NULL);
        a7r3_fb_set_guard_active(1);
        a7r3_input_set_swallow(1, 1);
        g_cfg_tap_req = 0;
        g_cfg_open = 1;
        g_cfg_close_req = 0;
        g_cfg_step_req = 0;
        g_cfg_opened_ms = now;
        g_cfg_dirty = 1;
        a7r3_dsb();
        a7r3_log_hex("SDK_RADIAL_CFG_OPEN=", 1UL);
    }

    if (g_cfg_open) {
        if (!a7r3_pb_focus_is_liveview()) {
            cfg_close_now();
            return;
        }
        if (g_cfg_tap_req) {
            int tx = g_cfg_tap_x, ty = g_cfg_tap_y;
            g_cfg_tap_req = 0;
            cfg_handle_tap(tx, ty);
        }
        if (g_cfg_step_req != 0) {
            int st = g_cfg_step_req;
            int slot = (int)k_cfg_col_slot[g_cfg_col & 1][g_cfg_row & 3];
            int act = (int)g_slots[slot] + st;
            g_cfg_step_req = 0;
            if (act < 0) act = A7R3_RAD_ACT_COUNT - 1;
            if (act >= A7R3_RAD_ACT_COUNT) act = 0;
            g_slots[slot] = (uint8_t)act;
            g_cfg_dirty = 1;
            a7r3_config_mark_dirty();
        }
        if (g_cfg_close_req) {
            cfg_close_now();
            return;
        }
        if (g_cfg_dirty) {
            g_cfg_dirty = 0;
            cfg_render();
        }
        a7r3_fb_repair_tick();
        return;
    }

    if (g_short_reinject_key != 0u) {
        unsigned k = g_short_reinject_key;
        g_short_reinject_key = 0u;
        a7r3_dsb();
        (void)a7r3_input_send_key_click_passthrough(k, 20u);
    }

    if (g_finish_req) {
        int sel;
        g_finish_req = 0;
        sel = g_finish_sel;
        g_finish_sel = -1;
        g_open = 0;
        g_latched_open = 0;
        g_latch_released_once = 0;
        g_sel = -1;
        g_sel_src = 0;
        g_joy_mask = 0u;
        g_dirty = 0;
        g_hold_down = 0;
        g_hold_fired = 0;
        a7r3_fb_panel_hide();
        a7r3_fb_panel_pump();
        a7r3_log_hex("SDK_RADIAL_CLOSE=",
                     (sel >= 0) ? ((unsigned long)sel | 0x100UL) : 0UL);
        if (sel >= 0)
            radial_execute(sel);
        return;
    }

    if (!g_open && g_hold_down && !g_hold_fired &&
        (unsigned)(now - g_hold_start_ms) >= RAD_LONG_MS) {
        g_hold_fired = 1;
        a7r3_dsb();
        radial_open();
    }

    if (g_open) {
        if (g_dirty) {
            radial_render();
            g_dirty = 0;
        }
        a7r3_fb_panel_pump();
    }
}
