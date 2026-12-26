/* USB 3.0 PC Remote PTP raw burst offload module (integrated from Phase 1C).
 * Default OFF: stock PC Remote / Imaging Edge / Service Mode stay untouched
 * until the user enables "USB RAW直出" in Tab 7 or restores ptp_raw=1. */
#include "a7r3_ptp_raw.h"
#include "a7r3_kmod.h"
#include "a7r3_sys.h"
#include "../../experiments/phase1c_ptp_raw/a7r3_dma_abi.h"

#include <stddef.h>
#include <stdint.h>

#define SYS_IOCTL         54L
#define SYS_MPROTECT      125L
#define SYS_SCHED_YIELD   158L
#define PROT_READ         1
#define PROT_WRITE        2

#define RTLD_LAZY         0x00001
#define RTLD_NOLOAD       0x00004

#define PTP_TYPE_CMD      1
#define PTP_TYPE_DATA     2
#define PTP_TYPE_RESP     3
#define PTP_RESP_OK       0x2001

#define OP_INFO           0x9F01
#define OP_BENCH          0x9F02
#define OP_PULL_PA        0x9F03
#define OP_SLOTS          0x9F04
#define OP_FAST_DRAIN     0x9F05
#define OP_GET_OBJECT     0x1009U
#define HANDLE_PENDING_CAPTURE 0xffffc001U

#define BENCH_MAGIC       0x52423031U

#define USBCMN_RPC_TBL_OFF 0x1ad38U
#define SLOT_GET_BUFFER    0x27b8cU
#define SLOT_CLOSE         0x27ed8U
#define SLOT_RECV_DATA     0x27fdcU
#define SLOT_SEND_DATA     0x27fecU

extern int pthread_create(unsigned long *tid, const void *attr,
                          void *(*start_routine)(void *), void *arg)
    __attribute__((weak));
extern int pthread_detach(unsigned long tid) __attribute__((weak));

extern void *dlopen(const char *filename, int flags) __attribute__((weak));
extern void *dlsym(void *handle, const char *symbol) __attribute__((weak));
extern int dlclose(void *handle) __attribute__((weak));
extern int dl_iterate_phdr(int (*callback)(void *info, size_t size, void *data),
                           void *data) __attribute__((weak));

typedef void (*ptpt_getbuf_cb_t)(void *va, uint32_t size, uint32_t pa);
typedef int  (*ptpt_get_buffer_t)(ptpt_getbuf_cb_t cb);
typedef void (*ptpt_send_cb_t)(void *buf, int status, uint32_t unused_zero);
typedef int  (*ptpt_send_data_t)(const void *buf, uint32_t len, ptpt_send_cb_t cb);
typedef void (*ptpt_recv_cb_t)(void *buf, uint32_t len, int status);
typedef int  (*ptpt_recv_data_t)(void *buf, uint32_t len, ptpt_recv_cb_t cb);
typedef int  (*ptpt_close_t)(void);

struct map_info {
    uint32_t usbcmn_base;
    uint32_t ptp_base;
    uint32_t ptp_end;
    int usbcmn_found;
    int ptp_found;
};

struct dlphdr_min {
    uint32_t dlpi_addr;
    const char *dlpi_name;
    const void *dlpi_phdr;
    uint16_t dlpi_phnum;
};

static uint8_t g_sscomp_burst15[4] = { 0x0f, 0x00, 0x00, 0x00 };
static uint8_t g_small_tx_buf[64] __attribute__((aligned(64)));

static volatile int g_installed = 0;
static volatile int g_enabled = 0;
static volatile int g_stop = 0;
static volatile int g_worker_started = 0;
static volatile int g_ready = 0;
static volatile int g_dma_ready = 0;

static volatile int g_state_lock = 0;

static volatile int g_burst_patched = 0;
static uint32_t g_usbcmn_patched_base = 0;
static uint32_t g_sscomp0_slot = 0;
static uint32_t g_sscomp1_slot = 0;
static uint32_t g_sscomp0_orig = 0;
static uint32_t g_sscomp1_orig = 0;

static ptpt_get_buffer_t g_orig_get_buffer = NULL;
static ptpt_recv_data_t  g_orig_recv_data  = NULL;
static ptpt_send_data_t  g_orig_send_data  = NULL;
static ptpt_close_t      g_orig_close      = NULL;

static uint32_t g_slot_get_buffer = 0;
static uint32_t g_slot_recv_data  = 0;
static uint32_t g_slot_send_data  = 0;
static uint32_t g_slot_close      = 0;

static uint32_t g_libptp_base = 0;
static uint32_t g_libptp_end  = 0;
static volatile int g_hooks_installed = 0;
static volatile int g_send_hook_installed = 0;

static int      g_session_open = 0;
static uint32_t g_session_gen  = 0;
static void    *g_rx_buf       = NULL;
static uint32_t g_rx_max_len   = 0;
static ptpt_recv_cb_t   g_orig_recv_cb   = NULL;
static ptpt_getbuf_cb_t g_orig_getbuf_cb = NULL;

static void    *g_dma_va   = NULL;
static uint32_t g_dma_size = 0;
static uint32_t g_dma_pa   = 0;
static int      g_dma_dev_fd = -1;

static volatile int g_job_pending = 0;
static uint32_t g_job_opcode = 0;
static uint32_t g_job_tid    = 0;
static uint32_t g_job_p0     = 0;
static uint32_t g_job_p1     = 0;
static uint32_t g_job_p2     = 0;
static uint32_t g_job_gen    = 0;

static volatile int g_send_done   = 0;
static volatile int g_send_status = 0;

static volatile int g_fast_drain_enabled     = 0;
static volatile int g_drop_get_object_active = 0;
static uint32_t     g_drop_get_object_rem    = 0;
static int          g_in_drop_loop           = 0;
static void        *g_drop_pending_buf       = NULL;
static ptpt_send_cb_t g_drop_pending_cb      = NULL;

static char g_libptp_path[256];
static int  g_libptp_path_found = 0;
static unsigned g_last_tick_ms = 0;

