/* Pure-RAM Focus Area Limit (Sony A9M1/A7R4 2-row x 7-col icon checkbox overlay)
 * for ILCE-7RM3 v3.10.
 *
 * Uses A7R3_RGBA4444(r, g, b, a) where bits 3..0 are alpha (0xF = fully opaque),
 * a7r3_fb_save_native(0) / a7r3_fb_restore_saved() for clean background restore,
 * and a7r3_fb_overlay_set_fast() with 8-px aligned 608x304 rect.
 * Zero flash writes, zero proprietary .uxc assets.
 */
#include "a7r3_af_limit.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_input.h"
#include "a7r3_sys.h"

#define AF_LIM_ALL_MASK   ((1u << A7R3_AF_LIMIT_COUNT) - 1u) /* 0x3FFF */
#define AF_COLS           7
#define AF_ROWS           2
#define AF_BTN_OK         14
#define AF_BTN_CANCEL     15

/* Offscreen 608x304 RGBA4444 panel (8-px aligned, 184832 px <= 204800 max). */
#define AF_PNL_X          16
#define AF_PNL_Y          88
#define AF_PNL_W          608
#define AF_PNL_H          304

#define AF_HDR_H          42
#define AF_SUB_DIV_Y      64
#define AF_GRID_X         19
#define AF_ROW0_Y         80
#define AF_ROW1_Y         164
#define AF_CELL_W         78
#define AF_CELL_H         74
#define AF_COL_GAP        4

#define AF_FTR_Y          248
#define AF_BTN_Y          258
#define AF_BTN_W          212
#define AF_BTN_H          36
#define AF_BTN_OK_X       84
#define AF_BTN_CANCEL_X   312

/* Native Sony A7R3 RGBA4444 (bits 15..12=R, 11..8=G, 7..4=B, 3..0=A). */
#define COL_BG            A7R3_RGBA4444(0x0, 0x0, 0x0, 0xF)
#define COL_HDR_BG        A7R3_RGBA4444(0x1, 0x1, 0x1, 0xF)
#define COL_OUTER_BD      A7R3_RGBA4444(0x5, 0x5, 0x5, 0xF)
#define COL_DIV           A7R3_RGBA4444(0x3, 0x3, 0x3, 0xF)
#define COL_WHITE         A7R3_RGBA4444(0xF, 0xF, 0xF, 0xF)
#define COL_DIM           A7R3_RGBA4444(0x6, 0x6, 0x6, 0xF)
#define COL_CHK_BG        A7R3_RGBA4444(0xA, 0xA, 0xA, 0xF)
#define COL_CHK_BD        A7R3_RGBA4444(0x7, 0x7, 0x7, 0xF)
#define COL_ORANGE        A7R3_RGBA4444(0xF, 0x5, 0x0, 0xF)
#define COL_ORANGE_DK     A7R3_RGBA4444(0xA, 0x2, 0x0, 0xF)
#define COL_SEL_BD        A7R3_RGBA4444(0xF, 0x8, 0x0, 0xF)
#define COL_BTN_BD        A7R3_RGBA4444(0x5, 0x5, 0x5, 0xF)

/* Verified A7R3 v3.10 CautionConfig.so CmnViewSettingNode* getSubNodes (vtable + 0xF8) */
#define CC_FA_LOCKON_PHASE_SLOT   0x00928218UL /* _ZTV31CmnViewSettingNodeLockOnAfPhase + 0xF8 */
#define CC_FA_CONTRAST_SLOT       0x00910C50UL /* _ZTV40CmnViewSettingNodeAfAreaContrastdetectAF + 0xF8 */
#define CC_FA_LOCKON_CONT_SLOT    0x009176D8UL /* _ZTV34CmnViewSettingNodeLockOnAfContrast + 0xF8 */

typedef int (*cc_getsub_fn)(void *self, void ***out_children, int *out_count);

