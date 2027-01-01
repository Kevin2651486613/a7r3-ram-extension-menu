#include "a7r3_vis_trig.h"
#include "a7r3_vtrig_font.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_i18n.h"
#include "a7r3_draw_latin4.h"
#include "a7r3_input.h"
#include "a7r3_shutter_sfx.h"
#include "a7r3_menu_touch.h"
#include "a7r3_pb_focus.h"
#include "a7r3_focus_bracket.h"
#include "a7r3_focus_bracket_view.h"
#include "a7r3_long_exp.h"
#include "a7r3_radial_menu.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_double_exp.h"

/* Verified A7R3 FW 3.10 physical addresses */
#define PA_GYRO_RING        0x0460C780u /* 60 Hz Bonobo 16-slot gyro ring (tripod detector) */
#define LV_MAP_PHYS         0x240C5000UL
#define LV_MAP_LEN          0x004C5000UL
#define LV_HALF_OFF         0x096000u   /* 320x212 UYVY half-res live-view surface */
#define LV_HALF_STRIDE      640u        /* 320 px * 2 bytes/px */
#define LV_SLOT_COUNT       6u

#define VTRIG_SYS_PREAD64   180L

/* Verified A7R3 FW 3.10 viewUnified2.so Thumb-2 offsets */
#define VU2_GET_FOCUS_MODE  0x003d19adUL /* CmnViewModelWrpCameraFocus::getFocusMode (1 = MF) */
#define VU2_CAPTURE_STATUS  0x003ce6e1UL /* CmnViewModelWrpStlRecCapture::captureStatus */
#define VU2_START_CAP_UMREM 0x003ce731UL /* CmnViewModelWrpStlRecCapture::StartStillCaptureFromUMRem */
#define VU2_STOP_STILL_CAP  0x003ce579UL /* CmnViewModelWrpStlRecCapture::stopCapture(4) */

/* 160x106 luma grid & 4x3 ROI flash detector */
#define VIS_W               160u
#define VIS_H               106u
#define VIS_PIXELS          (VIS_W * VIS_H)
#define VIS_ROI_COLS        4u
#define VIS_ROI_ROWS        3u
#define VIS_ROI_COUNT       (VIS_ROI_COLS * VIS_ROI_ROWS)

/* Compact centered HUD pill positioned cleanly above Sony's bottom exposure bar (y = 424) */
#define PILL_MAX_W          248u
#define PILL_H              30u
#define PILL_BASE_X         196u
#define PILL_Y              388u

#define VTRIG_RGBA4444(r, g, b, a) \
    ((uint16_t)((((r) & 0xFu) << 12) | (((g) & 0xFu) << 8) | (((b) & 0xFu) << 4) | ((a) & 0xFu)))

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*fn)(void *), void *arg)
    __attribute__((weak));

typedef int  (*vu2_get_int_fn)(void);
typedef void (*vu2_fire_fn)(void);
typedef void (*vu2_stop_fn)(int);

struct vtrig_algo {
    int32_t  mode;
    int32_t  zone;
    uint32_t cooldown_ms;
    uint32_t last_fire_ms;
    int      has_fired_once;
    uint32_t flash_min_delta;
    uint32_t motion_pix_thresh;
    uint32_t motion_pct_x10;

    int32_t  bg_init;
    int32_t  roi_bg_q8[VIS_ROI_COUNT];
    int32_t  roi_mad_q8[VIS_ROI_COUNT];
    uint32_t motion_streak;
    int32_t  has_prev;
    uint8_t  prev_y[VIS_PIXELS];
};

static const unsigned long g_lv_slots[LV_SLOT_COUNT] = {
    0x000200UL, 0x0cba00UL, 0x197200UL,
    0x262a00UL, 0x32e200UL, 0x3f9a00UL
};

static volatile int g_installed;
static volatile int g_ready;
static volatile int g_stop;
static volatile int g_thread_running;
static volatile int g_mode = A7R3_VTRIG_MODE_OFF;
static volatile int g_sens = A7R3_VTRIG_SENS_MID;
static volatile int g_zone = A7R3_VTRIG_ZONE_FULL;
static volatile unsigned g_wake_seq;
static volatile unsigned g_cfg_seq;

static vu2_get_int_fn g_get_focus_mode;
static vu2_get_int_fn g_cap_status;
static vu2_fire_fn    g_start_cap;
static vu2_stop_fn    g_stop_cap;
static int            g_vu2_ready;

static uint16_t g_pill_pix[PILL_MAX_W * PILL_H];
static int      g_pill_visible;
static uint8_t  g_y_frame[VIS_PIXELS];
static struct vtrig_algo g_algo;
static uint32_t g_fire_count;

static int32_t g_st_cnt;
static int16_t g_st_minx, g_st_maxx, g_st_miny, g_st_maxy, g_st_minz, g_st_maxz;
static int32_t g_tripod;

static void wake_worker(void)
{
    g_wake_seq++;
    a7r3_dsb();
    a7r3_futex_wake(&g_wake_seq);
}

static long devmem_pread(int fd, uint32_t pa, void *buf, uint32_t len)
{
    register long r7 __asm__("r7") = VTRIG_SYS_PREAD64;
    register long r0 __asm__("r0") = (long)fd;
    register long r1 __asm__("r1") = (long)buf;
    register long r2 __asm__("r2") = (long)len;
    register long r3 __asm__("r3") = 0;
    register long r4 __asm__("r4") = (long)pa;
    register long r5 __asm__("r5") = 0;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}

static uint32_t vt_udiv32(uint32_t num, uint32_t den)
{
    uint32_t q = 0u, r = 0u;
    int i;
    if (den == 0u)
        return 0u;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((num >> (unsigned)i) & 1u);
        if (r >= den) {
            r -= den;
            q |= (1u << (unsigned)i);
        }
    }
    return q;
}

static int32_t vt_abs32(int32_t v)
{
    return (v < 0) ? -v : v;
}

static int16_t rd_le16(const uint8_t *p, uint32_t off)
{
    return (int16_t)(p[off] | ((uint16_t)p[off + 1u] << 8));
}

static void algo_reset_state(struct vtrig_algo *vt)
{
    unsigned i;
    vt->bg_init = 0;
    vt->motion_streak = 0u;
    vt->has_prev = 0;
    for (i = 0u; i < VIS_ROI_COUNT; i++) {
        vt->roi_bg_q8[i] = 0;
        vt->roi_mad_q8[i] = 256;
    }
}