static void state_lock(void)
{
    while (__sync_lock_test_and_set(&g_state_lock, 1))
        a7r3_sys4(SYS_SCHED_YIELD, 0, 0, 0, 0, 0, 0);
}

static void state_unlock(void)
{
    __sync_lock_release(&g_state_lock);
}

static size_t pr_str_len(const char *s)
{
    size_t n = 0;
    while (s && s[n]) n++;
    return n;
}

static int pr_str_contains(const char *hay, const char *needle)
{
    size_t nl = pr_str_len(needle);
    size_t i;
    if (!nl) return 1;
    for (i = 0; hay[i]; i++) {
        size_t j = 0;
        while (j < nl && hay[i + j] == needle[j]) j++;
        if (j == nl) return 1;
    }
    return 0;
}

static void pr_zero(void *p, size_t n)
{
    uint8_t *b = (uint8_t *)p;
    size_t i;
    for (i = 0; i < n; i++) b[i] = 0U;
}

static uint16_t rd16le(const uint8_t *p)
{
    return (uint16_t)((uint16_t)p[0] | ((uint16_t)p[1] << 8));
}

static uint32_t rd32le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr16le(uint8_t *p, uint16_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8) & 0xffU);
}

static void wr32le(uint8_t *p, uint32_t v)
{
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8) & 0xffU);
    p[2] = (uint8_t)((v >> 16) & 0xffU);
    p[3] = (uint8_t)((v >> 24) & 0xffU);
}

