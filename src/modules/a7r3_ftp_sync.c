#include "a7r3_ftp_sync.h"
#include "a7r3_i18n.h"
#include "a7r3_shutter_sfx.h"
#include "a7r3_pb_focus.h"
#include "a7r3_menu_touch.h"
#include "a7r3_lut_view.h"
#include "a7r3_display_cal.h"
#include "a7r3_radial_menu.h"
#include "a7r3_double_exp.h"
#include "a7r3_fb.h"
#include "a7r3_draw.h"
#include "a7r3_sys.h"

/* ARM Linux EABI syscalls for Wi-Fi helper + sockets */
#define FTP_SYS_FORK         2L
#define FTP_SYS_MOUNT        21L
#define FTP_SYS_ACCESS       33L
#define FTP_SYS_KILL         37L
#define FTP_SYS_MKDIR        39L
#define FTP_SYS_IOCTL        54L
#define FTP_SIOCGIFFLAGS     0x8913UL
#define FTP_SIOCSIFFLAGS     0x8914UL
#define FTP_SIOCGIFADDR      0x8915UL
#define FTP_IFF_UP           0x1u
#define FTP_SYS_EXECVE       11L
#define FTP_SYS_WAIT4        114L
#define FTP_SYS_EXIT         1L
#define FTP_WNOHANG          1L
#define FTP_SIGKILL          9L
#define FTP_SYS_SOCKET       281L
#define FTP_SYS_CONNECT      283L
#define FTP_SYS_SEND         289L
#define FTP_SYS_RECV         291L
#define FTP_SYS_SETSOCKOPT   294L

#define FTP_WPA_CONF_PATH    "/tmp_bt/ftp_wpa.conf"
#define FTP_WPA_SOCK_PATH    "/tmp_bt/wpa_supplicant/wlan0"
#define FTP_WPA_SUPP_BIN     "/usr/bin/wpa_supplicant"
#define FTP_PUMP_BIN         "/usr/sbin/pump"
#define FTP_WLAN_LIB_PATH    "/usr/lib/libWlanResource.so"
#define FTP_RTLD_LAZY        1
#define FTP_RTLD_NOLOAD      4

#define FTP_AF_INET          2
#define FTP_SOCK_STREAM      1
#define FTP_SOL_SOCKET       1
#define FTP_IPPROTO_TCP      6
#define FTP_TCP_NODELAY      1
#define FTP_SO_SNDBUF        7
#define FTP_SO_RCVTIMEO      20
#define FTP_SO_SNDTIMEO      21

/* Compact left-side FTP pill (auto-hides in menus/playback/popups) */
#define FTP_HUD_X            4
#define FTP_HUD_Y            122
#define FTP_HUD_W            74
#define FTP_HUD_H            66

/* Verified A7R3 v3.10 libInfraFsys.so + libInfraMediaCommon.so offsets */
#define FSYS_GET_DRV_FROM_PATH 0x00016af1UL
#define FSYS_GET_DEV_MUTEX_ID  0x00016a11UL
#define FSYS_UNLOCK_DEVICE     0x00024f09UL
#define FSYS_GET_MOUNT_DRIVES  0x00017d71UL
#define FSYS_SET_CONTEXT       0x0002501dUL
#define FSYS_PRFILE_FSFIRST    0x0002033dUL
#define FSYS_PRFILE_FSNEXT     0x00020531UL
#define FSYS_PF2_FOPEN         0x0002cb85UL
#define FSYS_PF2_FREAD         0x0002cc31UL
#define FSYS_PF2_FCLOSE        0x0002c9f9UL

#define MC_TNTFS_OPENDIR       0x0001a2b1UL
#define MC_TNTFS_CLOSEDIR      0x0001a3b5UL
#define MC_TNTFS_READDIR       0x0001a471UL
#define MC_TNTFS_FOPEN         0x0001aa89UL
#define MC_TNTFS_FCLOSE        0x0001abb1UL
#define MC_TNTFS_FREAD         0x0001ac6dUL

#define FTP_CFG_PATH           "A7R3EXT\\FTP.CFG"
#define FTP_DONE_PATH          "A7R3EXT\\FTP.DON"
#define FTP_DONE_CAP           32768u
#define FTP_CHUNK_BYTES        131072u /* 128 KB ping-pong slot (matches iperf -l 128k peak) */
#define FTP_SOCK_SNDBUF_BYTES  524288  /* 512 KB TCP send buffer */
#define FTP_PENDING_MAX        32u
#define FTP_RETRY_BACKOFF_MS   5000u

typedef int      (*ftp_fsys_get_drv_fn)(const char *path, void **out_drv);
typedef int      (*ftp_fsys_get_mutex_fn)(void *dev_name);
typedef int      (*ftp_fsys_unlock_dev_fn)(int mutex_id);
typedef unsigned (*ftp_fsys_mount_drives_fn)(void);
typedef void     (*ftp_fsys_set_ctx_fn)(void *ctx);
typedef int      (*ftp_prfile_fsfirst_fn)(void *drv, const char *pat, unsigned attr, void *info);
typedef int      (*ftp_prfile_fsnext_fn)(void *drv, void *info);
typedef void    *(*ftp_pf2_fopen_fn)(const char *path, const char *mode);
typedef uint32_t (*ftp_pf2_fread_fn)(void *buf, uint32_t sz, uint32_t cnt, void *fp);
typedef int      (*ftp_pf2_fclose_fn)(void *fp);
typedef void    *(*ftp_tntfs_opendir_fn)(const char *path);
typedef void    *(*ftp_tntfs_readdir_fn)(void *dir);
typedef int      (*ftp_tntfs_closedir_fn)(void *dir);
typedef void    *(*ftp_tntfs_fopen_fn)(const char *path, const char *mode);
typedef int      (*ftp_tntfs_fread_fn)(void *fp, void *buf, int len);
typedef int      (*ftp_tntfs_fclose_fn)(void *fp);

extern int pthread_create(unsigned long *thread, const void *attr,
                          void *(*start_routine)(void *), void *arg) __attribute__((weak));
extern void *dlopen(const char *filename, int flag) __attribute__((weak));
extern void *dlsym(void *handle, const char *symbol) __attribute__((weak));

typedef int (*ftp_start_wlan_fn)(int mode, int opt);
typedef int (*ftp_stop_wlan_fn)(int opt);

struct ftp_sockaddr_in {
    uint16_t sin_family;
    uint16_t sin_port;
    uint32_t sin_addr;
    uint8_t  sin_zero[8];
};

struct ftp_timeval {
    int32_t tv_sec;
    int32_t tv_usec;
};

struct ftp_cfg {
    char     host[64];
    uint16_t port;
    char     user[64];
    char     pass[64];
    char     dir[128];
    char     ssid[64];
    char     psk[64];
    unsigned poll_ms;
    int      valid;
};

struct ftp_pending {
    char     rel[40];   /* e.g. "100MSDCF/DSC01234.ARW" */
    char     name[24];  /* e.g. "DSC01234.ARW" */
    char     open_path[64];
    char     drive;     /* e.g. 'E' */
    uint8_t  is_tntfs;
    uint8_t  stable;
    uint8_t  fail_cnt;
    uint32_t last_sz;
};

static ftp_fsys_get_drv_fn      g_get_drv;
static ftp_fsys_get_mutex_fn    g_get_mutex;
static ftp_fsys_unlock_dev_fn   g_unlock_dev;
static ftp_fsys_mount_drives_fn g_mount_drives;
static ftp_fsys_set_ctx_fn      g_set_ctx;
static ftp_prfile_fsfirst_fn    g_fsfirst;
static ftp_prfile_fsnext_fn     g_fsnext;
static ftp_pf2_fopen_fn         g_pf2_open;
static ftp_pf2_fread_fn         g_pf2_read;
static ftp_pf2_fclose_fn        g_pf2_close;
static ftp_tntfs_opendir_fn     g_t_opendir;
static ftp_tntfs_readdir_fn     g_t_readdir;
static ftp_tntfs_closedir_fn    g_t_closedir;
static ftp_tntfs_fopen_fn       g_t_open;
static ftp_tntfs_fread_fn       g_t_read;
static ftp_tntfs_fclose_fn      g_t_close;

static int g_installed;
static int g_ready;
static volatile int g_enabled;
static volatile int g_stop;
static volatile int g_scan_requested;
static volatile int g_baseline_pending;
static int g_worker_started;
static int g_done_loaded;
static int g_wifi_started_by_us;
static int g_wpa_started;
static int g_wifi_up;
static int g_ctrl_fd = -1;
static ftp_start_wlan_fn g_start_wlan;
static ftp_stop_wlan_fn  g_stop_wlan;
static volatile unsigned g_uploaded_cnt;
static volatile int g_upload_mode = 0; /* 0=RAW, 1=RAW+JPEG, 2=JPEG */
static volatile unsigned g_last_kbps;
static char g_last_name[24];
static uint16_t g_ftp_hud_img[FTP_HUD_W * FTP_HUD_H];
static int g_ftp_hud_shown;
static unsigned g_ftp_hud_digest;

static int ftp_hud_can_show(void)
{
    if (!g_enabled)
        return 0;
    if (!a7r3_pb_focus_is_liveview())
        return 0;
    if (a7r3_radial_menu_is_open() || a7r3_radial_menu_is_cfg_open() ||
        a7r3_menu_touch_menu_open() ||
        a7r3_menu_touch_fn_open() || a7r3_menu_touch_wb_open() ||
        a7r3_menu_touch_fn_belt_open() ||
        a7r3_lut_view_is_open() || a7r3_display_cal_is_view_open() ||
        a7r3_dexp_browser_is_open())
        return 0;
    return 1;
}

static void ftp_hud_hide_now(void)
{
    if (g_ftp_hud_shown) {
        a7r3_fb_ftp_hud_hide();
        g_ftp_hud_shown = 0;
        g_ftp_hud_digest = 0u;
        a7r3_fb_overlay_pump();
    }
}
static unsigned g_last_shot_seq;
static unsigned g_auto_scan_at;
static int      g_auto_scan_pass;
static const char *g_wifi_state;
static const char *g_ftp_state;
static char g_ip_str[32];
static char g_cfg_str[96];
static char g_ftp_status_buf[64];

