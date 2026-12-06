#include "a7r3_hevc_mux.h"
#include "a7r3_sys.h"
#include "../kmod/a7r3_fl4_abi.h"

#define A7R3_SYS_MPROTECT   125L

/* Verified A7R3 v3.10 libmpr.so offsets (M4MainRec & M4Rec share 4KB page 0xb3f000) */
#define VT_M4MAIN_OFF       0x00b3fbb8UL /* _ZTV17xavcIfo_M4MainRec + 8 */
#define VT_M4REC_OFF        0x00b3fd08UL /* _ZTV13xavcIfo_M4Rec + 8 */

#define FN_SETATTR3_OFF     0x008fc519UL /* xavcIfo_CommonRec::SetRecAttribute (+0x08) */
#define FN_SETATTR2_OFF     0x008fc4b9UL /* xavcIfo_CommonRec::SetRecAttribute (+0x0c) */
#define FN_ADDVPS_OFF       0x008fbfb5UL /* AddVideoParamSet (+0x34) */
#define FN_ADDSPS_OFF       0x008fbf29UL /* AddSeqParamSet (+0x38) */
#define FN_ADDPPS_OFF       0x008fbe9dUL /* AddPicParamSet (+0x3c) */

#define VIDEO_CODEC_AVC     3u
#define VIDEO_CODEC_HEVC    0x0fu

typedef int (*setattr3_fn)(void *self, uint32_t arg1, uint32_t *attr);
typedef int (*setattr2_fn)(void *self, uint32_t *attr);

static const unsigned long g_slot_offs[5] = { 0x08u, 0x0cu, 0x34u, 0x38u, 0x3cu };

static setattr3_fn g_orig_setattr3;
static setattr2_fn g_orig_setattr2;
static unsigned long g_mpr_base;
static unsigned long g_vt_page;
static int g_installed;

static int hevc_active(void)
{
    return a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_VIDEO, 0L,
                     (long)A7R3_VID_CMD_HEVC_STATE) > 0L;
}

static void fix_attr(uint32_t *attr)
{
    if (attr && a7r3_pm_writable(attr, 12u) && attr[2] == VIDEO_CODEC_AVC && hevc_active()) {
        attr[2] = VIDEO_CODEC_HEVC;
        a7r3_log_str("SDK_HEVC_MUX_ATTR=1\n");
    }
}

static int hook_setattr3(void *self, uint32_t arg1, uint32_t *attr)
{
    fix_attr(attr);
    return g_orig_setattr3(self, arg1, attr);
}

static int hook_setattr2(void *self, uint32_t *attr)
{
    fix_attr(attr);
    return g_orig_setattr2(self, attr);
}

static int verify_vt(const uint8_t *vt)
{
    const unsigned long fn_offs[5] = {
        FN_SETATTR3_OFF, FN_SETATTR2_OFF, FN_ADDVPS_OFF, FN_ADDSPS_OFF, FN_ADDPPS_OFF
    };
    unsigned i;

    for (i = 0u; i < 5u; i++) {
        const void *slot = vt + g_slot_offs[i];
        if (!a7r3_pm_readable(slot, sizeof(unsigned long)))
            return 0;
        if (*(const volatile unsigned long *)slot != g_mpr_base + fn_offs[i])
            return 0;
    }
    return 1;
}

/* Only SetRecAttribute needs a wrapper; VPS/SPS/PPS go straight to the original. */
static void set_slots(int hooked)
{
    uint8_t *vt_main = (uint8_t *)(g_mpr_base + VT_M4MAIN_OFF);
    uint8_t *vt_rec = (uint8_t *)(g_mpr_base + VT_M4REC_OFF);

    *(volatile uintptr_t *)(vt_main + 0x08u) =
        hooked ? (uintptr_t)&hook_setattr3 : (uintptr_t)g_orig_setattr3;
    *(volatile uintptr_t *)(vt_main + 0x0cu) =
        hooked ? (uintptr_t)&hook_setattr2 : (uintptr_t)g_orig_setattr2;
    *(volatile uintptr_t *)(vt_rec + 0x08u) =
        hooked ? (uintptr_t)&hook_setattr3 : (uintptr_t)g_orig_setattr3;
    *(volatile uintptr_t *)(vt_rec + 0x0cu) =
        hooked ? (uintptr_t)&hook_setattr2 : (uintptr_t)g_orig_setattr2;
    a7r3_dsb();
}

int a7r3_hevc_mux_install(void)
{
    unsigned long mpr_base;
    long mrc;

    if (g_installed)
        return 1;

    a7r3_maps_reload();
    mpr_base = a7r3_mod_base("/libmpr.so");
    if (!mpr_base) {
        a7r3_log_str("SDK_HEVC_MUX_NO_LIBMPR\n");
        return 0;
    }
    g_mpr_base = mpr_base;
    if (!verify_vt((const uint8_t *)(mpr_base + VT_M4MAIN_OFF)) ||
        !verify_vt((const uint8_t *)(mpr_base + VT_M4REC_OFF))) {
        a7r3_log_str("SDK_HEVC_MUX_VT_MISMATCH\n");
        return 0;
    }
    g_vt_page = (mpr_base + VT_M4MAIN_OFF) & ~0xfffUL;
    if (((mpr_base + VT_M4REC_OFF + 0x3cu) & ~0xfffUL) != g_vt_page) {
        a7r3_log_str("SDK_HEVC_MUX_CROSS_PAGE\n");
        return 0;
    }

    g_orig_setattr3 = (setattr3_fn)(mpr_base + FN_SETATTR3_OFF);
    g_orig_setattr2 = (setattr2_fn)(mpr_base + FN_SETATTR2_OFF);

    mrc = a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 7L);
    if (mrc != 0) {
        a7r3_log_hex("SDK_HEVC_MUX_MPROT=", (unsigned long)mrc);
        return 0;
    }
    set_slots(1);
    a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 5L);
    g_installed = 1;
    a7r3_log_str("SDK_HEVC_MUX_ARMED=1\n");
    return 1;
}

void a7r3_hevc_mux_remove(void)
{
    if (!g_installed)
        return;
    a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 7L);
    set_slots(0);
    a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 5L);
    g_installed = 0;
    a7r3_log_str("SDK_HEVC_MUX_RESTORED=1\n");
}

int a7r3_hevc_mux_is_installed(void)
{
    return g_installed;
}
