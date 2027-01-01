/* Stage 2: Pure-RAM 4-pipeline Custom LUT kernel module for Sony A7R3 v3.10. */
#include <stdint.h>
#include "a7r3_fl4_abi.h"
#include "a7r3_fl4_data.h"
#include "a7r3_bulb14_data.h"
#include "a7r3_aspect43_data.h"
#include "a7r3_staple_data.h"
#include "a7r3_raw_ov_data.h"

/* Verified A7R3 v3.10 av-cam.bin (base 0x635c6000) hook addresses */
#define COORD_VA        0x63d7dd12u
#define GRID_VA         0x63d80826u
#define PGAMMA_VA       0x63da8dccu
#define GAMMA_SITE_VA   0x63db22d8u
#define GAMMA_CAVE_VA   0x63db7984u
#define VID_ENC_VA      0x639e1a4cu
#define VID_CFG_VA      0x639e2608u
#define VID_CCH_VA      0x639cc1bcu
#define VID_DM_PAL_VA   0x639284acu
#define VID_DM_NTSC_VA  0x63928580u
#define VID_DM_24P_VA   0x63d2b88au
#define VID_NRMOV_VA    0x63996930u
#define VID_NRSTL_VA    0x6398f754u
#define A7R3_LEXP_S2_OFF_VA     0x638d1b94u
#define A7R3_LEXP_S2_OFF_ORIG   0xb9bcu
#define A7R3_LEXP_S2_OFF_PATCH  0xe017u
#define A7R3_LEXP_S2_ON_VA      0x638d1c36u
#define A7R3_LEXP_S2_ON_ORIG    0xb328u
#define A7R3_LEXP_S2_ON_PATCH   0xe025u
#define A7R3_WB_AIM_VA          0x63aea4d0u
#define A7R3_WB_STRBPRE_VA      0x63d7cafeu
#define A7R3_WB_LPF_PTR_SLOT_VA 0x64728f9cu
#define A7R3_WB_LPF_TBL_OFF     0x0e04u

#define NR_WRITE      4u
#define FD_SEL        A7R3_LUT_FD_SEL
#define FD_MASK       A7R3_LUT_FD_MASK
#define FD_STAT       A7R3_LUT_FD_STAT
#define FD_ADJ        A7R3_LUT_FD_ADJ
#define FD_TONE       A7R3_LUT_FD_TONE

static uint32_t bank_grids[2][405] __attribute__((aligned(16)));
static A7r3BankPacket bank_rx __attribute__((aligned(16)));

static volatile A7r3LiveSnapshot snapshots[2];
static volatile uint32_t generation;
static volatile uint32_t load_busy;
volatile uint32_t a7r3_last_sampled[A7R3_HOOK_COUNT];
volatile uint32_t a7r3_obs_preview_seg[9];
volatile uint32_t a7r3_obs_photo_seg[9];
volatile uint32_t a7r3_obs_preview_ok;
volatile uint32_t a7r3_obs_photo_ok;
volatile uint32_t a7r3_pp_active;
volatile uint32_t a7r3_gamma_applied[2];
volatile uint32_t a7r3_gamma_bypassed[2];
volatile uint32_t a7r3_obs_preview_native[96];
volatile uint32_t a7r3_obs_preview_nat_ok;
volatile int16_t  a7r3_obs_stock_mat[9];
volatile uint32_t a7r3_obs_stock_mat_ok;
volatile int16_t  a7r3_obs_stock_coef[8];
volatile uint32_t a7r3_obs_stock_coef_ok;
volatile uint32_t a7r3_obs_grid_en;
volatile uint32_t a7r3_obs_grid_ptr;
volatile uint32_t a7r3_gamma_rel_hits[2];
volatile uint32_t a7r3_gamma_profile;
volatile uint32_t a7r3_lut_active_now;
extern volatile uint32_t a7r3_mat_mul_hits;
extern volatile uint32_t a7r3_mat_restore_hits;

static unsigned long (*fn_copy_from_user)(void *, const void *, unsigned long);
static int (*fn_capable)(int);
static long (*fn_probe_read)(void *, const void *, unsigned long);

extern unsigned long kallsyms_lookup_name(const char *name);
extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);
extern void on_each_cpu(void (*func)(void *), void *info, int wait);

extern void stub_entry(void);
extern void photo_gamma_entry(void);
extern void preview_gamma_entry(void);
extern void grid_adapter_entry(uint8_t *dest, const uint8_t *compact);
extern int a7r3_backup_read_entry(uint32_t id, void *out_buf);
extern void a7r3_lv_basecrop_entry(uint16_t *out_wh, uint32_t aspect, uint32_t size);
extern uint32_t a7r3_resize_fill_entry(void *ctx, void *param, uint32_t flags);
extern void a7r3_rc_resize_entry(void);
extern uint32_t a7r3_ar_stage_entry(void *stage_arg);
extern volatile uint32_t a7r3_ar_fix_hits;
extern volatile uint32_t a7r3_av_fix_hits;
extern int video_enc_param_entry(uint8_t *enc_obj, uint8_t *start_param);
extern int video_cfg_param_entry(uint8_t *enc_obj, const uint8_t *cfg_in);
extern int video_cch_entry(void *ch_ctx, uint8_t *param, uint32_t mode);
extern volatile uint32_t a7r3_hevc_active;
extern uint32_t video_dm_pal_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                   uint32_t movie_size, uint32_t arg4);
extern uint32_t video_dm_ntsc_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                    uint32_t movie_size, uint32_t arg4, uint32_t arg5);
extern uint32_t video_dm_24p_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                   uint32_t movie_size, uint32_t arg4);
extern void video_nrmov_entry(uint8_t *out6, const uint8_t *param);
extern void video_nrstl_entry(uint8_t *out8, uint8_t *out4, const uint8_t *param);

extern volatile uint32_t a7r3_vid_enc_hits;
extern volatile uint32_t a7r3_vid_enc_applied;
extern volatile uint32_t a7r3_vid_last_stype;
extern volatile uint32_t a7r3_vid_last_w;
extern volatile uint32_t a7r3_vid_big_info[6];
extern volatile uint32_t a7r3_vid_cch_info[6];
extern volatile uint32_t a7r3_vid_last_h;
extern volatile uint32_t a7r3_vid_last_orig_nal;
extern volatile uint32_t a7r3_vid_last_new_nal;
extern volatile uint32_t a7r3_vid_last_orig_lvl;
extern volatile uint32_t a7r3_vid_last_new_lvl;
extern volatile uint32_t a7r3_vid_last_orig_gop;
extern volatile uint32_t a7r3_vid_last_new_gop;
extern volatile uint32_t a7r3_vid_last_prof;
extern volatile uint32_t a7r3_vid_dm_hits;
extern volatile uint32_t a7r3_vid_dm_applied;
extern volatile uint32_t a7r3_vid_last_dm_kind;
extern volatile uint32_t a7r3_vid_last_dm_msize;
extern volatile uint32_t a7r3_vid_last_dm_orig;
extern volatile uint32_t a7r3_vid_last_dm_new;
extern volatile uint32_t a7r3_vid_nrmov_hits;
extern volatile uint32_t a7r3_vid_nrmov_applied;
extern volatile uint32_t a7r3_vid_nrstl_hits;
extern volatile uint32_t a7r3_vid_nrstl_applied;
extern void a7r3_staple_feat_entry(void);
/* bulb14 uses clean in-place tail patch at A7R3_BULB14_VA (0x6390bafe). */
extern volatile uint32_t a7r3_staple_human_hits;
extern volatile uint32_t a7r3_staple_animal_hits;

extern void a7r3_wb_aim_entry(void);
extern void a7r3_wb_strbpre_entry(void);
extern volatile A7r3WbConfig a7r3_wb_cfg;
extern volatile uint32_t a7r3_wb_aim_hits;
extern volatile uint32_t a7r3_wb_strb_hits;
extern volatile uint16_t a7r3_wb_obs_r;
extern volatile uint16_t a7r3_wb_obs_b;
extern volatile uint16_t a7r3_wb_lock_r;
extern volatile uint16_t a7r3_wb_lock_b;
extern volatile uint32_t a7r3_wb_lock_latched;
extern volatile uint16_t a7r3_wb_obs_strb_r;
extern volatile uint16_t a7r3_wb_obs_strb_b;
extern volatile uint8_t  a7r3_wb_obs_strb_amb;

static uint32_t *syscall_table;
static uint32_t orig_write;
static volatile int bulb14_state = -1;
volatile uint32_t a7r3_aspect43_enabled;
volatile uint32_t a7r3_aspect11_active;
volatile uint32_t a7r3_aspect235_active;
volatile uint32_t a7r3_aspect43_bk_hits;
static volatile int aspect43_state = -1;
static int aspect43_bk_hooked;
static int aspect43_lv_hooked;
static int aspect43_ar_hooked;
static int aspect43_av_hooked;
static int aspect43_ars_hooked;
static int aspect43_bc_saved;
static uint32_t aspect43_bc_orig[3];
volatile uint32_t a7r3_aspect169_bc_orig[3];
static unsigned char backup_read_patch[12];
static unsigned char lv_basecrop_patch[12];
static unsigned char resize_fill_patch[12];
static unsigned char rc_resize_patch[12];
static unsigned char ar_stage_patch[12];

volatile A7r3VideoConfig a7r3_video_cfg;
static volatile int video_hooks_state = -1;
static volatile int vid_nr_hooks_state = -1;
static unsigned char vid_enc_patch[12];
static unsigned char vid_cfg_patch[12];
static unsigned char vid_cch_patch[12];
static unsigned char vid_dm_pal_patch[12];
static unsigned char vid_dm_ntsc_patch[12];
static unsigned char vid_dm_24p_patch[12];
static unsigned char vid_nrmov_patch[12];
static unsigned char vid_nrstl_patch[12];
static unsigned char staple_feat_patch[A7R3_STAPLE_FEAT_LEN];
static volatile int staple_state = -1;
static int longexp_state = -1;
static volatile int wb_hooks_state = -1;
static unsigned char wb_aim_patch[14];
static unsigned char wb_strbpre_patch[14];
static uint8_t wb_lpf_orig[6];
static uint32_t wb_lpf_orig_ptr;
static int wb_lpf_saved;
static int wb_lpf_applied;

static const unsigned char wb_aim_orig[14] = {
    0x33, 0x46, 0x01, 0x99, 0x22, 0x46, 0xa5, 0xf8, 0x54, 0xb0, 0xa5, 0xf8, 0x56, 0x80
};
static const unsigned char wb_strbpre_orig[14] = {
    0x70, 0xb5, 0x0c, 0x46, 0x01, 0xf5, 0x84, 0x71, 0x05, 0x46, 0x5e, 0xf5, 0x96, 0xfd
};

