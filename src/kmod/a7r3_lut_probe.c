/* Stage 1: Read-only kernel & av-cam.bin verification probe for A7R3 v3.10. */
#include <stdint.h>
#include "a7r3_bulb14_data.h"
#include "a7r3_aspect43_data.h"
#include "a7r3_raw_ov_data.h"

#define PROBE_BASE_SITES 10u
#define PROBE_SITES      (PROBE_BASE_SITES + A7R3_RAW_OV_ANCHOR_COUNT + 1u)

extern unsigned long kallsyms_lookup_name(const char *name);
extern int printk(const char *fmt, ...);

static int probe_read_bytes(long (*pkr)(void *, const void *, unsigned long),
                            uint32_t addr, uint8_t *out, unsigned long len)
{
    if (pkr)
        return (int)pkr(out, (const void *)(uintptr_t)addr, len);
    return -1;
}

static int check_bulb14_site(long (*pkr)(void *, const void *, unsigned long))
{
    uint8_t buf[A7R3_BULB14_LEN];
    int rc = probe_read_bytes(pkr, A7R3_BULB14_VA, buf, A7R3_BULB14_LEN);
    unsigned int i;

    if (rc != 0) {
        printk("a7r3_lut_probe: BULB14 @%08x unreadable rc=%d\n", A7R3_BULB14_VA, rc);
        return 0;
    }
    if (a7r3_bulb14_bytes_eq(buf, A7R3_BULB14_ORIG, A7R3_BULB14_LEN)) {
        printk("a7r3_lut_probe: BULB14 @%08x MATCH_ORIG (96B)\n", A7R3_BULB14_VA);
        return 1;
    }
    if (a7r3_bulb14_bytes_eq(buf, A7R3_BULB14_PATCH, A7R3_BULB14_LEN)) {
        printk("a7r3_lut_probe: BULB14 @%08x MATCH_PATCHED (96B)\n", A7R3_BULB14_VA);
        return 1;
    }
    for (i = 0u; i < A7R3_BULB14_LEN; i++) {
        if (buf[i] != A7R3_BULB14_ORIG[i]) {
            printk("a7r3_lut_probe: BULB14 @%08x MISMATCH byte[%u]=%02x expect=%02x\n",
                   A7R3_BULB14_VA, i, buf[i], A7R3_BULB14_ORIG[i]);
            break;
        }
    }
    return 0;
}

static int check_site(long (*pkr)(void *, const void *, unsigned long),
                      const char *name, uint32_t addr,
                      const uint8_t *expect, unsigned long len)
{
    uint8_t buf[16];
    int rc;
    unsigned long i;

    if (len > sizeof(buf))
        return -1;
    rc = probe_read_bytes(pkr, addr, buf, len);
    if (rc != 0) {
        printk("a7r3_lut_probe: %s @%08x unreadable rc=%d\n", name, addr, rc);
        return 0;
    }
    for (i = 0; i < len; i++) {
        if (buf[i] != expect[i]) {
            printk("a7r3_lut_probe: %s @%08x MISMATCH byte[%lu]=%02x expect=%02x\n",
                   name, addr, i, buf[i], expect[i]);
            return 0;
        }
    }
    printk("a7r3_lut_probe: %s @%08x MATCH (%luB)\n", name, addr, len);
    return 1;
}

static int check_sa_aspect_site(long (*pkr)(void *, const void *, unsigned long))
{
    uint8_t buf[A7R3_SA_ASPECT_LEN];
    int rc = probe_read_bytes(pkr, A7R3_SA_ASPECT_VA, buf, A7R3_SA_ASPECT_LEN);

    if (rc != 0) {
        printk("a7r3_lut_probe: SA_ASPECT @%08x unreadable rc=%d\n", A7R3_SA_ASPECT_VA, rc);
        return 0;
    }
    if (a7r3_aspect43_bytes_eq(buf, A7R3_SA_ASPECT_ORIG, A7R3_SA_ASPECT_LEN)) {
        printk("a7r3_lut_probe: SA_ASPECT @%08x MATCH_ORIG (8B)\n", A7R3_SA_ASPECT_VA);
        return 1;
    }
    if (a7r3_aspect43_bytes_eq(buf, A7R3_SA_ASPECT_PATCH, A7R3_SA_ASPECT_LEN)) {
        printk("a7r3_lut_probe: SA_ASPECT @%08x MATCH_PATCHED (8B)\n", A7R3_SA_ASPECT_VA);
        return 1;
    }
    printk("a7r3_lut_probe: SA_ASPECT @%08x MISMATCH %02x%02x%02x%02x %02x%02x%02x%02x\n",
           A7R3_SA_ASPECT_VA, buf[0], buf[1], buf[2], buf[3], buf[4], buf[5], buf[6], buf[7]);
    return 0;
}