static int g_installed;
static volatile int g_open;
static int g_cursor;
static volatile unsigned g_mask = AF_LIM_ALL_MASK;
static volatile unsigned g_draft_mask = AF_LIM_ALL_MASK;
static volatile int g_dirty;
static volatile int g_need_save;
static volatile int g_need_restore;
static int g_saved_ok;
static uint16_t g_af_ovl[AF_PNL_W * AF_PNL_H];

/* Exact 40-byte A7R3 CmnViewSettingNode layout (same as a7r3_aspect43.c) */
struct aflim_cmn_node {
    unsigned vptr;
    void **children;
    int count;
    const void *properties;
    void *parent;
    int depth;
    int selected;
    int selectable;
    int physical;
    unsigned state;
};

/* Exact CautionConfig.so static Properties offsets (matched via child->properties,
 * so heap-cloned CmnViewSettingNode instances still match 100% reliably). */
#define CC_PROP_AF_MULTI          0x00a010d8UL /* Wide (bit 0) */
#define CC_PROP_AF_SEMIWIDE       0x00a3f7f8UL /* Zone (bit 1) */
#define CC_PROP_AF_CENTER         0x009ff920UL /* Center (bit 2) */
#define CC_PROP_AF_FLEX_S         0x00a54540UL /* Flex Spot S (bit 3) */
#define CC_PROP_AF_FLEX_M         0x00a54538UL /* Flex Spot M (bit 4) */
#define CC_PROP_AF_FLEX_L         0x00a54530UL /* Flex Spot L (bit 5) */
#define CC_PROP_AF_FLEX           0x00a1adc8UL /* Flex Spot parent (bits 3..5) */
#define CC_PROP_AF_EXPAND         0x009c64e0UL /* Expand Spot (bit 6) */
#define CC_PROP_AF_LOCKON_CONT    0x00a54f90UL /* Lock-on submenu (bits 7..13) */

#define CC_PROP_LC_MULTI          0x00a0c000UL /* Lock-on Wide (bit 7) */
#define CC_PROP_LC_SEMIWIDE       0x00a0c640UL /* Lock-on Zone (bit 8) */
#define CC_PROP_LC_CENTER         0x00a35cf0UL /* Lock-on Center (bit 9) */
#define CC_PROP_LC_FLEX_S         0x009c77d0UL /* Lock-on Flex S (bit 10) */
#define CC_PROP_LC_FLEX_M         0x009c77a0UL /* Lock-on Flex M (bit 11) */
#define CC_PROP_LC_FLEX_L         0x009c7798UL /* Lock-on Flex L (bit 12) */
#define CC_PROP_LC_EXPAND         0x00a3bc50UL /* Lock-on Expand (bit 13) */

static unsigned long g_cc_base;
static volatile unsigned long *g_cc_slots[3];
static cc_getsub_fn g_cc_orig[3];
static void *g_cc_filt[3][16];

static int prop_allowed(unsigned long prop_addr, unsigned mask)
{
    unsigned long off;
    if (!g_cc_base || prop_addr < g_cc_base)
        return 1;
    off = prop_addr - g_cc_base;
    switch (off) {
    /* Row 0: standard AF areas */
    case CC_PROP_AF_MULTI:       return (mask & (1u << 0)) != 0u;
    case CC_PROP_AF_SEMIWIDE:    return (mask & (1u << 1)) != 0u;
    case CC_PROP_AF_CENTER:      return (mask & (1u << 2)) != 0u;
    case CC_PROP_AF_FLEX_S:      return (mask & (1u << 3)) != 0u;
    case CC_PROP_AF_FLEX_M:      return (mask & (1u << 4)) != 0u;
    case CC_PROP_AF_FLEX_L:      return (mask & (1u << 5)) != 0u;
    case CC_PROP_AF_FLEX:        return (mask & ((1u << 3) | (1u << 4) | (1u << 5))) != 0u;
    case CC_PROP_AF_EXPAND:      return (mask & (1u << 6)) != 0u;
    case CC_PROP_AF_LOCKON_CONT: return (mask & (0x7Fu << 7)) != 0u;
    /* Row 1: Contrast Lock-on AF */
    case CC_PROP_LC_MULTI:       return (mask & (1u << 7)) != 0u;
    case CC_PROP_LC_SEMIWIDE:    return (mask & (1u << 8)) != 0u;
    case CC_PROP_LC_CENTER:      return (mask & (1u << 9)) != 0u;
    case CC_PROP_LC_FLEX_S:      return (mask & (1u << 10)) != 0u;
    case CC_PROP_LC_FLEX_M:      return (mask & (1u << 11)) != 0u;
    case CC_PROP_LC_FLEX_L:      return (mask & (1u << 12)) != 0u;
    case CC_PROP_LC_EXPAND:      return (mask & (1u << 13)) != 0u;
    default:                     return 1;
    }
}

