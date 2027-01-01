/* Standalone Pure-RAM 14-bit BULB (clean in-place @ 0x6390bafe) module for Sony A7R3 v3.10. */
#include <stdint.h>
#include "a7r3_bulb14_data.h"

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);
extern void on_each_cpu(void (*func)(void *), void *info, int wait);

static int g_did_patch;

static void invalidate_instructions(void *arg)
{
    (void)arg;
    __asm__ volatile("mcr p15, 0, %0, c7, c5, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static int do_enable_bulb14(void *arg)
{
    const unsigned char *tail = (const unsigned char *)(uintptr_t)A7R3_BULB14_VA;
    (void)arg;

    if (a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_CLEAN_PATCH, A7R3_BULB14_LEN)) {
        g_did_patch = 0;
        return 0;
    }
    if (!a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_ORIG, A7R3_BULB14_LEN) &&
        !a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_PATCH, A7R3_BULB14_LEN))
        return -22;

    a7r3_bulb14_write_clean(1);
    a7r3_bulb14_flush_caches();
    if (!a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_CLEAN_PATCH, A7R3_BULB14_LEN)) {
        a7r3_bulb14_write_clean(0);
        a7r3_bulb14_flush_caches();
        return -5;
    }
    g_did_patch = 1;
    return 0;
}

static int do_restore_bulb14(void *arg)
{
    const unsigned char *tail = (const unsigned char *)(uintptr_t)A7R3_BULB14_VA;
    (void)arg;

    if (a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_ORIG, A7R3_BULB14_LEN))
        return 0;
    if (!a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_CLEAN_PATCH, A7R3_BULB14_LEN))
        return -22;

    a7r3_bulb14_write_clean(0);
    a7r3_bulb14_flush_caches();
    if (!a7r3_bulb14_bytes_eq(tail, A7R3_BULB14_ORIG, A7R3_BULB14_LEN))
        return -5;
    return 0;
}

int init_module(void)
{
    int ret = stop_machine(do_enable_bulb14, 0, 0);
    if (ret != 0) {
        printk("a7r3_bulb14: signature mismatch at %08x (err=%d)\n", A7R3_BULB14_VA, ret);
        return ret;
    }
    if (g_did_patch) {
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_bulb14: enabled 14-bit BULB (clean in-place @%08x)\n", A7R3_BULB14_VA);
    } else {
        printk("a7r3_bulb14: 14-bit BULB already active (no-op)\n");
    }
    return 0;
}

void cleanup_module(void)
{
    int ret;
    if (!g_did_patch) {
        printk("a7r3_bulb14: unloaded (no restore needed)\n");
        return;
    }
    ret = stop_machine(do_restore_bulb14, 0, 0);
    if (ret == 0) {
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_bulb14: restored stock 12-bit BULB\n");
    } else {
        printk("a7r3_bulb14: restore mismatch (err=%d)\n", ret);
    }
}