static int check_basecrop43_site(long (*pkr)(void *, const void *, unsigned long))
{
    uint32_t words[6];
    int rc = probe_read_bytes(pkr, A7R3_BASECROP_43_VA, (uint8_t *)words, sizeof(words));

    if (rc != 0) {
        printk("a7r3_lut_probe: BASECROP_43 @%08x unreadable rc=%d\n", A7R3_BASECROP_43_VA, rc);
        return 0;
    }
    if (words[0] == A7R3_BASECROP_43_IDS[0] &&
        words[2] == A7R3_BASECROP_43_IDS[1] &&
        words[4] == A7R3_BASECROP_43_IDS[2]) {
        printk("a7r3_lut_probe: BASECROP_43 @%08x MATCH_IDS dims=%08x,%08x,%08x\n",
               A7R3_BASECROP_43_VA, words[1], words[3], words[5]);
        return 1;
    }
    printk("a7r3_lut_probe: BASECROP_43 @%08x MISMATCH ids=%08x,%08x,%08x\n",
           A7R3_BASECROP_43_VA, words[0], words[2], words[4]);
    return 0;
}

static int check_backup_read_site(long (*pkr)(void *, const void *, unsigned long))
{
    uint8_t buf[A7R3_BACKUP_READ_LEN];
    int rc = probe_read_bytes(pkr, A7R3_BACKUP_READ_VA, buf, A7R3_BACKUP_READ_LEN);

    if (rc != 0) {
        printk("a7r3_lut_probe: BACKUP_READ @%08x unreadable rc=%d\n", A7R3_BACKUP_READ_VA, rc);
        return 0;
    }
    if (a7r3_aspect43_bytes_eq(buf, A7R3_BACKUP_READ_ORIG, A7R3_BACKUP_READ_LEN)) {
        printk("a7r3_lut_probe: BACKUP_READ @%08x MATCH_ORIG (20B)\n", A7R3_BACKUP_READ_VA);
        return 1;
    }
    if (a7r3_aspect43_bytes_eq(buf + 12u, A7R3_BACKUP_READ_ORIG + 12u, A7R3_BACKUP_READ_LEN - 12u)) {
        printk("a7r3_lut_probe: BACKUP_READ @%08x MATCH_HOOKED (tail 8B)\n", A7R3_BACKUP_READ_VA);
        return 1;
    }
    printk("a7r3_lut_probe: BACKUP_READ @%08x MISMATCH head=%02x%02x%02x%02x\n",
           A7R3_BACKUP_READ_VA, buf[0], buf[1], buf[2], buf[3]);
    return 0;
}

/* Firmware anchors, then the five live bytes: readable is enough, bypassed values are fine. */
static int check_raw_ov_sites(long (*pkr)(void *, const void *, unsigned long))
{
    uint8_t v[A7R3_RAW_OV_COUNT];
    unsigned int i;
    int matches = 0;

    for (i = 0; i < A7R3_RAW_OV_ANCHOR_COUNT; i++) {
        const A7r3RawOvAnchor *a = &A7R3_RAW_OV_ANCHORS[i];
        matches += check_site(pkr, a->name, a->va, a->bytes, a->len);
    }
    for (i = 0; i < A7R3_RAW_OV_COUNT; i++) {
        if (probe_read_bytes(pkr, A7R3_RAW_OV_BYTES[i].va, &v[i], 1u) != 0) {
            printk("a7r3_lut_probe: RAWOV_LIVE @%08x unreadable\n", A7R3_RAW_OV_BYTES[i].va);
            return matches;
        }
    }
    printk("a7r3_lut_probe: RAWOV_LIVE pga=%02x lim28=%02x shd=%02x lga=%02x mxcm=%02x\n",
           v[0], v[1], v[2], v[3], v[4]);
    return matches + 1;
}

