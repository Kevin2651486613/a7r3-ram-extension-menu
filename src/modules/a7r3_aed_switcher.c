#include "a7r3_aed_switcher.h"
#include "a7r3_fb.h"
#include "a7r3_sys.h"

#include <stdint.h>

#define AED_TARGET_PATH      "/usr/sabin/sa_aed.bin"
#define AED_TMPFS_DIR        "/tmp_bt"
#define AED_STAGE_PATH       "/tmp_bt/sa_aed_active.bin"
#define AED_STAGE_NEXT_PATH  "/tmp_bt/sa_aed_next.bin"
#define AED_MODELS_SUBDIR    "A7R3EXT\\MODELS"
#define AED_EXPECTED_SIZE    1080708u
#define AED_CHUNK_SIZE       16384u
#define AED_SYS_RENAME       38

/* Verified A7R3 v3.10 libInfraFsys.so offsets (shared with a7r3_lut.c / a7r3_ftp_sync.c) */
#define AED_FSYS_GET_DRV     0x00016af1UL
#define AED_FSYS_GET_MUTEX   0x00016a11UL
#define AED_FSYS_UNLOCK_DEV  0x00024f09UL
#define AED_FSYS_SET_CTX     0x0002501dUL
#define AED_FSYS_MOUNT_DRVS  0x00017d71UL
#define AED_FSYS_PF_FSFIRST  0x0002033dUL
#define AED_FSYS_PF_FSNEXT   0x00020531UL
#define AED_FSYS_PF2_FOPEN   0x0002cb85UL
#define AED_FSYS_PF2_FREAD   0x0002cc31UL
#define AED_FSYS_PF2_FCLOSE  0x0002c9f9UL

/* Verified A7R3 v3.10 libInfraMediaCommon.so TNTFS offsets (for exFAT SDXC) */
#define AED_MC_TNTFS_OPENDIR  0x0001a2b1UL
#define AED_MC_TNTFS_CLOSEDIR 0x0001a3b5UL
#define AED_MC_TNTFS_READDIR  0x0001a471UL
#define AED_MC_TNTFS_FOPEN    0x0001aa89UL
#define AED_MC_TNTFS_FCLOSE   0x0001abb1UL
#define AED_MC_TNTFS_FREAD    0x0001ac6dUL

typedef int      (*aed_get_drv_fn)(const char *path, void **out_drv);
typedef int      (*aed_get_mutex_fn)(void *dev_name);
typedef int      (*aed_unlock_dev_fn)(int mutex_id);
typedef void     (*aed_set_ctx_fn)(void *ctx);
typedef unsigned (*aed_mount_drvs_fn)(void);
typedef int      (*aed_pf_fsfirst_fn)(void *drv, const char *pat, unsigned attr, void *info);
typedef int      (*aed_pf_fsnext_fn)(void *drv, void *info);
typedef void    *(*aed_pf2_fopen_fn)(const char *path, const char *mode);
typedef uint32_t (*aed_pf2_fread_fn)(void *buf, uint32_t sz, uint32_t cnt, void *fp);
typedef int      (*aed_pf2_fclose_fn)(void *fp);
typedef void    *(*aed_tntfs_opendir_fn)(const char *path);
typedef void    *(*aed_tntfs_readdir_fn)(void *dir);
typedef int      (*aed_tntfs_closedir_fn)(void *dir);
typedef void    *(*aed_tntfs_fopen_fn)(const char *path, const char *mode);
typedef int      (*aed_tntfs_fread_fn)(void *fp, void *buf, int len);
typedef int      (*aed_tntfs_fclose_fn)(void *fp);

struct aed_model_entry {
    char label[28];
    char name[48];
};

static int g_aed_slot = 0;
static int g_aed_count = 0;
static int g_aed_fsys_ready = 0;
static char g_aed_active_name[48];
static struct aed_model_entry g_aed_models[A7R3_AED_MAX_MODELS];