static unsigned g_last_log_sig[3];

static int hook_cc_getsub(int which, void *self, void ***out_children, int *out_count)
{
    int ret = g_cc_orig[which] ? g_cc_orig[which](self, out_children, out_count) : 0;
    unsigned mask = g_mask & AF_LIM_ALL_MASK;

    if (mask == AF_LIM_ALL_MASK || !out_children || !*out_children || !out_count)
        return ret;
    {
        int n = *out_count;
        int i, kept = 0;
        if (n <= 0 || n > 16)
            return ret;
        for (i = 0; i < n; i++) {
            struct aflim_cmn_node *ch = (struct aflim_cmn_node *)(*out_children)[i];
            unsigned long prop = ch ? (unsigned long)(uintptr_t)ch->properties : 0UL;
            if (prop_allowed(prop, mask))
                g_cc_filt[which][kept++] = ch;
        }
        {
            unsigned sig = (mask << 8) | ((unsigned)n << 4) | (unsigned)kept;
            if (g_last_log_sig[which] != sig) {
                g_last_log_sig[which] = sig;
                a7r3_log_hex("SDK_AFLIM_FILT=",
                             ((unsigned long)(unsigned)which << 24) |
                             ((unsigned long)(unsigned)(n & 0xFF) << 16) |
                             ((unsigned long)(unsigned)(kept & 0xFF) << 8));
            }
        }
        if (kept > 0 && kept < n) {
            *out_children = g_cc_filt[which];
            *out_count = kept;
        }
    }
    return ret;
}

static int hook_cc_phase(void *self, void ***out_children, int *out_count)
{
    return hook_cc_getsub(0, self, out_children, out_count);
}

static int hook_cc_cont(void *self, void ***out_children, int *out_count)
{
    return hook_cc_getsub(1, self, out_children, out_count);
}

static int hook_cc_lockc(void *self, void ***out_children, int *out_count)
{
    return hook_cc_getsub(2, self, out_children, out_count);
}

static int popcount14(unsigned m)
{
    int c = 0;
    unsigned i;
    for (i = 0u; i < (unsigned)A7R3_AF_LIMIT_COUNT; i++) {
        if (m & (1u << i))
            c++;
    }
    return c;
}

static void toggle_draft(int idx)
{
    unsigned bit;
    if (idx < 0 || idx >= A7R3_AF_LIMIT_COUNT)
        return;
    bit = 1u << (unsigned)idx;
    if ((g_draft_mask & bit) != 0u) {
        if (popcount14(g_draft_mask) <= 1) {
            a7r3_fb_toast_show("Keep at least 1", 900u);
            return;
        }
        g_draft_mask &= ~bit;
    } else {
        g_draft_mask |= bit;
    }
    a7r3_dsb();
    g_dirty = 1;
}

static void cell_rect(int idx, int *ox, int *oy)
{
    int row = idx / AF_COLS;
    int col = idx % AF_COLS;
    *ox = AF_GRID_X + col * (AF_CELL_W + AF_COL_GAP);
    *oy = (row == 0) ? AF_ROW0_Y : AF_ROW1_Y;
}

