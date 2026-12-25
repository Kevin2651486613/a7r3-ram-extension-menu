/* Pure-RAM A7R3 v3.10 White Balance RTOS hooks (CalAwbAim + StrbPre).
 * Compiled with -marm (ARM state). Entrypoints are reached from Thumb-2
 * build_movwt_jump() trampolines (bx r12, bit 0 == 0). */
#include <stdint.h>
#include "a7r3_fl4_abi.h"

volatile A7r3WbConfig a7r3_wb_cfg;
volatile uint32_t a7r3_wb_aim_hits;
volatile uint32_t a7r3_wb_strb_hits;
volatile uint16_t a7r3_wb_obs_r;
volatile uint16_t a7r3_wb_obs_b;
volatile uint16_t a7r3_wb_lock_r;
volatile uint16_t a7r3_wb_lock_b;
volatile uint32_t a7r3_wb_lock_latched;
volatile uint16_t a7r3_wb_obs_strb_r;
volatile uint16_t a7r3_wb_obs_strb_b;
volatile uint8_t  a7r3_wb_obs_strb_amb;

static uint32_t clamp_gain(uint32_t g)
{
    if (g < A7R3_WB_GAIN_MIN)
        return A7R3_WB_GAIN_MIN;
    if (g > A7R3_WB_GAIN_MAX)
        return A7R3_WB_GAIN_MAX;
    return g;
}

static uint32_t scale_q10(uint32_t val, uint32_t q10)
{
    if (q10 == 0u || q10 == 1024u)
        return val;
    if (q10 > 8192u)
        q10 = 8192u;
    if (val > 65535u)
        val = 65535u;
    return (val * q10 + 512u) >> 10;
}

/* Hook A: Universal 60fps all-WB-mode gain commit @ 0x63aea4d0 (after 30-way mode switch).
 * Verified against Sony 0x635e1020 + live table *(0x64728f9c)+0xc60..0xc85 (slot 0x6433b400):
 *   r11/fp ([r5+0x54]) = B gain in Q13 (0x2000 = 1.0x; 7500K=10450, 5300K=12007, 2850K=18040)
 *   r8     ([r5+0x56]) = R gain in Q13 (0x2000 = 1.0x; 7500K=29051, 5300K=24340, 2850K=14492)
 * Inputs: r_gain (r8), b_gain (r11). Returns packed (new_b << 16) | new_r. */
uint32_t a7r3_wb_aim_c(uint32_t r_gain, uint32_t b_gain, uint32_t *smoothed_rb)
{
    uint32_t fl = a7r3_wb_cfg.flags;
    uint32_t out_r = r_gain & 0xffffu;
    uint32_t out_b = b_gain & 0xffffu;

    a7r3_wb_obs_r = (uint16_t)out_r;
    a7r3_wb_obs_b = (uint16_t)out_b;
    a7r3_wb_aim_hits++;

    if (fl & A7R3_WB_FLAG_OVERRIDE) {
        out_r = a7r3_wb_cfg.override_r;
        out_b = a7r3_wb_cfg.override_b;
        a7r3_wb_lock_latched = 0u;
        if (fl & A7R3_WB_FLAG_BIAS) {
            out_r = scale_q10(out_r, a7r3_wb_cfg.r_scale_q10);
            out_b = scale_q10(out_b, a7r3_wb_cfg.b_scale_q10);
        }
    } else if (fl & A7R3_WB_FLAG_LOCK) {
        if (!a7r3_wb_lock_latched) {
            uint32_t sr = out_r;
            uint32_t sb = out_b;
            int got_prev = 0;

            /* Prefer the already-smoothed post-bias [r5+0x58] pair (B low, R high)
             * so shot 1 matches the live preview with zero jump. */
            if (smoothed_rb) {
                uint32_t packed = *smoothed_rb;
                uint32_t pb = packed & 0xffffu;
                uint32_t pr = (packed >> 16) & 0xffffu;
                if (pr >= A7R3_WB_GAIN_MIN && pr <= A7R3_WB_GAIN_MAX &&
                    pb >= A7R3_WB_GAIN_MIN && pb <= A7R3_WB_GAIN_MAX) {
                    sr = pr;
                    sb = pb;
                    got_prev = 1;
                }
            }
            if (!got_prev) {
                if (fl & A7R3_WB_FLAG_BIAS) {
                    sr = scale_q10(sr, a7r3_wb_cfg.r_scale_q10);
                    sb = scale_q10(sb, a7r3_wb_cfg.b_scale_q10);
                }
                sr = clamp_gain(sr);
                sb = clamp_gain(sb);
            }
            a7r3_wb_lock_r = (uint16_t)sr;
            a7r3_wb_lock_b = (uint16_t)sb;
            a7r3_wb_lock_latched = 1u;
        }
        /* Keep post-bias gains strictly frozen while LOCK is held; do not re-apply
         * dynamic BIAS (wp_assist / zone / clamp) on top of the latch. */
        out_r = a7r3_wb_lock_r;
        out_b = a7r3_wb_lock_b;
        /* Also snap [r5+0x58] (B low, R high) so 0x63ae9f2c LPF sees zero delta
         * and cannot ramp early burst frames. */
        if (smoothed_rb)
            *smoothed_rb = (out_r << 16) | out_b;
    } else {
        a7r3_wb_lock_latched = 0u;
        if (fl & A7R3_WB_FLAG_BIAS) {
            out_r = scale_q10(out_r, a7r3_wb_cfg.r_scale_q10);
            out_b = scale_q10(out_b, a7r3_wb_cfg.b_scale_q10);
        }
    }

    out_r = clamp_gain(out_r);
    out_b = clamp_gain(out_b);
    return (out_b << 16) | out_r;
}