static aed_get_drv_fn        g_get_drv;
static aed_get_mutex_fn      g_get_mutex;
static aed_unlock_dev_fn     g_unlock_dev;
static aed_set_ctx_fn        g_set_ctx;
static aed_mount_drvs_fn     g_mount_drvs;
static aed_pf_fsfirst_fn     g_pf_fsfirst;
static aed_pf_fsnext_fn      g_pf_fsnext;
static aed_pf2_fopen_fn      g_pf2_open;
static aed_pf2_fread_fn      g_pf2_read;
static aed_pf2_fclose_fn     g_pf2_close;
static aed_tntfs_opendir_fn  g_tntfs_opendir;
static aed_tntfs_readdir_fn  g_tntfs_readdir;
static aed_tntfs_closedir_fn g_tntfs_closedir;
static aed_tntfs_fopen_fn    g_tntfs_open;
static aed_tntfs_fread_fn    g_tntfs_read;
static aed_tntfs_fclose_fn   g_tntfs_close;

static uint8_t g_aed_buf[AED_CHUNK_SIZE];
static uint8_t g_aed_find_info[128] __attribute__((aligned(16)));

static unsigned char aed_lower(unsigned char c)
{
    return (c >= 'A' && c <= 'Z') ? (unsigned char)(c + ('a' - 'A')) : c;
}

static unsigned aed_strlen(const char *s)
{
    unsigned n = 0u;
    if (!s)
        return 0u;
    while (s[n] != '\0')
        n++;
    return n;
}

static void aed_strcpy_cap(char *dst, const char *src, unsigned cap)
{
    unsigned i = 0u;
    if (cap == 0u)
        return;
    if (src) {
        while (src[i] != '\0' && i + 1u < cap) {
            dst[i] = src[i];
            i++;
        }
    }
    dst[i] = '\0';
}

static int aed_streq_nocase(const char *a, const char *b)
{
    unsigned i = 0u;
    while (a[i] != '\0' && b[i] != '\0') {
        if (aed_lower((unsigned char)a[i]) != aed_lower((unsigned char)b[i]))
            return 0;
        i++;
    }
    return a[i] == b[i];
}

static int aed_is_bin_name(const char *name)
{
    unsigned n = aed_strlen(name);
    if (n < 5u || name[0] == '.')
        return 0;
    return name[n - 4u] == '.' &&
           aed_lower((unsigned char)name[n - 3u]) == 'b' &&
           aed_lower((unsigned char)name[n - 2u]) == 'i' &&
           aed_lower((unsigned char)name[n - 1u]) == 'n';
}

static void aed_make_label(char *out, unsigned cap, const char *fname)
{
    unsigned n = aed_strlen(fname);
    unsigned take = (n > 4u && aed_is_bin_name(fname)) ? (n - 4u) : n;
    unsigned i = 0u;
    if (cap == 0u)
        return;
    if (take >= cap)
        take = cap - 1u;
    for (i = 0u; i < take; i++)
        out[i] = fname[i];
    out[i] = '\0';
}

static void aed_memzero(uint8_t *p, unsigned n)
{
    unsigned i;
    for (i = 0u; i < n; i++)
        p[i] = 0u;
}

static uint32_t aed_rd_le32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void aed_add_model(const char *fname)
{
    int i;
    if (!fname || !aed_is_bin_name(fname))
        return;
    if (aed_strlen(fname) >= (unsigned)sizeof(g_aed_models[0].name))
        return;
    if (g_aed_count >= A7R3_AED_MAX_MODELS)
        return;
    for (i = 0; i < g_aed_count; i++) {
        if (aed_streq_nocase(g_aed_models[i].name, fname))
            return;
    }
    aed_strcpy_cap(g_aed_models[g_aed_count].name, fname, (unsigned)sizeof(g_aed_models[0].name));
    aed_make_label(g_aed_models[g_aed_count].label, (unsigned)sizeof(g_aed_models[0].label), fname);
    g_aed_count++;
}