static const unsigned char vid_enc_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x41, 0x05, 0x46, 0x90, 0xf8, 0x04, 0x38, 0x88, 0xb0
};
static const unsigned char vid_cfg_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x43, 0x04, 0x46, 0x00, 0xf5, 0xdc, 0x60, 0x89, 0xb0
};
static const unsigned char vid_cch_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x4f, 0x0d, 0x46, 0x8d, 0xb0, 0x92, 0x46, 0x48, 0x69
};
static const unsigned char vid_dm_pal_orig[12] = {
    0xf8, 0xb5, 0x0d, 0x46, 0x31, 0x4c, 0x16, 0x46, 0x06, 0x9f, 0x7c, 0x44
};
static const unsigned char vid_dm_ntsc_orig[12] = {
    0xf8, 0xb5, 0x16, 0x46, 0x47, 0x4c, 0x0d, 0x46, 0x06, 0x9f, 0x7c, 0x44
};
static const unsigned char vid_dm_24p_orig[12] = {
    0x38, 0xb5, 0x14, 0x46, 0x04, 0x9d, 0x18, 0xbb, 0x04, 0x2b, 0x27, 0xd1
};
static const unsigned char vid_nrmov_orig[12] = {
    0xca, 0x6d, 0xf8, 0xb5, 0x07, 0x2a, 0x58, 0x4b, 0x04, 0x46, 0x7b, 0x44
};
static const unsigned char vid_nrstl_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x41, 0x0e, 0x46, 0x51, 0x6c, 0x14, 0x46, 0x79, 0x4b
};

static void invalidate_instructions(void *arg);
static int bytes_equal(const unsigned char *a, const unsigned char *b, unsigned int n);
static void flush_line(unsigned long addr);

static int bulb14_probe_live(void)
{
    const unsigned char *tail = (const unsigned char *)(uintptr_t)A7R3_BULB14_VA;
    if (a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_ORIG, A7R3_BULB14_LEN))
        return 0;
    if (a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_CLEAN_PATCH, A7R3_BULB14_LEN))
        return 1;
    if (a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_PATCH, A7R3_BULB14_LEN))
        return 1; /* legacy flashed 0x6390bafe patch works & is recognized as ON */
    return -1;
}

static int do_bulb14_toggle(void *arg)
{
    int want_on = *(const int *)arg;
    const unsigned char *tail = (const unsigned char *)(uintptr_t)A7R3_BULB14_VA;
    const unsigned char *target = want_on ? A7R3_BULB14_CLEAN_PATCH : A7R3_BULB14_ORIG;
    int cur;

    cur = bulb14_probe_live();
    if (cur < 0)
        return -22;
    if (want_on && a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_CLEAN_PATCH, A7R3_BULB14_LEN))
        return 0;
    if (!want_on && a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_ORIG, A7R3_BULB14_LEN))
        return 0;

    a7r3_bulb14_write_clean(want_on);
    a7r3_bulb14_flush_caches();
    if (!a7r3_bulb14_bytes_eq(tail, target, A7R3_BULB14_LEN)) {
        a7r3_bulb14_write_clean(cur ? 1 : 0);
        a7r3_bulb14_flush_caches();
        return -5;
    }
    return 0;
}

static long bulb14_control(unsigned long cmd)
{
    int want_on, ret;

    if (cmd == A7R3_BULB14_CMD_QUERY) {
        int s = bulb14_probe_live();
        bulb14_state = s;
        return (s >= 0) ? (long)s : -19L;
    }
    if (cmd != A7R3_BULB14_CMD_OFF && cmd != A7R3_BULB14_CMD_ON)
        return -22L;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    want_on = (cmd == A7R3_BULB14_CMD_ON) ? 1 : 0;
    ret = stop_machine(do_bulb14_toggle, &want_on, 0);
    if (ret != 0)
        return (long)ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    bulb14_state = want_on;
    printk("a7r3_fl4: bulb14=%d (clean in-place @%08x)\n", bulb14_state, A7R3_BULB14_VA);
    return (long)bulb14_state;
}

static void flush_aspect43_caches(void)
{
    flush_line(A7R3_SA_ASPECT_VA);
    flush_line(A7R3_SA_ASPECT_VA + A7R3_SA_ASPECT_LEN - 1u);
    flush_line(A7R3_BACKUP_READ_VA);
    flush_line(A7R3_BACKUP_READ_VA + 11u);
    flush_line(A7R3_LV_BASECROP_VA);
    flush_line(A7R3_LV_BASECROP_VA + 11u);
    flush_line(A7R3_RESIZE_FILL_VA);
    flush_line(A7R3_RESIZE_FILL_VA + 11u);
    flush_line(A7R3_RC_RESIZE_VA);
    flush_line(A7R3_RC_RESIZE_VA + 11u);
    flush_line(A7R3_AR_STAGE_VA);
    flush_line(A7R3_AR_STAGE_VA + 11u);
    flush_line(A7R3_BASECROP_169_VA);
    flush_line(A7R3_BASECROP_169_VA + A7R3_BASECROP_43_LEN - 1u);
    flush_line(A7R3_BASECROP_43_VA);
    flush_line(A7R3_BASECROP_43_VA + A7R3_BASECROP_43_LEN - 1u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

static int aspect43_probe_live(void)
{
    const unsigned char *sa = (const unsigned char *)(uintptr_t)A7R3_SA_ASPECT_VA;
    const unsigned char *bk = (const unsigned char *)(uintptr_t)A7R3_BACKUP_READ_VA;
    const unsigned char *lv = (const unsigned char *)(uintptr_t)A7R3_LV_BASECROP_VA;
    const unsigned char *rf = (const unsigned char *)(uintptr_t)A7R3_RESIZE_FILL_VA;
    const unsigned char *rc = (const unsigned char *)(uintptr_t)A7R3_RC_RESIZE_VA;
    const unsigned char *as = (const unsigned char *)(uintptr_t)A7R3_AR_STAGE_VA;
    const volatile uint32_t *bc43  = (const volatile uint32_t *)(uintptr_t)A7R3_BASECROP_43_VA;
    const volatile uint32_t *bc169 = (const volatile uint32_t *)(uintptr_t)A7R3_BASECROP_169_VA;
    int sa_patched = 0;
    int bk_ok = 0;
    int lv_ok = 0;
    int ar_ok = 0;
    int av_ok = 0;
    int ars_ok = 0;
    unsigned int i;

    if (bytes_equal(sa, A7R3_SA_ASPECT_ORIG, A7R3_SA_ASPECT_LEN))
        sa_patched = 0;
    else if (bytes_equal(sa, A7R3_SA_ASPECT_PATCH, A7R3_SA_ASPECT_LEN))
        sa_patched = 1;
    else
        return -1;

    for (i = 0u; i < 3u; i++) {
        if (bc43[i * 2u] != A7R3_BASECROP_43_IDS[i] ||
            bc169[i * 2u] != A7R3_BASECROP_169_IDS[i])
            return -1;
    }

    if (bytes_equal(bk, A7R3_BACKUP_READ_ORIG, A7R3_BACKUP_READ_LEN)) {
        bk_ok = 1;
    } else if (bytes_equal(bk, backup_read_patch, 12u) &&
               bytes_equal(bk + 12u, A7R3_BACKUP_READ_ORIG + 12u, A7R3_BACKUP_READ_LEN - 12u)) {
        bk_ok = 1;
        aspect43_bk_hooked = 1;
    }
    if (!bk_ok)
        return -1;

    if (bytes_equal(lv, A7R3_LV_BASECROP_ORIG, A7R3_LV_BASECROP_LEN)) {
        lv_ok = 1;
    } else if (bytes_equal(lv, lv_basecrop_patch, 12u) &&
               bytes_equal(lv + 12u, A7R3_LV_BASECROP_ORIG + 12u, A7R3_LV_BASECROP_LEN - 12u)) {
        lv_ok = 1;
        aspect43_lv_hooked = 1;
    }
    if (!lv_ok)
        return -1;

    if (bytes_equal(rf, A7R3_RESIZE_FILL_ORIG, A7R3_RESIZE_FILL_LEN)) {
        ar_ok = 1;
    } else if (bytes_equal(rf, resize_fill_patch, 12u)) {
        ar_ok = 1;
        aspect43_ar_hooked = 1;
    }
    if (!ar_ok)
        return -1;

    if (bytes_equal(rc, A7R3_RC_RESIZE_ORIG, A7R3_RC_RESIZE_LEN)) {
        av_ok = 1;
    } else if (bytes_equal(rc, rc_resize_patch, 12u)) {
        av_ok = 1;
        aspect43_av_hooked = 1;
    }
    if (!av_ok)
        return -1;

    if (bytes_equal(as, A7R3_AR_STAGE_ORIG, A7R3_AR_STAGE_LEN)) {
        ars_ok = 1;
    } else if (bytes_equal(as, ar_stage_patch, 12u)) {
        ars_ok = 1;
        aspect43_ars_hooked = 1;
    }
    if (!ars_ok)
        return -1;

    return (sa_patched && a7r3_aspect43_enabled) ? 1 : 0;
}

static int do_aspect43_toggle(void *arg)
{
    int want_on = *(const int *)arg;
    volatile uint32_t *bc43  = (volatile uint32_t *)(uintptr_t)A7R3_BASECROP_43_VA;
    volatile uint32_t *bc169 = (volatile uint32_t *)(uintptr_t)A7R3_BASECROP_169_VA;
    volatile unsigned char *bk_dst = (volatile unsigned char *)(uintptr_t)A7R3_BACKUP_READ_VA;
    volatile unsigned char *lv_dst = (volatile unsigned char *)(uintptr_t)A7R3_LV_BASECROP_VA;
    volatile unsigned char *rf_dst = (volatile unsigned char *)(uintptr_t)A7R3_RESIZE_FILL_VA;
    volatile unsigned char *rc_dst = (volatile unsigned char *)(uintptr_t)A7R3_RC_RESIZE_VA;
    volatile unsigned char *as_dst = (volatile unsigned char *)(uintptr_t)A7R3_AR_STAGE_VA;
    int cur = aspect43_probe_live();
    unsigned int i;

    if (cur < 0)
        return -22;

    if (!aspect43_bc_saved) {
        for (i = 0u; i < 3u; i++) {
            aspect43_bc_orig[i]       = bc43[i * 2u + 1u];
            a7r3_aspect169_bc_orig[i] = bc169[i * 2u + 1u];
        }
        aspect43_bc_saved = 1;
    }

    if (want_on) {
        if (!aspect43_bk_hooked) {
            for (i = 0u; i < 12u; i++)
                bk_dst[i] = backup_read_patch[i];
            if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_BACKUP_READ_VA,
                             backup_read_patch, 12u)) {
                for (i = 0u; i < 12u; i++)
                    bk_dst[i] = A7R3_BACKUP_READ_ORIG[i];
                flush_aspect43_caches();
                return -5;
            }
            aspect43_bk_hooked = 1;
        }
        if (!aspect43_lv_hooked) {
            for (i = 0u; i < 12u; i++)
                lv_dst[i] = lv_basecrop_patch[i];
            if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_LV_BASECROP_VA,
                             lv_basecrop_patch, 12u)) {
                for (i = 0u; i < 12u; i++)
                    lv_dst[i] = A7R3_LV_BASECROP_ORIG[i];
                flush_aspect43_caches();
                return -5;
            }
            aspect43_lv_hooked = 1;
        }
        if (!aspect43_ar_hooked) {
            for (i = 0u; i < 12u; i++)
                rf_dst[i] = resize_fill_patch[i];
            if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_RESIZE_FILL_VA,
                             resize_fill_patch, 12u)) {
                for (i = 0u; i < 12u; i++)
                    rf_dst[i] = A7R3_RESIZE_FILL_ORIG[i];
                flush_aspect43_caches();
                return -5;
            }
            aspect43_ar_hooked = 1;
        }
        if (!aspect43_av_hooked) {
            for (i = 0u; i < 12u; i++)
                rc_dst[i] = rc_resize_patch[i];
            if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_RC_RESIZE_VA,
                             rc_resize_patch, 12u)) {
                for (i = 0u; i < 12u; i++)
                    rc_dst[i] = A7R3_RC_RESIZE_ORIG[i];
                flush_aspect43_caches();
                return -5;
            }
            aspect43_av_hooked = 1;
        }
        if (!aspect43_ars_hooked) {
            for (i = 0u; i < 12u; i++)
                as_dst[i] = ar_stage_patch[i];
            if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_AR_STAGE_VA,
                             ar_stage_patch, 12u)) {
                for (i = 0u; i < 12u; i++)
                    as_dst[i] = A7R3_AR_STAGE_ORIG[i];
                flush_aspect43_caches();
                return -5;
            }
            aspect43_ars_hooked = 1;
        }
        *(volatile uint16_t *)(uintptr_t)A7R3_SA_ASPECT_HW_VA = A7R3_SA_ASPECT_HW_PATCH;
        {
            const uint32_t *want_dims = a7r3_aspect11_active
                ? A7R3_BASECROP_11_DIMS
                : A7R3_BASECROP_43_DIMS;
            for (i = 0u; i < 3u; i++)
                bc43[i * 2u + 1u] = want_dims[i];
            flush_aspect43_caches();
            if (*(const volatile uint16_t *)(uintptr_t)A7R3_SA_ASPECT_HW_VA != A7R3_SA_ASPECT_HW_PATCH ||
                bc43[1] != want_dims[0] ||
                bc43[3] != want_dims[1] ||
                bc43[5] != want_dims[2]) {
                *(volatile uint16_t *)(uintptr_t)A7R3_SA_ASPECT_HW_VA = A7R3_SA_ASPECT_HW_ORIG;
                for (i = 0u; i < 3u; i++)
                    bc43[i * 2u + 1u] = aspect43_bc_orig[i];
                flush_aspect43_caches();
                return -5;
            }
        }
        a7r3_aspect43_enabled = 1u;
    } else {
        a7r3_aspect235_active = 0u;
        a7r3_aspect11_active = 0u;
        a7r3_aspect43_enabled = 0u;
        *(volatile uint16_t *)(uintptr_t)A7R3_SA_ASPECT_HW_VA = A7R3_SA_ASPECT_HW_ORIG;
        for (i = 0u; i < 3u; i++) {
            bc43[i * 2u + 1u]  = aspect43_bc_orig[i];
            bc169[i * 2u + 1u] = a7r3_aspect169_bc_orig[i];
        }
    }

    flush_aspect43_caches();
    return 0;
}

