#include "a7r3_display_cal.h"
#include "a7r3_display_cal_font.h"
#include "a7r3_display_cal_math.h"
#include "a7r3_config.h"
#include "a7r3_lut_view.h"
#include "a7r3_menu_touch.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_draw_latin4.h"
#include "a7r3_i18n.h"
#include "a7r3_input.h"
#include "a7r3_sys.h"

/* CXD90045 VPH Rear LCD (PANEL=0) .data source templates & RTOS native commit
 * (A7R3 v3.10 av-cam.bin PA = VA - 0x60000000):
 *   - PA 0x04397B94: PANEL_TYPE (0 = Rear LCD, 1 = OLED EVF)
 *   - PA 0x04399A70: DIRTY_FLAG (0 in steady state)
 *   - PA 0x04399A74: APPLIED_SRC_SEL (nudge != SRC_SEL to trigger RTOS commit
 *     0x63A6F978 -> 0x63A54AF0 -> 0x63D6687C -> 0x63A6F390 -> 0x63A6F64C)
 *   - PA 0x04399A7C: SRC_SEL (active brightness/profile index 0..15)
 *   - PA 0x04399A8C: ACTIVE_SLOT (0 = Live View, 4 = MENU / Playback / USB)
 *
 * All 36 Rear LCD (PANEL=0) source templates (16 normal Slot 0 + 16 alt Slot 0
 * + 4 fixed Slot 1..4) sit inside one contiguous 36 KB region 0x04628000..0x04630FFF.
 * OLED EVF (PANEL=1) uses a separate template bank that is never touched,
 * guaranteeing zero EVF crosstalk without MMIO polling. */
#define VPH_PAGE_BYTES       4096u
#define VPH_MAP_SHARED       1

#define VPH_PANEL_PAGE_PA    0x04397000UL
#define VPH_PANEL_OFF        0xB94u

#define VPH_CTRL_PAGE_PA     0x04399000UL
#define VPH_DIRTY_OFF        0xA70u
#define VPH_APPLIED_OFF      0xA74u
#define VPH_SRC_OFF          0xA7Cu
#define VPH_SLOT_OFF         0xA8Cu

#define VPH_TPL_BASE_PA      0x04628000UL
#define VPH_TPL_MAP_BYTES    (9u * VPH_PAGE_BYTES) /* 0x04628000..0x04630FFF */
#define VPH_TPL_COUNT        36
#define VPH_TPL_SLOT4_IDX    35

/* Inside each 112-byte MTX template: Matrix A is 9 x u16 (11-bit signed Q2.9,
 * [R, G, B] order) at +0x2A..+0x3A.
 * Inside each 256-byte LUT template: 3 channels ([R, G, B]) at +0x00/+0x50/+0xA0,
 * each 33 x u16 (11-bit unsigned 0..2047). */
#define VPH_MTXA_OFF         0x2Au
#define VPH_LUT_CH_STRIDE    0x50u
#define VPH_LUT_NODES        33

#define VPH_SNAP_PATH_V4     "/tmp_bt/vph_lcd_stock4.bin"
#define VPH_SNAP_MAGIC_V4    0x56504834u /* "VPH4": 36 Rear LCD MTX+LUT baselines */

struct vph_tpl_stock {
    uint16_t mtx[9];
    uint16_t lut[3][VPH_LUT_NODES];
};

/* Byte offsets from VPH_TPL_BASE_PA (0x04628000) for all 36 PANEL=0 templates:
 *   [0..15]  Slot 0 Live View (F_E954 == 0, SRC 0..15)
 *   [16..31] Slot 0 Live View alt bank (F_E954 != 0, SRC 0..15)
 *   [32..35] Fixed Slot 1..4 (35 = Slot 4 MENU / Playback / USB) */
static const uint16_t k_lcd_mtx_off[VPH_TPL_COUNT] = {
    0x3F2Au, 0x3F9Au, 0x400Au, 0x407Au, 0x6746u, 0x67B6u, 0x70DAu, 0x714Au,
    0x71BAu, 0x792Au, 0x799Au, 0x52F2u, 0x7A0Au, 0x7A7Au, 0x7AEAu, 0x7B5Au,
    0x0CEEu, 0x659Cu, 0x0D5Eu, 0x0DCEu, 0x0E3Eu, 0x0EAEu, 0x0F1Eu, 0x6666u,
    0x0FFEu, 0x22A2u, 0x2312u, 0x2382u, 0x23F2u, 0x2462u, 0x24D2u, 0x2542u,
    0x0A8Cu, 0x0AFCu, 0x6926u, 0x645Cu,
};

static const uint16_t k_lcd_lut_off[VPH_TPL_COUNT] = {
    0x0888u, 0x722Au, 0x732Au, 0x742Au, 0x098Au, 0x752Au, 0x762Au, 0x772Au,
    0x782Au, 0x7BCAu, 0x0BEEu, 0x7CCAu, 0x7DCAu, 0x7ECAu, 0x7FCAu, 0x80CAu,
    0x13A2u, 0x14A2u, 0x15A2u, 0x16A2u, 0x17A2u, 0x574Cu, 0x18A2u, 0x584Cu,
    0x594Cu, 0x29AEu, 0x2AAEu, 0x2BAEu, 0x2CAEu, 0x2DAEu, 0x2EAEu, 0x2FAEu,
    0x6ABCu, 0x6BBCu, 0x69BCu, 0x0788u,
};

/* Sidebar geometry & timing */
#define DC_PANEL_W          168
#define DC_PANEL_H          416
#define DC_PANEL_Y          32
#define DC_SIDE_RIGHT_X     ((int)A7R3_FB_W - DC_PANEL_W)

#define LONG_PRESS_MS       450u
#define REP_DELAY_MS        320u
#define REP_INTERVAL_MS     90u
#define NAV_RING_SZ         16u /* power of 2 */

/* RGBA4444 sidebar palette */
#define COL_BG              A7R3_RGBA4444(1, 1, 2, 0xf)
#define COL_HDR_BG          A7R3_RGBA4444(2, 2, 3, 0xf)
#define COL_BORDER          A7R3_RGBA4444(4, 4, 5, 0xf)
#define COL_ROW_BG          A7R3_RGBA4444(2, 2, 3, 0xf)
#define COL_ROW_SEL         A7R3_RGBA4444(3, 3, 4, 0xf)
#define COL_ACCENT          A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf)
#define COL_ACCENT_DIM      A7R3_RGBA4444(7, 5, 1, 0xf)
#define COL_ORIG_BADGE      A7R3_RGBA4444(4, 0xd, 0xf, 0xf)
#define COL_TRACK           A7R3_RGBA4444(4, 4, 5, 0xf)
#define COL_TICK            A7R3_RGBA4444(8, 8, 9, 0xf)
#define COL_TEXT            A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf)
#define COL_DIM             A7R3_RGBA4444(9, 9, 0xa, 0xf)
#define COL_FILL_MUTED      A7R3_RGBA4444(9, 9, 0xa, 0xf)

/* Relative 3x3 correction matrices (Q2.9, 512 = 1.0) composed onto A7R3 factory LCD CCM */
static const int16_t g_rel_ccm[4][9] = {
    /* 1: 轻度去绿 */
    { 522,  -6,  -4,   -4, 492,  -2,   -4,  -6, 520 },
    /* 2: 暖白偏移 */
    { 532,   0,   0,    0, 504,   0,    0,   0, 480 },
    /* 3: 冷白偏移 */
    { 492,   0,   0,    0, 504,   0,    0,   0, 536 },
    /* 4: 轻度增艳 (row sums = 512 so neutral grays stay neutral) */
    { 548, -26, -10,  -12, 536, -12,  -10, -26, 548 },
};

/* Precomputed Q2.9 cos/sin for hue degrees -30..+30 (index = deg + 30) */
static const int16_t k_hue_cos[61] = {
     443,  448,  452,  456,  460,  464,  468,  471,  475,  478,
     481,  484,  487,  490,  492,  495,  497,  499,  501,  503,
     504,  506,  507,  508,  509,  510,  511,  511,  512,  512,
     512,  512,  512,  511,  511,  510,  509,  508,  507,  506,
     504,  503,  501,  499,  497,  495,  492,  490,  487,  484,
     481,  478,  475,  471,  468,  464,  460,  456,  452,  448,
     443,
};
static const int16_t k_hue_sin[61] = {
    -256, -248, -240, -232, -224, -216, -208, -200, -192, -183,
    -175, -167, -158, -150, -141, -133, -124, -115, -106,  -98,
     -89,  -80,  -71,  -62,  -54,  -45,  -36,  -27,  -18,   -9,
       0,    9,   18,   27,   36,   45,   54,   62,   71,   80,
      89,   98,  106,  115,  124,  133,  141,  150,  158,  167,
     175,  183,  192,  200,  208,  216,  224,  232,  240,  248,
     256,
};