static struct ftp_cfg g_cfg;
static uint8_t  g_cfg_buf[1024];
static uint8_t  g_done_buf[FTP_DONE_CAP];
static unsigned g_done_len;
static uint8_t  g_seen_buf[FTP_DONE_CAP];
static unsigned g_seen_len;

struct ftp_hwm {
    uint32_t dir_num;
    uint32_t file_num;
    uint8_t  valid;
};
static struct ftp_hwm g_base_hwm[26];
static uint8_t  g_dbuf[2][FTP_CHUNK_BYTES];
static volatile int g_dbuf_len[2];
static volatile int g_dbuf_ready[2];
static volatile int g_rdr_started;
static volatile int g_rdr_cmd;   /* 0=idle, 1=read job */
static volatile int g_rdr_stop;  /* sender requests early abort */
static volatile int g_rdr_done;  /* reader finished job */
static const struct ftp_pending *g_rdr_item;
static uint8_t  g_find_info[0x400];
static uint8_t  g_sub_info[0x400];
static struct ftp_pending g_pend[FTP_PENDING_MAX];
static unsigned g_pend_cnt;
static char g_rx_buf[512];

/* ---- Minimal freestanding string helpers ---- */
static unsigned f_strlen(const char *s)
{
    unsigned n = 0u;
    while (s[n]) n++;
    return n;
}

static void f_strcpy(char *dst, const char *src, unsigned cap)
{
    unsigned i = 0u;
    if (!cap) return;
    while (src[i] && i + 1u < cap) {
        dst[i] = src[i];
        i++;
    }
    dst[i] = '\0';
}

static int f_streq(const char *a, const char *b)
{
    while (*a && *b) {
        if (*a != *b) return 0;
        a++; b++;
    }
    return (*a == '\0' && *b == '\0');
}

static int f_streq_n(const char *a, const char *b, unsigned n)
{
    for (unsigned i = 0u; i < n; i++) {
        if (a[i] != b[i]) return 0;
        if (a[i] == '\0') return 1;
    }
    return 1;
}

static int f_to_upper(int c)
{
    return (c >= 'a' && c <= 'z') ? (c - 32) : c;
}

static int f_is_arw_name(const char *name)
{
    unsigned len = f_strlen(name);
    if (len < 5u || name[0] == '.') return 0;
    return f_to_upper((unsigned char)name[len - 4u]) == '.' &&
           f_to_upper((unsigned char)name[len - 3u]) == 'A' &&
           f_to_upper((unsigned char)name[len - 2u]) == 'R' &&
           f_to_upper((unsigned char)name[len - 1u]) == 'W';
}

static int f_is_jpg_name(const char *name)
{
    unsigned len = f_strlen(name);
    if (len < 5u || name[0] == '.') return 0;
    if (f_to_upper((unsigned char)name[len - 4u]) == '.' &&
        f_to_upper((unsigned char)name[len - 3u]) == 'J' &&
        f_to_upper((unsigned char)name[len - 2u]) == 'P' &&
        f_to_upper((unsigned char)name[len - 1u]) == 'G')
        return 1;
    if (len >= 6u &&
        f_to_upper((unsigned char)name[len - 5u]) == '.' &&
        f_to_upper((unsigned char)name[len - 4u]) == 'J' &&
        f_to_upper((unsigned char)name[len - 3u]) == 'P' &&
        f_to_upper((unsigned char)name[len - 2u]) == 'E' &&
        f_to_upper((unsigned char)name[len - 1u]) == 'G')
        return 1;
    return 0;
}

static int f_matches_mode(const char *name)
{
    int m = g_upload_mode;
    if (m == 0) return f_is_arw_name(name);
    if (m == 2) return f_is_jpg_name(name);
    return f_is_arw_name(name) || f_is_jpg_name(name);
}

static uint16_t f_htons(uint16_t v)
{
    return (uint16_t)((v >> 8) | (v << 8));
}

static int f_parse_ipv4(const char *s, uint32_t *out)
{
    uint32_t oct[4] = { 0, 0, 0, 0 };
    int idx = 0, digits = 0;
    for (unsigned i = 0u; s[i]; i++) {
        char c = s[i];
        if (c >= '0' && c <= '9') {
            oct[idx] = oct[idx] * 10u + (uint32_t)(c - '0');
            if (oct[idx] > 255u) return 0;
            digits++;
        } else if (c == '.' && idx < 3 && digits > 0) {
            idx++;
            digits = 0;
        } else {
            return 0;
        }
    }
    if (idx != 3 || digits == 0) return 0;
    *out = oct[0] | (oct[1] << 8) | (oct[2] << 16) | (oct[3] << 24);
    return 1;
}

static unsigned f_parse_u32(const char *s)
{
    unsigned v = 0u;
    for (unsigned i = 0u; s[i] >= '0' && s[i] <= '9'; i++)
        v = v * 10u + (unsigned)(s[i] - '0');
    return v;
}

/* ---- Config & persistent done-list ---- */
static void load_cfg(void)
{
    int n;
    const char *p, *end;
    g_cfg.host[0] = '\0';
    g_cfg.port = 21u;
    g_cfg.user[0] = '\0';
    g_cfg.pass[0] = '\0';
    g_cfg.dir[0] = '\0';
    g_cfg.poll_ms = 2000u;
    g_cfg.valid = 0;

    n = a7r3_shutter_sfx_read_sd_file(FTP_CFG_PATH, g_cfg_buf, sizeof(g_cfg_buf) - 1u);
    if (n <= 0) {
        a7r3_log_str("SDK_FTP=NO_CFG\n");
        return;
    }
    g_cfg_buf[n] = '\0';
    p = (const char *)g_cfg_buf;
    end = p + n;
    while (p < end) {
        const char *line, *eq, *val;
        unsigned klen, vlen;
        while (p < end && (*p == ' ' || *p == '\t' || *p == '\r' || *p == '\n')) p++;
        if (p >= end) break;
        line = p;
        while (p < end && *p != '\r' && *p != '\n') p++;
        if (line[0] == '#' || line[0] == ';') continue;
        eq = line;
        while (eq < p && *eq != '=') eq++;
        if (eq >= p) continue;
        klen = (unsigned)(eq - line);
        while (klen > 0u && (line[klen - 1u] == ' ' || line[klen - 1u] == '\t')) klen--;
        val = eq + 1;
        while (val < p && (*val == ' ' || *val == '\t')) val++;
        vlen = (unsigned)(p - val);
        while (vlen > 0u && (val[vlen - 1u] == ' ' || val[vlen - 1u] == '\t')) vlen--;
        if (klen == 4u && f_streq_n(line, "host", 4u)) {
            if (vlen >= sizeof(g_cfg.host)) vlen = sizeof(g_cfg.host) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.host[i] = val[i];
            g_cfg.host[vlen] = '\0';
        } else if (klen == 4u && f_streq_n(line, "port", 4u)) {
            unsigned pv = f_parse_u32(val);
            if (pv > 0u && pv < 65536u) g_cfg.port = (uint16_t)pv;
        } else if (klen == 4u && f_streq_n(line, "user", 4u)) {
            if (vlen >= sizeof(g_cfg.user)) vlen = sizeof(g_cfg.user) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.user[i] = val[i];
            g_cfg.user[vlen] = '\0';
        } else if (klen == 4u && f_streq_n(line, "pass", 4u)) {
            if (vlen >= sizeof(g_cfg.pass)) vlen = sizeof(g_cfg.pass) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.pass[i] = val[i];
            g_cfg.pass[vlen] = '\0';
        } else if (klen == 3u && f_streq_n(line, "dir", 3u)) {
            if (vlen >= sizeof(g_cfg.dir)) vlen = sizeof(g_cfg.dir) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.dir[i] = val[i];
            g_cfg.dir[vlen] = '\0';
        } else if (klen == 4u && f_streq_n(line, "ssid", 4u)) {
            if (vlen >= sizeof(g_cfg.ssid)) vlen = sizeof(g_cfg.ssid) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.ssid[i] = val[i];
            g_cfg.ssid[vlen] = '\0';
        } else if (klen == 3u && f_streq_n(line, "psk", 3u)) {
            if (vlen >= sizeof(g_cfg.psk)) vlen = sizeof(g_cfg.psk) - 1u;
            for (unsigned i = 0u; i < vlen; i++) g_cfg.psk[i] = val[i];
            g_cfg.psk[vlen] = '\0';
        } else if (klen == 7u && f_streq_n(line, "poll_ms", 7u)) {
            unsigned pm = f_parse_u32(val);
            if (pm >= 500u && pm <= 60000u) g_cfg.poll_ms = pm;
        } else if (klen == 4u && f_streq_n(line, "mode", 4u)) {
            if (vlen >= 3u && f_streq_n(val, "raw", 3u)) g_upload_mode = 0;
            else if (vlen >= 3u && f_streq_n(val, "r+j", 3u)) g_upload_mode = 1;
            else if (vlen >= 3u && f_streq_n(val, "jpg", 3u)) g_upload_mode = 2;
            else {
                unsigned mv = f_parse_u32(val);
                if (mv <= 2u) g_upload_mode = (int)mv;
            }
        }
    }
    if (g_cfg.host[0] != '\0') {
        uint32_t ip_chk = 0u;
        if (f_parse_ipv4(g_cfg.host, &ip_chk)) {
            g_cfg.valid = 1;
            a7r3_log_str("SDK_FTP=CFG_OK\n");
        } else {
            a7r3_log_str("SDK_FTP=CFG_BAD_IP\n");
        }
    }
}

static void load_done_list(void)
{
    int n;
    if (g_done_loaded) return;
    g_done_loaded = 1;
    n = a7r3_shutter_sfx_read_sd_file(FTP_DONE_PATH, g_done_buf, FTP_DONE_CAP - 1u);
    if (n > 0) {
        g_done_len = (unsigned)n;
        g_done_buf[g_done_len] = '\0';
    } else {
        g_done_len = 0u;
        g_done_buf[0] = '\0';
    }
}

static int list_contains(const uint8_t *buf, unsigned len, const char *rel)
{
    const char *p = (const char *)buf;
    const char *end = p + len;
    unsigned rlen = f_strlen(rel);
    while (p < end) {
        const char *line = p;
        while (p < end && *p != '\n' && *p != '\r') p++;
        if ((unsigned)(p - line) == rlen && f_streq_n(line, rel, rlen))
            return 1;
        while (p < end && (*p == '\n' || *p == '\r')) p++;
    }
    return 0;
}

