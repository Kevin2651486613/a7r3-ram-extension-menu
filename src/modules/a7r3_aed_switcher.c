#include "a7r3_aed_switcher.h"
#include "a7r3_fb.h"
#include "a7r3_sys.h"

#include <stdint.h>

#define AED_TARGET_PATH      "/usr/sabin/sa_aed.bin"
#define AED_TMPFS_DIR        "/tmp_bt"
#define AED_STAGE_PATH       "/tmp_bt/sa_aed_active.bin"
#define AED_EXPECTED_SIZE    1080708u
#define AED_CHUNK_SIZE       16384u

/* Verified A7R3 v3.10 libInfraFsys.so offsets (shared with a7r3_ftp_sync.c) */
#define AED_FSYS_GET_DRV     0x00016af1UL
#define AED_FSYS_GET_MUTEX   0x00016a11UL
#define AED_FSYS_UNLOCK_DEV  0x00024f09UL
#define AED_FSYS_SET_CTX     0x0002501dUL
#define AED_FSYS_MOUNT_DRVS  0x00017d71UL
#define AED_FSYS_PF2_FOPEN   0x0002cb85UL
#define AED_FSYS_PF2_FREAD   0x0002cc31UL
#define AED_FSYS_PF2_FCLOSE  0x0002c9f9UL

/* Verified A7R3 v3.10 libInfraMediaCommon.so TNTFS offsets (for exFAT SDXC) */
#define AED_MC_TNTFS_FOPEN   0x0001aa89UL
#define AED_MC_TNTFS_FREAD   0x0001ac6dUL
#define AED_MC_TNTFS_FCLOSE  0x0001abb1UL

typedef int      (*aed_get_drv_fn)(const char *path, void **out_drv);
typedef int      (*aed_get_mutex_fn)(void *dev_name);
typedef int      (*aed_unlock_dev_fn)(int mutex_id);
typedef void     (*aed_set_ctx_fn)(void *ctx);
typedef unsigned (*aed_mount_drvs_fn)(void);
typedef void    *(*aed_pf2_fopen_fn)(const char *path, const char *mode);
typedef uint32_t (*aed_pf2_fread_fn)(void *buf, uint32_t sz, uint32_t cnt, void *fp);
typedef int      (*aed_pf2_fclose_fn)(void *fp);
typedef void    *(*aed_tntfs_fopen_fn)(const char *path, const char *mode);
typedef int      (*aed_tntfs_fread_fn)(void *fp, void *buf, int len);
typedef int      (*aed_tntfs_fclose_fn)(void *fp);

static int g_aed_slot = 0;
static int g_aed_fsys_ready = 0;
static aed_get_drv_fn      g_get_drv;
static aed_get_mutex_fn    g_get_mutex;
static aed_unlock_dev_fn   g_unlock_dev;
static aed_set_ctx_fn      g_set_ctx;
static aed_mount_drvs_fn   g_mount_drvs;
static aed_pf2_fopen_fn    g_pf2_open;
static aed_pf2_fread_fn    g_pf2_read;
static aed_pf2_fclose_fn   g_pf2_close;
static aed_tntfs_fopen_fn  g_tntfs_open;
static aed_tntfs_fread_fn  g_tntfs_read;
static aed_tntfs_fclose_fn g_tntfs_close;

static uint8_t g_aed_buf[AED_CHUNK_SIZE];

static const char *const g_aed_rel_paths[A7R3_AED_SLOT_COUNT] = {
    0,
    "A7R3EXT\\MODELS\\bird_c3b.bin",
    "A7R3EXT\\MODELS\\bird_c2c.bin",
    "A7R3EXT\\MODELS\\bird_c2_soup.bin",
};

static const char *const g_aed_slot_toasts[A7R3_AED_SLOT_COUNT] = {
    "AED: FACTORY",
    "AED: C3b OK",
    "AED: C2c OK",
    "AED: C2_soup OK",
};