static const uint8_t k_page_count[A7R3_DCAL_PAGE_COUNT] = { 7, 8 };
static const uint8_t k_page_first[A7R3_DCAL_PAGE_COUNT] = { 0, 7 };
static const char *const k_page_tab[A7R3_DCAL_PAGE_COUNT] = { "BASIC", "TONE" };

static int g_dcal_installed;
static int g_dcal_ready;
static volatile int g_preset;
static int g_params[A7R3_DCAL_PARAM_COUNT];
static volatile int g_compare_stock;
static int g_stock_saved;
static struct vph_tpl_stock g_stock_tpl[VPH_TPL_COUNT];
static uint16_t g_want_s0_mtx0;
static uint16_t g_want_s0_lut16;
static int g_tpl_dirty;
static int g_lut_modified;
static int g_commit_pending;
static uint32_t g_rearm_cnt;
static volatile unsigned g_dcal_lock;
static uint32_t g_last_panel = 0xFFFFFFFFu;
static uint32_t g_last_slot = 0xFFFFFFFFu;

/* Live sidebar UI state */
static volatile int g_view_open;
static int g_shortcut_mode = A7R3_DCAL_SHORTCUT_OFF;
static int g_side = A7R3_DCAL_SIDE_LEFT;
static int g_s1_exit = 1;
static int g_view_focus;
static int g_view_page;
static int g_page_focus;
static int g_pending_open_page = -1;
static int g_view_dirty;
static int g_snap_preset;
static int g_snap_params[A7R3_DCAL_PARAM_COUNT];
static struct a7r3_menu_exit_sm g_menu_exit;
static volatile int g_hold_down;
static volatile int g_hold_fired;
static volatile unsigned g_hold_start_ms;
static volatile unsigned g_hold_key;
static volatile unsigned g_short_reinject_key;
static volatile int g_req_s1_close;
static volatile int g_req_yield_close;
static volatile int g_yield_save_cfg;
static volatile unsigned g_yield_code;
static volatile unsigned g_nav_ring[NAV_RING_SZ];
static volatile unsigned g_nav_head;
static volatile unsigned g_nav_tail;
static volatile int g_rep_down;
static volatile unsigned g_rep_key;
static volatile unsigned g_rep_next_ms;

static uint16_t g_stage[DC_PANEL_W * DC_PANEL_H];

/* Sony libObj.so UpmWrapper native Auto-Power-Off lock (A7R3 v3.10, Thumb) */
#define LIBOBJ_UPM_GEN_ID    0x00c234afUL /* UpmWrapper::GenerateId(uint, uint*) */
#define LIBOBJ_UPM_SET_DAPO  0x00c2346dUL /* UpmWrapper::SetDisableAutoPowerOff(uint) */
#define LIBOBJ_UPM_CLR_DAPO  0x00c23441UL /* UpmWrapper::ClearDisableAutoPowerOff(uint) */
#define LIBOBJ_UPM_REL_ID    0x00c23499UL /* UpmWrapper::ReleaseId(uint) */
#define LIBOBJ_UPM_KIND_DCAL 0x37u
#define DC_APO_IDLE_MAX_MS   180000u /* release wake lock if idle in sidebar > 3 min */

typedef int (*upm_gen_id_fn)(uint32_t kind, uint32_t *out_id);
typedef int (*upm_id_fn)(uint32_t id);

static upm_gen_id_fn g_upm_gen_id;
static upm_id_fn     g_upm_set_dapo;
static upm_id_fn     g_upm_clr_dapo;
static upm_id_fn     g_upm_rel_id;
static uint32_t      g_upm_id;
static int           g_upm_has_id;
static int           g_upm_held;
static unsigned      g_view_act_ms;

static void dcal_upm_init(void)
{
    unsigned long obj_base = a7r3_mod_base("/libObj.so");

    g_upm_gen_id = NULL;
    g_upm_set_dapo = NULL;
    g_upm_clr_dapo = NULL;
    g_upm_rel_id = NULL;
    g_upm_id = 0u;
    g_upm_has_id = 0;
    g_upm_held = 0;
    if (!obj_base)
        return;
    if (!a7r3_pm_readable((const void *)(obj_base + 0x00c23440UL), 0x90u))
        return;
    g_upm_gen_id   = (upm_gen_id_fn)(uintptr_t)(obj_base + LIBOBJ_UPM_GEN_ID);
    g_upm_set_dapo = (upm_id_fn)(uintptr_t)(obj_base + LIBOBJ_UPM_SET_DAPO);
    g_upm_clr_dapo = (upm_id_fn)(uintptr_t)(obj_base + LIBOBJ_UPM_CLR_DAPO);
    g_upm_rel_id   = (upm_id_fn)(uintptr_t)(obj_base + LIBOBJ_UPM_REL_ID);
}

static void dcal_apo_hold(void)
{
    if (!g_upm_set_dapo)
        return;
    if (!g_upm_has_id && g_upm_gen_id) {
        uint32_t id = 0u;
        if (g_upm_gen_id(LIBOBJ_UPM_KIND_DCAL, &id) == 0 && id != 0u) {
            g_upm_id = id;
            g_upm_has_id = 1;
        }
    }
    if (g_upm_has_id && !g_upm_held) {
        if (g_upm_set_dapo(g_upm_id) == 0)
            g_upm_held = 1;
    }
}

static void dcal_apo_release(void)
{
    if (g_upm_has_id && g_upm_held && g_upm_clr_dapo) {
        (void)g_upm_clr_dapo(g_upm_id);
        g_upm_held = 0;
    }
}

static void dcal_upm_shutdown(void)
{
    dcal_apo_release();
    if (g_upm_has_id && g_upm_rel_id) {
        (void)g_upm_rel_id(g_upm_id);
        g_upm_has_id = 0;
        g_upm_id = 0u;
    }
    g_upm_gen_id = NULL;
    g_upm_set_dapo = NULL;
    g_upm_clr_dapo = NULL;
    g_upm_rel_id = NULL;
}

static int clamp_int(int v, int lo, int hi)
{
    if (v < lo) return lo;
    if (v > hi) return hi;
    return v;
}

static int32_t round_shift9(int32_t acc)
{
    return (acc >= 0) ? ((acc + 256) >> 9) : -((-acc + 256) >> 9);
}

static void dcal_lock_acquire(void)
{
    while (__sync_lock_test_and_set(&g_dcal_lock, 1u) != 0u)
        a7r3_nanosleep_ms(1u);
}

static void dcal_lock_release(void)
{
    __sync_lock_release(&g_dcal_lock);
}

static int open_dev_mem(void)
{
    int fd = a7r3_open("/dev/mem", A7R3_O_RDWR_SYNC, 0);
    if (fd < 0)
        fd = a7r3_open("/dev/mem", A7R3_O_RDWR, 0);
    return fd;
}

static uint32_t read_panel_type(int fd)
{
    void *m = a7r3_mmap2(NULL, VPH_PAGE_BYTES, A7R3_PROT_READ,
                         VPH_MAP_SHARED, fd, VPH_PANEL_PAGE_PA >> 12);
    uint32_t panel;

    if (!m)
        return 0xFFFFFFFFu;
    panel = *(const volatile uint32_t *)((const uint8_t *)m + VPH_PANEL_OFF);
    a7r3_munmap(m, VPH_PAGE_BYTES);
    return panel;
}

static int16_t unpack_s11(uint32_t u)
{
    u &= 0x7FFu;
    if (u & 0x400u)
        return (int16_t)((int32_t)u - 0x800);
    return (int16_t)u;
}

static uint16_t pack_s11(int16_t v)
{
    return (uint16_t)((uint16_t)v & 0x7FFu);
}

static void compose_ccm(const int16_t rel[9], const int16_t stk[9], int16_t out[9])
{
    int r, c;

    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) {
            int32_t acc = (int32_t)rel[r * 3 + 0] * (int32_t)stk[0 * 3 + c] +
                          (int32_t)rel[r * 3 + 1] * (int32_t)stk[1 * 3 + c] +
                          (int32_t)rel[r * 3 + 2] * (int32_t)stk[2 * 3 + c];
            out[r * 3 + c] = (int16_t)clamp_int((int)round_shift9(acc), -1024, 1023);
        }
    }
}

static void fix_row_sum_512(int16_t m[9])
{
    int r;
    for (r = 0; r < 3; r++) {
        int sum = (int)m[r * 3 + 0] + (int)m[r * 3 + 1] + (int)m[r * 3 + 2];
        m[r * 3 + r] = (int16_t)((int)m[r * 3 + r] + (512 - sum));
    }
}