static int done_contains(const char *rel)
{
    return list_contains(g_done_buf, g_done_len, rel);
}

static int seen_contains(const char *rel)
{
    return list_contains(g_seen_buf, g_seen_len, rel);
}

static void seen_add(const char *rel)
{
    unsigned rlen = f_strlen(rel);
    if (seen_contains(rel)) return;
    if (g_seen_len + rlen + 2u >= FTP_DONE_CAP) return;
    for (unsigned i = 0u; i < rlen; i++)
        g_seen_buf[g_seen_len++] = (uint8_t)rel[i];
    g_seen_buf[g_seen_len++] = '\n';
    g_seen_buf[g_seen_len] = '\0';
}

static void done_add_and_save(const char *rel)
{
    unsigned rlen = f_strlen(rel);
    if (g_done_len + rlen + 2u >= FTP_DONE_CAP) return;
    for (unsigned i = 0u; i < rlen; i++)
        g_done_buf[g_done_len++] = (uint8_t)rel[i];
    g_done_buf[g_done_len++] = '\n';
    g_done_buf[g_done_len] = '\0';
    (void)a7r3_shutter_sfx_write_sd_file("A7R3EXT", FTP_DONE_PATH, g_done_buf, g_done_len);
}

/* ---- Minimal TCP & FTP (PASV) client ---- */
static void set_sock_timeout(int fd, int sec)
{
    struct ftp_timeval tv;
    tv.tv_sec = sec;
    tv.tv_usec = 0;
    (void)a7r3_sys4(FTP_SYS_SETSOCKOPT, fd, FTP_SOL_SOCKET, FTP_SO_RCVTIMEO,
                    (long)&tv, (long)sizeof(tv), 0L);
    (void)a7r3_sys4(FTP_SYS_SETSOCKOPT, fd, FTP_SOL_SOCKET, FTP_SO_SNDTIMEO,
                    (long)&tv, (long)sizeof(tv), 0L);
}

static void tune_data_sock(int fd)
{
    int sndbuf = FTP_SOCK_SNDBUF_BYTES;
    int nodelay = 1;
    (void)a7r3_sys4(FTP_SYS_SETSOCKOPT, fd, FTP_SOL_SOCKET, FTP_SO_SNDBUF,
                    (long)&sndbuf, (long)sizeof(sndbuf), 0L);
    (void)a7r3_sys4(FTP_SYS_SETSOCKOPT, fd, FTP_IPPROTO_TCP, FTP_TCP_NODELAY,
                    (long)&nodelay, (long)sizeof(nodelay), 0L);
}

static int tcp_connect_ipv4(uint32_t ip_net, uint16_t port)
{
    struct ftp_sockaddr_in addr;
    int fd = (int)a7r3_sys3(FTP_SYS_SOCKET, FTP_AF_INET, FTP_SOCK_STREAM, 0);
    if (fd < 0) return -1;
    set_sock_timeout(fd, 8);
    addr.sin_family = FTP_AF_INET;
    addr.sin_port = f_htons(port);
    addr.sin_addr = ip_net;
    for (int i = 0; i < 8; i++) addr.sin_zero[i] = 0u;
    if (a7r3_sys3(FTP_SYS_CONNECT, fd, (long)&addr, (long)sizeof(addr)) != 0L) {
        a7r3_close(fd);
        return -1;
    }
    return fd;
}

static int send_all(int fd, const void *buf, unsigned len)
{
    const uint8_t *p = (const uint8_t *)buf;
    unsigned sent = 0u;
    while (sent < len) {
        long r = a7r3_sys4(FTP_SYS_SEND, fd, (long)(p + sent), (long)(len - sent), 0L, 0L, 0L);
        if (r <= 0L) return -1;
        sent += (unsigned)r;
    }
    return 0;
}

static int ftp_read_reply(int fd, char *out, unsigned cap)
{
    unsigned pos = 0u;
    int code = -1;
    for (;;) {
        long r = a7r3_sys4(FTP_SYS_RECV, fd, (long)(out + pos), (long)(cap - 1u - pos), 0L, 0L, 0L);
        if (r <= 0L) return -1;
        pos += (unsigned)r;
        out[pos] = '\0';
        /* Scan backwards for a complete final line "XYZ ..." (space at col 3) */
        const char *p = out;
        while (*p) {
            const char *line = p;
            while (*p && *p != '\n') p++;
            if (*p == '\n') {
                if ((p - line) >= 4 &&
                    line[0] >= '0' && line[0] <= '9' &&
                    line[1] >= '0' && line[1] <= '9' &&
                    line[2] >= '0' && line[2] <= '9' &&
                    line[3] == ' ') {
                    code = (line[0] - '0') * 100 + (line[1] - '0') * 10 + (line[2] - '0');
                    return code;
                }
                p++;
            }
        }
        if (pos + 16u >= cap) return code;
    }
}

static int ftp_cmd(int fd, const char *cmd, const char *arg, int *out_code)
{
    char line[256];
    unsigned n = 0u;
    while (cmd[n] && n + 4u < sizeof(line)) { line[n] = cmd[n]; n++; }
    if (arg && arg[0]) {
        line[n++] = ' ';
        for (unsigned i = 0u; arg[i] && n + 3u < sizeof(line); i++)
            line[n++] = arg[i];
    }
    line[n++] = '\r';
    line[n++] = '\n';
    if (send_all(fd, line, n) != 0) return -1;
    *out_code = ftp_read_reply(fd, g_rx_buf, sizeof(g_rx_buf));
    return (*out_code >= 0) ? 0 : -1;
}

static int parse_pasv(const char *reply, uint32_t *out_ip, uint16_t *out_port)
{
    const char *p = reply;
    unsigned v[6] = { 0, 0, 0, 0, 0, 0 };
    int idx = 0, digits = 0;
    while (*p && *p != '(') p++;
    if (*p != '(') return 0;
    p++;
    while (*p && idx < 6) {
        if (*p >= '0' && *p <= '9') {
            v[idx] = v[idx] * 10u + (unsigned)(*p - '0');
            if (v[idx] > 255u) return 0;
            digits++;
        } else if (*p == ',' && digits > 0) {
            idx++;
            digits = 0;
        } else if (*p == ')' && idx == 5 && digits > 0) {
            break;
        } else {
            return 0;
        }
        p++;
    }
    if (idx != 5 || digits == 0) return 0;
    *out_ip = v[0] | (v[1] << 8) | (v[2] << 16) | (v[3] << 24);
    *out_port = (uint16_t)((v[4] << 8) | v[5]);
    return 1;
}

static int ftp_lock_mmc_drive(char drive, void **out_drv, int *out_mutex)
{
    char drv_root[4];
    void *drv = NULL;
    int mtx;
    const uint32_t *state_ptr;
    const char *dev_name;

    if (!g_get_drv || !g_get_mutex || !g_unlock_dev) return -1;
    drv_root[0] = drive; drv_root[1] = ':'; drv_root[2] = '\\'; drv_root[3] = '\0';
    if (g_get_drv(drv_root, &drv) != 0 || !drv) return -1;

    mtx = g_get_mutex((uint8_t *)drv + 0x954);
    state_ptr = *(const uint32_t *const *)((const uint8_t *)drv + 0x135c);
    if (!state_ptr || !a7r3_pm_readable(state_ptr, 4u) || ((*state_ptr) & 0x140u) != 0u) {
        g_unlock_dev(mtx);
        return -1;
    }
    dev_name = (const char *)drv + 0x954;
    if (!a7r3_pm_readable(dev_name, 8u) || !a7r3_bytes_eq(dev_name, "/dev/mmc", 8u)) {
        g_unlock_dev(mtx);
        return -1;
    }
    *out_drv = drv;
    *out_mutex = mtx;
    return 0;
}

static unsigned ftp_udiv(unsigned num, unsigned den)
{
    unsigned q = 0u, rem = 0u;
    if (den == 0u) return 0u;
    for (int i = 31; i >= 0; i--) {
        rem = (rem << 1) | ((num >> i) & 1u);
        if (rem >= den) {
            rem -= den;
            q |= (1u << i);
        }
    }
    return q;
}

static void ftp_close_ctrl(int send_quit)
{
    int code = 0;
    if (g_ctrl_fd >= 0) {
        if (send_quit)
            (void)ftp_cmd(g_ctrl_fd, "QUIT", NULL, &code);
        a7r3_close(g_ctrl_fd);
        g_ctrl_fd = -1;
    }
}

static int ftp_ensure_ctrl(void)
{
    uint32_t srv_ip = 0u;
    int ctrl, code = 0;

    if (g_ctrl_fd >= 0)
        return g_ctrl_fd;
    if (!f_parse_ipv4(g_cfg.host, &srv_ip))
        return -1;
    ctrl = tcp_connect_ipv4(srv_ip, g_cfg.port);
    if (ctrl < 0)
        return -1;
    code = ftp_read_reply(ctrl, g_rx_buf, sizeof(g_rx_buf));
    if (code < 200 || code >= 300) {
        a7r3_close(ctrl);
        return -1;
    }
    if (ftp_cmd(ctrl, "USER", g_cfg.user[0] ? g_cfg.user : "anonymous", &code) != 0) {
        a7r3_close(ctrl);
        return -1;
    }
    if (code == 331) {
        if (ftp_cmd(ctrl, "PASS", g_cfg.pass[0] ? g_cfg.pass : "a7r3@", &code) != 0) {
            a7r3_close(ctrl);
            return -1;
        }
    }
    if (code < 200 || code >= 300 || ftp_cmd(ctrl, "TYPE", "I", &code) != 0) {
        a7r3_close(ctrl);
        return -1;
    }
    if (g_cfg.dir[0])
        (void)ftp_cmd(ctrl, "CWD", g_cfg.dir, &code);
    g_ctrl_fd = ctrl;
    return g_ctrl_fd;
}