static void algo_apply_sens(struct vtrig_algo *vt, int sens)
{
    if (sens == A7R3_VTRIG_SENS_LOW) {
        vt->flash_min_delta   = 52u;
        vt->motion_pix_thresh = 30u;
        vt->motion_pct_x10    = 60u; /* 6.0% */
    } else if (sens == A7R3_VTRIG_SENS_HIGH) {
        vt->flash_min_delta   = 18u;
        vt->motion_pix_thresh = 18u;
        vt->motion_pct_x10    = 12u; /* 1.2% */
    } else {
        vt->flash_min_delta   = 32u;
        vt->motion_pix_thresh = 24u;
        vt->motion_pct_x10    = 30u; /* 3.0% */
    }
}

static void algo_init(struct vtrig_algo *vt, int mode, int sens, int zone)
{
    vt->mode = mode;
    vt->zone = zone;
    vt->cooldown_ms = 800u;
    vt->last_fire_ms = 0u;
    vt->has_fired_once = 0;
    algo_apply_sens(vt, sens);
    algo_reset_state(vt);
}

/*
 * Feed one 160x106 8-bit luma frame. Returns 1 if a trigger condition is met
 * (and outside cooldown); does NOT increment g_fire_count until real shutter
 * release is confirmed.
 */
static int algo_feed(struct vtrig_algo *vt, const uint8_t *y_frame,
                     uint32_t now_ms, int tripod_boost)
{
    int in_cooldown = vt->has_fired_once &&
                      ((uint32_t)(now_ms - vt->last_fire_ms) < vt->cooldown_ms);

    if (vt->mode == A7R3_VTRIG_MODE_FLASH) {
        uint32_t roi_sum[VIS_ROI_COUNT];
        uint32_t roi_cnt[VIS_ROI_COUNT];
        unsigned i, x, y;
        int triggered = 0;
        uint32_t min_d = tripod_boost ? vt_udiv32(vt->flash_min_delta * 2u, 3u)
                                      : vt->flash_min_delta;
        if (min_d < 8u)
            min_d = 8u;

        for (i = 0u; i < VIS_ROI_COUNT; i++) {
            roi_sum[i] = 0u;
            roi_cnt[i] = 0u;
        }
        if (vt->zone == A7R3_VTRIG_ZONE_CENTER) {
            /* Central 50%x50% window: x in [40..120), y in [26..80) -> 4x3 sub-ROIs */
            for (y = 26u; y < 80u; y++) {
                unsigned ry = (y < 44u) ? 0u : ((y < 62u) ? 1u : 2u);
                const uint8_t *row = y_frame + y * VIS_W;
                for (x = 40u; x < 120u; x++) {
                    unsigned rx = (x < 60u) ? 0u : ((x < 80u) ? 1u : ((x < 100u) ? 2u : 3u));
                    unsigned idx = ry * VIS_ROI_COLS + rx;
                    roi_sum[idx] += row[x];
                    roi_cnt[idx]++;
                }
            }
        } else {
            for (y = 0u; y < VIS_H; y++) {
                unsigned ry = (y < 35u) ? 0u : ((y < 71u) ? 1u : 2u);
                const uint8_t *row = y_frame + y * VIS_W;
                for (x = 0u; x < VIS_W; x++) {
                    unsigned rx = (x < 40u) ? 0u : ((x < 80u) ? 1u : ((x < 120u) ? 2u : 3u));
                    unsigned idx = ry * VIS_ROI_COLS + rx;
                    roi_sum[idx] += row[x];
                    roi_cnt[idx]++;
                }
            }
        }

        for (i = 0u; i < VIS_ROI_COUNT; i++) {
            int32_t mean_q8 = (int32_t)vt_udiv32(roi_sum[i] << 8, roi_cnt[i] ? roi_cnt[i] : 1u);
            if (!vt->bg_init) {
                vt->roi_bg_q8[i] = mean_q8;
                vt->roi_mad_q8[i] = 256;
            } else {
                int32_t delta_q8 = mean_q8 - vt->roi_bg_q8[i];
                int32_t abs_d_q8 = vt_abs32(delta_q8);
                int32_t adapt_thresh_q8 = vt->roi_mad_q8[i] * 6;
                int32_t min_q8 = (int32_t)(min_d << 8);
                int32_t eff_q8 = (adapt_thresh_q8 > min_q8) ? adapt_thresh_q8 : min_q8;

                if (delta_q8 > eff_q8) {
                    triggered = 1;
                } else {
                    vt->roi_bg_q8[i] += (mean_q8 - vt->roi_bg_q8[i]) >> 4;
                    vt->roi_mad_q8[i] += (abs_d_q8 - vt->roi_mad_q8[i]) >> 4;
                    if (vt->roi_mad_q8[i] < 128)
                        vt->roi_mad_q8[i] = 128;
                }
            }
        }
        vt->bg_init = 1;
        return (triggered && !in_cooldown) ? 1 : 0;
    }

    if (vt->mode == A7R3_VTRIG_MODE_MOTION) {
        int fire = 0;
        if (vt->has_prev) {
            uint32_t hot = 0u;
            uint32_t total_px = VIS_PIXELS;
            if (vt->zone == A7R3_VTRIG_ZONE_CENTER) {
                /* Central 50%x50% window: 80x54 = 4,320 pixels */
                total_px = 4320u;
                for (unsigned y = 26u; y < 80u; y++) {
                    const uint8_t *cur_r = y_frame + y * VIS_W;
                    const uint8_t *prv_r = vt->prev_y + y * VIS_W;
                    for (unsigned x = 40u; x < 120u; x++) {
                        int32_t d = (int32_t)cur_r[x] - (int32_t)prv_r[x];
                        if (d < 0) d = -d;
                        if ((uint32_t)d > vt->motion_pix_thresh)
                            hot++;
                    }
                }
            } else {
                for (unsigned i = 0u; i < VIS_PIXELS; i++) {
                    int32_t d = (int32_t)y_frame[i] - (int32_t)vt->prev_y[i];
                    if (d < 0) d = -d;
                    if ((uint32_t)d > vt->motion_pix_thresh)
                        hot++;
                }
            }
            if (vt_udiv32(hot * 1000u, total_px) >= vt->motion_pct_x10)
                vt->motion_streak++;
            else
                vt->motion_streak = 0u;
            if (vt->motion_streak >= 2u && !in_cooldown) {
                fire = 1;
                vt->motion_streak = 0u;
            }
        }
        for (unsigned i = 0u; i < VIS_PIXELS; i++)
            vt->prev_y[i] = y_frame[i];
        vt->has_prev = 1;
        return fire;
    }

    return 0;
}