static void build_manual_rel_ccm(int16_t out[9])
{
    static const int16_t lum[3] = { 109, 366, 37 };
    static const int16_t bmat[9] = {
         403, -366,  -37,
        -109,  146,  -37,
        -109, -366,  475
    };
    static const int16_t cmat[9] = {
        -109, -366,  475,
          73,   72, -145,
        -403,  366,   37
    };
    int temp  = clamp_int(g_params[A7R3_DCAL_PARAM_TEMP],  A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int tint  = clamp_int(g_params[A7R3_DCAL_PARAM_TINT],  A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int sat   = clamp_int(g_params[A7R3_DCAL_PARAM_SAT],   A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int hue   = clamp_int(g_params[A7R3_DCAL_PARAM_HUE],   A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int rgain = clamp_int(g_params[A7R3_DCAL_PARAM_RGAIN], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int ggain = clamp_int(g_params[A7R3_DCAL_PARAM_GGAIN], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int bgain = clamp_int(g_params[A7R3_DCAL_PARAM_BGAIN], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    int16_t m_sat[9], m_hue[9], m_wb[9], t1[9];
    int32_t s = 512 + 10 * sat;
    int32_t om = -10 * sat;
    int32_t cs = k_hue_cos[hue + 30];
    int32_t sn = k_hue_sin[hue + 30];
    int r, c;

    /* 1. Luminance-preserving saturation */
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) {
            int32_t v = round_shift9(om * (int32_t)lum[c]);
            if (r == c)
                v += s;
            m_sat[r * 3 + c] = (int16_t)v;
        }
    }
    fix_row_sum_512(m_sat);

    /* 2. Luminance-preserving hue rotation */
    for (r = 0; r < 3; r++) {
        for (c = 0; c < 3; c++) {
            int idx = r * 3 + c;
            int32_t v = (int32_t)lum[c] +
                        round_shift9(cs * (int32_t)bmat[idx]) +
                        round_shift9(sn * (int32_t)cmat[idx]);
            m_hue[idx] = (int16_t)v;
        }
    }
    fix_row_sum_512(m_hue);

    /* 3. White-balance & per-channel gain diagonal */
    for (r = 0; r < 9; r++)
        m_wb[r] = 0;
    m_wb[0] = (int16_t)clamp_int(512 + 3 * temp + 2 * tint + 3 * rgain, 320, 720);
    m_wb[4] = (int16_t)clamp_int(512 - 3 * tint + 3 * ggain,            320, 720);
    m_wb[8] = (int16_t)clamp_int(512 - 3 * temp + 2 * tint + 3 * bgain, 320, 720);

    compose_ccm(m_sat, m_hue, t1);
    compose_ccm(m_wb, t1, out);
}

static uint32_t fnv1a_bytes(const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    uint32_t h = 2166136261u;
    size_t i;

    for (i = 0; i < len; i++) {
        h ^= (uint32_t)p[i];
        h *= 16777619u;
    }
    return h;
}

static int read_full(int fd, void *buf, size_t len)
{
    uint8_t *p = (uint8_t *)buf;
    size_t done = 0;

    while (done < len) {
        long r = a7r3_read(fd, p + done, len - done);
        if (r <= 0)
            return 0;
        done += (size_t)r;
    }
    return 1;
}

static int write_full(int fd, const void *buf, size_t len)
{
    const uint8_t *p = (const uint8_t *)buf;
    size_t done = 0;

    while (done < len) {
        long w = a7r3_write(fd, p + done, len - done);
        if (w <= 0)
            return 0;
        done += (size_t)w;
    }
    return 1;
}

static int load_stock_snap_v4(void)
{
    uint32_t hdr[3];
    int fd = a7r3_open(VPH_SNAP_PATH_V4, A7R3_O_RDONLY, 0);
    int ok;

    if (fd < 0)
        return 0;
    ok = read_full(fd, hdr, sizeof(hdr));
    if (ok && hdr[0] == VPH_SNAP_MAGIC_V4 && hdr[1] == VPH_TPL_COUNT)
        ok = read_full(fd, g_stock_tpl, sizeof(g_stock_tpl));
    else
        ok = 0;
    a7r3_close(fd);
    if (!ok || fnv1a_bytes(g_stock_tpl, sizeof(g_stock_tpl)) != hdr[2])
        return 0;
    g_stock_saved = 1;
    return 1;
}

static void save_stock_snap_v4(void)
{
    uint32_t hdr[3];
    int fd;

    if (!g_stock_saved)
        return;
    hdr[0] = VPH_SNAP_MAGIC_V4;
    hdr[1] = VPH_TPL_COUNT;
    hdr[2] = fnv1a_bytes(g_stock_tpl, sizeof(g_stock_tpl));

    fd = a7r3_open(VPH_SNAP_PATH_V4, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
    if (fd >= 0) {
        if (write_full(fd, hdr, sizeof(hdr)))
            (void)write_full(fd, g_stock_tpl, sizeof(g_stock_tpl));
        a7r3_close(fd);
    }
}

static int is_tpl_region_sane(const uint8_t *tpl_base)
{
    /* Verify Slot 0 (SRC=6) and Slot 4 (MENU/Playback) look initialized in RTOS RAM. */
    static const int check_idx[2] = { 6, VPH_TPL_SLOT4_IDX };
    int k;

    for (k = 0; k < 2; k++) {
        int idx = check_idx[k];
        const volatile uint16_t *mtx = (const volatile uint16_t *)(tpl_base + k_lcd_mtx_off[idx] + VPH_MTXA_OFF);
        const volatile uint16_t *lut = (const volatile uint16_t *)(tpl_base + k_lcd_lut_off[idx]);
        uint16_t d0 = mtx[0], d4 = mtx[4], d8 = mtx[8];
        uint16_t mid = lut[16];

        if ((d0 == 0u && d4 == 0u && d8 == 0u) || (d0 == 0xFFFFu && d4 == 0xFFFFu))
            return 0;
        if (mid == 0u || mid > 2047u)
            return 0;
    }
    return 1;
}

static void capture_lcd_stock_locked(const uint8_t *tpl_base)
{
    int t, i, ch;

    for (t = 0; t < VPH_TPL_COUNT; t++) {
        const volatile uint16_t *mtx = (const volatile uint16_t *)(tpl_base + k_lcd_mtx_off[t] + VPH_MTXA_OFF);
        const uint8_t *lut_base = tpl_base + k_lcd_lut_off[t];

        for (i = 0; i < 9; i++)
            g_stock_tpl[t].mtx[i] = mtx[i];
        for (ch = 0; ch < 3; ch++) {
            const volatile uint16_t *chp = (const volatile uint16_t *)(lut_base + (unsigned)ch * VPH_LUT_CH_STRIDE);
            for (i = 0; i < VPH_LUT_NODES; i++)
                g_stock_tpl[t].lut[ch][i] = chp[i];
        }
    }
    g_stock_saved = 1;
    save_stock_snap_v4();
}

static void log_stock_summary_once(void)
{
    static int logged;
    if (logged || !g_stock_saved)
        return;
    logged = 1;
    a7r3_log_hex("SDK_DCAL_S0_M0=", (unsigned long)g_stock_tpl[6].mtx[0]);
    a7r3_log_hex("SDK_DCAL_S0_L16=", (unsigned long)g_stock_tpl[6].lut[0][16]);
    a7r3_log_hex("SDK_DCAL_S4_L16=", (unsigned long)g_stock_tpl[VPH_TPL_SLOT4_IDX].lut[0][16]);
}

static int tone_is_active(int eff_preset)
{
    if (eff_preset != A7R3_DCAL_PRESET_CUSTOM)
        return 0;
    return (g_params[A7R3_DCAL_PARAM_GAMMA] != 0 ||
            g_params[A7R3_DCAL_PARAM_CONTRAST] != 0 ||
            g_params[A7R3_DCAL_PARAM_BRIGHT] != 0 ||
            g_params[A7R3_DCAL_PARAM_BLACK] != 0 ||
            g_params[A7R3_DCAL_PARAM_WHITE] != 0 ||
            g_params[A7R3_DCAL_PARAM_GAMMA_R] != 0 ||
            g_params[A7R3_DCAL_PARAM_GAMMA_G] != 0 ||
            g_params[A7R3_DCAL_PARAM_GAMMA_B] != 0);
}

static void trigger_rtos_commit_locked(int fd, uint8_t *ctrl_page, int wait_dirty)
{
    uint32_t panel = read_panel_type(fd);
    volatile uint32_t *p_dirty   = (volatile uint32_t *)(ctrl_page + VPH_DIRTY_OFF);
    volatile uint32_t *p_applied = (volatile uint32_t *)(ctrl_page + VPH_APPLIED_OFF);
    volatile uint32_t *p_src     = (volatile uint32_t *)(ctrl_page + VPH_SRC_OFF);
    uint32_t dirty, src;

    if (panel != 0u) {
        /* OLED EVF (or non-LCD) is active: Rear LCD templates are already updated
         * in RAM and will be loaded natively by RTOS upon returning to Rear LCD. */
        g_commit_pending = 0;
        return;
    }

    dirty = *p_dirty;
    if (wait_dirty && dirty != 0u) {
        int tries;
        for (tries = 0; tries < 15 && dirty != 0u; tries++) {
            a7r3_nanosleep_ms(20u);
            dirty = *p_dirty;
        }
    }

    src = *p_src;
    if (dirty == 0u && src <= 15u) {
        *p_applied = (src == 0u) ? 1u : 0u;
        a7r3_dsb();
        g_commit_pending = 0;
    } else {
        g_commit_pending = 1;
    }
}

static int apply_current_locked(int force_lut_write, int wait_dirty)
{
    int fd;
    uint8_t *tpl_base;
    uint8_t *ctrl_page;
    int eff_preset = g_compare_stock ? A7R3_DCAL_PRESET_STOCK : g_preset;
    int want_tone = tone_is_active(eff_preset);
    int write_lut = want_tone || g_lut_modified || force_lut_write;
    int16_t m_rel[9];
    int use_rel = 0;
    int gamma = 0, contrast = 0, bright = 0, black = 0, white = 0;
    int ch_gamma[3] = { 0, 0, 0 };
    int t, i, ch;

    if (!g_stock_saved)
        return -4;

    /* Avoid unnecessary RTOS RAM writes & commit nudges when already at stock. */
    if (eff_preset <= A7R3_DCAL_PRESET_STOCK && !g_tpl_dirty && !force_lut_write)
        return 0;

    if (eff_preset == A7R3_DCAL_PRESET_CUSTOM) {
        build_manual_rel_ccm(m_rel);
        use_rel = 1;
    } else if (eff_preset >= 1 && eff_preset <= 4) {
        for (i = 0; i < 9; i++)
            m_rel[i] = g_rel_ccm[eff_preset - 1][i];
        use_rel = 1;
    }

    if (want_tone) {
        gamma    = clamp_int(g_params[A7R3_DCAL_PARAM_GAMMA],    A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        contrast = clamp_int(g_params[A7R3_DCAL_PARAM_CONTRAST], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        bright   = clamp_int(g_params[A7R3_DCAL_PARAM_BRIGHT],   A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        black    = clamp_int(g_params[A7R3_DCAL_PARAM_BLACK],    A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        white    = clamp_int(g_params[A7R3_DCAL_PARAM_WHITE],    A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        ch_gamma[0] = clamp_int(g_params[A7R3_DCAL_PARAM_GAMMA_R], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        ch_gamma[1] = clamp_int(g_params[A7R3_DCAL_PARAM_GAMMA_G], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        ch_gamma[2] = clamp_int(g_params[A7R3_DCAL_PARAM_GAMMA_B], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
    }

    fd = open_dev_mem();
    if (fd < 0)
        return -1;

    tpl_base = (uint8_t *)a7r3_mmap2(NULL, VPH_TPL_MAP_BYTES,
                                     A7R3_PROT_READ | A7R3_PROT_WRITE,
                                     VPH_MAP_SHARED, fd,
                                     VPH_TPL_BASE_PA >> 12);
    if (!tpl_base) {
        a7r3_close(fd);
        return -2;
    }

    ctrl_page = (uint8_t *)a7r3_mmap2(NULL, VPH_PAGE_BYTES,
                                      A7R3_PROT_READ | A7R3_PROT_WRITE,
                                      VPH_MAP_SHARED, fd,
                                      VPH_CTRL_PAGE_PA >> 12);
    if (!ctrl_page) {
        a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
        a7r3_close(fd);
        return -3;
    }

    /* Update all 36 Rear LCD (PANEL=0) .data source templates in RTOS RAM.
     * Hardware Matrix A (0xF3445300) is COLUMN-MAJOR in verified [R, G, B] order:
     *   mtx[0..2] = R_in -> [R_out, G_out, B_out]
     *   mtx[3..5] = G_in -> [R_out, G_out, B_out]
     *   mtx[6..8] = B_in -> [R_out, G_out, B_out]
     * Therefore row-major m_out[r*3 + c] maps to hardware mtx_w[c*3 + r]. */
    for (t = 0; t < VPH_TPL_COUNT; t++) {
        volatile uint16_t *mtx_dst = (volatile uint16_t *)(tpl_base + k_lcd_mtx_off[t] + VPH_MTXA_OFF);
        uint16_t mtx_w[9];

        if (eff_preset <= A7R3_DCAL_PRESET_STOCK) {
            for (i = 0; i < 9; i++)
                mtx_w[i] = g_stock_tpl[t].mtx[i];
        } else if (eff_preset == A7R3_DCAL_PRESET_RED) {
            /* Astrophotography night-vision red mode in column-major [R, G, B]:
             * R_out = (109*R + 366*G + 37*B) / 512, G_out = 0, B_out = 0. */
            mtx_w[0] = pack_s11(109); mtx_w[1] = 0u; mtx_w[2] = 0u;
            mtx_w[3] = pack_s11(366); mtx_w[4] = 0u; mtx_w[5] = 0u;
            mtx_w[6] = pack_s11(37);  mtx_w[7] = 0u; mtx_w[8] = 0u;
        } else if (use_rel) {
            int16_t m_stk[9], m_out[9];
            int r, c;
            for (r = 0; r < 3; r++) {
                for (c = 0; c < 3; c++)
                    m_stk[r * 3 + c] = unpack_s11(g_stock_tpl[t].mtx[c * 3 + r]);
            }
            compose_ccm(m_rel, m_stk, m_out);
            for (r = 0; r < 3; r++) {
                for (c = 0; c < 3; c++)
                    mtx_w[c * 3 + r] = pack_s11(m_out[r * 3 + c]);
            }
        } else {
            for (i = 0; i < 9; i++)
                mtx_w[i] = g_stock_tpl[t].mtx[i];
        }

        for (i = 0; i < 9; i++)
            mtx_dst[i] = mtx_w[i];
        if (t == 6)
            g_want_s0_mtx0 = mtx_w[0];

        if (write_lut) {
            uint8_t *lut_base = tpl_base + k_lcd_lut_off[t];
            for (ch = 0; ch < 3; ch++) {
                volatile uint16_t *ch_dst = (volatile uint16_t *)(lut_base + (unsigned)ch * VPH_LUT_CH_STRIDE);
                if (!want_tone) {
                    for (i = 0; i < VPH_LUT_NODES; i++)
                        ch_dst[i] = g_stock_tpl[t].lut[ch][i];
                } else {
                    for (i = 0; i < VPH_LUT_NODES; i++) {
                        uint32_t v0 = (uint32_t)(g_stock_tpl[t].lut[ch][i] & 0x7FFu);
                        int32_t q, y;
                        int outv;

                        /* Preserve zero sentinel endpoint on templates leaving node 32 = 0 (e.g. Slot 0). */
                        if (i == VPH_LUT_NODES - 1 && v0 == 0u) {
                            ch_dst[i] = 0u;
                            continue;
                        }
                        q = (int32_t)((v0 * 65536u + 1023u) / 2047u);
                        y = dc_tone_point(q, gamma, ch_gamma[ch], contrast, bright, black, white);
                        outv = clamp_int((int)((y * 2047 + 32768) >> 16), 0, 2047);
                        ch_dst[i] = (uint16_t)outv;
                    }
                }
            }
        }
        if (t == 6) {
            if (!want_tone)
                g_want_s0_lut16 = g_stock_tpl[6].lut[0][16];
            else
                g_want_s0_lut16 = *(const volatile uint16_t *)(tpl_base + k_lcd_lut_off[6] + 16u * sizeof(uint16_t));
        }
    }
    a7r3_dsb();
    g_tpl_dirty = (eff_preset > A7R3_DCAL_PRESET_STOCK) ? 1 : 0;
    g_lut_modified = want_tone;

    trigger_rtos_commit_locked(fd, ctrl_page, wait_dirty);

    a7r3_munmap(ctrl_page, VPH_PAGE_BYTES);
    a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
    a7r3_close(fd);
    return 0;
}

/* =========================================================================
 * 1/4-Screen Live Calibration Sidebar (168x416 @ Left x=0 / Right x=472)
 * ========================================================================= */

static const struct dc_glyph *const k_row_glyphs[A7R3_DCAL_PARAM_COUNT] = {
    &DC_GLYPH_TEMP,
    &DC_GLYPH_TINT,
    &DC_GLYPH_SAT,
    &DC_GLYPH_HUE,
    &DC_GLYPH_RGAIN,
    &DC_GLYPH_GGAIN,
    &DC_GLYPH_BGAIN,
    &DC_GLYPH_GAMMA,
    &DC_GLYPH_CONTRAST,
    &DC_GLYPH_BRIGHT,
    &DC_GLYPH_BLACK,
    &DC_GLYPH_WHITE,
    &DC_GLYPH_GAMMA_R,
    &DC_GLYPH_GAMMA_G,
    &DC_GLYPH_GAMMA_B,
};

static const enum a7r3_msg_id k_row_msg_ids[A7R3_DCAL_PARAM_COUNT] = {
    MSG_DCAL_TEMP,
    MSG_DCAL_TINT,
    MSG_DCAL_SAT,
    MSG_DCAL_HUE,
    MSG_DCAL_RGAIN,
    MSG_DCAL_GGAIN,
    MSG_DCAL_BGAIN,
    MSG_DCAL_GAMMA,
    MSG_DCAL_CONTRAST,
    MSG_DCAL_BRIGHT,
    MSG_DCAL_BLACK,
    MSG_DCAL_WHITE,
    MSG_DCAL_RGAMMA,
    MSG_DCAL_GGAMMA,
    MSG_DCAL_BGAMMA,
};

static int str_len_max(const char *s, int limit)
{
    int n = 0;
    if (!s)
        return 0;
    while (s[n] && n < limit)
        n++;
    return n;
}

static int param_is_gamma(int param)
{
    return (param == A7R3_DCAL_PARAM_GAMMA ||
            param == A7R3_DCAL_PARAM_GAMMA_R ||
            param == A7R3_DCAL_PARAM_GAMMA_G ||
            param == A7R3_DCAL_PARAM_GAMMA_B);
}

/* Format sidebar value: gamma family shows exponent 0.70..1.30, others signed integer. */
static void format_param_value(int param, int val, char *buf)
{
    int k = 0;

    if (param_is_gamma(param)) {
        int h = 100 + val;
        if (h < 0) h = 0;
        buf[k++] = (char)('0' + (h / 100));
        buf[k++] = '.';
        buf[k++] = (char)('0' + ((h / 10) % 10));
        buf[k++] = (char)('0' + (h % 10));
        buf[k] = '\0';
        return;
    }
    if (val < 0) {
        buf[k++] = '-';
        val = -val;
    } else if (val > 0) {
        buf[k++] = '+';
    }
    if (val >= 10) {
        buf[k++] = (char)('0' + (val / 10) % 10);
        buf[k++] = (char)('0' + (val % 10));
    } else {
        buf[k++] = (char)('0' + val);
    }
    buf[k] = '\0';
}

static void draw_glyph(int x, int y, const struct dc_glyph *g, uint16_t color)
{
    a7r3_draw_alpha4_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                       x, y, (int)g->w, (int)g->h, g->alpha4, color);
}

static void draw_right_ascii(int right_x, int y, const char *s, uint16_t color, int scale)
{
    int len = str_len_max(s, 32);
    int px_w = (len > 0) ? (len * 6 * scale - scale) : 0;
    a7r3_draw_text_ascii_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                           right_x - px_w, y, s, color, scale);
}

static void render_and_present(void)
{
    int i, px_x, page, nrows;
    int is_en = (a7r3_i18n_get_lang() == A7R3_LANG_EN);
    const char *badge;
    uint16_t badge_col;

    a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                          0, 0, DC_PANEL_W, DC_PANEL_H, COL_BG);

    /* Header */
    a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                          0, 0, DC_PANEL_W, 30, COL_HDR_BG);
    a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                          0, 30, DC_PANEL_W, 1, COL_BORDER);
    if (is_en) {
        a7r3_l4_draw_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                       10, 20, &g_a7r3_l4_title_15b, a7r3_tr(MSG_DCAL_TITLE), COL_TEXT);
    } else {
        draw_glyph(10, 5, &DC_GLYPH_TITLE, COL_TEXT);
    }

    if (g_compare_stock) {
        badge = "ORIG";
        badge_col = COL_ORIG_BADGE;
    } else if (g_page_focus) {
        badge = "PAGE";
        badge_col = COL_ACCENT;
    } else if (g_preset == A7R3_DCAL_PRESET_RED) {
        badge = "ASTRO";
        badge_col = COL_ACCENT;
    } else if (g_preset == A7R3_DCAL_PRESET_CUSTOM) {
        badge = "CUSTOM";
        badge_col = COL_ACCENT;
    } else if (g_preset == A7R3_DCAL_PRESET_STOCK) {
        badge = "STOCK";
        badge_col = COL_DIM;
    } else {
        badge = "PRESET";
        badge_col = COL_ACCENT;
    }
    draw_right_ascii(DC_PANEL_W - 10, 11, badge, badge_col, 1);

    /* Page tabs row */
    page = clamp_int(g_view_page, 0, A7R3_DCAL_PAGE_COUNT - 1);
    for (i = 0; i < A7R3_DCAL_PAGE_COUNT; i++) {
        int tw = (DC_PANEL_W - 8 - (A7R3_DCAL_PAGE_COUNT - 1) * 2) / A7R3_DCAL_PAGE_COUNT;
        int tx = 4 + i * (tw + 2);
        int ty = 34;
        int th = 16;
        int tlen = str_len_max(k_page_tab[i], 8);
        int ttext_x = tx + (tw - (tlen * 6 - 1)) / 2;
        uint16_t bg = (i == page) ? (g_page_focus ? COL_ROW_SEL : COL_ACCENT_DIM) : COL_ROW_BG;
        uint16_t fg = (i == page) ? (g_page_focus ? COL_ACCENT : COL_TEXT) : COL_DIM;
        uint16_t bd = (g_page_focus && i == page) ? COL_ACCENT : COL_BORDER;

        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              tx, ty, tw, th, bg);
        a7r3_draw_stroke_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                tx, ty, tw, th, 1, bd);
        a7r3_draw_text_ascii_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                               ttext_x, ty + 5, k_page_tab[i], fg, 1);
    }

    /* Parameter rows (<= 8 per page) */
    nrows = (int)k_page_count[page];
    for (i = 0; i < nrows; i++) {
        const int rx = 6;
        const int rw = DC_PANEL_W - 12; /* 156 */
        const int rh = 37;
        const int ry = 54 + i * 41;
        const int bar_x = 10;
        const int bar_w = 148;
        const int bar_y = ry + 25;
        const int bar_h = 6;
        const int cx = bar_x + 74;
        int param = (int)k_page_first[page] + i;
        int sel = (!g_page_focus && g_view_focus == i);
        int val = clamp_int(g_params[param], A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
        uint16_t bg = sel ? COL_ROW_SEL : COL_ROW_BG;
        uint16_t fg = sel ? COL_ACCENT : COL_TEXT;
        uint16_t fill_col = sel ? COL_ACCENT : COL_FILL_MUTED;
        char vbuf[8];

        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              rx, ry, rw, rh, bg);
        if (sel) {
            a7r3_draw_stroke_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                    rx, ry, rw, rh, 1, COL_ACCENT);
            a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                  rx, ry, 3, rh, COL_ACCENT);
        } else {
            a7r3_draw_stroke_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                    rx, ry, rw, rh, 1, COL_BORDER);
        }

        if (is_en) {
            a7r3_l4_draw_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                           10, ry + 17, &g_a7r3_l4_body_13r,
                           a7r3_tr(k_row_msg_ids[param]), fg);
        } else {
            draw_glyph(10, ry + 5, k_row_glyphs[param], fg);
        }
        format_param_value(param, val, vbuf);
        draw_right_ascii(DC_PANEL_W - 10, ry + 6, vbuf, fg, 2);

        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              bar_x, bar_y, bar_w, bar_h, COL_TRACK);
        if (val != 0) {
            int off = ((val < 0 ? -val : val) * 74 + 15) / 30;
            if (val < 0) {
                a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                      cx - off, bar_y, off, bar_h, fill_col);
            } else {
                a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                      cx, bar_y, off, bar_h, fill_col);
            }
        } else {
            a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                  cx - 2, bar_y, 4, bar_h, fill_col);
        }
        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              cx - 1, bar_y - 2, 2, bar_h + 4, COL_TICK);
    }

    /* Footer hint */
    a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                          0, 389, DC_PANEL_W, 1, COL_BORDER);
    if (is_en) {
        a7r3_l4_draw_centered_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                                DC_PANEL_W / 2, 402, &g_a7r3_l4_ui_11s,
                                a7r3_tr(MSG_DCAL_HINT), COL_DIM);
    } else {
        draw_glyph((DC_PANEL_W - (int)DC_GLYPH_HINT.w) >> 1, 396, &DC_GLYPH_HINT, COL_DIM);
    }

    /* Outer border & live-view side gold accent edge */
    a7r3_draw_stroke_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                            0, 0, DC_PANEL_W, DC_PANEL_H, 1, COL_BORDER);
    if (g_side == A7R3_DCAL_SIDE_RIGHT) {
        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              0, 0, 2, DC_PANEL_H, COL_ACCENT_DIM);
        px_x = DC_SIDE_RIGHT_X;
    } else {
        a7r3_draw_fill_rect_s(g_stage, DC_PANEL_W, DC_PANEL_W, DC_PANEL_H,
                              DC_PANEL_W - 2, 0, 2, DC_PANEL_H, COL_ACCENT_DIM);
        px_x = 0;
    }

    a7r3_fb_panel_set(px_x, DC_PANEL_Y, DC_PANEL_W, DC_PANEL_H, g_stage);
}