static int hit_test(int tx, int ty)
{
    int lx = tx - AF_PNL_X;
    int ly = ty - AF_PNL_Y;
    int i;
    for (i = 0; i < A7R3_AF_LIMIT_COUNT; i++) {
        int x, y;
        cell_rect(i, &x, &y);
        if (lx >= x && lx < x + AF_CELL_W && ly >= y && ly < y + AF_CELL_H)
            return i;
    }
    if (ly >= AF_BTN_Y && ly < AF_BTN_Y + AF_BTN_H) {
        if (lx >= AF_BTN_OK_X && lx < AF_BTN_OK_X + AF_BTN_W)
            return AF_BTN_OK;
        if (lx >= AF_BTN_CANCEL_X && lx < AF_BTN_CANCEL_X + AF_BTN_W)
            return AF_BTN_CANCEL;
    }
    return -1;
}

static void commit_and_close(void)
{
    g_mask = g_draft_mask & AF_LIM_ALL_MASK;
    if (g_mask == 0u)
        g_mask = AF_LIM_ALL_MASK;
    a7r3_dsb();
    a7r3_log_hex("SDK_AFLIM_APPLY=", (unsigned long)g_mask);
    a7r3_af_limit_close();
}

static int af_key_cb(unsigned code, unsigned status)
{
    if (!g_open)
        return 0;
    if (status == 0u)
        return 1;

    switch (code) {
    case A7R3_KEY_LEFT:
        if (g_cursor < AF_COLS)
            g_cursor = (g_cursor + AF_COLS - 1) % AF_COLS;
        else if (g_cursor < A7R3_AF_LIMIT_COUNT)
            g_cursor = AF_COLS + ((g_cursor - AF_COLS + AF_COLS - 1) % AF_COLS);
        else
            g_cursor = (g_cursor == AF_BTN_OK) ? AF_BTN_CANCEL : AF_BTN_OK;
        g_dirty = 1;
        return 1;
    case A7R3_KEY_RIGHT:
        if (g_cursor < AF_COLS)
            g_cursor = (g_cursor + 1) % AF_COLS;
        else if (g_cursor < A7R3_AF_LIMIT_COUNT)
            g_cursor = AF_COLS + ((g_cursor - AF_COLS + 1) % AF_COLS);
        else
            g_cursor = (g_cursor == AF_BTN_OK) ? AF_BTN_CANCEL : AF_BTN_OK;
        g_dirty = 1;
        return 1;
    case A7R3_KEY_UP:
        if (g_cursor < AF_COLS)
            g_cursor = (g_cursor <= 3) ? AF_BTN_OK : AF_BTN_CANCEL;
        else if (g_cursor < A7R3_AF_LIMIT_COUNT)
            g_cursor -= AF_COLS;
        else
            g_cursor = (g_cursor == AF_BTN_OK) ? (AF_COLS + 1) : (AF_COLS + 5);
        g_dirty = 1;
        return 1;
    case A7R3_KEY_DOWN:
        if (g_cursor < AF_COLS)
            g_cursor += AF_COLS;
        else if (g_cursor < A7R3_AF_LIMIT_COUNT)
            g_cursor = (g_cursor - AF_COLS <= 3) ? AF_BTN_OK : AF_BTN_CANCEL;
        else
            g_cursor = (g_cursor == AF_BTN_OK) ? 1 : 5;
        g_dirty = 1;
        return 1;
    case A7R3_KEY_ENTER:
        if (g_cursor < A7R3_AF_LIMIT_COUNT)
            toggle_draft(g_cursor);
        else if (g_cursor == AF_BTN_OK)
            commit_and_close();
        else
            a7r3_af_limit_close();
        return 1;
    case A7R3_KEY_MENU:
    case A7R3_KEY_S1:
        a7r3_af_limit_close();
        return 1;
    default:
        return 1;
    }
}