static void update_tripod_tracker(int16_t gx, int16_t gy, int16_t gz)
{
    if (g_st_cnt == 0) {
        g_st_minx = g_st_maxx = gx;
        g_st_miny = g_st_maxy = gy;
        g_st_minz = g_st_maxz = gz;
        g_st_cnt = 1;
        return;
    }
    if (gx < g_st_minx) g_st_minx = gx;
    if (gx > g_st_maxx) g_st_maxx = gx;
    if (gy < g_st_miny) g_st_miny = gy;
    if (gy > g_st_maxy) g_st_maxy = gy;
    if (gz < g_st_minz) g_st_minz = gz;
    if (gz > g_st_maxz) g_st_maxz = gz;
    g_st_cnt++;
    if (g_st_maxx - g_st_minx > 10 || g_st_maxy - g_st_miny > 10 || g_st_maxz - g_st_minz > 30) {
        g_tripod = 0;
        g_st_cnt = 0;
    } else if (g_st_cnt >= 60) {
        g_tripod = 1;
        g_st_cnt = 0;
    }
}

static void resolve_vu2_shutter(void)
{
    unsigned long vu2;
    if (g_vu2_ready)
        return;
    a7r3_maps_reload();
    vu2 = a7r3_mod_base("viewUnified2.so");
    if (!vu2)
        return;
    if (a7r3_pm_readable((const void *)(vu2 + (VU2_START_CAP_UMREM & ~1UL)), 4u)) {
        g_get_focus_mode = (vu2_get_int_fn)(uintptr_t)(vu2 + VU2_GET_FOCUS_MODE);
        g_cap_status     = (vu2_get_int_fn)(uintptr_t)(vu2 + VU2_CAPTURE_STATUS);
        g_start_cap      = (vu2_fire_fn)(uintptr_t)(vu2 + VU2_START_CAP_UMREM);
        g_stop_cap       = (vu2_stop_fn)(uintptr_t)(vu2 + VU2_STOP_STILL_CAP);
        g_vu2_ready = 1;
    }
}

/* =========================== Compact Plan-B Pill HUD =========================== */

static void pill_px(int x, int y, uint16_t c)
{
    if (x >= 0 && x < (int)PILL_MAX_W && y >= 0 && y < (int)PILL_H)
        g_pill_pix[(unsigned)y * PILL_MAX_W + (unsigned)x] = c;
}

static void pill_rect(int x0, int y0, int w, int h, uint16_t c)
{
    for (int y = y0; y < y0 + h; y++)
        for (int x = x0; x < x0 + w; x++)
            pill_px(x, y, c);
}

static void pill_dot(int cx, int cy, uint16_t c)
{
    for (int dy = -3; dy <= 3; dy++)
        for (int dx = -3; dx <= 3; dx++)
            if (dx * dx + dy * dy <= 10)
                pill_px(cx + dx, cy + dy, c);
}

static void pill_blit16(int x0, int y0, const uint16_t rows[16], uint16_t c)
{
    uint16_t sh = VTRIG_RGBA4444(0, 0, 0, 0xE);
    for (int y = 0; y < 16; y++) {
        uint16_t m = rows[y];
        for (int x = 0; x < 16; x++)
            if (m & (1u << (15 - x)))
                pill_px(x0 + x + 1, y0 + y + 1, sh);
    }
    for (int y = 0; y < 16; y++) {
        uint16_t m = rows[y];
        for (int x = 0; x < 16; x++)
            if (m & (1u << (15 - x)))
                pill_px(x0 + x, y0 + y, c);
    }
}

static int pill_draw_cjk(int x0, int y0, uint16_t code, uint16_t c)
{
    for (unsigned i = 0u; i < VTRIG_CJK_COUNT; i++) {
        if (g_vtrig_cjk[i].code == code) {
            pill_blit16(x0, y0, g_vtrig_cjk[i].rows, c);
            return 17;
        }
    }
    return 8;
}

static int pill_draw_asc(int x0, int y0, char ch, uint16_t c)
{
    if (ch == ' ')
        return 5;
    for (unsigned i = 0u; i < VTRIG_ASC_COUNT; i++) {
        if (g_vtrig_asc[i].ch == ch) {
            uint16_t sh = VTRIG_RGBA4444(0, 0, 0, 0xE);
            for (int y = 0; y < 15; y++) {
                uint16_t m = g_vtrig_asc[i].rows[y];
                for (int x = 0; x < 11; x++)
                    if (m & (1u << (10 - x)))
                        pill_px(x0 + x + 1, y0 + y + 1, sh);
            }
            for (int y = 0; y < 15; y++) {
                uint16_t m = g_vtrig_asc[i].rows[y];
                for (int x = 0; x < 11; x++)
                    if (m & (1u << (10 - x)))
                        pill_px(x0 + x, y0 + y, c);
            }
            if (ch == 'M')
                return 12;
            if (ch == '.')
                return 6;
            return 9;
        }
    }
    return 6;
}

static int pill_draw_u16_str(int x, int y, const uint16_t *codes, unsigned n, uint16_t c)
{
    for (unsigned i = 0u; i < n; i++) {
        if (codes[i] < 128u)
            x += pill_draw_asc(x, y, (char)codes[i], c);
        else
            x += pill_draw_cjk(x, y, codes[i], c);
    }
    return x;
}

static int pill_draw_count2(int x, int y, uint32_t v, uint16_t c)
{
    uint32_t hi, lo;
    if (v > 99u)
        v = 99u;
    hi = vt_udiv32(v, 10u);
    lo = v - hi * 10u;
    x += pill_draw_asc(x, y, '#', c);
    x += pill_draw_asc(x, y, (char)('0' + hi), c);
    x += pill_draw_asc(x, y, (char)('0' + lo), c);
    return x;
}

