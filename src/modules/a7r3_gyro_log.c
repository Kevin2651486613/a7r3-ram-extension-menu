#include "a7r3_gyro_log.h"
#include "a7r3_agyr_fmt.h"
#include "a7r3_sys.h"

/* Verified A7R3 FW 3.10 physical addresses (strictly linear cached pread64 on O_RDONLY /dev/mem) */
#define PA_BNB1                 0x040C35F0u /* +0x5A/+0x5C/+0x5E = BE s16 3-axis accel */
#define PA_BNB3                 0x040C36F0u /* +0x0C/+0x0E fine gyro, +0x18/+0x1A IBIS Hall P/Y */
#define PA_CAM_CTX              0x045F7FF0u /* +0x20 mov_size, +0x24 frate, +0x1E4 eff_apsc, +0x820 ss_mov */
#define PA_GYRO_RING            0x0460C780u /* u16 LE widx; +8 + slot*20: gx, gy, gz, flen_mm */
#define PA_FLEN_01MM            0x046117AEu /* u16 LE live electronic focal length in 0.1 mm */
#define PA_LENS_STR             0x04655C81u /* NUL-terminated live EXIF LensModel ASCII string */

#define GYRO_SYS_PREAD64        180L
#define GYRO_SYS_CLOCK_GET      263L
#define GYRO_CLOCK_MONO         1L
#define ROLL_SAT_THRESH         32000

/* Verified A7R3 FW 3.10 viewUnified2.so offsets (movie recording state) */
#define VU2_IS_MOVIE_REC_REAL   0x002e09ffUL
#define VU2_PLT_PLIST_CTOR      0x001584e8UL
#define VU2_PLT_GET_MODEL_INFO  0x001592a8UL
#define VU2_PLT_PLIST_DTOR      0x00157df4UL
#define VU2_PLIST_FIND          0x0015ca35UL
#define VU2_PLT_MODEL_ID_INST   0x001545c0UL
#define VU2_PLT_GET_MOVIE_MODEL 0x0015868cUL

/* Verified A7R3 FW 3.10 libInfraFsys.so & libInfraMediaCommon.so offsets */
#define FSYS_GET_DRV_FROM_PATH  0x00016af1UL
#define FSYS_GET_DEV_MUTEX_ID   0x00016a11UL
#define FSYS_UNLOCK_DEVICE      0x00024f09UL
#define FSYS_SET_CONTEXT        0x0002501dUL
#define FSYS_GET_MOUNT_DRIVES   0x00017d71UL
#define FSYS_PRFILE_FSFIRST     0x0002033dUL
#define FSYS_PRFILE_FSNEXT      0x00020531UL
#define FSYS_PF2_FOPEN          0x0002cb85UL
#define FSYS_PF2_FWRITE         0x0002cd75UL
#define FSYS_PF2_FSYNC          0x0002cd55UL
#define FSYS_PF2_MKDIR          0x0002cf71UL
#define FSYS_PF2_FCLOSE         0x0002c9f9UL

#define MC_TNTFS_MKDIR          0x0001a0a1UL
#define MC_TNTFS_OPENDIR        0x0001a2b1UL
#define MC_TNTFS_CLOSEDIR       0x0001a3b5UL
#define MC_TNTFS_READDIR        0x0001a471UL
#define MC_TNTFS_FOPEN          0x0001aa89UL
#define MC_TNTFS_FCLOSE         0x0001abb1UL
#define MC_TNTFS_FWRITE         0x0001ad51UL
#define MC_TNTFS_FSYNC_STREAM   0x0001aef5UL

#define GYRO_MAP_PRIVATE        0x02
#define GYRO_MAP_ANONYMOUS      0x20

/* ~41.6 minutes @ 60 Hz = 150,000 samples (~5.72 MiB anonymous RAM, mapped lazily only when enabled) */
#define MAX_REC_SAMPLES         150000u
#define PREROLL_SAMPLES         30u         /* 0.50 s pre-roll before rec flag rises */
#define POSTROLL_SAMPLES        30u         /* 0.50 s post-roll after rec flag drops */
#define STILL_WIN               30u         /* 0.50 s stillness window for bias adaptation */
#define WRITE_CHUNK_CAP         8192u

#define STATE_IDLE              0
#define STATE_RECORDING         1
#define STATE_POSTROLL          2

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*fn)(void *), void *arg)
    __attribute__((weak));

typedef int (*is_movie_rec_fn)(void *self, void *view);
typedef void (*plist_ctor_fn)(void *plist, unsigned int cap);
typedef void (*plist_dtor_fn)(void *plist);
typedef int (*get_model_info_fn)(const char *topic, int prop_id, void *out_plist,
                                 const void *in_plist);
typedef const void *(*plist_find_fn)(void *plist, unsigned int key);
typedef void *(*model_id_inst_fn)(void);
typedef const char *(*get_movie_model_fn)(void *inst);

typedef int (*fsys_get_drv_fn)(const char *path, void **out_drv);
typedef int (*fsys_get_mutex_fn)(void *mutex_obj);
typedef void (*fsys_unlock_dev_fn)(int mutex_id);
typedef void (*fsys_set_ctx_fn)(void *ctx);
typedef unsigned (*fsys_get_mount_drives_fn)(void);
typedef int (*prfile_fsfirst_fn)(void *drv, const char *pattern, uint8_t attr, void *find_info);
typedef int (*prfile_fsnext_fn)(void *drv, void *find_info);
typedef void *(*pf2_fopen_fn)(const char *path, const char *mode);
typedef uint32_t (*pf2_fwrite_fn)(const void *buf, uint32_t sz, uint32_t cnt, void *fp);
typedef int (*pf2_fsync_fn)(void *fp);
typedef int (*pf2_mkdir_fn)(const char *path);
typedef int (*pf2_fclose_fn)(void *fp);
typedef void *(*tntfs_fopen_fn)(const char *path, const char *mode);
typedef int (*tntfs_fwrite_fn)(void *fp, const void *buf, int len);
typedef int (*tntfs_fsync_fn)(void *fp);
typedef int (*tntfs_mkdir_fn)(const char *path, int mode);
typedef int (*tntfs_fclose_fn)(void *fp);
typedef void *(*tntfs_opendir_fn)(const char *path);
typedef const void *(*tntfs_readdir_fn)(void *dir);
typedef int (*tntfs_closedir_fn)(void *dir);

struct clip_meta {
    char lens_name[48];
    uint64_t start_mono_us;
    uint32_t fl10;          /* focal length in 0.1 mm (e.g. 350 = 35.0 mm) */
    uint32_t fl10_min;
    uint32_t fl10_max;
    uint32_t mov_size;      /* 4 = 4K (3840x2160), else 1080p (1920x1080) */
    uint32_t frate_req;
    uint16_t manual_flen_mm;
    uint8_t is_apsc;        /* 0 = Full-Frame, 1 = Super35 / APS-C */
    uint8_t ibis_on;        /* 0 = SteadyShot OFF, 1 = ON */
};

static volatile int g_installed;
static volatile int g_ready;
static volatile int g_enabled;
static volatile int g_stop;
static volatile int g_thread_running;
static volatile unsigned g_wake_seq;

static is_movie_rec_fn g_is_movie_rec;
static plist_ctor_fn g_plist_ctor;
static plist_dtor_fn g_plist_dtor;
static get_model_info_fn g_get_model_info;
static plist_find_fn g_plist_find;
static model_id_inst_fn g_model_id_inst;
static get_movie_model_fn g_get_movie_model;
static int g_rec_api_ready;
static int g_m00b_ready;

