/* Pure-RAM libmpr.so MP4 muxer-only vtable hook for A7R3 v3.10 HEVC test. */
#include "a7r3_sys.h"

#define A7R3_SYS_MPROTECT   125L

/* Verified A7R3 v3.10 libmpr.so offsets (M4MainRec & M4Rec share 4KB page 0xb3f000) */
#define VT_M4MAIN_OFF       0x00b3fbb8UL /* _ZTV17xavcIfo_M4MainRec + 8 */
#define VT_M4REC_OFF        0x00b3fd08UL /* _ZTV13xavcIfo_M4Rec + 8 */

#define FN_SETATTR3_OFF     0x008fc519UL /* xavcIfo_CommonRec::SetRecAttribute(3-arg, +0x08) */
#define FN_SETATTR2_OFF     0x008fc4b9UL /* xavcIfo_CommonRec::SetRecAttribute(2-arg, +0x0c) */
#define FN_ADDVPS_OFF       0x008fbfb5UL /* xavcIfo_CommonRec::AddVideoParamSet (+0x34) */
#define FN_ADDSPS_OFF       0x008fbf29UL /* xavcIfo_CommonRec::AddSeqParamSet (+0x38) */
#define FN_ADDPPS_OFF       0x008fbe9dUL /* xavcIfo_CommonRec::AddPicParamSet (+0x3c) */

#define VIDEO_CODEC_AVC     3u
#define VIDEO_CODEC_HEVC    0x0fu

#define LOG_PATH            "/tmp_bt/hevc_mpr.log"
#define QUIT_PATH           "/tmp_bt/hevc_mpr_quit"

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*fn)(void *), void *arg)
    __attribute__((weak));
extern int pthread_detach(unsigned long tid)
    __attribute__((weak));

typedef int (*setattr3_fn)(void *self, uint32_t arg1, uint32_t *attr);
typedef int (*setattr2_fn)(void *self, uint32_t *attr);
typedef int (*addps_fn)(void *self, uint32_t arg1, void *buf, uint32_t sz);

static setattr3_fn g_orig_setattr3;
static setattr2_fn g_orig_setattr2;
static addps_fn    g_orig_addvps;
static addps_fn    g_orig_addsps;
static addps_fn    g_orig_addpps;

static volatile uint32_t g_sa3_hits;
static volatile uint32_t g_sa2_hits;
static volatile uint32_t g_vps_hits;
static volatile uint32_t g_sps_hits;
static volatile uint32_t g_pps_hits;

static int hook_setattr3(void *self, uint32_t arg1, uint32_t *attr)
{
    int ret;
    uint32_t obj184 = 0u;

    g_sa3_hits++;
    if (attr && a7r3_pm_readable(attr, 12u)) {
        a7r3_log_hex("HEVC_MPR_SA3_W0=", attr[0]);
        a7r3_log_hex("HEVC_MPR_SA3_W1=", attr[1]);
        a7r3_log_hex("HEVC_MPR_SA3_CODEC=", attr[2]);
        if (attr[2] == VIDEO_CODEC_AVC && a7r3_pm_writable(attr, 12u))
            attr[2] = VIDEO_CODEC_HEVC;
    }
    ret = g_orig_setattr3(self, arg1, attr);
    if (self && a7r3_pm_readable((const uint8_t *)self + 0x184u, 4u))
        obj184 = *(const volatile uint32_t *)((const uint8_t *)self + 0x184u);
    a7r3_log_hex("HEVC_MPR_SA3_RET=", (unsigned long)(uint32_t)ret);
    a7r3_log_hex("HEVC_MPR_SA3_OBJ184=", (unsigned long)obj184);
    return ret;
}

static int hook_setattr2(void *self, uint32_t *attr)
{
    int ret;
    uint32_t obj184 = 0u;

    g_sa2_hits++;
    if (attr && a7r3_pm_readable(attr, 12u)) {
        a7r3_log_hex("HEVC_MPR_SA2_W0=", attr[0]);
        a7r3_log_hex("HEVC_MPR_SA2_W1=", attr[1]);
        a7r3_log_hex("HEVC_MPR_SA2_CODEC=", attr[2]);
        if (attr[2] == VIDEO_CODEC_AVC && a7r3_pm_writable(attr, 12u))
            attr[2] = VIDEO_CODEC_HEVC;
    }
    ret = g_orig_setattr2(self, attr);
    if (self && a7r3_pm_readable((const uint8_t *)self + 0x184u, 4u))
        obj184 = *(const volatile uint32_t *)((const uint8_t *)self + 0x184u);
    a7r3_log_hex("HEVC_MPR_SA2_RET=", (unsigned long)(uint32_t)ret);
    a7r3_log_hex("HEVC_MPR_SA2_OBJ184=", (unsigned long)obj184);
    return ret;
}

