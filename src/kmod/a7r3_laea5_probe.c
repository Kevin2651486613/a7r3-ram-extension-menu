/* Standalone unloadable Pure-RAM LA-EA5 Phase 0 handshake probe & optional
 * BodyCap (cmd 0x51) A7R4 v1.20 identity spoof for Sony ILCE-7RM3 v3.10.
 *
 * Verified A7R3 v3.10 av-cam.bin addresses:
 *   0x64659029  supports_cmd[] table (0x5A -> supports_cmd(0x5A), 0x51 -> cmd 0x51)
 *   0x6472e364  g_lens_info pointer slot (points to active LensInfo struct)
 *   0x64659222  last-sent 16-byte BodyCap buffer cached by 0x6388a700
 *   0x63efcda0  r5_5a 8-byte BodyCap mask #2 (sole ref: 0x6388a87e):
 *                 A7R3 v3.10:  7f 01 00 00 00 00 00 00
 *                 A7R4 v1.10:  7f 01 00 00 00 00 00 00
 *                 A7R4 v1.20:  3f 01 00 00 00 00 00 00 (+ bit 9 if info[0x15d]&0x10)
 *
 * Build modes:
 *   default (-DA7R3_LAEA5_SPOOF_BODYCAP=0): read-only Phase 0 telemetry dump
 *   spoof   (-DA7R3_LAEA5_SPOOF_BODYCAP=1): also patch 0x63efcda0 -> 3f 03 ...
 *     (hot-swap/re-seat LA-EA5 after insmod so cmd 0x51/0x0a re-handshakes;
 *      rmmod restores stock 7f 01 ... cleanly).
 */
#include <stdint.h>

#ifndef A7R3_LAEA5_SPOOF_BODYCAP
#define A7R3_LAEA5_SPOOF_BODYCAP 0
#endif

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);

#define A7R3_SUPPORTS_CMD_TBL  0x64659029u
#define A7R3_G_LENS_INFO_SLOT  0x6472e364u
#define A7R3_BODYCAP_CACHE_VA  0x64659222u
#define A7R3_R5_5A_VA          0x63efcda0u
#define A7R3_R5_5A_LEN         8u