static int af_touch_cb(int x, int y, int phase, unsigned ms)
{
    int hit;
    (void)ms;
    if (!g_open)
        return 0;
    if (phase != 1)
        return 1;

    if (x < AF_PNL_X || x >= AF_PNL_X + AF_PNL_W ||
        y < AF_PNL_Y || y >= AF_PNL_Y + AF_PNL_H) {
        a7r3_af_limit_close();
        return 1;
    }
    hit = hit_test(x, y);
    if (hit >= 0 && hit < A7R3_AF_LIMIT_COUNT) {
        g_cursor = hit;
        toggle_draft(hit);
    } else if (hit == AF_BTN_OK) {
        g_cursor = AF_BTN_OK;
        commit_and_close();
    } else if (hit == AF_BTN_CANCEL) {
        g_cursor = AF_BTN_CANCEL;
        a7r3_af_limit_close();
    }
    return 1;
}

static void put_px(int x, int y, uint16_t c)
{
    if (x >= 0 && x < AF_PNL_W && y >= 0 && y < AF_PNL_H)
        g_af_ovl[y * AF_PNL_W + x] = c;
}

static void fill_r(int x, int y, int w, int h, uint16_t c)
{
    a7r3_draw_fill_rect_s(g_af_ovl, AF_PNL_W, AF_PNL_W, AF_PNL_H, x, y, w, h, c);
}

static void stroke_r(int x, int y, int w, int h, int t, uint16_t c)
{
    a7r3_draw_stroke_rect_s(g_af_ovl, AF_PNL_W, AF_PNL_W, AF_PNL_H, x, y, w, h, t, c);
}

static void draw_checkbox(int x, int y, int on)
{
    fill_r(x, y, 18, 18, COL_CHK_BG);
    stroke_r(x, y, 18, 18, 1, COL_CHK_BD);
    if (on) {
        /* Crisp Sony-style orange checkmark with thin dark shadow outline */
        int i;
        for (i = 0; i < 6; i++) {
            int px = x + 3 + i;
            int py = y + 9 + i;
            fill_r(px, py, 3, 3, COL_ORANGE);
            put_px(px, py + 3, COL_ORANGE_DK);
        }
        for (i = 0; i < 10; i++) {
            int px = x + 8 + i;
            int py = y + 14 - i;
            fill_r(px, py, 3, 3, COL_ORANGE);
            put_px(px, py + 3, COL_ORANGE_DK);
        }
    }
}

/* Draw tiny lock-on tracking pedestal/arrow glyph at bottom-right of icon */
static void draw_lock_badge(int x, int y, uint16_t col)
{
    fill_r(x + 4, y, 2, 7, col);
    fill_r(x + 2, y + 3, 6, 2, col);
    fill_r(x, y + 7, 10, 2, col);
}

