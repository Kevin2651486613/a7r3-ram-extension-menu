/* Card-side kernel module loader for the custom LUT (a7r3_fl4.ko), see a7r3_kmod.h.
 *
 * Uses the raw init_module / delete_module / syslog syscalls (ARM EABI numbers). The module image is read
 * from the card into RAM, so nothing is written to /tmp_bt or to flash. Runs in im.elf (root, full caps). */
#include "a7r3_kmod.h"
#include "a7r3_sys.h"
#include "a7r3_shutter_sfx.h"

#define KMOD_SD_PROBE_PATH  "A7R3EXT\\LUT_PRB.KO"
#define KMOD_SD_FL4_PATH    "A7R3EXT\\FL4.KO"
#define KMOD_PROBE_NAME     "a7r3_lut_probe"
#define KMOD_FL4_NAME       "a7r3_fl4"
#define KMOD_PROBE_MARK     "a7r3_lut_probe: syms "
#define KMOD_PROBE_VERIFIED "verified "   /* "verified X/Y sites": X must equal Y, Y >= KMOD_PROBE_MIN_SITES */
#define KMOD_PROBE_MIN_SITES 6u
#define KMOD_PROBE_BAD_1    "MISMATCH"
#define KMOD_PROBE_BAD_2    "unreadable"

#define KMOD_IMG_CAP        65536u
#define KMOD_LOG_CAP        65536u
#define KMOD_PROC_CAP       8192u

#define SYS_SYSLOG          103L   /* ARM EABI */
#define SYS_INIT_MODULE     128L
#define SYS_DELETE_MODULE   129L
#define SYSLOG_READ_ALL     3L

static uint8_t g_kmod_img[KMOD_IMG_CAP] __attribute__((aligned(8)));
static char g_kmod_log[KMOD_LOG_CAP];
static char g_kmod_proc[KMOD_PROC_CAP];

static unsigned kmod_str_len(const char *s)
{
    unsigned n = 0u;
    while (s[n])
        n++;
    return n;
}

/* Index of the first occurrence of needle in hay[from..hay_len), or -1. */
static int kmod_find_from(const char *hay, unsigned hay_len, const char *needle, unsigned from)
{
    unsigned nl = kmod_str_len(needle);
    unsigned i;

    if (nl == 0u || hay_len < nl)
        return -1;
    for (i = from; i + nl <= hay_len; i++) {
        unsigned j = 0u;
        while (j < nl && hay[i + j] == needle[j])
            j++;
        if (j == nl)
            return (int)i;
    }
    return -1;
}

/* Index of the last occurrence of needle in hay, or -1. */
static int kmod_rfind(const char *hay, unsigned hay_len, const char *needle)
{
    int last = -1;
    int at = kmod_find_from(hay, hay_len, needle, 0u);

    while (at >= 0) {
        last = at;
        at = kmod_find_from(hay, hay_len, needle, (unsigned)at + 1u);
    }
    return last;
}

