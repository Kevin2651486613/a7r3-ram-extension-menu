#include "a7r3_features.h"
#if A7R3_FEAT_WB_EXT

#include "a7r3_wb_ext.h"
#include "a7r3_wb_font.h"
#include "a7r3_input.h"
#include "a7r3_shutter_sfx.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_draw_latin4.h"
#include "a7r3_i18n.h"
#include "a7r3_pb_focus.h"
#include "a7r3_menu_touch.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_radial_menu.h"
#include "a7r3_double_exp.h"
#include "a7r3_config.h"
#include "../kmod/a7r3_fl4_abi.h"

#define WB_CMD_PATH     "/tmp_bt/wb_cmd"
#define WB_STAT_PATH    "/tmp_bt/wb_stat.txt"
#define WB_DIR_SD       "A7R3EXT\\WB"

/* Verified Live-View 0x30700 UYVY pyramid 6-slot ring (matches a7r3_lv_wave.c) */
#define LV_MAP_PHYS     0x240c5000UL
#define LV_MAP_LEN      0x004c5000UL
#define LV_SLOT_COUNT   6u
#define LV_W            640u
#define LV_H            426u
#define LV_STRIDE       1280u
#define LV_Y_SCREEN_OFF 27 /* 3:2 640x426 image centered vertically on 640x480 LCD */

/* Floating WB sampling box overlay geometry (80x100 = 19px header + 1px gap + 80x80 compact box) */
#define WB_OVL_W        80
#define WB_OVL_H        100
#define WB_OVL_HDR_H    19
#define WB_OVL_BOX_Y    20
#define WB_OVL_BOX_SZ   80
#define WB_OVL_PAD      10
#define WB_HOLD_START_MS 180u
#define WB_HOLD_FIRE_MS  550u
#define WB_DRAG_THRESH   6
#define WB_FLASH_MS      950u

static const unsigned long g_lv_slot_off[LV_SLOT_COUNT] = {
    0x000200UL, 0x0cba00UL, 0x197200UL, 0x262a00UL, 0x32e200UL, 0x3f9a00UL
};
static unsigned g_lv_slot_sig[LV_SLOT_COUNT];
static int      g_lv_sigs_init;
static unsigned g_lv_last_slot;

static int      g_installed;
static int      g_ready;
static int      g_dirty;
static int      g_mode = A7R3_WB_EXT_OFF;
static int      g_lock_mode = A7R3_WBL_OFF;
static int      g_damping = A7R3_WB_DAMP_STOCK;

/* Shutter/REC observer state (written on input thread, read on worker tick) */
static volatile int g_s1_down;
static volatile int g_s2_down;
static volatile int g_rec_active;
static volatile int g_manual_lock;

/* Extended Kelvin / tint / bias / raw gain */
static int      g_kelvin = 5500;
static int      g_tint = 0;
static uint16_t g_ref_r = 24881u; /* 5500K Q13 factory anchor (Sony 0x635e1020) */
static uint16_t g_ref_b = 11802u; /* 5500K Q13 factory anchor (Sony 0x635e1020) */
static uint16_t g_raw_r = 24881u;
static uint16_t g_raw_b = 11802u;
static uint16_t g_bias_r_q10 = 1024u;
static uint16_t g_bias_b_q10 = 1024u;

/* Smooth Kelvin ramp state */
static int      g_ramp_active;
static int      g_ramp_k0;
static int      g_ramp_k1;
static int      g_ramp_t0;
static int      g_ramp_t1;
static unsigned g_ramp_start_ms;
static unsigned g_ramp_dur_ms;

/* Flash mixed-light bias (StrbPre) */
static int      g_strb_enabled;
static int      g_strb_r_pct;
static int      g_strb_b_pct;
static int      g_strb_amb_off;

/* AWB accuracy enhancement: Zone Bias, Soft Clamp, White-Patch Highlight Assist */
static int      g_zone_warm;     /* -20..+20 (% clean-white pull below 3500K) */
static int      g_zone_mid_gm;   /* -10..+10 (G/M LED/fluor fix in 3500..5500K) */
static int      g_zone_cool;     /* -20..+20 (% warm-up above 6500K) */
static int      g_awb_clamp;     /* 0=OFF, 1=MID(±50%), 2=HI(±35%) */
static int      g_wp_assist;     /* 0=OFF, 1=20%, 2=40% highlight white-patch assist */
static int      g_wp_r_q10 = 1024;
static int      g_wp_b_q10 = 1024;
static unsigned g_wp_cnt;
static unsigned g_wp_last_ms;
static uint16_t g_eff_r_q10 = 1024u;
static uint16_t g_eff_b_q10 = 1024u;

/* Full AWB enhancement floating sidebar panel (168x416, 2 crisp pages x 6 spacious rows) */
#define WB_PANEL_W       168
#define WB_PANEL_H       416
#define WB_PANEL_X       0
#define WB_PANEL_Y       32
#define WB_PANEL_HDR_H   34
#define WB_PANEL_ROW_Y0  42
#define WB_PANEL_ROW_H   48
#define WB_PANEL_PITCH   54
#define WB_PANEL_P1_ROWS 6
#define WB_PANEL_P2_ROWS 6
#define WB_LONG_PRESS_MS 500u

enum {
    WBR_MODE = 0,
    WBR_KELVIN,
    WBR_TINT,
    WBR_LOCK,
    WBR_DAMP,
    WBR_BOX
};

enum {
    WBR2_WP = 0,
    WBR2_WARM,
    WBR2_MID_GM,
    WBR2_COOL,
    WBR2_CLAMP,
    WBR2_SAMPLE
};

static const int k_wb_kelvins[] = {
    1500, 2000, 2500, 3200, 4000, 5500, 6500, 8000, 10000, 12500, 15000
};
#define WB_K_CNT ((int)(sizeof(k_wb_kelvins) / sizeof(k_wb_kelvins[0])))

static volatile int g_view_open;
static volatile int g_view_page;
static volatile int g_view_focus;
static int          g_view_dirty;
static int          g_view_shown;
static unsigned     g_view_last_ms;
static volatile int g_view_close_req;
static volatile int g_view_act_req;
static volatile int g_view_step_req;
static volatile int g_view_step_row;
static struct a7r3_menu_exit_sm g_wb_menu_exit;
static uint16_t     g_panel_img[WB_PANEL_W * WB_PANEL_H];

/* Shortcut long-press + native WB menu takeover (mirrors display_cal / focus_bracket_view) */
static int          g_shortcut_mode;
static int          g_takeover_wb;
static int          g_opened_by_takeover;
static int          g_takeover_suppress;
static volatile int g_sc_down;
static volatile int g_sc_fired;
static volatile unsigned g_sc_start_ms;
static volatile unsigned g_sc_key;
static volatile unsigned g_sc_reinject_key;

/* Compact always-on custom WB HUD pill placed over right-side native 5500K slot */
#define WB_HUD_X         562
#define WB_HUD_Y         136
#define WB_HUD_W         74
#define WB_HUD_H         88
static int               g_hud_shown;
static unsigned          g_hud_last_ms;
static uint16_t          g_hud_img[WB_HUD_W * WB_HUD_H];

/* Custom WB sampling box + floating overlay touch state */
static struct a7r3_wb_box g_box = { 280u, 173u, 80u, 80u };
static volatile int g_ovl_on;
static int          g_ovl_shown;
static int          g_ovl_dirty;
static int          g_ovl_sx = 280;
static int          g_ovl_sy = 180;
static unsigned     g_ovl_last_ms;
static unsigned     g_ovl_flash_until;
static int          g_ovl_flash_ok;
static int          g_ovl_flash_rc;
static volatile int g_tp_grab;
static volatile int g_tp_dragging;
static volatile int g_tp_hold_fired;
static volatile int g_tp_down_x;
static volatile int g_tp_down_y;
static volatile int g_tp_grab_ox;
static volatile int g_tp_grab_oy;
static volatile unsigned g_tp_down_ms;
static volatile int g_tp_sample_req;
static uint16_t     g_wb_img[WB_OVL_W * WB_OVL_H];

/* Last queried RTOS status */
static A7r3WbStatus g_last_st;
static unsigned     g_last_poll_ms;
static unsigned     g_last_cmd_ms;

/* Factory-calibrated ILCE-7RM3 (v3.10) Q13 (R_gain, B_gain) curve from Sony 0x635e1020
 * and live RAM table *(0x64728f9c)+0xc60..0xc85 (slot=0x6433b400).
 * Exact match against factory presets: 7500K=(29051,10450), 6100K=(26344,11284),
 * 5300K=(24340,12007), 2850K=(14492,18040). Extrapolated via same formula to 1500..15000K.
 * Interpolated in decimired (10,000,000 / K) for smooth, accurate response. */
static const struct {
    int k;
    int dmired;     /* 10,000,000 / k */
    uint16_t r_q13;
    uint16_t b_q13;
} g_kelvin_lut[] = {
    {  1500, 6667,  5281u, 39852u },
    {  1600, 6250,  6033u, 35894u },
    {  1700, 5882,  6786u, 32729u },
    {  1900, 5263,  8271u, 28020u },
    {  2100, 4762,  9709u, 24707u },
    {  2300, 4348, 11083u, 22269u },
    {  2500, 4000, 12386u, 20407u },
    {  2800, 3571, 14205u, 18326u },
    {  3200, 3125, 16384u, 16384u },
    {  3600, 2778, 18308u, 15017u },
    {  4000, 2500, 20009u, 14004u },
    {  4500, 2222, 21866u, 13062u },
    {  5000, 2000, 23474u, 12354u },
    {  5500, 1818, 24881u, 11802u },
    {  6000, 1667, 26113u, 11362u },
    {  6500, 1538, 27207u, 11002u },
    {  7500, 1333, 29051u, 10450u },
    {  8500, 1176, 30546u, 10047u },
    {  9900, 1010, 32213u,  9635u },
    { 11000,  909, 33271u,  9395u },
    { 12500,  800, 34451u,  9141u },
    { 15000,  667, 35952u,  8840u },
};

#define KELVIN_LUT_N (sizeof(g_kelvin_lut) / sizeof(g_kelvin_lut[0]))

static unsigned wb_udiv(unsigned n, unsigned d)
{
    unsigned q = 0u, bit = 1u;
    if (d == 0u)
        return 0u;
    while (d <= n && !(d & 0x80000000u)) {
        d <<= 1;
        bit <<= 1;
    }
    while (bit != 0u) {
        if (n >= d) {
            n -= d;
            q |= bit;
        }
        d >>= 1;
        bit >>= 1;
    }
    return q;
}

static int wb_sdiv(int n, int d)
{
    int neg = 0;
    unsigned un, ud, q;
    if (d == 0)
        return 0;
    if (n < 0) { neg = !neg; un = (unsigned)(-n); } else { un = (unsigned)n; }
    if (d < 0) { neg = !neg; ud = (unsigned)(-d); } else { ud = (unsigned)d; }
    q = wb_udiv(un, ud);
    return neg ? -(int)q : (int)q;
}

static uint16_t clamp_gain_u16(int v)
{
    if (v < (int)A7R3_WB_GAIN_MIN)
        return (uint16_t)A7R3_WB_GAIN_MIN;
    if (v > (int)A7R3_WB_GAIN_MAX)
        return (uint16_t)A7R3_WB_GAIN_MAX;
    return (uint16_t)v;
}

static void kelvin_to_gains(int kelvin, int tint, uint16_t *out_r, uint16_t *out_b)
{
    unsigned i;
    int rq = 24881, bq = 11802, dm, tscale;

    if (kelvin < A7R3_WB_KELVIN_MIN) kelvin = A7R3_WB_KELVIN_MIN;
    if (kelvin > A7R3_WB_KELVIN_MAX) kelvin = A7R3_WB_KELVIN_MAX;
    if (tint < -15) tint = -15;
    if (tint > 15)  tint = 15;

    dm = (int)wb_udiv(10000000u, (unsigned)kelvin);
    rq = (int)g_kelvin_lut[0].r_q13;
    bq = (int)g_kelvin_lut[0].b_q13;
    for (i = 0u; i + 1u < KELVIN_LUT_N; i++) {
        int k0 = g_kelvin_lut[i].k;
        int k1 = g_kelvin_lut[i + 1u].k;
        if (kelvin >= k0 && kelvin <= k1) {
            int m0 = g_kelvin_lut[i].dmired;
            int m1 = g_kelvin_lut[i + 1u].dmired;
            int span = m0 - m1;
            int pos = m0 - dm;
            if (pos < 0) pos = 0;
            if (pos > span) pos = span;
            rq = (int)g_kelvin_lut[i].r_q13 +
                 wb_sdiv(((int)g_kelvin_lut[i + 1u].r_q13 - (int)g_kelvin_lut[i].r_q13) * pos, span);
            bq = (int)g_kelvin_lut[i].b_q13 +
                 wb_sdiv(((int)g_kelvin_lut[i + 1u].b_q13 - (int)g_kelvin_lut[i].b_q13) * pos, span);
            break;
        }
    }

    /* +tint shifts magenta (raises R & B relative to G); -tint shifts green. */
    tscale = 1024 + tint * 20;
    rq = (rq * tscale + 512) >> 10;
    bq = (bq * tscale + 512) >> 10;

    *out_r = clamp_gain_u16(rq);
    *out_b = clamp_gain_u16(bq);
}

static int want_lock_active(void)
{
    if (g_manual_lock || g_lock_mode == A7R3_WBL_MANUAL)
        return 1;
    if (g_lock_mode == A7R3_WBL_S1 && g_s1_down)
        return 1;
    if (g_lock_mode == A7R3_WBL_S2_BURST && g_s2_down)
        return 1;
    if (g_lock_mode == A7R3_WBL_REC && g_rec_active)
        return 1;
    return 0;
}

static int want_awb_assist(void)
{
    return (g_zone_warm != 0 || g_zone_mid_gm != 0 || g_zone_cool != 0 ||
            g_awb_clamp != 0 || g_wp_assist != 0);
}

static int want_hooks_enabled(void)
{
    if (g_mode != A7R3_WB_EXT_OFF)
        return 1;
    if (g_lock_mode != A7R3_WBL_OFF || g_manual_lock)
        return 1;
    if (g_strb_enabled || want_awb_assist())
        return 1;
    return 0;
}