static int do_aspect11_toggle(void *arg)
{
    int want_11 = *(const int *)arg;
    volatile uint32_t *bc43 = (volatile uint32_t *)(uintptr_t)A7R3_BASECROP_43_VA;
    unsigned int i;

    if (!a7r3_aspect43_enabled || !aspect43_bc_saved)
        return -22;

    if (want_11) {
        for (i = 0u; i < 3u; i++)
            bc43[i * 2u + 1u] = A7R3_BASECROP_11_DIMS[i];
        flush_aspect43_caches();
        if (bc43[1] != A7R3_BASECROP_11_DIMS[0] ||
            bc43[3] != A7R3_BASECROP_11_DIMS[1] ||
            bc43[5] != A7R3_BASECROP_11_DIMS[2]) {
            for (i = 0u; i < 3u; i++)
                bc43[i * 2u + 1u] = A7R3_BASECROP_43_DIMS[i];
            flush_aspect43_caches();
            return -5;
        }
        a7r3_aspect11_active = 1u;
    } else {
        a7r3_aspect11_active = 0u;
        for (i = 0u; i < 3u; i++)
            bc43[i * 2u + 1u] = A7R3_BASECROP_43_DIMS[i];
        flush_aspect43_caches();
    }
    return 0;
}

static int do_aspect235_toggle(void *arg)
{
    int want_235 = *(const int *)arg;
    volatile uint32_t *bc169 = (volatile uint32_t *)(uintptr_t)A7R3_BASECROP_169_VA;
    unsigned int i;

    if (!a7r3_aspect43_enabled || !aspect43_bc_saved)
        return -22;

    if (want_235) {
        for (i = 0u; i < 3u; i++)
            bc169[i * 2u + 1u] = A7R3_BASECROP_235_DIMS[i];
        flush_aspect43_caches();
        if (bc169[1] != A7R3_BASECROP_235_DIMS[0] ||
            bc169[3] != A7R3_BASECROP_235_DIMS[1] ||
            bc169[5] != A7R3_BASECROP_235_DIMS[2]) {
            for (i = 0u; i < 3u; i++)
                bc169[i * 2u + 1u] = a7r3_aspect169_bc_orig[i];
            flush_aspect43_caches();
            return -5;
        }
        a7r3_aspect235_active = 1u;
    } else {
        a7r3_aspect235_active = 0u;
        for (i = 0u; i < 3u; i++)
            bc169[i * 2u + 1u] = a7r3_aspect169_bc_orig[i];
        flush_aspect43_caches();
    }
    return 0;
}

static long aspect43_control(unsigned long cmd)
{
    int want_on, ret;

    if (cmd == A7R3_ASPECT43_CMD_QUERY) {
        int s = aspect43_probe_live();
        aspect43_state = s;
        return (s >= 0) ? (long)s : -19L;
    }
    if (cmd == A7R3_ASPECT43_CMD_235_QUERY) {
        return a7r3_aspect235_active ? 1L : 0L;
    }
    if (cmd == A7R3_ASPECT43_CMD_235_OFF || cmd == A7R3_ASPECT43_CMD_235_ON) {
        if (!fn_capable(21)) /* CAP_SYS_ADMIN */
            return -1L;
        want_on = (cmd == A7R3_ASPECT43_CMD_235_ON) ? 1 : 0;
        ret = stop_machine(do_aspect235_toggle, &want_on, 0);
        if (ret != 0)
            return (long)ret;
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_fl4: aspect235=%u\n", a7r3_aspect235_active);
        return (long)a7r3_aspect235_active;
    }
    if (cmd == A7R3_ASPECT43_CMD_11_QUERY) {
        return a7r3_aspect11_active ? 1L : 0L;
    }
    if (cmd == A7R3_ASPECT43_CMD_11_OFF || cmd == A7R3_ASPECT43_CMD_11_ON) {
        if (!fn_capable(21)) /* CAP_SYS_ADMIN */
            return -1L;
        want_on = (cmd == A7R3_ASPECT43_CMD_11_ON) ? 1 : 0;
        ret = stop_machine(do_aspect11_toggle, &want_on, 0);
        if (ret != 0)
            return (long)ret;
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_fl4: aspect11=%u\n", a7r3_aspect11_active);
        return (long)a7r3_aspect11_active;
    }
    if (cmd != A7R3_ASPECT43_CMD_OFF && cmd != A7R3_ASPECT43_CMD_ON)
        return -22L;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    want_on = (cmd == A7R3_ASPECT43_CMD_ON) ? 1 : 0;
    ret = stop_machine(do_aspect43_toggle, &want_on, 0);
    if (ret != 0)
        return (long)ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    aspect43_state = want_on;
    printk("a7r3_fl4: aspect43=%d a11=%u a235=%u bk_hooked=%d\n",
           aspect43_state, a7r3_aspect11_active, a7r3_aspect235_active, aspect43_bk_hooked);
    return (long)aspect43_state;
}

static void k_copy(void *dst, const void *src, unsigned long n)
{
    volatile uint8_t *d = (volatile uint8_t *)dst;
    const volatile uint8_t *s = (const volatile uint8_t *)src;
    unsigned long i;
    for (i = 0; i < n; i++)
        d[i] = s[i];
}

void *memcpy(void *dst, const void *src, size_t n)
{
    k_copy(dst, src, (unsigned long)n);
    return dst;
}

static inline void data_barrier(void)
{
    __asm__ volatile(".inst 0xf57ff05b" ::: "memory"); /* dmb ish */
}

static int try_lock_writer(void)
{
    uint32_t old, failed;
    do {
        __asm__ volatile(
            ".arch armv7-a\n"
            "ldrex %0, [%2]\n"
            "cmp %0, #0\n"
            "bne 1f\n"
            "strex %1, %3, [%2]\n"
            "b 2f\n"
            "1: clrex\n"
            "2:\n"
            ".arch armv5te\n"
            : "=&r"(old), "=&r"(failed)
            : "r"(&load_busy), "r"(1u)
            : "cc", "memory");
        if (old)
            return 0;
    } while (failed);
    data_barrier();
    return 1;
}

void a7r3_read_snapshot(A7r3LiveSnapshot *snapshot)
{
    uint32_t observed;
    uint8_t *dest = (uint8_t *)snapshot;
    do {
        const volatile uint8_t *source;
        unsigned int i;
        observed = generation;
        data_barrier();
        source = (const volatile uint8_t *)&snapshots[observed & 1u];
        for (i = 0; i < sizeof(*snapshot); i++)
            dest[i] = source[i];
        data_barrier();
    } while (observed != generation);
}

static void publish_off(uint32_t mask)
{
    uint32_t next = generation + 1u;
    volatile A7r3LiveSnapshot *out = &snapshots[next & 1u];
    unsigned int i;

    out->generation = next;
    out->sel = 0u;
    out->mask = mask & 15u;
    out->flags = 0u;
    out->tone_low = 0;
    out->tone_high = 0;
    out->fade_floor = 0u;
    out->strength10 = 10u;
    out->restore_grid = snapshots[generation & 1u].restore_grid;
    for (i = 0u; i < 9u; i++)
        out->matrix[i] = ((i & 3u) == 0u) ? 1024 : 0;
    for (i = 0u; i < 8u; i++)
        out->coef[i] = (i < 4u) ? 0 : 128;
    for (i = 0u; i < 96u; i++)
        out->gamma[i] = A7R3_STOCK_GAMMA[i];
    out->grid = A7R3_ZERO_GRID_1620;
    data_barrier();
    generation = next;
    a7r3_lut_active_now = 0u;
}

static void publish_bank(const A7r3BankPacket *pkt)
{
    uint32_t next = generation + 1u;
    uint32_t slot = next & 1u;
    volatile A7r3LiveSnapshot *out = &snapshots[slot];
    unsigned int i;

    out->generation = next;
    out->sel = pkt->sel;
    out->mask = pkt->mask & 15u;
    out->flags = pkt->flags;
    out->tone_low = 0;
    out->tone_high = 0;
    out->fade_floor = 0u;
    out->strength10 = 10u;
    out->restore_grid = snapshots[generation & 1u].restore_grid;
    if (pkt->sel && (out->mask & 8u))
        out->restore_grid = next ? next : 1u;

    for (i = 0u; i < 9u; i++)
        out->matrix[i] = pkt->matrix[i];
    for (i = 0u; i < 8u; i++)
        out->coef[i] = pkt->coef[i];
    for (i = 0u; i < 96u; i++)
        out->gamma[i] = pkt->gamma96[i];

    if (pkt->grid_enabled) {
        for (i = 0u; i < 405u; i++)
            bank_grids[slot][i] = pkt->grid1620[i] & 0x007F7F7Fu;
        out->grid = bank_grids[slot];
    } else {
        out->grid = A7R3_ZERO_GRID_1620;
    }

    data_barrier();
    generation = next;
}

