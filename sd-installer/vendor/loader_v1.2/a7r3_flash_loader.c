/* Flash-resident loader for branch feat/persistent-entry-flash.
 *
 * Loaded by viewUnified2.so's CertificationLogo EXEC stub on EVERY press via
 *   h = dlopen("/usr/lib/a7r3_loader.so", RTLD_NOW); f = dlsym(h, "a7r3_loader_trigger"); f();
 * There is no constructor: a7r3_loader_trigger() is the only entry. It returns at once (the
 * stub runs on the UI thread) and starts one worker thread unless an attempt is running or
 * has already succeeded. A failed attempt is retried on the next press. The worker:
 *   1. makes sure /tmp_bt is tmpfs (mounts 16M tmpfs if not; never falls back to /tmp,
 *      which lives on nflasha10/vfat),
 *   2. reads A:\A7R3EXT\PLUGIN.SO from an SD card (mmc devices only, never nflash),
 *   3. checks it is an ARM ELF32 ET_DYN of sane size (fail closed),
 *   4. writes /tmp_bt/a7r3_plugin.so, reads it back and compares,
 *   5. sets gate /tmp_bt/addon_arm (and clears addon_off / addon_quit),
 *   6. dlopen()s the plugin with RTLD_NOW.
 * Nothing here writes to flash. dlclose() is never called.
 */
#include "a7r3_sys.h"
#include "a7r3_loader_check.h"

#define A7R3_LOADER_VERSION "v1.2"
#define LOADER_LOG      "/tmp_bt/a7r3_loader.log"
#define TMP_PLUGIN      "/tmp_bt/a7r3_plugin.so"
#define GATE_ARM        "/tmp_bt/addon_arm"
#define GATE_OFF        "/tmp_bt/addon_off"
#define GATE_QUIT       "/tmp_bt/addon_quit"
#define SD_PLUGIN_TAIL  "\\A7R3EXT\\PLUGIN.SO"   /* appended after "X:" */
#define PLUGIN_CAP      (2UL * 1024UL * 1024UL) /* 2 MiB transient mmap buffer */
#define PLUGIN_MIN      4096UL

#define SYS_MOUNT       21
#define LDR_MAP_PRIVATE   0x02
#define LDR_MAP_ANONYMOUS 0x20

/* libInfraFsys offsets: same verified values as a7r3_shutter_sfx.c */
#define FSYS_GET_DRV_FROM_PATH  0x00016af1UL
#define FSYS_GET_DEV_MUTEX_ID   0x00016a11UL
#define FSYS_UNLOCK_DEVICE      0x00024f09UL
#define FSYS_SET_CONTEXT        0x0002501dUL
#define FSYS_GET_MOUNT_DRIVES   0x00017d71UL
#define FSYS_PF2_FOPEN          0x0002cb85UL
#define FSYS_PF2_FREAD          0x0002cc31UL
#define FSYS_PF2_FCLOSE         0x0002c9f9UL
#define FSYS_TNTFS_FOPEN_GOT    0x0006b698UL
#define FSYS_TNTFS_FREAD_GOT    0x0006b8b8UL
#define FSYS_TNTFS_FCLOSE_GOT   0x0006b7e4UL
#define FSYS_PLT0_OFF           0x0000f920UL
#define MC_TNTFS_FOPEN          0x0001aa89UL
#define MC_TNTFS_FREAD          0x0001ac6dUL
#define MC_TNTFS_FCLOSE         0x0001abb1UL
/* libdl-2.11.2.so dlopen (Thumb), same as deploy_ram.py */
#define LIBDL_DLOPEN            0x00000BC9UL

typedef int (*get_drv_fn)(const char *path, void **out_drv);
typedef int (*get_mutex_fn)(void *mutex_obj);
typedef void (*unlock_fn)(int mutex_id);
typedef void (*set_ctx_fn)(void *ctx);
typedef unsigned (*mount_drives_fn)(void);
typedef void *(*fopen_fn)(const char *path, const char *mode);
typedef uint32_t (*pf2_fread_fn)(void *buf, uint32_t sz, uint32_t cnt, void *fp);
typedef int (*tntfs_fread_fn)(void *fp, void *buf, int len);
typedef int (*fclose_fn)(void *fp);
typedef void *(*dlopen_fn)(const char *file, int mode);