/* Invert factory Q13 (R_gain, B_gain) curve to estimate Kelvin (1500..15000K) and G/M tint. */
static void gains_to_est_kt(int r_gain, int b_gain, int *out_k, int *out_tint)
{
    unsigned i;
    int rb_q10, est_k = 5500, est_t = 0;
    int kr = 24881, kb = 11802, t_r, t_b;

    if (r_gain < 100) r_gain = 100;
    if (b_gain < 100) b_gain = 100;
    rb_q10 = (int)wb_udiv((unsigned)r_gain * 1024u, (unsigned)b_gain);

    if (rb_q10 <= (int)wb_udiv((unsigned)g_kelvin_lut[0].r_q13 * 1024u, g_kelvin_lut[0].b_q13)) {
        est_k = g_kelvin_lut[0].k;
    } else if (rb_q10 >= (int)wb_udiv((unsigned)g_kelvin_lut[KELVIN_LUT_N - 1u].r_q13 * 1024u,
                                      g_kelvin_lut[KELVIN_LUT_N - 1u].b_q13)) {
        est_k = g_kelvin_lut[KELVIN_LUT_N - 1u].k;
    } else {
        for (i = 0u; i + 1u < KELVIN_LUT_N; i++) {
            int r0 = (int)wb_udiv((unsigned)g_kelvin_lut[i].r_q13 * 1024u, g_kelvin_lut[i].b_q13);
            int r1 = (int)wb_udiv((unsigned)g_kelvin_lut[i + 1u].r_q13 * 1024u, g_kelvin_lut[i + 1u].b_q13);
            if (rb_q10 >= r0 && rb_q10 <= r1 && r1 > r0) {
                int m0 = g_kelvin_lut[i].dmired;
                int m1 = g_kelvin_lut[i + 1u].dmired;
                int dm = m0 - wb_sdiv((m0 - m1) * (rb_q10 - r0), r1 - r0);
                if (dm < 1) dm = 1;
                est_k = (int)wb_udiv(10000000u, (unsigned)dm);
                break;
            }
        }
    }
    est_k = ((est_k + 25) / 50) * 50;
    if (est_k < A7R3_WB_KELVIN_MIN) est_k = A7R3_WB_KELVIN_MIN;
    if (est_k > A7R3_WB_KELVIN_MAX) est_k = A7R3_WB_KELVIN_MAX;

    {
        uint16_t qr = 24881u, qb = 11802u;
        kelvin_to_gains(est_k, 0, &qr, &qb);
        kr = (int)qr; kb = (int)qb;
    }
    t_r = wb_sdiv((r_gain - kr) * 1024, kr);
    t_b = wb_sdiv((b_gain - kb) * 1024, kb);
    est_t = wb_sdiv(((t_r + t_b) >> 1), 20);
    if (est_t < -10) est_t = -10;
    if (est_t > 10)  est_t = 10;

    if (out_k) *out_k = est_k;
    if (out_tint) *out_tint = est_t;
}

static void wb_compute_eff_bias(uint16_t *out_r, uint16_t *out_b)
{
    int rq = (g_mode == A7R3_WB_EXT_OFF) ? 1024 : (int)g_bias_r_q10;
    int bq = (g_mode == A7R3_WB_EXT_OFF) ? 1024 : (int)g_bias_b_q10;
    unsigned obs_r = g_last_st.obs_r;
    unsigned obs_b = g_last_st.obs_b;

    if (g_mode == A7R3_WB_EXT_OFF && !want_awb_assist()) {
        *out_r = 1024u;
        *out_b = 1024u;
        return;
    }

    /* 1. White-Patch highlight assist (gentle smoothed correction) */
    if (g_wp_assist > 0) {
        rq = (rq * g_wp_r_q10 + 512) >> 10;
        bq = (bq * g_wp_b_q10 + 512) >> 10;
    }

    /* 2. Zone-based color temperature compensation (uses pre-bias native obs_r/obs_b)
     * Factory IMX251/A7R3 R/B ratio: 3500K=117%, 5500K=211%, 6500K=247%. */
    if (obs_r > 100u && obs_b > 100u) {
        int rb_pct = (int)wb_udiv(obs_r * 100u, obs_b);
        if (rb_pct < 117 && g_zone_warm != 0) {
            /* Warm light (<3500K): + = cleaner/cooler white, - = keep warmer */
            int rs = 1024 - wb_sdiv(g_zone_warm * 1024, 100);
            int bs = 1024 + wb_sdiv(g_zone_warm * 1024, 100);
            rq = (rq * rs + 512) >> 10;
            bq = (bq * bs + 512) >> 10;
        } else if (rb_pct >= 117 && rb_pct <= 247 && g_zone_mid_gm != 0) {
            /* Mixed/LED (3500..6500K): + = magenta (lift R&B), - = green */
            int tscale = 1024 + g_zone_mid_gm * 18;
            rq = (rq * tscale + 512) >> 10;
            bq = (bq * tscale + 512) >> 10;
        } else if (rb_pct > 247 && g_zone_cool != 0) {
            /* Shade/Cool (>6500K): + = warmer, - = keep cooler */
            int rs = 1024 + wb_sdiv(g_zone_cool * 1024, 100);
            int bs = 1024 - wb_sdiv(g_zone_cool * 1024, 100);
            rq = (rq * rs + 512) >> 10;
            bq = (bq * bs + 512) >> 10;
        }

        /* 3. Anti-runaway soft clamp relative to g_ref_r/g_ref_b */
        if (g_awb_clamp > 0 && g_ref_r > 100u && g_ref_b > 100u) {
            int max_dev = (g_awb_clamp == 2) ? 358 : 512; /* ±35% or ±50% in Q10 */
            int lo = 1024 - max_dev, hi = 1024 + max_dev;
            int rel_r = (int)wb_udiv(obs_r * 1024u, g_ref_r);
            int rel_b = (int)wb_udiv(obs_b * 1024u, g_ref_b);
            if (rel_r > hi) {
                int tgt = hi + ((rel_r - hi) >> 1);
                rq = wb_sdiv(rq * tgt, rel_r);
            } else if (rel_r < lo) {
                int tgt = lo - ((lo - rel_r) >> 1);
                rq = wb_sdiv(rq * tgt, rel_r);
            }
            if (rel_b > hi) {
                int tgt = hi + ((rel_b - hi) >> 1);
                bq = wb_sdiv(bq * tgt, rel_b);
            } else if (rel_b < lo) {
                int tgt = lo - ((lo - rel_b) >> 1);
                bq = wb_sdiv(bq * tgt, rel_b);
            }
        }
    }

    if (rq < 512)  rq = 512;
    if (rq > 2048) rq = 2048;
    if (bq < 512)  bq = 512;
    if (bq > 2048) bq = 2048;
    *out_r = (uint16_t)rq;
    *out_b = (uint16_t)bq;
}

static int wb_fill_and_send_cfg(uint16_t eff_r, uint16_t eff_b)
{
    A7r3WbConfig cfg;
    long rc;

    cfg.magic = A7R3_WB_MAGIC;
    cfg.flags = 0u;
    cfg.override_r = 0u;
    cfg.override_b = 0u;
    cfg.r_scale_q10 = eff_r;
    cfg.b_scale_q10 = eff_b;
    cfg.strb_r_q10 = (uint16_t)(1024 + wb_sdiv(g_strb_r_pct * 1024, 100));
    cfg.strb_b_q10 = (uint16_t)(1024 + wb_sdiv(g_strb_b_pct * 1024, 100));
    cfg.strb_amb_off = (int8_t)g_strb_amb_off;
    cfg.lpf_mode = (uint8_t)g_damping;
    cfg.reserved = 0u;

    if (want_hooks_enabled())
        cfg.flags |= A7R3_WB_FLAG_ENABLE;

    if (g_mode == A7R3_WB_EXT_KELVIN) {
        uint16_t kr = 16000u, kb = 16000u;
        kelvin_to_gains(g_kelvin, g_tint, &kr, &kb);
        cfg.override_r = kr;
        cfg.override_b = kb;
        cfg.flags |= A7R3_WB_FLAG_OVERRIDE;
    } else if (g_mode == A7R3_WB_EXT_RAW_GAIN) {
        cfg.override_r = clamp_gain_u16((int)g_raw_r);
        cfg.override_b = clamp_gain_u16((int)g_raw_b);
        cfg.flags |= A7R3_WB_FLAG_OVERRIDE;
    } else if (want_lock_active()) {
        cfg.flags |= A7R3_WB_FLAG_LOCK;
    }

    if (g_mode != A7R3_WB_EXT_KELVIN && g_mode != A7R3_WB_EXT_RAW_GAIN) {
        if (eff_r != 1024u || eff_b != 1024u)
            cfg.flags |= A7R3_WB_FLAG_BIAS;
    }

    if (g_strb_enabled)
        cfg.flags |= A7R3_WB_FLAG_STRB_BIAS;

    if (g_damping != A7R3_WB_DAMP_STOCK)
        cfg.flags |= A7R3_WB_FLAG_LPF_SET;

    rc = a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_WB, (long)&cfg, (long)A7R3_WB_CMD_SET);
    return (rc == 0L) ? 0 : -1;
}

static int wb_push_kmod(void)
{
    uint16_t eff_r = g_eff_r_q10, eff_b = g_eff_b_q10;
    int rc;

    /* Freeze dynamic bias while LOCK is active so burst frames cannot drift. */
    if (!want_lock_active()) {
        wb_compute_eff_bias(&eff_r, &eff_b);
        g_eff_r_q10 = eff_r;
        g_eff_b_q10 = eff_b;
    }

    rc = wb_fill_and_send_cfg(eff_r, eff_b);
    if (rc == 0)
        g_dirty = 0;
    return rc;
}

/* Synchronous fast push from input observer (only when hooks are already armed,
 * so a7r3_fl4.c never invokes stop_machine() on the input thread). */
static void wb_push_kmod_fast(void)
{
    if (!g_ready || !want_hooks_enabled()) {
        g_dirty = 1;
        return;
    }
    if (wb_fill_and_send_cfg(g_eff_r_q10, g_eff_b_q10) != 0)
        g_dirty = 1;
    else
        g_dirty = 0;
}

static int wb_query_kmod(void)
{
    A7r3WbStatus st;
    long rc;

    st.magic = 0u;
    rc = a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_WB, (long)&st, (long)A7R3_WB_CMD_QUERY);
    if (rc < -1L || st.magic != A7R3_WB_MAGIC) {
        g_ready = 0;
        return -1;
    }
    g_last_st = st;
    g_ready = (rc >= 0L) ? 1 : 0;
    return (int)rc;
}

static int wb_key_observer(unsigned code, unsigned status)
{
    int down = (status != 0u) ? 1 : 0;
    int prev;

    if (code == A7R3_KEY_S1 || code == A7R3_KEY_REMOTE_S1) {
        prev = g_s1_down;
        g_s1_down = down;
        if (prev != down && g_lock_mode == A7R3_WBL_S1)
            wb_push_kmod_fast();
        if (down && g_view_open)
            g_view_close_req = 1;
        return 0; /* never swallow shutter */
    } else if (code == A7R3_KEY_S2 || code == A7R3_KEY_REMOTE_S2) {
        prev = g_s2_down;
        g_s2_down = down;
        if (prev != down && g_lock_mode == A7R3_WBL_S2_BURST)
            wb_push_kmod_fast();
        return 0; /* never swallow shutter */
    } else if (code == A7R3_KEY_REC && down) {
        g_rec_active = g_rec_active ? 0 : 1;
        if (g_lock_mode == A7R3_WBL_REC)
            wb_push_kmod_fast();
        return 0;
    }

    /* Long-press shortcut key handling (when sidebar closed or toggling off) */
    if (a7r3_input_match_shortcut(g_shortcut_mode, code) && !a7r3_menu_touch_menu_open()) {
        if (down) {
            if (!g_sc_down) {
                g_sc_down = 1;
                g_sc_fired = 0;
                g_sc_key = code;
                g_sc_start_ms = a7r3_now_ms();
                a7r3_dsb();
            }
            return 1;
        }
        if (g_sc_down && code == g_sc_key) {
            int fired = g_sc_fired;
            unsigned k = g_sc_key;
            g_sc_down = 0;
            g_sc_fired = 0;
            if (!fired && !g_view_open)
                g_sc_reinject_key = k;
            a7r3_dsb();
            return 1;
        }
    }

    if (!g_view_open)
        return 0;

    /* Sidebar open: swallow nav keys and drive WB panel live */
    if (code == A7R3_KEY_MENU || code == A7R3_KEY_C4) {
        if (down) {
            if (g_opened_by_takeover)
                g_takeover_suppress = 1;
            g_view_close_req = 1;
        }
        return 1;
    }
    if (!down)
        return 0;

    if (code == A7R3_KEY_UP) {
        int f = g_view_focus - 1;
        if (f < 0) {
            g_view_page = g_view_page ? 0 : 1;
            f = (g_view_page ? WB_PANEL_P2_ROWS : WB_PANEL_P1_ROWS) - 1;
        }
        g_view_focus = f;
        g_view_dirty = 1;
        return 1;
    }
    if (code == A7R3_KEY_DOWN) {
        int n = g_view_page ? WB_PANEL_P2_ROWS : WB_PANEL_P1_ROWS;
        int f = g_view_focus + 1;
        if (f >= n) {
            g_view_page = g_view_page ? 0 : 1;
            f = 0;
        }
        g_view_focus = f;
        g_view_dirty = 1;
        return 1;
    }
    if (code == A7R3_KEY_LEFT || code == A7R3_KEY_WHEEL_LEFT ||
        code == A7R3_KEY_KURU_LEFT || code == A7R3_KEY_KURU2_LEFT) {
        g_view_step_row = g_view_focus;
        g_view_step_req = -1;
        return 1;
    }
    if (code == A7R3_KEY_RIGHT || code == A7R3_KEY_WHEEL_RIGHT ||
        code == A7R3_KEY_KURU_RIGHT || code == A7R3_KEY_KURU2_RIGHT) {
        g_view_step_row = g_view_focus;
        g_view_step_req = 1;
        return 1;
    }
    if (code == A7R3_KEY_ENTER) {
        g_view_act_req = g_view_focus + 1;
        return 1;
    }
    return 0;
}

/* Minimal freestanding text format helpers (no stdio/libc) */
static unsigned fmt_str(char *dst, unsigned cap, unsigned pos, const char *s)
{
    while (*s && pos + 1u < cap)
        dst[pos++] = *s++;
    return pos;
}

static unsigned fmt_u32(char *dst, unsigned cap, unsigned pos, unsigned v)
{
    char tmp[12];
    unsigned n = 0u;
    if (v == 0u) {
        if (pos + 1u < cap)
            dst[pos++] = '0';
        return pos;
    }
    while (v && n < sizeof(tmp)) {
        unsigned q = wb_udiv(v, 10u);
        tmp[n++] = (char)('0' + (v - q * 10u));
        v = q;
    }
    while (n && pos + 1u < cap)
        dst[pos++] = tmp[--n];
    return pos;
}