static fsys_get_drv_fn g_fsys_get_drv;
static fsys_get_mutex_fn g_fsys_get_mutex;
static fsys_unlock_dev_fn g_fsys_unlock_dev;
static fsys_set_ctx_fn g_fsys_set_ctx;
static fsys_get_mount_drives_fn g_fsys_mount_drives;
static prfile_fsfirst_fn g_prfile_fsfirst;
static prfile_fsnext_fn g_prfile_fsnext;
static pf2_fopen_fn g_pf2_fopen;
static pf2_fwrite_fn g_pf2_fwrite;
static pf2_fsync_fn g_pf2_fsync;
static pf2_mkdir_fn g_pf2_mkdir;
static pf2_fclose_fn g_pf2_fclose;
static tntfs_fopen_fn g_tntfs_fopen;
static tntfs_fwrite_fn g_tntfs_fwrite;
static tntfs_fsync_fn g_tntfs_fsync;
static tntfs_mkdir_fn g_tntfs_mkdir;
static tntfs_fclose_fn g_tntfs_fclose;
static tntfs_opendir_fn g_tntfs_opendir;
static tntfs_readdir_fn g_tntfs_readdir;
static tntfs_closedir_fn g_tntfs_closedir;
static int g_fsys_ready;

static uint8_t g_find_info[2112] __attribute__((aligned(8)));
static char g_chunk_buf[WRITE_CHUNK_CAP];
static agyr_sample_t g_preroll[PREROLL_SAMPLES];

/* Dynamic Q8 zero-bias initialized to verified A7R3 resting baseline */
static int32_t g_bx_q8 = -6651;   /* -25.98 * 256 */
static int32_t g_by_q8 =  7447;   /* +29.09 * 256 */
static int32_t g_bz_q8 = 488172;  /* +1906.92 * 256 */

static int32_t g_st_cnt;
static int32_t g_st_sx, g_st_sy, g_st_sz;
static int16_t g_st_minx, g_st_maxx, g_st_miny, g_st_maxy, g_st_minz, g_st_maxz;
static unsigned g_fallback_seq = 1u;

static void wake_worker(void)
{
    g_wake_seq++;
    a7r3_dsb();
    a7r3_futex_wake(&g_wake_seq);
}

static void mem_zero(void *dst, unsigned n)
{
    uint8_t *p = (uint8_t *)dst;
    unsigned i;
    for (i = 0; i < n; i++)
        p[i] = 0u;
}

/* Linear cached /dev/mem pread64 (avoids Linux 3.0.27 O_SYNC writecombine divergence) */
static long devmem_pread(int fd, uint32_t pa, void *buf, uint32_t len)
{
    register long r7 __asm__("r7") = GYRO_SYS_PREAD64;
    register long r0 __asm__("r0") = (long)fd;
    register long r1 __asm__("r1") = (long)buf;
    register long r2 __asm__("r2") = (long)len;
    register long r3 __asm__("r3") = 0;
    register long r4 __asm__("r4") = (long)pa;
    register long r5 __asm__("r5") = 0;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1), "r"(r2), "r"(r3), "r"(r4), "r"(r5) : "memory");
    return r0;
}

static uint64_t now_mono_us(void)
{
    struct { int32_t sec; int32_t nsec; } ts = {0, 0};
    register long r7 __asm__("r7") = GYRO_SYS_CLOCK_GET;
    register long r0 __asm__("r0") = GYRO_CLOCK_MONO;
    register long r1 __asm__("r1") = (long)&ts;
    uint32_t us_part = 0u;
    uint32_t ns;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r7), "r"(r1) : "memory");
    ns = (ts.nsec > 0) ? (uint32_t)ts.nsec : 0u;
    while (ns >= 100000000u) { ns -= 100000000u; us_part += 100000u; }
    while (ns >= 10000000u)  { ns -= 10000000u;  us_part += 10000u;  }
    while (ns >= 1000000u)   { ns -= 1000000u;   us_part += 1000u;   }
    while (ns >= 100000u)    { ns -= 100000u;    us_part += 100u;    }
    while (ns >= 10000u)     { ns -= 10000u;     us_part += 10u;     }
    while (ns >= 1000u)      { ns -= 1000u;      us_part += 1u;      }
    return ((uint64_t)(uint32_t)ts.sec) * 1000000ULL + (uint64_t)us_part;
}

static int16_t rd_be16(const uint8_t *p, uint32_t off)
{
    return (int16_t)(((uint16_t)p[off] << 8) | p[off + 1u]);
}

static uint16_t rd_be_u16(const uint8_t *p, uint32_t off)
{
    return (uint16_t)(((uint16_t)p[off] << 8) | p[off + 1u]);
}

static int16_t rd_le16(const uint8_t *p, uint32_t off)
{
    return (int16_t)(p[off] | ((uint16_t)p[off + 1u] << 8));
}

static uint32_t rd_le32(const uint8_t *p, uint32_t off)
{
    return (uint32_t)p[off] |
           ((uint32_t)p[off + 1u] << 8) |
           ((uint32_t)p[off + 2u] << 16) |
           ((uint32_t)p[off + 3u] << 24);
}

static int16_t hall_be_to_s16(uint16_t be_u16)
{
    return (int16_t)((int32_t)be_u16 - 32768);
}

/* Freestanding 32-bit unsigned division (zero libgcc __aeabi_uidiv) */
static uint32_t u32_div(uint32_t num, uint32_t den, uint32_t *out_rem)
{
    uint32_t q = 0u;
    uint32_t r = 0u;
    int i;
    if (den == 0u) {
        if (out_rem) *out_rem = 0u;
        return 0u;
    }
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((num >> (unsigned)i) & 1u);
        if (r >= den) {
            r -= den;
            q |= (1u << (unsigned)i);
        }
    }
    if (out_rem) *out_rem = r;
    return q;
}

static char up_ch(char c)
{
    return (c >= 'a' && c <= 'z') ? (char)(c - ('a' - 'A')) : c;
}

static int parse_sony_clip_num(const char *name)
{
    int v = 0;
    int i;
    if (!name || up_ch(name[0]) != 'C')
        return -1;
    for (i = 1; i <= 4; i++) {
        char c = name[i];
        if (c < '0' || c > '9')
            return -1;
        v = v * 10 + (c - '0');
    }
    if (name[5] != '.' || up_ch(name[6]) != 'M' || up_ch(name[7]) != 'P' ||
        name[8] != '4' || name[9] != '\0')
        return -1;
    return v;
}

static unsigned fmt_str(char *dst, const char *s)
{
    unsigned n = 0;
    while (s[n]) {
        dst[n] = s[n];
        n++;
    }
    return n;
}

static unsigned fmt_u32(char *dst, uint32_t v)
{
    char b[12];
    unsigned k = 0, i;
    if (v == 0u) {
        dst[0] = '0';
        return 1u;
    }
    while (v) {
        uint32_t r = 0u;
        v = u32_div(v, 10u, &r);
        b[k++] = (char)('0' + r);
    }
    for (i = 0; i < k; i++)
        dst[i] = b[k - 1u - i];
    return k;
}

static unsigned fmt_i32(char *dst, int32_t v)
{
    if (v < 0) {
        dst[0] = '-';
        return 1u + fmt_u32(dst + 1, (uint32_t)(-v));
    }
    return fmt_u32(dst, (uint32_t)v);
}

static unsigned fmt_x10(char *dst, uint32_t val_x10)
{
    uint32_t rem = 0u;
    uint32_t ip = u32_div(val_x10, 10u, &rem);
    unsigned n = fmt_u32(dst, ip);
    dst[n++] = '.';
    dst[n++] = (char)('0' + rem);
    return n;
}

static unsigned fmt_x100(char *dst, uint32_t ip, uint32_t frac2)
{
    uint32_t d1 = 0u, d0 = 0u;
    unsigned n;
    if (frac2 >= 100u) {
        ip += 1u;
        frac2 -= 100u;
    }
    d1 = u32_div(frac2, 10u, &d0);
    n = fmt_u32(dst, ip);
    dst[n++] = '.';
    dst[n++] = (char)('0' + d1);
    dst[n++] = (char)('0' + d0);
    return n;
}

static void fmt_4digits(char *dst, int num)
{
    int d3 = 0, d2 = 0, d1 = 0, d0;
    if (num < 0) num = 0;
    if (num > 9999) num = 9999;
    while (num >= 1000) { num -= 1000; d3++; }
    while (num >= 100)  { num -= 100;  d2++; }
    while (num >= 10)   { num -= 10;   d1++; }
    d0 = num;
    dst[0] = (char)('0' + d3);
    dst[1] = (char)('0' + d2);
    dst[2] = (char)('0' + d1);
    dst[3] = (char)('0' + d0);
}