static int hook_addvps(void *self, uint32_t arg1, void *buf, uint32_t sz)
{
    int ret = g_orig_addvps(self, arg1, buf, sz);
    uint32_t h = ++g_vps_hits;
    if (h <= 4u) {
        uint32_t obj184 = (self && a7r3_pm_readable((const uint8_t *)self + 0x184u, 4u))
                              ? *(const volatile uint32_t *)((const uint8_t *)self + 0x184u) : 0u;
        a7r3_log_hex("HEVC_MPR_VPS_SZ=", (unsigned long)sz);
        a7r3_log_hex("HEVC_MPR_VPS_RET=", (unsigned long)(uint32_t)ret);
        a7r3_log_hex("HEVC_MPR_VPS_OBJ184=", (unsigned long)obj184);
    }
    return ret;
}

static int hook_addsps(void *self, uint32_t arg1, void *buf, uint32_t sz)
{
    int ret = g_orig_addsps(self, arg1, buf, sz);
    uint32_t h = ++g_sps_hits;
    if (h <= 4u) {
        uint32_t obj184 = (self && a7r3_pm_readable((const uint8_t *)self + 0x184u, 4u))
                              ? *(const volatile uint32_t *)((const uint8_t *)self + 0x184u) : 0u;
        a7r3_log_hex("HEVC_MPR_SPS_SZ=", (unsigned long)sz);
        a7r3_log_hex("HEVC_MPR_SPS_RET=", (unsigned long)(uint32_t)ret);
        a7r3_log_hex("HEVC_MPR_SPS_OBJ184=", (unsigned long)obj184);
    }
    return ret;
}

static int hook_addpps(void *self, uint32_t arg1, void *buf, uint32_t sz)
{
    int ret = g_orig_addpps(self, arg1, buf, sz);
    uint32_t h = ++g_pps_hits;
    if (h <= 4u) {
        uint32_t obj184 = (self && a7r3_pm_readable((const uint8_t *)self + 0x184u, 4u))
                              ? *(const volatile uint32_t *)((const uint8_t *)self + 0x184u) : 0u;
        a7r3_log_hex("HEVC_MPR_PPS_SZ=", (unsigned long)sz);
        a7r3_log_hex("HEVC_MPR_PPS_RET=", (unsigned long)(uint32_t)ret);
        a7r3_log_hex("HEVC_MPR_PPS_OBJ184=", (unsigned long)obj184);
    }
    return ret;
}

static int verify_vtable_slots(unsigned long base, const void *vt_ptr, unsigned long tag)
{
    static const unsigned long slot_offs[5] = { 0x08u, 0x0cu, 0x34u, 0x38u, 0x3cu };
    static const unsigned long fn_offs[5] = {
        FN_SETATTR3_OFF, FN_SETATTR2_OFF, FN_ADDVPS_OFF, FN_ADDSPS_OFF, FN_ADDPPS_OFF
    };
    const uint8_t *vt = (const uint8_t *)vt_ptr;
    unsigned i;

    for (i = 0u; i < 5u; i++) {
        const void *slot_addr = vt + slot_offs[i];
        unsigned long actual, expect;
        if (!a7r3_pm_readable(slot_addr, sizeof(unsigned long))) {
            a7r3_log_hex("HEVC_MPR_VT_UNREADABLE=", tag + i);
            return 0;
        }
        actual = *(const volatile unsigned long *)slot_addr;
        expect = base + fn_offs[i];
        if (actual != expect) {
            a7r3_log_hex("HEVC_MPR_VT_MISMATCH_IDX=", tag + i);
            a7r3_log_hex("HEVC_MPR_VT_ACTUAL=", actual);
            a7r3_log_hex("HEVC_MPR_VT_EXPECT=", expect);
            return 0;
        }
    }
    return 1;
}

static void patch_vtable_slots(void *vt_ptr, const void *const hooks[5])
{
    static const unsigned long slot_offs[5] = { 0x08u, 0x0cu, 0x34u, 0x38u, 0x3cu };
    uint8_t *vt = (uint8_t *)vt_ptr;
    unsigned i;
    for (i = 0u; i < 5u; i++)
        *(volatile uintptr_t *)(vt + slot_offs[i]) = (uintptr_t)hooks[i];
}