static void draw_pill_frame(int x0, int w, uint16_t bg, uint16_t border)
{
    pill_rect(x0, 0, w, (int)PILL_H, bg);
    pill_rect(x0 + 2, 0, w - 4, 1, border);
    pill_rect(x0 + 2, (int)PILL_H - 1, w - 4, 1, border);
    pill_rect(x0, 2, 1, (int)PILL_H - 4, border);
    pill_rect(x0 + w - 1, 2, 1, (int)PILL_H - 4, border);
    pill_px(x0, 0, 0); pill_px(x0 + 1, 0, 0); pill_px(x0, 1, 0);
    pill_px(x0 + w - 1, 0, 0); pill_px(x0 + w - 2, 0, 0); pill_px(x0 + w - 1, 1, 0);
    pill_px(x0, (int)PILL_H - 1, 0); pill_px(x0 + 1, (int)PILL_H - 1, 0); pill_px(x0, (int)PILL_H - 2, 0);
    pill_px(x0 + w - 1, (int)PILL_H - 1, 0); pill_px(x0 + w - 2, (int)PILL_H - 1, 0); pill_px(x0 + w - 1, (int)PILL_H - 2, 0);
}

static int is_osd_liveview_transparent(volatile uint16_t *fb_a)
{
    static const unsigned pts[6][2] = {
        {180u, 170u}, {320u, 170u}, {460u, 170u},
        {180u, 290u}, {320u, 290u}, {460u, 290u}
    };
    unsigned clear_cnt = 0u;
    if (!fb_a)
        return 1;
    for (unsigned i = 0u; i < 6u; i++) {
        uint16_t px = fb_a[pts[i][1] * A7R3_FB_W + pts[i][0]];
        if ((px & 0xFu) <= 2u)
            clear_cnt++;
    }
    return (clear_cnt >= 4u) ? 1 : 0;
}

static void pill_clear_transparent(volatile uint16_t *fb_a, volatile uint16_t *fb_b,
                                   volatile uint16_t *fb_r)
{
    if (!g_pill_visible)
        return;
    if (is_osd_liveview_transparent(fb_a)) {
        for (unsigned y = 0u; y < PILL_H; y++) {
            unsigned fy = PILL_Y + y;
            for (unsigned x = 0u; x < PILL_MAX_W; x++) {
                unsigned fx = PILL_BASE_X + x;
                if (fb_a) fb_a[fy * A7R3_FB_W + fx] = 0u;
                if (fb_b) fb_b[fy * A7R3_FB_W + fx] = 0u;
                if (fb_r) fb_r[a7r3_morton_index(fx, fy)] = 0u;
            }
        }
        a7r3_dsb();
    }
    g_pill_visible = 0;
}

static int pill_draw_l4(int x, const char *s, uint16_t fg)
{
    int baseline_y = (int)(PILL_H / 2u) + (int)(g_a7r3_l4_body_13r.cap_height / 2u);
    return x + a7r3_l4_draw_s(g_pill_pix, (int)PILL_MAX_W, (int)PILL_MAX_W, (int)PILL_H,
                              x, baseline_y, &g_a7r3_l4_body_13r, s, fg);
}