static void aed_resolve_fsys(void)
{
    unsigned long fsys_base, mc_base;
    if (g_aed_fsys_ready)
        return;
    a7r3_maps_reload();
    fsys_base = a7r3_mod_base("/libInfraFsys.so");
    if (fsys_base) {
        g_get_drv    = (aed_get_drv_fn)   (fsys_base + AED_FSYS_GET_DRV);
        g_get_mutex  = (aed_get_mutex_fn) (fsys_base + AED_FSYS_GET_MUTEX);
        g_unlock_dev = (aed_unlock_dev_fn)(fsys_base + AED_FSYS_UNLOCK_DEV);
        g_set_ctx    = (aed_set_ctx_fn)   (fsys_base + AED_FSYS_SET_CTX);
        g_mount_drvs = (aed_mount_drvs_fn)(fsys_base + AED_FSYS_MOUNT_DRVS);
        g_pf_fsfirst = (aed_pf_fsfirst_fn)(fsys_base + AED_FSYS_PF_FSFIRST);
        g_pf_fsnext  = (aed_pf_fsnext_fn) (fsys_base + AED_FSYS_PF_FSNEXT);
        g_pf2_open   = (aed_pf2_fopen_fn) (fsys_base + AED_FSYS_PF2_FOPEN);
        g_pf2_read   = (aed_pf2_fread_fn) (fsys_base + AED_FSYS_PF2_FREAD);
        g_pf2_close  = (aed_pf2_fclose_fn)(fsys_base + AED_FSYS_PF2_FCLOSE);
    }
    mc_base = a7r3_mod_base("/libInfraMediaCommon.so");
    if (mc_base) {
        g_tntfs_opendir  = (aed_tntfs_opendir_fn) (mc_base + AED_MC_TNTFS_OPENDIR);
        g_tntfs_closedir = (aed_tntfs_closedir_fn)(mc_base + AED_MC_TNTFS_CLOSEDIR);
        g_tntfs_readdir  = (aed_tntfs_readdir_fn) (mc_base + AED_MC_TNTFS_READDIR);
        g_tntfs_open     = (aed_tntfs_fopen_fn)   (mc_base + AED_MC_TNTFS_FOPEN);
        g_tntfs_read     = (aed_tntfs_fread_fn)   (mc_base + AED_MC_TNTFS_FREAD);
        g_tntfs_close    = (aed_tntfs_fclose_fn)  (mc_base + AED_MC_TNTFS_FCLOSE);
    }
    if (fsys_base && g_pf2_open && g_pf2_read && g_pf2_close)
        g_aed_fsys_ready = 1;
}