static get_drv_fn      g_get_drv;
static get_mutex_fn   g_get_mutex;
static unlock_fn      g_unlock;
static set_ctx_fn     g_set_ctx;
static mount_drives_fn g_mount_drives;
static fopen_fn       g_pf2_fopen;
static pf2_fread_fn   g_pf2_fread;
static fclose_fn      g_pf2_fclose;
static fopen_fn       g_tn_fopen;
static tntfs_fread_fn g_tn_fread;
static fclose_fn      g_tn_fclose;
static dlopen_fn      g_dlopen;

static uint8_t g_verify[4096];

static uint32_t read_u32_addr(unsigned long addr)
{
    if (!a7r3_pm_readable((const void *)(uintptr_t)addr, 4u))
        return 0u;
    return *(volatile uint32_t *)(uintptr_t)addr;
}

/* True iff the LAST mount entry for `mnt` in /proc/mounts is tmpfs. */
static int tmp_bt_is_tmpfs(void)
{
    static char buf[4096];
    int fd, last_ok = 0;
    long n = 0, total = 0;
    unsigned long i = 0;

    fd = a7r3_open("/proc/mounts", A7R3_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    while (total < (long)sizeof(buf) - 1) {
        n = a7r3_read(fd, buf + total, sizeof(buf) - 1 - (size_t)total);
        if (n <= 0)
            break;
        total += n;
    }
    a7r3_close(fd);
    buf[total] = '\0';

    while (buf[i]) {
        /* find " /tmp_bt " inside this line */
        const char *line = buf + i;
        unsigned long len = 0;
        while (line[len] && line[len] != '\n')
            len++;
        {
            static const char key[] = " /tmp_bt ";
            unsigned long k;
            for (k = 0; k + sizeof(key) - 1 <= len; k++) {
                if (a7r3_bytes_eq(line + k, key, sizeof(key) - 1)) {
                    last_ok = a7r3_bytes_eq(line + k + sizeof(key) - 1, "tmpfs ", 6u);
                    break;
                }
            }
        }
        i += len;
        if (buf[i] == '\n')
            i++;
    }
    return last_ok;
}

#define A7R3_MS_REMOUNT 32UL

static long g_mount_rc;
static int g_mount_ok;   /* a mount call returned 0 once: never mount again (retries must not stack mounts) */
static int g_remount_ok; /* MS_REMOUNT to 16M succeeded once: never remount again */

static int ensure_tmp_bt_tmpfs(void)
{
    if (tmp_bt_is_tmpfs()) {
        if (g_remount_ok)
            return 0;
        /* Some cameras pre-mount /tmp_bt as tmpfs,size=1024k (1 MiB), which is
         * too small for PLUGIN.SO (>1 MiB). Expand it in place to 16M once. */
        g_mount_rc = a7r3_sys4(SYS_MOUNT, (long)(uintptr_t)"none", (long)(uintptr_t)"/tmp_bt",
                               (long)(uintptr_t)"tmpfs", (long)A7R3_MS_REMOUNT,
                               (long)(uintptr_t)"size=16M", 0);
        if (g_mount_rc == 0) {
            g_remount_ok = 1;
            return 0;
        }
        /* Remount failed: fall through once to stack a fresh 16M tmpfs over /tmp_bt. */
    }
    if (g_mount_ok)
        return -1;
    g_mount_rc = a7r3_sys4(SYS_MOUNT, (long)(uintptr_t)"none", (long)(uintptr_t)"/tmp_bt",
                           (long)(uintptr_t)"tmpfs", 0, (long)(uintptr_t)"size=16M", 0);
    if (g_mount_rc == 0) {
        g_mount_ok = 1;
        g_remount_ok = 1;
    }
    return tmp_bt_is_tmpfs() ? 0 : -1;
}

static int resolve_symbols(void)
{
    unsigned long fsys = a7r3_mod_base("/libInfraFsys.so");
    unsigned long mc = a7r3_mod_base("/libInfraMediaCommon.so");
    unsigned long dl = a7r3_mod_base("/libdl-2.11.2.so");
    unsigned long plt0;
    uint32_t v;

    if (!fsys || !dl)
        return -1;

    g_get_drv    = (get_drv_fn)(uintptr_t)(fsys + FSYS_GET_DRV_FROM_PATH);
    g_get_mutex  = (get_mutex_fn)(uintptr_t)(fsys + FSYS_GET_DEV_MUTEX_ID);
    g_unlock     = (unlock_fn)(uintptr_t)(fsys + FSYS_UNLOCK_DEVICE);
    g_set_ctx    = (set_ctx_fn)(uintptr_t)(fsys + FSYS_SET_CONTEXT);
    g_mount_drives = (mount_drives_fn)(uintptr_t)(fsys + FSYS_GET_MOUNT_DRIVES);
    g_pf2_fopen  = (fopen_fn)(uintptr_t)(fsys + FSYS_PF2_FOPEN);
    g_pf2_fread  = (pf2_fread_fn)(uintptr_t)(fsys + FSYS_PF2_FREAD);
    g_pf2_fclose = (fclose_fn)(uintptr_t)(fsys + FSYS_PF2_FCLOSE);
    g_dlopen     = (dlopen_fn)(uintptr_t)(dl + LIBDL_DLOPEN);

    /* TNTFS fallback (fs_type 0x10): prefer libInfraMediaCommon exports; otherwise GOT,
     * rejecting slots still pointing at the lazy PLT0 stub (cold-boot issue, commit 2e3bf18). */
    plt0 = fsys + FSYS_PLT0_OFF;
    if (mc) {
        g_tn_fopen = (fopen_fn)(uintptr_t)(mc + MC_TNTFS_FOPEN);
        g_tn_fread = (tntfs_fread_fn)(uintptr_t)(mc + MC_TNTFS_FREAD);
        g_tn_fclose = (fclose_fn)(uintptr_t)(mc + MC_TNTFS_FCLOSE);
    } else {
        v = read_u32_addr(fsys + FSYS_TNTFS_FOPEN_GOT);
        g_tn_fopen = (v && (unsigned long)v != plt0) ? (fopen_fn)(uintptr_t)v : NULL;
        v = read_u32_addr(fsys + FSYS_TNTFS_FREAD_GOT);
        g_tn_fread = (v && (unsigned long)v != plt0) ? (tntfs_fread_fn)(uintptr_t)v : NULL;
        v = read_u32_addr(fsys + FSYS_TNTFS_FCLOSE_GOT);
        g_tn_fclose = (v && (unsigned long)v != plt0) ? (fclose_fn)(uintptr_t)v : NULL;
    }
    return 0;
}

/* Same drive acquisition as a7r3_shutter_sfx.c (device lock + context). */
static int acquire_drive(char drive, void **out_drv, int *out_mutex, uint8_t *out_fstype)
{
    char drv_root[4];
    void *drv = NULL;
    int mutex_id;
    const uint32_t *state_ptr;

    if (!g_get_drv || !g_get_mutex || !g_unlock)
        return -1;
    drv_root[0] = drive;
    drv_root[1] = ':';
    drv_root[2] = '\\';
    drv_root[3] = '\0';
    if (g_get_drv(drv_root, &drv) != 0 || !drv)
        return -1;
    mutex_id = g_get_mutex((uint8_t *)drv + 0x954);
    state_ptr = *(const uint32_t *const *)((const uint8_t *)drv + 0x135c);
    if (!state_ptr || !a7r3_pm_readable(state_ptr, 4u) || ((*state_ptr) & 0x140u) != 0u) {
        g_unlock(mutex_id);
        return -1;
    }
    *out_drv = drv;
    *out_mutex = mutex_id;
    *out_fstype = *((const uint8_t *)drv + 0x920);
    return 0;
}

/* Returns plugin length (>0), or a negative code. Only ever reads. */
static long sd_read_plugin(char letter, uint8_t *buf)
{
    void *drv = NULL;
    int mutex_id = 0;
    uint8_t fs_type = 0;
    const char *dev;
    char path[32];
    unsigned long total = 0;
    unsigned k = 0;
    char pf;

    if (acquire_drive(letter, &drv, &mutex_id, &fs_type) != 0)
        return -1;

    /* SD cards only: device names are /dev/mmc*. Never read the internal nflash. */
    dev = (const char *)drv + 0x954;
    if (!a7r3_pm_readable(dev, 8u) || !a7r3_bytes_eq(dev, "/dev/mmc", 8u)) {
        g_unlock(mutex_id);
        return -2;
    }

    pf = *((const char *)drv + 0x0a);
    if (pf < 'A' || pf > 'Z')
        pf = letter;
    path[k++] = pf;
    path[k++] = ':';
    {
        const char *tail = SD_PLUGIN_TAIL;
        while (*tail && k + 1 < sizeof(path))
            path[k++] = *tail++;
    }
    path[k] = '\0';

    if (fs_type != 0x10u) {
        void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
        void *fp;
        if (!g_set_ctx || !g_pf2_fopen || !g_pf2_fread || !g_pf2_fclose) {
            g_unlock(mutex_id);
            return -3;
        }
        g_set_ctx(ctx);
        fp = g_pf2_fopen(path, "r");
        if (!fp) {
            g_unlock(mutex_id);
            return -4;
        }
        while (total < PLUGIN_CAP) {
            uint32_t got = g_pf2_fread(buf + total, 1u, (uint32_t)(PLUGIN_CAP - total), fp);
            if (got == 0u)
                break;
            total += got;
        }
        g_pf2_fclose(fp);
    } else if (g_tn_fopen && g_tn_fread && g_tn_fclose) {
        void *fp = g_tn_fopen(path, "rb");
        if (!fp) {
            g_unlock(mutex_id);
            return -5;
        }
        while (total < PLUGIN_CAP) {
            int got = g_tn_fread(fp, buf + total, (int)(PLUGIN_CAP - total));
            if (got <= 0)
                break;
            total += (unsigned long)got;
        }
        g_tn_fclose(fp);
    } else {
        g_unlock(mutex_id);
        return -6;
    }
    g_unlock(mutex_id);

    /* A file that fills the whole cap may be truncated: reject instead of loading it. */
    if (total >= PLUGIN_CAP)
        return -7;
    return (long)total;
}

static int write_and_verify_tmp(const uint8_t *buf, unsigned long len)
{
    int fd;
    unsigned long off = 0;
    long w;

    fd = a7r3_open(TMP_PLUGIN, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0644);
    if (fd < 0)
        return -1;
    while (off < len) {
        w = a7r3_write(fd, buf + off, (size_t)(len - off));
        if (w <= 0) {
            a7r3_close(fd);
            return -2;
        }
        off += (unsigned long)w;
    }
    a7r3_close(fd);

    fd = a7r3_open(TMP_PLUGIN, A7R3_O_RDONLY, 0);
    if (fd < 0)
        return -3;
    off = 0;
    while (off < len) {
        unsigned long want = len - off;
        long r;
        if (want > sizeof(g_verify))
            want = sizeof(g_verify);
        r = a7r3_read(fd, g_verify, (size_t)want);
        if (r != (long)want) {
            a7r3_close(fd);
            return -4;
        }
        if (!a7r3_bytes_eq((const char *)g_verify, (const char *)(buf + off), (unsigned)want)) {
            a7r3_close(fd);
            return -5;
        }
        off += want;
    }
    a7r3_close(fd);
    return 0;
}

/* g_state: written only by a7r3_loader_trigger (UI thread) and the worker thread.
 * IDLE and FAILED may start an attempt; RUNNING and OK never do. */
#define ST_IDLE     0
#define ST_RUNNING  1
#define ST_OK       2
#define ST_FAILED   3
static volatile int g_state = ST_IDLE;

/* One full attempt. Returns 0 on success, negative on failure. */
static int ldr_run(void)
{
    unsigned i;
    unsigned mask;
    long len = -1;
    int fd;
    uint8_t *buf;
    void *h;

    a7r3_maps_reload();

    /* Nothing is written until /tmp_bt is confirmed tmpfs: a failed mount must never
     * leave writes on a flash-backed filesystem (the log file included). */
    if (ensure_tmp_bt_tmpfs() != 0)
        return -1;

    a7r3_log_init(LOADER_LOG);
    a7r3_log_str("SDK_LDR_ALIVE\n");
    a7r3_log_str("SDK_LDR_VER=" A7R3_LOADER_VERSION "\n");
    a7r3_log_hex("SDK_LDR_CAP=", PLUGIN_CAP);
    a7r3_log_hex("SDK_LDR_MOUNT_RC=", (unsigned long)g_mount_rc);
    a7r3_log_str("SDK_LDR_TMPFS_OK\n");

    if (resolve_symbols() != 0 || !g_mount_drives) {
        a7r3_log_str("SDK_LDR_NO_MOD\n");
        return -2;
    }

    /* Transient 2 MiB buffer: zero static .bss overhead in non-im.elf processes,
     * and released before dlopen() maps the plugin itself. */
    buf = (uint8_t *)a7r3_mmap2(NULL, PLUGIN_CAP,
                                A7R3_PROT_READ | A7R3_PROT_WRITE,
                                LDR_MAP_PRIVATE | LDR_MAP_ANONYMOUS, -1, 0);
    if (!buf) {
        a7r3_log_str("SDK_LDR_MMAP_FAIL\n");
        return -7;
    }

    mask = g_mount_drives();
    a7r3_log_hex("SDK_LDR_DRIVES=", (unsigned long)mask);
    for (i = 0; i < 26u && len < 0; i++) {
        if (!(mask & (1u << i)))
            continue;
        len = sd_read_plugin((char)('A' + i), buf);
        a7r3_log_hex("SDK_LDR_SD_RC=", (unsigned long)len);
        if (len == -7)
            a7r3_log_str("SDK_LDR_TOO_BIG\n");
    }
    if (len <= 0) {
        a7r3_munmap(buf, PLUGIN_CAP);
        a7r3_log_str("SDK_LDR_NO_PLUGIN\n");
        return -3;
    }

    if (a7r3_loader_check_plugin(buf, (unsigned long)len, PLUGIN_MIN, PLUGIN_CAP) != 0) {
        a7r3_munmap(buf, PLUGIN_CAP);
        a7r3_log_str("SDK_LDR_BAD_ELF\n");
        return -4;
    }
    a7r3_log_hex("SDK_LDR_PLUGIN_LEN=", (unsigned long)len);

    if (write_and_verify_tmp(buf, (unsigned long)len) != 0) {
        a7r3_munmap(buf, PLUGIN_CAP);
        a7r3_log_str("SDK_LDR_WRITE_FAIL\n");
        return -5;
    }
    a7r3_munmap(buf, PLUGIN_CAP);
    a7r3_log_str("SDK_LDR_WRITE_OK\n");

    a7r3_unlink(GATE_OFF);
    a7r3_unlink(GATE_QUIT);
    fd = a7r3_open(GATE_ARM, A7R3_O_WRONLY | A7R3_O_CREAT, 0644);
    if (fd >= 0)
        a7r3_close(fd);

    h = g_dlopen(TMP_PLUGIN, 2 /* RTLD_NOW */);
    a7r3_log_str(h ? "SDK_LDR_DLOPEN_OK\n" : "SDK_LDR_DLOPEN_FAIL\n");
    return h ? 0 : -6;
}

static void *ldr_worker(void *arg)
{
    int next = (ldr_run() == 0) ? ST_OK : ST_FAILED;
    (void)arg;
    __atomic_store_n(&g_state, next, __ATOMIC_RELEASE);
    return NULL;
}

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*fn)(void *), void *arg)
    __attribute__((weak));