static unsigned fmt_i32(char *dst, unsigned cap, unsigned pos, int v)
{
    if (v < 0) {
        if (pos + 1u < cap)
            dst[pos++] = '-';
        return fmt_u32(dst, cap, pos, (unsigned)(-v));
    }
    return fmt_u32(dst, cap, pos, (unsigned)v);
}

static unsigned fmt_slot_path(char *dst, unsigned cap, int slot_idx)
{
    unsigned p = 0u;
    unsigned s = (slot_idx < 0) ? 0u : (unsigned)slot_idx;
    if (s > 9999u) s = 9999u;
    p = fmt_str(dst, cap, p, WB_DIR_SD "\\WB_");
    if (p + 8u < cap) {
        unsigned d1000 = wb_udiv(s, 1000u);
        unsigned r1000 = s - d1000 * 1000u;
        unsigned d100  = wb_udiv(r1000, 100u);
        unsigned r100  = r1000 - d100 * 100u;
        unsigned d10   = wb_udiv(r100, 10u);
        unsigned d1    = r100 - d10 * 10u;
        dst[p++] = (char)('0' + d1000);
        dst[p++] = (char)('0' + d100);
        dst[p++] = (char)('0' + d10);
        dst[p++] = (char)('0' + d1);
    }
    p = fmt_str(dst, cap, p, ".WBP");
    dst[p] = '\0';
    return p;
}

static int parse_kv_int(const char *buf, unsigned len, const char *key, int *out_val)
{
    unsigned klen = 0u, i = 0u;
    while (key[klen]) klen++;

    while (i < len) {
        unsigned start = i;
        while (i < len && buf[i] != '\n' && buf[i] != '\r')
            i++;
        if (i - start > klen && buf[start + klen] == '=' &&
            a7r3_bytes_eq(buf + start, key, klen)) {
            unsigned j = start + klen + 1u;
            int neg = 0, val = 0, any = 0;
            if (j < i && buf[j] == '-') {
                neg = 1;
                j++;
            }
            while (j < i && buf[j] >= '0' && buf[j] <= '9') {
                val = val * 10 + (int)(buf[j] - '0');
                any = 1;
                j++;
            }
            if (any) {
                *out_val = neg ? -val : val;
                return 1;
            }
        }
        while (i < len && (buf[i] == '\n' || buf[i] == '\r'))
            i++;
    }
    return 0;
}

static void wb_write_status_file(void)
{
    char out[256];
    unsigned p = 0u;
    int fd;

    p = fmt_str(out, sizeof(out), p, "ready=");
    p = fmt_i32(out, sizeof(out), p, g_ready);
    p = fmt_str(out, sizeof(out), p, " hooks=");
    p = fmt_i32(out, sizeof(out), p, (int)g_last_st.hooks_state);
    p = fmt_str(out, sizeof(out), p, " mode=");
    p = fmt_i32(out, sizeof(out), p, g_mode);
    p = fmt_str(out, sizeof(out), p, " lockm=");
    p = fmt_i32(out, sizeof(out), p, g_lock_mode);
    p = fmt_str(out, sizeof(out), p, " lck=");
    p = fmt_i32(out, sizeof(out), p, want_lock_active());
    p = fmt_str(out, sizeof(out), p, " k=");
    p = fmt_i32(out, sizeof(out), p, g_kelvin);
    p = fmt_str(out, sizeof(out), p, " tint=");
    p = fmt_i32(out, sizeof(out), p, g_tint);
    p = fmt_str(out, sizeof(out), p, " obs=");
    p = fmt_u32(out, sizeof(out), p, g_last_st.obs_r);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_u32(out, sizeof(out), p, g_last_st.obs_b);
    p = fmt_str(out, sizeof(out), p, " strb=");
    p = fmt_u32(out, sizeof(out), p, g_last_st.obs_strb_r);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_u32(out, sizeof(out), p, g_last_st.obs_strb_b);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_u32(out, sizeof(out), p, g_last_st.obs_strb_amb);
    p = fmt_str(out, sizeof(out), p, " hits=");
    p = fmt_u32(out, sizeof(out), p, g_last_st.aim_hits);
    p = fmt_str(out, sizeof(out), p, "/");
    p = fmt_u32(out, sizeof(out), p, g_last_st.strb_hits);
    p = fmt_str(out, sizeof(out), p, " lpf=");
    p = fmt_i32(out, sizeof(out), p, g_damping);
    p = fmt_str(out, sizeof(out), p, " wp=");
    p = fmt_i32(out, sizeof(out), p, g_wp_assist);
    p = fmt_str(out, sizeof(out), p, "/");
    p = fmt_u32(out, sizeof(out), p, g_wp_cnt);
    p = fmt_str(out, sizeof(out), p, " z=");
    p = fmt_i32(out, sizeof(out), p, g_zone_warm);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_i32(out, sizeof(out), p, g_zone_mid_gm);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_i32(out, sizeof(out), p, g_zone_cool);
    p = fmt_str(out, sizeof(out), p, " clm=");
    p = fmt_i32(out, sizeof(out), p, g_awb_clamp);
    p = fmt_str(out, sizeof(out), p, " eff=");
    p = fmt_u32(out, sizeof(out), p, g_eff_r_q10);
    p = fmt_str(out, sizeof(out), p, ",");
    p = fmt_u32(out, sizeof(out), p, g_eff_b_q10);
    p = fmt_str(out, sizeof(out), p, "\n");

    fd = a7r3_open(WB_STAT_PATH, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
    if (fd >= 0) {
        (void)a7r3_write(fd, out, p);
        (void)a7r3_close(fd);
    }
}

/* Optional lightweight command file /tmp_bt/wb_cmd (key=value lines), deleted after read. */
static void wb_poll_cmd_file(void)
{
    char buf[256];
    long n;
    int fd, v = 0, v2 = 0, v3 = 0, v4 = 0;

    if (!a7r3_file_exists(WB_CMD_PATH))
        return;
    fd = a7r3_open(WB_CMD_PATH, A7R3_O_RDONLY, 0);
    if (fd < 0)
        return;
    n = a7r3_read(fd, buf, sizeof(buf) - 1u);
    (void)a7r3_close(fd);
    a7r3_unlink(WB_CMD_PATH);
    if (n <= 0)
        return;
    buf[n] = '\0';

    if (parse_kv_int(buf, (unsigned)n, "mode", &v))
        a7r3_wb_ext_set_mode(v);
    if (parse_kv_int(buf, (unsigned)n, "lock_mode", &v))
        a7r3_wb_ext_set_lock_mode(v);
    if (parse_kv_int(buf, (unsigned)n, "manual_lock", &v))
        a7r3_wb_ext_set_manual_lock(v);
    if (parse_kv_int(buf, (unsigned)n, "damping", &v))
        a7r3_wb_ext_set_damping(v);
    if (parse_kv_int(buf, (unsigned)n, "kelvin", &v)) {
        int t = g_tint;
        int dur = 0;
        (void)parse_kv_int(buf, (unsigned)n, "tint", &t);
        if (parse_kv_int(buf, (unsigned)n, "ramp_ms", &dur) && dur > 0)
            a7r3_wb_ext_ramp_kelvin(v, t, (unsigned)dur);
        else
            a7r3_wb_ext_set_kelvin(v, t);
    }
    if (parse_kv_int(buf, (unsigned)n, "raw_r", &v) &&
        parse_kv_int(buf, (unsigned)n, "raw_b", &v2))
        a7r3_wb_ext_set_raw_gains((uint16_t)v, (uint16_t)v2);
    if (parse_kv_int(buf, (unsigned)n, "bias_r", &v) &&
        parse_kv_int(buf, (unsigned)n, "bias_b", &v2))
        a7r3_wb_ext_set_bias_q10((uint16_t)v, (uint16_t)v2);
    if (parse_kv_int(buf, (unsigned)n, "strb_r", &v) &&
        parse_kv_int(buf, (unsigned)n, "strb_b", &v2)) {
        (void)parse_kv_int(buf, (unsigned)n, "strb_amb", &v3);
        a7r3_wb_ext_set_flash_bias(v, v2, v3);
    }
    if (parse_kv_int(buf, (unsigned)n, "box_x", &v) &&
        parse_kv_int(buf, (unsigned)n, "box_y", &v2) &&
        parse_kv_int(buf, (unsigned)n, "box_w", &v3) &&
        parse_kv_int(buf, (unsigned)n, "box_h", &v4))
        a7r3_wb_ext_set_box((uint16_t)v, (uint16_t)v2, (uint16_t)v3, (uint16_t)v4);
    if (parse_kv_int(buf, (unsigned)n, "sample_slot", &v))
        (void)a7r3_wb_ext_sample_box_apply(v);
    if (parse_kv_int(buf, (unsigned)n, "overlay", &v))
        a7r3_wb_ext_set_box_overlay(v);
    if (parse_kv_int(buf, (unsigned)n, "wp", &v)) {
        if (v < 0) v = 0; if (v > 2) v = 2;
        g_wp_assist = v;
        if (v > 0 && g_mode == A7R3_WB_EXT_OFF) g_mode = A7R3_WB_EXT_MONITOR;
        g_view_dirty = 1; g_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "zwarm", &v)) {
        if (v < -20) v = -20; if (v > 20) v = 20;
        g_zone_warm = v;
        if (v != 0 && g_mode == A7R3_WB_EXT_OFF) g_mode = A7R3_WB_EXT_MONITOR;
        g_view_dirty = 1; g_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "zmid", &v)) {
        if (v < -10) v = -10; if (v > 10) v = 10;
        g_zone_mid_gm = v;
        if (v != 0 && g_mode == A7R3_WB_EXT_OFF) g_mode = A7R3_WB_EXT_MONITOR;
        g_view_dirty = 1; g_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "zcool", &v)) {
        if (v < -20) v = -20; if (v > 20) v = 20;
        g_zone_cool = v;
        if (v != 0 && g_mode == A7R3_WB_EXT_OFF) g_mode = A7R3_WB_EXT_MONITOR;
        g_view_dirty = 1; g_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "clamp", &v)) {
        if (v < 0) v = 0; if (v > 2) v = 2;
        g_awb_clamp = v;
        if (v > 0 && g_mode == A7R3_WB_EXT_OFF) g_mode = A7R3_WB_EXT_MONITOR;
        g_view_dirty = 1; g_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "page", &v)) {
        g_view_page = v ? 1 : 0;
        g_view_focus = 0;
        g_view_dirty = 1;
    }
    if (parse_kv_int(buf, (unsigned)n, "panel", &v)) {
        if (v) {
            g_view_open = 1;
            g_view_dirty = 1;
        } else {
            a7r3_wb_ext_close_view();
        }
    }
    if (parse_kv_int(buf, (unsigned)n, "save_slot", &v))
        (void)a7r3_wb_ext_save_preset(v);
    if (parse_kv_int(buf, (unsigned)n, "load_slot", &v))
        (void)a7r3_wb_ext_load_preset(v);
    if (parse_kv_int(buf, (unsigned)n, "cap_ref", &v) && v)
        a7r3_wb_ext_capture_ref_gain();

    g_dirty = 1;
    (void)wb_push_kmod();
    (void)wb_query_kmod();
    wb_write_status_file();
}

static void wb_ovl_sync_screen_from_box(void)
{
    int sx = (int)g_box.x;
    int sy = (int)g_box.y + LV_Y_SCREEN_OFF - WB_OVL_BOX_Y;
    if (sx < 0) sx = 0;
    if (sx > (int)A7R3_FB_W - WB_OVL_W) sx = (int)A7R3_FB_W - WB_OVL_W;
    if (sy < 0) sy = 0;
    if (sy > (int)A7R3_FB_H - WB_OVL_H) sy = (int)A7R3_FB_H - WB_OVL_H;
    g_ovl_sx = sx;
    g_ovl_sy = sy;
}

static void wb_ovl_sync_box_from_screen(int sx, int sy)
{
    int bx, by;
    if (sx < 0) sx = 0;
    if (sx > (int)A7R3_FB_W - WB_OVL_W) sx = (int)A7R3_FB_W - WB_OVL_W;
    if (sy < 0) sy = 0;
    if (sy > (int)A7R3_FB_H - WB_OVL_H) sy = (int)A7R3_FB_H - WB_OVL_H;
    g_ovl_sx = sx;
    g_ovl_sy = sy;
    bx = sx & ~1;
    by = sy + WB_OVL_BOX_Y - LV_Y_SCREEN_OFF;
    if (by < 0) by = 0;
    if (by > (int)LV_H - WB_OVL_BOX_SZ) by = (int)LV_H - WB_OVL_BOX_SZ;
    g_box.x = (uint16_t)bx;
    g_box.y = (uint16_t)by;
    g_box.w = (uint16_t)WB_OVL_BOX_SZ;
    g_box.h = (uint16_t)WB_OVL_BOX_SZ;
}

static int wb_ovl_can_show(void)
{
    if (!g_ovl_on)
        return 0;
    if (!a7r3_pb_focus_is_liveview())
        return 0;
    if (a7r3_radial_menu_is_open() || a7r3_radial_menu_is_cfg_open() ||
        a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() || a7r3_menu_touch_wb_open() ||
        a7r3_menu_touch_fn_belt_open() ||
        a7r3_lut_view_is_open() || a7r3_display_cal_is_view_open() ||
        a7r3_dexp_browser_is_open())
        return 0;
    return 1;
}

static void wb_ovl_hide_now(void)
{
    if (g_ovl_shown) {
        a7r3_fb_wb_box_hide();
        a7r3_fb_overlay_pump();
        g_ovl_shown = 0;
    }
    g_tp_grab = 0;
    g_tp_dragging = 0;
    g_tp_hold_fired = 0;
}