static void *ftp_reader_worker(void *arg)
{
    (void)arg;
    while (!g_stop) {
        const struct ftp_pending *item;
        void *fp = NULL, *drv = NULL;
        int mtx = -1, slot = 0;

        if (g_rdr_cmd != 1) {
            a7r3_nanosleep_ms(2u);
            continue;
        }
        __sync_synchronize();
        item = g_rdr_item;
        if (!item) {
            g_rdr_cmd = 0;
            __sync_synchronize();
            g_rdr_done = 1;
            continue;
        }

        if (ftp_lock_mmc_drive(item->drive, &drv, &mtx) != 0) {
            a7r3_log_str("SDK_FTP=LOCK_ERR\n");
            g_dbuf_len[0] = -1;
            __sync_synchronize();
            g_dbuf_ready[0] = 1;
            g_rdr_cmd = 0;
            __sync_synchronize();
            g_rdr_done = 1;
            continue;
        }
        if (item->is_tntfs) {
            fp = g_t_open(item->open_path, "rb");
        } else {
            void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
            if (g_set_ctx) g_set_ctx(ctx);
            fp = g_pf2_open(item->open_path, "r");
        }
        if (!fp) {
            a7r3_log_str("SDK_FTP=OPEN_ERR:");
            a7r3_log_str(item->open_path);
            a7r3_log_str("\n");
            g_unlock_dev(mtx);
            mtx = -1;
            g_dbuf_len[0] = -1;
            __sync_synchronize();
            g_dbuf_ready[0] = 1;
            g_rdr_cmd = 0;
            __sync_synchronize();
            g_rdr_done = 1;
            continue;
        }

        for (;;) {
            int r;
            if (g_rdr_stop || g_stop || !g_enabled)
                break;
            while (g_dbuf_ready[slot] != 0) {
                if (g_rdr_stop || g_stop || !g_enabled)
                    break;
                a7r3_nanosleep_ms(1u);
            }
            if (g_rdr_stop || g_stop || !g_enabled)
                break;

            if (mtx < 0) {
                if (ftp_lock_mmc_drive(item->drive, &drv, &mtx) != 0) {
                    a7r3_log_str("SDK_FTP=RELOCK_ERR\n");
                    fp = NULL;
                    g_dbuf_len[slot] = -1;
                    __sync_synchronize();
                    g_dbuf_ready[slot] = 1;
                    break;
                }
                if (!item->is_tntfs && g_set_ctx) {
                    void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
                    g_set_ctx(ctx);
                }
            }
            r = item->is_tntfs
                    ? g_t_read(fp, g_dbuf[slot], (int)FTP_CHUNK_BYTES)
                    : (int)g_pf2_read(g_dbuf[slot], 1u, FTP_CHUNK_BYTES, fp);
            /* Release MMC lock immediately so Sony UI & shutter remain responsive */
            g_unlock_dev(mtx);
            mtx = -1;

            g_dbuf_len[slot] = r;
            __sync_synchronize();
            g_dbuf_ready[slot] = 1;
            if (r <= 0)
                break;
            slot ^= 1;
        }

        if (fp) {
            if (mtx < 0) {
                if (ftp_lock_mmc_drive(item->drive, &drv, &mtx) != 0) {
                    fp = NULL;
                } else if (!item->is_tntfs && g_set_ctx) {
                    void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
                    g_set_ctx(ctx);
                }
            }
            if (fp) {
                if (item->is_tntfs) g_t_close(fp);
                else g_pf2_close(fp);
                fp = NULL;
            }
        }
        if (mtx >= 0) {
            g_unlock_dev(mtx);
            mtx = -1;
        }
        g_rdr_cmd = 0;
        __sync_synchronize();
        g_rdr_done = 1;
    }
    return NULL;
}

static int ftp_upload_file(const struct ftp_pending *item)
{
    uint32_t data_ip = 0u;
    uint16_t data_port = 0u;
    int ctrl = -1, data = -1, code = 0, ok = 0, reused, slot = 0;
    unsigned total = 0u, t0, elapsed;

    if (!g_rdr_started && pthread_create) {
        unsigned long tid = 0UL;
        if (pthread_create(&tid, NULL, ftp_reader_worker, NULL) == 0)
            g_rdr_started = 1;
    }

    reused = (g_ctrl_fd >= 0);
    ctrl = ftp_ensure_ctrl();
    if (ctrl < 0) return -1;
    if (ftp_cmd(ctrl, "PASV", NULL, &code) != 0 || code != 227) {
        ftp_close_ctrl(0);
        if (!reused) return -1;
        /* Reconnect once if a reused control socket went stale */
        ctrl = ftp_ensure_ctrl();
        if (ctrl < 0) return -1;
        if (ftp_cmd(ctrl, "PASV", NULL, &code) != 0 || code != 227) {
            ftp_close_ctrl(0);
            return -1;
        }
    }
    if (!parse_pasv(g_rx_buf, &data_ip, &data_port)) goto ctrl_err;

    data = tcp_connect_ipv4(data_ip, data_port);
    if (data < 0) goto ctrl_err;
    tune_data_sock(data);
    if (ftp_cmd(ctrl, "STOR", item->name, &code) != 0 || (code != 150 && code != 125)) goto ctrl_err;

    t0 = a7r3_now_ms();
    if (g_rdr_started) {
        /* Ping-pong 2x128KB pipeline: SD read overlaps TCP send */
        g_dbuf_ready[0] = 0;
        g_dbuf_ready[1] = 0;
        g_dbuf_len[0] = 0;
        g_dbuf_len[1] = 0;
        g_rdr_stop = 0;
        g_rdr_done = 0;
        g_rdr_item = item;
        __sync_synchronize();
        g_rdr_cmd = 1;

        for (;;) {
            int r;
            while (g_dbuf_ready[slot] == 0) {
                if (g_rdr_done) break;
                if (g_stop || !g_enabled) {
                    g_rdr_stop = 1;
                    break;
                }
                a7r3_nanosleep_ms(1u);
            }
            if (g_dbuf_ready[slot] == 0) {
                total = 0u;
                break;
            }
            __sync_synchronize();
            r = g_dbuf_len[slot];
            if (r < 0) {
                total = 0u;
                break;
            }
            if (r == 0) {
                if (total == 0u) a7r3_log_hex("SDK_FTP_READ0=", 0u);
                break;
            }
            if (send_all(data, g_dbuf[slot], (unsigned)r) != 0) {
                a7r3_log_hex("SDK_FTP_SEND_ERR_AT=", total);
                g_rdr_stop = 1;
                total = 0u;
                break;
            }
            __sync_synchronize();
            g_dbuf_ready[slot] = 0;
            total += (unsigned)r;
            slot ^= 1;
            if (g_stop || !g_enabled) {
                g_rdr_stop = 1;
                break;
            }
        }
        g_rdr_stop = 1;
        while (!g_rdr_done)
            a7r3_nanosleep_ms(1u);
    } else {
        /* Fallback synchronous path if pthread_create unavailable */
        void *fp = NULL, *drv = NULL;
        int mtx = -1;
        if (ftp_lock_mmc_drive(item->drive, &drv, &mtx) != 0) {
            a7r3_log_str("SDK_FTP=LOCK_ERR\n");
            goto ctrl_err;
        }
        if (item->is_tntfs) {
            fp = g_t_open(item->open_path, "rb");
        } else {
            void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
            if (g_set_ctx) g_set_ctx(ctx);
            fp = g_pf2_open(item->open_path, "r");
        }
        if (!fp) {
            g_unlock_dev(mtx);
            goto ctrl_err;
        }
        for (;;) {
            int r;
            if (mtx < 0) {
                if (ftp_lock_mmc_drive(item->drive, &drv, &mtx) != 0) {
                    fp = NULL; total = 0u; break;
                }
                if (!item->is_tntfs && g_set_ctx)
                    g_set_ctx(*(void *const *)((const uint8_t *)drv + 0x250));
            }
            r = item->is_tntfs
                    ? g_t_read(fp, g_dbuf[0], (int)FTP_CHUNK_BYTES)
                    : (int)g_pf2_read(g_dbuf[0], 1u, FTP_CHUNK_BYTES, fp);
            g_unlock_dev(mtx);
            mtx = -1;
            if (r <= 0) break;
            if (send_all(data, g_dbuf[0], (unsigned)r) != 0) {
                total = 0u; break;
            }
            total += (unsigned)r;
            if (g_stop || !g_enabled) break;
        }
        if (fp) {
            if (mtx < 0 && ftp_lock_mmc_drive(item->drive, &drv, &mtx) == 0) {
                if (!item->is_tntfs && g_set_ctx)
                    g_set_ctx(*(void *const *)((const uint8_t *)drv + 0x250));
            } else if (mtx < 0) {
                fp = NULL;
            }
            if (fp) {
                if (item->is_tntfs) g_t_close(fp);
                else g_pf2_close(fp);
            }
        }
        if (mtx >= 0) g_unlock_dev(mtx);
    }

    a7r3_close(data);
    data = -1;
    code = ftp_read_reply(ctrl, g_rx_buf, sizeof(g_rx_buf));
    if (total > 0u && code >= 200 && code < 300) {
        elapsed = a7r3_now_ms() - t0;
        if (elapsed == 0u) elapsed = 1u;
        g_last_kbps = ftp_udiv((total >> 10) * 1000u, elapsed);
        f_strcpy(g_last_name, item->name, sizeof(g_last_name));
        a7r3_log_hex("SDK_FTP_OK_BYTES=", total);
        a7r3_log_hex("SDK_FTP_OK_MS=", elapsed);
        ok = 1;
    } else {
        ftp_close_ctrl(0);
    }
    return ok ? 0 : -1;

ctrl_err:
    if (data >= 0) a7r3_close(data);
    ftp_close_ctrl(0);
    return -1;
}

/* ---- SD card DCIM scanner (PrFILE2 FAT32/exFAT) ---- */
static int parse_dcf_key(const char *rel, uint32_t *out_dir, uint32_t *out_file)
{
    /* rel is "100MSDCF/_DSC4407.ARW" or "10161230/DSC00001.JPG" */
    const char *slash = rel;
    uint32_t dnum = 0u, fnum = 0u;
    int dcnt = 0, fcnt = 0;
    while (*slash && *slash != '/') slash++;
    if (*slash != '/') return 0;
    /* Parse first 3 digits of DCF folder name */
    for (const char *p = rel; p < slash && dcnt < 3; p++) {
        if (*p >= '0' && *p <= '9') {
            dnum = dnum * 10u + (uint32_t)(*p - '0');
            dcnt++;
        } else {
            break;
        }
    }
    if (dcnt == 0) return 0;
    /* Parse trailing digit run before '.' in filename */
    const char *dot = slash + 1;
    while (*dot && *dot != '.') dot++;
    const char *end = dot;
    while (end > slash + 1 && (*(end - 1) >= '0' && *(end - 1) <= '9')) end--;
    for (const char *p = end; p < dot; p++) {
        fnum = fnum * 10u + (uint32_t)(*p - '0');
        fcnt++;
    }
    if (fcnt == 0) return 0;
    *out_dir = dnum;
    *out_file = fnum;
    return 1;
}