/* True when /proc/modules has a line that starts with "<name> ". */
static int kmod_proc_has(const char *name)
{
    unsigned n = 0u;
    unsigned nl = kmod_str_len(name);
    int fd;
    unsigned i;

    fd = a7r3_open("/proc/modules", A7R3_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    while (n < KMOD_PROC_CAP) {
        long r = a7r3_read(fd, g_kmod_proc + n, (size_t)(KMOD_PROC_CAP - n));
        if (r <= 0)
            break;
        n += (unsigned)r;
    }
    a7r3_close(fd);

    for (i = 0u; i + nl + 1u <= n; i++) {
        unsigned j = 0u;
        if (i != 0u && g_kmod_proc[i - 1u] != '\n')
            continue;
        while (j < nl && g_kmod_proc[i + j] == name[j])
            j++;
        if (j == nl && g_kmod_proc[i + nl] == ' ')
            return 1;
    }
    return 0;
}

/* ARM32 little-endian ET_REL image, the only kind a7r3_fl4.ko and the probe are. */
static int kmod_elf_ok(const uint8_t *img, unsigned n)
{
    if (n < 52u)
        return 0;
    if (img[0] != 0x7fu || img[1] != 'E' || img[2] != 'L' || img[3] != 'F')
        return 0;
    if (img[4] != 1u || img[5] != 1u)      /* ELFCLASS32, ELFDATA2LSB */
        return 0;
    if (img[16] != 1u || img[17] != 0u)    /* e_type = ET_REL */
        return 0;
    if (img[18] != 40u || img[19] != 0u)   /* e_machine = EM_ARM */
        return 0;
    return 1;
}

static long kmod_init(const uint8_t *img, unsigned n)
{
    return a7r3_sys4(SYS_INIT_MODULE, (long)(uintptr_t)img, (long)n,
                     (long)(uintptr_t)"", 0, 0, 0);
}

static long kmod_delete(const char *name)
{
    return a7r3_sys4(SYS_DELETE_MODULE, (long)(uintptr_t)name, 0, 0, 0, 0, 0);
}

/* Read the whole kernel ring buffer; returns the byte count. */
static unsigned kmod_read_log(void)
{
    long r = a7r3_sys4(SYS_SYSLOG, SYSLOG_READ_ALL, (long)(uintptr_t)g_kmod_log,
                       (long)KMOD_LOG_CAP, 0, 0, 0);
    if (r <= 0)
        return 0u;
    if ((unsigned long)r >= KMOD_LOG_CAP)
        return KMOD_LOG_CAP - 1u;
    return (unsigned)r;
}

/* Parse the decimal number at t[*pos], advancing *pos. Returns 0 when there are no digits. */
static int kmod_parse_uint(const char *t, unsigned tn, unsigned *pos, unsigned *out)
{
    unsigned v = 0u;
    unsigned digits = 0u;

    while (*pos < tn && t[*pos] >= '0' && t[*pos] <= '9') {
        v = v * 10u + (unsigned)(t[*pos] - '0');
        (*pos)++;
        digits++;
    }
    *out = v;
    return digits != 0u;
}

/* Gate on the latest probe run only: the text from its "syms" line onward must contain
 * "verified X/Y sites" with X == Y and Y >= KMOD_PROBE_MIN_SITES, and no bad line. */
static int kmod_probe_gate_ok(const char *log, unsigned n)
{
    int start = kmod_rfind(log, n, KMOD_PROBE_MARK);
    const char *tail;
    unsigned tn;
    int at;
    unsigned pos, ok_sites, total_sites;

    if (start < 0)
        return 0;
    tail = log + start;
    tn = n - (unsigned)start;
    if (kmod_find_from(tail, tn, KMOD_PROBE_BAD_1, 0u) >= 0)
        return 0;
    if (kmod_find_from(tail, tn, KMOD_PROBE_BAD_2, 0u) >= 0)
        return 0;
    at = kmod_find_from(tail, tn, KMOD_PROBE_VERIFIED, 0u);
    if (at < 0)
        return 0;
    pos = (unsigned)at + kmod_str_len(KMOD_PROBE_VERIFIED);
    if (!kmod_parse_uint(tail, tn, &pos, &ok_sites))
        return 0;
    if (pos >= tn || tail[pos] != '/')
        return 0;
    pos++;
    if (!kmod_parse_uint(tail, tn, &pos, &total_sites))
        return 0;
    return ok_sites == total_sites && total_sites >= KMOD_PROBE_MIN_SITES;
}

int a7r3_kmod_ensure_fl4(void)
{
    int n;
    long rc;
    unsigned ln;

    if (kmod_proc_has(KMOD_FL4_NAME)) {
        a7r3_log_str("SDK_KMOD=ALREADY\n");
        return 1;
    }

    n = a7r3_shutter_sfx_read_sd_file(KMOD_SD_PROBE_PATH, g_kmod_img, KMOD_IMG_CAP);
    if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
        a7r3_log_str("SDK_KMOD=NO_PROBE\n");
        return 0;
    }

    if (kmod_proc_has(KMOD_PROBE_NAME))
        (void)kmod_delete(KMOD_PROBE_NAME);
    rc = kmod_init(g_kmod_img, (unsigned)n);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_PROBE_RC=", (unsigned long)(-rc));
        return 0;
    }
    ln = kmod_read_log();
    (void)kmod_delete(KMOD_PROBE_NAME);
    if (!kmod_probe_gate_ok(g_kmod_log, ln)) {
        a7r3_log_str("SDK_KMOD=PROBE_FAIL\n");
        return 0;
    }
    a7r3_log_str("SDK_KMOD=PROBE_OK\n");

    n = a7r3_shutter_sfx_read_sd_file(KMOD_SD_FL4_PATH, g_kmod_img, KMOD_IMG_CAP);
    if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
        a7r3_log_str("SDK_KMOD=NO_FL4\n");
        return 0;
    }
    rc = kmod_init(g_kmod_img, (unsigned)n);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_FL4_RC=", (unsigned long)(-rc));
        return 0;
    }
    if (!kmod_proc_has(KMOD_FL4_NAME)) {
        a7r3_log_str("SDK_KMOD=FL4_MISSING\n");
        return 0;
    }
    a7r3_log_str("SDK_KMOD=FL4_OK\n");
    return 1;
}

