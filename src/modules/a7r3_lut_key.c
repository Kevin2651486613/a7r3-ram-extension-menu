#include "a7r3_lut_key.h"
#include "a7r3_fb.h"
#include "a7r3_input.h"
#include "a7r3_lut.h"
#include "a7r3_pb_focus.h"
#include "a7r3_sys.h"

#define LUTKEY_FLAG        "/tmp_bt/addon_lutkey"
#define KEYTRACE_FLAG      "/tmp_bt/addon_keytrace"
#define LUTKEY_POLL_MS     1000u
#define LUTKEY_TOAST_MS    1500u
#define KEYTRACE_LOG_MAX   400u  /* keeps a forgotten trace flag from filling /tmp_bt */
#define KEYTRACE_PER_TICK  8u
#define TOAST_CHARS        20u   /* toast box is 256 px wide at 12 px per glyph */

static int g_installed;
static unsigned g_last_poll_ms;
static int g_flag_seen;          /* g_flag_code holds a value read from LUTKEY_FLAG */
static unsigned g_flag_code;
static int g_trace_on;
static unsigned g_trace_logged;

static char *put_str(char *p, char *end, const char *s)
{
    while (*s && p < end)
        *p++ = *s++;
    return p;
}

static char *put_dec(char *p, char *end, unsigned v)
{
    char tmp[10];
    unsigned n = 0u;

    do {
        tmp[n++] = (char)('0' + v % 10u);
        v /= 10u;
    } while (v && n < sizeof(tmp));
    while (n && p < end)
        *p++ = tmp[--n];
    return p;
}

static char *put_hex(char *p, char *end, unsigned v)
{
    static const char hx[] = "0123456789abcdef";
    int i, started = 0;

    p = put_str(p, end, "0x");
    for (i = 28; i >= 0; i -= 4) {
        unsigned d = (v >> i) & 0xfu;
        if ((d || started || i == 0) && p < end) {
            started = 1;
            *p++ = hx[d];
        }
    }
    return p;
}

/* Parse a hex key code ("0x7095", "7095\n"). Missing file, empty file or junk -> 0 (off). */
static unsigned read_code_flag(const char *path)
{
    char buf[24];
    long n;
    unsigned i = 0u, v = 0u;
    int fd = a7r3_open(path, A7R3_O_RDONLY, 0);

    if (fd < 0)
        return 0u;
    n = a7r3_read(fd, buf, sizeof(buf) - 1u);
    a7r3_close(fd);
    if (n <= 0)
        return 0u;
    buf[n] = '\0';
    while (buf[i] == ' ' || buf[i] == '\t')
        i++;
    if (buf[i] == '0' && (buf[i + 1] == 'x' || buf[i + 1] == 'X'))
        i += 2u;
    for (; buf[i]; i++) {
        char c = buf[i];
        unsigned d;
        if (c >= '0' && c <= '9')
            d = (unsigned)(c - '0');
        else if (c >= 'a' && c <= 'f')
            d = (unsigned)(c - 'a' + 10);
        else if (c >= 'A' && c <= 'F')
            d = (unsigned)(c - 'A' + 10);
        else
            break;
        if (v > 0x0fffffffu)
            return 0u;
        v = (v << 4) | d;
    }
    return v;
}

static void poll_flags(void)
{
    unsigned code = read_code_flag(LUTKEY_FLAG);
    int trace = a7r3_file_exists(KEYTRACE_FLAG);

    if (!g_flag_seen || code != g_flag_code) {
        g_flag_seen = 1;
        g_flag_code = code;
        if (a7r3_input_set_hotkey(code) != 0) {
            a7r3_input_set_hotkey(0u);
            a7r3_log_hex("SDK_LUTKEY_REJECT=", (unsigned long)code);
        } else {
            a7r3_log_hex("SDK_LUTKEY=", (unsigned long)code);
        }
    }
    if (trace != g_trace_on) {
        g_trace_on = trace;
        g_trace_logged = 0u;
        a7r3_input_set_key_trace(trace);
        a7r3_log_hex("SDK_KEYTRACE=", (unsigned long)(unsigned)trace);
    }
}