static int hwm_covers(char drive, const char *rel)
{
    uint32_t dnum = 0u, fnum = 0u;
    int idx = drive - 'A';
    if (idx < 0 || idx >= 26 || !g_base_hwm[idx].valid) return 0;
    if (!parse_dcf_key(rel, &dnum, &fnum)) return 0;
    if (dnum < g_base_hwm[idx].dir_num) return 1;
    if (dnum == g_base_hwm[idx].dir_num && fnum <= g_base_hwm[idx].file_num) return 1;
    return 0;
}

static void hwm_advance(char drive, const char *rel)
{
    uint32_t dnum = 0u, fnum = 0u;
    int idx = drive - 'A';
    if (idx < 0 || idx >= 26) return;
    if (!parse_dcf_key(rel, &dnum, &fnum)) return;
    if (!g_base_hwm[idx].valid ||
        dnum > g_base_hwm[idx].dir_num ||
        (dnum == g_base_hwm[idx].dir_num && fnum > g_base_hwm[idx].file_num)) {
        g_base_hwm[idx].dir_num = dnum;
        g_base_hwm[idx].file_num = fnum;
        g_base_hwm[idx].valid = 1u;
    }
}

static void hwm_reset_all(void)
{
    for (int i = 0; i < 26; i++) {
        g_base_hwm[i].dir_num = 0u;
        g_base_hwm[i].file_num = 0u;
        g_base_hwm[i].valid = 0u;
    }
}

static void add_pending(const char *rel, const char *name, const char *open_path,
                        char drive, uint8_t is_tntfs, uint32_t sz)
{
    if (done_contains(rel) || seen_contains(rel)) return;
    if (g_baseline_pending) {
        uint32_t d = 0u, f = 0u;
        if (parse_dcf_key(rel, &d, &f))
            hwm_advance(drive, rel);
        else
            seen_add(rel);
        return;
    }
    if (hwm_covers(drive, rel)) return;
    for (unsigned i = 0u; i < g_pend_cnt; i++) {
        if (f_streq(g_pend[i].rel, rel)) {
            g_pend[i].stable = (g_pend[i].last_sz == sz && sz > 0u) ? 1u : 0u;
            g_pend[i].last_sz = sz;
            return;
        }
    }
    if (g_pend_cnt >= FTP_PENDING_MAX) return;
    f_strcpy(g_pend[g_pend_cnt].rel, rel, sizeof(g_pend[0].rel));
    f_strcpy(g_pend[g_pend_cnt].name, name, sizeof(g_pend[0].name));
    f_strcpy(g_pend[g_pend_cnt].open_path, open_path, sizeof(g_pend[0].open_path));
    g_pend[g_pend_cnt].drive = drive;
    g_pend[g_pend_cnt].is_tntfs = is_tntfs;
    g_pend[g_pend_cnt].stable = 0u;
    g_pend[g_pend_cnt].last_sz = sz;
    g_pend_cnt++;
}

static void scan_dcim_prfile(void *drv, char drive, char pf_drive)
{
    char pat[32], sub_pat[48];
    int rc, p = 0;
    pat[p++] = pf_drive; pat[p++] = ':'; pat[p++] = '\\';
    pat[p++] = 'D'; pat[p++] = 'C'; pat[p++] = 'I'; pat[p++] = 'M';
    pat[p++] = '\\'; pat[p++] = '*'; pat[p] = '\0';

    if (a7r3_pm_writable((uint8_t *)drv + 0x254, 1u))
        ((uint8_t *)drv)[0x254] = 0u;
    for (unsigned i = 0u; i < sizeof(g_find_info); i++) g_find_info[i] = 0u;
    rc = g_fsfirst(drv, pat, 0x80u, g_find_info);
    while (rc == 0) {
        const char *dname = *(const char *const *)g_find_info;
        uint8_t dattr = g_find_info[0x26];
        if (dname && (dattr & 0x10u) && dname[0] != '.' && dname[0] != '\0') {
            char dir_name[32];
            int sp = 0, src;
            f_strcpy(dir_name, dname, sizeof(dir_name));
            sub_pat[sp++] = pf_drive; sub_pat[sp++] = ':'; sub_pat[sp++] = '\\';
            sub_pat[sp++] = 'D'; sub_pat[sp++] = 'C'; sub_pat[sp++] = 'I'; sub_pat[sp++] = 'M';
            sub_pat[sp++] = '\\';
            for (unsigned k = 0u; dir_name[k] && sp + 4 < (int)sizeof(sub_pat); k++)
                sub_pat[sp++] = dir_name[k];
            sub_pat[sp++] = '\\'; sub_pat[sp++] = '*'; sub_pat[sp] = '\0';

            for (unsigned i = 0u; i < sizeof(g_sub_info); i++) g_sub_info[i] = 0u;
            src = g_fsfirst(drv, sub_pat, 0x80u, g_sub_info);
            while (src == 0) {
                const char *fname = *(const char *const *)g_sub_info;
                uint8_t fattr = g_sub_info[0x26];
                uint32_t fsz = *(const uint32_t *)(g_sub_info + 0x08);
                if (fname && !(fattr & 0x10u) && f_matches_mode(fname)) {
                    char rel[40], op[64];
                    unsigned r = 0u, o = 0u;
                    for (unsigned k = 0u; dir_name[k] && r + 2u < sizeof(rel); k++) rel[r++] = dir_name[k];
                    rel[r++] = '/';
                    for (unsigned k = 0u; fname[k] && r + 1u < sizeof(rel); k++) rel[r++] = fname[k];
                    rel[r] = '\0';

                    op[o++] = pf_drive; op[o++] = ':'; op[o++] = '\\';
                    op[o++] = 'D'; op[o++] = 'C'; op[o++] = 'I'; op[o++] = 'M'; op[o++] = '\\';
                    for (unsigned k = 0u; dir_name[k] && o + 2u < sizeof(op); k++) op[o++] = dir_name[k];
                    op[o++] = '\\';
                    for (unsigned k = 0u; fname[k] && o + 1u < sizeof(op); k++) op[o++] = fname[k];
                    op[o] = '\0';
                    add_pending(rel, fname, op, drive, 0u, fsz);
                }
                src = g_fsnext(drv, g_sub_info);
            }
        }
        rc = g_fsnext(drv, g_find_info);
    }
}

static void scan_sd_once(void)
{
    unsigned mask;
    if (!g_mount_drives || !g_get_drv || !g_fsfirst || !g_fsnext) return;
    mask = g_mount_drives();
    for (int i = 0; i < 26; i++) {
        char drive = (char)('A' + i);
        void *drv = NULL;
        uint8_t fs_type;
        char pf_main;
        int mtx = -1;
        if (!(mask & (1u << i))) continue;
        if (ftp_lock_mmc_drive(drive, &drv, &mtx) != 0) continue;
        fs_type = *((const uint8_t *)drv + 0x09);
        pf_main = *((const char *)drv + 0x0a);
        if (pf_main < 'A' || pf_main > 'Z') pf_main = drive;
        if (fs_type != 0x10u) {
            void *ctx = *(void *const *)((const uint8_t *)drv + 0x250);
            if (g_set_ctx) g_set_ctx(ctx);
            scan_dcim_prfile(drv, drive, pf_main);
        }
        g_unlock_dev(mtx);
    }
}

static int ftp_run_exec(const char *path, char *const argv[], unsigned timeout_ms)
{
    static char *const envp[] = { "PATH=/usr/bin:/usr/sbin:/bin:/sbin", NULL };
    unsigned deadline = a7r3_now_ms() + timeout_ms;
    long pid = a7r3_sys2(FTP_SYS_FORK, 0L, 0L);
    if (pid < 0L) return -1;
    if (pid == 0L) {
        (void)a7r3_sys3(FTP_SYS_EXECVE, (long)path, (long)argv, (long)envp);
        (void)a7r3_sys2(FTP_SYS_EXIT, 127L, 0L);
        for (;;) {}
    }
    for (;;) {
        int status = 0;
        long r = a7r3_sys4(FTP_SYS_WAIT4, pid, (long)&status, FTP_WNOHANG, 0L, 0L, 0L);
        if (r == pid)
            return (status == 0) ? 0 : -1;
        if (r < 0L)
            return (r == -10L) ? 0 : -1; /* -ECHILD: reaped by im.elf SIGCHLD handler */
        if ((int)(a7r3_now_ms() - deadline) >= 0) {
            (void)a7r3_sys2(FTP_SYS_KILL, pid, FTP_SIGKILL);
            (void)a7r3_sys4(FTP_SYS_WAIT4, pid, (long)&status, 0L, 0L, 0L, 0L);
            return -2;
        }
        a7r3_nanosleep_ms(100u);
    }
}