static int wb_touch_cb(int x, int y, int phase, unsigned ms)
{
    int sx, sy, dx, dy;

    /* 1. Movable floating WB sampling box (higher priority than sidebar & touch-AF).
     * Verified live on ILCE-7RM3: touch-move events arrive with phase==1 (w[2]==1),
     * not phase==2! Treat both phase 1 and 2 as continuous move once g_tp_grab==1. */
    if (wb_ovl_can_show()) {
        sx = g_ovl_sx;
        sy = g_ovl_sy;
        if (!g_tp_grab) {
            if ((phase == 1 || phase == 2) &&
                x >= sx - WB_OVL_PAD && x < sx + WB_OVL_W + WB_OVL_PAD &&
                y >= sy - WB_OVL_PAD && y < sy + WB_OVL_H + WB_OVL_PAD) {
                g_tp_grab = 1;
                g_tp_dragging = 0;
                g_tp_hold_fired = 0;
                g_tp_down_x = x;
                g_tp_down_y = y;
                g_tp_grab_ox = x - sx;
                g_tp_grab_oy = y - sy;
                g_tp_down_ms = ms;
                g_ovl_dirty = 1;
                a7r3_dsb();
                return 1;
            }
        } else {
            if (phase == 1 || phase == 2) {
                dx = x - g_tp_down_x;
                dy = y - g_tp_down_y;
                if (dx < 0) dx = -dx;
                if (dy < 0) dy = -dy;
                if (!g_tp_dragging && (dx > WB_DRAG_THRESH || dy > WB_DRAG_THRESH)) {
                    g_tp_dragging = 1;
                    g_tp_hold_fired = 1; /* lock out long-press sample for entire drag */
                    a7r3_log_hex("SDK_WB_DRAG=", ((unsigned long)(x & 0xfff) << 12) | (unsigned long)(y & 0xfff));
                }
                if (g_tp_dragging) {
                    wb_ovl_sync_box_from_screen(x - g_tp_grab_ox, y - g_tp_grab_oy);
                    g_ovl_dirty = 1;
                    a7r3_dsb();
                }
                return 1;
            }
            g_tp_grab = 0;
            g_tp_dragging = 0;
            g_tp_hold_fired = 0;
            g_ovl_dirty = 1;
            a7r3_dsb();
            return 1;
        }
    } else if (g_tp_grab && phase == 0) {
        g_tp_grab = 0;
        g_tp_dragging = 0;
        g_tp_hold_fired = 0;
    }

    /* 2. Full AWB enhancement sidebar panel touch control */
    if (g_view_open &&
        x >= WB_PANEL_X && x < WB_PANEL_X + WB_PANEL_W &&
        y >= WB_PANEL_Y && y < WB_PANEL_Y + WB_PANEL_H) {
        if (phase == 1) {
            int ry = y - (WB_PANEL_Y + WB_PANEL_ROW_Y0);
            int max_r = g_view_page ? WB_PANEL_P2_ROWS : WB_PANEL_P1_ROWS;
            if (ry < 0) {
                if (x >= WB_PANEL_X + WB_PANEL_W - 52) {
                    g_view_page = g_view_page ? 0 : 1;
                    g_view_focus = 0;
                    g_view_dirty = 1;
                } else {
                    g_view_close_req = 1;
                }
            } else {
        int row = wb_sdiv(ry, WB_PANEL_PITCH);
        if (row >= 0 && row < max_r) {
            int is_act = (!g_view_page && row == WBR_BOX) ||
                         (g_view_page && row == WBR2_SAMPLE);
            g_view_focus = row;
            if (is_act) {
                g_view_act_req = row + 1;
            } else {
                g_view_step_row = row;
                g_view_step_req = (x >= WB_PANEL_X + (WB_PANEL_W / 2)) ? 1 : -1;
            }
            g_view_dirty = 1;
        }
            }
        }
        return 1;
    }

    /* 3. Tap compact always-on WB HUD badge -> open full sidebar */
    if (phase == 1 && g_hud_shown && !g_view_open &&
        x >= WB_HUD_X - 4 && x < WB_HUD_X + WB_HUD_W + 4 &&
        y >= WB_HUD_Y - 4 && y < WB_HUD_Y + WB_HUD_H + 4) {
        g_view_open = 1;
        g_opened_by_takeover = 0;
        g_view_dirty = 1;
        a7r3_log_hex("SDK_WB_OPEN=", 5UL);
        a7r3_dsb();
        return 1;
    }

    return 0;
}

static void wb_draw_glyph_box(int x, int y, const struct wb_glyph *g, uint16_t col)
{
    a7r3_draw_alpha4_s(g_wb_img, WB_OVL_W, WB_OVL_W, WB_OVL_H,
                       x, y, (int)g->w, (int)g->h, g->alpha4, col);
}

static void wb_ovl_render(unsigned now)
{
    int x, y, i, hold_pct = 0;
    int flash_active = (g_ovl_flash_until != 0u && (int)(g_ovl_flash_until - now) > 0);
    uint16_t frame_col = A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf); /* Sony amber */
    uint16_t hdr_bg    = A7R3_RGBA4444(0x1, 0x1, 0x1, 0xd);
    uint16_t txt_col   = A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf);
    uint16_t dim_col   = A7R3_RGBA4444(0x9, 0x9, 0x9, 0xb);
    int use_en = (a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    const struct wb_glyph  *hdr_g = &WB_G_BX_HOLD;
    enum a7r3_msg_id hdr_id = MSG_WB_BX_HOLD;

    for (i = 0; i < WB_OVL_W * WB_OVL_H; i++)
        g_wb_img[i] = 0u;

    if (flash_active) {
        frame_col = g_ovl_flash_ok ? A7R3_RGBA4444(0x3, 0xf, 0x6, 0xf)
                                   : A7R3_RGBA4444(0xf, 0x3, 0x3, 0xf);
        hdr_g = g_ovl_flash_ok ? &WB_G_BX_OK : &WB_G_BX_DARK;
        hdr_id = g_ovl_flash_ok ? MSG_WB_BX_OK
                                : ((g_ovl_flash_rc == -2) ? MSG_WB_BX_DARK : MSG_WB_BX_ERR);
    } else if (g_tp_dragging) {
        frame_col = A7R3_RGBA4444(0x3, 0xd, 0xf, 0xf);
        hdr_g = &WB_G_BX_MOVE;
        hdr_id = MSG_WB_BX_MOVE;
    } else if (g_tp_grab && !g_tp_hold_fired) {
        unsigned el = (unsigned)(now - g_tp_down_ms);
        if (el > WB_HOLD_START_MS) {
            hold_pct = (int)wb_udiv((el - WB_HOLD_START_MS) * 100u,
                                    WB_HOLD_FIRE_MS - WB_HOLD_START_MS);
            if (hold_pct > 100) hold_pct = 100;
            frame_col = A7R3_RGBA4444(0xf, 0x7, 0x1, 0xf);
        }
        hdr_g = &WB_G_BX_HOLD;
        hdr_id = MSG_WB_BX_HOLD;
    }

    /* Header pill (rounded corners) */
    for (y = 0; y < WB_OVL_HDR_H; y++) {
        for (x = 0; x < WB_OVL_W; x++) {
            if ((y == 0 || y == WB_OVL_HDR_H - 1) && (x < 2 || x >= WB_OVL_W - 2))
                continue;
            g_wb_img[y * WB_OVL_W + x] = hdr_bg;
        }
    }
    for (x = 2; x < WB_OVL_W - 2; x++)
        g_wb_img[0 * WB_OVL_W + x] = frame_col;

    if (hold_pct > 0) {
        int bar_w = wb_sdiv((WB_OVL_W - 4) * hold_pct, 100);
        for (x = 2; x < 2 + bar_w && x < WB_OVL_W - 2; x++) {
            g_wb_img[(WB_OVL_HDR_H - 3) * WB_OVL_W + x] = frame_col;
            g_wb_img[(WB_OVL_HDR_H - 2) * WB_OVL_W + x] = frame_col;
        }
    } else {
        for (x = 2; x < WB_OVL_W - 2; x++)
            g_wb_img[(WB_OVL_HDR_H - 1) * WB_OVL_W + x] = dim_col;
    }

    if (use_en)
        a7r3_l4_draw_centered_s(g_wb_img, WB_OVL_W, WB_OVL_W, WB_OVL_H,
                                WB_OVL_W / 2, WB_OVL_HDR_H / 2,
                                &g_a7r3_l4_ui_11s, a7r3_tr(hdr_id), txt_col);
    else
        wb_draw_glyph_box((WB_OVL_W - (int)hdr_g->w) / 2,
                          (WB_OVL_HDR_H - (int)hdr_g->h) / 2, hdr_g, txt_col);

    /* Transparent 128x128 sampling reticle: 1px thin border + 2px corner brackets + center + */
    for (i = 0; i < WB_OVL_BOX_SZ; i++) {
        int is_edge = (i < 18 || i >= WB_OVL_BOX_SZ - 18);
        uint16_t c = is_edge ? frame_col : dim_col;
        int top = WB_OVL_BOX_Y;
        int bot = WB_OVL_BOX_Y + WB_OVL_BOX_SZ - 1;
        g_wb_img[top * WB_OVL_W + i] = c;
        g_wb_img[bot * WB_OVL_W + i] = c;
        g_wb_img[(WB_OVL_BOX_Y + i) * WB_OVL_W + 0] = c;
        g_wb_img[(WB_OVL_BOX_Y + i) * WB_OVL_W + (WB_OVL_BOX_SZ - 1)] = c;
        if (is_edge) {
            g_wb_img[(top + 1) * WB_OVL_W + i] = frame_col;
            g_wb_img[(bot - 1) * WB_OVL_W + i] = frame_col;
            g_wb_img[(WB_OVL_BOX_Y + i) * WB_OVL_W + 1] = frame_col;
            g_wb_img[(WB_OVL_BOX_Y + i) * WB_OVL_W + (WB_OVL_BOX_SZ - 2)] = frame_col;
        }
    }

    {
        int cx = WB_OVL_BOX_SZ / 2;
        int cy = WB_OVL_BOX_Y + WB_OVL_BOX_SZ / 2;
        for (i = -7; i <= 7; i++) {
            g_wb_img[cy * WB_OVL_W + (cx + i)] = frame_col;
            g_wb_img[(cy + i) * WB_OVL_W + cx] = frame_col;
        }
    }
}

static const struct wb_glyph *wb_asc_find(char ch)
{
    unsigned i;
    for (i = 0u; g_wb_asc_chars[i]; i++) {
        if (g_wb_asc_chars[i] == ch)
            return &g_wb_asc_glyphs[i];
    }
    return NULL;
}

static int wb_asc_width(const char *s)
{
    int w = 0;
    while (*s) {
        if (*s == ' ') {
            w += 4;
        } else {
            const struct wb_glyph *g = wb_asc_find(*s);
            w += g ? ((int)g->w + 1) : 4;
        }
        s++;
    }
    return (w > 0) ? (w - 1) : 0;
}

static void wb_draw_glyph_p(int x, int y, const struct wb_glyph *g, uint16_t col)
{
    a7r3_draw_alpha4_s(g_panel_img, WB_PANEL_W, WB_PANEL_W, WB_PANEL_H,
                       x, y, (int)g->w, (int)g->h, g->alpha4, col);
}

static void wb_draw_asc_p(int x, int y_mid, const char *s, uint16_t col)
{
    while (*s) {
        if (*s == ' ') {
            x += 4;
        } else {
            const struct wb_glyph *g = wb_asc_find(*s);
            if (g) {
                wb_draw_glyph_p(x, y_mid - (int)g->h / 2, g, col);
                x += (int)g->w + 1;
            } else {
                x += 4;
            }
        }
        s++;
    }
}

static void wb_panel_row_step(int row, int dir)
{
    int i, cur, best, bd;
    if (g_view_page) {
        switch (row) {
        case WBR2_WP:
            a7r3_wb_ext_set_wp_assist(g_wp_assist + dir);
            break;
        case WBR2_WARM:
            a7r3_wb_ext_set_zone_warm(g_zone_warm + dir * 5);
            break;
        case WBR2_MID_GM:
            a7r3_wb_ext_set_zone_mid_gm(g_zone_mid_gm + dir * 2);
            break;
        case WBR2_COOL:
            a7r3_wb_ext_set_zone_cool(g_zone_cool + dir * 5);
            break;
        case WBR2_CLAMP:
            a7r3_wb_ext_set_awb_clamp(g_awb_clamp + dir);
            break;
        case WBR2_SAMPLE:
            g_tp_sample_req = 1;
            break;
        default:
            break;
        }
        g_view_dirty = 1;
        return;
    }

    switch (row) {
    case WBR_MODE: {
        int m = g_mode + dir;
        if (m < 0) m = A7R3_WB_EXT_BIAS_ONLY;
        if (m > A7R3_WB_EXT_BIAS_ONLY) m = 0;
        a7r3_wb_ext_set_mode(m);
        break;
    }
    case WBR_KELVIN:
        cur = g_kelvin; best = 5; bd = 100000;
        for (i = 0; i < WB_K_CNT; i++) {
            int d = cur > k_wb_kelvins[i] ? (cur - k_wb_kelvins[i]) : (k_wb_kelvins[i] - cur);
            if (d < bd) { bd = d; best = i; }
        }
        best += dir;
        if (best < 0) best = 0;
        if (best >= WB_K_CNT) best = WB_K_CNT - 1;
        a7r3_wb_ext_set_kelvin(k_wb_kelvins[best], g_tint);
        break;
    case WBR_TINT: {
        int t = g_tint + dir * 2;
        if (t < -10) t = -10;
        if (t > 10)  t = 10;
        a7r3_wb_ext_set_kelvin(g_kelvin, t);
        break;
    }
    case WBR_LOCK: {
        int lm = g_lock_mode + dir;
        if (lm < 0) lm = A7R3_WBL_COUNT - 1;
        if (lm >= A7R3_WBL_COUNT) lm = 0;
        a7r3_wb_ext_set_lock_mode(lm);
        break;
    }
    case WBR_DAMP: {
        int dm = g_damping + dir;
        if (dm < 0) dm = A7R3_WB_DAMP_COUNT - 1;
        if (dm >= A7R3_WB_DAMP_COUNT) dm = 0;
        a7r3_wb_ext_set_damping(dm);
        break;
    }
    case WBR_BOX:
        a7r3_wb_ext_set_box_overlay(!g_ovl_on);
        break;
    default:
        break;
    }
    g_view_dirty = 1;
}

static void wb_panel_row_act(int row)
{
    if (g_view_page) {
        if (row == WBR2_SAMPLE)
            g_tp_sample_req = 1;
        else
            wb_panel_row_step(row, 1);
        g_view_dirty = 1;
        return;
    }
    if (row == WBR_BOX)
        a7r3_wb_ext_set_box_overlay(!g_ovl_on);
    else
        wb_panel_row_step(row, 1);
    g_view_dirty = 1;
}

