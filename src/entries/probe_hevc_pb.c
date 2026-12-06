/* Pure-RAM libmpr.so HEVC playback & DB auto-codec probe for A7R3 v3.10. */
#include "a7r3_sys.h"

#define A7R3_SYS_MPROTECT          125L

#define LIBMPR_BACKUP_READ_GOT_OFF 0x00bd5008UL /* R_ARM_JUMP_SLOT Backup_read */
#define LIBBKP_READ_REAL_OFF       0x00001205UL /* Verified A7R3 v3.10 libbackup.so Thumb */
#define BACKUP_ID_HEVC_MODE        0x003c0326u

#define VT_COMMONPLAY_SETPB_SLOT   0x00b3bb38UL /* xavcIfo_CommonPlay::SetPBAttribute */
#define FN_COMMONPLAY_SETPB_OFF    0x008facf9UL /* Verified Thumb entry */

#define LOG_PATH                   "/tmp_bt/hevc_pb.log"
#define QUIT_PATH                  "/tmp_bt/hevc_pb_quit"

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*fn)(void *), void *arg)
    __attribute__((weak));
extern int pthread_detach(unsigned long tid)
    __attribute__((weak));

typedef int (*backup_read_fn)(uint32_t id, void *out_buf);
typedef int (*setpb_fn)(void *self, const char *path, uint32_t *attr);

static backup_read_fn g_real_backup_read;
static void *g_orig_got_val;
static void *volatile *g_got_slot;

static setpb_fn g_orig_setpb;
static void *volatile *g_setpb_slot;
static unsigned long g_vt_page;
static int g_setpb_armed;

static volatile uint32_t g_bk_hits;
static volatile uint32_t g_other_hits;
static volatile uint32_t g_setpb_hits;

static int hevc_pb_backup_read_hook(uint32_t id, void *out_buf)
{
    if (id == BACKUP_ID_HEVC_MODE && out_buf) {
        uint32_t h = ++g_bk_hits;
        int rr = g_real_backup_read ? g_real_backup_read(id, out_buf) : -1;
        if (h <= 16u || (h & 31u) == 0u) {
            a7r3_log_hex("HEVC_PB_BK_HIT=", (unsigned long)h);
            a7r3_log_hex("HEVC_PB_BK_RET=", (unsigned long)(uint32_t)rr);
            a7r3_log_hex("HEVC_PB_BK_VAL=", *(volatile uint8_t *)out_buf);
        }
        return rr; /* passive: observe real value only */
    }
    g_other_hits++;
    if (g_real_backup_read)
        return g_real_backup_read(id, out_buf);
    return -1;
}

static int hevc_pb_setpb_hook(void *self, const char *path, uint32_t *attr)
{
    int ret;
    uint32_t h = ++g_setpb_hits;

    if (h <= 8u && path && a7r3_pm_readable(path, 8u)) {
        a7r3_log_str("HEVC_PB_PATH=");
        a7r3_log_str(path);
        a7r3_log_str("\n");
    }
    if (h <= 8u && attr && a7r3_pm_readable(attr, 12u)) {
        a7r3_log_hex("HEVC_PB_SETPB_W0=", attr[0]);
        a7r3_log_hex("HEVC_PB_SETPB_W1=", attr[1]);
        a7r3_log_hex("HEVC_PB_SETPB_W2=", attr[2]);
    }
    ret = g_orig_setpb(self, path, attr);
    if (h <= 8u) {
        a7r3_log_hex("HEVC_PB_SETPB_RET=", (unsigned long)(uint32_t)ret);
        if (attr && a7r3_pm_readable(attr, 12u))
            a7r3_log_hex("HEVC_PB_SETPB_OUT_W2=", attr[2]);
    }
    return ret;
}