static void push_nav_key(unsigned code)
{
    unsigned head = g_nav_head;
    unsigned next = (head + 1u) & (NAV_RING_SZ - 1u);
    if (next == g_nav_tail)
        return;
    g_nav_ring[head] = code;
    a7r3_dsb();
    g_nav_head = next;
    a7r3_dsb();
}

static int dcal_panel_cb(unsigned code, unsigned status)
{
    if (!g_dcal_ready)
        return 0;

    if (g_view_open) {
        if (g_hold_down && code == g_hold_key && status == 0u) {
            g_hold_down = 0;
            g_hold_fired = 0;
            a7r3_dsb();
            return 1;
        }

        if (code == A7R3_KEY_S1 || code == A7R3_KEY_REMOTE_S1 ||
            code == A7R3_KEY_S2 || code == A7R3_KEY_REMOTE_S2) {
            if (status == 1u && g_s1_exit) {
                g_yield_code = code;
                a7r3_display_cal_view_force_close(1);
            }
            return 0; /* always pass shutter press/release through to Sony */
        }

        if (code == A7R3_KEY_UP || code == A7R3_KEY_DOWN ||
            code == A7R3_KEY_LEFT || code == A7R3_KEY_RIGHT ||
            code == A7R3_KEY_ENTER || code == A7R3_KEY_MENU ||
            code == A7R3_KEY_FN) {
            if (status == 1u) {
                push_nav_key(code);
                if (code == A7R3_KEY_UP || code == A7R3_KEY_DOWN ||
                    code == A7R3_KEY_LEFT || code == A7R3_KEY_RIGHT) {
                    unsigned now = a7r3_now_ms();
                    g_rep_key = code;
                    g_rep_next_ms = now + REP_DELAY_MS;
                    a7r3_dsb();
                    g_rep_down = 1;
                    a7r3_dsb();
                }
            } else if (status == 0u && code == g_rep_key) {
                g_rep_down = 0;
                g_rep_key = 0u;
                a7r3_dsb();
            }
            return 1;
        }

        if (a7r3_input_is_passive_sensor(code) ||
            code == A7R3_KEY_EV_DIAL1 || code == A7R3_KEY_EV_DIAL2)
            return 0;

        /* Auto-yield immediately on EVF/LCD switch, power off, mode dial, playback, etc. */
        g_yield_code = code;
        a7r3_display_cal_view_force_close(1);
        return 0;
    }

    if (a7r3_lut_view_is_open() || a7r3_menu_touch_menu_open() || a7r3_fb_panel_is_active())
        return 0;

    if (!a7r3_input_match_shortcut(g_shortcut_mode, code))
        return 0;

    if (status == 1u) {
        if (!g_hold_down) {
            g_hold_start_ms = a7r3_now_ms();
            g_hold_fired = 0;
            g_hold_key = code;
            a7r3_dsb();
            g_hold_down = 1;
            a7r3_dsb();
        }
        return 1;
    }

    if (status == 0u && g_hold_down && code == g_hold_key) {
        g_hold_down = 0;
        a7r3_dsb();
        if (!g_hold_fired) {
            g_short_reinject_key = g_hold_key;
            a7r3_dsb();
        }
        return 1;
    }

    return 0;
}