static void wb_panel_render(void)
{
    static const struct wb_glyph *const k_lbl_p1[6] = {
        &WB_G_MODE, &WB_G_KELVIN, &WB_G_TINT, &WB_G_LOCK, &WB_G_DAMP, &WB_G_BOX
    };
    static const struct wb_glyph *const k_lbl_p2[6] = {
        &WB_G_WP, &WB_G_WARM, &WB_G_MIDGM, &WB_G_COOL, &WB_G_CLAMP, &WB_G_SAMPLE
    };
    static const struct wb_glyph *const k_val_mode[5] = {
        &WB_G_M_OFF, &WB_G_M_MON, &WB_G_M_KLVN, &WB_G_M_RAW, &WB_G_M_BIAS
    };
    static const struct wb_glyph *const k_val_lock[5] = {
        &WB_G_L_OFF, &WB_G_L_S1, &WB_G_L_S2, &WB_G_L_REC, &WB_G_L_ON
    };
    static const struct wb_glyph *const k_val_damp[5] = {
        &WB_G_D_STK, &WB_G_D_FST, &WB_G_D_SLW, &WB_G_D_VSL, &WB_G_D_FRZ
    };
    static const enum a7r3_msg_id k_lbl_p1_id[6] = {
        MSG_WB_MODE, MSG_WB_KELVIN, MSG_WB_TINT, MSG_WB_LOCK, MSG_WB_DAMP, MSG_WB_BOX
    };
    static const enum a7r3_msg_id k_lbl_p2_id[6] = {
        MSG_WB_WP, MSG_WB_WARM, MSG_WB_MID_GM, MSG_WB_COOL, MSG_WB_CLAMP, MSG_WB_SAMPLE
    };
    static const enum a7r3_msg_id k_val_mode_id[5] = {
        MSG_WB_M_OFF, MSG_WB_M_MON, MSG_WB_M_KLVN, MSG_WB_M_RAW, MSG_WB_M_BIAS
    };
    static const enum a7r3_msg_id k_val_lock_id[5] = {
        MSG_WB_L_OFF, MSG_WB_L_S1, MSG_WB_L_S2, MSG_WB_L_REC, MSG_WB_L_ON
    };
    static const enum a7r3_msg_id k_val_damp_id[5] = {
        MSG_WB_D_STK, MSG_WB_D_FST, MSG_WB_D_SLW, MSG_WB_D_VSL, MSG_WB_D_FRZ
    };
    const int W = WB_PANEL_W, H = WB_PANEL_H;
    const uint16_t c_bg     = A7R3_RGBA4444(1, 1, 2, 0xf);
    const uint16_t c_hdr    = A7R3_RGBA4444(2, 2, 3, 0xf);
    const uint16_t c_row    = A7R3_RGBA4444(2, 2, 3, 0xf);
    const uint16_t c_sel    = A7R3_RGBA4444(3, 3, 4, 0xf);
    const uint16_t c_border = A7R3_RGBA4444(4, 4, 5, 0xf);
    const uint16_t c_accent = A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf);
    const uint16_t c_ok     = A7R3_RGBA4444(0x3, 0xf, 0x6, 0xf);
    const uint16_t c_txt    = A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf);
    const uint16_t c_dim    = A7R3_RGBA4444(9, 9, 0xa, 0xf);
    int use_en = (a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    const struct wb_glyph  *pg = g_view_page ? &WB_G_P2 : &WB_G_P1;
    int r;

    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 0, 0, W, H, c_bg);
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 0, 0, W, WB_PANEL_HDR_H, c_hdr);
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 0, 0, W, 1, c_border);
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 0, H - 1, W, 1, c_border);
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, W - 1, 0, 1, H, c_border);
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 0, WB_PANEL_HDR_H, W, 1, c_border);

    if (use_en)
        a7r3_l4_draw_s(g_panel_img, W, W, H, 12,
                       (WB_PANEL_HDR_H + (int)g_a7r3_l4_title_15b.cap_height) / 2,
                       &g_a7r3_l4_title_15b, a7r3_tr(MSG_WB_TITLE), c_txt);
    else
        wb_draw_glyph_p(12, (WB_PANEL_HDR_H - (int)WB_G_TITLE.h) / 2, &WB_G_TITLE, c_txt);
    /* Page toggle pill at header right */
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, W - 44, 7, 36, 20, A7R3_RGBA4444(3, 3, 4, 0xf));
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, W - 44, 26, 36, 1, c_accent);
    wb_draw_glyph_p(W - 44 + (36 - (int)pg->w) / 2, 7 + (20 - (int)pg->h) / 2, pg, c_accent);

    /* Status dot next to title */
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, W - 58, 13, 8, 8,
                          (g_ready && g_last_st.hooks_state == 1u && g_last_st.aim_hits > 0u) ? c_ok : c_accent);

    for (r = 0; r < 6; r++) {
        int ry = WB_PANEL_ROW_Y0 + r * WB_PANEL_PITCH;
        int ymid = ry + WB_PANEL_ROW_H / 2;
        int sel = (r == g_view_focus);
        const struct wb_glyph *lg = g_view_page ? k_lbl_p2[r] : k_lbl_p1[r];
        enum a7r3_msg_id lid = g_view_page ? k_lbl_p2_id[r] : k_lbl_p1_id[r];
        const struct wb_glyph  *vg = NULL;
        int has_vid = 0;
        enum a7r3_msg_id vid = MSG_WB_OFF;
        char val[16];
        unsigned p = 0u;
        int hi_ok = 0;

        a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 8, ry, W - 16, WB_PANEL_ROW_H, sel ? c_sel : c_row);
        if (sel)
            a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 8, ry, 3, WB_PANEL_ROW_H, c_accent);

        if (use_en) {
            int row_cy = ymid - ((!g_view_page && (r == WBR_KELVIN || r == WBR_TINT)) ? 4 : 0);
            a7r3_l4_draw_s(g_panel_img, W, W, H, 18,
                           row_cy + (int)g_a7r3_l4_body_13r.cap_height / 2,
                           &g_a7r3_l4_body_13r, a7r3_tr(lid), sel ? c_txt : c_dim);
        } else {
            wb_draw_glyph_p(18, ymid - (int)lg->h / 2 - ((!g_view_page && (r == WBR_KELVIN || r == WBR_TINT)) ? 4 : 0),
                            lg, sel ? c_txt : c_dim);
        }

        val[0] = '\0';
        if (!g_view_page) {
            switch (r) {
            case WBR_MODE: {
                int idx = (g_mode >= 0 && g_mode < 5) ? g_mode : 0;
                vg = k_val_mode[idx]; vid = k_val_mode_id[idx]; has_vid = 1; hi_ok = (g_mode != 0); break;
            }
            case WBR_KELVIN: p = fmt_i32(val, sizeof(val), p, g_kelvin); p = fmt_str(val, sizeof(val), p, "K"); break;
            case WBR_TINT:   if (g_tint > 0) p = fmt_str(val, sizeof(val), p, "+"); p = fmt_i32(val, sizeof(val), p, g_tint); break;
            case WBR_LOCK: {
                int idx = (g_lock_mode >= 0 && g_lock_mode < 5) ? g_lock_mode : 0;
                vg = k_val_lock[idx]; vid = k_val_lock_id[idx]; has_vid = 1; hi_ok = (g_lock_mode != 0); break;
            }
            case WBR_DAMP: {
                int idx = (g_damping >= 0 && g_damping < 5) ? g_damping : 0;
                vg = k_val_damp[idx]; vid = k_val_damp_id[idx]; has_vid = 1; hi_ok = (g_damping != 0); break;
            }
            case WBR_BOX:    vg = g_ovl_on ? &WB_G_ON : &WB_G_OFF; vid = g_ovl_on ? MSG_WB_ON : MSG_WB_OFF; has_vid = 1; hi_ok = g_ovl_on; break;
            default: break;
            }
        } else {
            switch (r) {
            case WBR2_WP:
                if (g_wp_assist == 0) { vg = &WB_G_OFF; vid = MSG_WB_OFF; has_vid = 1; }
                else { p = fmt_str(val, sizeof(val), p, g_wp_assist == 2 ? "40%" : "20%"); hi_ok = 1; }
                break;
            case WBR2_WARM:   if (g_zone_warm > 0) p = fmt_str(val, sizeof(val), p, "+"); p = fmt_i32(val, sizeof(val), p, g_zone_warm); p = fmt_str(val, sizeof(val), p, "%"); break;
            case WBR2_MID_GM: if (g_zone_mid_gm > 0) p = fmt_str(val, sizeof(val), p, "+"); p = fmt_i32(val, sizeof(val), p, g_zone_mid_gm); break;
            case WBR2_COOL:   if (g_zone_cool > 0) p = fmt_str(val, sizeof(val), p, "+"); p = fmt_i32(val, sizeof(val), p, g_zone_cool); p = fmt_str(val, sizeof(val), p, "%"); break;
            case WBR2_CLAMP:
                vg = (g_awb_clamp == 2) ? &WB_G_HIGH : ((g_awb_clamp == 1) ? &WB_G_MID : &WB_G_OFF);
                vid = (g_awb_clamp == 2) ? MSG_WB_HIGH : ((g_awb_clamp == 1) ? MSG_WB_MID : MSG_WB_OFF);
                has_vid = 1; hi_ok = (g_awb_clamp > 0); break;
            case WBR2_SAMPLE: vg = &WB_G_EXEC; vid = MSG_WB_EXEC; has_vid = 1; break;
            default: break;
            }
        }
        val[p] = '\0';

        {
            uint16_t vc = hi_ok ? c_ok : (sel ? c_accent : c_txt);
            int vy = ymid - ((!g_view_page && (r == WBR_KELVIN || r == WBR_TINT)) ? 4 : 0);
            if (use_en) {
                if (has_vid)
                    a7r3_l4_draw_right_s(g_panel_img, W, W, H, W - 16,
                                         vy + (int)g_a7r3_l4_body_13r.cap_height / 2,
                                         &g_a7r3_l4_body_13r, a7r3_tr(vid), vc);
                else
                    a7r3_l4_draw_right_s(g_panel_img, W, W, H, W - 16,
                                         vy + (int)g_a7r3_l4_num_13b.cap_height / 2,
                                         &g_a7r3_l4_num_13b, val, vc);
            } else if (vg) {
                wb_draw_glyph_p(W - 16 - (int)vg->w, vy - (int)vg->h / 2, vg, vc);
            } else {
                wb_draw_asc_p(W - 16 - wb_asc_width(val), vy, val, vc);
            }
        }

        if (!g_view_page && (r == WBR_KELVIN || r == WBR_TINT)) {
            int bx = 18, bw = W - 34, by = ry + WB_PANEL_ROW_H - 9, fill;
            a7r3_draw_fill_rect_s(g_panel_img, W, W, H, bx, by, bw, 3, A7R3_RGBA4444(4, 4, 5, 0xf));
            if (r == WBR_KELVIN) {
                fill = wb_sdiv((g_kelvin - A7R3_WB_KELVIN_MIN) * bw,
                               A7R3_WB_KELVIN_MAX - A7R3_WB_KELVIN_MIN);
                if (fill < 0) fill = 0; if (fill > bw) fill = bw;
                a7r3_draw_fill_rect_s(g_panel_img, W, W, H, bx, by, fill, 3, c_accent);
            } else {
                int mid = bx + bw / 2;
                int off = wb_sdiv(g_tint * (bw / 2), 10);
                if (off >= 0)
                    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, mid, by, off, 3, c_accent);
                else
                    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, mid + off, by, -off, 3, c_ok);
            }
        }
    }

    /* Footer line + human-readable estimated Kelvin & G/M + hint */
    a7r3_draw_fill_rect_s(g_panel_img, W, W, H, 10, H - 46, W - 20, 1, c_border);
    {
        int cur_r = (int)g_last_st.obs_r;
        int cur_b = (int)g_last_st.obs_b;
        int est_k = g_kelvin, est_t = g_tint;
        unsigned fp = 0u;
        char f1[32];
        if (g_mode == A7R3_WB_EXT_KELVIN) {
            est_k = g_kelvin;
            est_t = g_tint;
        } else if (cur_r > 100 && cur_b > 100) {
            if (g_mode == A7R3_WB_EXT_BIAS_ONLY) {
                cur_r = (cur_r * (int)g_eff_r_q10 + 512) >> 10;
                cur_b = (cur_b * (int)g_eff_b_q10 + 512) >> 10;
            }
            gains_to_est_kt(cur_r, cur_b, &est_k, &est_t);
        }
        fp = fmt_i32(f1, sizeof(f1), fp, est_k);
        fp = fmt_str(f1, sizeof(f1), fp, "K  ");
        if (est_t > 0) {
            fp = fmt_str(f1, sizeof(f1), fp, "M+");
            fp = fmt_i32(f1, sizeof(f1), fp, est_t);
        } else if (est_t < 0) {
            fp = fmt_str(f1, sizeof(f1), fp, "G");
            fp = fmt_i32(f1, sizeof(f1), fp, est_t);
        } else {
            fp = fmt_str(f1, sizeof(f1), fp, "G0");
        }
        f1[fp] = '\0';
        {
            int tw = (int)fp * 6;
            a7r3_draw_text_ascii_s(g_panel_img, W, W, H,
                                   (W - tw) / 2, H - 35, f1,
                                   (g_mode == A7R3_WB_EXT_BIAS_ONLY || g_mode == A7R3_WB_EXT_KELVIN) ? c_accent : c_dim,
                                   1);
        }
    }
    if (use_en)
        a7r3_l4_draw_centered_s(g_panel_img, W, W, H, W / 2,
                                (H - 17) + (int)WB_G_HINT.h / 2,
                                &g_a7r3_l4_ui_11s, a7r3_tr(MSG_WB_HINT), c_dim);
    else
        wb_draw_glyph_p((W - (int)WB_G_HINT.w) / 2, H - 17, &WB_G_HINT, c_dim);
}

static int wb_hud_can_show(void)
{
    if (!want_hooks_enabled())
        return 0;
    if (g_view_open)
        return 0;
    if (!a7r3_pb_focus_is_liveview())
        return 0;
    if (a7r3_radial_menu_is_open() || a7r3_radial_menu_is_cfg_open() ||
        a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() || a7r3_menu_touch_wb_open() ||
        a7r3_menu_touch_fn_belt_open() ||
        a7r3_lut_view_is_open() || a7r3_display_cal_is_view_open() ||
        a7r3_dexp_browser_is_open())
        return 0;
    return 1;
}

static void wb_hud_hide_now(void)
{
    if (g_hud_shown) {
        a7r3_fb_wb_hud_hide();
        a7r3_fb_overlay_pump();
        g_hud_shown = 0;
    }
}