static void render_pill(volatile uint16_t *fb_a, volatile uint16_t *fb_b,
                        volatile uint16_t *fb_r, int mode, int sens,
                        int mf_ok, int armed, int recent_fire)
{
    static const uint16_t s_prep[]      = { 0x51c6, 0x5907, 0x4e2d, '.', '.', '.' };
    static const uint16_t s_flash[]     = { 0x96f7, 0x7535 }; /* 雷电 */
    static const uint16_t s_motion[]    = { 0x8fd0, 0x52a8 }; /* 运动 */
    static const uint16_t s_switch_mf[] = {
        0x8bf7, 0x5207, 0x81f3, ' ', 'M', 'F', ' ', 0x624b, 0x52a8, 0x5bf9, 0x7126
    };
    static const uint16_t s_captured[]  = { 0x5df2, 0x6293, 0x62cd }; /* 已抓拍 */
    static const uint16_t sens_code[3]  = { 0x4f4e, 0x4e2d, 0x9ad8 }; /* 低, 中, 高 */
    static const char *const sens_en[3] = { "Low", "Med", "High" };

    uint16_t bg, border, fg, dot_c;
    const uint16_t *icon = (mode == A7R3_VTRIG_MODE_FLASH) ? g_icon_flash : g_icon_motion;
    int is_en = (a7r3_i18n_get_lang() == A7R3_LANG_EN);
    int cur_w, x0, x;

    for (unsigned i = 0u; i < PILL_MAX_W * PILL_H; i++)
        g_pill_pix[i] = 0u;

    if (recent_fire) {
        bg     = VTRIG_RGBA4444(0x1, 0x3, 0x1, 0xD);
        border = VTRIG_RGBA4444(0x3, 0xE, 0x3, 0xF);
        fg     = VTRIG_RGBA4444(0x4, 0xF, 0x6, 0xF);
        if (is_en) {
            const char *lbl = "Captured";
            int tw = a7r3_l4_measure_w(&g_a7r3_l4_body_13r, lbl);
            cur_w  = 34 + tw + 8 + 27 + 12;
            if (cur_w > (int)PILL_MAX_W) cur_w = (int)PILL_MAX_W;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_blit16(x0 + 12, 7, g_icon_check, fg);
            x = pill_draw_l4(x0 + 34, lbl, fg);
            (void)pill_draw_count2(x + 8, 7, g_fire_count, fg);
        } else {
            cur_w  = 146;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_blit16(x0 + 12, 7, g_icon_check, fg);
            x = pill_draw_u16_str(x0 + 34, 7, s_captured, 3u, fg);
            (void)pill_draw_count2(x + 8, 7, g_fire_count, fg);
        }
    } else if (!armed) {
        bg     = VTRIG_RGBA4444(0x0, 0x0, 0x0, 0xB);
        border = VTRIG_RGBA4444(0x8, 0x8, 0x8, 0xD);
        fg     = VTRIG_RGBA4444(0xC, 0xC, 0xC, 0xF);
        if (is_en) {
            const char *lbl = "Preparing...";
            int tw = a7r3_l4_measure_w(&g_a7r3_l4_body_13r, lbl);
            cur_w  = 46 + tw + 14;
            if (cur_w > (int)PILL_MAX_W) cur_w = (int)PILL_MAX_W;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 14, 15, VTRIG_RGBA4444(0x8, 0x8, 0x8, 0xF));
            pill_blit16(x0 + 24, 7, icon, fg);
            (void)pill_draw_l4(x0 + 46, lbl, fg);
        } else {
            cur_w  = 134;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 14, 15, VTRIG_RGBA4444(0x8, 0x8, 0x8, 0xF));
            pill_blit16(x0 + 24, 7, icon, fg);
            (void)pill_draw_u16_str(x0 + 46, 7, s_prep, 6u, fg);
        }
    } else if (mode == A7R3_VTRIG_MODE_FLASH && !mf_ok) {
        bg     = VTRIG_RGBA4444(0x1, 0x1, 0x0, 0xC);
        border = VTRIG_RGBA4444(0xF, 0xA, 0x1, 0xF);
        fg     = VTRIG_RGBA4444(0xF, 0xC, 0x2, 0xF);
        dot_c  = VTRIG_RGBA4444(0xF, 0x9, 0x0, 0xF);
        if (is_en) {
            const char *lbl = "Switch to MF";
            int tw = a7r3_l4_measure_w(&g_a7r3_l4_body_13r, lbl);
            cur_w  = 40 + tw + 14;
            if (cur_w > (int)PILL_MAX_W) cur_w = (int)PILL_MAX_W;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 12, 15, dot_c);
            pill_blit16(x0 + 20, 7, icon, fg);
            (void)pill_draw_l4(x0 + 40, lbl, fg);
        } else {
            cur_w  = 244;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 12, 15, dot_c);
            pill_blit16(x0 + 20, 7, icon, fg);
            (void)pill_draw_u16_str(x0 + 40, 7, s_switch_mf, 11u, fg);
        }
    } else {
        int s_idx = (sens >= 0 && sens < A7R3_VTRIG_SENS_COUNT) ? sens : A7R3_VTRIG_SENS_MID;
        uint16_t sens_tag[2] = { sens_code[s_idx], 0x654fu }; /* 低敏 / 中敏 / 高敏 */
        uint16_t sens_col = (s_idx == A7R3_VTRIG_SENS_HIGH) ? VTRIG_RGBA4444(0xF, 0xC, 0x2, 0xF)
                          : (s_idx == A7R3_VTRIG_SENS_LOW)  ? VTRIG_RGBA4444(0x6, 0xC, 0xF, 0xF)
                                                            : VTRIG_RGBA4444(0x4, 0xF, 0x6, 0xF);
        bg     = VTRIG_RGBA4444(0x0, 0x0, 0x0, 0xB);
        border = VTRIG_RGBA4444(0xA, 0xA, 0xA, 0xE);
        fg     = VTRIG_RGBA4444(0xF, 0xF, 0xF, 0xF);
        dot_c  = VTRIG_RGBA4444(0x3, 0xE, 0x3, 0xF);
        if (is_en) {
            const char *mode_lbl = (mode == A7R3_VTRIG_MODE_FLASH) ? "Lightning" : "Motion";
            const char *sens_lbl = sens_en[s_idx];
            int mw = a7r3_l4_measure_w(&g_a7r3_l4_body_13r, mode_lbl);
            int sw = a7r3_l4_measure_w(&g_a7r3_l4_body_13r, sens_lbl);
            cur_w  = 42 + mw + 6 + sw + (g_tripod ? 22 : 0) + 8 + 27 + 12;
            if (cur_w > (int)PILL_MAX_W) cur_w = (int)PILL_MAX_W;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 13, 15, dot_c);
            pill_blit16(x0 + 22, 7, icon, fg);
            x = pill_draw_l4(x0 + 42, mode_lbl, fg);
            x = pill_draw_l4(x + 6, sens_lbl, sens_col);
            if (g_tripod) {
                pill_blit16(x + 6, 7, g_icon_tripod, VTRIG_RGBA4444(0x4, 0xF, 0x6, 0xF));
                x += 22;
            }
            (void)pill_draw_count2(x + 8, 7, g_fire_count, fg);
        } else {
            cur_w  = g_tripod ? 192 : 170;
            x0     = ((int)PILL_MAX_W - cur_w) / 2;
            draw_pill_frame(x0, cur_w, bg, border);
            pill_dot(x0 + 13, 15, dot_c);
            pill_blit16(x0 + 22, 7, icon, fg);
            if (mode == A7R3_VTRIG_MODE_FLASH)
                x = pill_draw_u16_str(x0 + 42, 7, s_flash, 2u, fg);
            else
                x = pill_draw_u16_str(x0 + 42, 7, s_motion, 2u, fg);
            x = pill_draw_u16_str(x + 6, 7, sens_tag, 2u, sens_col);
            if (g_tripod) {
                pill_blit16(x + 6, 7, g_icon_tripod, VTRIG_RGBA4444(0x4, 0xF, 0x6, 0xF));
                x += 22;
            }
            (void)pill_draw_count2(x + 8, 7, g_fire_count, fg);
        }
    }

    for (unsigned y = 0u; y < PILL_H; y++) {
        unsigned fy = PILL_Y + y;
        for (unsigned x = 0u; x < PILL_MAX_W; x++) {
            unsigned fx = PILL_BASE_X + x;
            uint16_t px = g_pill_pix[y * PILL_MAX_W + x];
            if (fb_a) fb_a[fy * A7R3_FB_W + fx] = px;
            if (fb_b) fb_b[fy * A7R3_FB_W + fx] = px;
            if (fb_r) fb_r[a7r3_morton_index(fx, fy)] = px;
        }
    }
    a7r3_dsb();
    g_pill_visible = 1;
}

static int grab_photo_y160(const volatile uint8_t *lv_map, unsigned *io_slot,
                           uint32_t sig[LV_SLOT_COUNT], int *io_sig_init)
{
    unsigned s, best = *io_slot;
    int changed = 0;

    for (s = 0u; s < LV_SLOT_COUNT; s++) {
        const volatile uint8_t *base = lv_map + g_lv_slots[s] + LV_HALF_OFF;
        uint32_t h = 0u;
        for (unsigned r = 16u; r < 192u; r += 32u) {
            const volatile uint8_t *row = base + r * LV_HALF_STRIDE;
            h = (h * 33u) ^ row[65u] ^ ((uint32_t)row[321u] << 8) ^ ((uint32_t)row[577u] << 16);
        }
        if (*io_sig_init && h != sig[s]) {
            best = s;
            changed = 1;
        }
        sig[s] = h;
    }
    *io_sig_init = 1;
    *io_slot = best;
    if (!changed)
        return 0;

    {
        const volatile uint8_t *base = lv_map + g_lv_slots[best] + LV_HALF_OFF;
        for (unsigned y = 0u; y < VIS_H; y++) {
            const volatile uint8_t *row = base + (y * 2u) * LV_HALF_STRIDE;
            uint8_t *dst = g_y_frame + y * VIS_W;
            for (unsigned x = 0u; x < VIS_W; x++)
                dst[x] = row[x * 4u + 1u];
        }
    }
    return 1;
}