static void *hevc_mpr_worker(void *arg)
{
    unsigned long mpr_base, vt_page;
    void *vt_main, *vt_rec;
    long mrc;
    void *hook_ptrs[5];
    void *orig_ptrs[5];

    (void)arg;
    a7r3_log_init(LOG_PATH);
    a7r3_unlink(QUIT_PATH);
    a7r3_log_str("HEVC_MPR_ALIVE\n");
    a7r3_maps_reload();

    mpr_base = a7r3_mod_base("/libmpr.so");
    a7r3_log_hex("HEVC_MPR_BASE=", mpr_base);
    if (!mpr_base) {
        a7r3_log_str("HEVC_MPR_NO_LIBMPR\n");
        return NULL;
    }

    vt_main = (void *)(mpr_base + VT_M4MAIN_OFF);
    vt_rec  = (void *)(mpr_base + VT_M4REC_OFF);
    if (!verify_vtable_slots(mpr_base, vt_main, 0x10u) ||
        !verify_vtable_slots(mpr_base, vt_rec,  0x20u)) {
        a7r3_log_str("HEVC_MPR_VT_VERIFY_FAIL\n");
        return NULL;
    }

    g_orig_setattr3 = (setattr3_fn)(mpr_base + FN_SETATTR3_OFF);
    g_orig_setattr2 = (setattr2_fn)(mpr_base + FN_SETATTR2_OFF);
    g_orig_addvps   = (addps_fn)(mpr_base + FN_ADDVPS_OFF);
    g_orig_addsps   = (addps_fn)(mpr_base + FN_ADDSPS_OFF);
    g_orig_addpps   = (addps_fn)(mpr_base + FN_ADDPPS_OFF);

    orig_ptrs[0] = (void *)(uintptr_t)g_orig_setattr3;
    orig_ptrs[1] = (void *)(uintptr_t)g_orig_setattr2;
    orig_ptrs[2] = (void *)(uintptr_t)g_orig_addvps;
    orig_ptrs[3] = (void *)(uintptr_t)g_orig_addsps;
    orig_ptrs[4] = (void *)(uintptr_t)g_orig_addpps;

    hook_ptrs[0] = (void *)&hook_setattr3;
    hook_ptrs[1] = (void *)&hook_setattr2;
    hook_ptrs[2] = (void *)&hook_addvps;
    hook_ptrs[3] = (void *)&hook_addsps;
    hook_ptrs[4] = (void *)&hook_addpps;

    vt_page = (mpr_base + VT_M4MAIN_OFF) & ~0xfffUL;
    if (((mpr_base + VT_M4REC_OFF + 0x3cu) & ~0xfffUL) != vt_page) {
        a7r3_log_str("HEVC_MPR_VT_CROSS_PAGE\n");
        return NULL;
    }

    mrc = a7r3_sys3(A7R3_SYS_MPROTECT, (long)vt_page, 4096L, 7L);
    a7r3_log_hex("HEVC_MPR_MPROT_RWX=", (unsigned long)mrc);
    if (mrc != 0)
        return NULL;

    patch_vtable_slots(vt_main, (const void *const *)hook_ptrs);
    patch_vtable_slots(vt_rec,  (const void *const *)hook_ptrs);
    a7r3_dsb();
    a7r3_log_str("HEVC_MPR_VTABLE_ARMED=0x1\n");

    while (!a7r3_file_exists(QUIT_PATH))
        a7r3_nanosleep_ms(100u);

    patch_vtable_slots(vt_main, (const void *const *)orig_ptrs);
    patch_vtable_slots(vt_rec,  (const void *const *)orig_ptrs);
    a7r3_dsb();
    mrc = a7r3_sys3(A7R3_SYS_MPROTECT, (long)vt_page, 4096L, 5L);
    a7r3_log_hex("HEVC_MPR_MPROT_RX=", (unsigned long)mrc);

    a7r3_log_hex("HEVC_MPR_TOTAL_SA3=", (unsigned long)g_sa3_hits);
    a7r3_log_hex("HEVC_MPR_TOTAL_SA2=", (unsigned long)g_sa2_hits);
    a7r3_log_hex("HEVC_MPR_TOTAL_VPS=", (unsigned long)g_vps_hits);
    a7r3_log_hex("HEVC_MPR_TOTAL_SPS=", (unsigned long)g_sps_hits);
    a7r3_log_hex("HEVC_MPR_TOTAL_PPS=", (unsigned long)g_pps_hits);
    a7r3_log_str("HEVC_MPR_RESTORED=0x1\n");
    a7r3_log_str("HEVC_MPR_QUIT\n");
    return NULL;
}

__attribute__((constructor, visibility("default")))
void hevc_mpr_init(void)
{
    static int started;
    unsigned long tid = 0;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;
    int (*volatile pdetach)(unsigned long) = pthread_detach;

    if (started || !a7r3_comm_is_im())
        return;
    started = 1;
    if (pcreate && pcreate(&tid, NULL, hevc_mpr_worker, NULL) == 0) {
        if (pdetach && tid)
            pdetach(tid);
    }
}