#define KMOD_SD_DMA_PATH    "A7R3EXT\\A7R3_DMA.KO"
#define KMOD_DMA_NAME       "a7r3_dma"
#define KMOD_DMA_DEV_PATH   "/tmp_bt/a7r3_dma"
#define SYS_MKNOD           14L    /* ARM EABI */
#define KMOD_S_IFCHR        0020000L

static int kmod_find_misc_minor(const char *dev_name)
{
    unsigned n = 0u;
    unsigned nl = kmod_str_len(dev_name);
    int fd;
    unsigned i = 0u;

    fd = a7r3_open("/proc/misc", A7R3_O_RDONLY, 0);
    if (fd < 0)
        return -1;
    while (n < KMOD_PROC_CAP) {
        long r = a7r3_read(fd, g_kmod_proc + n, (size_t)(KMOD_PROC_CAP - n));
        if (r <= 0)
            break;
        n += (unsigned)r;
    }
    a7r3_close(fd);

    while (i < n) {
        unsigned line_end = i;
        unsigned p;
        unsigned minor = 0u;
        int got_digits = 0;

        while (line_end < n && g_kmod_proc[line_end] != '\n')
            line_end++;

        p = i;
        while (p < line_end && (g_kmod_proc[p] == ' ' || g_kmod_proc[p] == '\t'))
            p++;
        while (p < line_end && g_kmod_proc[p] >= '0' && g_kmod_proc[p] <= '9') {
            minor = minor * 10u + (unsigned)(g_kmod_proc[p] - '0');
            p++;
            got_digits = 1;
        }
        while (p < line_end && (g_kmod_proc[p] == ' ' || g_kmod_proc[p] == '\t'))
            p++;
        if (got_digits && (line_end - p) == nl) {
            unsigned j = 0u;
            while (j < nl && g_kmod_proc[p + j] == dev_name[j])
                j++;
            if (j == nl)
                return (int)minor;
        }
        i = line_end + 1u;
    }
    return -1;
}

static int kmod_ensure_chr_node(const char *path, int major, int minor)
{
    long dev;
    long rc;

    if (a7r3_file_exists(path))
        return 1;
    if (major <= 0 || minor < 0)
        return 0;
    dev = (long)((((unsigned)major & 0xfffu) << 8) | ((unsigned)minor & 0xffu));
    rc = a7r3_sys4(SYS_MKNOD, (long)(uintptr_t)path, KMOD_S_IFCHR | 0666L, dev, 0, 0, 0);
    if (rc == 0 || rc == -17) /* EEXIST */
        return 1;
    a7r3_log_hex("SDK_KMOD_DMA_MKNOD_RC=", (unsigned long)(-rc));
    return 0;
}

int a7r3_kmod_ensure_dma(void)
{
    int n;
    int minor;
    long rc;

    if (!kmod_proc_has(KMOD_DMA_NAME)) {
        n = a7r3_shutter_sfx_read_sd_file(KMOD_SD_DMA_PATH, g_kmod_img, KMOD_IMG_CAP);
        if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
            a7r3_log_str("SDK_KMOD_DMA=NO_KO\n");
            return 0;
        }
        rc = kmod_init(g_kmod_img, (unsigned)n);
        if (rc != 0) {
            a7r3_log_hex("SDK_KMOD_DMA_RC=", (unsigned long)(-rc));
            return 0;
        }
        if (!kmod_proc_has(KMOD_DMA_NAME)) {
            a7r3_log_str("SDK_KMOD_DMA=MISSING\n");
            return 0;
        }
        a7r3_log_str("SDK_KMOD_DMA=LOADED\n");
    }

    minor = kmod_find_misc_minor(KMOD_DMA_NAME);
    if (minor < 0) {
        a7r3_log_str("SDK_KMOD_DMA=NO_MINOR\n");
        return 0;
    }
    if (!kmod_ensure_chr_node(KMOD_DMA_DEV_PATH, 10, minor))
        return 0;
    a7r3_log_hex("SDK_KMOD_DMA_MINOR=", (unsigned long)minor);
    return 1;
}