/*
 * Fire a single photo and confirm real shutter release via hardware shot_seq.
 *   is_mf == 1 : ultra-low-latency StartStillCaptureFromUMRem + stopCapture(4)
 *   is_mf == 0 : OSAL REMOTE_S1 (AF focus) + REMOTE_S2 (shutter release) for AF-C/AF-S
 * Returns 1 ONLY if a real photo exposure occurred, 0 otherwise (no false counting).
 */
static int fire_single_shot_confirmed(int is_mf)
{
    unsigned seq0;
    unsigned elapsed;
    int confirmed = 0;

    if (!g_vu2_ready || !g_cap_status)
        return 0;
    if (g_cap_status() != 0)
        return 0;

    seq0 = a7r3_shutter_sfx_get_shot_seq();

    if (is_mf) {
        if (!g_start_cap || !g_stop_cap)
            return 0;
        g_start_cap();
        for (elapsed = 0u; elapsed < 220u; elapsed += 15u) {
            if (g_stop || g_mode == A7R3_VTRIG_MODE_OFF)
                break;
            if (a7r3_shutter_sfx_get_shot_seq() != seq0) {
                confirmed = 1;
                break;
            }
            a7r3_nanosleep_ms(15u);
        }
        g_stop_cap(4);
        if (!confirmed) {
            for (elapsed = 0u; elapsed < 350u; elapsed += 20u) {
                if (a7r3_shutter_sfx_get_shot_seq() != seq0) {
                    confirmed = 1;
                    break;
                }
                if (g_cap_status() == 0 && elapsed >= 80u)
                    break;
                a7r3_nanosleep_ms(20u);
            }
        }
    } else {
        /* AF-S / AF-C path: half-press REMOTE_S1 to acquire focus, then REMOTE_S2 */
        (void)a7r3_input_send_key_state(A7R3_KEY_REMOTE_S1, 1u);
        for (elapsed = 0u; elapsed < 140u; elapsed += 20u) {
            if (g_stop || g_mode == A7R3_VTRIG_MODE_OFF) {
                (void)a7r3_input_send_key_state(A7R3_KEY_REMOTE_S1, 0u);
                return 0;
            }
            a7r3_nanosleep_ms(20u);
        }
        (void)a7r3_input_send_key_state(A7R3_KEY_REMOTE_S2, 1u);
        for (elapsed = 0u; elapsed < 520u; elapsed += 20u) {
            if (g_stop || g_mode == A7R3_VTRIG_MODE_OFF)
                break;
            if (a7r3_shutter_sfx_get_shot_seq() != seq0) {
                confirmed = 1;
                break;
            }
            a7r3_nanosleep_ms(20u);
        }
        (void)a7r3_input_send_key_state(A7R3_KEY_REMOTE_S2, 0u);
        a7r3_nanosleep_ms(20u);
        (void)a7r3_input_send_key_state(A7R3_KEY_REMOTE_S1, 0u);

        if (!confirmed) {
            for (elapsed = 0u; elapsed < 360u; elapsed += 20u) {
                if (a7r3_shutter_sfx_get_shot_seq() != seq0) {
                    confirmed = 1;
                    break;
                }
                if (g_cap_status() == 0 && elapsed >= 80u)
                    break;
                a7r3_nanosleep_ms(20u);
            }
        }
    }

    if (confirmed) {
        /* Wait briefly for exposure/capture idle so blackout frames do not re-trigger */
        for (elapsed = 0u; elapsed < 1800u; elapsed += 25u) {
            if (g_stop || g_mode == A7R3_VTRIG_MODE_OFF)
                break;
            if (g_cap_status() == 0)
                break;
            a7r3_nanosleep_ms(25u);
        }
    }
    return confirmed;
}

static int is_photo_ui_clear(volatile uint16_t *fb_a)
{
    if (a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() ||
        a7r3_menu_touch_wb_open() ||
        a7r3_menu_touch_fn_belt_open())
        return 0;
    if (!a7r3_pb_focus_is_liveview() ||
        a7r3_pb_focus_in_playback() ||
        a7r3_pb_focus_is_movie())
        return 0;
    /* Pause cleanly while any other shutter-owning or modal overlay module is active */
    if (a7r3_focus_bracket_is_running() ||
        a7r3_long_exp_is_exposing() ||
        a7r3_radial_menu_is_open() ||
        a7r3_lut_view_is_open() ||
        a7r3_display_cal_is_view_open() ||
        a7r3_focus_bracket_view_is_open() ||
        a7r3_dexp_browser_is_open())
        return 0;
    return is_osd_liveview_transparent(fb_a);
}