static void aed_resolve_fsys(void)
{
    unsigned long fsys_base, mc_base;
    if (g_aed_fsys_ready) {
        return;
    }
    a7r3_maps_reload();
    fsys_base = a7r3_mod_base("/libInfraFsys.so");
    if (fsys_base) {
        g_get_drv    = (aed_get_drv_fn)   (fsys_base + AED_FSYS_GET_DRV);
        g_get_mutex  = (aed_get_mutex_fn) (fsys_base + AED_FSYS_GET_MUTEX);
        g_unlock_dev = (aed_unlock_dev_fn)(fsys_base + AED_FSYS_UNLOCK_DEV);
        g_set_ctx    = (aed_set_ctx_fn)   (fsys_base + AED_FSYS_SET_CTX);
        g_mount_drvs = (aed_mount_drvs_fn)(fsys_base + AED_FSYS_MOUNT_DRVS);
        g_pf2_open   = (aed_pf2_fopen_fn) (fsys_base + AED_FSYS_PF2_FOPEN);
        g_pf2_read   = (aed_pf2_fread_fn) (fsys_base + AED_FSYS_PF2_FREAD);
        g_pf2_close  = (aed_pf2_fclose_fn)(fsys_base + AED_FSYS_PF2_FCLOSE);
    }
    mc_base = a7r3_mod_base("/libInfraMediaCommon.so");
    if (mc_base) {
        g_tntfs_open  = (aed_tntfs_fopen_fn) (mc_base + AED_MC_TNTFS_FOPEN);
        g_tntfs_read  = (aed_tntfs_fread_fn) (mc_base + AED_MC_TNTFS_FREAD);
        g_tntfs_close = (aed_tntfs_fclose_fn)(mc_base + AED_MC_TNTFS_FCLOSE);
    }
    if (fsys_base && g_pf2_open && g_pf2_read && g_pf2_close) {
        g_aed_fsys_ready = 1;
    }
}

