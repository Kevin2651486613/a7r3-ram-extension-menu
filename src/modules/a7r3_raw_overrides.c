#include "a7r3_raw_overrides.h"
#include "a7r3_sys.h"
#include "../kmod/a7r3_fl4_abi.h"

#define RAW_OV_FRESH_MS  250u
#define RAW_OV_EBADF     (-9L)
#define RAW_OV_EBUSY     (-16L)

/* Last answer of the kernel module. The bytes can change behind our back (the power switch
 * resets them), so an answer is only reused while the menu draws one screen. */
static long g_raw_ov_state = RAW_OV_EBADF;
static unsigned g_raw_ov_state_ms;
static int g_raw_ov_state_valid;
static int g_raw_ov_installed;
static int g_raw_ov_refused;

static long raw_ov_cmd(unsigned cmd)
{
    long rc;
    unsigned tries = 0u;

    /* EBUSY: another feature is talking to the module right now. */
    while ((rc = a7r3_sys3(A7R3_SYS_WRITE, (long)A7R3_LUT_FD_RAW_OV, 0L, (long)cmd)) == RAW_OV_EBUSY &&
           ++tries < 20u)
        a7r3_nanosleep_ms(1u);
    return rc;
}

static long raw_ov_state(void)
{
    unsigned now = a7r3_now_ms();

    if (!g_raw_ov_state_valid || (unsigned)(now - g_raw_ov_state_ms) >= RAW_OV_FRESH_MS) {
        g_raw_ov_state = raw_ov_cmd(A7R3_RAW_OV_CMD_QUERY);
        g_raw_ov_state_ms = now;
        g_raw_ov_state_valid = 1;
    }
    return g_raw_ov_state;
}

int a7r3_raw_overrides_install(void)
{
    long rc;

    if (g_raw_ov_installed)
        return 0;
    g_raw_ov_installed = 1;
    g_raw_ov_state_valid = 0;
    g_raw_ov_refused = 0;
    rc = raw_ov_state();
    a7r3_log_hex("SDK_RAW_OV_READY=", (rc >= 0L) ? (0x10000UL | (unsigned long)rc) : 0UL);
    if (rc < 0L)
        a7r3_log_hex("SDK_RAW_OV_ERR=", (unsigned long)(-rc));
    return 0;
}

void a7r3_raw_overrides_reset(void)
{
    long rc = raw_ov_cmd(A7R3_RAW_OV_CMD_RESTORE | A7R3_RAW_OV_MASK_ALL);

    g_raw_ov_state_valid = 0;
    g_raw_ov_refused = (rc < 0L && rc != RAW_OV_EBADF) ? 1 : 0;
    if (g_raw_ov_refused)
        a7r3_log_hex("SDK_RAW_OV_RESET_ERR=", (unsigned long)(-rc));
}

void a7r3_raw_overrides_remove(void)
{
    if (!g_raw_ov_installed)
        return;
    a7r3_raw_overrides_reset();
    g_raw_ov_installed = 0;
    if (!g_raw_ov_refused)
        a7r3_log_hex("SDK_RAW_OV_RESTORED=", 1UL);
}

int a7r3_raw_overrides_is_ready(void)
{
    return g_raw_ov_installed && raw_ov_state() >= 0L;
}

int a7r3_raw_overrides_has_kmod(void)
{
    return raw_ov_state() != RAW_OV_EBADF;
}

int a7r3_raw_overrides_was_refused(void)
{
    return g_raw_ov_refused;
}

unsigned a7r3_raw_overrides_get_mask(void)
{
    long rc = raw_ov_state();
    return (rc >= 0L) ? (unsigned)rc : 0u;
}

int a7r3_raw_overrides_get(unsigned bits)
{
    return (a7r3_raw_overrides_get_mask() & bits) == bits;
}

void a7r3_raw_overrides_set(unsigned bits, int on)
{
    long rc;

    if (!g_raw_ov_installed)
        return;
    bits &= A7R3_RAW_OV_MASK_ALL;
    if (on) {
        g_raw_ov_state_valid = 0; /* add to what is live now, not to an old answer */
        rc = raw_ov_state();
        if (rc >= 0L)
            rc = raw_ov_cmd(A7R3_RAW_OV_CMD_APPLY | (unsigned)rc | bits);
    } else {
        rc = raw_ov_cmd(A7R3_RAW_OV_CMD_RESTORE | bits);
    }
    g_raw_ov_state_valid = 0;
    g_raw_ov_refused = (rc < 0L) ? 1 : 0;
    if (rc >= 0L)
        a7r3_log_hex("SDK_RAW_OV_SET=", (unsigned long)rc);
    else
        a7r3_log_hex("SDK_RAW_OV_SET_ERR=", (unsigned long)(-rc));
}