static int ftp_write_wpa_conf(void)
{
    char buf[320];
    unsigned o = 0u;
    const char *hdr = "ctrl_interface=/tmp_bt/wpa_supplicant\nnetwork={\n\tssid=\"";
    for (unsigned i = 0u; hdr[i] && o + 1u < sizeof(buf); i++) buf[o++] = hdr[i];
    for (unsigned i = 0u; g_cfg.ssid[i] && o + 1u < sizeof(buf); i++) {
        char c = g_cfg.ssid[i];
        if (c == '"' || c == '\\') continue;
        buf[o++] = c;
    }
    const char *mid = g_cfg.psk[0] ? "\"\n\tpsk=\"" : "\"\n\tkey_mgmt=NONE\n}\n";
    for (unsigned i = 0u; mid[i] && o + 1u < sizeof(buf); i++) buf[o++] = mid[i];
    if (g_cfg.psk[0]) {
        for (unsigned i = 0u; g_cfg.psk[i] && o + 1u < sizeof(buf); i++) {
            char c = g_cfg.psk[i];
            if (c == '"' || c == '\\') continue;
            buf[o++] = c;
        }
        const char *trl = "\"\n}\n";
        for (unsigned i = 0u; trl[i] && o + 1u < sizeof(buf); i++) buf[o++] = trl[i];
    }
    int fd = a7r3_open(FTP_WPA_CONF_PATH, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0600);
    if (fd < 0) {
        /* BT off / cold SD boot: /tmp_bt may be unmounted ro mountpoint.
         * Mount a pure-RAM tmpfs (never touch /tmp, which is Flash vfat). */
        (void)a7r3_sys4(FTP_SYS_MOUNT, (long)"none", (long)"/tmp_bt",
                        (long)"tmpfs", 0L, (long)"size=16384k", 0L);
        fd = a7r3_open(FTP_WPA_CONF_PATH, A7R3_O_WRONLY | A7R3_O_CREAT | A7R3_O_TRUNC, 0600);
        if (fd < 0) return -1;
    }
    (void)a7r3_write(fd, buf, o);
    a7r3_close(fd);
    return 0;
}

static void ftp_resolve_wlan_syms(void)
{
    void *h;
    if (g_start_wlan || !dlopen || !dlsym) return;
    h = dlopen(FTP_WLAN_LIB_PATH, FTP_RTLD_LAZY | FTP_RTLD_NOLOAD);
    if (!h) h = dlopen(FTP_WLAN_LIB_PATH, FTP_RTLD_LAZY);
    if (!h) return;
    g_start_wlan = (ftp_start_wlan_fn)dlsym(h, "_Z9startWlanbh");
    g_stop_wlan  = (ftp_stop_wlan_fn)dlsym(h, "_Z8stopWlanb");
}

static int ftp_wlan0_set_up(void)
{
    struct {
        char     ifr_name[16];
        uint16_t ifr_flags;
        uint8_t  pad[14];
    } ifr;
    int fd;
    for (unsigned i = 0u; i < sizeof(ifr); i++) ((uint8_t *)&ifr)[i] = 0u;
    ifr.ifr_name[0] = 'w'; ifr.ifr_name[1] = 'l'; ifr.ifr_name[2] = 'a';
    ifr.ifr_name[3] = 'n'; ifr.ifr_name[4] = '0';
    fd = (int)a7r3_sys3(FTP_SYS_SOCKET, FTP_AF_INET, FTP_SOCK_STREAM, 0);
    if (fd < 0) return -1;
    if (a7r3_sys3(FTP_SYS_IOCTL, fd, (long)FTP_SIOCGIFFLAGS, (long)&ifr) != 0L) {
        a7r3_close(fd);
        return -1;
    }
    ifr.ifr_flags |= FTP_IFF_UP;
    if (a7r3_sys3(FTP_SYS_IOCTL, fd, (long)FTP_SIOCSIFFLAGS, (long)&ifr) != 0L) {
        a7r3_close(fd);
        return -1;
    }
    a7r3_close(fd);
    return 0;
}

static int ftp_wifi_ensure_up(void)
{
    char *wpa_argv[] = {
        (char *)FTP_WPA_SUPP_BIN, "-B", "-Dnl80211", "-iwlan0",
        "-c", (char *)FTP_WPA_CONF_PATH, NULL
    };
    char *pump_argv[] = {
        (char *)FTP_PUMP_BIN, "-i", "wlan0", "--no-dns", NULL
    };
    if (g_cfg.ssid[0] == '\0') return 0; /* user manages Wi-Fi externally */
    if (g_wifi_up) return 0;
    ftp_resolve_wlan_syms();
    if (!g_start_wlan) {
        g_wifi_state = A7R3_TR("缺少符号", "No Sym");
        a7r3_log_str("SDK_FTP=WIFI_NOSYM\n");
        return -1;
    }
    if (!g_wifi_started_by_us) {
        g_wifi_state = A7R3_TR("启动硬件中", "Starting HW");
        a7r3_log_str("SDK_FTP=WIFI_START\n");
        if (g_start_wlan(0, 0) != 0) {
            g_wifi_state = A7R3_TR("启动失败", "HW Err");
            a7r3_log_str("SDK_FTP=WIFI_START_ERR\n");
            return -1;
        }
        g_wifi_started_by_us = 1;
        a7r3_log_str("SDK_FTP=WIFI_HW_OK\n");
    }
    /* startWlan(0,0) leaves wlan0 DOWN -> wpa_supplicant stays INTERFACE_DISABLED */
    if (ftp_wlan0_set_up() != 0) {
        g_wifi_state = A7R3_TR("拉起网卡失败", "Up Err");
        a7r3_log_str("SDK_FTP=WIFI_UP_ERR\n");
        return -1;
    }
    if (!g_wpa_started && a7r3_sys2(FTP_SYS_ACCESS, (long)FTP_WPA_SOCK_PATH, 0L) == 0L) {
        g_wpa_started = 1;
        a7r3_log_str("SDK_FTP=WIFI_WPA_REUSE\n");
    }
    if (!g_wpa_started) {
        g_wifi_state = A7R3_TR("写WPA配置中", "WPA Conf");
        if (ftp_write_wpa_conf() != 0) {
            g_wifi_state = A7R3_TR("配置写入失败", "Conf Err");
            a7r3_log_str("SDK_FTP=WIFI_CONF_ERR\n");
            return -1;
        }
        a7r3_nanosleep_ms(300u);
        g_wifi_state = A7R3_TR("启动WPA中", "WPA Init");
        a7r3_log_str("SDK_FTP=WIFI_WPA_START\n");
        {
            int rc = ftp_run_exec(FTP_WPA_SUPP_BIN, wpa_argv, 10000u);
            if (rc != 0 && a7r3_sys2(FTP_SYS_ACCESS, (long)FTP_WPA_SOCK_PATH, 0L) != 0L) {
                g_wifi_state = (rc == -2) ? A7R3_TR("WPA超时", "WPA TMO") : A7R3_TR("WPA失败", "WPA Err");
                a7r3_log_str((rc == -2) ? "SDK_FTP=WIFI_WPA_TMO\n" : "SDK_FTP=WIFI_WPA_ERR\n");
                return -1;
            }
        }
        g_wpa_started = 1;
        /* Give WPA2-PSK ~3.5s to complete 4-way handshake */
        a7r3_nanosleep_ms(3500u);
    }
    g_wifi_state = A7R3_TR("等待DHCP中", "DHCP...");
    a7r3_log_str("SDK_FTP=WIFI_DHCP_START\n");
    /* Sony custom pump hardcodes /tmp_network/run/pump.sock and /tmp_network/dhcpd/dhclient.autoip */
    if (a7r3_sys2(FTP_SYS_ACCESS, (long)"/tmp_network/run", 0L) != 0L) {
        (void)a7r3_sys4(FTP_SYS_MOUNT, (long)"none", (long)"/tmp_network",
                        (long)"tmpfs", 0L, (long)"size=2048k", 0L);
        (void)a7r3_sys2(FTP_SYS_MKDIR, (long)"/tmp_network/run", 0755L);
        (void)a7r3_sys2(FTP_SYS_MKDIR, (long)"/tmp_network/dhcpd", 0755L);
    }
    {
        int rc = ftp_run_exec(FTP_PUMP_BIN, pump_argv, 15000u);
        /* Verify IPv4 directly via SIOCGIFADDR instead of trusting wait4 alone */
        struct {
            char    ifr_name[16];
            uint8_t ifr_addr[16];
        } ifr;
        int sfd, has_ip = 0;
        for (unsigned i = 0u; i < sizeof(ifr); i++) ((uint8_t *)&ifr)[i] = 0u;
        ifr.ifr_name[0] = 'w'; ifr.ifr_name[1] = 'l'; ifr.ifr_name[2] = 'a';
        ifr.ifr_name[3] = 'n'; ifr.ifr_name[4] = '0';
        sfd = (int)a7r3_sys3(FTP_SYS_SOCKET, FTP_AF_INET, FTP_SOCK_STREAM, 0);
        if (sfd >= 0) {
            if (a7r3_sys3(FTP_SYS_IOCTL, sfd, (long)FTP_SIOCGIFADDR, (long)&ifr) == 0L &&
                (ifr.ifr_addr[4] | ifr.ifr_addr[5] | ifr.ifr_addr[6] | ifr.ifr_addr[7]) != 0u)
                has_ip = 1;
            a7r3_close(sfd);
        }
        if (!has_ip && rc != 0) {
            g_wifi_state = (rc == -2) ? A7R3_TR("DHCP超时", "DHCP TMO") : A7R3_TR("DHCP失败", "DHCP Err");
            a7r3_log_str((rc == -2) ? "SDK_FTP=WIFI_DHCP_TMO\n" : "SDK_FTP=WIFI_DHCP_ERR\n");
            return -1;
        }
        if (!has_ip) {
            g_wifi_state = A7R3_TR("无IPv4", "No IP");
            a7r3_log_str("SDK_FTP=WIFI_NO_IP\n");
            return -1;
        }
    }
    g_wifi_up = 1;
    g_wifi_state = A7R3_TR("已连接", "Connected");
    a7r3_log_str("SDK_FTP=WIFI_OK\n");
    return 0;
}

static void ftp_wifi_stop_if_ours(void)
{
    if (!g_wifi_started_by_us) return;
    g_wifi_up = 0;
    g_wpa_started = 0;
    g_wifi_started_by_us = 0;
    (void)a7r3_sys2(A7R3_SYS_UNLINK, (long)FTP_WPA_CONF_PATH, 0L);
    if (g_stop_wlan) {
        (void)g_stop_wlan(0);
        a7r3_log_str("SDK_FTP=WIFI_STOP\n");
    }
}

static unsigned ftp_append_str(char *dst, unsigned cap, unsigned o, const char *s);
static unsigned ftp_append_u32(char *dst, unsigned cap, unsigned o, unsigned v);