/* Exported entry point, called by the EXEC stub on every press. Never blocks. */
__attribute__((visibility("default"), used))
void a7r3_loader_trigger(void)
{
    unsigned long tid = 0;
    int expected;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;

    if (!a7r3_comm_is_im())
        return;

    expected = __atomic_load_n(&g_state, __ATOMIC_ACQUIRE);
    while (expected == ST_IDLE || expected == ST_FAILED) {
        if (__atomic_compare_exchange_n(&g_state, &expected, ST_RUNNING, 0,
                                        __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE))
            break;
    }
    if (expected != ST_IDLE && expected != ST_FAILED)
        return;

    if (!pcreate || pcreate(&tid, NULL, ldr_worker, NULL) != 0)
        __atomic_store_n(&g_state, ST_FAILED, __ATOMIC_RELEASE);
}

#ifdef A7R3_PRELOAD_MODE
/* ---- preload mode (plan C): loaded through /etc/ld.so.preload into every process ----
 * Does nothing unless the process is im.elf and PRE_DISABLE_FLAG is absent. A poller thread waits
 * for viewUnified2.so, then (only if both CertificationLogo vtable slots hold their relocated stock
 * values, otherwise it refuses) writes two hook pointers into those slots in RAM. No flash write. */
#define PRE_DISABLE_FLAG   "/etc/a7r3_off"
#define VU2_NEEDLE         "/viewUnified2.so"
#define VU2_SLOT_DIS_VA    0x0088D898UL  /* CertificationLogo vtable +0x48 (DIS) */
#define VU2_SLOT_EXEC_VA   0x0088D8B8UL  /* vtable +0x68 (EXEC) */
#define VU2_STOCK_DIS      0x004371B9UL  /* stock addend, Thumb entry 0x4371b8 */
#define VU2_STOCK_EXEC     0x004371ADUL  /* stock addend, Thumb entry 0x4371ac */