/* Read sanitized live EXIF lens model string from PA 0x04655C81 via pread64 */
static void read_live_lens_name(int mem_fd, char *out, unsigned cap)
{
    uint8_t raw[48];
    unsigned n = 0u;
    if (!out || cap < 16u)
        return;
    out[0] = '\0';
    if (devmem_pread(mem_fd, PA_LENS_STR, raw, sizeof(raw)) == (long)sizeof(raw)) {
        unsigned i;
        unsigned lim = (cap - 1u < sizeof(raw)) ? (cap - 1u) : (unsigned)sizeof(raw);
        for (i = 0u; i < lim; i++) {
            uint8_t c = raw[i];
            if (c == 0u)
                break;
            if (c < 0x20u || c > 0x7Eu) {
                n = 0u;
                break;
            }
            if (c == '"' || c == '\\' || c == ',')
                c = ' ';
            out[n++] = (char)c;
        }
        while (n > 0u && out[n - 1u] == ' ')
            n--;
        out[n] = '\0';
    }
    if (n < 2u) {
        unsigned k = fmt_str(out, "Manual Lens");
        out[k] = '\0';
    }
}

static uint16_t read_manual_flen_mm(int mem_fd)
{
    uint8_t b[2];
    if (devmem_pread(mem_fd, PA_CAM_CTX + 0x828u, b, 2u) == 2L) {
        uint16_t mfl = (uint16_t)rd_le16(b, 0u);
        if (mfl >= 8u && mfl <= 1200u)
            return mfl;
    }
    if (devmem_pread(mem_fd, PA_CAM_CTX + 0x810u, b, 2u) == 2L) {
        uint16_t mfl = (uint16_t)rd_le16(b, 0u);
        if (mfl >= 8u && mfl <= 1200u)
            return mfl;
    }
    return 0u;
}

static uint32_t read_live_fl10(int mem_fd, uint16_t ring_flen_mm, uint16_t manual_flen_mm)
{
    uint8_t fl[2];
    if (devmem_pread(mem_fd, PA_FLEN_01MM, fl, 2u) == 2L) {
        uint16_t v = (uint16_t)rd_le16(fl, 0u);
        if (v >= 50u && v <= 12000u)
            return (uint32_t)v;
    }
    if (ring_flen_mm >= 5u && ring_flen_mm <= 1200u)
        return (uint32_t)ring_flen_mm * 10u;
    if (manual_flen_mm >= 8u && manual_flen_mm <= 1200u)
        return (uint32_t)manual_flen_mm * 10u;
    return 0u;
}

static void capture_clip_meta_start(int mem_fd, uint16_t ring_flen_mm, struct clip_meta *m)
{
    uint8_t ctx_head[40];
    uint8_t ctx_apsc[4];
    uint8_t ctx_ss[4];
    uint32_t fl10;

    mem_zero(m, sizeof(*m));
    m->start_mono_us = now_mono_us();
    read_live_lens_name(mem_fd, m->lens_name, sizeof(m->lens_name));
    if (devmem_pread(mem_fd, PA_CAM_CTX, ctx_head, sizeof(ctx_head)) == (long)sizeof(ctx_head)) {
        m->mov_size  = rd_le32(ctx_head, 0x20u);
        m->frate_req = rd_le32(ctx_head, 0x24u);
    } else {
        m->mov_size  = 4u;
    }
    if (devmem_pread(mem_fd, PA_CAM_CTX + 0x1E4u, ctx_apsc, 4u) == 4L)
        m->is_apsc = ctx_apsc[0] ? 1u : 0u;
    if (devmem_pread(mem_fd, PA_CAM_CTX + 0x820u, ctx_ss, 4u) == 4L)
        m->ibis_on = (rd_le32(ctx_ss, 0u) != 0u) ? 1u : 0u;
    m->manual_flen_mm = read_manual_flen_mm(mem_fd);

    fl10 = read_live_fl10(mem_fd, ring_flen_mm, m->manual_flen_mm);
    m->fl10 = fl10;
    m->fl10_min = fl10;
    m->fl10_max = fl10;
}

static uint32_t calc_readout_x10(const struct clip_meta *m)
{
    int is_4k = (m->mov_size == 4u);
    if (is_4k)
        return m->is_apsc ? 160u : 245u;
    return m->is_apsc ? 61u : 136u;
}

static void resolve_sony_apis(void)
{
    a7r3_maps_reload();

    if (!g_rec_api_ready) {
        unsigned long vu2 = a7r3_mod_base("viewUnified2.so");
        if (vu2) {
            const uint16_t *p_rec = (const uint16_t *)(vu2 + (VU2_IS_MOVIE_REC_REAL & ~1UL));
            if (a7r3_pm_readable(p_rec, 8u) &&
                p_rec[0] == 0xb580u && p_rec[1] == 0x2216u && p_rec[3] == 0x2303u) {
                g_is_movie_rec = (is_movie_rec_fn)(uintptr_t)(vu2 + VU2_IS_MOVIE_REC_REAL);
                g_rec_api_ready = 1;
            }
            {
                const uint32_t *p_ctor = (const uint32_t *)(vu2 + VU2_PLT_PLIST_CTOR);
                const uint32_t *p_info = (const uint32_t *)(vu2 + VU2_PLT_GET_MODEL_INFO);
                const uint32_t *p_dtor = (const uint32_t *)(vu2 + VU2_PLT_PLIST_DTOR);
                const uint16_t *p_find = (const uint16_t *)(vu2 + (VU2_PLIST_FIND & ~1UL));
                const uint32_t *p_inst = (const uint32_t *)(vu2 + VU2_PLT_MODEL_ID_INST);
                const uint32_t *p_mod  = (const uint32_t *)(vu2 + VU2_PLT_GET_MOVIE_MODEL);
                if (a7r3_pm_readable(p_ctor, 4u) && *p_ctor == 0xe28fc607u &&
                    a7r3_pm_readable(p_info, 4u) && *p_info == 0xe28fc607u &&
                    a7r3_pm_readable(p_dtor, 4u) && *p_dtor == 0xe28fc607u &&
                    a7r3_pm_readable(p_inst, 4u) && *p_inst == 0xe28fc607u &&
                    a7r3_pm_readable(p_mod,  4u) && *p_mod  == 0xe28fc607u &&
                    a7r3_pm_readable(p_find, 6u) &&
                    p_find[0] == 0xb580u && p_find[1] == 0x2201u && p_find[2] == 0xaf00u) {
                    g_plist_ctor      = (plist_ctor_fn)(uintptr_t)(vu2 + VU2_PLT_PLIST_CTOR);
                    g_get_model_info  = (get_model_info_fn)(uintptr_t)(vu2 + VU2_PLT_GET_MODEL_INFO);
                    g_plist_dtor      = (plist_dtor_fn)(uintptr_t)(vu2 + VU2_PLT_PLIST_DTOR);
                    g_plist_find      = (plist_find_fn)(uintptr_t)(vu2 + VU2_PLIST_FIND);
                    g_model_id_inst   = (model_id_inst_fn)(uintptr_t)(vu2 + VU2_PLT_MODEL_ID_INST);
                    g_get_movie_model = (get_movie_model_fn)(uintptr_t)(vu2 + VU2_PLT_GET_MOVIE_MODEL);
                    g_m00b_ready = 1;
                }
            }
        }
    }

    if (!g_fsys_ready) {
        unsigned long fsys = a7r3_mod_base("/libInfraFsys.so");
        unsigned long mc   = a7r3_mod_base("/libInfraMediaCommon.so");
        if (fsys && mc) {
            g_fsys_get_drv      = (fsys_get_drv_fn)(uintptr_t)(fsys + FSYS_GET_DRV_FROM_PATH);
            g_fsys_get_mutex    = (fsys_get_mutex_fn)(uintptr_t)(fsys + FSYS_GET_DEV_MUTEX_ID);
            g_fsys_unlock_dev   = (fsys_unlock_dev_fn)(uintptr_t)(fsys + FSYS_UNLOCK_DEVICE);
            g_fsys_set_ctx      = (fsys_set_ctx_fn)(uintptr_t)(fsys + FSYS_SET_CONTEXT);
            g_fsys_mount_drives = (fsys_get_mount_drives_fn)(uintptr_t)(fsys + FSYS_GET_MOUNT_DRIVES);
            g_prfile_fsfirst    = (prfile_fsfirst_fn)(uintptr_t)(fsys + FSYS_PRFILE_FSFIRST);
            g_prfile_fsnext     = (prfile_fsnext_fn)(uintptr_t)(fsys + FSYS_PRFILE_FSNEXT);
            g_pf2_fopen         = (pf2_fopen_fn)(uintptr_t)(fsys + FSYS_PF2_FOPEN);
            g_pf2_fwrite        = (pf2_fwrite_fn)(uintptr_t)(fsys + FSYS_PF2_FWRITE);
            g_pf2_fsync         = (pf2_fsync_fn)(uintptr_t)(fsys + FSYS_PF2_FSYNC);
            g_pf2_mkdir         = (pf2_mkdir_fn)(uintptr_t)(fsys + FSYS_PF2_MKDIR);
            g_pf2_fclose        = (pf2_fclose_fn)(uintptr_t)(fsys + FSYS_PF2_FCLOSE);

            g_tntfs_fopen    = (tntfs_fopen_fn)(uintptr_t)(mc + MC_TNTFS_FOPEN);
            g_tntfs_fwrite   = (tntfs_fwrite_fn)(uintptr_t)(mc + MC_TNTFS_FWRITE);
            g_tntfs_fsync    = (tntfs_fsync_fn)(uintptr_t)(mc + MC_TNTFS_FSYNC_STREAM);
            g_tntfs_mkdir    = (tntfs_mkdir_fn)(uintptr_t)(mc + MC_TNTFS_MKDIR);
            g_tntfs_fclose   = (tntfs_fclose_fn)(uintptr_t)(mc + MC_TNTFS_FCLOSE);
            g_tntfs_opendir  = (tntfs_opendir_fn)(uintptr_t)(mc + MC_TNTFS_OPENDIR);
            g_tntfs_readdir  = (tntfs_readdir_fn)(uintptr_t)(mc + MC_TNTFS_READDIR);
            g_tntfs_closedir = (tntfs_closedir_fn)(uintptr_t)(mc + MC_TNTFS_CLOSEDIR);

            g_fsys_ready = 1;
        }
    }
}