static void ftp_hud_render(void)
{
    const int W = FTP_HUD_W, H = FTP_HUD_H;
    const uint16_t c_bg     = A7R3_RGBA4444(1, 1, 2, 0xe);
    const uint16_t c_border = A7R3_RGBA4444(5, 5, 6, 0xf);
    const uint16_t c_hdr    = A7R3_RGBA4444(2, 2, 4, 0xf);
    const uint16_t c_accent = A7R3_RGBA4444(0xf, 0xb, 0x2, 0xf);
    const uint16_t c_ok     = A7R3_RGBA4444(0x3, 0xf, 0x6, 0xf);
    const uint16_t c_err    = A7R3_RGBA4444(0xf, 0x3, 0x3, 0xf);
    const uint16_t c_txt    = A7R3_RGBA4444(0xf, 0xf, 0xf, 0xf);
    const uint16_t c_dim    = A7R3_RGBA4444(0xa, 0xa, 0xb, 0xf);
    uint16_t dot;
    char line[20];
    unsigned o, is_err, digest;

    if (!ftp_hud_can_show()) {
        ftp_hud_hide_now();
        return;
    }

    is_err = (g_ftp_state && (f_streq(g_ftp_state, "失败待重试") ||
                              f_streq(g_ftp_state, "Retry") ||
                              f_streq(g_ftp_state, "Wi-Fi未就绪") ||
                              f_streq(g_ftp_state, "No Wi-Fi"))) ? 1u : 0u;
    digest = (g_wifi_up ? 1u : 0u) |
             (is_err << 1) |
             (((unsigned)g_upload_mode & 3u) << 2) |
             ((g_pend_cnt & 0xffu) << 4) |
             ((g_uploaded_cnt & 0xffu) << 12) |
             (((g_last_kbps >> 6) & 0xfffu) << 20);
    if (g_ftp_hud_shown && digest == g_ftp_hud_digest)
        return; /* nothing changed: zero FB lock / ioctl contention */

    a7r3_draw_fill_rect_s(g_ftp_hud_img, W, W, H, 0, 0, W, H, c_bg);
    a7r3_draw_fill_rect_s(g_ftp_hud_img, W, W, H, 0, 0, W, 16, c_hdr);
    a7r3_draw_stroke_rect_s(g_ftp_hud_img, W, W, H, 0, 0, W, H, 1, c_border);

    /* Status dot: green=connected, red=error, amber=busy/connecting */
    dot = g_wifi_up ? c_ok : (g_pend_cnt > 0u ? c_accent : c_dim);
    if (is_err)
        dot = c_err;
    a7r3_draw_fill_rect_s(g_ftp_hud_img, W, W, H, W - 11, 5, 6, 6, dot);

    a7r3_draw_text_ascii_s(g_ftp_hud_img, W, W, H, 6, 4, "FTP", c_accent, 1);

    /* Mode tag */
    a7r3_draw_text_ascii_s(g_ftp_hud_img, W, W, H, 6, 20,
                           g_upload_mode == 0 ? "RAW" : (g_upload_mode == 1 ? "R+J" : "JPG"),
                           c_dim, 1);

    /* Pending / Uploaded counts */
    o = 0u;
    o = ftp_append_str(line, sizeof(line), o, "Q:");
    o = ftp_append_u32(line, sizeof(line), o, g_pend_cnt);
    (void)o;
    a7r3_draw_text_ascii_s(g_ftp_hud_img, W, W, H, 6, 31, line, c_txt, 1);

    o = 0u;
    o = ftp_append_str(line, sizeof(line), o, "OK:");
    o = ftp_append_u32(line, sizeof(line), o, g_uploaded_cnt);
    (void)o;
    a7r3_draw_text_ascii_s(g_ftp_hud_img, W, W, H, 6, 42, line, c_ok, 1);

    /* Last throughput (MB/s) */
    o = 0u;
    if (g_last_kbps > 0u) {
        unsigned mb_int = g_last_kbps / 1024u;
        unsigned mb_dec = ((g_last_kbps % 1024u) * 10u) / 1024u;
        o = ftp_append_u32(line, sizeof(line), o, mb_int);
        o = ftp_append_str(line, sizeof(line), o, ".");
        o = ftp_append_u32(line, sizeof(line), o, mb_dec);
        (void)ftp_append_str(line, sizeof(line), o, "M/s");
    } else {
        (void)ftp_append_str(line, sizeof(line), o, g_wifi_up ? "READY" : "WAIT");
    }
    a7r3_draw_text_ascii_s(g_ftp_hud_img, W, W, H, 6, 54, line, c_accent, 1);

    if (a7r3_fb_ftp_hud_set(FTP_HUD_X, FTP_HUD_Y, W, H, g_ftp_hud_img) == 0) {
        int was = g_ftp_hud_shown;
        unsigned now_ms = a7r3_now_ms();
        g_ftp_hud_shown = 1;
        g_ftp_hud_digest = digest;
        if (!was || (unsigned)(now_ms - a7r3_fb_last_ioctl_ms()) >= 100u)
            a7r3_fb_overlay_pump();
    }
}

static void *ftp_worker(void *arg)
{
    unsigned backoff_until = 0u;
    unsigned last_hud_ms = 0u;
    (void)arg;
    g_last_shot_seq = a7r3_shutter_sfx_get_shot_seq();
    while (!g_stop) {
        unsigned now = a7r3_now_ms();
        unsigned cur_seq;
        if (!g_enabled) {
            ftp_close_ctrl(1);
            ftp_hud_hide_now();
            a7r3_nanosleep_ms(300u);
            continue;
        }
        if (!g_cfg.valid) {
            load_cfg();
            if (!g_cfg.valid) {
                g_ftp_state = A7R3_TR("无有效FTP.CFG", "Bad FTP.CFG");
                ftp_hud_render();
                a7r3_nanosleep_ms(3000u);
                continue;
            }
            if (g_cfg.ssid[0] == '\0') g_wifi_state = A7R3_TR("外部管理", "Manual");
            g_ftp_state = A7R3_TR("待机", "Idle");
        }
        /* Edge-triggered auto-sync on shutter release (zero idle SD LED blink) */
        cur_seq = a7r3_shutter_sfx_get_shot_seq();
        if (cur_seq != g_last_shot_seq) {
            g_last_shot_seq = cur_seq;
            g_auto_scan_at = now + 2000u; /* wait for card write flush */
            g_auto_scan_pass = 1;
        }
        if (g_auto_scan_pass > 0 && (int)(now - g_auto_scan_at) >= 0) {
            g_scan_requested = 1;
            if (g_auto_scan_pass == 1) {
                g_auto_scan_pass = 2;
                g_auto_scan_at = now + 800u; /* second pass confirms size stability */
            } else {
                g_auto_scan_pass = 0;
            }
        }
        if (g_scan_requested) {
            int was_baseline = g_baseline_pending;
            g_scan_requested = 0;
            g_ftp_state = was_baseline ? A7R3_TR("初始化基线", "Baseline") : A7R3_TR("扫描中", "Scanning");
            ftp_hud_render();
            load_done_list();
            scan_sd_once();
            if (was_baseline) {
                g_baseline_pending = 0;
                g_pend_cnt = 0u;
                g_ftp_state = A7R3_TR("待机(仅新拍)", "Idle (new only)");
            } else {
                g_ftp_state = g_pend_cnt > 0u ? A7R3_TR("等待上传", "Queued") : A7R3_TR("无新文件", "Up to date");
            }
        }
        if (g_pend_cnt > 0u && (int)(now - backoff_until) >= 0) {
            if (ftp_wifi_ensure_up() != 0) {
                g_ftp_state = A7R3_TR("Wi-Fi未就绪", "No Wi-Fi");
                backoff_until = a7r3_now_ms() + FTP_RETRY_BACKOFF_MS;
                ftp_hud_render();
                a7r3_nanosleep_ms(500u);
                continue;
            }
            for (unsigned i = 0u; i < g_pend_cnt && g_enabled && !g_stop; i++) {
                if (!g_pend[i].stable) continue;
                g_ftp_state = A7R3_TR("上传中", "Uploading");
                ftp_hud_render();
                if (ftp_upload_file(&g_pend[i]) == 0) {
                    done_add_and_save(g_pend[i].rel);
                    g_uploaded_cnt++;
                    for (unsigned j = i + 1u; j < g_pend_cnt; j++)
                        g_pend[j - 1u] = g_pend[j];
                    g_pend_cnt--;
                    if (g_pend_cnt == 0u)
                        ftp_close_ctrl(1);
                    g_ftp_state = g_pend_cnt > 0u ? A7R3_TR("等待下一张", "Next...") : A7R3_TR("上传完成", "Done");
                    ftp_hud_render();
                    break;
                } else {
                    g_pend[i].fail_cnt++;
                    if (g_pend[i].fail_cnt >= 3u) {
                        /* Poison/corrupt/unreadable file: skip without marking FTP.DON
                         * so subsequent valid photos keep uploading instead of stalling. */
                        seen_add(g_pend[i].rel);
                        a7r3_log_str("SDK_FTP=SKIP_BAD_FILE\n");
                        for (unsigned j = i + 1u; j < g_pend_cnt; j++)
                            g_pend[j - 1u] = g_pend[j];
                        g_pend_cnt--;
                        g_ftp_state = g_pend_cnt > 0u ? A7R3_TR("已跳过异常文件", "Skipped bad") : A7R3_TR("待机", "Idle");
                        ftp_hud_render();
                        break;
                    }
                    g_ftp_state = A7R3_TR("失败待重试", "Retry");
                    a7r3_log_str("SDK_FTP=RETRY_LATER\n");
                    backoff_until = a7r3_now_ms() + FTP_RETRY_BACKOFF_MS;
                    ftp_hud_render();
                    break;
                }
            }
        }
        if ((unsigned)(now - last_hud_ms) >= 500u) {
            last_hud_ms = now;
            ftp_hud_render();
        }
        /* Adaptive idle backoff: drop polling from 4 Hz to 1 Hz when idle. */
        a7r3_nanosleep_ms((g_pend_cnt == 0u && g_auto_scan_pass == 0 && !g_scan_requested) ? 1000u : 250u);
    }
    return NULL;
}