static void aed_ensure_tmpfs(void)
{
    int fd;
    (void)a7r3_sys2(A7R3_SYS_MKDIR, (long)AED_TMPFS_DIR, 0755L);
    fd = a7r3_open(AED_TMPFS_DIR "/.aed_probe", A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
    if (fd >= 0) {
        a7r3_close(fd);
        a7r3_unlink(AED_TMPFS_DIR "/.aed_probe");
        return;
    }
    (void)a7r3_sys4(A7R3_SYS_MOUNT, (long)"none", (long)AED_TMPFS_DIR,
                    (long)"tmpfs", 0L, (long)"size=16384k", 0L);
}

static int aed_build_path(char *out, unsigned cap, char drive, const char *fname)
{
    unsigned i = 0u, j = 0u;
    const char *dir = AED_MODELS_SUBDIR;
    if (cap < 24u || !fname)
        return -1;
    out[i++] = drive;
    out[i++] = ':';
    out[i++] = '\\';
    while (dir[j] != '\0' && i + 2u < cap)
        out[i++] = dir[j++];
    out[i++] = '\\';
    j = 0u;
    while (fname[j] != '\0' && i + 1u < cap)
        out[i++] = fname[j++];
    out[i] = '\0';
    return (fname[j] == '\0') ? 0 : -1;
}

static void aed_scan_drive(char letter)
{
    char drv_root[4];
    void *drv = 0;
    const uint32_t *state_ptr;
    const char *dev_name;
    uint8_t fs_type = 0u;
    int mtx;

    drv_root[0] = letter; drv_root[1] = ':'; drv_root[2] = '\\'; drv_root[3] = '\0';
    if (g_get_drv(drv_root, &drv) != 0 || !drv)
        return;
    mtx = g_get_mutex((uint8_t *)drv + 0x954);
    state_ptr = *(const uint32_t *const *)((const uint8_t *)drv + 0x135c);
    if (!state_ptr || !a7r3_pm_readable(state_ptr, 4u) || ((*state_ptr) & 0x140u) != 0u) {
        g_unlock_dev(mtx);
        return;
    }
    dev_name = (const char *)drv + 0x954;
    if (!a7r3_pm_readable(dev_name, 8u) || !a7r3_bytes_eq(dev_name, "/dev/mmc", 8u)) {
        g_unlock_dev(mtx);
        return;
    }
    fs_type = *((const uint8_t *)drv + 0x920);

    if (fs_type != 0x10u && g_pf_fsfirst && g_pf_fsnext) {
        char pf = *((const char *)drv + 0x0a);
        char pat[40];
        int rc;
        if (pf < 'A' || pf > 'Z')
            pf = letter;
        if (aed_build_path(pat, (unsigned)sizeof(pat), pf, "*") == 0) {
            if (a7r3_pm_writable((uint8_t *)drv + 0x254, 1u))
                ((uint8_t *)drv)[0x254] = 0u;
            aed_memzero(g_aed_find_info, (unsigned)sizeof(g_aed_find_info));
            rc = g_pf_fsfirst(drv, pat, 0x80u, g_aed_find_info);
            while (rc == 0 && g_aed_count < A7R3_AED_MAX_MODELS) {
                const char *fname = *(const char *const *)g_aed_find_info;
                uint8_t fat_attr = g_aed_find_info[0x26];
                uint32_t fsz = aed_rd_le32(g_aed_find_info + 0x08);
                if (fname && a7r3_pm_readable(fname, 1u) && !(fat_attr & 0x10u) &&
                    aed_is_bin_name(fname) && fsz == AED_EXPECTED_SIZE) {
                    aed_add_model(fname);
                }
                rc = g_pf_fsnext(drv, g_aed_find_info);
            }
        }
    } else if (fs_type == 0x10u && g_tntfs_opendir && g_tntfs_readdir && g_tntfs_closedir) {
        char dpath[40];
        unsigned dlen = 0u, i = 0u;
        void *dir;
        dpath[dlen++] = letter; dpath[dlen++] = ':'; dpath[dlen++] = '\\';
        while (AED_MODELS_SUBDIR[i] && dlen + 2u < sizeof(dpath))
            dpath[dlen++] = AED_MODELS_SUBDIR[i++];
        dpath[dlen] = '\0';
        dir = g_tntfs_opendir(dpath);
        if (dir) {
            while (g_aed_count < A7R3_AED_MAX_MODELS) {
                const uint8_t *ent = (const uint8_t *)g_tntfs_readdir(dir);
                uint8_t d_type;
                const char *fname;
                if (!ent || !a7r3_pm_readable(ent, 0x14u))
                    break;
                d_type = ent[0x12];
                fname = (const char *)(ent + 0x13);
                if (d_type != 4u && aed_is_bin_name(fname))
                    aed_add_model(fname);
            }
            g_tntfs_closedir(dir);
        }
    }

    g_unlock_dev(mtx);
}

int a7r3_aed_switcher_scan(void)
{
    unsigned mask = 0u;
    unsigned d;
    int i;
    g_aed_count = 0;
    aed_resolve_fsys();
    if (!g_aed_fsys_ready || !g_get_drv || !g_get_mutex || !g_unlock_dev) {
        g_aed_slot = 0;
        return 0;
    }
    if (g_mount_drvs)
        mask = g_mount_drvs();
    for (d = 0u; d < 26u && g_aed_count < A7R3_AED_MAX_MODELS; d++) {
        char letter = (char)('A' + d);
        if (mask != 0u) {
            if (!(mask & (1u << d)))
                continue;
        } else if (letter != 'E' && letter != 'F') {
            continue;
        }
        aed_scan_drive(letter);
    }
    g_aed_slot = 0;
    if (g_aed_active_name[0] != '\0') {
        for (i = 0; i < g_aed_count; i++) {
            if (aed_streq_nocase(g_aed_models[i].name, g_aed_active_name)) {
                g_aed_slot = i + 1;
                break;
            }
        }
    }
    a7r3_log_hex("AED_SCAN_COUNT=", (unsigned long)g_aed_count);
    return g_aed_count;
}

int a7r3_aed_switcher_get_count(void)
{
    return g_aed_count;
}

const char *a7r3_aed_switcher_get_label(int slot)
{
    if (slot == 0)
        return "Factory";
    if (slot >= 1 && slot <= g_aed_count)
        return g_aed_models[slot - 1].label;
    return "";
}

static int aed_copy_and_verify_from_sd(const char *fname)
{
    unsigned mask = 0u;
    unsigned d;
    int out_fd;
    aed_resolve_fsys();
    if (!g_aed_fsys_ready || !g_get_drv || !g_get_mutex || !g_unlock_dev) {
        a7r3_log_str("AED_FSYS_NOT_READY\n");
        return -1;
    }
    aed_ensure_tmpfs();
    if (g_mount_drvs)
        mask = g_mount_drvs();

    for (d = 0u; d < 26u; d++) {
        char letter = (char)('A' + d);
        char pf;
        char drv_root[4];
        char path[80];
        void *drv = 0;
        void *ctx = 0;
        void *fp = 0;
        const uint32_t *state_ptr;
        const char *dev_name;
        uint8_t fs_type = 0u;
        int mtx = -1;
        int use_tntfs = 0;
        uint32_t total = 0u;
        uint32_t sum_u32 = 0u;
        uint32_t tail_word = 0u;
        uint32_t carry_word = 0u;
        uint32_t carry_bytes = 0u;
        int write_ok = 1;

        if (mask != 0u) {
            if (!(mask & (1u << d)))
                continue;
        } else if (letter != 'E' && letter != 'F') {
            continue;
        }
        drv_root[0] = letter; drv_root[1] = ':'; drv_root[2] = '\\'; drv_root[3] = '\0';
        if (g_get_drv(drv_root, &drv) != 0 || !drv)
            continue;
        mtx = g_get_mutex((uint8_t *)drv + 0x954);
        state_ptr = *(const uint32_t *const *)((const uint8_t *)drv + 0x135c);
        if (!state_ptr || !a7r3_pm_readable(state_ptr, 4u) || ((*state_ptr) & 0x140u) != 0u) {
            g_unlock_dev(mtx);
            continue;
        }
        dev_name = (const char *)drv + 0x954;
        if (!a7r3_pm_readable(dev_name, 8u) || !a7r3_bytes_eq(dev_name, "/dev/mmc", 8u)) {
            g_unlock_dev(mtx);
            continue;
        }
        pf = *((const char *)drv + 0x0a);
        if (pf < 'A' || pf > 'Z')
            pf = letter;
        if (aed_build_path(path, (unsigned)sizeof(path), pf, fname) != 0) {
            g_unlock_dev(mtx);
            continue;
        }
        fs_type = *((const uint8_t *)drv + 0x920);
        if (fs_type == 0x10u) {
            if (g_tntfs_open && g_tntfs_read && g_tntfs_close) {
                fp = g_tntfs_open(path, "rb");
                if (fp)
                    use_tntfs = 1;
            }
        } else {
            ctx = *(void *const *)((const uint8_t *)drv + 0x250);
            if (g_set_ctx)
                g_set_ctx(ctx);
            fp = g_pf2_open(path, "r");
        }
        if (!fp) {
            g_unlock_dev(mtx);
            continue;
        }

        /* Stage to a separate temp file so any live bind-mount stays intact on error. */
        out_fd = a7r3_open(AED_STAGE_NEXT_PATH, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
        if (out_fd < 0) {
            if (use_tntfs) g_tntfs_close(fp); else g_pf2_close(fp);
            g_unlock_dev(mtx);
            return -2;
        }

        for (;;) {
            uint32_t got = 0u;
            uint32_t off = 0u;
            if (use_tntfs) {
                int r = g_tntfs_read(fp, g_aed_buf, (int)AED_CHUNK_SIZE);
                got = (r > 0) ? (uint32_t)r : 0u;
            } else {
                got = g_pf2_read(g_aed_buf, 1u, AED_CHUNK_SIZE, fp);
            }
            if (got == 0u)
                break;
            if (total + got > AED_EXPECTED_SIZE) {
                write_ok = 0;
                break;
            }
            if (a7r3_write(out_fd, g_aed_buf, got) != (long)got) {
                write_ok = 0;
                break;
            }
            while (off < got) {
                uint32_t pos = total + off;
                uint32_t b = (uint32_t)g_aed_buf[off];
                if (pos < AED_EXPECTED_SIZE - 4u) {
                    carry_word |= (b << (carry_bytes * 8u));
                    carry_bytes++;
                    if (carry_bytes == 4u) {
                        sum_u32 += carry_word;
                        carry_word = 0u;
                        carry_bytes = 0u;
                    }
                } else {
                    uint32_t tb = pos - (AED_EXPECTED_SIZE - 4u);
                    tail_word |= (b << (tb * 8u));
                }
                off++;
            }
            total += got;
        }

        a7r3_close(out_fd);
        if (use_tntfs) g_tntfs_close(fp); else g_pf2_close(fp);
        g_unlock_dev(mtx);

        if (!write_ok || total != AED_EXPECTED_SIZE) {
            a7r3_unlink(AED_STAGE_NEXT_PATH);
            a7r3_log_hex("AED_BAD_SIZE=", total);
            return -3;
        }
        if (carry_bytes != 0u || sum_u32 != tail_word) {
            a7r3_unlink(AED_STAGE_NEXT_PATH);
            a7r3_log_hex("AED_BAD_SUM=", sum_u32);
            a7r3_log_hex("AED_EXP_SUM=", tail_word);
            return -4;
        }
        return 0;
    }

    return -5;
}

void a7r3_aed_switcher_install(void)
{
    g_aed_slot = 0;
    g_aed_active_name[0] = '\0';
    g_aed_fsys_ready = 0;
    (void)a7r3_aed_switcher_scan();
}

void a7r3_aed_switcher_remove(void)
{
    /* Leave active RAM mount as-is on clean plugin quit; user can switch to Factory or reboot. */
}

int a7r3_aed_switcher_get_slot(void)
{
    return g_aed_slot;
}

int a7r3_aed_switcher_set_slot(int slot)
{
    char toast[40];
    unsigned ti = 0u, li = 0u;
    const char *lbl;
    long rc;

    if (slot < 0 || slot > g_aed_count)
        return -1;
    if (slot == 0) {
        (void)a7r3_sys2(A7R3_SYS_UMOUNT2, (long)AED_TARGET_PATH, A7R3_MNT_DETACH);
        a7r3_unlink(AED_STAGE_PATH);
        a7r3_unlink(AED_STAGE_NEXT_PATH);
        g_aed_slot = 0;
        g_aed_active_name[0] = '\0';
        a7r3_fb_toast_show("AED: FACTORY", 2000u);
        a7r3_log_str("AED_SWITCH_FACTORY\n");
        return 0;
    }

    rc = aed_copy_and_verify_from_sd(g_aed_models[slot - 1].name);
    if (rc != 0) {
        if (rc == -4)
            a7r3_fb_toast_show("AED: SUM ERR", 2500u);
        else if (rc == -5)
            a7r3_fb_toast_show("AED: FILE MISSING", 2500u);
        else
            a7r3_fb_toast_show("AED: COPY ERR", 2500u);
        a7r3_log_hex("AED_SWITCH_ERR=", (unsigned long)(-rc));
        return (int)rc;
    }

    /* Detach previous bind-mount, atomically replace active file, and re-bind. */
    (void)a7r3_sys2(A7R3_SYS_UMOUNT2, (long)AED_TARGET_PATH, A7R3_MNT_DETACH);
    rc = a7r3_sys2(AED_SYS_RENAME, (long)AED_STAGE_NEXT_PATH, (long)AED_STAGE_PATH);
    if (rc != 0) {
        a7r3_unlink(AED_STAGE_NEXT_PATH);
        g_aed_slot = 0;
        g_aed_active_name[0] = '\0';
        a7r3_fb_toast_show("AED: RENAME ERR", 2500u);
        a7r3_log_hex("AED_RENAME_ERR=", (unsigned long)(-rc));
        return (int)rc;
    }

    rc = a7r3_sys4(A7R3_SYS_MOUNT, (long)AED_STAGE_PATH, (long)AED_TARGET_PATH,
                   0L, A7R3_MS_BIND, 0L, 0L);
    if (rc != 0) {
        g_aed_slot = 0;
        g_aed_active_name[0] = '\0';
        a7r3_fb_toast_show("AED: MOUNT ERR", 2500u);
        a7r3_log_hex("AED_MOUNT_ERR=", (unsigned long)(-rc));
        return (int)rc;
    }

    g_aed_slot = slot;
    aed_strcpy_cap(g_aed_active_name, g_aed_models[slot - 1].name, (unsigned)sizeof(g_aed_active_name));
    lbl = g_aed_models[slot - 1].label;
    toast[ti++] = 'A'; toast[ti++] = 'E'; toast[ti++] = 'D'; toast[ti++] = ':'; toast[ti++] = ' ';
    while (lbl[li] && ti + 4u < sizeof(toast))
        toast[ti++] = lbl[li++];
    toast[ti++] = ' '; toast[ti++] = 'O'; toast[ti++] = 'K'; toast[ti] = '\0';
    a7r3_fb_toast_show(toast, 2200u);
    a7r3_log_hex("AED_SWITCH_OK_SLOT=", (unsigned long)slot);
    return 0;
}