/* libObj.so TextSprite::SetString hook: rename CertificationLogo to "一键注入" in RAM. */
#define LIBOBJ_NEEDLE               "/libObj.so"
#define LIBOBJ_TEXT_SETSTR_ID_GOT   0x0121aa9cUL
#define LIBOBJ_PLT0_OFF             0x000fc3dcUL  /* R_ARM_JUMP_SLOT lazy PLT0 before first call */
#define LIBOBJ_TEXT_SETSTR_ID_REAL  0x005dbe09UL  /* Thumb */
#define LIBOBJ_TEXT_SETSTR_CSTR_REAL 0x005dbfa1UL /* Thumb */
#define STR_ID_CERT_LOGO            0x0204ecbau
#define STR_ID_CERT_LOGO_GUIDE      0x0204ecbbu
#define STR_ID_CERT_LOGO_CONF       0x0204ecbcu

#define PRE_POLL_MS        200u
#define PRE_TIMEOUT_MS     600000u

typedef void (*pre_text_id_fn)(void *sprite, unsigned res_id);
typedef void (*pre_text_cstr_fn)(void *sprite, const char *utf8);

static pre_text_id_fn   g_pre_real_text_id;
static pre_text_cstr_fn g_pre_real_text_cstr;

static int pre_exec_hook(void *self)
{
    (void)self;
    a7r3_loader_trigger();
    return 1;
}