static void wb_hud_render(void)
{
    const int W = WB_HUD_W, H = WB_HUD_H;
    const uint16_t c_bg     = A7R3_RGBA4444(1, 1, 2, 0xe);
    const uint16_t c_border = A7R3_RGBA4444(5, 5, 6, 0xf);
    const uint16_t c_accent = A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf);
    const uint16_t c_ok     = A7R3_RGBA4444(0x3, 0xf, 0x6, 0xf);
    const uint16_t c_cyan   = A7R3_RGBA4444(0x3, 0xd, 0xf, 0xf);
    const uint16_t c_txt    = A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf);
    const uint16_t c_dim    = A7R3_RGBA4444(0xa, 0xa, 0xb, 0xf);
    int lock_on = want_lock_active();
    uint16_t top_col = lock_on ? c_ok : ((g_wp_assist > 0) ? c_cyan : c_accent);
    int use_en = (a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    const struct wb_glyph  *mg;
    enum a7r3_msg_id mid = MSG_WB_M_MON;
    int est_k = g_kelvin, est_t = g_tint;
    char sbuf[16];
    unsigned p;
    int x, y;

    for (y = 0; y < H; y++) {
        for (x = 0; x < W; x++) {
            if ((y == 0 || y == H - 1) && (x < 2 || x >= W - 2))
                g_hud_img[y * W + x] = 0u;
            else
                g_hud_img[y * W + x] = c_bg;
        }
    }
    for (x = 2; x < W - 2; x++) {
        g_hud_img[0 * W + x] = top_col;
        g_hud_img[1 * W + x] = top_col;
        g_hud_img[(H - 1) * W + x] = c_border;
    }
    for (y = 2; y < H - 1; y++) {
        g_hud_img[y * W + 0] = c_border;
        g_hud_img[y * W + (W - 1)] = c_border;
    }

    /* Row 1: crisp Chinese mode glyph */
    switch (g_mode) {
    case A7R3_WB_EXT_KELVIN:    mg = &WB_G_M_KLVN; mid = MSG_WB_M_KLVN; break;
    case A7R3_WB_EXT_BIAS_ONLY: mg = &WB_G_M_BIAS; mid = MSG_WB_M_BIAS; break;
    case A7R3_WB_EXT_RAW_GAIN:  mg = &WB_G_M_RAW;  mid = MSG_WB_M_RAW;  break;
    case A7R3_WB_EXT_MONITOR:   mg = &WB_G_M_MON;  mid = MSG_WB_M_MON;  break;
    default:                    mg = lock_on ? &WB_G_L_ON : &WB_G_M_MON; mid = lock_on ? MSG_WB_L_ON : MSG_WB_M_MON; break;
    }
    if (use_en)
        a7r3_l4_draw_centered_s(g_hud_img, W, W, H, W / 2, 13,
                                &g_a7r3_l4_ui_11s, a7r3_tr(mid), top_col);
    else
        a7r3_draw_alpha4_s(g_hud_img, W, W, H,
                           (W - (int)mg->w) / 2, 13 - (int)mg->h / 2,
                           (int)mg->w, (int)mg->h, mg->alpha4, top_col);
    a7r3_draw_fill_rect_s(g_hud_img, W, W, H, 6, 24, W - 12, 1, c_border);

    /* Estimate displayed Kelvin & G/M */
    if (g_mode == A7R3_WB_EXT_KELVIN) {
        est_k = g_kelvin;
        est_t = g_tint;
    } else if (lock_on && g_last_st.lock_r > 100u && g_last_st.lock_b > 100u) {
        /* lock_r/lock_b are already post-bias frozen gains */
        gains_to_est_kt((int)g_last_st.lock_r, (int)g_last_st.lock_b, &est_k, &est_t);
    } else if (g_last_st.obs_r > 100u && g_last_st.obs_b > 100u) {
        int cr = (int)g_last_st.obs_r;
        int cb = (int)g_last_st.obs_b;
        if (g_mode == A7R3_WB_EXT_BIAS_ONLY || g_mode == A7R3_WB_EXT_MONITOR) {
            cr = (cr * (int)g_eff_r_q10 + 512) >> 10;
            cb = (cb * (int)g_eff_b_q10 + 512) >> 10;
        }
        gains_to_est_kt(cr, cb, &est_k, &est_t);
    }

    /* Row 2: anti-aliased Kelvin value (e.g. 5500K / 15000K) */
    p = 0u;
    p = fmt_i32(sbuf, sizeof(sbuf), p, est_k);
    p = fmt_str(sbuf, sizeof(sbuf), p, "K");
    sbuf[p] = '\0';
    if (use_en) {
        a7r3_l4_draw_centered_s(g_hud_img, W, W, H, W / 2, 40,
                                &g_a7r3_l4_num_13b, sbuf, c_txt);
    } else {
        int aw = 0;
        const char *cp = sbuf;
        while (*cp) {
            const struct wb_glyph *gg = wb_asc_find(*cp);
            aw += gg ? ((int)gg->w + 1) : 4;
            cp++;
        }
        if (aw > 0) aw--;
        {
            int cx = (W - aw) / 2;
            cp = sbuf;
            while (*cp) {
                const struct wb_glyph *gg = wb_asc_find(*cp);
                if (gg) {
                    a7r3_draw_alpha4_s(g_hud_img, W, W, H,
                                       cx, 40 - (int)gg->h / 2,
                                       (int)gg->w, (int)gg->h, gg->alpha4, c_txt);
                    cx += (int)gg->w + 1;
                } else {
                    cx += 4;
                }
                cp++;
            }
        }
    }

    /* Row 3: G/M tint (e.g. G0 / M+2 / G-3) */
    p = 0u;
    if (est_t > 0) {
        p = fmt_str(sbuf, sizeof(sbuf), p, "M+");
        p = fmt_i32(sbuf, sizeof(sbuf), p, est_t);
    } else if (est_t < 0) {
        p = fmt_str(sbuf, sizeof(sbuf), p, "G");
        p = fmt_i32(sbuf, sizeof(sbuf), p, est_t);
    } else {
        p = fmt_str(sbuf, sizeof(sbuf), p, "G0");
    }
    sbuf[p] = '\0';
    a7r3_draw_text_ascii_s(g_hud_img, W, W, H,
                           (W - (int)p * 6) / 2, 54, sbuf,
                           (est_t > 0) ? c_accent : ((est_t < 0) ? c_ok : c_dim), 1);

    /* Row 4: compact micro status (LOCK / S1 / S2 / REC / WP20 / WP40 / SLW / CLM) */
    sbuf[0] = '\0';
    p = 0u;
    if (g_manual_lock || g_lock_mode == A7R3_WBL_MANUAL) p = fmt_str(sbuf, sizeof(sbuf), p, "LOCK");
    else if (g_lock_mode == A7R3_WBL_S1)       p = fmt_str(sbuf, sizeof(sbuf), p, "S1 LCK");
    else if (g_lock_mode == A7R3_WBL_S2_BURST) p = fmt_str(sbuf, sizeof(sbuf), p, "S2 LCK");
    else if (g_lock_mode == A7R3_WBL_REC)      p = fmt_str(sbuf, sizeof(sbuf), p, "REC LCK");
    else if (g_wp_assist == 2)                 p = fmt_str(sbuf, sizeof(sbuf), p, "WP 40%");
    else if (g_wp_assist == 1)                 p = fmt_str(sbuf, sizeof(sbuf), p, "WP 20%");
    else if (g_damping == A7R3_WB_DAMP_FAST)   p = fmt_str(sbuf, sizeof(sbuf), p, "FAST");
    else if (g_damping == A7R3_WB_DAMP_SLOW)   p = fmt_str(sbuf, sizeof(sbuf), p, "SLOW");
    else if (g_damping == A7R3_WB_DAMP_VERY_SLOW) p = fmt_str(sbuf, sizeof(sbuf), p, "VSLOW");
    else if (g_damping == A7R3_WB_DAMP_FREEZE) p = fmt_str(sbuf, sizeof(sbuf), p, "FREEZE");
    else if (g_awb_clamp > 0)                  p = fmt_str(sbuf, sizeof(sbuf), p, "CLAMP");
    else if (g_mode == A7R3_WB_EXT_BIAS_ONLY)  p = fmt_str(sbuf, sizeof(sbuf), p, "CUSTOM");
    else if (g_mode == A7R3_WB_EXT_KELVIN)     p = fmt_str(sbuf, sizeof(sbuf), p, "EXT WB");
    sbuf[p] = '\0';
    if (p > 0u) {
        a7r3_draw_text_ascii_s(g_hud_img, W, W, H,
                               (W - (int)p * 6) / 2, 71, sbuf, top_col, 1);
    }
}

static void wb_hud_tick(unsigned now)
{
    if (!wb_hud_can_show()) {
        wb_hud_hide_now();
        return;
    }
    if (!g_hud_shown || g_view_dirty || (unsigned)(now - g_hud_last_ms) >= 400u) {
        wb_hud_render();
        if (a7r3_fb_wb_hud_set(WB_HUD_X, WB_HUD_Y, WB_HUD_W, WB_HUD_H, g_hud_img) == 0) {
            int was = g_hud_shown;
            g_hud_shown = 1;
            g_hud_last_ms = now;
            if (!was || (unsigned)(now - a7r3_fb_last_ioctl_ms()) >= 100u)
                a7r3_fb_overlay_pump();
        }
    }
}

static void wb_wp_update(unsigned now)
{
    int fd;
    const uint8_t *map, *base;
    unsigned s, slot = g_lv_last_slot, x, y, cnt = 0u;
    int sum_y = 0, sum_u = 0, sum_v = 0;
    int tgt_r = 1024, tgt_b = 1024;

    if (g_wp_assist <= 0 || !a7r3_pb_focus_is_liveview())
        return;
    if ((unsigned)(now - g_wp_last_ms) < 450u)
        return;
    g_wp_last_ms = now;

    fd = a7r3_open("/dev/mem", A7R3_O_RDONLY | A7R3_O_SYNC, 0);
    if (fd < 0)
        return;
    map = (const uint8_t *)a7r3_mmap2(NULL, LV_MAP_LEN, A7R3_PROT_READ, A7R3_MAP_SHARED,
                                      fd, (unsigned long)(LV_MAP_PHYS >> 12));
    (void)a7r3_close(fd);
    if ((uintptr_t)map == (uintptr_t)(-1) || !map)
        return;

    for (s = 0u; s < LV_SLOT_COUNT; s++) {
        const uint8_t *sp = map + g_lv_slot_off[s];
        unsigned sig = 2166136261u, ry;
        for (ry = 40u; ry < 380u; ry += 68u) {
            unsigned off = ry * LV_STRIDE + 320u;
            sig ^= (unsigned)sp[off] | ((unsigned)sp[off + 1u] << 8) |
                   ((unsigned)sp[off + 2u] << 16) | ((unsigned)sp[off + 3u] << 24);
            sig *= 16777619u;
        }
        if (g_lv_sigs_init && sig != g_lv_slot_sig[s])
            slot = s;
        g_lv_slot_sig[s] = sig;
    }
    g_lv_sigs_init = 1;
    g_lv_last_slot = slot;

    base = map + g_lv_slot_off[slot];
    for (y = 16u; y < LV_H - 16u; y += 8u) {
        const uint8_t *row = base + y * LV_STRIDE;
        for (x = 16u; x + 1u < LV_W - 16u; x += 8u) {
            unsigned off = x * 2u;
            int u = (int)row[off + 0u] - 128;
            int yy = ((int)row[off + 1u] + (int)row[off + 3u]) >> 1;
            int v = (int)row[off + 2u] - 128;
            int au = u < 0 ? -u : u;
            int av = v < 0 ? -v : v;
            int sat = au + av;
            if (yy < 100 || yy > 245) continue;  /* bright, unclipped */
            if (sat > 26) continue;              /* low saturation (near-neutral) */
            if (v > 6 && u < -4 && sat > 16) continue; /* reject warm skin-tone wedge */
            sum_y += yy;
            sum_u += u;
            sum_v += v;
            cnt++;
        }
    }
    (void)a7r3_munmap((void *)map, LV_MAP_LEN);

    g_wp_cnt = cnt;
    if (cnt >= 24u) {
        int ay = wb_sdiv(sum_y, (int)cnt);
        int au = wb_sdiv(sum_u, (int)cnt);
        int av = wb_sdiv(sum_v, (int)cnt);
        int r_avg = ay + ((403 * av) >> 8);
        int g_avg = ay - ((48 * au + 120 * av) >> 8);
        int b_avg = ay + ((475 * au) >> 8);
        if (r_avg >= 16 && g_avg >= 16 && b_avg >= 16) {
            int full_r = wb_sdiv(g_avg * 1024, r_avg);
            int full_b = wb_sdiv(g_avg * 1024, b_avg);
            int wt = (g_wp_assist == 2) ? 410 : 205; /* 40% or 20% in Q10 */
            /* Compute directly from native (pre-override) 0x30700 frame — never compound! */
            int raw_r = full_r;
            int raw_b = full_b;
            tgt_r = 1024 + (((raw_r - 1024) * wt) >> 10);
            tgt_b = 1024 + (((raw_b - 1024) * wt) >> 10);
            if (tgt_r < 840)  tgt_r = 840;
            if (tgt_r > 1208) tgt_r = 1208;
            if (tgt_b < 840)  tgt_b = 840;
            if (tgt_b > 1208) tgt_b = 1208;
        }
    }
    /* Smooth exponential filter: 3/4 old + 1/4 new */
    g_wp_r_q10 = (g_wp_r_q10 * 3 + tgt_r + 2) >> 2;
    g_wp_b_q10 = (g_wp_b_q10 * 3 + tgt_b + 2) >> 2;
    g_dirty = 1;
    g_view_dirty = 1;
}

void a7r3_wb_ext_request_open_from_menu(void)
{
    a7r3_menu_exit_begin(&g_wb_menu_exit);
}

int a7r3_wb_ext_is_view_open(void)
{
    return g_view_open;
}