static void *vis_trig_worker(void *arg)
{
    int ro_fd = -1;
    int fb_fd = -1;
    const volatile uint8_t *lv_map = NULL;
    void *fb_r_map = NULL;
    volatile uint16_t *fb_a = NULL, *fb_b = NULL, *fb_r = NULL;
    uint8_t rg[328];
    uint32_t lv_sig[LV_SLOT_COUNT];
    unsigned lv_slot = 0u;
    int lv_sig_init = 0;
    unsigned warmup_frames = 0u;
    unsigned last_photo_lv_ms = 0u;
    unsigned last_fire_banner_ms = 0u;
    uint16_t last_w = 0u;
    unsigned last_api_ms = 0u;
    unsigned last_hud_ms = 0u;
    unsigned last_vis_ms = 0u;
    unsigned applied_cfg_seq = 0u;
    int active_mode = A7R3_VTRIG_MODE_OFF;

    (void)arg;
    g_thread_running = 1;
    a7r3_dsb();

    ro_fd = a7r3_open("/dev/mem", A7R3_O_RDONLY, 0);
    if (ro_fd < 0) {
        a7r3_log_str("SDK_VTRIG_ERR_DEVMEM\n");
        g_ready = 0;
        g_thread_running = 0;
        a7r3_dsb();
        return NULL;
    }

    while (!g_stop) {
        int cur_mode = g_mode;
        int cur_sens = g_sens;
        int cur_zone = g_zone;

        if (cur_mode == A7R3_VTRIG_MODE_OFF) {
            unsigned w;
            if (fb_a || fb_b || fb_r) {
                pill_clear_transparent(fb_a, fb_b, fb_r);
                if (fb_a) a7r3_munmap((void *)(uintptr_t)fb_a, A7R3_FB_BYTES);
                if (fb_b) a7r3_munmap((void *)(uintptr_t)fb_b, A7R3_FB_BYTES);
                if (fb_r_map) a7r3_munmap(fb_r_map, A7R3_FB_BYTES + 0x1000u);
                fb_a = fb_b = fb_r = NULL;
                fb_r_map = NULL;
            }
            if (fb_fd >= 0) {
                a7r3_close(fb_fd);
                fb_fd = -1;
            }
            if (lv_map) {
                a7r3_munmap((void *)(uintptr_t)lv_map, LV_MAP_LEN);
                lv_map = NULL;
            }
            active_mode = A7R3_VTRIG_MODE_OFF;
            g_pill_visible = 0;
            g_fire_count = 0u;
            warmup_frames = 0u;
            lv_sig_init = 0;
            last_photo_lv_ms = 0u;
            last_fire_banner_ms = 0u;

            w = g_wake_seq;
            a7r3_dsb();
            if (!g_stop && g_mode == A7R3_VTRIG_MODE_OFF)
                a7r3_futex_wait(&g_wake_seq, w, 500u);
            continue;
        }

        /* Lazy map live-view & OSD framebuffers only while active */
        if (!lv_map) {
            lv_map = (const volatile uint8_t *)a7r3_mmap2(NULL, LV_MAP_LEN, A7R3_PROT_READ,
                                                          A7R3_MAP_SHARED, ro_fd, LV_MAP_PHYS >> 12);
            if (!lv_map || (unsigned long)lv_map > 0xfffff000UL) {
                lv_map = NULL;
                a7r3_log_str("SDK_VTRIG_ERR_LVMAP\n");
                g_mode = A7R3_VTRIG_MODE_OFF;
                continue;
            }
        }
        if (fb_fd < 0) {
            fb_fd = a7r3_open("/dev/mem", A7R3_O_RDWR_SYNC, 0);
            if (fb_fd >= 0) {
                fb_a = (volatile uint16_t *)a7r3_mmap2(NULL, A7R3_FB_BYTES,
                                                       A7R3_PROT_READ | A7R3_PROT_WRITE,
                                                       A7R3_MAP_SHARED, fb_fd, A7R3_PA_FLIP_A >> 12);
                fb_b = (volatile uint16_t *)a7r3_mmap2(NULL, A7R3_FB_BYTES,
                                                       A7R3_PROT_READ | A7R3_PROT_WRITE,
                                                       A7R3_MAP_SHARED, fb_fd, A7R3_PA_FLIP_B >> 12);
                fb_r_map = a7r3_mmap2(NULL, A7R3_FB_BYTES + 0x1000u,
                                      A7R3_PROT_READ | A7R3_PROT_WRITE,
                                      A7R3_MAP_SHARED, fb_fd, A7R3_PA_RENDER >> 12);
                if ((unsigned long)fb_a > 0xfffff000UL) fb_a = NULL;
                if ((unsigned long)fb_b > 0xfffff000UL) fb_b = NULL;
                if (fb_r_map && (unsigned long)fb_r_map <= 0xfffff000UL)
                    fb_r = (volatile uint16_t *)((uintptr_t)fb_r_map + (A7R3_PA_RENDER & 0xfffUL));
                else
                    fb_r_map = NULL;
            }
            if (devmem_pread(ro_fd, PA_GYRO_RING, rg, 8u) == 8L)
                last_w = (uint16_t)rd_le16(rg, 0u) & 0xFu;
        }

        if (active_mode != cur_mode || applied_cfg_seq != g_cfg_seq) {
            int mode_changed = (active_mode != cur_mode);
            int zone_changed = (g_algo.zone != cur_zone);
            applied_cfg_seq = g_cfg_seq;
            active_mode = cur_mode;
            if (mode_changed) {
                g_fire_count = 0u;
                last_fire_banner_ms = 0u;
                warmup_frames = 0u;
                algo_init(&g_algo, cur_mode, cur_sens, cur_zone);
            } else {
                algo_apply_sens(&g_algo, cur_sens);
                if (zone_changed) {
                    g_algo.zone = cur_zone;
                    warmup_frames = 0u;
                    algo_reset_state(&g_algo);
                }
            }
        }

        {
            unsigned now = a7r3_now_ms();
            int mf_ok = 1;

            if (!g_vu2_ready && (unsigned)(now - last_api_ms) >= 500u) {
                last_api_ms = now;
                resolve_vu2_shutter();
            }

            if (g_vu2_ready && g_get_focus_mode)
                mf_ok = (g_get_focus_mode() == 1);

            if (devmem_pread(ro_fd, PA_GYRO_RING, rg, sizeof(rg)) == (long)sizeof(rg)) {
                uint16_t cur_w = (uint16_t)rd_le16(rg, 0u) & 0xFu;
                if (cur_w != last_w) {
                    uint16_t steps = (uint16_t)((cur_w - last_w) & 0xFu);
                    for (uint16_t k = 1u; k <= steps; k++) {
                        uint16_t slot = (uint16_t)((last_w + k) & 0xFu);
                        uint32_t off = 8u + (uint32_t)slot * 20u;
                        update_tripod_tracker(rd_le16(rg, off), rd_le16(rg, off + 2u), rd_le16(rg, off + 4u));
                    }
                    last_w = cur_w;
                }
            }

            if ((unsigned)(now - last_vis_ms) >= 50u) {
                int ui_clear = is_photo_ui_clear(fb_a);
                last_vis_ms = now;

                if (!ui_clear) {
                    warmup_frames = 0u;
                    algo_reset_state(&g_algo);
                } else if (grab_photo_y160(lv_map, &lv_slot, lv_sig, &lv_sig_init)) {
                    last_photo_lv_ms = now;

                    /* Lightning mode requires MF for zero-lag capture; do not fire/count in AF */
                    if (cur_mode == A7R3_VTRIG_MODE_FLASH && !mf_ok) {
                        algo_reset_state(&g_algo);
                        if (warmup_frames < 20u)
                            warmup_frames++;
                    } else {
                        int fired = algo_feed(&g_algo, g_y_frame, now, g_tripod);
                        if (warmup_frames < 20u) {
                            warmup_frames++;
                        } else if (fired) {
                            int ok = fire_single_shot_confirmed(mf_ok);
                            unsigned after_ms = a7r3_now_ms();
                            g_algo.last_fire_ms = after_ms;
                            g_algo.has_fired_once = 1;
                            algo_reset_state(&g_algo);
                            if (ok) {
                                g_fire_count++;
                                last_fire_banner_ms = after_ms;
                                warmup_frames = 10u; /* short 0.5 s settle after real capture */
                                a7r3_log_hex("SDK_VTRIG_SHOT=",
                                             ((unsigned long)(unsigned)cur_mode << 24) |
                                             ((unsigned long)(unsigned)(mf_ok ? 1 : 0) << 16) |
                                             (unsigned long)(g_fire_count & 0xffffu));
                            } else {
                                a7r3_log_hex("SDK_VTRIG_NOFIRE=",
                                             ((unsigned long)(unsigned)cur_mode << 8) |
                                             (unsigned long)(unsigned)(mf_ok ? 1 : 0));
                            }
                        }
                    }
                }
            }

            if ((unsigned)(now - last_hud_ms) >= 50u) {
                int osd_trans = is_osd_liveview_transparent(fb_a);
                int ui_clear = is_photo_ui_clear(fb_a);
                int in_photo_lv = ui_clear && (last_photo_lv_ms != 0u) &&
                                  ((unsigned)(now - last_photo_lv_ms) < 1200u);
                last_hud_ms = now;

                if (!in_photo_lv) {
                    if (osd_trans)
                        pill_clear_transparent(fb_a, fb_b, fb_r);
                    else
                        g_pill_visible = 0; /* Opaque MENU/Fn/Playback painted over pill: never punch holes */
                    warmup_frames = 0u;
                } else {
                    int recent_fire = (last_fire_banner_ms != 0u) &&
                                      ((unsigned)(now - last_fire_banner_ms) < 700u);
                    render_pill(fb_a, fb_b, fb_r, cur_mode, cur_sens,
                                mf_ok, (warmup_frames >= 20u), recent_fire);
                }
            }
        }

        a7r3_nanosleep_ms(12u);
    }

    if (fb_a || fb_b || fb_r) {
        pill_clear_transparent(fb_a, fb_b, fb_r);
        if (fb_a) a7r3_munmap((void *)(uintptr_t)fb_a, A7R3_FB_BYTES);
        if (fb_b) a7r3_munmap((void *)(uintptr_t)fb_b, A7R3_FB_BYTES);
        if (fb_r_map) a7r3_munmap(fb_r_map, A7R3_FB_BYTES + 0x1000u);
    }
    if (fb_fd >= 0)
        a7r3_close(fb_fd);
    if (lv_map)
        a7r3_munmap((void *)(uintptr_t)lv_map, LV_MAP_LEN);
    a7r3_close(ro_fd);
    g_thread_running = 0;
    a7r3_dsb();
    return NULL;
}