#define KMOD_SD_LAEA5_PATH  "A7R3EXT\\LAEA5_AF.KO"
#define KMOD_LAEA5_NAME     "a7r3_laea5_af"

int a7r3_kmod_laea5_loaded(void)
{
    return kmod_proc_has(KMOD_LAEA5_NAME);
}

int a7r3_kmod_ensure_laea5(void)
{
    int n;
    long rc;

    if (kmod_proc_has(KMOD_LAEA5_NAME)) {
        a7r3_log_str("SDK_KMOD_LAEA5=ALREADY\n");
        return 1;
    }
    n = a7r3_shutter_sfx_read_sd_file(KMOD_SD_LAEA5_PATH, g_kmod_img, KMOD_IMG_CAP);
    if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
        a7r3_log_str("SDK_KMOD_LAEA5=NO_KO\n");
        return 0;
    }
    rc = kmod_init(g_kmod_img, (unsigned)n);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_LAEA5_RC=", (unsigned long)(-rc));
        return 0;
    }
    if (!kmod_proc_has(KMOD_LAEA5_NAME)) {
        a7r3_log_str("SDK_KMOD_LAEA5=MISSING\n");
        return 0;
    }
    a7r3_log_str("SDK_KMOD_LAEA5=LOADED\n");
    return 1;
}

int a7r3_kmod_unload_laea5(void)
{
    long rc;

    if (!kmod_proc_has(KMOD_LAEA5_NAME))
        return 1;
    rc = kmod_delete(KMOD_LAEA5_NAME);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_LAEA5_RM_RC=", (unsigned long)(-rc));
        return 0;
    }
    a7r3_log_str("SDK_KMOD_LAEA5=UNLOADED\n");
    return 1;
}

#define KMOD_SD_AED_BOOST_PATH   "A7R3EXT\\AED_BST.KO"
#define KMOD_RAM_AED_BOOST_PATH  "/tmp_bt/a7r3_aed_boost.ko"
#define KMOD_AED_BOOST_NAME      "a7r3_aed_boost"

static int kmod_read_local_file(const char *path, uint8_t *buf, unsigned cap)
{
    unsigned n = 0u;
    int fd = a7r3_open(path, A7R3_O_RDONLY, 0);
    if (fd < 0)
        return -1;
    while (n < cap) {
        long r = a7r3_read(fd, buf + n, (size_t)(cap - n));
        if (r < 0) {
            a7r3_close(fd);
            return -1;
        }
        if (r == 0)
            break;
        n += (unsigned)r;
    }
    a7r3_close(fd);
    return (int)n;
}

int a7r3_kmod_aed_boost_loaded(void)
{
    return kmod_proc_has(KMOD_AED_BOOST_NAME);
}

int a7r3_kmod_ensure_aed_boost(void)
{
    int n;
    long rc;

    if (kmod_proc_has(KMOD_AED_BOOST_NAME)) {
        a7r3_log_str("SDK_KMOD_AED_BOOST=ALREADY\n");
        return 1;
    }
    n = a7r3_shutter_sfx_read_sd_file(KMOD_SD_AED_BOOST_PATH, g_kmod_img, KMOD_IMG_CAP);
    if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
        n = kmod_read_local_file(KMOD_RAM_AED_BOOST_PATH, g_kmod_img, KMOD_IMG_CAP);
    }
    if (n <= 0 || !kmod_elf_ok(g_kmod_img, (unsigned)n)) {
        a7r3_log_str("SDK_KMOD_AED_BOOST=NO_KO\n");
        return 0;
    }
    rc = kmod_init(g_kmod_img, (unsigned)n);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_AED_BOOST_RC=", (unsigned long)(-rc));
        return 0;
    }
    if (!kmod_proc_has(KMOD_AED_BOOST_NAME)) {
        a7r3_log_str("SDK_KMOD_AED_BOOST=MISSING\n");
        return 0;
    }
    a7r3_log_str("SDK_KMOD_AED_BOOST=LOADED\n");
    return 1;
}

int a7r3_kmod_unload_aed_boost(void)
{
    long rc;

    if (!kmod_proc_has(KMOD_AED_BOOST_NAME))
        return 1;
    rc = kmod_delete(KMOD_AED_BOOST_NAME);
    if (rc != 0) {
        a7r3_log_hex("SDK_KMOD_AED_BOOST_RM_RC=", (unsigned long)(-rc));
        return 0;
    }
    a7r3_log_str("SDK_KMOD_AED_BOOST=UNLOADED\n");
    return 1;
}