static void open_view(void)
{
    int i;

    if (!g_dcal_ready || g_view_open || a7r3_lut_view_is_open() ||
        a7r3_fb_panel_is_active())
        return;

    dcal_lock_acquire();
    g_snap_preset = g_preset;
    for (i = 0; i < A7R3_DCAL_PARAM_COUNT; i++)
        g_snap_params[i] = g_params[i];
    g_compare_stock = 0;
    dcal_lock_release();

    if (g_pending_open_page >= 0) {
        g_view_page = clamp_int(g_pending_open_page, 0, A7R3_DCAL_PAGE_COUNT - 1);
        g_pending_open_page = -1;
    }
    g_view_page = clamp_int(g_view_page, 0, A7R3_DCAL_PAGE_COUNT - 1);
    g_view_focus = 0;
    g_page_focus = 0;
    g_nav_head = g_nav_tail;
    g_rep_down = 0;
    g_rep_key = 0u;
    g_req_s1_close = 0;
    g_req_yield_close = 0;
    g_yield_code = 0u;
    g_view_dirty = 0;
    g_view_act_ms = a7r3_now_ms();
    g_view_open = 1;
    a7r3_dsb();

    dcal_apo_hold();
    render_and_present();
    a7r3_log_hex("SDK_DCAL_VIEW_OPEN=", (unsigned long)g_preset);
}