static void aed_ensure_tmpfs(void)
{
    int fd;
    (void)a7r3_sys2(A7R3_SYS_MKDIR, (long)AED_TMPFS_DIR, 0755L);
    /* Check if /tmp_bt is already writable as tmpfs (avoid stacking mounts). */
    fd = a7r3_open(AED_TMPFS_DIR "/.aed_probe", A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
    if (fd >= 0) {
        a7r3_close(fd);
        a7r3_unlink(AED_TMPFS_DIR "/.aed_probe");
        return;
    }
    (void)a7r3_sys4(A7R3_SYS_MOUNT, (long)"none", (long)AED_TMPFS_DIR,
                    (long)"tmpfs", 0L, (long)"size=16384k", 0L);
}

static int aed_build_path(char *out, unsigned cap, char drive, const char *rel)
{
    unsigned i = 0u, j = 0u;
    if (cap < 8u || !rel) {
        return -1;
    }
    out[i++] = drive;
    out[i++] = ':';
    out[i++] = '\\';
    while (rel[j] != '\0' && i + 1u < cap) {
        out[i++] = rel[j++];
    }
    out[i] = '\0';
    return (rel[j] == '\0') ? 0 : -1;
}

static int aed_copy_and_verify_from_sd(const char *rel)
{
    unsigned mask = 0u;
    unsigned d;
    int out_fd;
    aed_resolve_fsys();
    if (!g_aed_fsys_ready) {
        a7r3_log_str("AED_FSYS_NOT_READY\n");
        return -1;
    }
    aed_ensure_tmpfs();
    if (g_mount_drvs) {
        mask = g_mount_drvs();
        a7r3_log_hex("AED_DRIVES=", (unsigned long)mask);
    }

    for (d = 0u; d < 26u; d++) {
        char letter = (char)('A' + d);
        char pf;
        char drv_root[4];
        char path[64];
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
        if (!g_get_drv || !g_get_mutex || !g_unlock_dev) {
            return -1;
        }
        drv_root[0] = letter;
        drv_root[1] = ':';
        drv_root[2] = '\\';
        drv_root[3] = '\0';
        if (g_get_drv(drv_root, &drv) != 0 || !drv) {
            continue;
        }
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
        if (aed_build_path(path, sizeof(path), pf, rel) != 0) {
            g_unlock_dev(mtx);
            continue;
        }
        fs_type = *((const uint8_t *)drv + 0x920);
        a7r3_log_hex("AED_TRY=", ((unsigned long)(unsigned char)pf << 16) |
                                 ((unsigned long)fs_type << 8) |
                                 (unsigned long)(g_tntfs_open ? 1u : 0u));
        if (fs_type == 0x10u) {
            /* TNTFS (exFAT/SDXC): match a7r3_flash_loader.c verbatim (no g_set_ctx). */
            if (g_tntfs_open && g_tntfs_read && g_tntfs_close) {
                fp = g_tntfs_open(path, "rb");
                if (fp) use_tntfs = 1;
            }
        } else {
            ctx = *(void *const *)((const uint8_t *)drv + 0x250);
            if (g_set_ctx) {
                g_set_ctx(ctx);
            }
            fp = g_pf2_open(path, "r");
        }
        if (!fp) {
            a7r3_log_hex("AED_OPEN_FAIL=", ((unsigned long)(unsigned char)pf << 8) | (unsigned long)fs_type);
            g_unlock_dev(mtx);
            continue;
        }
        a7r3_log_hex("AED_OPEN_OK=", ((unsigned long)(unsigned char)pf << 8) | (unsigned long)use_tntfs);

        out_fd = a7r3_open(AED_STAGE_PATH, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
        if (out_fd < 0) {
            if (use_tntfs) g_tntfs_close(fp); else g_pf2_close(fp);
            if (mtx >= 0 && g_unlock_dev) g_unlock_dev(mtx);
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
            if (got == 0u) {
                break;
            }
            if (total + got > AED_EXPECTED_SIZE) {
                write_ok = 0;
                break;
            }
            if (a7r3_write(out_fd, g_aed_buf, got) != (long)got) {
                write_ok = 0;
                break;
            }
            /* Stream sum32LE over all bytes except the final 4-byte trailer */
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
        if (mtx >= 0 && g_unlock_dev) g_unlock_dev(mtx);

        if (!write_ok || total != AED_EXPECTED_SIZE) {
            a7r3_unlink(AED_STAGE_PATH);
            a7r3_log_hex("AED_BAD_SIZE=", total);
            return -3;
        }
        if (carry_bytes != 0u || sum_u32 != tail_word) {
            a7r3_unlink(AED_STAGE_PATH);
            a7r3_log_hex("AED_BAD_SUM=", sum_u32);
            a7r3_log_hex("AED_EXP_SUM=", tail_word);
            return -4;
        }
        return 0;
    }

    return -5; /* Not found on E: or F: */
}

void a7r3_aed_switcher_install(void)
{
    g_aed_slot = 0;
    g_aed_fsys_ready = 0;
}

void a7r3_aed_switcher_remove(void)
{
    /* Leave RAM mount as-is on clean plugin quit; user can switch to Factory or reboot. */
}

int a7r3_aed_switcher_get_slot(void)
{
    return g_aed_slot;
}

int a7r3_aed_switcher_set_slot(int slot)
{
    long rc;
    if (slot < 0 || slot >= A7R3_AED_SLOT_COUNT) {
        return -1;
    }
    if (slot == 0) {
        /* Detach any active bind-mount to restore factory sa_aed.bin. */
        (void)a7r3_sys2(A7R3_SYS_UMOUNT2, (long)AED_TARGET_PATH, A7R3_MNT_DETACH);
        a7r3_unlink(AED_STAGE_PATH);
        g_aed_slot = 0;
        a7r3_fb_toast_show(g_aed_slot_toasts[0], 2000u);
        a7r3_log_str("AED_SWITCH_FACTORY\n");
        return 0;
    }

    rc = aed_copy_and_verify_from_sd(g_aed_rel_paths[slot]);
    if (rc != 0) {
        if (rc == -4) {
            a7r3_fb_toast_show("AED: SUM ERR", 2500u);
        } else if (rc == -5) {
            a7r3_fb_toast_show("AED: FILE MISSING", 2500u);
        } else {
            a7r3_fb_toast_show("AED: COPY ERR", 2500u);
        }
        a7r3_log_hex("AED_SWITCH_ERR=", (unsigned long)(-rc));
        return (int)rc;
    }

    /* Detach previous bind-mount (ignore EINVAL if currently on factory). */
    (void)a7r3_sys2(A7R3_SYS_UMOUNT2, (long)AED_TARGET_PATH, A7R3_MNT_DETACH);

    rc = a7r3_sys4(A7R3_SYS_MOUNT, (long)AED_STAGE_PATH, (long)AED_TARGET_PATH,
                   0L, A7R3_MS_BIND, 0L, 0L);
    if (rc != 0) {
        a7r3_fb_toast_show("AED: MOUNT ERR", 2500u);
        a7r3_log_hex("AED_MOUNT_ERR=", (unsigned long)(-rc));
        return (int)rc;
    }

    g_aed_slot = slot;
    a7r3_fb_toast_show(g_aed_slot_toasts[slot], 2200u);
    a7r3_log_hex("AED_SWITCH_OK_SLOT=", (unsigned long)slot);
    return 0;
}
