/* Standalone unloadable Pure-RAM HEVC silicon probe for Sony A7R3 v3.10. */
#include <stdint.h>

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);
extern void on_each_cpu(void (*func)(void *), void *info, int wait);

/* Verified A7R3 v3.10 av-cam.bin (base 0x635c6000) hook addresses */
#define HEVC_CFG_VA     0x639e2608u /* 0x41c608: set_config_param */
#define HEVC_START_VA   0x639d0a70u /* 0x40aa70: ImolaEncStart */
#define HEVC_ERR_VA     0x639eb610u /* 0x425610: action_imola_error_result */
#define HEVC_BSO_VA     0x639eb660u /* 0x425660: action_enc_bso_done_callback */

static volatile uint32_t cfg_hits;
static volatile uint32_t start_hits;
static volatile uint32_t err_hits;
static volatile uint32_t bso_hits;

static int g_armed;

static const unsigned char cfg_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x43, 0x04, 0x46, 0x00, 0xf5, 0xdc, 0x60, 0x89, 0xb0
};
static const unsigned char start_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x4f, 0x00, 0xf5, 0x96, 0x47, 0x07, 0xf1, 0xbc, 0x05
};
static const unsigned char err_orig[12] = {
    0x30, 0xb5, 0x04, 0x46, 0x87, 0xb0, 0x0d, 0x46, 0x02, 0xf0, 0x2c, 0xf9
};
static const unsigned char bso_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x41, 0x04, 0x46, 0x0b, 0x78, 0xbc, 0xb0, 0x0d, 0x46
};

static unsigned char cfg_patch[12];
static unsigned char start_patch[12];
static unsigned char err_patch[12];
static unsigned char bso_patch[12];

/* ---- Hook 1: set_config_param (0x639e2608) ---- */
__attribute__((naked, noinline))
static int hevc_cfg_orig(void *enc_obj, const void *cfg_in)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, lr}\n"
        "mov  r4, r0\n"
        "add  r0, r0, #0x6e0\n"
        "sub  sp, sp, #0x24\n"
        "ldr  r12, =0x639e2615\n" /* 0x41c614 | 1 */
        "bx   r12\n"
    );
}

int hevc_cfg_entry(uint8_t *enc_obj, const uint8_t *cfg_in)
{
    uint8_t local_cfg[0x88] __attribute__((aligned(4)));
    uint32_t orig_stype, fps_idx, br_idx, new_br;
    uint16_t w, h;
    unsigned int i;

    if (!enc_obj || !cfg_in)
        return hevc_cfg_orig(enc_obj, cfg_in);

    for (i = 0u; i < 0x88u; i++)
        local_cfg[i] = cfg_in[i];

    orig_stype = *(const volatile uint32_t *)(local_cfg + 0x14u);
    w          = *(const volatile uint16_t *)(local_cfg + 0x08u);
    h          = *(const volatile uint16_t *)(local_cfg + 0x0au);
    fps_idx    = *(const volatile uint32_t *)(local_cfg + 0x20u);
    br_idx     = *(const volatile uint32_t *)(local_cfg + 0x34u);

    if (orig_stype == 4u || orig_stype == 0x0eu) {
        int ret;
        uint32_t hevc_row, avc_row;

        *(volatile uint32_t *)(local_cfg + 0x14u) = 0x0eu; /* HEVC_MP4 */
        new_br = br_idx;
        if (w == 3840u && h == 2160u && br_idx == 0x0bu) {
            new_br = 0x0cu; /* map 100M -> 60M so config_start_param_hevc matches */
            *(volatile uint32_t *)(local_cfg + 0x34u) = new_br;
        }

        ret = hevc_cfg_orig(enc_obj, local_cfg);
        hevc_row = *(const volatile uint32_t *)(uintptr_t)(enc_obj + 0x7e4u);
        avc_row  = *(const volatile uint32_t *)(uintptr_t)(enc_obj + 0x7e0u);
        cfg_hits++;
        printk("hevc_probe: set_cfg stype=%u->14 %ux%u fps=%u br=0x%x->0x%x ret=%d hevc_row=%08x avc_row=%08x\n",
               (unsigned int)orig_stype, (unsigned int)w, (unsigned int)h,
               (unsigned int)fps_idx, (unsigned int)br_idx, (unsigned int)new_br,
               ret, (unsigned int)hevc_row, (unsigned int)avc_row);
        return ret;
    }

    return hevc_cfg_orig(enc_obj, cfg_in);
}

/* ---- Hook 2: ImolaEncStart (0x639d0a70) ---- */
__attribute__((naked, noinline))
static int hevc_start_orig(void *handle, void *start_param)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, r10, r11, lr}\n"
        "add  r7, r0, #0x4b00\n"
        "add  r5, r7, #0xbc\n"
        "ldr  r12, =0x639d0a7d\n" /* 0x40aa7c | 1 */
        "bx   r12\n"
    );
}

