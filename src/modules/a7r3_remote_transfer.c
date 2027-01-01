/* Pure-RAM USB Remote Transfer extension for ILCE-7RM3 v3.10.
 *
 * Verified offsets in libInfraRemote.so (100,736 B, unstripped):
 *   MtpRemotePcWorker::s_workerInfo_ver2_00 = 0x00020000
 *   MtpRemotePcWorker::s_opTbl_ver2_00      = 0x0002002c (16 entries + terminator)
 *   MtpRemotePcWorker::s_evTbl              = 0x0001ffe0
 *   MrpwSessionManager::GetCurrentSessionId = 0x0000c209 (Thumb)
 *
 * Verified Thumb exports in libptp.so (142,348 B):
 *   ptp_check_cmd_header_packet = 0x0000b55f
 *   ptp_make_res_packet_params  = 0x0000b697
 *   ptp_make_res_packet_noparam = 0x0000b6f5
 *   ptp_make_dat_header_packet  = 0x0000b72b
 *   ptp_make_evt_packet         = 0x0000b761
 *   PTP_send_event              = 0x0000ba8f
 *
 * All operations are strictly read-only. Stock PC Remote commands
 * (0x1001-0x100a, 0x101b, 0x9201-0x9209) remain completely untouched.
 */
#include "a7r3_remote_transfer.h"
#include "a7r3_sys.h"

#define RT_REMOTE_NEEDLE        "/libInfraRemote.so"
#define RT_PTP_NEEDLE           "/libptp.so"

#define RT_WORKER_INFO_V2_OFF   0x00020000UL
#define RT_OP_TBL_V2_OFF        0x0002002cUL
#define RT_EV_TBL_OFF           0x0001ffe0UL
#define RT_GET_SID_OFF          0x0000c209UL /* Thumb */

#define RT_PTP_CHECK_HDR_OFF    0x0000b55fUL /* Thumb */
#define RT_PTP_MAKE_RES_P_OFF   0x0000b697UL /* Thumb */
#define RT_PTP_MAKE_RES_0_OFF   0x0000b6f5UL /* Thumb */
#define RT_PTP_MAKE_DAT_HDR_OFF 0x0000b72bUL /* Thumb */

/* Standard Sony Remote Transfer operation codes */
#define RT_OP_DESC              0x923Au
#define RT_OP_DATES             0x923Bu
#define RT_OP_INFO              0x923Cu
#define RT_OP_DATA              0x923Du
#define RT_OP_PREVIEW           0x923Eu

#define RT_PTP_OK               0x2001u
#define RT_PTP_ERROR            0x2002u
#define RT_PTP_NO_SESSION       0x2003u
#define RT_PTP_BAD_PARAM        0x201du
#define RT_PTP_UNSUPPORTED      0x2005u
#define RT_PTP_BUSY             0x2019u
#define RT_PTP_NO_ITEM          0x2009u

#define RT_MAX_STOCK_OPS        32u
#define RT_MAX_EXT_OPS          (RT_MAX_STOCK_OPS + 6u)

struct ptpw_op_info {
    uint16_t code;
    uint16_t reserved;
    uint32_t tx;
    uint32_t p[5];
    uint32_t count;
};

typedef int (*rt_cmd_fn)(const struct ptpw_op_info *op, const uint8_t *packet, int size);
typedef int (*rt_dat_fn)(const struct ptpw_op_info *op, uint8_t *buf, int cap, int *used, uint8_t *dma);
typedef int (*rt_res_fn)(const struct ptpw_op_info *op, uint8_t *buf, int cap, int *used);

struct ptpw_op_entry {
    uint16_t  code;
    uint16_t  reserved;
    uint32_t  direction;
    rt_cmd_fn cmd;
    rt_dat_fn dat;
    rt_res_fn res;
};

struct ptpw_worker_info {
    uint32_t reserved[9];
    struct ptpw_op_entry *volatile table;
    void *volatile events;
};

typedef uint32_t (*rt_get_sid_fn)(void);
typedef int (*rt_check_hdr_fn)(const struct ptpw_op_info *op, uint16_t sid, int nparams);
typedef int (*rt_make_dat_fn)(void *buf, uint16_t code, uint32_t total_len, uint32_t tx);
typedef int (*rt_make_res0_fn)(void *buf, uint16_t rc, uint32_t tx);
typedef int (*rt_make_resp_fn)(void *buf, uint16_t rc, uint32_t tx, int n, const uint32_t *params);