int a7r3_vis_trig_install(void)
{
    unsigned long tid = 0;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;

    if (g_installed)
        return 0;

    g_stop = 0;
    g_mode = A7R3_VTRIG_MODE_OFF;
    g_sens = A7R3_VTRIG_SENS_MID;
    g_zone = A7R3_VTRIG_ZONE_FULL;
    g_ready = 0;
    g_vu2_ready = 0;
    g_pill_visible = 0;
    g_fire_count = 0u;
    resolve_vu2_shutter();

    if (!pcreate || pcreate(&tid, NULL, vis_trig_worker, NULL) != 0) {
        a7r3_log_hex("SDK_VTRIG_READY=", 0UL);
        return -1;
    }

    g_ready = 1;
    g_installed = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_VTRIG_READY=", 1UL);
    return 0;
}

void a7r3_vis_trig_remove(void)
{
    unsigned waited = 0u;

    if (!g_installed)
        return;

    g_mode = A7R3_VTRIG_MODE_OFF;
    g_stop = 1;
    wake_worker();

    while (g_thread_running && waited < 2000u) {
        a7r3_nanosleep_ms(20u);
        waited += 20u;
    }

    g_ready = 0;
    g_installed = 0;
    a7r3_dsb();
    a7r3_log_hex("SDK_VTRIG_RESTORED=", 1UL);
}

int a7r3_vis_trig_is_ready(void)
{
    return g_ready;
}

int a7r3_vis_trig_get_mode(void)
{
    return g_mode;
}

void a7r3_vis_trig_set_mode(int mode)
{
    int v = (g_ready && mode >= A7R3_VTRIG_MODE_OFF && mode < A7R3_VTRIG_MODE_COUNT)
            ? mode : A7R3_VTRIG_MODE_OFF;
    if (v == g_mode)
        return;
    g_mode = v;
    g_cfg_seq++;
    wake_worker();
    a7r3_log_hex("SDK_VTRIG_MODE=", (unsigned long)v);
}

int a7r3_vis_trig_get_sens(void)
{
    return g_sens;
}

void a7r3_vis_trig_set_sens(int sens)
{
    int v = (sens >= A7R3_VTRIG_SENS_LOW && sens < A7R3_VTRIG_SENS_COUNT)
            ? sens : A7R3_VTRIG_SENS_MID;
    if (v == g_sens)
        return;
    g_sens = v;
    g_cfg_seq++;
    wake_worker();
    a7r3_log_hex("SDK_VTRIG_SENS=", (unsigned long)v);
}

int a7r3_vis_trig_get_zone(void)
{
    return g_zone;
}

void a7r3_vis_trig_set_zone(int zone)
{
    int v = (zone >= A7R3_VTRIG_ZONE_FULL && zone < A7R3_VTRIG_ZONE_COUNT)
            ? zone : A7R3_VTRIG_ZONE_FULL;
    if (v == g_zone)
        return;
    g_zone = v;
    g_cfg_seq++;
    wake_worker();
    a7r3_log_hex("SDK_VTRIG_ZONE=", (unsigned long)v);
}

void a7r3_vis_trig_reset(void)
{
    a7r3_vis_trig_set_mode(A7R3_VTRIG_MODE_OFF);
    a7r3_vis_trig_set_sens(A7R3_VTRIG_SENS_MID);
    a7r3_vis_trig_set_zone(A7R3_VTRIG_ZONE_FULL);
}