static int query_is_recording(void)
{
    int inh;
    if (!g_rec_api_ready || !g_is_movie_rec)
        return 0;
    inh = g_is_movie_rec(NULL, NULL) ? 1 : 0;
    if (!inh)
        return 0;
    if (g_m00b_ready) {
        uint32_t plist[8];
        void *inst = g_model_id_inst();
        const char *mid;
        int st = -1;
        int i;
        if (!inst)
            return 0;
        mid = g_get_movie_model(inst);
        if (!mid)
            return 0;
        for (i = 0; i < 8; i++)
            plist[i] = 0u;
        g_plist_ctor(plist, 0u);
        if (g_get_model_info(mid, 0x01, plist, NULL)) {
            const void *item = g_plist_find(plist, 0x101u);
            if (item)
                st = *(const int *)((const uint8_t *)item + 0x10);
        }
        g_plist_dtor(plist);
        return (st == 1 || st == 2) ? 1 : 0;
    }
    return 1;
}

static int acquire_sd_drive(char drive, void **out_drv, int *out_mutex, uint8_t *out_fstype)
{
    char drv_root[4];
    void *drv = NULL;
    int rc, mutex_id;
    const uint32_t *state_ptr;
    const char *dev_name;

    drv_root[0] = drive;
    drv_root[1] = ':';
    drv_root[2] = '\\';
    drv_root[3] = '\0';

    rc = g_fsys_get_drv(drv_root, &drv);
    if (rc != 0 || !drv)
        return -1;

    mutex_id = g_fsys_get_mutex((uint8_t *)drv + 0x954);
    state_ptr = *(const uint32_t *const *)((const uint8_t *)drv + 0x135c);
    if (!state_ptr || !a7r3_pm_readable(state_ptr, 4u) || ((*state_ptr) & 0x140u) != 0u) {
        g_fsys_unlock_dev(mutex_id);
        return -1;
    }

    /* STRICT SAFETY GUARD: only allow /dev/mmc* SD cards, never internal /dev/nflash* */
    dev_name = (const char *)drv + 0x954;
    if (!a7r3_pm_readable(dev_name, 8u) || !a7r3_bytes_eq(dev_name, "/dev/mmc", 8u)) {
        g_fsys_unlock_dev(mutex_id);
        return -1;
    }

    *out_drv = drv;
    *out_mutex = mutex_id;
    *out_fstype = *((const uint8_t *)drv + 0x920);
    return 0;
}

static int find_max_clip_num_locked(char drive, void *drv, uint8_t fs_type)
{
    int max_num = -1;
    if (fs_type != 0x10u) {
        char pf = *((const char *)drv + 0x0a);
        void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
        char pat[40];
        int rc;
        if (pf < 'A' || pf > 'Z')
            pf = drive;
        if (!g_fsys_set_ctx || !g_prfile_fsfirst || !g_prfile_fsnext)
            return -1;
        g_fsys_set_ctx(ctx);
        pat[0] = pf; pat[1] = ':'; pat[2] = '\\';
        fmt_str(pat + 3, "PRIVATE\\M4ROOT\\CLIP\\*");
        pat[24] = '\0';
        if (a7r3_pm_writable((uint8_t *)drv + 0x254, 1u))
            ((uint8_t *)drv)[0x254] = 0u;
        mem_zero(g_find_info, sizeof(g_find_info));
        rc = g_prfile_fsfirst(drv, pat, 0x80u, g_find_info);
        while (rc == 0) {
            const char *fname = *(const char *const *)g_find_info;
            uint8_t attr = g_find_info[0x26];
            if (fname && a7r3_pm_readable(fname, 10u) && !(attr & 0x10u)) {
                int num = parse_sony_clip_num(fname);
                if (num > max_num)
                    max_num = num;
            }
            rc = g_prfile_fsnext(drv, g_find_info);
        }
    } else if (g_tntfs_opendir && g_tntfs_readdir && g_tntfs_closedir) {
        char dpath[40];
        void *dir;
        dpath[0] = drive; dpath[1] = ':'; dpath[2] = '\\';
        fmt_str(dpath + 3, "PRIVATE\\M4ROOT\\CLIP");
        dpath[22] = '\0';
        dir = g_tntfs_opendir(dpath);
        if (dir) {
            for (;;) {
                const uint8_t *ent = (const uint8_t *)g_tntfs_readdir(dir);
                if (!ent || !a7r3_pm_readable(ent, 0x1du))
                    break;
                if (ent[0x12] != 4u) {
                    int num = parse_sony_clip_num((const char *)(ent + 0x13));
                    if (num > max_num)
                        max_num = num;
                }
            }
            g_tntfs_closedir(dir);
        }
    }
    return max_num;
}

static int flush_chunk(uint8_t fs_type, void *fp, const char *buf, unsigned len)
{
    unsigned done = 0u;
    while (done < len) {
        if (fs_type != 0x10u) {
            uint32_t wr = g_pf2_fwrite(buf + done, 1u, len - done, fp);
            if (wr == 0u)
                return -1;
            done += wr;
        } else {
            int wr = g_tntfs_fwrite(fp, buf + done, (int)(len - done));
            if (wr <= 0)
                return -1;
            done += (unsigned)wr;
        }
    }
    return 0;
}