int hevc_start_entry(void *handle, uint8_t *start_param)
{
    uint32_t codec = 0xffu;
    uint32_t es_fmt = 0xffu;
    uint32_t gop = 0u;
    uint32_t w9c = 0u;
    int ret;

    if (start_param) {
        codec  = *(const volatile uint8_t *)(start_param + 0x88u);
        es_fmt = *(const volatile uint8_t *)(start_param + 0x89u);
        gop    = *(const volatile uint16_t *)(start_param + 0x96u);
        w9c    = *(const volatile uint32_t *)(start_param + 0x9cu);
    }

    ret = hevc_start_orig(handle, start_param);
    start_hits++;
    printk("hevc_probe: ImolaEncStart codec=%u es_fmt=%u gop=%u w9c=%08x -> IMOLA_RESP=%d (0x%x)\n",
           (unsigned int)codec, (unsigned int)es_fmt, (unsigned int)gop,
           (unsigned int)w9c, ret, (unsigned int)ret);
    return ret;
}

/* ---- Hook 3: action_imola_error_result (0x639eb610) ---- */
__attribute__((naked, noinline))
static int hevc_err_orig(void *state, void *err_evt)
{
    __asm__ volatile(
        "push {r4, r5, lr}\n"
        "mov  r4, r0\n"
        "sub  sp, sp, #0x1c\n"
        "mov  r5, r1\n"
        "ldr  r12, =0x639ed875\n" /* 0x427874 | 1 */
        "blx  r12\n"
        "ldr  r12, =0x639eb61d\n" /* 0x42561c | 1 */
        "bx   r12\n"
    );
}

int hevc_err_entry(void *state, const uint32_t *err_evt)
{
    uint32_t w0 = err_evt ? err_evt[0] : 0u;
    uint32_t w1 = err_evt ? err_evt[1] : 0u;
    uint32_t w2 = err_evt ? err_evt[2] : 0u;

    err_hits++;
    printk("hevc_probe: IMOLA_FATAL_ERR cnt=%u w0=%08x w1=%08x w2=%08x\n",
           (unsigned int)err_hits, (unsigned int)w0, (unsigned int)w1, (unsigned int)w2);
    return hevc_err_orig(state, (void *)(uintptr_t)err_evt);
}

/* ---- Hook 4: action_enc_bso_done_callback (0x639eb660) ---- */
__attribute__((naked, noinline))
static int hevc_bso_orig(void *state, void *bso_evt)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, lr}\n"
        "mov  r4, r0\n"
        "ldrb r3, [r1]\n"
        "sub  sp, sp, #0xf0\n"
        "mov  r5, r1\n"
        "ldr  r12, =0x639eb66d\n" /* 0x42566c | 1 */
        "bx   r12\n"
    );
}

int hevc_bso_entry(void *state, const uint8_t *bso_evt)
{
    uint32_t cnt = ++bso_hits;

    if (cnt <= 10u || (cnt & 31u) == 0u) {
        uint32_t pic_flag = bso_evt ? bso_evt[0] : 0u;
        uint32_t pic_id   = bso_evt ? *(const volatile uint16_t *)(bso_evt + 2u) : 0u;
        uint32_t au_st    = bso_evt ? bso_evt[8] : 0xffu;
        uint32_t es_addr  = bso_evt ? *(const volatile uint32_t *)(bso_evt + 0x0cu) : 0u;
        uint32_t au_sz    = bso_evt ? *(const volatile uint32_t *)(bso_evt + 0x10u) : 0u;
        uint32_t vcl_sz   = bso_evt ? *(const volatile uint32_t *)(bso_evt + 0x50u) : 0u;

        printk("hevc_probe: BSO cnt=%u flag=%u pic_id=%u au_st=%u es=%08x au_sz=%u vcl_sz=%u\n",
               (unsigned int)cnt, (unsigned int)pic_flag, (unsigned int)pic_id,
               (unsigned int)au_st, (unsigned int)es_addr,
               (unsigned int)au_sz, (unsigned int)vcl_sz);
    }

    return hevc_bso_orig(state, (void *)(uintptr_t)bso_evt);
}

/* ---- Code patching helpers ---- */
typedef struct {
    uintptr_t address;
    const unsigned char *original;
    const unsigned char *patch;
} ProbeSite;