void a7r3_wb_ext_set_shortcut(int mode)
{
    if (mode < 0 || mode > 6) mode = 0;
    g_shortcut_mode = mode;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_shortcut(void) { return g_shortcut_mode; }

void a7r3_wb_ext_set_takeover_wb(int enable)
{
    int v = enable ? 1 : 0;
    g_takeover_wb = v;
    g_takeover_suppress = v ? 0 : 1;
    a7r3_log_hex("SDK_WB_TAKE=", (unsigned long)v);
    if (!v) {
        a7r3_menu_exit_cancel(&g_wb_menu_exit);
        if (g_opened_by_takeover)
            a7r3_wb_ext_close_view();
    }
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_takeover_wb(void) { return g_takeover_wb; }

void a7r3_wb_ext_set_wp_assist(int level)
{
    if (level < 0) level = 0;
    if (level > 2) level = 2;
    g_wp_assist = level;
    if (level > 0 && g_mode == A7R3_WB_EXT_OFF)
        g_mode = A7R3_WB_EXT_MONITOR;
    if (level == 0) {
        g_wp_r_q10 = 1024;
        g_wp_b_q10 = 1024;
        g_wp_cnt = 0u;
    }
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_wp_assist(void) { return g_wp_assist; }

void a7r3_wb_ext_set_zone_warm(int pct)
{
    if (pct < -20) pct = -20;
    if (pct > 20)  pct = 20;
    g_zone_warm = pct;
    if (pct != 0 && g_mode == A7R3_WB_EXT_OFF)
        g_mode = A7R3_WB_EXT_MONITOR;
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_zone_warm(void) { return g_zone_warm; }

void a7r3_wb_ext_set_zone_mid_gm(int val)
{
    if (val < -10) val = -10;
    if (val > 10)  val = 10;
    g_zone_mid_gm = val;
    if (val != 0 && g_mode == A7R3_WB_EXT_OFF)
        g_mode = A7R3_WB_EXT_MONITOR;
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_zone_mid_gm(void) { return g_zone_mid_gm; }

void a7r3_wb_ext_set_zone_cool(int pct)
{
    if (pct < -20) pct = -20;
    if (pct > 20)  pct = 20;
    g_zone_cool = pct;
    if (pct != 0 && g_mode == A7R3_WB_EXT_OFF)
        g_mode = A7R3_WB_EXT_MONITOR;
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_zone_cool(void) { return g_zone_cool; }

void a7r3_wb_ext_set_awb_clamp(int level)
{
    if (level < 0) level = 0;
    if (level > 2) level = 2;
    g_awb_clamp = level;
    if (level > 0 && g_mode == A7R3_WB_EXT_OFF)
        g_mode = A7R3_WB_EXT_MONITOR;
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_awb_clamp(void) { return g_awb_clamp; }

void a7r3_wb_ext_close_view(void)
{
    a7r3_menu_exit_cancel(&g_wb_menu_exit);
    g_view_open = 0;
    g_opened_by_takeover = 0;
    g_view_close_req = 0;
    if (g_view_shown) {
        a7r3_fb_panel_hide();
        a7r3_fb_panel_pump();
        g_view_shown = 0;
    }
    a7r3_dsb();
}

int a7r3_wb_ext_install(void)
{
    if (g_installed)
        return g_ready ? 0 : -1;
    g_installed = 1;
    wb_ovl_sync_screen_from_box();
    a7r3_input_set_wb_cb(wb_key_observer);
    a7r3_input_set_wb_touch_cb(wb_touch_cb);
    (void)wb_query_kmod();
    a7r3_log_hex("SDK_WB_READY=", (unsigned long)g_ready);
    return 0;
}

void a7r3_wb_ext_remove(void)
{
    if (!g_installed)
        return;
    a7r3_input_set_wb_cb(NULL);
    a7r3_input_set_wb_touch_cb(NULL);
    a7r3_menu_exit_cancel(&g_wb_menu_exit);
    g_view_open = 0;
    if (g_view_shown) {
        a7r3_fb_panel_hide();
        a7r3_fb_panel_pump();
        g_view_shown = 0;
    }
    g_ovl_on = 0;
    wb_ovl_hide_now();
    g_mode = A7R3_WB_EXT_OFF;
    g_lock_mode = A7R3_WBL_OFF;
    g_manual_lock = 0;
    g_strb_enabled = 0;
    g_damping = A7R3_WB_DAMP_STOCK;
    g_ramp_active = 0;
    g_bias_r_q10 = 1024u;
    g_bias_b_q10 = 1024u;
    if (g_ready)
        (void)a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_WB, 0L, (long)A7R3_WB_CMD_UNHOOK);
    g_installed = 0;
    g_ready = 0;
}

void a7r3_wb_ext_reset(void)
{
    g_mode = A7R3_WB_EXT_OFF;
    g_lock_mode = A7R3_WBL_OFF;
    g_manual_lock = 0;
    g_damping = A7R3_WB_DAMP_STOCK;
    g_kelvin = 5500;
    g_tint = 0;
    g_bias_r_q10 = 1024u;
    g_bias_b_q10 = 1024u;
    g_strb_enabled = 0;
    g_strb_r_pct = 0;
    g_strb_b_pct = 0;
    g_strb_amb_off = 0;
    g_ramp_active = 0;
    g_dirty = 1;
    if (g_ready)
        (void)wb_push_kmod();
}

int a7r3_wb_ext_is_ready(void)
{
    return g_ready;
}

void a7r3_wb_ext_tick(void)
{
    unsigned now;

    if (!g_installed)
        return;
    now = a7r3_now_ms();

    if ((unsigned)(now - g_last_cmd_ms) >= 200u) {
        g_last_cmd_ms = now;
        wb_poll_cmd_file();
    }

    if (g_ramp_active && g_ramp_dur_ms > 0u) {
        unsigned elapsed = (unsigned)(now - g_ramp_start_ms);
        if (elapsed >= g_ramp_dur_ms) {
            g_kelvin = g_ramp_k1;
            g_tint = g_ramp_t1;
            g_ramp_active = 0;
        } else {
            /* |k1-k0| <= 13500, elapsed <= 60000 -> max product 8.1e8 < 2^31 */
            g_kelvin = g_ramp_k0 + wb_sdiv((g_ramp_k1 - g_ramp_k0) * (int)elapsed, (int)g_ramp_dur_ms);
            g_tint = g_ramp_t0 + wb_sdiv((g_ramp_t1 - g_ramp_t0) * (int)elapsed, (int)g_ramp_dur_ms);
        }
        g_dirty = 1;
    }

    if (g_dirty) {
        if (g_ready || wb_query_kmod() >= 0)
            (void)wb_push_kmod();
    }

    if (want_hooks_enabled() && (unsigned)(now - g_last_poll_ms) >= 500u) {
        g_last_poll_ms = now;
        (void)wb_query_kmod();
        if (want_awb_assist() && !want_lock_active())
            g_dirty = 1;
    }
    if (g_wp_assist > 0 && !want_lock_active())
        wb_wp_update(now);

    /* Short-tap reinjection & long-press shortcut toggle */
    if (g_sc_reinject_key != 0u) {
        unsigned k = g_sc_reinject_key;
        g_sc_reinject_key = 0u;
        a7r3_dsb();
        (void)a7r3_input_send_key_click_passthrough(k, 20u);
    }
    if (g_sc_down && !g_sc_fired &&
        (unsigned)(now - g_sc_start_ms) >= WB_LONG_PRESS_MS) {
        g_sc_fired = 1;
        if (g_view_open) {
            a7r3_wb_ext_close_view();
        } else if (a7r3_pb_focus_is_liveview() && !a7r3_menu_touch_menu_open()) {
            g_view_open = 1;
            g_opened_by_takeover = 0;
            g_view_dirty = 1;
            a7r3_log_hex("SDK_WB_OPEN=", 1UL);
            if (g_ovl_on && g_ovl_sx < WB_PANEL_W + 8) {
                wb_ovl_sync_box_from_screen(WB_PANEL_W + 16, g_ovl_sy);
                g_ovl_dirty = 1;
            }
        }
        a7r3_dsb();
    }

    /* Native WB menu takeover */
    {
        int native_wb = a7r3_menu_touch_wb_open();
        if (!native_wb) {
            g_takeover_suppress = 0;
            if (g_opened_by_takeover)
                a7r3_wb_ext_close_view();
        } else if (g_takeover_wb && !g_view_open && !g_takeover_suppress) {
            g_view_open = 1;
            g_opened_by_takeover = 1;
            g_view_dirty = 1;
            a7r3_log_hex("SDK_WB_OPEN=", 2UL);
            a7r3_dsb();
        }
    }

    /* Menu-exit state machine: open full AWB sidebar right after exiting Tab 7 */
    if (a7r3_menu_exit_step(&g_wb_menu_exit, now)) {
        g_view_open = 1;
        g_opened_by_takeover = 0;
        g_view_dirty = 1;
        a7r3_log_hex("SDK_WB_OPEN=", 3UL);
        if (g_ovl_on && g_ovl_sx < WB_PANEL_W + 8) {
            wb_ovl_sync_box_from_screen(WB_PANEL_W + 16, g_ovl_sy);
            g_ovl_dirty = 1;
        }
        a7r3_dsb();
    }

    if (g_view_close_req) {
        g_view_close_req = 0;
        a7r3_wb_ext_close_view();
    }
    if (g_view_step_req) {
        int s = g_view_step_req, r = g_view_step_row;
        g_view_step_req = 0;
        wb_panel_row_step(r, s);
    }
    if (g_view_act_req) {
        int r = g_view_act_req - 1;
        g_view_act_req = 0;
        wb_panel_row_act(r);
    }

    if (g_view_open && (!a7r3_pb_focus_is_liveview() ||
        a7r3_radial_menu_is_open() || a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() || (!g_takeover_wb && a7r3_menu_touch_wb_open()) ||
        a7r3_lut_view_is_open() || a7r3_display_cal_is_view_open() ||
        a7r3_dexp_browser_is_open())) {
        a7r3_wb_ext_close_view();
    }

    if (g_view_open) {
        if (!g_view_shown || g_view_dirty || (unsigned)(now - g_view_last_ms) >= 500u) {
            wb_panel_render();
            a7r3_fb_panel_set(WB_PANEL_X, WB_PANEL_Y, WB_PANEL_W, WB_PANEL_H, g_panel_img);
            if (!g_view_shown || (unsigned)(now - a7r3_fb_last_ioctl_ms()) >= 100u)
                a7r3_fb_panel_pump();
            g_view_shown = 1;
            g_view_dirty = 0;
            g_view_last_ms = now;
        }
    }

    /* Floating WB sampling box lifecycle & long-press trigger */
    if (g_tp_sample_req) {
        int rc;
        g_tp_sample_req = 0;
        rc = a7r3_wb_ext_sample_box_apply(-1);
        g_ovl_flash_ok = (rc == 0) ? 1 : 0;
        g_ovl_flash_rc = rc;
        g_ovl_flash_until = now + WB_FLASH_MS;
        g_ovl_dirty = 1;
        a7r3_fb_toast_show(rc == 0 ? "WB SAMPLED OK" : (rc == -2 ? "WB TOO DARK" : "WB SAMPLE ERR"), 1100u);
    }

    wb_hud_tick(now);

    if (!wb_ovl_can_show()) {
        wb_ovl_hide_now();
        return;
    }

    if (g_tp_grab && !g_tp_dragging && !g_tp_hold_fired) {
        unsigned el = (unsigned)(now - g_tp_down_ms);
        if (el >= WB_HOLD_FIRE_MS) {
            g_tp_hold_fired = 1;
            g_tp_sample_req = 1;
            g_ovl_dirty = 1;
        } else if (el >= WB_HOLD_START_MS) {
            g_ovl_dirty = 1;
        }
    }

    if (g_ovl_flash_until != 0u && (int)(g_ovl_flash_until - now) <= 0) {
        g_ovl_flash_until = 0u;
        g_ovl_dirty = 1;
    }

    if (!g_ovl_shown || g_ovl_dirty ||
        (unsigned)(now - g_ovl_last_ms) >= ((g_tp_grab || g_tp_dragging) ? 50u : 450u)) {
        wb_ovl_render(now);
        if (a7r3_fb_wb_box_set(g_ovl_sx, g_ovl_sy, WB_OVL_W, WB_OVL_H, g_wb_img) == 0) {
            int was_shown = g_ovl_shown;
            g_ovl_shown = 1;
            g_ovl_dirty = 0;
            g_ovl_last_ms = now;
            if (!was_shown || g_tp_dragging ||
                (unsigned)(now - a7r3_fb_last_ioctl_ms()) >= 100u)
                a7r3_fb_overlay_pump();
        }
    }
}

void a7r3_wb_ext_set_lock_mode(int lock_mode)
{
    if (lock_mode < A7R3_WBL_OFF || lock_mode >= A7R3_WBL_COUNT)
        lock_mode = A7R3_WBL_OFF;
    g_lock_mode = lock_mode;
    g_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_lock_mode(void)
{
    return g_lock_mode;
}

void a7r3_wb_ext_set_manual_lock(int locked)
{
    g_manual_lock = locked ? 1 : 0;
    g_dirty = 1;
}

void a7r3_wb_ext_set_mode(int mode)
{
    if (mode < A7R3_WB_EXT_OFF || mode > A7R3_WB_EXT_BIAS_ONLY)
        mode = A7R3_WB_EXT_OFF;
    g_mode = mode;
    if (mode == A7R3_WB_EXT_OFF) {
        g_bias_r_q10 = 1024u;
        g_bias_b_q10 = 1024u;
        g_eff_r_q10 = 1024u;
        g_eff_b_q10 = 1024u;
    }
    g_dirty = 1;
    g_view_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_mode(void)
{
    return g_mode;
}

void a7r3_wb_ext_set_kelvin(int kelvin, int tint)
{
    if (kelvin < A7R3_WB_KELVIN_MIN) kelvin = A7R3_WB_KELVIN_MIN;
    if (kelvin > A7R3_WB_KELVIN_MAX) kelvin = A7R3_WB_KELVIN_MAX;
    if (tint < -15) tint = -15;
    if (tint > 15)  tint = 15;
    g_kelvin = kelvin;
    g_tint = tint;
    g_ramp_active = 0;
    g_mode = A7R3_WB_EXT_KELVIN;
    g_dirty = 1;
    a7r3_config_mark_dirty();
}

void a7r3_wb_ext_ramp_kelvin(int target_kelvin, int target_tint, unsigned duration_ms)
{
    if (target_kelvin < A7R3_WB_KELVIN_MIN) target_kelvin = A7R3_WB_KELVIN_MIN;
    if (target_kelvin > A7R3_WB_KELVIN_MAX) target_kelvin = A7R3_WB_KELVIN_MAX;
    if (target_tint < -15) target_tint = -15;
    if (target_tint > 15)  target_tint = 15;
    if (duration_ms == 0u) {
        a7r3_wb_ext_set_kelvin(target_kelvin, target_tint);
        return;
    }
    if (duration_ms > 60000u)
        duration_ms = 60000u;
    g_ramp_k0 = g_kelvin;
    g_ramp_k1 = target_kelvin;
    g_ramp_t0 = g_tint;
    g_ramp_t1 = target_tint;
    g_ramp_start_ms = a7r3_now_ms();
    g_ramp_dur_ms = duration_ms;
    g_ramp_active = 1;
    g_mode = A7R3_WB_EXT_KELVIN;
    g_dirty = 1;
}

void a7r3_wb_ext_set_raw_gains(uint16_t r_gain, uint16_t b_gain)
{
    g_raw_r = clamp_gain_u16((int)r_gain);
    g_raw_b = clamp_gain_u16((int)b_gain);
    g_mode = A7R3_WB_EXT_RAW_GAIN;
    g_dirty = 1;
}

void a7r3_wb_ext_set_bias_q10(uint16_t r_scale_q10, uint16_t b_scale_q10)
{
    if (r_scale_q10 < 256u)  r_scale_q10 = 256u;
    if (r_scale_q10 > 4096u) r_scale_q10 = 4096u;
    if (b_scale_q10 < 256u)  b_scale_q10 = 256u;
    if (b_scale_q10 > 4096u) b_scale_q10 = 4096u;
    g_bias_r_q10 = r_scale_q10;
    g_bias_b_q10 = b_scale_q10;
    g_dirty = 1;
}

void a7r3_wb_ext_capture_ref_gain(void)
{
    (void)wb_query_kmod();
    if (g_last_st.obs_r >= A7R3_WB_GAIN_MIN && g_last_st.obs_r <= A7R3_WB_GAIN_MAX &&
        g_last_st.obs_b >= A7R3_WB_GAIN_MIN && g_last_st.obs_b <= A7R3_WB_GAIN_MAX) {
        g_ref_r = g_last_st.obs_r;
        g_ref_b = g_last_st.obs_b;
    }
}

void a7r3_wb_ext_set_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h)
{
    if (w < 8u) w = 8u;
    if (h < 8u) h = 8u;
    if (w > LV_W) w = (uint16_t)LV_W;
    if (h > LV_H) h = (uint16_t)LV_H;
    if ((unsigned)x + w > LV_W) x = (uint16_t)(LV_W - w);
    if ((unsigned)y + h > LV_H) y = (uint16_t)(LV_H - h);
    g_box.x = (uint16_t)(x & ~1u);
    g_box.y = y;
    g_box.w = (uint16_t)(w & ~1u);
    g_box.h = h;
    wb_ovl_sync_screen_from_box();
    g_ovl_dirty = 1;
    a7r3_config_mark_dirty();
}

void a7r3_wb_ext_get_box(struct a7r3_wb_box *out)
{
    if (out)
        *out = g_box;
}

void a7r3_wb_ext_set_box_overlay(int enable)
{
    int v = enable ? 1 : 0;
    g_ovl_on = v;
    if (v) {
        wb_ovl_sync_screen_from_box();
        g_ovl_dirty = 1;
        a7r3_fb_toast_show("WB BOX: HOLD TO SAMPLE", 1200u);
    } else {
        wb_ovl_hide_now();
    }
    a7r3_dsb();
}

int a7r3_wb_ext_get_box_overlay(void)
{
    return g_ovl_on;
}

/* Sample Live-View 0x30700 UYVY box (freshest of 6-slot ring) and apply grey-world (R,B) bias. */
int a7r3_wb_ext_sample_box_apply(int slot_idx)
{
    int fd;
    const uint8_t *map;
    const uint8_t *base;
    unsigned x, y, cnt = 0u, slot = g_lv_last_slot, s;
    int sum_y = 0, sum_u = 0, sum_v = 0;
    int avg_y, avg_u, avg_v;
    int r_avg, g_avg, b_avg;
    int r_q10, b_q10;

    fd = a7r3_open("/dev/mem", A7R3_O_RDONLY | A7R3_O_SYNC, 0);
    if (fd < 0)
        return -1;
    map = (const uint8_t *)a7r3_mmap2(NULL, LV_MAP_LEN, A7R3_PROT_READ, A7R3_MAP_SHARED,
                                      fd, (unsigned long)(LV_MAP_PHYS >> 12));
    (void)a7r3_close(fd);
    if ((uintptr_t)map == (uintptr_t)(-1) || !map)
        return -1;

    /* Pick freshest active slot in 6-slot Live-View ring */
    for (s = 0u; s < LV_SLOT_COUNT; s++) {
        const uint8_t *sp = map + g_lv_slot_off[s];
        unsigned sig = 2166136261u;
        unsigned ry;
        for (ry = 40u; ry < 380u; ry += 68u) {
            unsigned off = ry * LV_STRIDE + 320u;
            sig ^= (unsigned)sp[off] | ((unsigned)sp[off + 1u] << 8) |
                   ((unsigned)sp[off + 2u] << 16) | ((unsigned)sp[off + 3u] << 24);
            sig *= 16777619u;
        }
        if (g_lv_sigs_init && sig != g_lv_slot_sig[s])
            slot = s;
        g_lv_slot_sig[s] = sig;
    }
    g_lv_sigs_init = 1;
    g_lv_last_slot = slot;

    base = map + g_lv_slot_off[slot];
    {
        unsigned x0 = (unsigned)g_box.x & ~1u;
        unsigned x1 = x0 + (unsigned)g_box.w;
        if (x1 > LV_W) x1 = LV_W;
        for (y = g_box.y; y < (unsigned)g_box.y + g_box.h && y < LV_H; y += 2u) {
            const uint8_t *row = base + y * LV_STRIDE;
            for (x = x0; x + 1u < x1; x += 2u) {
                unsigned off = x * 2u;
                int u = (int)row[off + 0u];
                int y0 = (int)row[off + 1u];
                int v = (int)row[off + 2u];
                int y1 = (int)row[off + 3u];
                int yy = (y0 + y1) >> 1;
                if (yy < 24 || yy > 248)
                    continue;
                sum_y += yy;
                sum_u += u;
                sum_v += v;
                cnt++;
            }
        }
    }
    (void)a7r3_munmap((void *)map, LV_MAP_LEN);

    if (cnt < 8u)
        return -2;
    avg_y = wb_sdiv(sum_y, (int)cnt);
    avg_u = wb_sdiv(sum_u, (int)cnt) - 128;
    avg_v = wb_sdiv(sum_v, (int)cnt) - 128;
    if (avg_y < 24)
        return -2; /* too dark for reliable WB sample */

    /* Integer BT.709 UYVY -> RGB averages (matches a7r3_lv_wave.c) */
    r_avg = avg_y + ((403 * avg_v) >> 8);
    g_avg = avg_y - ((48 * avg_u + 120 * avg_v) >> 8);
    b_avg = avg_y + ((475 * avg_u) >> 8);
    if (r_avg < 16) r_avg = 16;
    if (g_avg < 16) g_avg = 16;
    if (b_avg < 16) b_avg = 16;

    /* 0x30700 LV buffer reflects native (pre-our-bias) WB, proven live by unchanged U/V across
     * 0.5x..2.0x bias sweeps. Apply single-shot absolute ratio directly (no runaway stacking). */
    {
        int sr = wb_sdiv(g_avg * 1024, r_avg);
        int sb = wb_sdiv(g_avg * 1024, b_avg);
        if (sr < 512)  sr = 512;
        if (sr > 2048) sr = 2048;
        if (sb < 512)  sb = 512;
        if (sb > 2048) sb = 2048;
        r_q10 = sr;
        b_q10 = sb;
        a7r3_log_hex("SDK_WB_SAMP_UVY=",
                     ((unsigned long)(avg_y & 0xff) << 16) |
                     ((unsigned long)((avg_u + 128) & 0xff) << 8) |
                     (unsigned long)((avg_v + 128) & 0xff));
        a7r3_log_hex("SDK_WB_SAMP_RB=",
                     ((unsigned long)(r_q10 & 0xffff) << 16) |
                     (unsigned long)(b_q10 & 0xffff));
    }

    a7r3_wb_ext_set_bias_q10((uint16_t)r_q10, (uint16_t)b_q10);
    g_mode = A7R3_WB_EXT_BIAS_ONLY;
    /* Sync estimated Kelvin & tint from resulting output gains to sidebar UI */
    if (g_last_st.obs_r > 100u && g_last_st.obs_b > 100u) {
        int out_r = ((int)g_last_st.obs_r * r_q10 + 512) >> 10;
        int out_b = ((int)g_last_st.obs_b * b_q10 + 512) >> 10;
        int ek = g_kelvin, et = g_tint;
        gains_to_est_kt(out_r, out_b, &ek, &et);
        g_kelvin = ek;
        g_tint = et;
    }
    g_view_dirty = 1;
    if (g_ready)
        (void)wb_push_kmod();
    if (slot_idx >= 0)
        (void)a7r3_wb_ext_save_preset(slot_idx);
    return 0;
}

void a7r3_wb_ext_set_damping(int damp_mode)
{
    if (damp_mode < A7R3_WB_DAMP_STOCK || damp_mode >= A7R3_WB_DAMP_COUNT)
        damp_mode = A7R3_WB_DAMP_STOCK;
    g_damping = damp_mode;
    g_dirty = 1;
    a7r3_config_mark_dirty();
}

int a7r3_wb_ext_get_damping(void)
{
    return g_damping;
}

void a7r3_wb_ext_set_flash_bias(int r_pct, int b_pct, int amb_off)
{
    if (r_pct < -50) r_pct = -50;
    if (r_pct > 50)  r_pct = 50;
    if (b_pct < -50) b_pct = -50;
    if (b_pct > 50)  b_pct = 50;
    if (amb_off < -64) amb_off = -64;
    if (amb_off > 64)  amb_off = 64;
    g_strb_r_pct = r_pct;
    g_strb_b_pct = b_pct;
    g_strb_amb_off = amb_off;
    g_strb_enabled = (r_pct != 0 || b_pct != 0 || amb_off != 0) ? 1 : 0;
    g_dirty = 1;
    a7r3_config_mark_dirty();
}

void a7r3_wb_ext_get_flash_bias(int *out_r_pct, int *out_b_pct, int *out_amb_off)
{
    if (out_r_pct)   *out_r_pct = g_strb_r_pct;
    if (out_b_pct)   *out_b_pct = g_strb_b_pct;
    if (out_amb_off) *out_amb_off = g_strb_amb_off;
}

int a7r3_wb_ext_get_kelvin(void)
{
    return g_kelvin;
}

int a7r3_wb_ext_get_tint(void)
{
    return g_tint;
}

int a7r3_wb_ext_save_preset(int slot_idx)
{
    char path[48];
    char body[256];
    unsigned p = 0u;

    (void)fmt_slot_path(path, sizeof(path), slot_idx);
    p = fmt_str(body, sizeof(body), p, "mode=");
    p = fmt_i32(body, sizeof(body), p, g_mode);
    p = fmt_str(body, sizeof(body), p, "\nlock_mode=");
    p = fmt_i32(body, sizeof(body), p, g_lock_mode);
    p = fmt_str(body, sizeof(body), p, "\nkelvin=");
    p = fmt_i32(body, sizeof(body), p, g_kelvin);
    p = fmt_str(body, sizeof(body), p, "\ntint=");
    p = fmt_i32(body, sizeof(body), p, g_tint);
    p = fmt_str(body, sizeof(body), p, "\nraw_r=");
    p = fmt_u32(body, sizeof(body), p, g_raw_r);
    p = fmt_str(body, sizeof(body), p, "\nraw_b=");
    p = fmt_u32(body, sizeof(body), p, g_raw_b);
    p = fmt_str(body, sizeof(body), p, "\nbias_r=");
    p = fmt_u32(body, sizeof(body), p, g_bias_r_q10);
    p = fmt_str(body, sizeof(body), p, "\nbias_b=");
    p = fmt_u32(body, sizeof(body), p, g_bias_b_q10);
    p = fmt_str(body, sizeof(body), p, "\ndamping=");
    p = fmt_i32(body, sizeof(body), p, g_damping);
    p = fmt_str(body, sizeof(body), p, "\nstrb_r=");
    p = fmt_i32(body, sizeof(body), p, g_strb_r_pct);
    p = fmt_str(body, sizeof(body), p, "\nstrb_b=");
    p = fmt_i32(body, sizeof(body), p, g_strb_b_pct);
    p = fmt_str(body, sizeof(body), p, "\nstrb_amb=");
    p = fmt_i32(body, sizeof(body), p, g_strb_amb_off);
    p = fmt_str(body, sizeof(body), p, "\n");

    return (a7r3_shutter_sfx_write_sd_file(WB_DIR_SD, path, (const uint8_t *)body, p) >= 0) ? 0 : -1;
}

int a7r3_wb_ext_load_preset(int slot_idx)
{
    char path[48];
    uint8_t buf[256];
    int n, v = 0, v2 = 0, v3 = 0;

    (void)fmt_slot_path(path, sizeof(path), slot_idx);
    n = a7r3_shutter_sfx_read_sd_file(path, buf, sizeof(buf) - 1u);
    if (n <= 0)
        return -1;
    buf[n] = '\0';

    if (parse_kv_int((const char *)buf, (unsigned)n, "mode", &v))
        g_mode = v;
    if (parse_kv_int((const char *)buf, (unsigned)n, "lock_mode", &v))
        g_lock_mode = v;
    if (parse_kv_int((const char *)buf, (unsigned)n, "kelvin", &v))
        g_kelvin = v;
    if (parse_kv_int((const char *)buf, (unsigned)n, "tint", &v))
        g_tint = v;
    if (parse_kv_int((const char *)buf, (unsigned)n, "raw_r", &v))
        g_raw_r = clamp_gain_u16(v);
    if (parse_kv_int((const char *)buf, (unsigned)n, "raw_b", &v))
        g_raw_b = clamp_gain_u16(v);
    if (parse_kv_int((const char *)buf, (unsigned)n, "bias_r", &v) &&
        parse_kv_int((const char *)buf, (unsigned)n, "bias_b", &v2))
        a7r3_wb_ext_set_bias_q10((uint16_t)v, (uint16_t)v2);
    if (parse_kv_int((const char *)buf, (unsigned)n, "damping", &v))
        a7r3_wb_ext_set_damping(v);
    if (parse_kv_int((const char *)buf, (unsigned)n, "strb_r", &v) &&
        parse_kv_int((const char *)buf, (unsigned)n, "strb_b", &v2)) {
        (void)parse_kv_int((const char *)buf, (unsigned)n, "strb_amb", &v3);
        a7r3_wb_ext_set_flash_bias(v, v2, v3);
    }
    g_ramp_active = 0;
    g_dirty = 1;
    if (g_ready)
        (void)wb_push_kmod();
    return 0;
}

void a7r3_wb_ext_get_info(struct a7r3_wb_info *out)
{
    if (!out)
        return;
    out->ready = g_ready;
    out->hooks_state = (int)g_last_st.hooks_state;
    out->mode = g_mode;
    out->lock_mode = g_lock_mode;
    out->lock_active = want_lock_active();
    out->kelvin = g_kelvin;
    out->tint = g_tint;
    out->raw_r = g_raw_r;
    out->raw_b = g_raw_b;
    out->obs_r = g_last_st.obs_r;
    out->obs_b = g_last_st.obs_b;
    out->obs_strb_r = g_last_st.obs_strb_r;
    out->obs_strb_b = g_last_st.obs_strb_b;
    out->obs_strb_amb = g_last_st.obs_strb_amb;
    out->lpf_mode = (uint8_t)g_damping;
    out->aim_hits = g_last_st.aim_hits;
    out->strb_hits = g_last_st.strb_hits;
    out->box = g_box;
}

#endif /* A7R3_FEAT_WB_EXT */