static void save_gyroflow_preset_locked(char drv_ch, uint8_t fs_type,
                                        const char *stem5, const struct clip_meta *meta)
{
    char ppath[48];
    void *fp = NULL;
    unsigned pos = 0u;
    uint32_t fl10 = meta->fl10 ? meta->fl10 : 500u;
    uint32_t is_4k = (meta->mov_size == 4u) ? 1u : 0u;
    uint32_t vw = is_4k ? 3840u : 1920u;
    uint32_t vh = is_4k ? 2160u : 1080u;
    uint32_t cx = vw >> 1;
    uint32_t cy = vh >> 1;
    uint32_t sensor_w_x10 = meta->is_apsc ? 235u : 359u;
    uint32_t readout_x10 = calc_readout_x10(meta);
    uint32_t num = fl10 * vw;
    uint32_t rem = 0u;
    uint32_t fx_int = u32_div(num, sensor_w_x10, &rem);
    uint32_t fx_frac = u32_div(rem * 100u + (sensor_w_x10 >> 1), sensor_w_x10, NULL);

    ppath[0] = drv_ch; ppath[1] = ':'; ppath[2] = '\\';
    pos = 3u;
    pos += fmt_str(ppath + pos, "GYRO\\");
    pos += fmt_str(ppath + pos, stem5);
    pos += fmt_str(ppath + pos, ".gyroflow");
    ppath[pos] = '\0';

    if (fs_type != 0x10u)
        fp = g_pf2_fopen(ppath, "w");
    else
        fp = g_tntfs_fopen(ppath, "w+");
    if (!fp)
        return;

    pos = 0u;
    pos += fmt_str(g_chunk_buf + pos, "{\n  \"title\": \"Gyroflow data file\",\n  \"version\": 4,\n  \"calibration_data\": {\n    \"name\": \"Sony ILCE-7RM3 | ");
    pos += fmt_str(g_chunk_buf + pos, meta->lens_name);
    pos += fmt_str(g_chunk_buf + pos, " | ");
    pos += fmt_x10(g_chunk_buf + pos, fl10);
    pos += fmt_str(g_chunk_buf + pos, meta->is_apsc ? "mm S35 " : "mm FF ");
    pos += fmt_str(g_chunk_buf + pos, is_4k ? "4K\",\n" : "1080p\",\n");
    pos += fmt_str(g_chunk_buf + pos, "    \"camera_brand\": \"Sony\",\n    \"camera_model\": \"ILCE-7RM3\",\n    \"lens_model\": \"");
    pos += fmt_str(g_chunk_buf + pos, meta->lens_name);
    pos += fmt_str(g_chunk_buf + pos, "\",\n    \"camera_setting\": \"");
    pos += fmt_str(g_chunk_buf + pos, meta->is_apsc ? "S35 " : "FF ");
    pos += fmt_str(g_chunk_buf + pos, is_4k ? "4K " : "1080p ");
    pos += fmt_x10(g_chunk_buf + pos, fl10);
    pos += fmt_str(g_chunk_buf + pos, meta->ibis_on ? "mm IBIS_ON\",\n" : "mm IBIS_OFF\",\n");
    pos += fmt_str(g_chunk_buf + pos, "    \"calib_dimension\": {\"w\": ");
    pos += fmt_u32(g_chunk_buf + pos, vw);
    pos += fmt_str(g_chunk_buf + pos, ", \"h\": ");
    pos += fmt_u32(g_chunk_buf + pos, vh);
    pos += fmt_str(g_chunk_buf + pos, "},\n    \"orig_dimension\": {\"w\": ");
    pos += fmt_u32(g_chunk_buf + pos, vw);
    pos += fmt_str(g_chunk_buf + pos, ", \"h\": ");
    pos += fmt_u32(g_chunk_buf + pos, vh);
    pos += fmt_str(g_chunk_buf + pos, "},\n    \"frame_readout_time\": ");
    pos += fmt_x10(g_chunk_buf + pos, readout_x10);
    pos += fmt_str(g_chunk_buf + pos, ",\n    \"focal_length\": ");
    pos += fmt_x10(g_chunk_buf + pos, fl10);
    pos += fmt_str(g_chunk_buf + pos, ",\n    \"crop_factor\": ");
    pos += fmt_str(g_chunk_buf + pos, meta->is_apsc ? "1.53" : "1.0");
    pos += fmt_str(g_chunk_buf + pos, ",\n    \"fisheye_params\": {\n      \"camera_matrix\": [\n        [");
    pos += fmt_x100(g_chunk_buf + pos, fx_int, fx_frac);
    pos += fmt_str(g_chunk_buf + pos, ", 0.0, ");
    pos += fmt_u32(g_chunk_buf + pos, cx);
    pos += fmt_str(g_chunk_buf + pos, ".0],\n        [0.0, ");
    pos += fmt_x100(g_chunk_buf + pos, fx_int, fx_frac);
    pos += fmt_str(g_chunk_buf + pos, ", ");
    pos += fmt_u32(g_chunk_buf + pos, cy);
    pos += fmt_str(g_chunk_buf + pos, ".0],\n        [0.0, 0.0, 1.0]\n      ],\n      \"distortion_coeffs\": [0.0, 0.0, 0.0, 0.0]\n    }\n  },\n");
    pos += fmt_str(g_chunk_buf + pos, "  \"stabilization\": {\n    \"frame_readout_time\": ");
    pos += fmt_x10(g_chunk_buf + pos, readout_x10);
    pos += fmt_str(g_chunk_buf + pos, ",\n    \"frame_readout_direction\": \"TopToBottom\"\n  },\n");
    pos += fmt_str(g_chunk_buf + pos,
        "  \"synchronization\": {\n"
        "    \"do_autosync\": true,\n"
        "    \"auto_sync_points\": true,\n"
        "    \"max_sync_points\": 5,\n"
        "    \"initial_offset\": -0.5,\n"
        "    \"search_size\": 1.5,\n"
        "    \"time_per_syncpoint\": 1.5,\n"
        "    \"every_nth_frame\": 1,\n"
        "    \"of_method\": 2,\n"
        "    \"offset_method\": 3\n"
        "  }\n}\n");

    (void)flush_chunk(fs_type, fp, g_chunk_buf, pos);
    if (fs_type != 0x10u) {
        if (g_pf2_fsync)
            (void)g_pf2_fsync(fp);
        g_pf2_fclose(fp);
    } else {
        if (g_tntfs_fsync)
            (void)g_tntfs_fsync(fp);
        g_tntfs_fclose(fp);
    }
}

/* Write lossless binary \GYRO\Cxxxx.AGYR (128 B header + N x 40 B raw samples) */
static int save_agyr_locked(char drv_ch, uint8_t fs_type, const char *stem5,
                            const struct clip_meta *meta,
                            const agyr_sample_t *samples, uint32_t count)
{
    char apath[48];
    agyr_header_t hdr;
    void *fp = NULL;
    unsigned pos = 0u;
    uint32_t total_bytes = count * (uint32_t)sizeof(agyr_sample_t);
    const char *raw_ptr = (const char *)samples;
    uint32_t done = 0u;
    int err = 0;

    apath[0] = drv_ch; apath[1] = ':'; apath[2] = '\\';
    pos = 3u;
    pos += fmt_str(apath + pos, "GYRO\\");
    pos += fmt_str(apath + pos, stem5);
    pos += fmt_str(apath + pos, ".AGYR");
    apath[pos] = '\0';

    if (fs_type != 0x10u)
        fp = g_pf2_fopen(apath, "w");
    else
        fp = g_tntfs_fopen(apath, "w+");
    if (!fp)
        return -1;

    mem_zero(&hdr, sizeof(hdr));
    for (unsigned i = 0u; i < 8u; i++)
        hdr.magic[i] = AGYR_MAGIC_STR[i];
    hdr.version          = AGYR_VERSION;
    hdr.header_size      = AGYR_HEADER_SIZE;
    hdr.record_size      = AGYR_RECORD_SIZE;
    hdr.sample_rate_x100 = 6000u;
    hdr.start_mono_us    = count ? samples[0].monotonic_us : meta->start_mono_us;
    for (unsigned i = 0u; i < sizeof(hdr.lens_model) - 1u && meta->lens_name[i]; i++)
        hdr.lens_model[i] = meta->lens_name[i];
    hdr.mov_size_req     = (uint16_t)meta->mov_size;
    hdr.frate_req        = (uint16_t)meta->frate_req;
    hdr.eff_apsc         = (uint16_t)meta->is_apsc;
    hdr.ibis_movie       = (uint16_t)meta->ibis_on;
    hdr.manual_flen_mm   = meta->manual_flen_mm;
    hdr.flags            = AGYR_HDR_FLAG_HALL_LE | AGYR_HDR_FLAG_PREROLL | AGYR_HDR_FLAG_PREAD64;

    if (flush_chunk(fs_type, fp, (const char *)&hdr, (unsigned)sizeof(hdr)) != 0)
        err = -2;

    while (!err && done < total_bytes) {
        uint32_t step = total_bytes - done;
        if (step > WRITE_CHUNK_CAP)
            step = WRITE_CHUNK_CAP;
        if (flush_chunk(fs_type, fp, raw_ptr + done, (unsigned)step) != 0) {
            err = -3;
            break;
        }
        done += step;
    }

    if (fs_type != 0x10u) {
        if (g_pf2_fsync)
            (void)g_pf2_fsync(fp);
        g_pf2_fclose(fp);
    } else {
        if (g_tntfs_fsync)
            (void)g_tntfs_fsync(fp);
        g_tntfs_fclose(fp);
    }

    if (!err) {
        a7r3_log_str("SDK_GYRO_AGYR ");
        a7r3_log_str(apath);
        a7r3_log_hex(" BYTES=", (unsigned long)(sizeof(hdr) + total_bytes));
    } else {
        a7r3_log_hex("SDK_GYRO_AGYR_ERR=", (unsigned long)(-err));
    }
    return err;
}