static void *hevc_pb_worker(void *arg)
{
    unsigned long mpr_base, bkp_base, fn_addr, cur_slot;

    (void)arg;
    a7r3_log_init(LOG_PATH);
    a7r3_unlink(QUIT_PATH);
    a7r3_log_str("HEVC_PB_ALIVE\n");
    a7r3_maps_reload();

    mpr_base = a7r3_mod_base("/libmpr.so");
    bkp_base = a7r3_mod_base("/libbackup.so");
    a7r3_log_hex("HEVC_PB_MPR_BASE=", mpr_base);
    a7r3_log_hex("HEVC_PB_BKP_BASE=", bkp_base);
    if (!mpr_base || !bkp_base) {
        a7r3_log_str("HEVC_PB_NO_MOD\n");
        return NULL;
    }

    g_real_backup_read = (backup_read_fn)(bkp_base + LIBBKP_READ_REAL_OFF);
    fn_addr = (unsigned long)(uintptr_t)g_real_backup_read & ~1UL;
    if (!a7r3_pm_readable((const void *)fn_addr, 4u)) {
        a7r3_log_str("HEVC_PB_NO_BKP_FN\n");
        return NULL;
    }

    g_got_slot = (void *volatile *)(mpr_base + LIBMPR_BACKUP_READ_GOT_OFF);
    if (!a7r3_pm_writable((const void *)(uintptr_t)g_got_slot, sizeof(void *))) {
        a7r3_log_str("HEVC_PB_GOT_NOT_WRITABLE\n");
        return NULL;
    }

    g_orig_got_val = *g_got_slot;
    a7r3_log_hex("HEVC_PB_ORIG_GOT=", (unsigned long)(uintptr_t)g_orig_got_val);
    *g_got_slot = (void *)&hevc_pb_backup_read_hook;
    a7r3_dsb();

    g_setpb_slot = (void *volatile *)(mpr_base + VT_COMMONPLAY_SETPB_SLOT);
    if (a7r3_pm_readable((const void *)(uintptr_t)g_setpb_slot, sizeof(void *))) {
        cur_slot = (unsigned long)(uintptr_t)*g_setpb_slot;
        if (cur_slot == mpr_base + FN_COMMONPLAY_SETPB_OFF) {
            long mrc;
            g_vt_page = (mpr_base + VT_COMMONPLAY_SETPB_SLOT) & ~0xfffUL;
            mrc = a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 7L);
            a7r3_log_hex("HEVC_PB_MPROT_RWX=", (unsigned long)mrc);
            if (mrc == 0) {
                g_orig_setpb = (setpb_fn)(mpr_base + FN_COMMONPLAY_SETPB_OFF);
                *g_setpb_slot = (void *)&hevc_pb_setpb_hook;
                a7r3_dsb();
                g_setpb_armed = 1;
            }
        } else {
            a7r3_log_hex("HEVC_PB_SETPB_MISMATCH=", cur_slot);
        }
    }

    a7r3_log_str("HEVC_PB_ARMED=0x1\n");

    while (!a7r3_file_exists(QUIT_PATH))
        a7r3_nanosleep_ms(100u);

    *g_got_slot = g_orig_got_val;
    a7r3_dsb();
    if (g_setpb_armed) {
        *g_setpb_slot = (void *)(uintptr_t)g_orig_setpb;
        a7r3_dsb();
        a7r3_sys3(A7R3_SYS_MPROTECT, (long)g_vt_page, 4096L, 5L);
    }

    a7r3_log_hex("HEVC_PB_TOTAL_BK=", (unsigned long)g_bk_hits);
    a7r3_log_hex("HEVC_PB_OTHER_BK=", (unsigned long)g_other_hits);
    a7r3_log_hex("HEVC_PB_TOTAL_SETPB=", (unsigned long)g_setpb_hits);
    a7r3_log_str("HEVC_PB_RESTORED=0x1\n");
    a7r3_log_str("HEVC_PB_QUIT\n");
    return NULL;
}

__attribute__((constructor, visibility("default")))
void hevc_pb_init(void)
{
    static int started;
    unsigned long tid = 0;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;
    int (*volatile pdetach)(unsigned long) = pthread_detach;

    if (started || !a7r3_comm_is_im())
        return;
    started = 1;
    if (pcreate && pcreate(&tid, NULL, hevc_pb_worker, NULL) == 0) {
        if (pdetach && tid)
            pdetach(tid);
    }
}