static void close_view(int commit)
{
    int i;

    if (g_req_yield_close) {
        unsigned yc = g_yield_code;
        int save = g_yield_save_cfg;
        g_req_yield_close = 0;
        g_yield_code = 0u;
        a7r3_dsb();
        dcal_apo_release();
        if (g_compare_stock) {
            dcal_lock_acquire();
            g_compare_stock = 0;
            (void)apply_current_locked(0, 0);
            dcal_lock_release();
        }
        if (save)
            a7r3_config_mark_dirty();
        a7r3_log_hex("SDK_DCAL_VIEW_YIELD=", (unsigned long)yc);
    }

    if (!g_view_open)
        return;

    g_view_open = 0;
    g_rep_down = 0;
    g_rep_key = 0u;
    g_req_s1_close = 0;
    g_req_yield_close = 0;
    g_yield_code = 0u;
    g_view_dirty = 0;
    g_nav_head = g_nav_tail;
    a7r3_dsb();

    dcal_apo_release();
    a7r3_fb_panel_hide();

    dcal_lock_acquire();
    g_compare_stock = 0;
    if (!commit) {
        g_preset = g_snap_preset;
        for (i = 0; i < A7R3_DCAL_PARAM_COUNT; i++)
            g_params[i] = g_snap_params[i];
    }
    (void)apply_current_locked(0, 0);
    dcal_lock_release();

    if (commit)
        a7r3_config_mark_dirty();

    a7r3_log_hex(commit ? "SDK_DCAL_VIEW_OK=" : "SDK_DCAL_VIEW_CANCEL=",
                 (unsigned long)g_preset);
}

static void handle_view_key(unsigned code)
{
    int nv, nrows, page, param;

    if (g_req_yield_close) {
        unsigned yc = g_yield_code;
        int save = g_yield_save_cfg;
        g_req_yield_close = 0;
        g_yield_code = 0u;
        a7r3_dsb();
        dcal_apo_release();
        if (g_compare_stock) {
            dcal_lock_acquire();
            g_compare_stock = 0;
            (void)apply_current_locked(0, 0);
            dcal_lock_release();
        }
        if (save)
            a7r3_config_mark_dirty();
        a7r3_log_hex("SDK_DCAL_VIEW_YIELD=", (unsigned long)yc);
    }

    if (!g_view_open)
        return;

    g_view_act_ms = a7r3_now_ms();
    if (!g_upm_held)
        dcal_apo_hold();

    page = clamp_int(g_view_page, 0, A7R3_DCAL_PAGE_COUNT - 1);
    nrows = (int)k_page_count[page];

    switch (code) {
    case A7R3_KEY_UP:
        if (g_page_focus) {
            /* stay on page selector so held UP does not bounce back into rows */
        } else if (g_view_focus <= 0) {
            g_page_focus = 1;
            g_view_dirty = 1;
        } else {
            g_view_focus--;
            g_view_dirty = 1;
        }
        break;

    case A7R3_KEY_DOWN:
        if (g_page_focus) {
            g_page_focus = 0;
            g_view_focus = 0;
            g_view_dirty = 1;
        } else {
            g_view_focus = (g_view_focus + 1 >= nrows) ? 0 : (g_view_focus + 1);
            g_view_dirty = 1;
        }
        break;

    case A7R3_KEY_LEFT:
    case A7R3_KEY_RIGHT:
        if (g_page_focus) {
            int np = page + ((code == A7R3_KEY_RIGHT) ? 1 : -1);
            if (np < 0) np = A7R3_DCAL_PAGE_COUNT - 1;
            if (np >= A7R3_DCAL_PAGE_COUNT) np = 0;
            g_view_page = np;
            g_view_focus = 0;
            g_view_dirty = 1;
        } else {
            param = (int)k_page_first[page] + g_view_focus;
            nv = g_params[param] + (code == A7R3_KEY_RIGHT ? 1 : -1);
            nv = clamp_int(nv, A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);
            if (nv != g_params[param] ||
                g_preset != A7R3_DCAL_PRESET_CUSTOM || g_compare_stock) {
                a7r3_display_cal_set_param(param, nv);
                g_view_dirty = 1;
            }
        }
        break;

    case A7R3_KEY_FN:
        dcal_lock_acquire();
        g_compare_stock = g_compare_stock ? 0 : 1;
        (void)apply_current_locked(0, 0);
        dcal_lock_release();
        g_view_dirty = 1;
        break;

    case A7R3_KEY_ENTER:
        if (g_page_focus) {
            g_page_focus = 0;
            g_view_focus = 0;
            g_view_dirty = 1;
        } else {
            close_view(1);
        }
        break;

    case A7R3_KEY_MENU:
        close_view(0);
        break;

    default:
        break;
    }
}