/* Draw crisp Sony-style focus area icon (36x24 base box centered at ix, iy) */
static void draw_af_icon(int ix, int iy, int col_idx, int lock_on, uint16_t col)
{
    int fw = 36, fh = 22;
    int ox = lock_on ? (ix - 6) : ix;

    if (col_idx == 6) {
        /* Expand Spot: corner brackets + center dot + surrounding 8 dots */
        fill_r(ox, iy, 8, 2, col); fill_r(ox, iy, 2, 6, col);
        fill_r(ox + fw - 8, iy, 8, 2, col); fill_r(ox + fw - 2, iy, 2, 6, col);
        fill_r(ox, iy + fh - 2, 8, 2, col); fill_r(ox, iy + fh - 6, 2, 6, col);
        fill_r(ox + fw - 8, iy + fh - 2, 8, 2, col); fill_r(ox + fw - 2, iy + fh - 6, 2, 6, col);
        /* Center dot */
        fill_r(ox + 16, iy + 9, 4, 4, col);
        /* 8 surrounding dots */
        fill_r(ox + 17, iy + 3, 2, 2, col);
        fill_r(ox + 17, iy + 17, 2, 2, col);
        fill_r(ox + 9, iy + 10, 2, 2, col);
        fill_r(ox + 25, iy + 10, 2, 2, col);
        fill_r(ox + 11, iy + 5, 2, 2, col);
        fill_r(ox + 23, iy + 5, 2, 2, col);
        fill_r(ox + 11, iy + 15, 2, 2, col);
        fill_r(ox + 23, iy + 15, 2, 2, col);
    } else if (col_idx >= 3 && col_idx <= 5) {
        /* Flex Spot S / M / L: frame with bottom-right cutout for size letter */
        int cx = ox + 17;
        int cy = iy + 11;
        int d = (col_idx == 3) ? 3 : ((col_idx == 4) ? 5 : 7);
        const char *lbl = (col_idx == 3) ? "S" : ((col_idx == 4) ? "M" : "L");
        fill_r(ox, iy, fw, 2, col);
        fill_r(ox, iy, 2, fh, col);
        fill_r(ox, iy + fh - 2, fw - 12, 2, col);
        fill_r(ox + fw - 2, iy, 2, fh - 12, col);
        /* Crosshair dot */
        fill_r(cx - (d / 2), cy - (d / 2), d, d, col);
        fill_r(cx - d - 3, cy, 2, 1, col);
        fill_r(cx + d + 1, cy, 2, 1, col);
        fill_r(cx, cy - d - 2, 1, 2, col);
        fill_r(cx, cy + d + 1, 1, 2, col);
        a7r3_draw_text_ascii_s(g_af_ovl, AF_PNL_W, AF_PNL_W, AF_PNL_H,
                               ox + fw - 8, iy + fh - 9, lbl, col, 1);
    } else {
        stroke_r(ox, iy, fw, fh, 2, col);
        if (col_idx == 0) {
            /* Wide: inner brackets + wide center bar */
            fill_r(ox + 6, iy + 6, 5, 2, col); fill_r(ox + 6, iy + 6, 2, 10, col); fill_r(ox + 6, iy + 14, 5, 2, col);
            fill_r(ox + fw - 11, iy + 6, 5, 2, col); fill_r(ox + fw - 8, iy + 6, 2, 10, col); fill_r(ox + fw - 11, iy + 14, 5, 2, col);
            fill_r(ox + 12, iy + 8, 12, 2, col);
            fill_r(ox + 12, iy + 12, 12, 2, col);
        } else if (col_idx == 1) {
            /* Zone: 3 small zone boxes inside */
            int j;
            for (j = 0; j < 3; j++) {
                int bx = ox + 5 + j * 9;
                fill_r(bx, iy + 5, 7, 2, col);
                fill_r(bx, iy + 15, 7, 2, col);
                fill_r(bx, iy + 5, 2, 12, col);
                fill_r(bx + 5, iy + 5, 2, 12, col);
            }
        } else {
            /* Center: [ ] inner brackets */
            fill_r(ox + 10, iy + 6, 4, 2, col); fill_r(ox + 10, iy + 6, 2, 10, col); fill_r(ox + 10, iy + 14, 4, 2, col);
            fill_r(ox + fw - 14, iy + 6, 4, 2, col); fill_r(ox + fw - 12, iy + 6, 2, 10, col); fill_r(ox + fw - 14, iy + 14, 4, 2, col);
        }
    }

    if (lock_on)
        draw_lock_badge(ox + fw + 3, iy + fh - 7, col);
}

static void draw_button(int x, int y, int w, int h, const char *label, int sel)
{
    int dy;
    for (dy = 0; dy < h; dy++) {
        uint16_t c;
        if (sel) {
            /* Vertical Sony orange-to-dark-brown gradient */
            unsigned r = 13u - (unsigned)((dy * 8) / h);
            unsigned g = 4u - (unsigned)((dy * 3) / h);
            c = A7R3_RGBA4444(r, g, 0x0, 0xF);
        } else {
            unsigned v = 4u - (unsigned)((dy * 3) / h);
            c = A7R3_RGBA4444(v, v, v, 0xF);
        }
        fill_r(x, y + dy, w, 1, c);
    }
    stroke_r(x, y, w, h, sel ? 2 : 1, sel ? COL_SEL_BD : COL_BTN_BD);
    {
        /* Center ASCII text (scale 2 => ~12px per char) */
        int len = 0;
        while (label[len])
            len++;
        int tx = x + (w - len * 12) / 2;
        int ty = y + (h - 14) / 2;
        a7r3_draw_text_ascii_s(g_af_ovl, AF_PNL_W, AF_PNL_W, AF_PNL_H,
                               tx, ty, label, COL_WHITE, 2);
    }
}

