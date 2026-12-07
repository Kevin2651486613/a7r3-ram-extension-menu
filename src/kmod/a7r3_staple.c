/* Standalone unloadable Pure-RAM BT -> STAPLE tracking AF module for Sony A7R3 v3.10. */
#include <stdint.h>
#include "a7r3_staple_data.h"

extern int printk(const char *fmt, ...);
extern int stop_machine(int (*fn)(void *), void *data, const void *cpus);
extern void on_each_cpu(void (*func)(void *), void *info, int wait);

static unsigned char g_feat_patch[A7R3_STAPLE_FEAT_LEN];
static int g_did_patch;
static volatile uint32_t g_human_hits;
static volatile uint32_t g_animal_hits;

void a7r3_staple_standalone_feat_c(uint32_t fc_top, uint32_t msg)
{
    a7r3_staple_bind_feature_c(fc_top, msg, &g_human_hits, &g_animal_hits);
}

__attribute__((naked, noinline)) void a7r3_staple_standalone_feat_entry(void)
{
    __asm__ volatile(
        "push {r0-r3, r12, lr}\n"
        "mov  r0, r5\n"
        "mov  r1, r4\n"
        "bl   a7r3_staple_standalone_feat_c\n"
        "pop  {r0-r3, r12, lr}\n"
        "mov  r0, sp\n"
        "ldr  r12, =0x63b03be1\n"   /* StartMonObject_STAPLE next instr: 0x63b03be0 | 1 */
        "bx   r12\n"
        ".ltorg\n"
    );
}

static void invalidate_instructions(void *arg)
{
    (void)arg;
    __asm__ volatile("mcr p15, 0, %0, c7, c5, 0" :: "r"(0) : "memory");
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory");
}

static int do_enable_staple(void *arg)
{
    int cur = a7r3_staple_probe_live(g_feat_patch);
    (void)arg;

    if (cur == 1) {
        g_did_patch = 0;
        return 0;
    }
    if (cur != 0)
        return -22;
    if (a7r3_staple_apply_all(g_feat_patch, 1) != 0)
        return -5;
    g_did_patch = 1;
    return 0;
}

static int do_restore_bt(void *arg)
{
    int cur = a7r3_staple_probe_live(g_feat_patch);
    (void)arg;

    if (cur == 0)
        return 0;
    if (cur != 1)
        return -22;
    return a7r3_staple_apply_all(g_feat_patch, 0);
}

int init_module(void)
{
    int ret;

    a7r3_staple_build_feat_patch(g_feat_patch,
                                 (uint32_t)(uintptr_t)&a7r3_staple_standalone_feat_entry);
    ret = stop_machine(do_enable_staple, 0, 0);
    if (ret != 0) {
        printk("a7r3_staple: signature mismatch or patch error (%d)\n", ret);
        return ret;
    }
    if (g_did_patch) {
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_staple: enabled BT -> STAPLE tracking (14 sites patched)\n");
    } else {
        printk("a7r3_staple: STAPLE already active (no-op)\n");
    }
    return 0;
}

void cleanup_module(void)
{
    int ret;
    if (!g_did_patch) {
        printk("a7r3_staple: unloaded (no restore needed)\n");
        return;
    }
    ret = stop_machine(do_restore_bt, 0, 0);
    if (ret == 0) {
        on_each_cpu(invalidate_instructions, 0, 1);
        printk("a7r3_staple: restored stock BT (human_hits=%u animal_hits=%u)\n",
               g_human_hits, g_animal_hits);
    } else {
        printk("a7r3_staple: restore mismatch (err=%d, human_hits=%u animal_hits=%u)\n",
               ret, g_human_hits, g_animal_hits);
    }
}