static int pre_dis_hook(void *self)
{
    (void)self;
    return 0;
}

__attribute__((noinline))
static void pre_text_setstr_hook(void *sprite, unsigned res_id)
{
    if (res_id == STR_ID_CERT_LOGO && g_pre_real_text_cstr) {
        g_pre_real_text_cstr(sprite, "\xe4\xb8\x80\xe9\x94\xae\xe6\xb3\xa8\xe5\x85\xa5");
        return;
    }
    if (res_id == STR_ID_CERT_LOGO_GUIDE && g_pre_real_text_cstr) {
        g_pre_real_text_cstr(sprite,
            "\xe4\xbb\x8e\x20\x53\x44\x20\xe5\x8d\xa1\xe5\x8a\xa0\xe8\xbd\xbd\xe6\x8b\x93\xe5\xb1\x95\xe8\x8f\x9c\xe5\x8d\x95\xe3\x80\x82");
        return;
    }
    if (res_id == STR_ID_CERT_LOGO_CONF && g_pre_real_text_cstr) {
        g_pre_real_text_cstr(sprite,
            "\xe7\xa1\xae\xe5\xae\x9a\xe5\x8a\xa0\xe8\xbd\xbd\xe6\x8b\x93\xe5\xb1\x95\xe8\x8f\x9c\xe5\x8d\x95\xef\xbc\x9f");
        return;
    }
    g_pre_real_text_id(sprite, res_id);
}

