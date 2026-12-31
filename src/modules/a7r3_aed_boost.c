#include "a7r3_aed_boost.h"
#include "a7r3_kmod.h"
#include "a7r3_sys.h"

static int g_aed_boost_installed;
static int g_aed_boost_enabled;
static int g_aed_boost_boot_state;

int a7r3_aed_boost_install(void)
{
    if (g_aed_boost_installed)
        return 0;
    g_aed_boost_enabled = a7r3_kmod_aed_boost_loaded() ? 1 : 0;
    g_aed_boost_boot_state = g_aed_boost_enabled;
    g_aed_boost_installed = 1;
    a7r3_log_hex("SDK_AED_BOOST_READY=", 0x10000UL | (unsigned long)g_aed_boost_enabled);
    return 0;
}

void a7r3_aed_boost_remove(void)
{
    if (!g_aed_boost_installed)
        return;
    /* Keep module state if it was already loaded prior to add-on attach. */
    if (!g_aed_boost_boot_state && g_aed_boost_enabled) {
        (void)a7r3_kmod_unload_aed_boost();
        g_aed_boost_enabled = 0;
    }
    g_aed_boost_installed = 0;
}

void a7r3_aed_boost_reset(void)
{
    if (g_aed_boost_installed && g_aed_boost_enabled)
        a7r3_aed_boost_set_enabled(0);
}

int a7r3_aed_boost_is_ready(void)
{
    return g_aed_boost_installed ? 1 : 0;
}

int a7r3_aed_boost_get_enabled(void)
{
    return g_aed_boost_enabled;
}

void a7r3_aed_boost_set_enabled(int on)
{
    int want = on ? 1 : 0;
    if (!g_aed_boost_installed)
        return;
    if (want == g_aed_boost_enabled && want == (a7r3_kmod_aed_boost_loaded() ? 1 : 0))
        return;
    if (want) {
        if (a7r3_kmod_ensure_aed_boost()) {
            g_aed_boost_enabled = 1;
            a7r3_log_hex("SDK_AED_BOOST_SET=", 1UL);
        } else {
            g_aed_boost_enabled = 0;
            a7r3_log_hex("SDK_AED_BOOST_SET=", 0xdead0001UL);
        }
    } else {
        if (a7r3_kmod_unload_aed_boost()) {
            g_aed_boost_enabled = 0;
            a7r3_log_hex("SDK_AED_BOOST_SET=", 0UL);
        } else {
            a7r3_log_hex("SDK_AED_BOOST_SET=", 0xdead0002UL);
        }
    }
}