static int save_recording_to_sd(const agyr_sample_t *samples, uint32_t count,
                                const struct clip_meta *meta)
{
    unsigned drives;
    int best_drive = -1;
    int best_clip = -1;
    int first_mmc_drive = -1;
    int i;
    char drv_ch, eff_ch;
    void *drv = NULL;
    int mutex_id = 0;
    uint8_t fs_type = 0;
    char stem[8];
    char fname[24];
    char dpath[24];
    char fpath[48];
    void *fp = NULL;
    unsigned pos = 0u;
    uint32_t t_us = 0u;
    uint32_t t_frac = 0u;
    uint32_t readout_x10 = calc_readout_x10(meta);
    int err = 0;
    int32_t bx_q8 = g_bx_q8;
    int32_t by_q8 = g_by_q8;
    int32_t bz_q8 = g_bz_q8;

    if (!g_fsys_ready || count == 0u)
        return -1;

    drives = g_fsys_mount_drives();
    for (i = 0; i < 26; i++) {
        void *d = NULL;
        int mid = 0;
        uint8_t ft = 0;
        int clip;
        if (!(drives & (1u << (unsigned)i)))
            continue;
        if (acquire_sd_drive((char)('A' + i), &d, &mid, &ft) != 0)
            continue;
        if (first_mmc_drive < 0)
            first_mmc_drive = i;
        clip = find_max_clip_num_locked((char)('A' + i), d, ft);
        g_fsys_unlock_dev(mid);
        if (clip > best_clip) {
            best_clip = clip;
            best_drive = i;
        }
    }

    if (best_drive < 0)
        best_drive = first_mmc_drive;
    if (best_drive < 0) {
        a7r3_log_str("SDK_GYRO_NO_SD\n");
        return -2;
    }

    drv_ch = (char)('A' + best_drive);
    if (best_clip >= 0) {
        stem[0] = 'C';
        fmt_4digits(stem + 1, best_clip);
    } else {
        stem[0] = 'G';
        fmt_4digits(stem + 1, (int)(g_fallback_seq++));
    }
    stem[5] = '\0';
    fmt_str(fname, stem);
    fmt_str(fname + 5, ".GCSV");
    fname[10] = '\0';

    if (acquire_sd_drive(drv_ch, &drv, &mutex_id, &fs_type) != 0)
        return -3;

    eff_ch = drv_ch;
    if (fs_type != 0x10u) {
        char pf = *((const char *)drv + 0x0a);
        void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
        if (pf >= 'A' && pf <= 'Z')
            eff_ch = pf;
        g_fsys_set_ctx(ctx);
        dpath[0] = eff_ch; dpath[1] = ':'; dpath[2] = '\\';
        fmt_str(dpath + 3, "GYRO"); dpath[7] = '\0';
        if (g_pf2_mkdir)
            (void)g_pf2_mkdir(dpath);
        fpath[0] = eff_ch; fpath[1] = ':'; fpath[2] = '\\';
        fmt_str(fpath + 3, "GYRO\\");
        fmt_str(fpath + 8, fname); fpath[18] = '\0';
        fp = g_pf2_fopen(fpath, "w");
    } else {
        dpath[0] = drv_ch; dpath[1] = ':'; dpath[2] = '\\';
        fmt_str(dpath + 3, "GYRO"); dpath[7] = '\0';
        if (g_tntfs_mkdir)
            (void)g_tntfs_mkdir(dpath, 0);
        fpath[0] = drv_ch; fpath[1] = ':'; fpath[2] = '\\';
        fmt_str(fpath + 3, "GYRO\\");
        fmt_str(fpath + 8, fname); fpath[18] = '\0';
        fp = g_tntfs_fopen(fpath, "w+");
    }

    if (!fp) {
        g_fsys_unlock_dev(mutex_id);
        a7r3_log_str("SDK_GYRO_FOPEN_FAIL\n");
        return -4;
    }

    pos += fmt_str(g_chunk_buf + pos,
        "GYROFLOW IMU LOG\n"
        "version,1.3\n"
        "id,sony_ilce_7rm3_fw310_bonobo60\n"
        "orientation,yxz\n"
        "frame_readout_time,");
    pos += fmt_x10(g_chunk_buf + pos, readout_x10);
    pos += fmt_str(g_chunk_buf + pos, "\nframe_readout_direction,0\nlens_model,");
    pos += fmt_str(g_chunk_buf + pos, meta->lens_name);
    pos += fmt_str(g_chunk_buf + pos, "\nfocal_length,");
    pos += fmt_x10(g_chunk_buf + pos, meta->fl10 ? meta->fl10 : 500u);
    pos += fmt_str(g_chunk_buf + pos, "\nnote,A7R3 ");
    pos += fmt_str(g_chunk_buf + pos, meta->is_apsc ? "S35 " : "FF ");
    pos += fmt_str(g_chunk_buf + pos, (meta->mov_size == 4u) ? "4K " : "1080p ");
    pos += fmt_x10(g_chunk_buf + pos, meta->fl10_min ? meta->fl10_min : (meta->fl10 ? meta->fl10 : 500u));
    if (meta->fl10_max > meta->fl10_min + 5u) {
        g_chunk_buf[pos++] = '-';
        pos += fmt_x10(g_chunk_buf + pos, meta->fl10_max);
    }
    pos += fmt_str(g_chunk_buf + pos, meta->ibis_on ? "mm IBIS_ON\n" : "mm IBIS_OFF\n");
    pos += fmt_str(g_chunk_buf + pos,
        "tscale,0.000001\n"
        "gscale,0.000100\n"
        "ascale,0.00006104\n"
        "t,gx,gy,gz,ax,ay,az\n");

    for (uint32_t k = 0; k < count; k++) {
        const agyr_sample_t *s = &samples[k];
        /*
         * Scale raw counts into uniform gscale = 0.000100 rad/s/cnt:
         *   Pitch/Yaw (0.001200 rad/s/cnt): x 12.00 -> (q8 * 12) >> 8
         *   Roll      (0.000394 rad/s/cnt): x  3.94 -> (q8 * 1009) >> 16
         */
        int32_t gx_q8 = ((int32_t)s->gx_c << 8) - bx_q8;
        int32_t gy_q8 = ((int32_t)s->gy_c << 8) - by_q8;
        int32_t gz_q8 = ((int32_t)s->gz   << 8) - bz_q8;
        int32_t ix = (gx_q8 * 12 + (gx_q8 >= 0 ? 128 : -128)) >> 8;
        int32_t iy = (gy_q8 * 12 + (gy_q8 >= 0 ? 128 : -128)) >> 8;
        int32_t iz = (gz_q8 * 1009 + (gz_q8 >= 0 ? 32768 : -32768)) >> 16;

        pos += fmt_u32(g_chunk_buf + pos, t_us);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, ix);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, iy);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, iz);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, (int32_t)s->ax);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, (int32_t)s->ay);
        g_chunk_buf[pos++] = ',';
        pos += fmt_i32(g_chunk_buf + pos, (int32_t)s->az);
        g_chunk_buf[pos++] = '\n';

        /* Exact 60.000000 Hz Bresenham step (+16666.6667 us) */
        t_us += 16666u;
        t_frac += 2u;
        if (t_frac >= 3u) {
            t_frac -= 3u;
            t_us += 1u;
        }

        if (pos + 96u >= WRITE_CHUNK_CAP) {
            if (flush_chunk(fs_type, fp, g_chunk_buf, pos) != 0) {
                err = -5;
                break;
            }
            pos = 0u;
        }
    }

    if (!err && pos > 0u) {
        if (flush_chunk(fs_type, fp, g_chunk_buf, pos) != 0)
            err = -6;
    }

    if (fs_type != 0x10u) {
        if (g_pf2_fsync)
            (void)g_pf2_fsync(fp);
        g_pf2_fclose(fp);
    } else {
        if (g_tntfs_fsync)
            (void)g_tntfs_fsync(fp);
        g_tntfs_fclose(fp);
    }

    if (!err) {
        (void)save_agyr_locked(eff_ch, fs_type, stem, meta, samples, count);
        save_gyroflow_preset_locked(eff_ch, fs_type, stem, meta);
    }

    g_fsys_unlock_dev(mutex_id);

    if (!err) {
        a7r3_log_str("SDK_GYRO_SAVED ");
        a7r3_log_str(fpath);
        a7r3_log_hex(" FL10=", meta->fl10);
        a7r3_log_hex(" N=", count);
    } else {
        a7r3_log_hex("SDK_GYRO_WRITE_ERR=", (unsigned long)(-err));
    }
    return err;
}