/* 0 = patched, 1 = slots still raw or half-relocated (wait), negative = refuse. */
static int pre_patch_slots(unsigned long base)
{
    volatile uint32_t *dis = (volatile uint32_t *)(uintptr_t)(base + VU2_SLOT_DIS_VA);
    volatile uint32_t *ex = (volatile uint32_t *)(uintptr_t)(base + VU2_SLOT_EXEC_VA);
    uint32_t want_dis = (uint32_t)(base + VU2_STOCK_DIS);
    uint32_t want_ex = (uint32_t)(base + VU2_STOCK_EXEC);
    int dis_raw, dis_ok, ex_raw, ex_ok;

    if (!a7r3_pm_writable((const void *)(uintptr_t)dis, 4u) ||
        !a7r3_pm_writable((const void *)(uintptr_t)ex, 4u))
        return -1;
    dis_raw = (*dis == (uint32_t)VU2_STOCK_DIS);
    dis_ok = (*dis == want_dis);
    ex_raw = (*ex == (uint32_t)VU2_STOCK_EXEC);
    ex_ok = (*ex == want_ex);
    if (dis_ok && ex_ok) {
        *ex = (uint32_t)(uintptr_t)pre_exec_hook;
        *dis = (uint32_t)(uintptr_t)pre_dis_hook;
        if (*ex != (uint32_t)(uintptr_t)pre_exec_hook || *dis != (uint32_t)(uintptr_t)pre_dis_hook)
            return -3;
        return 0;
    }
    if ((dis_raw || dis_ok) && (ex_raw || ex_ok))
        return 1;                           /* relocation still in progress */
    return -2;                              /* neither stock nor relocated: other build */
}