static long write_bank_packet(const void *buf, unsigned long count)
{
    unsigned int i;

    if (!buf && count == A7R3_LUT_BANK_CMD_PROBE)
        return 0; /* ABI v2 probe */
    if (!buf && count == A7R3_LUT_BANK_CMD_CAPS)
        return (long)(A7R3_LUT_CAP_GAMMA_REL | A7R3_LUT_CAP_PP_ALLOW |
                      A7R3_LUT_CAP_PROF_MATCH | A7R3_LUT_CAP_GAMMA_REL177);
    if (!buf && count == A7R3_LUT_BANK_CMD_STATUS) {
        uint32_t st = (a7r3_pp_active ? 1u : 0u) |
                      ((a7r3_obs_preview_ok ? 1u : 0u) << 1) |
                      ((a7r3_obs_photo_ok ? 1u : 0u) << 2) |
                      ((a7r3_gamma_profile & 7u) << 4) |
                      ((a7r3_lut_active_now ? 1u : 0u) << 7);
        return (long)st;
    }
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1;
    if (!buf && count == A7R3_LUT_BANK_CMD_OFF) {
        if (generation == UINT32_MAX)
            return -75;
        publish_off(snapshots[generation & 1u].mask);
        return 0;
    }
    if (!buf || count != sizeof(bank_rx))
        return -22;
    if (generation == UINT32_MAX)
        return -75;
    if ((uintptr_t)buf > UINTPTR_MAX - sizeof(bank_rx) ||
        fn_copy_from_user(&bank_rx, buf, sizeof(bank_rx)))
        return -14;

    if (bank_rx.sel > A7R3_LUT_MAX_LOOKS_V2 || bank_rx.mask > 15u ||
        bank_rx.grid_enabled > 1u || bank_rx.pad0 != 0u)
        return -22;
    for (i = 0u; i < 9u; i++)
        if (bank_rx.matrix[i] < -4096 || bank_rx.matrix[i] > 4096)
            return -22;
    for (i = 0u; i < 8u; i++)
        if (bank_rx.coef[i] < (i < 4u ? -256 : 0) || bank_rx.coef[i] > 255)
            return -22;
    if (bank_rx.flags & A7R3_LUT_FLAG_GAMMA_REL) {
        const uint16_t *t = (const uint16_t *)bank_rx.gamma96;
        unsigned int n_knots = (bank_rx.flags & A7R3_LUT_FLAG_GAMMA_REL177) ? 177u : 129u;
        for (i = 0u; i < n_knots; i++) {
            if (t[i] > 1023u || (i && t[i] < t[i - 1u]))
                return -22;
        }
    } else {
        for (i = 0u; i < 96u; i++)
            if (bank_rx.gamma96[i] > 1023u || (i && bank_rx.gamma96[i] < bank_rx.gamma96[i - 1u]))
                return -22;
    }

    if (!bank_rx.sel)
        publish_off(bank_rx.mask);
    else
        publish_bank(&bank_rx);
    return 0;
}