#if A7R3_LAEA5_SPOOF_BODYCAP
static const unsigned char A7R3_R5_5A_ORIG[A7R3_R5_5A_LEN] = {
    0x7f, 0x01, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static const unsigned char A7R3_R5_5A_SPOOF[A7R3_R5_5A_LEN] = {
    0x3f, 0x03, 0x00, 0x00, 0x00, 0x00, 0x00, 0x00
};
static int g_did_patch;

static int bytes_eq(const unsigned char *a, const unsigned char *b, unsigned n)
{
    unsigned i;
    for (i = 0; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static void flush_dcache_range(uintptr_t addr, unsigned len)
{
    uintptr_t p = addr & ~31u;
    uintptr_t end = addr + len;
    while (p < end) {
        __asm__ volatile("mcr p15, 0, %0, c7, c14, 1" :: "r"(p) : "memory");
        p += 32u;
    }
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb sy */
}

static int do_patch_r5(void *arg)
{
    unsigned char *live = (unsigned char *)(uintptr_t)A7R3_R5_5A_VA;
    unsigned i;
    (void)arg;

    if (bytes_eq(live, A7R3_R5_5A_SPOOF, A7R3_R5_5A_LEN)) {
        g_did_patch = 0;
        return 0;
    }
    if (!bytes_eq(live, A7R3_R5_5A_ORIG, A7R3_R5_5A_LEN))
        return -22;

    for (i = 0; i < A7R3_R5_5A_LEN; i++)
        live[i] = A7R3_R5_5A_SPOOF[i];
    flush_dcache_range(A7R3_R5_5A_VA, A7R3_R5_5A_LEN);

    if (!bytes_eq(live, A7R3_R5_5A_SPOOF, A7R3_R5_5A_LEN)) {
        for (i = 0; i < A7R3_R5_5A_LEN; i++)
            live[i] = A7R3_R5_5A_ORIG[i];
        flush_dcache_range(A7R3_R5_5A_VA, A7R3_R5_5A_LEN);
        return -5;
    }
    g_did_patch = 1;
    return 0;
}

static int do_restore_r5(void *arg)
{
    unsigned char *live = (unsigned char *)(uintptr_t)A7R3_R5_5A_VA;
    unsigned i;
    (void)arg;

    if (bytes_eq(live, A7R3_R5_5A_ORIG, A7R3_R5_5A_LEN))
        return 0;
    if (!bytes_eq(live, A7R3_R5_5A_SPOOF, A7R3_R5_5A_LEN))
        return -22;

    for (i = 0; i < A7R3_R5_5A_LEN; i++)
        live[i] = A7R3_R5_5A_ORIG[i];
    flush_dcache_range(A7R3_R5_5A_VA, A7R3_R5_5A_LEN);
    return bytes_eq(live, A7R3_R5_5A_ORIG, A7R3_R5_5A_LEN) ? 0 : -5;
}
#endif

static void dump_telemetry(const char *tag)
{
    const unsigned char *cmd_tbl = (const unsigned char *)(uintptr_t)A7R3_SUPPORTS_CMD_TBL;
    const unsigned char *r5_5a   = (const unsigned char *)(uintptr_t)A7R3_R5_5A_VA;
    const unsigned char *cap     = (const unsigned char *)(uintptr_t)A7R3_BODYCAP_CACHE_VA;
    const unsigned char *info    = *(const unsigned char *const *)(uintptr_t)A7R3_G_LENS_INFO_SLOT;

    printk("a7r3_laea5[%s]: cmd51=%u cmd5a=%u g_lens_info=%08x\n",
           tag, (unsigned)cmd_tbl[0x51], (unsigned)cmd_tbl[0x5a],
           (unsigned)(uintptr_t)info);
    if ((uintptr_t)info >= 0x63000000u && (uintptr_t)info < 0x68000000u) {
        printk("a7r3_laea5[%s]: +4e=%02x +9a=%02x +15b=%02x +15c=%02x +15d=%02x +1cc=%02x +1e8=%02x\n",
               tag,
               (unsigned)info[0x4e], (unsigned)info[0x9a],
               (unsigned)info[0x15b], (unsigned)info[0x15c], (unsigned)info[0x15d],
               (unsigned)info[0x1cc], (unsigned)info[0x1e8]);
    }
    printk("a7r3_laea5[%s]: r5_5a=%02x %02x %02x %02x %02x %02x %02x %02x\n",
           tag, r5_5a[0], r5_5a[1], r5_5a[2], r5_5a[3],
           r5_5a[4], r5_5a[5], r5_5a[6], r5_5a[7]);
    printk("a7r3_laea5[%s]: bodycap_r4=%02x %02x %02x %02x %02x %02x %02x %02x "
           "r5=%02x %02x %02x %02x %02x %02x %02x %02x\n",
           tag,
           cap[1], cap[2], cap[3], cap[4], cap[5], cap[6], cap[7], cap[8],
           cap[9], cap[10], cap[11], cap[12], cap[13], cap[14], cap[15], cap[16]);
}

int init_module(void)
{
    dump_telemetry("pre");
#if A7R3_LAEA5_SPOOF_BODYCAP
    {
        int ret = stop_machine(do_patch_r5, 0, 0);
        if (ret != 0) {
            printk("a7r3_laea5: r5_5a signature mismatch at %08x (err=%d)\n",
                   A7R3_R5_5A_VA, ret);
            return ret;
        }
        printk("a7r3_laea5: %s r5_5a -> 3f 03 (re-seat LA-EA5 to re-handshake)\n",
               g_did_patch ? "spoofed" : "already spoofed");
        dump_telemetry("post");
    }
#endif
    return 0;
}

void cleanup_module(void)
{
#if A7R3_LAEA5_SPOOF_BODYCAP
    if (g_did_patch) {
        int ret = stop_machine(do_restore_r5, 0, 0);
        printk("a7r3_laea5: restore r5_5a -> 7f 01 (ret=%d)\n", ret);
        return;
    }
#endif
    printk("a7r3_laea5: unloaded (read-only/no-op)\n");
}
