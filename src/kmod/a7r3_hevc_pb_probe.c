/* Standalone unloadable Pure-RAM HEVC decoder observer for Sony A7R3 v3.10. */
#include <stdint.h>

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);
extern void on_each_cpu(void (*func)(void *), void *info, int wait);

/* Verified A7R3 v3.10 av-cam.bin (base 0x635c6000) decoder hook addresses */
#define DEC_PARAM_VA 0x639d89ecu /* 0x4129ec: create_imola_dec_start_param */
#define DEC_START_VA 0x639d5204u /* 0x40f204: dec_start */

static volatile uint32_t dec_param_hits;
static volatile uint32_t dec_start_hits;
static int g_armed;

static const unsigned char dec_param_orig[12] = {
    0xf0, 0xb5, 0x0f, 0x46, 0x0e, 0x46, 0x00, 0xf1, 0x08, 0x04, 0x05, 0x46
};
static const unsigned char dec_start_orig[12] = {
    0x2d, 0xe9, 0xf0, 0x47, 0x94, 0xb0, 0x81, 0x46, 0x0f, 0x46, 0x16, 0x46
};

static unsigned char dec_param_patch[12];
static unsigned char dec_start_patch[12];

/* ---- Hook 1: create_imola_dec_start_param (0x639d89ec) ---- */
__attribute__((naked, noinline))
static int pb_dec_param_orig(void *dec_param, const void *open_param)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, lr}\n"
        "mov  r7, r1\n"
        "mov  r6, r1\n"
        "add  r4, r0, #8\n"
        "mov  r5, r0\n"
        "ldr  r12, =0x639d89f9\n" /* 0x4129f8 | 1 */
        "bx   r12\n"
    );
}

int pb_dec_param_entry(uint8_t *dec_param, const uint8_t *open_param)
{
    uint32_t stype = open_param ? *(const volatile uint32_t *)(open_param + 0x10u) : 0xffu;
    int ret;
    uint32_t codec, es_fmt;

    if (open_param && stype == 4u)
        *(volatile uint32_t *)(uintptr_t)(open_param + 0x10u) = 0x0eu; /* EXPERIMENT: force HEVC */
    ret = pb_dec_param_orig(dec_param, open_param);
    codec = dec_param ? *(const volatile uint8_t *)(dec_param + 0x89u) : 0xffu;
    es_fmt = dec_param ? *(const volatile uint8_t *)(dec_param + 0x88u) : 0xffu;
    if (dec_param) {
        const volatile uint32_t *p = (const volatile uint32_t *)dec_param;
        unsigned int i;
        for (i = 0u; i < 40u; i += 8u)
            printk("hevc_pb: dec_param[%u] %08x %08x %08x %08x %08x %08x %08x %08x\n",
                   i, p[i], p[i+1], p[i+2], p[i+3], p[i+4], p[i+5], p[i+6], p[i+7]);
    }

    dec_param_hits++;
    if (open_param) {
        const volatile uint32_t *w = (const volatile uint32_t *)open_param;
        printk("hevc_pb: open_param %08x %08x %08x %08x %08x %08x %08x %08x\n",
               w[0], w[1], w[2], w[3], w[4], w[5], w[6], w[7]);
        printk("hevc_pb: open_param %08x %08x %08x %08x %08x %08x %08x %08x\n",
               w[8], w[9], w[10], w[11], w[12], w[13], w[14], w[15]);
        printk("hevc_pb: open_param %08x %08x %08x %08x %08x %08x %08x %08x\n",
               w[16], w[17], w[18], w[19], w[20], w[21], w[22], w[23]);
    }
    printk("hevc_pb: dec_param stype=%u ret=%d codec=%u es_fmt=%u\n",
           (unsigned int)stype, ret, (unsigned int)codec, (unsigned int)es_fmt);
    return ret;
}

