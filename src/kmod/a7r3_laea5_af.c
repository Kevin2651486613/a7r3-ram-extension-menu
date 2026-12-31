/* Pure-RAM unified LA-EA5 screwdriver A-mount AF baseline for Sony ILCE-7RM3 v3.10.
 *
 * Combines the verified A7R4 v1.20 mount-handshake patches (cmd 0x07, cmd 0x3D,
 * cmd 0x5A capability bitmap + BodyCap r5_5a) with the Phase 1 Camera::Lens /
 * Camera::LC SSM motor reuse patches. Zero Flash writes; rmmod restores stock bytes.
 *
 * Usage: insmod a7r3_laea5_af.ko, then re-seat/hot-attach LA-EA5 once so the
 * mount handshake (cmd 0x07 / cmd 0x5A / BodyCap) executes cleanly.
 */
#include <stdint.h>

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);

#define CMD3D_VA     0x6388cfbcu
#define CMD5A_VA     0x6388cfe8u
#define CMD_TBL_VA   0x64659029u
#define SEND_CMD_FN  0x6388898du
#define CMD_CB_VA    0x63d06673u
#define CAPS_4D49E   0x64655b8fu

struct patch_rec {
    uint32_t va;
    uint32_t len;
    unsigned char orig[8];
    unsigned char repl[8];
};

static const struct patch_rec g_patches[] = {
    /* BodyCap r5_5a mask #2: A7R3 7f 01 -> A7R4 v1.20 3f 03 */
    { 0x63efcda0u, 8u, { 0x7f, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 },
                       { 0x3f, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00 } },
    /* Mount handshake cmd 0x07: [0x07, 0x00] -> [0x07, 0x08] */
    { 0x6388cf52u, 6u, { 0x00, 0x23, 0xad, 0xf8, 0x04, 0x30 },
                       { 0x08, 0x23, 0x8d, 0xf8, 0x05, 0x30 } },
    /* supports_cmd(0x5A) predicate -> 1 */
    { 0x6385c4b4u, 4u, { 0x10, 0xb5, 0x5a, 0x20 }, { 0x01, 0x20, 0x70, 0x47 } },
    /* caps_4d49e+8 / +9 -> 0 (clear 0x20b1 AF/MF popup and 0x20b2 AF_IMPOSSIBLE) */
    { 0x63891f1au, 6u, { 0x83, 0x78, 0xc3, 0xf3, 0x40, 0x03 }, { 0x00, 0x23, 0x00, 0xbf, 0x00, 0xbf } },
    { 0x63891f22u, 6u, { 0xc3, 0x78, 0xc3, 0xf3, 0x80, 0x13 }, { 0x00, 0x23, 0x00, 0xbf, 0x00, 0xbf } },
    /* Actuator type -> 1 (SSM/SAM) for libObj and Camera::Lens */
    { 0x6388afb6u, 4u, { 0xc1, 0xf3, 0x03, 0x01 }, { 0x01, 0x21, 0x00, 0xbf } },
    { 0x638922a6u, 4u, { 0x00, 0xf0, 0x0f, 0x00 }, { 0x01, 0x20, 0x00, 0xbf } },
    /* 4 Camera::Lens +0x4e actuator reads -> 1 */
    { 0x63891c3au, 4u, { 0x93, 0xf8, 0x4e, 0x20 }, { 0x01, 0x22, 0x00, 0xbf } },
    { 0x63892b62u, 4u, { 0x93, 0xf8, 0x4e, 0x20 }, { 0x01, 0x22, 0x00, 0xbf } },
    { 0x63892c7cu, 4u, { 0x93, 0xf8, 0x4e, 0x20 }, { 0x01, 0x22, 0x00, 0xbf } },
    { 0x63892caau, 4u, { 0x93, 0xf8, 0x4e, 0x10 }, { 0x01, 0x21, 0x00, 0xbf } },
    /* 3 Camera::LC +0x4e actuator reads -> 1 */
    { 0x6385b786u, 4u, { 0xc1, 0xf3, 0x03, 0x01 }, { 0x01, 0x21, 0x00, 0xbf } },
    { 0x63858a14u, 4u, { 0x93, 0xf8, 0x4e, 0x00 }, { 0x01, 0x20, 0x00, 0xbf } },
    { 0x638588f6u, 4u, { 0x95, 0xf8, 0x4e, 0x30 }, { 0x01, 0x23, 0x00, 0xbf } },
    /* Camera::LC @0x63856740 r5=1 before bne nop */
    { 0x63856740u, 4u, { 0x05, 0xf0, 0x0f, 0x05 }, { 0x01, 0x25, 0x00, 0xbf } },
    /* 7 Camera::LC actuator_type == 1 bne -> nop */
    { 0x63855c4au, 2u, { 0x09, 0xd1 }, { 0x00, 0xbf } },
    { 0x63856726u, 2u, { 0x26, 0xd1 }, { 0x00, 0xbf } },
    { 0x63856746u, 2u, { 0x13, 0xd1 }, { 0x00, 0xbf } },
    { 0x63856846u, 2u, { 0x08, 0xd1 }, { 0x00, 0xbf } },
    { 0x638568cau, 2u, { 0x06, 0xd1 }, { 0x00, 0xbf } },
    { 0x63856c5au, 2u, { 0x03, 0xd1 }, { 0x00, 0xbf } },
    { 0x63856e7cu, 2u, { 0x0c, 0xd1 }, { 0x00, 0xbf } },
};

