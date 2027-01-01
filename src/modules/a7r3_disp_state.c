/* Pure-RAM DISP state tracker + native Photo histogram X-offset patch
 * for Sony ILCE-7RM3 v3.10.
 *
 * Note: libObj.so's getResID GOT slot (0x0121a5c0) is owned exclusively by
 * a7r3_dual_hud.c, which forwards every ResourceLayoutParser res_id here via
 * a7r3_disp_state_on_res().
 */
#include "a7r3_disp_state.h"
#include "a7r3_dual_hud.h"
#include "a7r3_sys.h"

#define SYS_MPROTECT           125
#define PROT_READ              1
#define PROT_WRITE             2

#define HIST_X_OFF             0x7cd5UL
#define HIST_OLD_X             500u
#define HIST_NEW_X             430u

/* Photo LCD DISP RES_IDs (viewStlrec.uxc) */
#define RES_ST_WITH_INFO_LR    0x02008026u
#define RES_ST_INFO_OFF_LR     0x02008027u
#define RES_ST_GRAPH_LR        0x02008028u
#define RES_ST_LEVEL_LR        0x02008029u
#define RES_ST_HISTOGRAM_LR    0x0200802au

/* Movie LCD/EVF DISP RES_IDs (viewmovierecpatch.uxc) */
#define RES_MV_INFO_ON_LR      0x0203a01du
#define RES_MV_LEVEL_LR        0x0203a01fu
#define RES_MV_GRAPH_LR        0x0203a027u
#define RES_MV_HISTOGRAM_LR    0x0203a029u

static unsigned long g_mc_base;
static int g_mc_patched;
static int g_mc_ever_patched;
static unsigned g_last_try_ms;
static volatile int g_mc_recheck;

static volatile unsigned long g_last_res;
static volatile int g_left_bar = 1; /* default safe: avoid covering icons before first DISP */

static uint16_t rd_u16(const uint8_t *p)
{
    return (uint16_t)((unsigned)p[0] | ((unsigned)p[1] << 8));
}

static void wr_u16(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffu);
    p[1] = (uint8_t)(v >> 8);
}

void a7r3_disp_state_on_res(unsigned res)
{
    switch (res) {
    case RES_ST_INFO_OFF_LR:
    case RES_ST_GRAPH_LR:
    case RES_ST_HISTOGRAM_LR:
    case RES_MV_LEVEL_LR:
    case RES_MV_HISTOGRAM_LR:
        g_last_res = res;
        g_left_bar = 0;
        g_mc_recheck = 1;
        break;
    case RES_ST_LEVEL_LR:
        g_last_res = res;
        /* When v2 dual-HUD is active, mode 4 (0x29) shows full WITH_INFO icons
         * including the left vertical column. */
        g_left_bar = (a7r3_dual_hud_get_enabled() && a7r3_dual_hud_has_v2()) ? 1 : 0;
        g_mc_recheck = 1;
        break;
    case RES_ST_WITH_INFO_LR:
    case RES_MV_INFO_ON_LR:
    case RES_MV_GRAPH_LR:
        g_last_res = res;
        g_left_bar = 1;
        g_mc_recheck = 1;
        break;
    default:
        break;
    }
}

static void try_patch_hist_x(void)
{
    unsigned long cur_base = a7r3_mod_base("/master_camera.uxc");
    uint8_t *px;

    if (!cur_base) {
        g_mc_base = 0UL;
        g_mc_patched = 0;
        return;
    }
    if (cur_base != g_mc_base) {
        g_mc_base = cur_base;
        g_mc_patched = 0;
        a7r3_maps_reload();
    }
    if (!a7r3_pm_readable((const void *)(cur_base + HIST_X_OFF), 8u))
        return;

    px = (uint8_t *)(cur_base + HIST_X_OFF);
    if (rd_u16(px) == HIST_NEW_X && rd_u16(px + 5u) == 348u) {
        g_mc_patched = 1;
        return;
    }
    if (rd_u16(px) == HIST_OLD_X && rd_u16(px + 5u) == 348u) {
        if (a7r3_sys3(SYS_MPROTECT, (long)(cur_base + 0x7000UL), 0x1000L,
                      PROT_READ | PROT_WRITE) == 0) {
            wr_u16(px, HIST_NEW_X);
            a7r3_dsb();
            (void)a7r3_sys3(SYS_MPROTECT, (long)(cur_base + 0x7000UL), 0x1000L,
                            PROT_READ);
            g_mc_patched = 1;
            if (g_mc_ever_patched)
                a7r3_log_hex("SDK_HIST_REPATCH=", cur_base);
            else
                a7r3_log_str("SDK_HIST_SHIFT=0x1\n");
            g_mc_ever_patched = 1;
        }
    } else {
        g_mc_patched = 0;
    }
}

int a7r3_disp_state_install(void)
{
    g_mc_base = 0UL;
    g_mc_patched = 0;
    g_mc_ever_patched = 0;
    g_mc_recheck = 0;
    g_last_try_ms = 0u;
    try_patch_hist_x();
    a7r3_log_str("SDK_DISPSTATE_OK\n");
    return 0;
}

void a7r3_disp_state_tick(void)
{
    unsigned now = a7r3_now_ms();
    unsigned interval = g_mc_recheck ? 100u : (g_mc_patched ? 1500u : 500u);

    if ((unsigned)(now - g_last_try_ms) < interval)
        return;
    g_last_try_ms = now;
    g_mc_recheck = 0;
    try_patch_hist_x();
}

int a7r3_disp_has_left_bar(void)
{
    return g_left_bar;
}

unsigned long a7r3_disp_last_res(void)
{
    return g_last_res;
}

void a7r3_disp_state_remove(void)
{
    unsigned long cur_base = a7r3_mod_base("/master_camera.uxc");
    if (g_mc_patched && cur_base != 0UL && cur_base == g_mc_base) {
        uint8_t *px = (uint8_t *)(cur_base + HIST_X_OFF);
        a7r3_maps_reload();
        if (a7r3_pm_readable((const void *)px, 8u) &&
            rd_u16(px) == HIST_NEW_X && rd_u16(px + 5u) == 348u &&
            a7r3_sys3(SYS_MPROTECT, (long)(cur_base + 0x7000UL), 0x1000L,
                      PROT_READ | PROT_WRITE) == 0) {
            wr_u16(px, HIST_OLD_X);
            a7r3_dsb();
            (void)a7r3_sys3(SYS_MPROTECT, (long)(cur_base + 0x7000UL), 0x1000L,
                            PROT_READ);
        }
    }
    g_mc_base = 0UL;
    g_mc_patched = 0;
    g_mc_recheck = 0;
}