static int bytes_equal(const unsigned char *a, const unsigned char *b, unsigned int n)
{
    unsigned int i;
    for (i = 0u; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void build_movwt_jump(unsigned char out[12], uint32_t target)
{
    uint16_t lo = (uint16_t)target;
    uint16_t hi = (uint16_t)(target >> 16);
    unsigned imm4, i, imm3, imm8;
    uint16_t mw1, mw2, mt1, mt2;

    imm4 = (lo >> 12) & 0xfu; i = (lo >> 11) & 1u; imm3 = (lo >> 8) & 7u; imm8 = lo & 0xffu;
    mw1 = (uint16_t)(0xf240u | (i << 10) | imm4);
    mw2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);
    imm4 = (hi >> 12) & 0xfu; i = (hi >> 11) & 1u; imm3 = (hi >> 8) & 7u; imm8 = hi & 0xffu;
    mt1 = (uint16_t)(0xf2c0u | (i << 10) | imm4);
    mt2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);

    out[0]  = (unsigned char)mw1; out[1]  = (unsigned char)(mw1 >> 8);
    out[2]  = (unsigned char)mw2; out[3]  = (unsigned char)(mw2 >> 8);
    out[4]  = (unsigned char)mt1; out[5]  = (unsigned char)(mt1 >> 8);
    out[6]  = (unsigned char)mt2; out[7]  = (unsigned char)(mt2 >> 8);
    out[8]  = 0x60; out[9]  = 0x47; /* bx r12 */
    out[10] = 0x00; out[11] = 0xbf; /* nop */
}

static void flush_line(unsigned long addr)
{
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(addr) : "memory");
}

static void flush_probe_caches(void)
{
    flush_line(HEVC_CFG_VA);
    flush_line(HEVC_CFG_VA + 11u);
    flush_line(HEVC_START_VA);
    flush_line(HEVC_START_VA + 11u);
    flush_line(HEVC_ERR_VA);
    flush_line(HEVC_ERR_VA + 11u);
    flush_line(HEVC_BSO_VA);
    flush_line(HEVC_BSO_VA + 11u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

static void invalidate_instructions(void *arg)
{
    (void)arg;
    __asm__ volatile("mcr p15, 0, %0, c7, c5, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static void write12(uintptr_t addr, const unsigned char *data)
{
    volatile unsigned char *dst = (volatile unsigned char *)addr;
    unsigned int i;
    for (i = 0u; i < 12u; i++)
        dst[i] = data[i];
}

static const ProbeSite probe_sites[4] = {
    { HEVC_CFG_VA,   cfg_orig,   cfg_patch },
    { HEVC_START_VA, start_orig, start_patch },
    { HEVC_ERR_VA,   err_orig,   err_patch },
    { HEVC_BSO_VA,   bso_orig,   bso_patch },
};

static int do_arm_probe(void *arg)
{
    unsigned int i, j;
    (void)arg;

    for (i = 0u; i < 4u; i++) {
        if (!bytes_equal((const unsigned char *)probe_sites[i].address, probe_sites[i].original, 12u))
            return -((int)i + 20);
    }

    for (i = 0u; i < 4u; i++) {
        write12(probe_sites[i].address, probe_sites[i].patch);
        if (bytes_equal((const unsigned char *)probe_sites[i].address, probe_sites[i].patch, 12u))
            continue;
        for (j = i + 1u; j > 0u; j--)
            write12(probe_sites[j - 1u].address, probe_sites[j - 1u].original);
        flush_probe_caches();
        return -5;
    }

    flush_probe_caches();
    g_armed = 1;
    return 0;
}

static int do_disarm_probe(void *arg)
{
    unsigned int i;
    (void)arg;

    for (i = 0u; i < 4u; i++) {
        if (bytes_equal((const unsigned char *)probe_sites[i].address, probe_sites[i].patch, 12u))
            write12(probe_sites[i].address, probe_sites[i].original);
    }
    flush_probe_caches();
    g_armed = 0;
    return 0;
}

int init_module(void)
{
    int ret;

    build_movwt_jump(cfg_patch,   (uint32_t)(uintptr_t)&hevc_cfg_entry);
    build_movwt_jump(start_patch, (uint32_t)(uintptr_t)&hevc_start_entry);
    build_movwt_jump(err_patch,   (uint32_t)(uintptr_t)&hevc_err_entry);
    build_movwt_jump(bso_patch,   (uint32_t)(uintptr_t)&hevc_bso_entry);

    ret = stop_machine(do_arm_probe, 0, 0);
    if (ret != 0) {
        printk("hevc_probe: signature mismatch or patch error (err=%d)\n", ret);
        return ret;
    }

    on_each_cpu(invalidate_instructions, 0, 1);
    printk("hevc_probe: armed 4 hooks (cfg=%08x start=%08x err=%08x bso=%08x)\n",
           HEVC_CFG_VA, HEVC_START_VA, HEVC_ERR_VA, HEVC_BSO_VA);
    return 0;
}

void cleanup_module(void)
{
    if (!g_armed) {
        printk("hevc_probe: unloaded (not armed)\n");
        return;
    }
    stop_machine(do_disarm_probe, 0, 0);
    on_each_cpu(invalidate_instructions, 0, 1);
    printk("hevc_probe: disarmed 4 hooks (cfg=%u start=%u err=%u bso=%u)\n",
           (unsigned int)cfg_hits, (unsigned int)start_hits,
           (unsigned int)err_hits, (unsigned int)bso_hits);
}