/* ---- Hook 2: dec_start (0x639d5204) ---- */
__attribute__((naked, noinline))
static int pb_dec_start_orig(void *h, uint32_t mode, void *param, void *cb)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, r10, lr}\n"
        "sub  sp, sp, #0x50\n"
        "mov  r9, r0\n"
        "mov  r7, r1\n"
        "mov  r6, r2\n"
        "ldr  r12, =0x639d5211\n" /* 0x40f210 | 1 */
        "bx   r12\n"
    );
}

int pb_dec_start_entry(void *h, uint32_t mode, void *param, void *cb)
{
    int ret;
    {
        const volatile uint32_t *p = (const volatile uint32_t *)param;
        unsigned int i;
        if (p) {
            for (i = 0u; i < 24u; i += 8u)
                printk("hevc_pb: start_param[%u] %08x %08x %08x %08x %08x %08x %08x %08x\n",
                       i, p[i], p[i+1], p[i+2], p[i+3], p[i+4], p[i+5], p[i+6], p[i+7]);
        }
    }
    ret = pb_dec_start_orig(h, mode, param, cb);
    dec_start_hits++;
    printk("hevc_pb: dec_start mode=%u -> ret=%d (0x%x)\n",
           (unsigned int)mode, ret, (unsigned int)ret);
    return ret;
}

/* ---- Patching helpers ---- */
typedef struct {
    uintptr_t address;
    const unsigned char *original;
    const unsigned char *patch;
} PbSite;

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

static void flush_pb_caches(void)
{
    flush_line(DEC_PARAM_VA);
    flush_line(DEC_PARAM_VA + 11u);
    flush_line(DEC_START_VA);
    flush_line(DEC_START_VA + 11u);
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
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

static const PbSite pb_sites[2] = {
    { DEC_PARAM_VA, dec_param_orig, dec_param_patch },
    { DEC_START_VA, dec_start_orig, dec_start_patch },
};

static int do_arm_pb(void *arg)
{
    unsigned int i, j;
    (void)arg;

    for (i = 0u; i < 2u; i++) {
        if (!bytes_equal((const unsigned char *)pb_sites[i].address, pb_sites[i].original, 12u))
            return -((int)i + 20);
    }

    for (i = 0u; i < 2u; i++) {
        write12(pb_sites[i].address, pb_sites[i].patch);
        if (bytes_equal((const unsigned char *)pb_sites[i].address, pb_sites[i].patch, 12u))
            continue;
        for (j = i + 1u; j > 0u; j--)
            write12(pb_sites[j - 1u].address, pb_sites[j - 1u].original);
        flush_pb_caches();
        return -5;
    }

    flush_pb_caches();
    g_armed = 1;
    return 0;
}

static int do_disarm_pb(void *arg)
{
    unsigned int i;
    (void)arg;

    for (i = 0u; i < 2u; i++) {
        if (bytes_equal((const unsigned char *)pb_sites[i].address, pb_sites[i].patch, 12u))
            write12(pb_sites[i].address, pb_sites[i].original);
    }
    flush_pb_caches();
    g_armed = 0;
    return 0;
}

int init_module(void)
{
    int ret;

    build_movwt_jump(dec_param_patch, (uint32_t)(uintptr_t)&pb_dec_param_entry);
    build_movwt_jump(dec_start_patch, (uint32_t)(uintptr_t)&pb_dec_start_entry);

    ret = stop_machine(do_arm_pb, 0, 0);
    if (ret != 0) {
        printk("hevc_pb: signature mismatch or patch error (err=%d)\n", ret);
        return ret;
    }

    on_each_cpu(invalidate_instructions, 0, 1);
    printk("hevc_pb: armed 2 dec hooks (param=%08x start=%08x)\n",
           DEC_PARAM_VA, DEC_START_VA);
    return 0;
}

void cleanup_module(void)
{
    if (!g_armed) {
        printk("hevc_pb: unloaded (not armed)\n");
        return;
    }
    stop_machine(do_disarm_pb, 0, 0);
    on_each_cpu(invalidate_instructions, 0, 1);
    printk("hevc_pb: disarmed 2 dec hooks (param=%u start=%u)\n",
           (unsigned int)dec_param_hits, (unsigned int)dec_start_hits);
}