static void flush_video_caches(void)
{
    flush_line(VID_ENC_VA);
    flush_line(VID_ENC_VA + 11u);
    flush_line(VID_CFG_VA);
    flush_line(VID_CFG_VA + 11u);
    flush_line(VID_CCH_VA);
    flush_line(VID_CCH_VA + 11u);
    flush_line(VID_DM_PAL_VA);
    flush_line(VID_DM_PAL_VA + 11u);
    flush_line(VID_DM_NTSC_VA);
    flush_line(VID_DM_NTSC_VA + 11u);
    flush_line(VID_DM_24P_VA);
    flush_line(VID_DM_24P_VA + 11u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static int video_probe_live(void)
{
    static const uintptr_t addrs[6] = {
        VID_ENC_VA, VID_CFG_VA, VID_CCH_VA, VID_DM_PAL_VA, VID_DM_NTSC_VA, VID_DM_24P_VA
    };
    const unsigned char *const origs[6] = {
        vid_enc_orig, vid_cfg_orig, vid_cch_orig, vid_dm_pal_orig, vid_dm_ntsc_orig, vid_dm_24p_orig
    };
    const unsigned char *const patches[6] = {
        vid_enc_patch, vid_cfg_patch, vid_cch_patch, vid_dm_pal_patch, vid_dm_ntsc_patch, vid_dm_24p_patch
    };
    int seen_orig = 0, seen_patch = 0;
    unsigned int i;

    for (i = 0u; i < 6u; i++) {
        const unsigned char *live = (const unsigned char *)addrs[i];
        if (bytes_equal(live, origs[i], 12u))
            seen_orig++;
        else if (bytes_equal(live, patches[i], 12u))
            seen_patch++;
        else
            return -1;
    }
    if (seen_patch == 6)
        return 1;
    if (seen_orig == 6)
        return 0;
    return -1;
}

static int do_video_toggle(void *arg)
{
    int want_hook = *(const int *)arg;
    static const uintptr_t addrs[6] = {
        VID_ENC_VA, VID_CFG_VA, VID_CCH_VA, VID_DM_PAL_VA, VID_DM_NTSC_VA, VID_DM_24P_VA
    };
    const unsigned char *const origs[6] = {
        vid_enc_orig, vid_cfg_orig, vid_cch_orig, vid_dm_pal_orig, vid_dm_ntsc_orig, vid_dm_24p_orig
    };
    const unsigned char *const patches[6] = {
        vid_enc_patch, vid_cfg_patch, vid_cch_patch, vid_dm_pal_patch, vid_dm_ntsc_patch, vid_dm_24p_patch
    };
    int cur = video_probe_live();
    unsigned int i, j;

    if (cur < 0)
        return -22;
    if (cur == want_hook)
        return 0;

    for (i = 0u; i < 6u; i++) {
        volatile unsigned char *dst = (volatile unsigned char *)addrs[i];
        const unsigned char *src = want_hook ? patches[i] : origs[i];
        const unsigned char *rbk = want_hook ? origs[i] : patches[i];
        for (j = 0u; j < 12u; j++)
            dst[j] = src[j];
        if (!bytes_equal((const unsigned char *)addrs[i], src, 12u)) {
            do {
                volatile unsigned char *rdst = (volatile unsigned char *)addrs[i];
                const unsigned char *rsrc = want_hook ? origs[i] : patches[i];
                (void)rbk;
                for (j = 0u; j < 12u; j++)
                    rdst[j] = rsrc[j];
            } while (i-- != 0u);
            flush_video_caches();
            return -5;
        }
    }
    flush_video_caches();
    return 0;
}

static int video_set_hooked(int want_hook)
{
    int ret = stop_machine(do_video_toggle, &want_hook, 0);
    if (ret != 0)
        return ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    video_hooks_state = want_hook;
    return 0;
}

static void flush_vid_nr_caches(void)
{
    flush_line(VID_NRMOV_VA);
    flush_line(VID_NRMOV_VA + 11u);
    flush_line(VID_NRSTL_VA);
    flush_line(VID_NRSTL_VA + 11u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static int vid_nr_probe_live(void)
{
    static const uintptr_t addrs[2] = { VID_NRMOV_VA, VID_NRSTL_VA };
    const unsigned char *const origs[2] = { vid_nrmov_orig, vid_nrstl_orig };
    const unsigned char *const patches[2] = { vid_nrmov_patch, vid_nrstl_patch };
    int seen_orig = 0, seen_patch = 0;
    unsigned int i;

    for (i = 0u; i < 2u; i++) {
        const unsigned char *live = (const unsigned char *)addrs[i];
        if (bytes_equal(live, origs[i], 12u))
            seen_orig++;
        else if (bytes_equal(live, patches[i], 12u))
            seen_patch++;
        else
            return -1;
    }
    if (seen_patch == 2)
        return 1;
    if (seen_orig == 2)
        return 0;
    return -1;
}

static int do_vid_nr_toggle(void *arg)
{
    int want_hook = *(const int *)arg;
    static const uintptr_t addrs[2] = { VID_NRMOV_VA, VID_NRSTL_VA };
    const unsigned char *const origs[2] = { vid_nrmov_orig, vid_nrstl_orig };
    const unsigned char *const patches[2] = { vid_nrmov_patch, vid_nrstl_patch };
    int cur = vid_nr_probe_live();
    unsigned int i, j;

    if (cur < 0)
        return -22;
    if (cur == want_hook)
        return 0;

    for (i = 0u; i < 2u; i++) {
        volatile unsigned char *dst = (volatile unsigned char *)addrs[i];
        const unsigned char *src = want_hook ? patches[i] : origs[i];
        for (j = 0u; j < 12u; j++)
            dst[j] = src[j];
        if (!bytes_equal((const unsigned char *)addrs[i], src, 12u)) {
            do {
                volatile unsigned char *rdst = (volatile unsigned char *)addrs[i];
                const unsigned char *rsrc = want_hook ? origs[i] : patches[i];
                for (j = 0u; j < 12u; j++)
                    rdst[j] = rsrc[j];
            } while (i-- != 0u);
            flush_vid_nr_caches();
            return -5;
        }
    }
    flush_vid_nr_caches();
    return 0;
}

static int vid_nr_set_hooked(int want_hook)
{
    int ret = stop_machine(do_vid_nr_toggle, &want_hook, 0);
    if (ret != 0)
        return ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    vid_nr_hooks_state = want_hook;
    return 0;
}

static long video_control(const void *buf, unsigned long count)
{
    A7r3VideoConfig rx;

    if (!buf && count == A7R3_VID_CMD_QUERY) {
        int s = video_probe_live();
        video_hooks_state = s;
        return (s >= 0) ? (long)s : -22L;
    }
    if (!buf && count == A7R3_VID_CMD_NR_QUERY) {
        int s = vid_nr_probe_live();
        vid_nr_hooks_state = s;
        return (s >= 0) ? (long)s : -22L;
    }
    if (!buf && count == A7R3_VID_CMD_HEVC_STATE)
        return (long)a7r3_hevc_active;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    if (!buf && count == A7R3_VID_CMD_UNHOOK) {
        int ret = 0, ret_nr = 0;
        a7r3_hevc_active = 0u;
        a7r3_video_cfg.flags = 0u;
        a7r3_video_cfg.bitrate_mbps = 0u;
        a7r3_video_cfg.oversample = 0u;
        a7r3_video_cfg.gop_mode = 0u;
        data_barrier();
        if (video_probe_live() == 1)
            ret = video_set_hooked(0);
        if (vid_nr_probe_live() == 1)
            ret_nr = vid_nr_set_hooked(0);
        printk("a7r3_fl4: video_unhook=%d nr_unhook=%d\n", ret, ret_nr);
        return (ret != 0) ? (long)ret : (long)ret_nr;
    }
    if (!buf || count != sizeof(rx))
        return -22L;
    if ((uintptr_t)buf > UINTPTR_MAX - sizeof(rx) ||
        fn_copy_from_user(&rx, buf, sizeof(rx)))
        return -14L;
    if (rx.magic != A7R3_VID_MAGIC)
        return -22L;

    if ((rx.flags & A7R3_VID_FLAG_ENABLED) && video_probe_live() == 0) {
        int ret = video_set_hooked(1);
        if (ret != 0) {
            printk("a7r3_fl4: video_hook_err=%d\n", ret);
            return (long)ret;
        }
        printk("a7r3_fl4: video_hooked=1\n");
    }
    if ((rx.flags & A7R3_VID_FLAG_NR_MASK) != 0u && vid_nr_probe_live() == 0) {
        int ret_nr = vid_nr_set_hooked(1);
        if (ret_nr != 0) {
            printk("a7r3_fl4: vid_nr_hook_err=%d\n", ret_nr);
            return (long)ret_nr;
        }
        printk("a7r3_fl4: vid_nr_hooked=1\n");
    }

    a7r3_video_cfg.magic = rx.magic;
    a7r3_video_cfg.bitrate_mbps = rx.bitrate_mbps;
    a7r3_video_cfg.oversample = rx.oversample;
    a7r3_video_cfg.gop_mode = rx.gop_mode;
    a7r3_video_cfg.reserved = rx.reserved;
    data_barrier();
    a7r3_video_cfg.flags = rx.flags;
    data_barrier();

    if (!(rx.flags & A7R3_VID_FLAG_ENABLED) && video_probe_live() == 1) {
        int ret = video_set_hooked(0);
        if (ret != 0)
            return (long)ret;
        printk("a7r3_fl4: video_hooked=0\n");
    }
    if ((rx.flags & A7R3_VID_FLAG_NR_MASK) == 0u && vid_nr_probe_live() == 1) {
        int ret_nr = vid_nr_set_hooked(0);
        if (ret_nr != 0)
            return (long)ret_nr;
        printk("a7r3_fl4: vid_nr_hooked=0\n");
    }
    return 0L;
}

static int do_staple_toggle(void *arg)
{
    int want_on = *(const int *)arg;
    return a7r3_staple_apply_all(staple_feat_patch, want_on);
}

static long staple_control(unsigned long cmd)
{
    int want_on, ret;

    if (cmd == A7R3_STAPLE_CMD_QUERY) {
        int s = a7r3_staple_probe_live(staple_feat_patch);
        staple_state = s;
        return (s >= 0) ? (long)s : -19L;
    }
    if (cmd == A7R3_STAPLE_CMD_HITS) {
        uint32_t h = a7r3_staple_human_hits & 0xffffu;
        uint32_t a = a7r3_staple_animal_hits & 0x7fffu;
        return (long)(h | (a << 16));
    }
    if (cmd != A7R3_STAPLE_CMD_OFF && cmd != A7R3_STAPLE_CMD_ON)
        return -22L;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    want_on = (cmd == A7R3_STAPLE_CMD_ON) ? 1 : 0;
    ret = stop_machine(do_staple_toggle, &want_on, 0);
    if (ret != 0)
        return (long)ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    staple_state = want_on;
    printk("a7r3_fl4: staple=%d h=%u a=%u\n", staple_state,
           a7r3_staple_human_hits, a7r3_staple_animal_hits);
    return (long)staple_state;
}

static int longexp_probe_live(void)
{
    uint16_t off_val = *(const volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_OFF_VA;
    uint16_t on_val  = *(const volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_ON_VA;

    if (off_val == A7R3_LEXP_S2_OFF_ORIG && on_val == A7R3_LEXP_S2_ON_ORIG)
        return 0;
    if (off_val == A7R3_LEXP_S2_OFF_PATCH && on_val == A7R3_LEXP_S2_ON_ORIG)
        return 1;
    if (off_val == A7R3_LEXP_S2_OFF_ORIG && on_val == A7R3_LEXP_S2_ON_PATCH)
        return 2;
    return -1;
}

static void flush_longexp_caches(void)
{
    flush_line(A7R3_LEXP_S2_OFF_VA);
    flush_line(A7R3_LEXP_S2_ON_VA);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

static int do_longexp_toggle(void *arg)
{
    int want_mode = *(const int *)arg;
    int cur = longexp_probe_live();
    uint16_t want_off = (want_mode == 1) ? A7R3_LEXP_S2_OFF_PATCH : A7R3_LEXP_S2_OFF_ORIG;
    uint16_t want_on  = (want_mode == 2) ? A7R3_LEXP_S2_ON_PATCH : A7R3_LEXP_S2_ON_ORIG;

    if (cur < 0)
        return -22;
    if (cur == want_mode)
        return 0;

    *(volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_OFF_VA = want_off;
    *(volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_ON_VA  = want_on;
    flush_longexp_caches();

    if (longexp_probe_live() != want_mode) {
        *(volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_OFF_VA = (cur == 1) ? A7R3_LEXP_S2_OFF_PATCH : A7R3_LEXP_S2_OFF_ORIG;
        *(volatile uint16_t *)(uintptr_t)A7R3_LEXP_S2_ON_VA  = (cur == 2) ? A7R3_LEXP_S2_ON_PATCH : A7R3_LEXP_S2_ON_ORIG;
        flush_longexp_caches();
        return -5;
    }
    return 0;
}

static long longexp_control(unsigned long cmd)
{
    int want_mode, ret;

    if (cmd == A7R3_LEXP_KCMD_QUERY) {
        int s = longexp_probe_live();
        longexp_state = s;
        return (s >= 0) ? (long)s : -19L;
    }
    if (cmd > A7R3_LEXP_KCMD_BLOCK_ON)
        return -22L;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    want_mode = (int)cmd;
    ret = stop_machine(do_longexp_toggle, &want_mode, 0);
    if (ret != 0)
        return (long)ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    longexp_state = want_mode;
    printk("a7r3_fl4: lexp=%d\n", longexp_state);
    return (long)longexp_state;
}

static void flush_wb_caches(void)
{
    flush_line(A7R3_WB_AIM_VA);
    flush_line(A7R3_WB_AIM_VA + 13u);
    flush_line(A7R3_WB_STRBPRE_VA);
    flush_line(A7R3_WB_STRBPRE_VA + 13u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static int wb_probe_live(void)
{
    const unsigned char *a = (const unsigned char *)(uintptr_t)A7R3_WB_AIM_VA;
    const unsigned char *s = (const unsigned char *)(uintptr_t)A7R3_WB_STRBPRE_VA;
    int a_orig = bytes_equal(a, wb_aim_orig, 14u);
    int a_pat  = bytes_equal(a, wb_aim_patch, 14u);
    int s_orig = bytes_equal(s, wb_strbpre_orig, 14u);
    int s_pat  = bytes_equal(s, wb_strbpre_patch, 14u);
    if (a_pat && s_pat)
        return 1;
    if (a_orig && s_orig)
        return 0;
    return -1;
}

static int do_wb_toggle(void *arg)
{
    int want = *(const int *)arg;
    int cur = wb_probe_live();
    volatile unsigned char *da = (volatile unsigned char *)(uintptr_t)A7R3_WB_AIM_VA;
    volatile unsigned char *ds = (volatile unsigned char *)(uintptr_t)A7R3_WB_STRBPRE_VA;
    const unsigned char *sa = want ? wb_aim_patch : wb_aim_orig;
    const unsigned char *ss = want ? wb_strbpre_patch : wb_strbpre_orig;
    unsigned int i;

    if (cur < 0)
        return -22;
    if (cur == want)
        return 0;
    for (i = 0u; i < 14u; i++)
        da[i] = sa[i];
    if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_WB_AIM_VA, sa, 14u)) {
        const unsigned char *rb = want ? wb_aim_orig : wb_aim_patch;
        for (i = 0u; i < 14u; i++)
            da[i] = rb[i];
        flush_wb_caches();
        return -5;
    }
    for (i = 0u; i < 14u; i++)
        ds[i] = ss[i];
    if (!bytes_equal((const unsigned char *)(uintptr_t)A7R3_WB_STRBPRE_VA, ss, 14u)) {
        const unsigned char *rba = want ? wb_aim_orig : wb_aim_patch;
        const unsigned char *rbs = want ? wb_strbpre_orig : wb_strbpre_patch;
        for (i = 0u; i < 14u; i++)
            da[i] = rba[i];
        for (i = 0u; i < 14u; i++)
            ds[i] = rbs[i];
        flush_wb_caches();
        return -5;
    }
    flush_wb_caches();
    return 0;
}

static int wb_set_hooked(int want)
{
    int ret = stop_machine(do_wb_toggle, &want, 0);
    if (ret != 0)
        return ret;
    on_each_cpu(invalidate_instructions, 0, 1);
    wb_hooks_state = want;
    return 0;
}

static void wb_lpf_restore(void)
{
    volatile uint8_t *t;
    if (!wb_lpf_saved || !wb_lpf_orig_ptr)
        return;
    t = (volatile uint8_t *)(uintptr_t)(wb_lpf_orig_ptr + A7R3_WB_LPF_TBL_OFF);
    t[0] = wb_lpf_orig[0];
    t[1] = wb_lpf_orig[1];
    t[2] = wb_lpf_orig[2];
    t[3] = wb_lpf_orig[3];
    t[8] = wb_lpf_orig[4]; /* +0xe0c divider */
    t[9] = wb_lpf_orig[5]; /* +0xe0d offset */
    flush_line((unsigned long)(uintptr_t)t);
    wb_lpf_applied = 0;
}

static void wb_lpf_apply(uint8_t mode)
{
    uint32_t ptr = *(const volatile uint32_t *)(uintptr_t)A7R3_WB_LPF_PTR_SLOT_VA;
    volatile uint8_t *t;

    if (ptr < 0x635c6000u || ptr > 0x65000000u)
        return;
    if (!wb_lpf_saved || wb_lpf_orig_ptr != ptr) {
        t = (volatile uint8_t *)(uintptr_t)(ptr + A7R3_WB_LPF_TBL_OFF);
        wb_lpf_orig[0] = t[0];
        wb_lpf_orig[1] = t[1];
        wb_lpf_orig[2] = t[2];
        wb_lpf_orig[3] = t[3];
        wb_lpf_orig[4] = t[8];
        wb_lpf_orig[5] = t[9];
        wb_lpf_orig_ptr = ptr;
        wb_lpf_saved = 1;
    }
    if (mode == A7R3_WB_LPF_STOCK) {
        wb_lpf_restore();
        return;
    }
    t = (volatile uint8_t *)(uintptr_t)(ptr + A7R3_WB_LPF_TBL_OFF);
    if (mode == A7R3_WB_LPF_FAST) {
        t[0] = 1u; t[1] = 1u; t[2] = 1u; t[3] = 1u;
        t[8] = 0u; t[9] = 0u;
    } else if (mode == A7R3_WB_LPF_SLOW) {
        t[0] = 4u; t[1] = 4u; t[2] = 4u; t[3] = 4u;
        t[8] = 0u; t[9] = 0u;
    } else if (mode == A7R3_WB_LPF_VERY_SLOW) {
        t[0] = 12u; t[1] = 12u; t[2] = 12u; t[3] = 12u;
        t[8] = 0u; t[9] = 0u;
    } else if (mode == A7R3_WB_LPF_FREEZE) {
        t[0] = 255u; t[1] = 255u; t[2] = 255u; t[3] = 255u;
        t[8] = 0u; t[9] = 0u;
    }
    flush_line((unsigned long)(uintptr_t)t);
    wb_lpf_applied = 1;
}

static long wb_control(const void *buf, unsigned long count)
{
    if (count == A7R3_WB_CMD_QUERY) {
        A7r3WbStatus st;
        st.magic = A7R3_WB_MAGIC;
        st.hooks_state = (uint32_t)wb_probe_live();
        st.aim_hits = a7r3_wb_aim_hits;
        st.strb_hits = a7r3_wb_strb_hits;
        st.obs_r = a7r3_wb_obs_r;
        st.obs_b = a7r3_wb_obs_b;
        st.lock_r = a7r3_wb_lock_r;
        st.lock_b = a7r3_wb_lock_b;
        st.obs_strb_r = a7r3_wb_obs_strb_r;
        st.obs_strb_b = a7r3_wb_obs_strb_b;
        st.obs_strb_amb = a7r3_wb_obs_strb_amb;
        st.lpf_applied = (uint8_t)wb_lpf_applied;
        st.reserved = 0u;
        if (buf != 0) {
            unsigned long (*fn_ctu)(void *, const void *, unsigned long) =
                (void *)kallsyms_lookup_name("arm_copy_to_user");
            if (!fn_ctu)
                fn_ctu = (void *)kallsyms_lookup_name("__copy_to_user");
            if (fn_ctu && fn_ctu((void *)buf, &st, sizeof(st)) != 0ul)
                return -14L;
        }
        return (long)st.hooks_state;
    }
    if (count == A7R3_WB_CMD_UNHOOK) {
        if (!fn_capable(21))
            return -1L;
        a7r3_wb_cfg.flags = 0u;
        a7r3_wb_lock_latched = 0u;
        wb_lpf_restore();
        return (long)wb_set_hooked(0);
    }
    if (count == A7R3_WB_CMD_SET) {
        A7r3WbConfig cfg;
        int ret;
        if (!fn_capable(21))
            return -1L;
        if (!buf || fn_copy_from_user(&cfg, buf, sizeof(cfg)) != 0ul)
            return -14L;
        if (cfg.magic != A7R3_WB_MAGIC || cfg.lpf_mode > A7R3_WB_LPF_FREEZE)
            return -22L;
        if (cfg.override_r && (cfg.override_r < A7R3_WB_GAIN_MIN || cfg.override_r > A7R3_WB_GAIN_MAX))
            return -22L;
        if (cfg.override_b && (cfg.override_b < A7R3_WB_GAIN_MIN || cfg.override_b > A7R3_WB_GAIN_MAX))
            return -22L;
        if ((cfg.flags & A7R3_WB_FLAG_ENABLE) && wb_probe_live() == 0) {
            ret = wb_set_hooked(1);
            if (ret != 0)
                return (long)ret;
        }
        a7r3_wb_cfg.override_r   = cfg.override_r;
        a7r3_wb_cfg.override_b   = cfg.override_b;
        a7r3_wb_cfg.r_scale_q10  = cfg.r_scale_q10;
        a7r3_wb_cfg.b_scale_q10  = cfg.b_scale_q10;
        a7r3_wb_cfg.strb_r_q10   = cfg.strb_r_q10;
        a7r3_wb_cfg.strb_b_q10   = cfg.strb_b_q10;
        a7r3_wb_cfg.strb_amb_off = cfg.strb_amb_off;
        a7r3_wb_cfg.lpf_mode     = cfg.lpf_mode;
        a7r3_wb_cfg.magic        = cfg.magic;
        data_barrier();
        a7r3_wb_cfg.flags        = cfg.flags;
        if (!(cfg.flags & A7R3_WB_FLAG_LOCK))
            a7r3_wb_lock_latched = 0u;
        if (cfg.flags & A7R3_WB_FLAG_LPF_SET)
            wb_lpf_apply(cfg.lpf_mode);
        else
            wb_lpf_restore();
        if (!(cfg.flags & A7R3_WB_FLAG_ENABLE) && wb_probe_live() == 1)
            (void)wb_set_hooked(0);
        return 0L;
    }
    return -22L;
}

/* ---- RAW post-processing overrides (five data bytes, see a7r3_raw_ov_data.h) ---- */

typedef struct {
    uint32_t arg;     /* target mask, or the bits to restore */
    uint32_t restore; /* 1: only put bits back to stock */
    uint32_t mask;    /* live mask, filled in here */
    uint32_t guards;  /* failing guard rows */
} RawOvRequest;

static void raw_ov_sync(uint32_t va, uint32_t len)
{
    uint32_t p;
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    for (p = va & ~31u; p < va + len; p += 32u)
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory"); /* DCCIMVAC */
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
}

/* First read proves the page is mapped, second one comes from memory, not from a stale line. */
static int raw_ov_read(uint32_t va, uint8_t *out, uint32_t len)
{
    const void *src = (const void *)(uintptr_t)va;

    if (!fn_probe_read || fn_probe_read(out, src, len) != 0)
        return -14;
    raw_ov_sync(va, len);
    return fn_probe_read(out, src, len) ? -14 : 0;
}

static int raw_ov_write(uint32_t idx, uint8_t value)
{
    uint32_t va = A7R3_RAW_OV_BYTES[idx].va;
    uint8_t back;

    raw_ov_sync(va, 1u);
    *(volatile uint8_t *)(uintptr_t)va = value;
    raw_ov_sync(va, 1u);
    if (raw_ov_read(va, &back, 1u) != 0 || back != value)
        return -5;
    return 0;
}

static int raw_ov_anchors_ok(void)
{
    uint8_t buf[16];
    unsigned int i;

    for (i = 0; i < A7R3_RAW_OV_ANCHOR_COUNT; i++) {
        const A7r3RawOvAnchor *a = &A7R3_RAW_OV_ANCHORS[i];
        if (!fn_probe_read || fn_probe_read(buf, (const void *)(uintptr_t)a->va, a->len) != 0)
            return 0;
        if (!bytes_equal(buf, a->bytes, a->len))
            return 0;
    }
    return 1;
}

/* mask: bypassed bits. known: bits whose byte holds one of its two allowed values. */
static int raw_ov_state(uint32_t *mask, uint32_t *known)
{
    uint8_t tail[A7R3_RAW_OV_DESC_TAIL_LEN];
    uint32_t i;

    *mask = 0u;
    *known = 0u;
    if (!raw_ov_anchors_ok())
        return -19;
    for (i = 0; i < A7R3_RAW_OV_COUNT; i++) {
        uint8_t v;
        if (raw_ov_read(A7R3_RAW_OV_BYTES[i].va, &v, 1u) != 0)
            return -14;
        if (v == A7R3_RAW_OV_BYTES[i].off)
            *mask |= 1u << i;
        else if (v != A7R3_RAW_OV_BYTES[i].stock)
            continue;
        *known |= 1u << i;
    }
    if (raw_ov_read(A7R3_RAW_OV_DESC_VA + 1u, tail, sizeof(tail)) != 0)
        return -14;
    if (!bytes_equal(tail, A7R3_RAW_OV_DESC_TAIL, sizeof(tail))) {
        *mask &= ~(1u << A7R3_RAW_OV_MXCM_IDX);
        *known &= ~(1u << A7R3_RAW_OV_MXCM_IDX);
    }
    return 0;
}

static uint32_t raw_ov_failing_guards(uint32_t bits)
{
    uint32_t bad = 0u;
    unsigned int i, j;

    for (i = 0; i < A7R3_RAW_OV_GUARD_COUNT; i++) {
        const A7r3RawOvGuard *g = &A7R3_RAW_OV_GUARDS[i];
        uint8_t buf[8];
        if (!(g->bits & bits))
            continue;
        if (raw_ov_read(g->va, buf, g->len) != 0) {
            bad |= 1u << i;
            continue;
        }
        for (j = 0; j < g->len; j++)
            if (!(g->skip & (1u << j)) && buf[j] != g->expect[j])
                bad |= 1u << i;
    }
    return bad;
}

static uint8_t raw_ov_value(uint32_t idx, uint32_t mask)
{
    return (mask & (1u << idx)) ? A7R3_RAW_OV_BYTES[idx].off : A7R3_RAW_OV_BYTES[idx].stock;
}

/* Runs under stop_machine(): checks and writes see the same state on the Linux side. */
static int do_raw_ov_transition(void *arg)
{
    RawOvRequest *req = (RawOvRequest *)arg;
    uint32_t old, known, want, now, i;
    int ret = raw_ov_state(&old, &known);

    if (ret != 0)
        return ret;
    req->mask = old;

    if (req->restore) {
        ret = (req->arg & ~known) ? -84 : 0;
        for (i = A7R3_RAW_OV_COUNT; i-- != 0u;) {
            uint32_t bit = 1u << i;
            if (!(req->arg & old & known & bit))
                continue;
            if (raw_ov_write(i, A7R3_RAW_OV_BYTES[i].stock) != 0)
                ret = -5; /* keep going: the others should still go back */
            else
                req->mask &= ~bit;
        }
        return ret;
    }

    want = req->arg;
    if (known != A7R3_RAW_OV_MASK_ALL)
        return -84;
    if (want == old)
        return 0;
    req->guards = raw_ov_failing_guards(want & ~old);
    if (req->guards)
        return -71;

    for (i = A7R3_RAW_OV_COUNT; i-- != 0u;)
        if ((old & ~want & (1u << i)) && raw_ov_write(i, A7R3_RAW_OV_BYTES[i].stock) != 0)
            goto rollback;
    for (i = 0; i < A7R3_RAW_OV_COUNT; i++)
        if ((want & ~old & (1u << i)) && raw_ov_write(i, A7R3_RAW_OV_BYTES[i].off) != 0)
            goto rollback;
    if (raw_ov_state(&now, &known) == 0 && known == A7R3_RAW_OV_MASK_ALL && now == want) {
        req->mask = want;
        return 0;
    }

rollback:
    ret = -5;
    for (i = A7R3_RAW_OV_COUNT; i-- != 0u;)
        if (((old ^ want) & (1u << i)) && raw_ov_write(i, raw_ov_value(i, old)) != 0)
            ret = -117;
    return ret;
}

static long raw_ov_control(unsigned long cmd)
{
    RawOvRequest req;
    uint32_t mask, known;
    int ret;

    if (cmd == A7R3_RAW_OV_CMD_QUERY || cmd == A7R3_RAW_OV_CMD_CHECK) {
        ret = raw_ov_state(&mask, &known);
        if (ret != 0)
            return (long)ret;
        if (cmd == A7R3_RAW_OV_CMD_CHECK)
            return (long)raw_ov_failing_guards(A7R3_RAW_OV_MASK_ALL);
        return (known == A7R3_RAW_OV_MASK_ALL) ? (long)mask : -84L;
    }
    req.arg = (uint32_t)cmd & A7R3_RAW_OV_MASK_ALL;
    req.restore = (cmd & ~(unsigned long)A7R3_RAW_OV_MASK_ALL) == A7R3_RAW_OV_CMD_RESTORE;
    if (!req.restore && (cmd & ~(unsigned long)A7R3_RAW_OV_MASK_ALL) != A7R3_RAW_OV_CMD_APPLY)
        return -22L;
    if (!fn_capable(21)) /* CAP_SYS_ADMIN */
        return -1L;
    req.mask = 0u;
    req.guards = 0u;
    ret = stop_machine(do_raw_ov_transition, &req, 0);
    printk("a7r3_fl4: raw_ov %s=%02x ret=%d mask=%02x guards=%03x\n",
           req.restore ? "restore" : "apply", req.arg, ret, req.mask, req.guards);
    return ret ? (long)ret : (long)req.mask;
}

static long control(unsigned int fd, const void *buf, unsigned long count)
{
    if (fd == A7R3_LUT_FD_BULB14)
        return bulb14_control(count);
    if (fd == A7R3_LUT_FD_ASPECT43)
        return aspect43_control(count);
    if (fd == A7R3_LUT_FD_BANK)
        return write_bank_packet(buf, count);
    if (fd == A7R3_LUT_FD_VIDEO)
        return video_control(buf, count);
    if (fd == A7R3_LUT_FD_STAPLE)
        return staple_control(count);
    if (fd == A7R3_LUT_FD_LONGEXP)
        return longexp_control(count);
    if (fd == A7R3_LUT_FD_WB)
        return wb_control(buf, count);
    if (fd == A7R3_LUT_FD_RAW_OV)
        return raw_ov_control(count);

    switch (fd) {
    case FD_SEL:
        if (!fn_capable(21))
            return -1;
        if (count != 0UL || generation == UINT32_MAX)
            return -22;
        publish_off(snapshots[generation & 1u].mask);
        return 0;
    case FD_MASK:
        if (count > 15u)
            return -22;
        snapshots[generation & 1u].mask = (uint32_t)count;
        return 0;
    case FD_STAT: {
        uint32_t cur = generation & 1u;
        uint32_t fmt_asp = *(const volatile uint32_t *)(uintptr_t)A7R3_STILL_FMT_ASPECT_VA;
        uint32_t fmt_dim = *(const volatile uint32_t *)(uintptr_t)A7R3_STILL_FMT_DIM_VA;
        printk("a7r3_fl4: abi=2 gen=%u sel=%u mask=%x fl=%x hooks=%u,%u,%u,%u pp=%u prof=%u act=%u gappl=%u,%u grel=%u,%u gbyp=%u,%u mm=%u,%u bulb14=%d a43=%d a43_bk=%u ar=%u av=%u fmt_asp=%u fmt_dim=%ux%u vid=%d nr=%d fl=%x mbps=%u os=%u gop=%u enc=%u/%u dm=%u/%u nrmov=%u/%u nrstl=%u/%u st=%d st_h=%u st_a=%u\n",
               generation, snapshots[cur].sel, snapshots[cur].mask, snapshots[cur].flags,
               a7r3_last_sampled[A7R3_HOOK_COORD],
               a7r3_last_sampled[A7R3_HOOK_PHOTO_GAMMA],
               a7r3_last_sampled[A7R3_HOOK_PREVIEW_GAMMA],
               a7r3_last_sampled[A7R3_HOOK_GRID],
               a7r3_pp_active,
               a7r3_gamma_profile, a7r3_lut_active_now,
               a7r3_gamma_applied[0], a7r3_gamma_applied[1],
               a7r3_gamma_rel_hits[0], a7r3_gamma_rel_hits[1],
               a7r3_gamma_bypassed[0], a7r3_gamma_bypassed[1],
               a7r3_mat_mul_hits, a7r3_mat_restore_hits,
               bulb14_state, aspect43_state, a7r3_aspect43_bk_hits,
               a7r3_ar_fix_hits, a7r3_av_fix_hits,
               fmt_asp, fmt_dim & 0xffffu, (fmt_dim >> 16) & 0xffffu,
               video_hooks_state, vid_nr_hooks_state, a7r3_video_cfg.flags, a7r3_video_cfg.bitrate_mbps,
               a7r3_video_cfg.oversample, a7r3_video_cfg.gop_mode,
               a7r3_vid_enc_applied, a7r3_vid_enc_hits,
               a7r3_vid_dm_applied, a7r3_vid_dm_hits,
               a7r3_vid_nrmov_applied, a7r3_vid_nrmov_hits,
               a7r3_vid_nrstl_applied, a7r3_vid_nrstl_hits,
               staple_state, a7r3_staple_human_hits, a7r3_staple_animal_hits);
        printk("a7r3_fl4: raw_ov=%ld check=%ld\n",
               raw_ov_control(A7R3_RAW_OV_CMD_QUERY), raw_ov_control(A7R3_RAW_OV_CMD_CHECK));
        if (a7r3_vid_enc_hits || a7r3_vid_dm_hits) {
            printk("a7r3_fl4: vid_obs stype=%u %ux%u nal=%08x->%08x lvl=%u->%u gop=%u->%u prof=%06x dm_k=%u ms=%u dm=%02x->%02x\n",
                   a7r3_vid_last_stype, a7r3_vid_last_w, a7r3_vid_last_h,
                   a7r3_vid_last_orig_nal, a7r3_vid_last_new_nal,
                   a7r3_vid_last_orig_lvl, a7r3_vid_last_new_lvl,
                   a7r3_vid_last_orig_gop, a7r3_vid_last_new_gop,
                   a7r3_vid_last_prof,
                   a7r3_vid_last_dm_kind, a7r3_vid_last_dm_msize,
                   a7r3_vid_last_dm_orig, a7r3_vid_last_dm_new);
        }
        if (a7r3_vid_big_info[5]) {
            printk("a7r3_fl4: vid_big stype=%u %ux%u origprof=%u prof=%08x n=%u\n",
                   a7r3_vid_big_info[0], a7r3_vid_big_info[1], a7r3_vid_big_info[2],
                   a7r3_vid_big_info[3], a7r3_vid_big_info[4], a7r3_vid_big_info[5]);
        }
        if (a7r3_vid_cch_info[5]) {
            printk("a7r3_fl4: vid_cch %ux%u meta=%08x ebc=%04x frm=%08x nc=%02x ret=%02x n=%u\n",
                   a7r3_vid_cch_info[0] >> 16, a7r3_vid_cch_info[0] & 0xffffu,
                   a7r3_vid_cch_info[1], a7r3_vid_cch_info[2],
                   a7r3_vid_cch_info[3], a7r3_vid_cch_info[4] & 0xffu,
                   (a7r3_vid_cch_info[4] >> 8) & 0xffu, a7r3_vid_cch_info[5]);
        }
        if (a7r3_obs_preview_ok) {
            printk("a7r3_fl4: pseg=%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                   a7r3_obs_preview_seg[0], a7r3_obs_preview_seg[1], a7r3_obs_preview_seg[2],
                   a7r3_obs_preview_seg[3], a7r3_obs_preview_seg[4], a7r3_obs_preview_seg[5],
                   a7r3_obs_preview_seg[6], a7r3_obs_preview_seg[7], a7r3_obs_preview_seg[8]);
        }
        if (a7r3_obs_photo_ok) {
            printk("a7r3_fl4: cseg=%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                   a7r3_obs_photo_seg[0], a7r3_obs_photo_seg[1], a7r3_obs_photo_seg[2],
                   a7r3_obs_photo_seg[3], a7r3_obs_photo_seg[4], a7r3_obs_photo_seg[5],
                   a7r3_obs_photo_seg[6], a7r3_obs_photo_seg[7], a7r3_obs_photo_seg[8]);
        }
        if (a7r3_obs_preview_nat_ok) {
            printk("a7r3_fl4: pnat=0:%u,15:%u,31:%u,47:%u,63:%u,71:%u,79:%u,87:%u,95:%u\n",
                   a7r3_obs_preview_native[0], a7r3_obs_preview_native[15],
                   a7r3_obs_preview_native[31], a7r3_obs_preview_native[47],
                   a7r3_obs_preview_native[63], a7r3_obs_preview_native[71],
                   a7r3_obs_preview_native[79], a7r3_obs_preview_native[87],
                   a7r3_obs_preview_native[95]);
        }
        if (a7r3_obs_stock_mat_ok) {
            printk("a7r3_fl4: smat=%d,%d,%d,%d,%d,%d,%d,%d,%d ngrid=en:%u ptr:%08x\n",
                   a7r3_obs_stock_mat[0], a7r3_obs_stock_mat[1], a7r3_obs_stock_mat[2],
                   a7r3_obs_stock_mat[3], a7r3_obs_stock_mat[4], a7r3_obs_stock_mat[5],
                   a7r3_obs_stock_mat[6], a7r3_obs_stock_mat[7], a7r3_obs_stock_mat[8],
                   a7r3_obs_grid_en, a7r3_obs_grid_ptr);
        }
        if (a7r3_obs_stock_coef_ok) {
            printk("a7r3_fl4: scoef=%d,%d,%d,%d,%d,%d,%d,%d\n",
                   a7r3_obs_stock_coef[0], a7r3_obs_stock_coef[1],
                   a7r3_obs_stock_coef[2], a7r3_obs_stock_coef[3],
                   a7r3_obs_stock_coef[4], a7r3_obs_stock_coef[5],
                   a7r3_obs_stock_coef[6], a7r3_obs_stock_coef[7]);
        }
        if (count == 1u && a7r3_obs_preview_nat_ok) {
            unsigned int b;
            for (b = 0u; b < 96u; b += 24u) {
                printk("a7r3_fl4: pnat96[%u..%u]=%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u,%u\n",
                       b, b + 23u,
                       a7r3_obs_preview_native[b + 0u],  a7r3_obs_preview_native[b + 1u],
                       a7r3_obs_preview_native[b + 2u],  a7r3_obs_preview_native[b + 3u],
                       a7r3_obs_preview_native[b + 4u],  a7r3_obs_preview_native[b + 5u],
                       a7r3_obs_preview_native[b + 6u],  a7r3_obs_preview_native[b + 7u],
                       a7r3_obs_preview_native[b + 8u],  a7r3_obs_preview_native[b + 9u],
                       a7r3_obs_preview_native[b + 10u], a7r3_obs_preview_native[b + 11u],
                       a7r3_obs_preview_native[b + 12u], a7r3_obs_preview_native[b + 13u],
                       a7r3_obs_preview_native[b + 14u], a7r3_obs_preview_native[b + 15u],
                       a7r3_obs_preview_native[b + 16u], a7r3_obs_preview_native[b + 17u],
                       a7r3_obs_preview_native[b + 18u], a7r3_obs_preview_native[b + 19u],
                       a7r3_obs_preview_native[b + 20u], a7r3_obs_preview_native[b + 21u],
                       a7r3_obs_preview_native[b + 22u], a7r3_obs_preview_native[b + 23u]);
            }
        }
        return 0;
    }
    default:
        return -22;
    }
}

long a7r3_write_hook(unsigned int fd, const void *buf, unsigned long count)
{
    long result;

    if (fd < FD_SEL || fd > A7R3_LUT_FD_RAW_OV)
        return ((long (*)(unsigned int, const void *, unsigned long))(uintptr_t)orig_write)(fd, buf, count);
    if (!try_lock_writer())
        return -16;
    result = control(fd, buf, count);
    data_barrier();
    load_busy = 0u;
    return result;
}

/* Exact verified A7R3 v3.10 av-cam.bin original instruction bytes */
static const unsigned char coord_orig[12] = {
    0x4a, 0xf5, 0x51, 0xfd, 0x28, 0x46, 0x21, 0x46, 0xbd, 0xe8, 0x70, 0x40
};
static const unsigned char grid_orig[12] = {
    0x38, 0xb5, 0x0c, 0x46, 0x05, 0x46, 0x50, 0xb1, 0x01, 0xf1, 0x99, 0x01
};
static const unsigned char cave_orig[12] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0
};
static const unsigned char pgamma_orig[14] = {
    0x21, 0x46, 0x4f, 0xf4, 0xc0, 0x72, 0xc7, 0xf8, 0x20, 0x04, 0x07, 0xf5, 0x1e, 0x70
};
static const uint32_t gamma_site_orig  = 0xb9f8f61du; /* 1d f6 f8 b9 = b.w 0x6096cc */
static const uint32_t gamma_site_patch = 0xbb54f005u; /* 05 f0 54 bb = b.w 0x63db7984 */

static unsigned char coord_patch[12];
static unsigned char grid_patch[12];
static unsigned char cave_patch[12];
static unsigned char pgamma_patch[14];

static int bytes_equal(const unsigned char *a, const unsigned char *b, unsigned int n)
{
    unsigned int i;
    for (i = 0; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static void build_movwt_jump(unsigned char out[12], uint32_t target, int use_blx)
{
    uint16_t lo = (uint16_t)target;
    uint16_t hi = (uint16_t)(target >> 16);
    unsigned imm4, i, imm3, imm8;
    uint16_t mw1, mw2, mt1, mt2, jmp, nop;

    imm4 = (lo >> 12) & 0xfu; i = (lo >> 11) & 1u; imm3 = (lo >> 8) & 7u; imm8 = lo & 0xffu;
    mw1 = (uint16_t)(0xf240u | (i << 10) | imm4);
    mw2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);
    imm4 = (hi >> 12) & 0xfu; i = (hi >> 11) & 1u; imm3 = (hi >> 8) & 7u; imm8 = hi & 0xffu;
    mt1 = (uint16_t)(0xf2c0u | (i << 10) | imm4);
    mt2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);
    jmp = use_blx ? 0x47e0u : 0x4760u;
    nop = 0xbf00u;

    out[0]  = (unsigned char)mw1; out[1]  = (unsigned char)(mw1 >> 8);
    out[2]  = (unsigned char)mw2; out[3]  = (unsigned char)(mw2 >> 8);
    out[4]  = (unsigned char)mt1; out[5]  = (unsigned char)(mt1 >> 8);
    out[6]  = (unsigned char)mt2; out[7]  = (unsigned char)(mt2 >> 8);
    out[8]  = (unsigned char)jmp; out[9]  = (unsigned char)(jmp >> 8);
    out[10] = (unsigned char)nop; out[11] = (unsigned char)(nop >> 8);
}

static void build_all_patches(void)
{
    uint32_t pe = (uint32_t)(uintptr_t)&photo_gamma_entry;
    build_movwt_jump(coord_patch,  (uint32_t)(uintptr_t)&stub_entry, 1);
    build_movwt_jump(grid_patch,   (uint32_t)(uintptr_t)&grid_adapter_entry, 0);
    build_movwt_jump(pgamma_patch, (uint32_t)(uintptr_t)&preview_gamma_entry, 0);
    build_movwt_jump(backup_read_patch, (uint32_t)(uintptr_t)&a7r3_backup_read_entry, 0);
    build_movwt_jump(lv_basecrop_patch, (uint32_t)(uintptr_t)&a7r3_lv_basecrop_entry, 0);
    build_movwt_jump(resize_fill_patch, (uint32_t)(uintptr_t)&a7r3_resize_fill_entry, 0);
    build_movwt_jump(rc_resize_patch,   (uint32_t)(uintptr_t)&a7r3_rc_resize_entry, 0);
    build_movwt_jump(ar_stage_patch,    (uint32_t)(uintptr_t)&a7r3_ar_stage_entry, 0);
    build_movwt_jump(vid_enc_patch, (uint32_t)(uintptr_t)&video_enc_param_entry, 0);
    build_movwt_jump(vid_cfg_patch, (uint32_t)(uintptr_t)&video_cfg_param_entry, 0);
    build_movwt_jump(vid_cch_patch, (uint32_t)(uintptr_t)&video_cch_entry, 0);
    build_movwt_jump(vid_dm_pal_patch, (uint32_t)(uintptr_t)&video_dm_pal_entry, 0);
    build_movwt_jump(vid_dm_ntsc_patch, (uint32_t)(uintptr_t)&video_dm_ntsc_entry, 0);
    build_movwt_jump(vid_dm_24p_patch, (uint32_t)(uintptr_t)&video_dm_24p_entry, 0);
    build_movwt_jump(vid_nrmov_patch, (uint32_t)(uintptr_t)&video_nrmov_entry, 0);
    build_movwt_jump(vid_nrstl_patch, (uint32_t)(uintptr_t)&video_nrstl_entry, 0);
    a7r3_staple_build_feat_patch(staple_feat_patch, (uint32_t)(uintptr_t)&a7r3_staple_feat_entry);
    build_movwt_jump(wb_aim_patch, (uint32_t)(uintptr_t)&a7r3_wb_aim_entry, 0);
    wb_aim_patch[12] = 0x00;
    wb_aim_patch[13] = 0xbf;
    build_movwt_jump(wb_strbpre_patch, (uint32_t)(uintptr_t)&a7r3_wb_strbpre_entry, 0);
    wb_strbpre_patch[12] = 0x00;
    wb_strbpre_patch[13] = 0xbf;
    pgamma_patch[12] = 0x00;
    pgamma_patch[13] = 0xbf;
    /* cave at GAMMA_CAVE_VA: ldr.w r12, [pc, #4]; bx r12; nop; .word photo_gamma_entry */
    cave_patch[0]  = 0xdf; cave_patch[1]  = 0xf8; cave_patch[2]  = 0x04; cave_patch[3]  = 0xc0;
    cave_patch[4]  = 0x60; cave_patch[5]  = 0x47; cave_patch[6]  = 0x00; cave_patch[7]  = 0xbf;
    cave_patch[8]  = (unsigned char)(pe);
    cave_patch[9]  = (unsigned char)(pe >> 8);
    cave_patch[10] = (unsigned char)(pe >> 16);
    cave_patch[11] = (unsigned char)(pe >> 24);
}

typedef struct {
    uintptr_t address;
    const unsigned char *original;
    const unsigned char *patch;
    unsigned int length;
} PatchSite;

static void flush_line(unsigned long addr)
{
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(addr) : "memory");
}

static void flush_patch_data(void)
{
    flush_line(COORD_VA);
    flush_line(COORD_VA + 11u);
    flush_line(GRID_VA);
    flush_line(GRID_VA + 11u);
    flush_line(GAMMA_CAVE_VA);
    flush_line(GAMMA_CAVE_VA + 11u);
    flush_line(GAMMA_SITE_VA);
    flush_line(PGAMMA_VA);
    flush_line(PGAMMA_VA + 13u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static void write_site(const PatchSite *site, const unsigned char *data)
{
    volatile unsigned char *dest = (volatile unsigned char *)site->address;
    unsigned int i;
    if (site->address == GAMMA_SITE_VA) {
        *(volatile uint32_t *)dest = *(const uint32_t *)data;
        return;
    }
    for (i = 0; i < site->length; i++)
        dest[i] = data[i];
}

static int do_patch_all(void *arg)
{
    static const PatchSite sites[5] = {
        { GAMMA_CAVE_VA, cave_orig, cave_patch, (unsigned int)sizeof(cave_orig) },
        { COORD_VA,      coord_orig, coord_patch, (unsigned int)sizeof(coord_orig) },
        { GRID_VA,       grid_orig, grid_patch, (unsigned int)sizeof(grid_orig) },
        { PGAMMA_VA,     pgamma_orig, pgamma_patch, (unsigned int)sizeof(pgamma_orig) },
        { GAMMA_SITE_VA, (const unsigned char *)&gamma_site_orig,
          (const unsigned char *)&gamma_site_patch, (unsigned int)sizeof(gamma_site_orig) },
    };
    const unsigned int count = 5u;
    unsigned int i, j;

    (void)arg;
    for (i = 0; i < count; i++) {
        if (!bytes_equal((const unsigned char *)sites[i].address, sites[i].original, sites[i].length))
            return -22;
    }

    for (i = 0; i < count; i++) {
        write_site(&sites[i], sites[i].patch);
        if (bytes_equal((const unsigned char *)sites[i].address, sites[i].patch, sites[i].length))
            continue;
        do {
            write_site(&sites[i], sites[i].original);
        } while (i-- != 0u);
        flush_patch_data();
        for (j = 0; j < count; j++) {
            if (!bytes_equal((const unsigned char *)sites[j].address, sites[j].original, sites[j].length))
                return 1;
        }
        return -5;
    }
    flush_patch_data();
    return 0;
}

static void invalidate_instructions(void *arg)
{
    (void)arg;
    __asm__ volatile("mcr p15, 0, %0, c7, c5, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

int init_module(void)
{
    int ret;

    fn_copy_from_user = (void *)kallsyms_lookup_name("arm_copy_from_user");
    if (!fn_copy_from_user)
        fn_copy_from_user = (void *)kallsyms_lookup_name("__copy_from_user");
    fn_capable    = (void *)kallsyms_lookup_name("capable");
    syscall_table = (uint32_t *)kallsyms_lookup_name("sys_call_table");
    fn_probe_read = (void *)kallsyms_lookup_name("probe_kernel_read"); /* RAW overrides only; they stay off without it */
    if (!fn_capable || !fn_copy_from_user || !syscall_table || !syscall_table[NR_WRITE])
        return -38;

    orig_write = syscall_table[NR_WRITE];
    publish_off(15u);
    build_all_patches();
    ret = stop_machine(do_patch_all, 0, 0);
    on_each_cpu(invalidate_instructions, 0, 1);
    if (ret) {
        printk("a7r3_fl4: patch or rollback failed: %d\n", ret);
        return (ret < 0) ? ret : 0;
    }

    data_barrier();
    syscall_table[NR_WRITE] = (uint32_t)(uintptr_t)&a7r3_write_hook;
    flush_line((unsigned long)(uintptr_t)&syscall_table[NR_WRITE]);
    data_barrier();
    bulb14_state = bulb14_probe_live();
    aspect43_state = aspect43_probe_live();
    video_hooks_state = video_probe_live();
    vid_nr_hooks_state = vid_nr_probe_live();
    staple_state = a7r3_staple_probe_live(staple_feat_patch);
    longexp_state = longexp_probe_live();
    wb_hooks_state = wb_probe_live();
    printk("a7r3_fl4: installed 4-pipeline hooks (orig_write=%08x, bulb14=%d, a43=%d, vid=%d, nr=%d, st=%d, lexp=%d, wb=%d)\n",
           orig_write, bulb14_state, aspect43_state, video_hooks_state, vid_nr_hooks_state, staple_state, longexp_state, wb_hooks_state);
    printk("a7r3_fl4: raw_ov=%ld (read only at load)\n", raw_ov_control(A7R3_RAW_OV_CMD_QUERY));
    return 0;
}