/* =========================================================================
 * Public API
 * ========================================================================= */

int a7r3_display_cal_install(void)
{
    int fd, i;
    uint32_t panel, slot;
    uint8_t *tpl_base;
    uint8_t *ctrl_page;

    if (g_dcal_installed)
        return g_dcal_ready ? 0 : -1;

    g_dcal_installed = 1;
    g_dcal_ready = 0;
    g_preset = A7R3_DCAL_PRESET_STOCK;
    g_compare_stock = 0;
    g_view_open = 0;
    g_view_page = 0;
    g_page_focus = 0;
    g_pending_open_page = -1;
    a7r3_menu_exit_cancel(&g_menu_exit);
    g_hold_down = 0;
    g_hold_fired = 0;
    g_short_reinject_key = 0u;
    g_req_s1_close = 0;
    g_req_yield_close = 0;
    g_yield_code = 0u;
    g_rep_down = 0;
    g_rep_key = 0u;
    g_nav_head = 0u;
    g_nav_tail = 0u;
    g_rearm_cnt = 0u;
    g_stock_saved = 0;
    g_want_s0_mtx0 = 0u;
    g_want_s0_lut16 = 0u;
    g_tpl_dirty = 0;
    g_lut_modified = 0;
    g_commit_pending = 0;
    for (i = 0; i < A7R3_DCAL_PARAM_COUNT; i++)
        g_params[i] = 0;

    dcal_lock_acquire();
    fd = open_dev_mem();
    if (fd < 0) {
        dcal_lock_release();
        a7r3_log_str("SDK_DCAL_READY=0 (devmem)\n");
        return -1;
    }

    tpl_base = (uint8_t *)a7r3_mmap2(NULL, VPH_TPL_MAP_BYTES,
                                     A7R3_PROT_READ, VPH_MAP_SHARED,
                                     fd, VPH_TPL_BASE_PA >> 12);
    if (!tpl_base) {
        a7r3_close(fd);
        dcal_lock_release();
        a7r3_log_str("SDK_DCAL_READY=0 (tpl_mmap)\n");
        return -1;
    }

    ctrl_page = (uint8_t *)a7r3_mmap2(NULL, VPH_PAGE_BYTES,
                                      A7R3_PROT_READ, VPH_MAP_SHARED,
                                      fd, VPH_CTRL_PAGE_PA >> 12);
    if (!ctrl_page) {
        a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
        a7r3_close(fd);
        dcal_lock_release();
        a7r3_log_str("SDK_DCAL_READY=0 (ctrl_mmap)\n");
        return -1;
    }

    panel = read_panel_type(fd);
    slot = *(const volatile uint32_t *)(ctrl_page + VPH_SLOT_OFF);
    g_last_panel = panel;
    g_last_slot = slot;
    a7r3_log_hex("SDK_DCAL_PANEL=", (unsigned long)panel);
    a7r3_log_hex("SDK_DCAL_SLOT=", (unsigned long)slot);

    /* Load persisted VPH4 36-template Rear LCD baseline, or capture directly from
     * RTOS RAM (always populated for PANEL=0 regardless of active LCD/EVF state). */
    if (!load_stock_snap_v4()) {
        if (!is_tpl_region_sane(tpl_base)) {
            a7r3_munmap(ctrl_page, VPH_PAGE_BYTES);
            a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
            a7r3_close(fd);
            dcal_lock_release();
            a7r3_log_str("SDK_DCAL_READY=0 (tpl_insane)\n");
            return -1;
        }
        capture_lcd_stock_locked(tpl_base);
    }
    log_stock_summary_once();

    a7r3_munmap(ctrl_page, VPH_PAGE_BYTES);
    a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
    a7r3_close(fd);
    dcal_upm_init();
    g_dcal_ready = 1;
    dcal_lock_release();

    a7r3_input_set_panel_cb(dcal_panel_cb);

    a7r3_log_hex("SDK_DCAL_READY=", 1UL);
    return 0;
}

void a7r3_display_cal_remove(void)
{
    int i;

    if (!g_dcal_installed)
        return;

    a7r3_input_set_panel_cb(NULL);
    a7r3_menu_exit_cancel(&g_menu_exit);
    g_hold_down = 0;
    g_hold_fired = 0;
    g_short_reinject_key = 0u;
    g_req_s1_close = 0;
    g_req_yield_close = 0;
    g_yield_code = 0u;
    g_rep_down = 0;
    g_rep_key = 0u;
    if (g_view_open) {
        g_view_open = 0;
        a7r3_fb_panel_hide();
        a7r3_nanosleep_ms(60u);
    }
    dcal_upm_shutdown();

    dcal_lock_acquire();
    g_compare_stock = 0;
    if (g_dcal_ready && g_stock_saved && (g_tpl_dirty || g_lut_modified)) {
        g_preset = A7R3_DCAL_PRESET_STOCK;
        (void)apply_current_locked(1, 1);
    }
    g_preset = A7R3_DCAL_PRESET_STOCK;
    for (i = 0; i < A7R3_DCAL_PARAM_COUNT; i++)
        g_params[i] = 0;
    g_stock_saved = 0;
    g_want_s0_mtx0 = 0u;
    g_want_s0_lut16 = 0u;
    g_tpl_dirty = 0;
    g_lut_modified = 0;
    g_commit_pending = 0;
    g_dcal_ready = 0;
    g_dcal_installed = 0;
    dcal_lock_release();

    a7r3_log_str("SDK_DCAL_REMOVED=1\n");
}

int a7r3_display_cal_is_ready(void)
{
    return g_dcal_ready;
}

int a7r3_display_cal_get_preset(void)
{
    return g_preset;
}

void a7r3_display_cal_set_preset(int preset)
{
    int rc;

    if (!g_dcal_ready)
        return;
    preset = clamp_int(preset, 0, A7R3_DCAL_PRESET_COUNT - 1);

    dcal_lock_acquire();
    g_compare_stock = 0;
    g_preset = preset;
    rc = apply_current_locked(0, 0);
    dcal_lock_release();

    if (rc == 0)
        a7r3_log_hex("SDK_DCAL_SET=", (unsigned long)g_preset);
    else
        a7r3_log_hex("SDK_DCAL_ERR=", (unsigned long)(-rc));
}

int a7r3_display_cal_get_param(int param)
{
    if (param < 0 || param >= A7R3_DCAL_PARAM_COUNT)
        return 0;
    return g_params[param];
}

void a7r3_display_cal_set_param(int param, int val)
{
    int rc;

    if (!g_dcal_ready || param < 0 || param >= A7R3_DCAL_PARAM_COUNT)
        return;
    val = clamp_int(val, A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);

    dcal_lock_acquire();
    g_params[param] = val;
    g_compare_stock = 0;
    g_preset = A7R3_DCAL_PRESET_CUSTOM;
    rc = apply_current_locked(0, 0);
    dcal_lock_release();

    if (rc != 0)
        a7r3_log_hex("SDK_DCAL_PERR=", (unsigned long)(-rc));
}

void a7r3_display_cal_set_param_noapply(int param, int val)
{
    if (!g_dcal_ready || param < 0 || param >= A7R3_DCAL_PARAM_COUNT)
        return;
    val = clamp_int(val, A7R3_DCAL_SLIDER_MIN, A7R3_DCAL_SLIDER_MAX);

    dcal_lock_acquire();
    g_params[param] = val;
    dcal_lock_release();
}