/* Hook B: StrbPre core @ 0x63d7cafe.
 * frame_ctx + 0x1c4 holds pointer to { u16 r_ratio; u16 b_ratio; u8 pad[8]; u8 amb_l; }.
 * Verified from SetPreReview_StrbPre @ 0x63ac668c..0x63ac6696. */
void a7r3_wb_strbpre_c(uint8_t *frame_ctx)
{
    uint32_t ptr;
    volatile uint16_t *rr, *br;
    volatile uint8_t *amb;
    uint32_t r_val, b_val;
    int32_t a_val;

    if (!frame_ctx)
        return;
    ptr = *(volatile uint32_t *)(uintptr_t)(frame_ctx + 0x1c4u);
    if (!ptr)
        return;

    rr  = (volatile uint16_t *)(uintptr_t)(ptr + 0x00u);
    br  = (volatile uint16_t *)(uintptr_t)(ptr + 0x02u);
    amb = (volatile uint8_t  *)(uintptr_t)(ptr + 0x0cu);

    r_val = *rr;
    b_val = *br;
    a_val = (int32_t)(*amb);

    a7r3_wb_obs_strb_r = (uint16_t)r_val;
    a7r3_wb_obs_strb_b = (uint16_t)b_val;
    a7r3_wb_obs_strb_amb = (uint8_t)a_val;
    a7r3_wb_strb_hits++;

    if (!(a7r3_wb_cfg.flags & A7R3_WB_FLAG_STRB_BIAS))
        return;

    r_val = scale_q10(r_val, a7r3_wb_cfg.strb_r_q10);
    b_val = scale_q10(b_val, a7r3_wb_cfg.strb_b_q10);
    if (r_val < 1u) r_val = 1u;
    if (r_val > 65535u) r_val = 65535u;
    if (b_val < 1u) b_val = 1u;
    if (b_val > 65535u) b_val = 65535u;

    a_val += (int32_t)a7r3_wb_cfg.strb_amb_off;
    if (a_val < 0) a_val = 0;
    if (a_val > 255) a_val = 255;

    *rr  = (uint16_t)r_val;
    *br  = (uint16_t)b_val;
    *amb = (uint8_t)a_val;
}

__attribute__((naked, noinline)) void a7r3_wb_aim_entry(void)
{
    __asm__ volatile(
        "push {r0-r3, r12, lr}\n\t"
        "mov  r0, r8\n\t"
        "mov  r1, r11\n\t"
        "add  r2, r5, #0x58\n\t"
        "bl   a7r3_wb_aim_c\n\t"
        "lsl  r8, r0, #16\n\t"
        "lsr  r8, r8, #16\n\t"
        "lsr  r11, r0, #16\n\t"
        "pop  {r0-r3, r12, lr}\n\t"
        "mov  r3, r6\n\t"
        "ldr  r1, [sp, #4]\n\t"
        "mov  r2, r4\n\t"
        "strh r11, [r5, #0x54]\n\t"
        "strh r8, [r5, #0x56]\n\t"
        "ldr  r12, =0x63aea4df\n\t"
        "bx   r12\n\t"
    );
}

__attribute__((naked, noinline)) void a7r3_wb_strbpre_entry(void)
{
    __asm__ volatile(
        "push {r0-r3, r12, lr}\n\t"
        "mov  r0, r1\n\t"
        "bl   a7r3_wb_strbpre_c\n\t"
        "pop  {r0-r3, r12, lr}\n\t"
        "push {r4, r5, r6, lr}\n\t"
        "mov  r4, r1\n\t"
        "add  r1, r1, #0x108\n\t"
        "mov  r5, r0\n\t"
        "ldr  r12, =0x63adb639\n\t"
        "blx  r12\n\t"
        "ldr  r12, =0x63d7cb0d\n\t"
        "bx   r12\n\t"
    );
}