int init_module(void)
{
    long (*pkr)(void *, const void *, unsigned long);
    unsigned long k_sct, k_vm, k_vf, k_cap, k_cfu, k_sm, k_cpu;
    uint8_t oril[8];
    int matches = 0;

    static const uint8_t oril_expect[4]  = { 'O', 'R', 'I', 'L' };
    static const uint8_t coord_orig[12]  = {
        0x4a, 0xf5, 0x51, 0xfd, 0x28, 0x46, 0x21, 0x46, 0xbd, 0xe8, 0x70, 0x40
    };
    static const uint8_t grid_orig[12]   = {
        0x38, 0xb5, 0x0c, 0x46, 0x05, 0x46, 0x50, 0xb1, 0x01, 0xf1, 0x99, 0x01
    };
    static const uint8_t pgamma_orig[14] = {
        0x21, 0x46, 0x4f, 0xf4, 0xc0, 0x72, 0xc7, 0xf8, 0x20, 0x04, 0x07, 0xf5, 0x1e, 0x70
    };
    static const uint8_t gsite_orig[4]   = { 0x1d, 0xf6, 0xf8, 0xb9 };
    static const uint8_t gcave_orig[12]  = { 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0 };

    k_sct = kallsyms_lookup_name("sys_call_table");
    k_vm  = kallsyms_lookup_name("vmalloc");
    k_vf  = kallsyms_lookup_name("vfree");
    k_cap = kallsyms_lookup_name("capable");
    k_cfu = kallsyms_lookup_name("__copy_from_user");
    k_sm  = kallsyms_lookup_name("stop_machine");
    k_cpu = kallsyms_lookup_name("on_each_cpu");
    pkr   = (long (*)(void *, const void *, unsigned long))kallsyms_lookup_name("probe_kernel_read");

    printk("a7r3_lut_probe: syms sct=%08lx vm=%08lx vf=%08lx cap=%08lx cfu=%08lx sm=%08lx cpu=%08lx pkr=%08lx\n",
           k_sct, k_vm, k_vf, k_cap, k_cfu, k_sm, k_cpu, (unsigned long)(uintptr_t)pkr);

    if (pkr && pkr(oril, (const void *)(uintptr_t)0x635c6000u, 8u) == 0) {
        printk("a7r3_lut_probe: av-cam @635c6000 head=%02x%02x%02x%02x %02x%02x%02x%02x\n",
               oril[0], oril[1], oril[2], oril[3], oril[4], oril[5], oril[6], oril[7]);
        (void)oril_expect;
    } else {
        printk("a7r3_lut_probe: av-cam @635c6000 unreadable via probe_kernel_read\n");
    }

    matches += check_site(pkr, "ORIL",       0x635c6004u, oril_expect, sizeof(oril_expect));
    matches += check_site(pkr, "COORD_VA",   0x63d7dd12u, coord_orig,  sizeof(coord_orig));
    matches += check_site(pkr, "GRID_VA",    0x63d80826u, grid_orig,   sizeof(grid_orig));
    matches += check_site(pkr, "PGAMMA_VA",  0x63da8dccu, pgamma_orig, sizeof(pgamma_orig));
    matches += check_site(pkr, "GAMMA_SITE", 0x63db22d8u, gsite_orig,  sizeof(gsite_orig));
    matches += check_site(pkr, "GAMMA_CAVE", 0x63db7984u, gcave_orig,  sizeof(gcave_orig));
    matches += check_bulb14_site(pkr);
    matches += check_sa_aspect_site(pkr);
    matches += check_basecrop43_site(pkr);
    matches += check_backup_read_site(pkr);
    matches += check_raw_ov_sites(pkr);
    printk("a7r3_lut_probe: verified %d/%u sites\n", matches, PROBE_SITES);
    return 0;
}

void cleanup_module(void)
{
    printk("a7r3_lut_probe: unloaded\n");
}