struct rt_state {
    int                   installed;
    int                   hooked;
    unsigned long         remote_base;
    unsigned long         ptp_base;
    struct ptpw_worker_info *worker;
    struct ptpw_op_entry *orig_table;
    struct ptpw_op_entry  ext_table[RT_MAX_EXT_OPS];
    rt_get_sid_fn         get_sid;
    rt_check_hdr_fn       check_hdr;
    rt_make_dat_fn        make_dat;
    rt_make_res0_fn       make_res0;
    rt_make_resp_fn       make_resp;
    /* Active transaction state (single-threaded PTP worker) */
    uint32_t              phase;     /* 0=idle, 1=cmd_ok, 2=streaming, 3=done */
    uint32_t              tx;
    uint16_t              code;
    uint16_t              rc;
    const uint8_t        *data_ptr;
    uint32_t              data_len;
    uint32_t              data_sent;
    uint32_t              last_probe_ms;
};

static struct rt_state g_rt;

static const uint8_t g_rt_device_xml[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    "<root xmlns=\"urn:schemas-upnp-org:device-1-0\">"
    "<specVersion><major>1</major><minor>0</minor></specVersion><device>"
    "<deviceType>urn:schemas-upnp-org:device:Basic:1</deviceType>"
    "<friendlyName>ILCE-7RM3</friendlyName><manufacturer>Sony Corporation</manufacturer>"
    "<modelDescription>SonyRemoteCamera</modelDescription>"
    "<modelName>SonyImagingDevice</modelName>"
    "<serviceList><service>"
    "<serviceType>urn:schemas-sony-com:service:DigitalImaging:1</serviceType>"
    "<serviceId>urn:schemas-sony-com:serviceId:DigitalImaging</serviceId>"
    "<SCPDURL>/DigitalImagingDesc.xml</SCPDURL>"
    "</service></serviceList></device></root>";

static const uint8_t g_rt_imaging_xml[] =
    "<?xml version=\"1.0\" encoding=\"UTF-8\"?>"
    "<scpd xmlns=\"urn:schemas-upnp-org:service-1-0\">"
    "<specVersion><major>1</major><minor>0</minor></specVersion>"
    "<serviceStateTable><stateVariable sendEvents=\"no\">"
    "<name>X_DigitalImagingDeviceInfo</name><dataType>string</dataType>"
    "</stateVariable></serviceStateTable><X_DigitalImagingDeviceInfo>"
    "<X_DeviceInfo><X_ModelName>ILCE-7RM3</X_ModelName>"
    "<X_FirmwareVersion>3.10</X_FirmwareVersion><X_ServerType>PC Remote</X_ServerType>"
    "</X_DeviceInfo><X_PTP_Information>"
    "<X_PTP_Versions>3.00</X_PTP_Versions>"
    "<X_PTP_RemoteControlSupport>Enable</X_PTP_RemoteControlSupport>"
    "<X_PTP_MediaServerSupport>Enable</X_PTP_MediaServerSupport>"
    "<X_PTP_ContentsTransferSupport>Enable</X_PTP_ContentsTransferSupport>"
    "</X_PTP_Information></X_DigitalImagingDeviceInfo></scpd>";

/* Empty 4-byte count header for initial read-only catalog scaffolding */
static const uint8_t g_rt_empty_u32[4] = { 0u, 0u, 0u, 0u };

static uint32_t rt_rd32(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void rt_zero(void *dst, unsigned n)
{
    uint8_t *d = (uint8_t *)dst;
    unsigned i;
    for (i = 0u; i < n; i++)
        d[i] = 0u;
}

static void rt_copy(void *dst, const void *src, unsigned n)
{
    uint8_t *d = (uint8_t *)dst;
    const uint8_t *s = (const uint8_t *)src;
    unsigned i;
    for (i = 0u; i < n; i++)
        d[i] = s[i];
}

static int rt_cmd_handler(const struct ptpw_op_info *op, const uint8_t *packet, int size)
{
    unsigned n;
    unsigned i;

    g_rt.phase = 1u;
    g_rt.tx = op ? op->tx : 0u;
    g_rt.code = op ? op->code : 0u;
    g_rt.rc = RT_PTP_ERROR;
    g_rt.data_ptr = 0;
    g_rt.data_len = 0u;
    g_rt.data_sent = 0u;

    if (!op || !packet || op->code < RT_OP_DESC || op->code > RT_OP_PREVIEW)
        return 0;

    n = (op->code == RT_OP_PREVIEW) ? 3u : ((op->code < RT_OP_INFO) ? 1u : 5u);
    if (op->count != n || size != (int)(12u + 4u * n) ||
        rt_rd32(packet) != (uint32_t)size ||
        rt_rd32(packet + 4) != (((uint32_t)op->code << 16) | 1u) ||
        rt_rd32(packet + 8) != op->tx) {
        return 0;
    }
    for (i = 0u; i < n; i++) {
        if (rt_rd32(packet + 12u + 4u * i) != op->p[i])
            return 0;
    }

    if (op->code == RT_OP_DESC) {
        if (op->p[0] == 1u) {
            g_rt.data_ptr = g_rt_device_xml;
            g_rt.data_len = (uint32_t)(sizeof(g_rt_device_xml) - 1u);
            g_rt.rc = RT_PTP_OK;
        } else if (op->p[0] == 2u) {
            g_rt.data_ptr = g_rt_imaging_xml;
            g_rt.data_len = (uint32_t)(sizeof(g_rt_imaging_xml) - 1u);
            g_rt.rc = RT_PTP_OK;
        } else {
            g_rt.rc = RT_PTP_BAD_PARAM;
        }
        return 0;
    }

    if (g_rt.get_sid && g_rt.check_hdr) {
        uint32_t sid = g_rt.get_sid();
        if (sid == 0u) {
            g_rt.rc = RT_PTP_NO_SESSION;
            return 0;
        }
        int chk = g_rt.check_hdr(op, (uint16_t)sid, (int)n);
        if (chk != RT_PTP_OK) {
            g_rt.rc = (uint16_t)chk;
            return 0;
        }
    }

    if (op->code == RT_OP_DATES || op->code == RT_OP_INFO) {
        g_rt.data_ptr = g_rt_empty_u32;
        g_rt.data_len = (uint32_t)sizeof(g_rt_empty_u32);
        g_rt.rc = RT_PTP_OK;
    } else {
        g_rt.rc = RT_PTP_NO_ITEM;
    }
    return 0;
}

static int rt_dat_handler(const struct ptpw_op_info *op, uint8_t *buf, int cap, int *used, uint8_t *dma)
{
    int first;
    unsigned header;
    unsigned room;
    unsigned n = 0u;

    (void)dma;
    if (!op || !buf || !used || cap < 12 || (g_rt.phase != 1u && g_rt.phase != 2u))
        return RT_PTP_ERROR;

    first = (g_rt.phase == 1u);
    if (g_rt.tx != op->tx || g_rt.code != op->code)
        g_rt.rc = RT_PTP_ERROR;

    header = first ? 12u : 0u;
    room = (unsigned)cap - header;
    if (g_rt.rc == RT_PTP_OK && g_rt.data_ptr) {
        n = g_rt.data_len - g_rt.data_sent;
        if (n > room)
            n = room;
        if (n > 0u)
            rt_copy(buf + header, g_rt.data_ptr + g_rt.data_sent, n);
    } else if (first) {
        g_rt.data_len = 0u;
    }

    *used = (int)(header + n);
    g_rt.data_sent += n;
    g_rt.phase = (*used == cap) ? 2u : 3u;

    if (first) {
        if (!g_rt.make_dat || g_rt.make_dat(buf, op->code, g_rt.data_len + 12u, op->tx) != 12)
            return RT_PTP_ERROR;
    }
    return 0;
}

static int rt_res_handler(const struct ptpw_op_info *op, uint8_t *buf, int cap, int *used)
{
    uint16_t rc;
    if (!op || !buf || !used || cap < 12)
        return RT_PTP_ERROR;

    rc = g_rt.rc;
    if (g_rt.tx != op->tx || g_rt.code != op->code || g_rt.phase != 3u || rc == 0u)
        rc = RT_PTP_ERROR;
    if (rc == RT_PTP_OK && g_rt.data_sent != g_rt.data_len)
        rc = RT_PTP_ERROR;

    if (g_rt.make_res0) {
        *used = g_rt.make_res0(buf, rc, op->tx);
    } else if (g_rt.make_resp) {
        *used = g_rt.make_resp(buf, rc, op->tx, 0, 0);
    } else {
        return RT_PTP_ERROR;
    }
    g_rt.phase = 0u;
    g_rt.tx = 0u;
    g_rt.code = 0u;
    g_rt.rc = 0u;
    return (*used == 12) ? 0 : RT_PTP_ERROR;
}

static int rt_try_hook(void)
{
    unsigned long remote_base, ptp_base;
    struct ptpw_worker_info *w;
    struct ptpw_op_entry *orig;
    unsigned stock_cnt = 0u;
    unsigned i;

    if (g_rt.hooked)
        return 1;

    remote_base = a7r3_mod_base(RT_REMOTE_NEEDLE);
    ptp_base = a7r3_mod_base(RT_PTP_NEEDLE);
    if (!remote_base || !ptp_base)
        return 0;

    w = (struct ptpw_worker_info *)(uintptr_t)(remote_base + RT_WORKER_INFO_V2_OFF);
    orig = (struct ptpw_op_entry *)(uintptr_t)(remote_base + RT_OP_TBL_V2_OFF);
    if (!a7r3_pm_writable((const void *)&w->table, sizeof(w->table)) ||
        !a7r3_pm_readable((const void *)orig, sizeof(struct ptpw_op_entry) * 17u)) {
        return 0;
    }

    if (w->table != orig) {
        /* Already modified or unexpected firmware layout: fail closed. */
        return 0;
    }

    while (stock_cnt < RT_MAX_STOCK_OPS && orig[stock_cnt].code != 0u) {
        if (orig[stock_cnt].code >= RT_OP_DESC && orig[stock_cnt].code <= RT_OP_PREVIEW)
            return 0; /* Already present */
        stock_cnt++;
    }
    if (stock_cnt == 0u || stock_cnt >= RT_MAX_STOCK_OPS)
        return 0;

    rt_zero(g_rt.ext_table, sizeof(g_rt.ext_table));
    for (i = 0u; i < stock_cnt; i++)
        g_rt.ext_table[i] = orig[i];

    for (i = 0u; i < 5u; i++) {
        struct ptpw_op_entry *e = &g_rt.ext_table[stock_cnt + i];
        e->code = (uint16_t)(RT_OP_DESC + i);
        e->reserved = 0u;
        e->direction = 2u; /* Device -> Host */
        e->cmd = rt_cmd_handler;
        e->dat = rt_dat_handler;
        e->res = rt_res_handler;
    }
    /* Terminator already zeroed */

    g_rt.remote_base = remote_base;
    g_rt.ptp_base = ptp_base;
    g_rt.worker = w;
    g_rt.orig_table = orig;
    g_rt.get_sid = (rt_get_sid_fn)(uintptr_t)(remote_base + RT_GET_SID_OFF);
    g_rt.check_hdr = (rt_check_hdr_fn)(uintptr_t)(ptp_base + RT_PTP_CHECK_HDR_OFF);
    g_rt.make_dat = (rt_make_dat_fn)(uintptr_t)(ptp_base + RT_PTP_MAKE_DAT_HDR_OFF);
    g_rt.make_res0 = (rt_make_res0_fn)(uintptr_t)(ptp_base + RT_PTP_MAKE_RES_0_OFF);
    g_rt.make_resp = (rt_make_resp_fn)(uintptr_t)(ptp_base + RT_PTP_MAKE_RES_P_OFF);

    a7r3_dsb();
    {
        struct ptpw_op_entry *expected = orig;
        if (!__atomic_compare_exchange_n(&w->table, &expected, g_rt.ext_table, 0,
                                         __ATOMIC_ACQ_REL, __ATOMIC_ACQUIRE)) {
            return 0;
        }
    }
    a7r3_dsb();
    g_rt.hooked = 1;
    a7r3_log_hex("SDK_RT_HOOK=", (unsigned long)stock_cnt);
    return 1;
}

int a7r3_rt_install(void)
{
    if (g_rt.installed)
        return 0;
    rt_zero(&g_rt, sizeof(g_rt));
    g_rt.installed = 1;
    (void)rt_try_hook();
    return 0;
}

void a7r3_rt_remove(void)
{
    if (g_rt.hooked && g_rt.worker && g_rt.orig_table) {
        struct ptpw_op_entry *expected = g_rt.ext_table;
        (void)__atomic_compare_exchange_n(&g_rt.worker->table, &expected, g_rt.orig_table, 0,
                                          __ATOMIC_RELEASE, __ATOMIC_RELAXED);
        a7r3_dsb();
        a7r3_log_hex("SDK_RT_UNHOOK=", 1UL);
    }
    g_rt.hooked = 0;
    g_rt.installed = 0;
}

void a7r3_rt_tick(void)
{
    unsigned now;
    if (!g_rt.installed || g_rt.hooked)
        return;
    now = a7r3_now_ms();
    if ((unsigned)(now - g_rt.last_probe_ms) < 1000u)
        return;
    g_rt.last_probe_ms = now;
    (void)rt_try_hook();
}

int a7r3_rt_is_active(void)
{
    return g_rt.hooked ? 1 : 0;
}