static void drain_trace(void)
{
    struct a7r3_key_ev ev;
    unsigned n = 0u;

    while (n < KEYTRACE_PER_TICK && a7r3_input_poll_key_trace(&ev)) {
        char pre[40];
        char *p = pre, *end = pre + sizeof(pre) - 1u;

        n++;
        if (g_trace_logged >= KEYTRACE_LOG_MAX)
            continue;
        if (++g_trace_logged == KEYTRACE_LOG_MAX) {
            a7r3_log_str("SDK_KEYTRACE_CAP\n");
            continue;
        }
        p = put_str(p, end, "SDK_KEY=");
        p = put_hex(p, end, ev.code);
        p = put_str(p, end, " ST=");
        *p = '\0';
        a7r3_log_hex(pre, (unsigned long)ev.status);
    }
}

static int is_plain_ascii(const char *s)
{
    if (!s || !*s)
        return 0;
    for (; *s; s++)
        if ((unsigned char)*s < 0x20u || (unsigned char)*s > 0x7eu)
            return 0;
    return 1;
}

/* The toast font is ASCII-only: "3/18 ClassicChrome", or "LUT 3/18" for non-ASCII names. */
static void show_lut_toast(int sel, int looks)
{
    char txt[TOAST_CHARS + 1u];
    char *p = txt, *end = txt + TOAST_CHARS;

    if (sel <= 0) {
        p = put_str(p, end, "LUT OFF");
    } else {
        const char *name = a7r3_lut_get_name(sel);
        int ascii = is_plain_ascii(name);

        if (!ascii)
            p = put_str(p, end, "LUT ");
        p = put_dec(p, end, (unsigned)sel);
        p = put_str(p, end, "/");
        p = put_dec(p, end, (unsigned)looks);
        if (ascii) {
            p = put_str(p, end, " ");
            p = put_str(p, end, name);
        }
    }
    *p = '\0';
    a7r3_fb_toast_show(txt, LUTKEY_TOAST_MS);
}

static void cycle_lut(unsigned presses)
{
    int count, sel, next;

    if (!a7r3_lut_is_ready()) {
        a7r3_fb_toast_show("LUT N/A", LUTKEY_TOAST_MS);
        a7r3_log_str("SDK_LUTKEY_NOT_READY\n");
        return;
    }
    count = a7r3_lut_count(); /* "off" + looks */
    if (count <= 1) {
        a7r3_fb_toast_show("NO LUT LOOKS", LUTKEY_TOAST_MS);
        a7r3_log_str("SDK_LUTKEY_NO_LOOKS\n");
        return;
    }
    sel = a7r3_lut_get_selected();
    if (sel < 0 || sel >= count)
        sel = 0;
    /* No libgcc on the camera side: wrap by subtraction instead of `%`. */
    while (presses >= (unsigned)count)
        presses -= (unsigned)count;
    next = sel + (int)presses;
    if (next >= count)
        next -= count;
    a7r3_lut_select(next);
    show_lut_toast(next, count - 1);
}

void a7r3_lut_key_install(void)
{
    g_installed = 1;
    g_flag_seen = 0;
    g_trace_on = 0;
    g_trace_logged = 0u;
    poll_flags();
    g_last_poll_ms = a7r3_now_ms();
}

void a7r3_lut_key_remove(void)
{
    if (!g_installed)
        return;
    a7r3_input_set_hotkey(0u);
    a7r3_input_set_hotkey_passthrough(0);
    a7r3_input_set_key_trace(0);
    g_installed = 0;
}

void a7r3_lut_key_tick(void)
{
    unsigned now, presses;

    if (!g_installed)
        return;
    now = a7r3_now_ms();
    if ((unsigned)(now - g_last_poll_ms) >= LUTKEY_POLL_MS) {
        g_last_poll_ms = now;
        poll_flags();
    }
    if (g_trace_on)
        drain_trace();
    if (!a7r3_input_get_hotkey())
        return;
    /* In playback the key keeps its native meaning; the LUT only affects live view anyway. */
    a7r3_input_set_hotkey_passthrough(a7r3_pb_focus_in_playback() ||
                                      a7r3_pb_focus_in_enlarge());
    presses = a7r3_input_take_hotkey_presses();
    if (presses)
        cycle_lut(presses);
}