static void render_overlay(void)
{
    int i;

    /* Solid opaque black background + subtle header bar & dividers */
    fill_r(0, 0, AF_PNL_W, AF_PNL_H, COL_BG);
    fill_r(0, 0, AF_PNL_W, AF_HDR_H, COL_HDR_BG);
    fill_r(0, AF_HDR_H, AF_PNL_W, 2, COL_DIV);
    fill_r(0, AF_SUB_DIV_Y, AF_PNL_W, 1, COL_DIV);
    fill_r(0, AF_FTR_Y, AF_PNL_W, 2, COL_DIV);
    stroke_r(0, 0, AF_PNL_W, AF_PNL_H, 1, COL_OUTER_BD);

    a7r3_draw_text_ascii_s(g_af_ovl, AF_PNL_W, AF_PNL_W, AF_PNL_H,
                           20, 14, "Focus Area Limit", COL_WHITE, 2);

    /* 2 rows x 7 columns of checkboxes + Sony AF icons */
    for (i = 0; i < A7R3_AF_LIMIT_COUNT; i++) {
        int x, y;
        int row = i / AF_COLS;
        int col = i % AF_COLS;
        int on = ((g_draft_mask & (1u << (unsigned)i)) != 0u);
        int sel = (i == g_cursor);

        cell_rect(i, &x, &y);
        if (sel)
            stroke_r(x, y, AF_CELL_W, AF_CELL_H, 2, COL_SEL_BD);
        draw_checkbox(x + (AF_CELL_W - 18) / 2, y + 10, on);
        draw_af_icon(x + (AF_CELL_W - 36) / 2, y + 38, col, row == 1,
                     on ? COL_WHITE : COL_DIM);
    }

    /* Bottom OK / Cancel buttons */
    draw_button(AF_BTN_OK_X, AF_BTN_Y, AF_BTN_W, AF_BTN_H, "OK", g_cursor == AF_BTN_OK);
    draw_button(AF_BTN_CANCEL_X, AF_BTN_Y, AF_BTN_W, AF_BTN_H, "Cancel", g_cursor == AF_BTN_CANCEL);

    {
        int rc = a7r3_fb_overlay_set_fast(AF_PNL_X, AF_PNL_Y, AF_PNL_W, AF_PNL_H, 1, g_af_ovl);
        a7r3_log_hex("SDK_AFLIM_OVL_RC=", (unsigned long)(long)rc);
    }
    a7r3_fb_overlay_pump();
}

int a7r3_af_limit_install(void)
{
    static const unsigned long offs[3] = {
        CC_FA_LOCKON_PHASE_SLOT,
        CC_FA_CONTRAST_SLOT,
        CC_FA_LOCKON_CONT_SLOT
    };
    static const cc_getsub_fn hooks[3] = {
        hook_cc_phase,
        hook_cc_cont,
        hook_cc_lockc
    };
    unsigned long cc_base;
    unsigned ok_mask = 0u;
    int i;

    if (g_installed)
        return 0;
    g_installed = 1;
    g_open = 0;
    g_cursor = AF_BTN_OK;
    g_mask = AF_LIM_ALL_MASK;
    g_draft_mask = AF_LIM_ALL_MASK;
    g_dirty = 0;
    g_need_save = 0;
    g_need_restore = 0;
    g_saved_ok = 0;

    cc_base = a7r3_mod_base("/CautionConfig.so");
    g_cc_base = cc_base;
    if (cc_base) {
        for (i = 0; i < 3; i++) {
            volatile unsigned long *slot = (volatile unsigned long *)(cc_base + offs[i]);
            if (a7r3_pm_writable((const void *)slot, 4u) && *slot != 0UL) {
                g_cc_orig[i] = (cc_getsub_fn)(uintptr_t)(*slot);
                g_cc_slots[i] = slot;
                a7r3_dsb();
                *slot = (unsigned long)(uintptr_t)hooks[i];
                a7r3_dsb();
                ok_mask |= (1u << (unsigned)i);
            }
        }
        a7r3_log_hex("SDK_AFLIM_CC_HOOK=", (unsigned long)ok_mask);
    } else {
        a7r3_log_str("SDK_AFLIM_CC_HOOK=NO_CC\n");
    }
    return 0;
}