static uint32_t read_u32_v(uint32_t addr)
{
    const volatile uint8_t *p = (const volatile uint8_t *)(uintptr_t)addr;
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void write_u32_v(uint32_t addr, uint32_t v)
{
    volatile uint8_t *p = (volatile uint8_t *)(uintptr_t)addr;
    p[0] = (uint8_t)(v & 0xffU);
    p[1] = (uint8_t)((v >> 8) & 0xffU);
    p[2] = (uint8_t)((v >> 16) & 0xffU);
    p[3] = (uint8_t)((v >> 24) & 0xffU);
}

static uint32_t parse_hex(const char **pp)
{
    const char *p = *pp;
    uint32_t v = 0;
    for (;;) {
        char c = *p;
        uint32_t d;
        if (c >= '0' && c <= '9') d = (uint32_t)(c - '0');
        else if (c >= 'a' && c <= 'f') d = (uint32_t)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F') d = (uint32_t)(c - 'A' + 10);
        else break;
        v = (v << 4) | d;
        p++;
    }
    *pp = p;
    return v;
}

static int parse_map_line(const char *line, uint32_t *start_out,
                          uint32_t *end_out, uint32_t *off_out, char perms[5])
{
    const char *p = line;
    uint32_t start = parse_hex(&p);
    uint32_t end;
    uint32_t off;
    int i;
    if (*p != '-') return 0;
    p++;
    end = parse_hex(&p);
    while (*p == ' ') p++;
    for (i = 0; i < 4; i++) perms[i] = *p ? *p++ : '-';
    perms[4] = 0;
    while (*p == ' ') p++;
    off = parse_hex(&p);
    *start_out = start;
    *end_out = end;
    *off_out = off;
    return 1;
}

static void process_map_line(const char *line, struct map_info *m)
{
    int want_usb = pr_str_contains(line, "libInfraUsbCmn.so");
    int want_ptp = pr_str_contains(line, "libptp.so");
    uint32_t start = 0, end = 0, off = 0, base;
    char perms[5];

    if (!want_usb && !want_ptp) return;
    if (!parse_map_line(line, &start, &end, &off, perms)) return;
    base = start - off;

    if (want_usb) {
        if (!m->usbcmn_found || base < m->usbcmn_base) m->usbcmn_base = base;
        m->usbcmn_found = 1;
    }
    if (want_ptp) {
        if (!m->ptp_found || base < m->ptp_base) m->ptp_base = base;
        if (!m->ptp_found || end > m->ptp_end) m->ptp_end = end;
        m->ptp_found = 1;
    }
}

static void scan_maps(struct map_info *m)
{
    int fd;
    char buf[2048];
    char line[512];
    int lp = 0;

    pr_zero(m, sizeof(*m));
    fd = a7r3_open("/proc/self/maps", A7R3_O_RDONLY, 0);
    if (fd < 0) return;

    for (;;) {
        long n = a7r3_read(fd, buf, sizeof(buf));
        long i;
        if (n <= 0) break;
        for (i = 0; i < n; i++) {
            char c = buf[i];
            if (c == '\n') {
                line[lp] = 0;
                if (lp > 0) process_map_line(line, m);
                lp = 0;
            } else if (lp < (int)sizeof(line) - 1) {
                line[lp++] = c;
            }
        }
    }
    if (lp > 0) {
        line[lp] = 0;
        process_map_line(line, m);
    }
    a7r3_close(fd);
}

static int page_writable(uint32_t addr)
{
    int fd = a7r3_open("/proc/self/maps", A7R3_O_RDONLY, 0);
    char buf[2048];
    char line[512];
    int lp = 0, writable = 0, done = 0;

    if (fd < 0) return 0;
    for (;;) {
        long n = a7r3_read(fd, buf, sizeof(buf));
        long i;
        if (n <= 0) break;
        for (i = 0; i < n && !done; i++) {
            char c = buf[i];
            if (c == '\n') {
                uint32_t start = 0, end = 0, off = 0;
                char perms[5];
                line[lp] = 0;
                if (lp > 0 && parse_map_line(line, &start, &end, &off, perms)) {
                    if (addr >= start && addr < end) {
                        writable = (perms[1] == 'w');
                        done = 1;
                    }
                }
                lp = 0;
            } else if (lp < (int)sizeof(line) - 1) {
                line[lp++] = c;
            }
        }
        if (done) break;
    }
    a7r3_close(fd);
    return writable;
}

static int patch_word(uint32_t addr, uint32_t val)
{
    if (!page_writable(addr)) {
        long r = a7r3_sys4(SYS_MPROTECT, (long)(addr & ~0xfffU), 4096L,
                           PROT_READ | PROT_WRITE, 0, 0, 0);
        if (r < 0) return -1;
    }
    __sync_synchronize();
    write_u32_v(addr, val);
    __sync_synchronize();
    return 0;
}

static int patch_usbcmn_burst(uint32_t base)
{
    uint32_t rpc_tbl = base + USBCMN_RPC_TBL_OFF;
    uint32_t cfg_ss = read_u32_v(rpc_tbl + 0x28U);
    uint32_t intf_ss, alt_ss, eps_ss, ep0_addr, ep1_addr;
    uint32_t p0_addr, p1_addr, new_ptr;

    if (!cfg_ss) return -1;
    intf_ss = read_u32_v(cfg_ss + 0x04U);
    if (!intf_ss) return -1;
    alt_ss = read_u32_v(intf_ss + 0x04U);
    if (!alt_ss) return -1;
    eps_ss = read_u32_v(alt_ss + 0x04U);
    if (!eps_ss) return -1;

    ep0_addr = (uint32_t)((const volatile uint8_t *)(uintptr_t)(eps_ss + 0x02U))[0];
    ep1_addr = (uint32_t)((const volatile uint8_t *)(uintptr_t)(eps_ss + 0x16U))[0];
    if (ep0_addr != 0x81U || ep1_addr != 0x02U) return -2;

    p0_addr = eps_ss + 0x10U;
    p1_addr = eps_ss + 0x24U;
    g_sscomp0_orig = read_u32_v(p0_addr);
    g_sscomp1_orig = read_u32_v(p1_addr);
    g_sscomp0_slot = p0_addr;
    g_sscomp1_slot = p1_addr;

    new_ptr = (uint32_t)(uintptr_t)g_sscomp_burst15;
    write_u32_v(p0_addr, new_ptr);
    write_u32_v(p1_addr, new_ptr);
    __sync_synchronize();
    if (read_u32_v(p0_addr) != new_ptr || read_u32_v(p1_addr) != new_ptr) return -3;

    g_usbcmn_patched_base = base;
    g_burst_patched = 1;
    a7r3_log_str("SDK_PTP_RAW=BURST15_OK\n");
    return 0;
}

static void restore_usbcmn_burst(uint32_t maps_usb_base)
{
    if (!g_burst_patched) return;
    if (maps_usb_base != 0U && maps_usb_base == g_usbcmn_patched_base) {
        if (g_sscomp0_slot && g_sscomp0_orig) write_u32_v(g_sscomp0_slot, g_sscomp0_orig);
        if (g_sscomp1_slot && g_sscomp1_orig) write_u32_v(g_sscomp1_slot, g_sscomp1_orig);
        __sync_synchronize();
        a7r3_log_str("SDK_PTP_RAW=BURST_RESTORED\n");
    }
    g_burst_patched = 0;
    g_usbcmn_patched_base = 0;
    g_sscomp0_slot = 0;
    g_sscomp1_slot = 0;
    g_sscomp0_orig = 0;
    g_sscomp1_orig = 0;
}

static void build_ptp_hdr(uint8_t out[12], uint32_t clen,
                          uint16_t type, uint16_t code, uint32_t tid)
{
    wr32le(out + 0, clen);
    wr16le(out + 4, type);
    wr16le(out + 6, code);
    wr32le(out + 8, tid);
}

static void proxy_send_cb(void *buf, int status, uint32_t unused_zero)
{
    (void)buf;
    (void)unused_zero;
    g_send_status = status;
    __sync_synchronize();
    g_send_done = 1;
}

static int send_async_start(const void *buf, uint32_t len)
{
    ptpt_send_data_t fn;
    state_lock();
    fn = g_orig_send_data;
    state_unlock();
    if (!fn || !buf || len == 0U) return -1;

    g_send_status = 0;
    __sync_synchronize();
    g_send_done = 0;
    return fn(buf, len, proxy_send_cb);
}

static int send_async_wait(void)
{
    unsigned t0 = a7r3_now_ms();
    while (!g_send_done) {
        if ((unsigned)(a7r3_now_ms() - t0) > 5000U) return -110;
        a7r3_sys4(SYS_SCHED_YIELD, 0, 0, 0, 0, 0, 0);
    }
    return (g_send_status < 0) ? g_send_status : 0;
}

static int send_sync(const void *buf, uint32_t len)
{
    int rc = send_async_start(buf, len);
    if (rc < 0) return rc;
    return send_async_wait();
}

static void proxy_getbuf_cb(void *va, uint32_t size, uint32_t pa)
{
    ptpt_getbuf_cb_t orig_cb;
    state_lock();
    g_dma_va = va;
    g_dma_size = size;
    g_dma_pa = pa;
    orig_cb = g_orig_getbuf_cb;
    state_unlock();
    if (orig_cb) orig_cb(va, size, pa);
}

static int hook_ptpt_get_buffer(ptpt_getbuf_cb_t cb)
{
    ptpt_get_buffer_t fn;
    state_lock();
    g_orig_getbuf_cb = cb;
    fn = g_orig_get_buffer;
    state_unlock();
    return fn ? fn(proxy_getbuf_cb) : -1;
}

static void proxy_recv_cb(void *buf, uint32_t len, int status)
{
    void *rx_fallback;
    ptpt_recv_cb_t orig_cb;
    int open;
    uint32_t gen;
    const uint8_t *cmd;

    state_lock();
    rx_fallback = g_rx_buf;
    orig_cb = g_orig_recv_cb;
    open = g_session_open;
    gen = g_session_gen;
    state_unlock();

    cmd = (const uint8_t *)(buf ? buf : rx_fallback);
    if (status == 0 && cmd && len >= 12U) {
        uint32_t clen  = rd32le(cmd + 0);
        uint16_t ctype = rd16le(cmd + 4);
        uint16_t code  = rd16le(cmd + 6);
        uint32_t tid   = rd32le(cmd + 8);
        if (ctype == PTP_TYPE_CMD && clen >= 12U && clen <= len &&
            (code == OP_INFO || code == OP_BENCH ||
             code == OP_PULL_PA || code == OP_SLOTS ||
             code == OP_FAST_DRAIN)) {
            uint32_t p0 = (clen >= 16U) ? rd32le(cmd + 12) : 0U;
            uint32_t p1 = (clen >= 20U) ? rd32le(cmd + 16) : 0U;
            uint32_t p2 = (clen >= 24U) ? rd32le(cmd + 20) : 0U;
            int queued = 0;
            state_lock();
            if (open && g_session_open && g_session_gen == gen && !g_job_pending) {
                g_job_opcode = code;
                g_job_tid = tid;
                g_job_p0 = p0;
                g_job_p1 = p1;
                g_job_p2 = p2;
                g_job_gen = gen;
                __sync_synchronize();
                g_job_pending = 1;
                queued = 1;
            }
            state_unlock();
            if (queued) return;
        } else if (ctype == PTP_TYPE_CMD && clen >= 16U && clen <= len &&
                   code == OP_GET_OBJECT) {
            uint32_t handle = rd32le(cmd + 12);
            if (g_fast_drain_enabled && handle == HANDLE_PENDING_CAPTURE) {
                state_lock();
                g_drop_get_object_active = 1;
                g_drop_get_object_rem = 0U;
                state_unlock();
            }
        }
    }
    if (orig_cb) orig_cb(buf, len, status);
}

static int hook_ptpt_send_data(const void *buf, uint32_t len, ptpt_send_cb_t cb)
{
    ptpt_send_data_t orig;
    int active;
    int drop_this = 0;

    state_lock();
    orig = g_orig_send_data;
    active = g_drop_get_object_active;
    if (active && buf && len > 0U) {
        if (g_drop_get_object_rem == 0U && len >= 12U) {
            const uint8_t *p = (const uint8_t *)buf;
            uint16_t ptype = rd16le(p + 4);
            uint16_t pcode = rd16le(p + 6);
            if (ptype == PTP_TYPE_DATA && pcode == OP_GET_OBJECT) {
                uint32_t clen = rd32le(p + 0);
                g_drop_get_object_rem = (clen > len) ? (clen - len) : 0U;
                drop_this = 1;
            } else if (ptype == PTP_TYPE_RESP) {
                g_drop_get_object_active = 0;
                g_drop_get_object_rem = 0U;
            }
        } else if (g_drop_get_object_rem > 0U) {
            g_drop_get_object_rem = (g_drop_get_object_rem > len)
                                        ? (g_drop_get_object_rem - len)
                                        : 0U;
            drop_this = 1;
        }
    }
    state_unlock();

    if (drop_this) {
        if (!cb) return 0;
        if (g_in_drop_loop) {
            g_drop_pending_buf = (void *)(uintptr_t)buf;
            g_drop_pending_cb = cb;
            return 0;
        }
        g_in_drop_loop = 1;
        g_drop_pending_buf = (void *)(uintptr_t)buf;
        g_drop_pending_cb = cb;
        while (g_drop_pending_cb != NULL) {
            void *cur_buf = g_drop_pending_buf;
            ptpt_send_cb_t cur_cb = g_drop_pending_cb;
            g_drop_pending_buf = NULL;
            g_drop_pending_cb = NULL;
            cur_cb(cur_buf, 0, 0);
        }
        g_in_drop_loop = 0;
        return 0;
    }

    return orig ? orig(buf, len, cb) : -1;
}

static int hook_ptpt_recv_data(void *buf, uint32_t len, ptpt_recv_cb_t cb)
{
    ptpt_recv_data_t fn;
    state_lock();
    g_rx_buf = buf;
    g_rx_max_len = len;
    g_orig_recv_cb = cb;
    g_session_open = 1;
    g_session_gen++;
    g_job_pending = 0;
    fn = g_orig_recv_data;
    state_unlock();
    return fn ? fn(buf, len, proxy_recv_cb) : -1;
}

static int hook_ptpt_close(void)
{
    ptpt_close_t fn;
    int rc;
    state_lock();
    g_session_open = 0;
    g_session_gen++;
    g_job_pending = 0;
    fn = g_orig_close;
    state_unlock();
    rc = fn ? fn() : 0;
    state_lock();
    g_dma_va = NULL;
    g_dma_size = 0;
    g_dma_pa = 0;
    g_rx_buf = NULL;
    g_rx_max_len = 0;
    state_unlock();
    return rc;
}

static uint32_t adjust_chunk_1024(uint32_t chunk)
{
    if (chunk > 1024U && (chunk % 1024U) == 0U) chunk -= 512U;
    return chunk;
}

static uint32_t calc_max_chunk(uint32_t cap)
{
    if (cap < 4096U) return cap;
    return adjust_chunk_1024(cap);
}

static uint8_t *pick_tx_buffer(uint32_t *out_cap)
{
    void *dma, *rx;
    uint32_t dsize, rxlen;
    uintptr_t base, rxp;

    state_lock();
    dma = g_dma_va;
    dsize = g_dma_size;
    rx = g_rx_buf;
    rxlen = g_rx_max_len;
    state_unlock();

    base = (uintptr_t)dma;
    rxp = (uintptr_t)rx;
    if (dma && dsize >= 8192U && rx) {
        if (rxp == base) {
            uint32_t guard = (rxlen + 4095U) & ~4095U;
            if (guard < dsize && (dsize - guard) >= 4096U) {
                *out_cap = dsize - guard;
                return (uint8_t *)base + guard;
            }
            guard = (dsize / 2U) & ~4095U;
            if (guard > 0U && guard < dsize && (dsize - guard) >= 4096U) {
                *out_cap = dsize - guard;
                return (uint8_t *)base + guard;
            }
        } else if (rxp > base && rxp < (base + dsize)) {
            uint32_t cap = (uint32_t)(rxp - base);
            if (cap >= 4096U) {
                *out_cap = cap;
                return (uint8_t *)base;
            }
        } else {
            *out_cap = dsize;
            return (uint8_t *)base;
        }
    }
    if (dma && dsize >= 4096U) { *out_cap = dsize; return (uint8_t *)dma; }
    if (rx && rxlen >= 4096U)  { *out_cap = rxlen; return (uint8_t *)rx; }
    if (dma && dsize >= 12U)   { *out_cap = dsize; return (uint8_t *)dma; }
    *out_cap = (uint32_t)sizeof(g_small_tx_buf);
    return g_small_tx_buf;
}

static int ensure_dma_dev(void)
{
    int fd;
    if (g_dma_dev_fd >= 0) return g_dma_dev_fd;
    fd = a7r3_open(A7R3_DMA_DEV_PATH, A7R3_O_RDWR, 0);
    if (fd >= 0) { g_dma_dev_fd = fd; return fd; }
    fd = a7r3_open(A7R3_DMA_DEV_ALT, A7R3_O_RDWR, 0);
    if (fd >= 0) { g_dma_dev_fd = fd; return fd; }
    return -1;
}

static int query_dma_slots(struct a7r3_dma_slots_info *out)
{
    int fd;
    pr_zero(out, sizeof(*out));
    fd = ensure_dma_dev();
    if (fd < 0) return -1;
    return (a7r3_sys4(SYS_IOCTL, (long)fd, (long)A7R3_DMA_IOC_SLOTS,
                      (long)(uintptr_t)out, 0, 0, 0) < 0) ? -1 : 0;
}

static int dma_copy_chunk(uint32_t src_pa, uint32_t dst_pa, uint32_t len)
{
    struct a7r3_dma_copy_req req;
    int fd = ensure_dma_dev();
    if (fd < 0) return -19;
    req.src_pa = src_pa;
    req.dst_pa = dst_pa;
    req.len = len;
    req.flags = 0U;
    req.status = 0;
    if (a7r3_sys4(SYS_IOCTL, (long)fd, (long)A7R3_DMA_IOC_COPY,
                  (long)(uintptr_t)&req, 0, 0, 0) < 0) return -5;
    return (int)req.status;
}

static void handle_info(uint32_t tid)
{
    uint32_t tx_cap = 0;
    uint8_t *tx = pick_tx_buffer(&tx_cap);
    uint32_t max_chunk = calc_max_chunk(tx_cap);
    uint32_t dma_size, dma_pa, flags = 0;
    int have_dma, have_dma_dev;
    struct a7r3_dma_slots_info sinfo;
    uint8_t *send_buf;

    state_lock();
    dma_size = g_dma_size;
    dma_pa = g_dma_pa;
    have_dma = (g_dma_va != NULL && g_dma_size != 0U);
    state_unlock();

    have_dma_dev = (query_dma_slots(&sinfo) == 0);
    if (g_burst_patched) flags |= 1U;
    if (have_dma) flags |= 2U;
    if (have_dma_dev && dma_pa != 0U) flags |= 4U;
    if (have_dma_dev && sinfo.armed != 0U) flags |= 8U;
    if (g_send_hook_installed) flags |= 16U;

    send_buf = (tx && tx_cap >= 36U) ? tx : g_small_tx_buf;
    build_ptp_hdr(send_buf, 36U, PTP_TYPE_DATA, OP_INFO, tid);
    wr32le(send_buf + 12, BENCH_MAGIC);
    wr32le(send_buf + 16, dma_size);
    wr32le(send_buf + 20, max_chunk);
    wr32le(send_buf + 24, sinfo.write_seq);
    wr32le(send_buf + 28, A7R3_CRAW_SLOT_STRIDE);
    wr32le(send_buf + 32, flags);
    if (send_sync(send_buf, 36U) == 0) {
        build_ptp_hdr(send_buf, 12U, PTP_TYPE_RESP, PTP_RESP_OK, tid);
        (void)send_sync(send_buf, 12U);
    }
}

static void handle_slots(uint32_t tid)
{
    uint32_t tx_cap = 0;
    uint8_t *tx = pick_tx_buffer(&tx_cap);
    uint8_t fallback[2200];
    struct a7r3_dma_slots_info sinfo;
    uint32_t clen = 12U + (uint32_t)sizeof(sinfo);
    uint8_t *send_buf = (tx && tx_cap >= clen) ? tx : fallback;
    const uint8_t *sp = (const uint8_t *)&sinfo;
    size_t i;

    (void)query_dma_slots(&sinfo);
    build_ptp_hdr(send_buf, clen, PTP_TYPE_DATA, OP_SLOTS, tid);
    for (i = 0; i < sizeof(sinfo); i++) send_buf[12U + i] = sp[i];
    __sync_synchronize();
    if (send_sync(send_buf, clen) == 0) {
        build_ptp_hdr(send_buf, 12U, PTP_TYPE_RESP, PTP_RESP_OK, tid);
        (void)send_sync(send_buf, 12U);
    }
}

static void handle_bench(uint32_t tid, uint32_t p0, uint32_t p1)
{
    uint32_t mb = p0;
    uint32_t tx_cap = 0;
    uint8_t *tx = pick_tx_buffer(&tx_cap);
    uint32_t max_chunk = calc_max_chunk(tx_cap);
    uint32_t chunk, total, first_len, sent, seq = 0;
    int rc;

    if (mb < 1U) mb = 1U;
    if (mb > 256U) mb = 256U;
    if (!tx || max_chunk < 4096U) {
        uint8_t resp[12];
        build_ptp_hdr(resp, 12U, PTP_TYPE_RESP, 0x2002U, tid);
        (void)send_sync(resp, 12U);
        return;
    }

    chunk = p1;
    if (chunk < 4096U) chunk = 4096U;
    if (chunk > max_chunk) chunk = max_chunk;
    chunk = adjust_chunk_1024(chunk);

    total = 12U + mb * 1048576U;
    build_ptp_hdr(tx, total, PTP_TYPE_DATA, OP_BENCH, tid);
    wr32le(tx + 12, BENCH_MAGIC);
    wr32le(tx + 16, seq++);
    __sync_synchronize();

    first_len = (total <= chunk) ? total : chunk;
    rc = send_sync(tx, first_len);
    sent = first_len;
    while (rc == 0 && sent < total) {
        uint32_t rem = total - sent;
        uint32_t n = (rem <= chunk) ? rem : chunk;
        wr32le(tx + 0, BENCH_MAGIC);
        wr32le(tx + 4, seq++);
        __sync_synchronize();
        rc = send_sync(tx, n);
        if (rc != 0) break;
        sent += n;
    }
    if (rc == 0) {
        build_ptp_hdr(tx, 12U, PTP_TYPE_RESP, PTP_RESP_OK, tid);
        (void)send_sync(tx, 12U);
    }
}

static void handle_pull_pa(uint32_t tid, uint32_t p0, uint32_t p1, uint32_t p2)
{
    void *dma_va;
    uint32_t dma_size, dma_pa, half_stride, max_chunk;
    uint32_t src_pa, total_bytes, chunk, first_n, sent, dma_off, cur_n;
    uint8_t *bufs[2];
    uint32_t pas[2];
    int cur, dma_rc, rc;

    state_lock();
    dma_va = g_dma_va;
    dma_size = g_dma_size;
    dma_pa = g_dma_pa;
    state_unlock();

    if (ensure_dma_dev() < 0 || !dma_va || dma_pa == 0U || dma_size < 16384U) {
        uint8_t resp[12];
        build_ptp_hdr(resp, 12U, PTP_TYPE_RESP, 0x2002U, tid);
        (void)send_sync(resp, 12U);
        return;
    }

    half_stride = (dma_size / 2U) & ~4095U;
    max_chunk = calc_max_chunk(half_stride);
    if (half_stride < 8192U || max_chunk < 4096U) {
        uint8_t resp[12];
        build_ptp_hdr(resp, 12U, PTP_TYPE_RESP, 0x2002U, tid);
        (void)send_sync(resp, 12U);
        return;
    }

    src_pa = p0;
    total_bytes = p1;
    if (src_pa == 0U) {
        struct a7r3_dma_slots_info sinfo;
        if (query_dma_slots(&sinfo) != 0 || sinfo.last_pa == 0U) {
            uint8_t resp[12];
            build_ptp_hdr(resp, 12U, PTP_TYPE_RESP, 0x200FU, tid);
            (void)send_sync(resp, 12U);
            return;
        }
        src_pa = sinfo.last_pa;
        if (total_bytes == 0U && sinfo.last_bytes != 0U)
            total_bytes = sinfo.last_bytes;
    }
    if (total_bytes == 0U) total_bytes = A7R3_CRAW_FRAME_BYTES;
    if (total_bytes < 4096U) total_bytes = 4096U;
    if (total_bytes > 64U * 1048576U) total_bytes = 64U * 1048576U;

    chunk = (p2 != 0U) ? p2 : max_chunk;
    if (chunk < 4096U) chunk = 4096U;
    if (chunk > max_chunk) chunk = max_chunk;
    chunk = adjust_chunk_1024(chunk) & ~3U;

    bufs[0] = (uint8_t *)dma_va;
    bufs[1] = (uint8_t *)dma_va + half_stride;
    pas[0]  = dma_pa;
    pas[1]  = dma_pa + half_stride;

    first_n = (total_bytes <= chunk) ? total_bytes : chunk;
    dma_rc = dma_copy_chunk(src_pa, pas[1], first_n);
    if (dma_rc != 0) {
        build_ptp_hdr(bufs[0], 12U, PTP_TYPE_RESP, 0x2002U, tid);
        (void)send_sync(bufs[0], 12U);
        return;
    }

    build_ptp_hdr(bufs[0], 12U + total_bytes, PTP_TYPE_DATA, OP_PULL_PA, tid);
    __sync_synchronize();
    rc = send_sync(bufs[0], 12U);

    sent = 0U;
    dma_off = first_n;
    cur = 1;
    cur_n = first_n;
    while (rc == 0 && sent < total_bytes) {
        uint32_t next_n = 0U;
        rc = send_async_start(bufs[cur], cur_n);
        if (rc != 0) break;

        if (dma_off < total_bytes) {
            uint32_t rem_dma = total_bytes - dma_off;
            next_n = (rem_dma <= chunk) ? rem_dma : chunk;
            dma_rc = dma_copy_chunk(src_pa + dma_off, pas[cur ^ 1], next_n);
            dma_off += next_n;
        } else {
            dma_rc = 0;
        }

        rc = send_async_wait();
        if (rc == 0 && dma_rc != 0) rc = dma_rc;
        if (rc != 0) break;

        sent += cur_n;
        cur ^= 1;
        cur_n = next_n;
    }

    build_ptp_hdr(bufs[0], 12U, PTP_TYPE_RESP, (rc == 0) ? PTP_RESP_OK : 0x2002U, tid);
    (void)send_sync(bufs[0], 12U);
}

static void handle_job(uint32_t op, uint32_t tid, uint32_t p0, uint32_t p1, uint32_t p2)
{
    if (op == OP_INFO) handle_info(tid);
    else if (op == OP_BENCH) handle_bench(tid, p0, p1);
    else if (op == OP_PULL_PA) handle_pull_pa(tid, p0, p1, p2);
    else if (op == OP_SLOTS) handle_slots(tid);
    else if (op == OP_FAST_DRAIN) {
        uint32_t tx_cap = 0;
        uint8_t *tx = pick_tx_buffer(&tx_cap);
        uint8_t fallback[12];
        uint8_t *send_buf = (tx && tx_cap >= 12U) ? tx : fallback;
        state_lock();
        g_fast_drain_enabled = (p0 != 0U) ? 1 : 0;
        g_drop_get_object_active = 0;
        g_drop_get_object_rem = 0U;
        state_unlock();
        build_ptp_hdr(send_buf, 12U, PTP_TYPE_RESP, PTP_RESP_OK, tid);
        __sync_synchronize();
        (void)send_sync(send_buf, 12U);
    }
}

static void rearm_rx(uint32_t gen)
{
    void *rb = NULL;
    uint32_t rlen = 0;
    ptpt_recv_data_t fn = NULL;
    state_lock();
    if (g_session_open && g_session_gen == gen && g_rx_buf && g_orig_recv_data) {
        rb = g_rx_buf;
        rlen = g_rx_max_len;
        fn = g_orig_recv_data;
    }
    state_unlock();
    if (fn && rb) (void)fn(rb, rlen, proxy_recv_cb);
}

static void *ptp_raw_worker(void *arg)
{
    (void)arg;
    while (!g_stop) {
        uint32_t op = 0, tid = 0, p0 = 0, p1 = 0, p2 = 0, gen = 0;
        int have = 0;
        state_lock();
        if (g_job_pending) {
            op = g_job_opcode;
            tid = g_job_tid;
            p0 = g_job_p0;
            p1 = g_job_p1;
            p2 = g_job_p2;
            gen = g_job_gen;
            g_job_pending = 0;
            have = 1;
        }
        state_unlock();
        if (!have) {
            a7r3_nanosleep_ms(1u);
            continue;
        }
        handle_job(op, tid, p0, p1, p2);
        rearm_rx(gen);
    }
    g_worker_started = 0;
    return NULL;
}

static int find_libptp_path_cb(void *info_ptr, size_t size, void *data)
{
    const struct dlphdr_min *info = (const struct dlphdr_min *)info_ptr;
    const char *s;
    size_t n, i;
    (void)size;
    (void)data;
    if (!info || !info->dlpi_name) return 0;
    if (!pr_str_contains(info->dlpi_name, "libptp.so")) return 0;
    s = info->dlpi_name;
    n = pr_str_len(s);
    if (n >= sizeof(g_libptp_path)) n = sizeof(g_libptp_path) - 1;
    for (i = 0; i < n; i++) g_libptp_path[i] = s[i];
    g_libptp_path[n] = 0;
    g_libptp_path_found = 1;
    return 1;
}

static uint32_t resolve_ptpt(uint32_t base, uint32_t end, uint32_t slot_off,
                             void *handle, const char *name)
{
    uint32_t raw = read_u32_v(base + slot_off);
    void *sym;
    uint32_t a;
    if (raw != 0U && (raw < base || raw >= end)) return raw;
    if (dlsym && handle) {
        sym = dlsym(handle, name);
        a = (uint32_t)(uintptr_t)sym;
        if (a != 0U && (a < base || a >= end)) return a;
    }
    if (dlsym) {
        sym = dlsym((void *)0, name);
        a = (uint32_t)(uintptr_t)sym;
        if (a != 0U && (a < base || a >= end)) return a;
    }
    return 0U;
}

static void clear_hook_state(void)
{
    state_lock();
    g_session_open = 0;
    g_session_gen++;
    g_job_pending = 0;
    g_orig_get_buffer = NULL;
    g_orig_recv_data  = NULL;
    g_orig_send_data  = NULL;
    g_orig_close      = NULL;
    g_orig_recv_cb    = NULL;
    g_orig_getbuf_cb  = NULL;
    g_rx_buf = NULL;
    g_rx_max_len = 0;
    g_dma_va = NULL;
    g_dma_size = 0;
    g_dma_pa = 0;
    g_slot_get_buffer = 0;
    g_slot_recv_data  = 0;
    g_slot_send_data  = 0;
    g_slot_close      = 0;
    g_libptp_base = 0;
    g_libptp_end  = 0;
    g_hooks_installed = 0;
    g_send_hook_installed = 0;
    g_fast_drain_enabled = 0;
    g_drop_get_object_active = 0;
    g_drop_get_object_rem = 0U;
    state_unlock();
}

static int install_libptp_hooks(uint32_t base, uint32_t end)
{
    void *handle = NULL;
    uint32_t a_gb, a_cl, a_rx, a_tx;
    int p1, p2, p3, p4;

    if (end <= base + SLOT_SEND_DATA + 4U) return -1;
    g_libptp_path[0] = 0;
    g_libptp_path_found = 0;
    if (dl_iterate_phdr) (void)dl_iterate_phdr(find_libptp_path_cb, NULL);
    if (dlopen) {
        if (g_libptp_path_found && g_libptp_path[0])
            handle = dlopen(g_libptp_path, RTLD_LAZY | RTLD_NOLOAD);
        if (!handle)
            handle = dlopen("libptp.so", RTLD_LAZY | RTLD_NOLOAD);
    }

    a_gb = resolve_ptpt(base, end, SLOT_GET_BUFFER, handle, "PTPT_get_buffer");
    a_cl = resolve_ptpt(base, end, SLOT_CLOSE,      handle, "PTPT_close");
    a_rx = resolve_ptpt(base, end, SLOT_RECV_DATA,  handle, "PTPT_recv_data");
    a_tx = resolve_ptpt(base, end, SLOT_SEND_DATA,  handle, "PTPT_send_data");
    if (handle && dlclose) (void)dlclose(handle);
    if (!a_gb || !a_cl || !a_rx || !a_tx) return -2;

    state_lock();
    g_orig_get_buffer = (ptpt_get_buffer_t)(uintptr_t)a_gb;
    g_orig_close      = (ptpt_close_t)(uintptr_t)a_cl;
    g_orig_recv_data  = (ptpt_recv_data_t)(uintptr_t)a_rx;
    g_orig_send_data  = (ptpt_send_data_t)(uintptr_t)a_tx;
    g_slot_get_buffer = base + SLOT_GET_BUFFER;
    g_slot_close      = base + SLOT_CLOSE;
    g_slot_recv_data  = base + SLOT_RECV_DATA;
    g_slot_send_data  = base + SLOT_SEND_DATA;
    g_libptp_base     = base;
    g_libptp_end      = end;
    state_unlock();

    p1 = patch_word(g_slot_get_buffer, (uint32_t)(uintptr_t)hook_ptpt_get_buffer);
    p2 = patch_word(g_slot_recv_data,  (uint32_t)(uintptr_t)hook_ptpt_recv_data);
    p3 = patch_word(g_slot_close,      (uint32_t)(uintptr_t)hook_ptpt_close);
    p4 = patch_word(g_slot_send_data,  (uint32_t)(uintptr_t)hook_ptpt_send_data);
    if (p1 != 0 || p2 != 0 || p3 != 0) {
        if (p1 == 0) (void)patch_word(g_slot_get_buffer, a_gb);
        if (p2 == 0) (void)patch_word(g_slot_recv_data,  a_rx);
        if (p3 == 0) (void)patch_word(g_slot_close,      a_cl);
        if (p4 == 0) (void)patch_word(g_slot_send_data,  a_tx);
        clear_hook_state();
        return -3;
    }

    state_lock();
    g_send_hook_installed = (p4 == 0) ? 1 : 0;
    g_hooks_installed = 1;
    state_unlock();
    a7r3_log_str("SDK_PTP_RAW=HOOK_OK\n");
    return 0;
}

static void restore_libptp_hooks(uint32_t maps_ptp_base)
{
    if (!g_hooks_installed) return;
    if (maps_ptp_base != 0U && maps_ptp_base == g_libptp_base) {
        if (g_slot_get_buffer && g_orig_get_buffer)
            (void)patch_word(g_slot_get_buffer, (uint32_t)(uintptr_t)g_orig_get_buffer);
        if (g_slot_recv_data && g_orig_recv_data)
            (void)patch_word(g_slot_recv_data, (uint32_t)(uintptr_t)g_orig_recv_data);
        if (g_slot_close && g_orig_close)
            (void)patch_word(g_slot_close, (uint32_t)(uintptr_t)g_orig_close);
        if (g_send_hook_installed && g_slot_send_data && g_orig_send_data)
            (void)patch_word(g_slot_send_data, (uint32_t)(uintptr_t)g_orig_send_data);
        a7r3_log_str("SDK_PTP_RAW=HOOK_RESTORED\n");
    }
    clear_hook_state();
}

static void ptp_raw_ensure_worker(void)
{
    unsigned long tid = 0;
    if (g_worker_started || !pthread_create) return;
    g_stop = 0;
    if (pthread_create(&tid, NULL, ptp_raw_worker, NULL) == 0) {
        g_worker_started = 1;
        if (pthread_detach) (void)pthread_detach(tid);
    }
}

static void ptp_raw_apply_active(void)
{
    struct map_info m;
    scan_maps(&m);
    if (m.usbcmn_found && m.usbcmn_base != g_usbcmn_patched_base)
        (void)patch_usbcmn_burst(m.usbcmn_base);
    if (m.ptp_found && (!g_hooks_installed || g_libptp_base != m.ptp_base)) {
        if (g_hooks_installed) clear_hook_state();
        (void)install_libptp_hooks(m.ptp_base, m.ptp_end);
    }
    ptp_raw_ensure_worker();
}

static void ptp_raw_deactivate(void)
{
    struct map_info m;
    g_stop = 1;
    scan_maps(&m);
    restore_libptp_hooks(m.ptp_found ? m.ptp_base : 0U);
    restore_usbcmn_burst(m.usbcmn_found ? m.usbcmn_base : 0U);
    if (g_dma_dev_fd >= 0) {
        a7r3_close(g_dma_dev_fd);
        g_dma_dev_fd = -1;
    }
}

int a7r3_ptp_raw_install(void)
{
    struct map_info m;
    if (g_installed) return 0;
    scan_maps(&m);
    g_ready = (m.usbcmn_found && m.ptp_found) ? 1 : 0;
    g_installed = 1;
    g_enabled = 0;
    g_dma_ready = 0;
    g_last_tick_ms = a7r3_now_ms();
    a7r3_log_str(g_ready ? "SDK_PTP_RAW=READY\n" : "SDK_PTP_RAW=NOT_READY\n");
    return 0;
}

void a7r3_ptp_raw_remove(void)
{
    if (!g_installed) return;
    ptp_raw_deactivate();
    g_enabled = 0;
    g_installed = 0;
}

void a7r3_ptp_raw_tick(void)
{
    unsigned now;
    if (!g_installed || !g_enabled) return;
    now = a7r3_now_ms();
    if ((unsigned)(now - g_last_tick_ms) < 500u) return;
    g_last_tick_ms = now;
    ptp_raw_apply_active();
}

void a7r3_ptp_raw_reset(void)
{
    a7r3_ptp_raw_set_enabled(0);
}

int a7r3_ptp_raw_is_ready(void)
{
    if (!g_ready) {
        struct map_info m;
        scan_maps(&m);
        if (m.usbcmn_found && m.ptp_found) g_ready = 1;
    }
    return g_ready;
}

int a7r3_ptp_raw_get_enabled(void)
{
    return g_enabled;
}

void a7r3_ptp_raw_set_enabled(int on)
{
    int want = on ? 1 : 0;
    if (!g_installed || want == g_enabled) return;
    if (want) {
        if (!a7r3_ptp_raw_is_ready()) {
            a7r3_log_str("SDK_PTP_RAW=ENABLE_NO_LIBS\n");
            return;
        }
        g_dma_ready = a7r3_kmod_ensure_dma();
        g_enabled = 1;
        g_last_tick_ms = a7r3_now_ms();
        ptp_raw_apply_active();
        a7r3_log_str("SDK_PTP_RAW=ON\n");
    } else {
        g_enabled = 0;
        ptp_raw_deactivate();
        a7r3_log_str("SDK_PTP_RAW=OFF\n");
    }
}

unsigned a7r3_ptp_raw_get_status(void)
{
    unsigned st = 0u;
    if (g_burst_patched) st |= 1u;
    if (g_dma_ready) st |= 2u;
    if (g_hooks_installed) st |= 4u;
    return st;
}