static void update_still_bias(int16_t gx, int16_t gy, int16_t gz)
{
    if (g_st_cnt == 0) {
        g_st_minx = g_st_maxx = gx;
        g_st_miny = g_st_maxy = gy;
        g_st_minz = g_st_maxz = gz;
        g_st_sx = gx; g_st_sy = gy; g_st_sz = gz;
        g_st_cnt = 1;
        return;
    }
    if (gx < g_st_minx) g_st_minx = gx;
    if (gx > g_st_maxx) g_st_maxx = gx;
    if (gy < g_st_miny) g_st_miny = gy;
    if (gy > g_st_maxy) g_st_maxy = gy;
    if (gz < g_st_minz) g_st_minz = gz;
    if (gz > g_st_maxz) g_st_maxz = gz;
    g_st_sx += gx;
    g_st_sy += gy;
    g_st_sz += gz;
    g_st_cnt++;

    if (g_st_maxx - g_st_minx > 6 || g_st_maxy - g_st_miny > 6 || g_st_maxz - g_st_minz > 28) {
        g_st_cnt = 0;
        return;
    }
    if (g_st_cnt >= (int32_t)STILL_WIN) {
        /* Q8 mean of 30 samples: (*256 / 30) ~= (*17476 >> 11) */
        int32_t mx_q8 = (g_st_sx * 17476) >> 11;
        int32_t my_q8 = (g_st_sy * 17476) >> 11;
        int32_t mz_q8 = (g_st_sz * 17476) >> 11;
        g_bx_q8 = (g_bx_q8 * 3 + mx_q8) >> 2;
        g_by_q8 = (g_by_q8 * 3 + my_q8) >> 2;
        g_bz_q8 = (g_bz_q8 * 3 + mz_q8) >> 2;
        g_st_cnt = 0;
    }
}