int a7r3_display_cal_get_shortcut(void)
{
    return g_shortcut_mode;
}

void a7r3_display_cal_set_shortcut(int mode)
{
    if (mode < 0 || mode >= A7R3_DCAL_SHORTCUT_COUNT)
        mode = A7R3_DCAL_SHORTCUT_OFF;
    g_shortcut_mode = mode;
    g_hold_down = 0;
    g_hold_fired = 0;
    a7r3_dsb();
    a7r3_log_hex("SDK_DCAL_KEY=", (unsigned long)mode);
}

int a7r3_display_cal_get_side(void)
{
    return g_side;
}

void a7r3_display_cal_set_side(int side)
{
    if (side < 0 || side >= A7R3_DCAL_SIDE_COUNT)
        side = A7R3_DCAL_SIDE_LEFT;
    g_side = side;
    if (g_view_open)
        g_view_dirty = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_DCAL_SIDE=", (unsigned long)side);
}

int a7r3_display_cal_get_s1_exit(void)
{
    return g_s1_exit;
}

void a7r3_display_cal_set_s1_exit(int enable)
{
    g_s1_exit = enable ? 1 : 0;
    a7r3_dsb();
    a7r3_log_hex("SDK_DCAL_S1EXIT=", (unsigned long)g_s1_exit);
}

static void request_open_common(void)
{
    if (!g_dcal_ready || g_view_open || a7r3_lut_view_is_open() ||
        a7r3_fb_panel_is_active())
        return;
    a7r3_menu_exit_begin(&g_menu_exit);
}

void a7r3_display_cal_request_open_from_menu(void)
{
    g_pending_open_page = -1;
    request_open_common();
}

void a7r3_display_cal_request_open_from_menu_page(int page)
{
    g_pending_open_page = clamp_int(page, 0, A7R3_DCAL_PAGE_COUNT - 1);
    request_open_common();
}

void a7r3_display_cal_view_force_close(int save_cfg)
{
    a7r3_menu_exit_cancel(&g_menu_exit);
    g_hold_down = 0;
    g_hold_fired = 0;
    if (!g_view_open)
        return;
    g_view_open = 0;
    g_rep_down = 0;
    g_rep_key = 0u;
    g_view_dirty = 0;
    g_req_s1_close = 0;
    g_nav_head = g_nav_tail;
    g_yield_save_cfg = save_cfg ? 1 : 0;
    a7r3_dsb();
    g_req_yield_close = 1;
    a7r3_dsb();
    a7r3_fb_panel_drop();
}

void a7r3_display_cal_request_save_sd(void)
{
    a7r3_config_request_save_now();
}

int a7r3_display_cal_is_view_open(void)
{
    return g_view_open;
}

void a7r3_display_cal_reset(void)
{
    int i;

    if (!g_dcal_ready)
        return;

    dcal_lock_acquire();
    for (i = 0; i < A7R3_DCAL_PARAM_COUNT; i++)
        g_params[i] = 0;
    g_compare_stock = 0;
    g_preset = A7R3_DCAL_PRESET_STOCK;
    (void)apply_current_locked(1, 0);
    dcal_lock_release();

    a7r3_log_hex("SDK_DCAL_SET=", 0UL);
}

void a7r3_display_cal_tick(void)
{
    int fd;
    uint32_t panel, slot;
    uint8_t *ctrl_page;
    uint8_t *tpl_base;
    int need_reapply = 0;

    if (!g_dcal_ready)
        return;
    if (!g_commit_pending && (g_preset <= A7R3_DCAL_PRESET_STOCK || g_compare_stock))
        return;
    if (__sync_lock_test_and_set(&g_dcal_lock, 1u) != 0u)
        return;

    if (g_dcal_ready && (g_commit_pending || (g_preset > A7R3_DCAL_PRESET_STOCK && !g_compare_stock))) {
        fd = open_dev_mem();
        if (fd >= 0) {
            panel = read_panel_type(fd);
            if (panel != g_last_panel) {
                g_last_panel = panel;
                a7r3_log_hex("SDK_DCAL_PANEL_CHG=", (unsigned long)panel);
            }

            ctrl_page = (uint8_t *)a7r3_mmap2(NULL, VPH_PAGE_BYTES,
                                              A7R3_PROT_READ | A7R3_PROT_WRITE,
                                              VPH_MAP_SHARED, fd,
                                              VPH_CTRL_PAGE_PA >> 12);
            if (ctrl_page) {
                slot = *(const volatile uint32_t *)(ctrl_page + VPH_SLOT_OFF);
                if (slot != g_last_slot) {
                    g_last_slot = slot;
                    a7r3_log_hex("SDK_DCAL_SLOT_CHG=", (unsigned long)slot);
                }
                if (g_commit_pending)
                    trigger_rtos_commit_locked(fd, ctrl_page, 0);
                a7r3_munmap(ctrl_page, VPH_PAGE_BYTES);
            }

            /* Lightweight sentinel check: if RTOS ever reloads .data templates
             * (e.g. after power-save resume), re-apply all 36 Rear LCD templates. */
            if (g_preset > A7R3_DCAL_PRESET_STOCK && !g_compare_stock && g_stock_saved) {
                tpl_base = (uint8_t *)a7r3_mmap2(NULL, VPH_TPL_MAP_BYTES,
                                                 A7R3_PROT_READ, VPH_MAP_SHARED,
                                                 fd, VPH_TPL_BASE_PA >> 12);
                if (tpl_base) {
                    uint16_t cur_m0 = *(const volatile uint16_t *)(tpl_base + k_lcd_mtx_off[6] + VPH_MTXA_OFF);
                    uint16_t cur_l16 = *(const volatile uint16_t *)(tpl_base + k_lcd_lut_off[6] + 16u * sizeof(uint16_t));
                    if (cur_m0 != g_want_s0_mtx0 || cur_l16 != g_want_s0_lut16)
                        need_reapply = 1;
                    a7r3_munmap(tpl_base, VPH_TPL_MAP_BYTES);
                }
            }
            a7r3_close(fd);
        }

        if (need_reapply) {
            (void)apply_current_locked(1, 0);
            g_rearm_cnt++;
        }
    }

    __sync_lock_release(&g_dcal_lock);
}

void a7r3_display_cal_view_tick(void)
{
    unsigned now;
    int budget = 16;

    if (!g_dcal_ready)
        return;

    now = a7r3_now_ms();

    if (g_short_reinject_key != 0u) {
        unsigned k = g_short_reinject_key;
        g_short_reinject_key = 0u;
        a7r3_dsb();
        (void)a7r3_input_send_key_click_passthrough(k, 20u);
    }

    if (!g_view_open && g_hold_down && !g_hold_fired &&
        (unsigned)(now - g_hold_start_ms) >= LONG_PRESS_MS) {
        g_hold_fired = 1;
        a7r3_dsb();
        open_view();
        return;
    }

    if (a7r3_menu_exit_step(&g_menu_exit, now)) {
        open_view();
        return;
    }

    if (g_req_yield_close) {
        unsigned yc = g_yield_code;
        int save = g_yield_save_cfg;
        g_req_yield_close = 0;
        g_yield_code = 0u;
        a7r3_dsb();
        dcal_apo_release();
        if (g_compare_stock) {
            dcal_lock_acquire();
            g_compare_stock = 0;
            (void)apply_current_locked(0, 0);
            dcal_lock_release();
        }
        if (save)
            a7r3_config_mark_dirty();
        a7r3_log_hex("SDK_DCAL_VIEW_YIELD=", (unsigned long)yc);
    }

    if (!g_view_open)
        return;

    if (g_upm_held && (unsigned)(now - g_view_act_ms) >= DC_APO_IDLE_MAX_MS)
        dcal_apo_release();

    if (g_req_s1_close) {
        g_req_s1_close = 0;
        a7r3_dsb();
        close_view(1);
        return;
    }

    while (g_view_open && budget > 0 && g_nav_tail != g_nav_head) {
        unsigned tail = g_nav_tail;
        unsigned code = g_nav_ring[tail];
        a7r3_dsb();
        g_nav_tail = (tail + 1u) & (NAV_RING_SZ - 1u);
        a7r3_dsb();
        handle_view_key(code);
        budget--;
    }

    if (g_view_open && g_rep_down && (int)(now - g_rep_next_ms) >= 0) {
        unsigned rk = g_rep_key;
        g_rep_next_ms = now + REP_INTERVAL_MS;
        a7r3_dsb();
        handle_view_key(rk);
    }

    if (g_view_open && g_view_dirty) {
        g_view_dirty = 0;
        render_and_present();
    }
}