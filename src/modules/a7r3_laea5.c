#include "a7r3_laea5.h"
#include "a7r3_kmod.h"
#include "a7r3_sys.h"

static int g_laea5_installed;
static int g_laea5_enabled;
static int g_laea5_boot_state;

int a7r3_laea5_install(void)
{
    if (g_laea5_installed)
        return 0;
    g_laea5_enabled = a7r3_kmod_laea5_loaded() ? 1 : 0;
    g_laea5_boot_state = g_laea5_enabled;
    g_laea5_installed = 1;
    a7r3_log_hex("SDK_LAEA5_READY=", 0x10000UL | (unsigned long)g_laea5_enabled);
    return 0;
}

void a7r3_laea5_remove(void)
{
    if (!g_laea5_installed)
        return;
    /* Keep module state if it was already loaded prior to add-on attach. */
    if (!g_laea5_boot_state && g_laea5_enabled) {
        (void)a7r3_kmod_unload_laea5();
        g_laea5_enabled = 0;
    }
    g_laea5_installed = 0;
}

void a7r3_laea5_reset(void)
{
    if (g_laea5_installed && g_laea5_enabled)
        a7r3_laea5_set_enabled(0);
}

int a7r3_laea5_is_ready(void)
{
    return g_laea5_installed ? 1 : 0;
}

int a7r3_laea5_get_enabled(void)
{
    return g_laea5_enabled;
}

void a7r3_laea5_set_enabled(int on)
{
    int want = on ? 1 : 0;
    if (!g_laea5_installed)
        return;
    if (want == g_laea5_enabled && want == (a7r3_kmod_laea5_loaded() ? 1 : 0))
        return;
    if (want) {
        if (a7r3_kmod_ensure_laea5()) {
            g_laea5_enabled = 1;
            a7r3_log_hex("SDK_LAEA5_SET=", 1UL);
        } else {
            g_laea5_enabled = 0;
            a7r3_log_hex("SDK_LAEA5_SET=", 0xdead0001UL);
        }
    } else {
        if (a7r3_kmod_unload_laea5()) {
            g_laea5_enabled = 0;
            a7r3_log_hex("SDK_LAEA5_SET=", 0UL);
        } else {
            a7r3_log_hex("SDK_LAEA5_SET=", 0xdead0002UL);
        }
    }
}