/* 0 = patched, 1 = not ready (wait), negative = refuse. */
static int pre_patch_text_hook(unsigned long obj_base)
{
    volatile uint32_t *slot = (volatile uint32_t *)(uintptr_t)(obj_base + LIBOBJ_TEXT_SETSTR_ID_GOT);
    uint32_t want = (uint32_t)(obj_base + LIBOBJ_TEXT_SETSTR_ID_REAL);
    uint32_t plt0 = (uint32_t)(obj_base + LIBOBJ_PLT0_OFF);
    uint32_t cur;

    if (!a7r3_pm_writable((const void *)(uintptr_t)slot, 4u))
        return -1;
    cur = *slot;
    /* Accept either resolved target OR cold-boot lazy PLT0 stub (R_ARM_JUMP_SLOT). */
    if (cur == want || cur == plt0) {
        g_pre_real_text_id = (pre_text_id_fn)(uintptr_t)(obj_base + LIBOBJ_TEXT_SETSTR_ID_REAL);
        g_pre_real_text_cstr = (pre_text_cstr_fn)(uintptr_t)(obj_base + LIBOBJ_TEXT_SETSTR_CSTR_REAL);
        a7r3_dsb();
        *slot = (uint32_t)(uintptr_t)pre_text_setstr_hook;
        a7r3_dsb();
        if (*slot != (uint32_t)(uintptr_t)pre_text_setstr_hook)
            return -3;
        return 0;
    }
    if (cur == 0u ||
        cur == (uint32_t)LIBOBJ_TEXT_SETSTR_ID_REAL ||
        cur == (uint32_t)LIBOBJ_PLT0_OFF)
        return 1;                           /* relocation still in progress */
    return -2;                              /* already hooked or other firmware build */
}

static void *pre_poller(void *arg)
{
    unsigned waited = 0;
    int vu2_done = 0;
    int obj_done = 0;
    (void)arg;
    while (waited < PRE_TIMEOUT_MS && !(vu2_done && obj_done)) {
        if (!vu2_done) {
            unsigned long base = a7r3_mod_base(VU2_NEEDLE);
            if (base && pre_patch_slots(base) != 1)
                vu2_done = 1;               /* patched, or refused: stop either way */
        }
        if (!obj_done) {
            unsigned long obj = a7r3_mod_base(LIBOBJ_NEEDLE);
            if (obj && pre_patch_text_hook(obj) != 1)
                obj_done = 1;
        }
        if (vu2_done && obj_done)
            return NULL;
        a7r3_nanosleep_ms(PRE_POLL_MS);
        waited += PRE_POLL_MS;
    }
    return NULL;
}

static int pre_file_exists(const char *path)
{
    int fd = a7r3_open(path, A7R3_O_RDONLY, 0);
    if (fd < 0)
        return 0;
    a7r3_close(fd);
    return 1;
}

__attribute__((constructor)) static void a7r3_preload_ctor(void)
{
    unsigned long tid = 0;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;

    if (!a7r3_comm_is_im())
        return;
    if (pre_file_exists(PRE_DISABLE_FLAG))
        return;
    if (pcreate)
        pcreate(&tid, NULL, pre_poller, NULL);
}
#endif /* A7R3_PRELOAD_MODE */