int a7r3_ftp_sync_install(void)
{
    unsigned long fsys_base, mc_base;
    if (g_installed) return 0;
    g_installed = 1;
    g_enabled = 0;
    g_stop = 0;
    g_wifi_state = A7R3_TR("未启用", "Off");
    g_ftp_state  = A7R3_TR("已关闭", "Off");
    fsys_base = a7r3_mod_base("/libInfraFsys.so");
    if (fsys_base) {
        g_get_drv      = (ftp_fsys_get_drv_fn)(uintptr_t)(fsys_base + FSYS_GET_DRV_FROM_PATH);
        g_get_mutex    = (ftp_fsys_get_mutex_fn)(uintptr_t)(fsys_base + FSYS_GET_DEV_MUTEX_ID);
        g_unlock_dev   = (ftp_fsys_unlock_dev_fn)(uintptr_t)(fsys_base + FSYS_UNLOCK_DEVICE);
        g_mount_drives = (ftp_fsys_mount_drives_fn)(uintptr_t)(fsys_base + FSYS_GET_MOUNT_DRIVES);
        g_set_ctx      = (ftp_fsys_set_ctx_fn)(uintptr_t)(fsys_base + FSYS_SET_CONTEXT);
        g_fsfirst      = (ftp_prfile_fsfirst_fn)(uintptr_t)(fsys_base + FSYS_PRFILE_FSFIRST);
        g_fsnext       = (ftp_prfile_fsnext_fn)(uintptr_t)(fsys_base + FSYS_PRFILE_FSNEXT);
        g_pf2_open     = (ftp_pf2_fopen_fn)(uintptr_t)(fsys_base + FSYS_PF2_FOPEN);
        g_pf2_read     = (ftp_pf2_fread_fn)(uintptr_t)(fsys_base + FSYS_PF2_FREAD);
        g_pf2_close    = (ftp_pf2_fclose_fn)(uintptr_t)(fsys_base + FSYS_PF2_FCLOSE);
        g_ready = 1;
    }
    mc_base = a7r3_mod_base("/libInfraMediaCommon.so");
    if (mc_base) {
        g_t_opendir  = (ftp_tntfs_opendir_fn)(uintptr_t)(mc_base + MC_TNTFS_OPENDIR);
        g_t_closedir = (ftp_tntfs_closedir_fn)(uintptr_t)(mc_base + MC_TNTFS_CLOSEDIR);
        g_t_readdir  = (ftp_tntfs_readdir_fn)(uintptr_t)(mc_base + MC_TNTFS_READDIR);
        g_t_open     = (ftp_tntfs_fopen_fn)(uintptr_t)(mc_base + MC_TNTFS_FOPEN);
        g_t_close    = (ftp_tntfs_fclose_fn)(uintptr_t)(mc_base + MC_TNTFS_FCLOSE);
        g_t_read     = (ftp_tntfs_fread_fn)(uintptr_t)(mc_base + MC_TNTFS_FREAD);
    }
    a7r3_log_str(g_ready ? "SDK_FTP=READY\n" : "SDK_FTP=NO_FSYS\n");
    return 0;
}

void a7r3_ftp_sync_remove(void)
{
    if (!g_installed) return;
    g_enabled = 0;
    g_stop = 1;
    g_installed = 0;
}

void a7r3_ftp_sync_reset(void)
{
    a7r3_ftp_sync_set_enabled(0);
}

int a7r3_ftp_sync_is_ready(void)
{
    return g_ready;
}

int a7r3_ftp_sync_get_enabled(void)
{
    return g_enabled;
}

void a7r3_ftp_sync_set_enabled(int on)
{
    int want = on ? 1 : 0;
    if (!g_installed || !g_ready) return;
    if (want) {
        g_cfg.valid = 0; /* always reload A7R3EXT\FTP.CFG on each enable */
        g_done_loaded = 0;
        g_pend_cnt = 0u;
        g_seen_len = 0u;
        g_seen_buf[0] = '\0';
        hwm_reset_all();
        g_baseline_pending = 1; /* record existing files as high-water mark so queue starts at 0 */
        g_auto_scan_pass = 0;
        g_scan_requested = 1;
        g_ftp_hud_digest = 0u;
        if (!g_worker_started && pthread_create) {
            unsigned long tid = 0UL;
            g_stop = 0;
            if (pthread_create(&tid, NULL, ftp_worker, NULL) == 0)
                g_worker_started = 1;
        }
    }
    if (!want) {
        ftp_wifi_stop_if_ours();
        a7r3_fb_ftp_hud_hide();
        g_wifi_state = A7R3_TR("未启用", "Off");
        g_ftp_state = A7R3_TR("已关闭", "Off");
    }
    g_enabled = want;
    a7r3_log_str(want ? "SDK_FTP=ON\n" : "SDK_FTP=OFF\n");
}

int a7r3_ftp_sync_get_mode(void)
{
    return g_upload_mode;
}

void a7r3_ftp_sync_set_mode(int mode)
{
    if (mode < 0) mode = 0;
    if (mode > 2) mode = 2;
    if (g_upload_mode != mode) {
        g_upload_mode = mode;
        g_pend_cnt = 0u;
        if (g_enabled) g_scan_requested = 1;
    }
}

void a7r3_ftp_sync_trigger_scan(void)
{
    if (!g_installed || !g_ready || !g_enabled) return;
    g_done_loaded = 0;
    g_seen_len = 0u;
    g_seen_buf[0] = '\0';
    hwm_reset_all();
    g_baseline_pending = 0;
    g_scan_requested = 1;
    a7r3_log_str("SDK_FTP=SCAN_REQ\n");
}

void a7r3_ftp_sync_clear_queue(void)
{
    for (unsigned i = 0u; i < g_pend_cnt; i++) {
        hwm_advance(g_pend[i].drive, g_pend[i].rel);
        seen_add(g_pend[i].rel);
    }
    g_pend_cnt = 0u;
    g_auto_scan_pass = 0;
    g_scan_requested = 0;
    g_ftp_state = A7R3_TR("队列已清空", "Cleared");
    g_ftp_hud_digest = 0u;
    a7r3_log_str("SDK_FTP=QUEUE_CLR\n");
}

static unsigned ftp_append_str(char *dst, unsigned cap, unsigned o, const char *s)
{
    while (*s && o + 1u < cap) dst[o++] = *s++;
    dst[o] = '\0';
    return o;
}

static unsigned ftp_append_u32(char *dst, unsigned cap, unsigned o, unsigned v)
{
    char tmp[12];
    unsigned n = 0u;
    if (v == 0u) {
        if (o + 1u < cap) dst[o++] = '0';
        dst[o] = '\0';
        return o;
    }
    while (v > 0u && n < sizeof(tmp)) {
        tmp[n++] = (char)('0' + (v % 10u));
        v /= 10u;
    }
    while (n > 0u && o + 1u < cap) dst[o++] = tmp[--n];
    dst[o] = '\0';
    return o;
}

const char *a7r3_ftp_sync_wifi_status_str(void)
{
    return g_wifi_state ? g_wifi_state : A7R3_TR("未知", "Unknown");
}

const char *a7r3_ftp_sync_ftp_status_str(void)
{
    unsigned o = 0u;
    o = ftp_append_str(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, g_ftp_state ? g_ftp_state : A7R3_TR("未知", "Unknown"));
    o = ftp_append_str(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, A7R3_TR(" (待", " (Q:"));
    o = ftp_append_u32(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, g_pend_cnt);
    o = ftp_append_str(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, A7R3_TR("/完", "/OK:"));
    o = ftp_append_u32(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, g_uploaded_cnt);
    (void)ftp_append_str(g_ftp_status_buf, sizeof(g_ftp_status_buf), o, ")");
    return g_ftp_status_buf;
}

const char *a7r3_ftp_sync_local_ip_str(void)
{
    struct {
        char     ifr_name[16];
        uint8_t  ifr_addr[16];
    } ifr;
    int fd;
    unsigned o = 0u;
    for (unsigned i = 0u; i < sizeof(ifr); i++) ((uint8_t *)&ifr)[i] = 0u;
    ifr.ifr_name[0] = 'w'; ifr.ifr_name[1] = 'l'; ifr.ifr_name[2] = 'a';
    ifr.ifr_name[3] = 'n'; ifr.ifr_name[4] = '0';
    fd = (int)a7r3_sys3(FTP_SYS_SOCKET, FTP_AF_INET, FTP_SOCK_STREAM, 0);
    if (fd >= 0 && a7r3_sys3(FTP_SYS_IOCTL, fd, (long)FTP_SIOCGIFADDR, (long)&ifr) == 0L) {
        a7r3_close(fd);
        o = ftp_append_str(g_ip_str, sizeof(g_ip_str), o, A7R3_TR("本机IP: ", "IP: "));
        o = ftp_append_u32(g_ip_str, sizeof(g_ip_str), o, ifr.ifr_addr[4]);
        o = ftp_append_str(g_ip_str, sizeof(g_ip_str), o, ".");
        o = ftp_append_u32(g_ip_str, sizeof(g_ip_str), o, ifr.ifr_addr[5]);
        o = ftp_append_str(g_ip_str, sizeof(g_ip_str), o, ".");
        o = ftp_append_u32(g_ip_str, sizeof(g_ip_str), o, ifr.ifr_addr[6]);
        o = ftp_append_str(g_ip_str, sizeof(g_ip_str), o, ".");
        (void)ftp_append_u32(g_ip_str, sizeof(g_ip_str), o, ifr.ifr_addr[7]);
        return g_ip_str;
    }
    if (fd >= 0) a7r3_close(fd);
    return A7R3_TR("本机IP: 未获取", "IP: N/A");
}

const char *a7r3_ftp_sync_cfg_summary_str(void)
{
    unsigned o = 0u;
    if (!g_cfg.valid) return A7R3_TR("配置: 未读取FTP.CFG", "CFG: No FTP.CFG");
    o = ftp_append_str(g_cfg_str, sizeof(g_cfg_str), o, g_cfg.ssid[0] ? g_cfg.ssid : A7R3_TR("(手动Wi-Fi)", "(Manual Wi-Fi)"));
    o = ftp_append_str(g_cfg_str, sizeof(g_cfg_str), o, " -> ");
    o = ftp_append_str(g_cfg_str, sizeof(g_cfg_str), o, g_cfg.host);
    o = ftp_append_str(g_cfg_str, sizeof(g_cfg_str), o, ":");
    (void)ftp_append_u32(g_cfg_str, sizeof(g_cfg_str), o, g_cfg.port);
    return g_cfg_str;
}