static void *gyro_log_worker(void *arg)
{
    int fd;
    uint8_t b1[96];
    uint8_t b3[96];
    uint8_t rg[328];
    uint8_t ctx_ss[4];
    agyr_sample_t *rec_buf = NULL;
    struct clip_meta meta;
    size_t rec_buf_bytes = (size_t)MAX_REC_SAMPLES * sizeof(agyr_sample_t);
    uint16_t last_w = 0u;
    uint16_t last_ring_fl = 0u;
    uint64_t last_slot_us = 0ULL;
    unsigned preroll_pos = 0u;
    unsigned preroll_fill = 0u;
    int state = STATE_IDLE;
    unsigned postroll_left = 0u;
    uint32_t rec_count = 0u;
    unsigned last_api_ms = 0u;
    unsigned last_rec_poll_ms = 0u;

    (void)arg;
    mem_zero(&meta, sizeof(meta));
    g_thread_running = 1;
    a7r3_dsb();

    fd = a7r3_open("/dev/mem", A7R3_O_RDONLY, 0);
    if (fd < 0) {
        a7r3_log_str("SDK_GYRO_ERR_DEVMEM\n");
        g_ready = 0;
        g_thread_running = 0;
        a7r3_dsb();
        return NULL;
    }

    if (devmem_pread(fd, PA_GYRO_RING, rg, sizeof(rg)) != (long)sizeof(rg)) {
        a7r3_log_str("SDK_GYRO_ERR_PREAD64\n");
        a7r3_close(fd);
        g_ready = 0;
        g_thread_running = 0;
        a7r3_dsb();
        return NULL;
    }

    while (!g_stop) {
        if (!g_enabled) {
            unsigned w;
            if (state != STATE_IDLE && rec_buf && rec_count > PREROLL_SAMPLES + 15u)
                (void)save_recording_to_sd(rec_buf, rec_count, &meta);
            state = STATE_IDLE;
            postroll_left = 0u;
            rec_count = 0u;
            preroll_pos = 0u;
            preroll_fill = 0u;
            last_slot_us = 0ULL;
            if (rec_buf) {
                a7r3_munmap(rec_buf, rec_buf_bytes);
                rec_buf = NULL;
            }
            w = g_wake_seq;
            a7r3_dsb();
            if (!g_stop && !g_enabled)
                a7r3_futex_wait(&g_wake_seq, w, 500u);
            continue;
        }

        if (!rec_buf) {
            rec_buf = (agyr_sample_t *)a7r3_mmap2(NULL, rec_buf_bytes,
                                                  A7R3_PROT_READ | A7R3_PROT_WRITE,
                                                  GYRO_MAP_PRIVATE | GYRO_MAP_ANONYMOUS, -1, 0u);
            if (!rec_buf || (unsigned long)rec_buf > 0xfffff000UL) {
                rec_buf = NULL;
                a7r3_log_str("SDK_GYRO_ERR_RECBUF\n");
                g_enabled = 0;
                continue;
            }
            if (devmem_pread(fd, PA_GYRO_RING, rg, 8u) == 8L)
                last_w = (uint16_t)rd_le16(rg, 0u) & 0xFu;
            last_slot_us = 0ULL;
            preroll_pos = 0u;
            preroll_fill = 0u;
            state = STATE_IDLE;
            rec_count = 0u;
        }

        {
            unsigned now = a7r3_now_ms();
            uint16_t cur_w;

            if ((!g_rec_api_ready || !g_fsys_ready) && (unsigned)(now - last_api_ms) >= 500u) {
                last_api_ms = now;
                resolve_sony_apis();
            }

            if (devmem_pread(fd, PA_GYRO_RING, rg, sizeof(rg)) == (long)sizeof(rg)) {
                cur_w = (uint16_t)rd_le16(rg, 0u) & 0xFu;
                if (cur_w != last_w) {
                    uint64_t sample_us = now_mono_us();
                    uint16_t steps = (uint16_t)((cur_w - last_w) & 0xFu);
                    int16_t ax = 0, ay = 0, az = 0;
                    int16_t gx_f = 0, gy_f = 0, hall_p = 0, hall_y = 0;
                    uint16_t base_flags = 0u;

                    if (devmem_pread(fd, PA_BNB1, b1, sizeof(b1)) == (long)sizeof(b1)) {
                        ax = rd_be16(b1, 0x5Au);
                        ay = rd_be16(b1, 0x5Cu);
                        az = rd_be16(b1, 0x5Eu);
                    }
                    if (devmem_pread(fd, PA_BNB3, b3, sizeof(b3)) == (long)sizeof(b3)) {
                        gx_f   = rd_be16(b3, 0x0Cu);
                        gy_f   = rd_be16(b3, 0x0Eu);
                        hall_p = hall_be_to_s16(rd_be_u16(b3, 0x18u));
                        hall_y = hall_be_to_s16(rd_be_u16(b3, 0x1Au));
                    }
                    if ((devmem_pread(fd, PA_CAM_CTX + 0x820u, ctx_ss, 4u) == 4L &&
                         rd_le32(ctx_ss, 0u) != 0u) ||
                        hall_p > 60 || hall_p < -60 || hall_y > 60 || hall_y < -60) {
                        base_flags |= AGYR_SMP_FLAG_IBIS_ON;
                    }
                    if (last_slot_us != 0ULL &&
                        (steps >= 15u || (sample_us - last_slot_us) > 250000ULL)) {
                        base_flags |= AGYR_SMP_FLAG_DROPPED;
                    }

                    for (uint16_t k = 1u; k <= steps; k++) {
                        uint16_t slot = (uint16_t)((last_w + k) & 0xFu);
                        uint32_t off = 8u + (uint32_t)slot * 20u;
                        agyr_sample_t s;
                        uint16_t flen_mm = (uint16_t)rd_le16(rg, off + 6u);
                        uint32_t cur_fl10;
                        uint64_t slot_us = sample_us - (uint64_t)(steps - k) * 16667ULL;

                        if (flen_mm != 0u)
                            last_ring_fl = flen_mm;
                        cur_fl10 = read_live_fl10(fd, flen_mm, meta.manual_flen_mm);

                        s.monotonic_us = slot_us;
                        s.widx         = slot;
                        s.flags        = base_flags;
                        s.gx_c         = rd_le16(rg, off);
                        s.gy_c         = rd_le16(rg, off + 2u);
                        s.gz           = rd_le16(rg, off + 4u);
                        if (s.gz >= ROLL_SAT_THRESH || s.gz <= -ROLL_SAT_THRESH)
                            s.flags |= AGYR_SMP_FLAG_ROLL_SAT;
                        s.gx_f         = gx_f;
                        s.gy_f         = gy_f;
                        s.ax           = ax;
                        s.ay           = ay;
                        s.az           = az;
                        s.hall_p       = hall_p;
                        s.hall_y       = hall_y;
                        s.flen_01mm    = (uint16_t)(cur_fl10 & 0xFFFFu);
                        s.hall_r       = 0u;
                        s.temp_raw     = 0u;
                        s.reserved     = 0u;

                        if (state == STATE_RECORDING || state == STATE_POSTROLL) {
                            if (rec_count < MAX_REC_SAMPLES)
                                rec_buf[rec_count++] = s;
                            if (state == STATE_RECORDING) {
                                if (base_flags & AGYR_SMP_FLAG_IBIS_ON)
                                    meta.ibis_on = 1u;
                                if (cur_fl10 != 0u) {
                                    if (meta.fl10 == 0u || rec_count == PREROLL_SAMPLES + 30u)
                                        meta.fl10 = cur_fl10;
                                    if (meta.fl10_min == 0u || cur_fl10 < meta.fl10_min)
                                        meta.fl10_min = cur_fl10;
                                    if (cur_fl10 > meta.fl10_max)
                                        meta.fl10_max = cur_fl10;
                                }
                            }
                            if (state == STATE_POSTROLL && postroll_left > 0u)
                                postroll_left--;
                        }
                        g_preroll[preroll_pos] = s;
                        preroll_pos++;
                        if (preroll_pos >= PREROLL_SAMPLES)
                            preroll_pos = 0u;
                        if (preroll_fill < PREROLL_SAMPLES)
                            preroll_fill++;
                        if (state == STATE_IDLE && flen_mm != 0u)
                            update_still_bias(s.gx_c, s.gy_c, s.gz);
                    }
                    last_w = cur_w;
                    last_slot_us = sample_us;
                }
            }

            if (state == STATE_POSTROLL && postroll_left == 0u) {
                state = STATE_IDLE;
                if (rec_count > PREROLL_SAMPLES + 15u) {
                    a7r3_nanosleep_ms(250u);
                    (void)save_recording_to_sd(rec_buf, rec_count, &meta);
                }
                rec_count = 0u;
                if (devmem_pread(fd, PA_GYRO_RING, rg, 8u) == 8L)
                    last_w = (uint16_t)rd_le16(rg, 0u) & 0xFu;
            }

            if (g_rec_api_ready && (unsigned)(now - last_rec_poll_ms) >= 40u) {
                int is_rec;
                last_rec_poll_ms = now;
                is_rec = query_is_recording();
                if (is_rec && state != STATE_RECORDING) {
                    unsigned i, start_idx;
                    if (state == STATE_POSTROLL && rec_count > PREROLL_SAMPLES + 15u)
                        (void)save_recording_to_sd(rec_buf, rec_count, &meta);
                    state = STATE_RECORDING;
                    postroll_left = 0u;
                    rec_count = 0u;
                    capture_clip_meta_start(fd, last_ring_fl, &meta);
                    start_idx = (preroll_fill == PREROLL_SAMPLES) ? preroll_pos : 0u;
                    for (i = 0; i < preroll_fill; i++) {
                        unsigned idx = start_idx + i;
                        if (idx >= PREROLL_SAMPLES)
                            idx -= PREROLL_SAMPLES;
                        rec_buf[rec_count++] = g_preroll[idx];
                    }
                } else if (!is_rec && state == STATE_RECORDING) {
                    state = STATE_POSTROLL;
                    postroll_left = POSTROLL_SAMPLES;
                }
            }
        }

        a7r3_nanosleep_ms(10u);
    }

    if (rec_buf)
        a7r3_munmap(rec_buf, rec_buf_bytes);
    a7r3_close(fd);
    g_thread_running = 0;
    a7r3_dsb();
    return NULL;
}

int a7r3_gyro_log_install(void)
{
    unsigned long tid = 0;
    int (*volatile pcreate)(unsigned long *, const void *,
                            void *(*)(void *), void *) = pthread_create;

    if (g_installed)
        return 0;

    g_stop = 0;
    g_enabled = 0;
    g_ready = 0;
    g_rec_api_ready = 0;
    g_m00b_ready = 0;
    g_fsys_ready = 0;
    resolve_sony_apis();

    if (!pcreate || pcreate(&tid, NULL, gyro_log_worker, NULL) != 0) {
        a7r3_log_hex("SDK_GYRO_LOG_READY=", 0UL);
        return -1;
    }

    g_ready = 1;
    g_installed = 1;
    a7r3_dsb();
    a7r3_log_hex("SDK_GYRO_LOG_READY=", 1UL);
    return 0;
}

void a7r3_gyro_log_remove(void)
{
    unsigned waited = 0u;

    if (!g_installed)
        return;

    g_enabled = 0;
    g_stop = 1;
    wake_worker();

    while (g_thread_running && waited < 2000u) {
        a7r3_nanosleep_ms(20u);
        waited += 20u;
    }

    g_ready = 0;
    g_installed = 0;
    a7r3_dsb();
    a7r3_log_hex("SDK_GYRO_LOG_RESTORED=", 1UL);
}

int a7r3_gyro_log_is_ready(void)
{
    return g_ready;
}

int a7r3_gyro_log_get_enabled(void)
{
    return g_enabled;
}

void a7r3_gyro_log_set_enabled(int on)
{
    int v = (on && g_ready) ? 1 : 0;
    if (v == g_enabled)
        return;
    g_enabled = v;
    wake_worker();
    a7r3_log_hex("SDK_GYRO_LOG_EN=", (unsigned long)v);
}