void a7r3_af_limit_remove(void)
{
    int i;
    for (i = 0; i < 3; i++) {
        if (g_cc_slots[i] && g_cc_orig[i]) {
            a7r3_dsb();
            *g_cc_slots[i] = (unsigned long)(uintptr_t)g_cc_orig[i];
            a7r3_dsb();
            g_cc_slots[i] = 0;
            g_cc_orig[i] = 0;
        }
    }
    a7r3_af_limit_close();
    if (g_need_restore) {
        g_need_restore = 0;
        a7r3_fb_overlay_hide();
        a7r3_fb_overlay_pump();
        if (g_saved_ok) {
            g_saved_ok = 0;
            a7r3_fb_restore_saved();
        }
    }
    g_installed = 0;
}

void a7r3_af_limit_open(void)
{
    if (!g_installed || g_open)
        return;
    g_draft_mask = g_mask;
    g_cursor = AF_BTN_OK;
    g_open = 1;
    g_need_restore = 0;
    g_need_save = 1;
    g_dirty = 1;
    a7r3_input_set_key_intercept_cb(af_key_cb);
    a7r3_input_set_touch_intercept_cb(af_touch_cb);
    a7r3_log_hex("SDK_AFLIM_OPEN=", (unsigned long)g_mask);
}

void a7r3_af_limit_close(void)
{
    if (!g_open)
        return;
    g_open = 0;
    g_dirty = 0;
    g_need_save = 0;
    g_need_restore = 1;
    a7r3_input_set_key_intercept_cb(0);
    a7r3_input_set_touch_intercept_cb(0);
    a7r3_log_hex("SDK_AFLIM_CLOSE=", (unsigned long)g_mask);
}

int a7r3_af_limit_is_open(void)
{
    return g_open ? 1 : 0;
}

void a7r3_af_limit_tick(void)
{
    if (g_need_restore) {
        g_need_restore = 0;
        a7r3_fb_overlay_hide();
        a7r3_fb_overlay_pump();
        if (g_saved_ok) {
            g_saved_ok = 0;
            a7r3_fb_restore_saved();
        }
        return;
    }
    if (!g_open)
        return;
    if (g_need_save) {
        g_need_save = 0;
        g_saved_ok = (a7r3_fb_save_native(0) == 0);
        a7r3_log_hex("SDK_AFLIM_SAVE=", (unsigned long)(g_saved_ok ? 1 : 0));
    }
    if (g_dirty) {
        g_dirty = 0;
        render_overlay();
    } else {
        a7r3_fb_overlay_pump();
    }
}

unsigned a7r3_af_limit_get_mask(void)
{
    return (unsigned)(g_mask & AF_LIM_ALL_MASK);
}

void a7r3_af_limit_set_mask(unsigned mask)
{
    mask &= AF_LIM_ALL_MASK;
    if (mask == 0u)
        mask = AF_LIM_ALL_MASK;
    g_mask = mask;
    g_draft_mask = mask;
    a7r3_dsb();
}

int a7r3_af_limit_is_enabled(int idx)
{
    if (idx < 0 || idx >= A7R3_AF_LIMIT_COUNT)
        return 1;
    return ((g_mask & (1u << (unsigned)idx)) != 0u) ? 1 : 0;
}