#define NUM_PATCHES (sizeof(g_patches) / sizeof(g_patches[0]))

static const unsigned char g_3d_orig[8] = { 0x7f, 0xb5, 0x00, 0x21, 0x68, 0x46, 0x18, 0x22 };
static const unsigned char g_5a_orig[8] = { 0x00, 0xb5, 0x8f, 0xb0, 0x00, 0x21, 0x38, 0x22 };

static int g_applied;
static unsigned char g_orig_c8, g_orig_c9;

static int mem_eq(const unsigned char *a, const unsigned char *b, uint32_t n)
{
    uint32_t i;
    for (i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void sync_cache_range(uintptr_t addr, uint32_t len)
{
    uintptr_t p = addr & ~31u;
    uintptr_t end = addr + len;
    while (p < end) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");
        p += 32u;
    }
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    p = addr & ~31u;
    while (p < end) {
        __asm__ volatile("mcr p15, 0, %0, c7, c5, 1" :: "r"(p) : "memory");
        p += 32u;
    }
    __asm__ volatile("mcr p15, 0, %0, c7, c5, 6" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory");
    __asm__ volatile(".inst 0xf57ff06f" ::: "memory");
}

static int hook_3d_c(void)
{
    uint8_t buf[0x18];
    unsigned i;
    for (i = 0; i < 0x18u; i++)
        buf[i] = 0u;
    buf[0] = 0x3du;
    buf[1] = 0xbdu;
    buf[2] = 0x16u;
    return ((int (*)(void *, void *))SEND_CMD_FN)(buf, (void *)CMD_CB_VA);
}

static int hook_5a_c(void)
{
    uint8_t buf[0x38];
    const volatile uint8_t *tbl = (const volatile uint8_t *)CMD_TBL_VA;
    unsigned i;

    for (i = 0; i < 0x38u; i++)
        buf[i] = 0u;
    buf[0] = 0x5au;
    for (i = 1u; i <= 0x5cu; i++) {
        if (tbl[i]) {
            unsigned bit = i - 1u;
            buf[1u + (bit >> 3)] |= (uint8_t)(1u << (bit & 7u));
        }
    }
    buf[5] |= 0x80u;
    buf[7] |= 0x08u;
    buf[0x21] = 0x1fu;

    return ((int (*)(void *, void *))SEND_CMD_FN)(buf, (void *)CMD_CB_VA);
}

static void write_ldr_pc(uintptr_t va, uint32_t dst)
{
    volatile unsigned char *p = (volatile unsigned char *)va;
    p[0] = 0xdfu; p[1] = 0xf8u; p[2] = 0x00u; p[3] = 0xf0u;
    p[4] = (unsigned char)(dst & 0xffu);
    p[5] = (unsigned char)((dst >> 8) & 0xffu);
    p[6] = (unsigned char)((dst >> 16) & 0xffu);
    p[7] = (unsigned char)((dst >> 24) & 0xffu);
    sync_cache_range(va, 8u);
}

static int do_apply(void *arg)
{
    unsigned i, j;
    const unsigned char *p3d = (const unsigned char *)(uintptr_t)CMD3D_VA;
    const unsigned char *p5a = (const unsigned char *)(uintptr_t)CMD5A_VA;
    unsigned char *c = (unsigned char *)(uintptr_t)CAPS_4D49E;
    (void)arg;

    for (i = 0; i < NUM_PATCHES; i++) {
        const unsigned char *live = (const unsigned char *)(uintptr_t)g_patches[i].va;
        if (!mem_eq(live, g_patches[i].orig, g_patches[i].len)) {
            printk("a7r3_laea5_af: sig mismatch at %08x (%02x %02x)\n",
                   g_patches[i].va, live[0], live[1]);
            return -(int)(i + 1);
        }
    }
    if (!mem_eq(p3d, g_3d_orig, 8u)) {
        printk("a7r3_laea5_af: sig mismatch at 3d (%02x %02x)\n", p3d[0], p3d[1]);
        return -101;
    }
    if (!mem_eq(p5a, g_5a_orig, 8u)) {
        printk("a7r3_laea5_af: sig mismatch at 5a (%02x %02x)\n", p5a[0], p5a[1]);
        return -102;
    }

    for (i = 0; i < NUM_PATCHES; i++) {
        unsigned char *live = (unsigned char *)(uintptr_t)g_patches[i].va;
        for (j = 0; j < g_patches[i].len; j++)
            live[j] = g_patches[i].repl[j];
        sync_cache_range(g_patches[i].va, g_patches[i].len);
        if (!mem_eq(live, g_patches[i].repl, g_patches[i].len)) {
            do {
                unsigned char *rlive = (unsigned char *)(uintptr_t)g_patches[i].va;
                for (j = 0; j < g_patches[i].len; j++)
                    rlive[j] = g_patches[i].orig[j];
                sync_cache_range(g_patches[i].va, g_patches[i].len);
            } while (i-- != 0);
            return -5;
        }
    }

    write_ldr_pc(CMD3D_VA, ((uint32_t)(uintptr_t)hook_3d_c) & ~1u);
    write_ldr_pc(CMD5A_VA, ((uint32_t)(uintptr_t)hook_5a_c) & ~1u);

    g_orig_c8 = c[8];
    g_orig_c9 = c[9];
    c[8] = 0u;
    c[9] = 0u;
    sync_cache_range((uintptr_t)&c[8], 2u);
    if (c[8] != 0u || c[9] != 0u) {
        c[8] = g_orig_c8;
        c[9] = g_orig_c9;
        sync_cache_range((uintptr_t)&c[8], 2u);
        for (i = 0; i < 8u; i++) {
            ((unsigned char *)(uintptr_t)CMD3D_VA)[i] = g_3d_orig[i];
            ((unsigned char *)(uintptr_t)CMD5A_VA)[i] = g_5a_orig[i];
        }
        sync_cache_range(CMD3D_VA, 8u);
        sync_cache_range(CMD5A_VA, 8u);
        for (i = 0; i < NUM_PATCHES; i++) {
            unsigned char *rlive = (unsigned char *)(uintptr_t)g_patches[i].va;
            for (j = 0; j < g_patches[i].len; j++)
                rlive[j] = g_patches[i].orig[j];
            sync_cache_range(g_patches[i].va, g_patches[i].len);
        }
        return -5;
    }

    g_applied = 1;
    return 0;
}

static int do_restore(void *arg)
{
    unsigned i, j;
    unsigned char *p3d = (unsigned char *)(uintptr_t)CMD3D_VA;
    unsigned char *p5a = (unsigned char *)(uintptr_t)CMD5A_VA;
    unsigned char *c = (unsigned char *)(uintptr_t)CAPS_4D49E;
    (void)arg;

    if (!g_applied)
        return 0;

    c[8] = g_orig_c8;
    c[9] = g_orig_c9;
    sync_cache_range((uintptr_t)&c[8], 2u);

    for (i = 0; i < 8u; i++) {
        p3d[i] = g_3d_orig[i];
        p5a[i] = g_5a_orig[i];
    }
    sync_cache_range(CMD3D_VA, 8u);
    sync_cache_range(CMD5A_VA, 8u);

    for (i = 0; i < NUM_PATCHES; i++) {
        unsigned char *live = (unsigned char *)(uintptr_t)g_patches[i].va;
        for (j = 0; j < g_patches[i].len; j++)
            live[j] = g_patches[i].orig[j];
        sync_cache_range(g_patches[i].va, g_patches[i].len);
    }

    g_applied = 0;
    return 0;
}

int init_module(void)
{
    int ret = stop_machine(do_apply, 0, 0);
    printk("a7r3_laea5_af: apply %u patches + 2 hooks ret=%d\n",
           (unsigned)NUM_PATCHES, ret);
    return ret;
}

void cleanup_module(void)
{
    int ret = stop_machine(do_restore, 0, 0);
    printk("a7r3_laea5_af: restore ret=%d\n", ret);
}
