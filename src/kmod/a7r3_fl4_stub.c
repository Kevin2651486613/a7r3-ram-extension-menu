/* Verified A7R3 v3.10 av-cam.bin (base 0x635c6000) 4-pipeline ARM hook stubs. */
#include <stdint.h>
#include "a7r3_fl4_abi.h"
#include "a7r3_fl4_data.h"
#include "a7r3_bulb14_data.h"
#include "a7r3_aspect43_data.h"
#include "a7r3_staple_data.h"

extern volatile uint32_t a7r3_last_sampled[A7R3_HOOK_COUNT];
extern volatile uint32_t a7r3_obs_preview_seg[9];
extern volatile uint32_t a7r3_obs_photo_seg[9];
extern volatile uint32_t a7r3_obs_preview_ok;
extern volatile uint32_t a7r3_obs_photo_ok;
extern volatile uint32_t a7r3_pp_active;
extern volatile uint32_t a7r3_gamma_applied[2];
extern volatile uint32_t a7r3_gamma_bypassed[2];
extern volatile uint32_t a7r3_obs_preview_native[96];
extern volatile uint32_t a7r3_obs_preview_nat_ok;
extern volatile int16_t  a7r3_obs_stock_mat[9];
extern volatile uint32_t a7r3_obs_stock_mat_ok;
extern volatile int16_t  a7r3_obs_stock_coef[8];
extern volatile uint32_t a7r3_obs_stock_coef_ok;
extern volatile uint32_t a7r3_obs_grid_en;
extern volatile uint32_t a7r3_obs_grid_ptr;
extern volatile uint32_t a7r3_gamma_rel_hits[2];
extern volatile uint32_t a7r3_gamma_profile;
extern volatile uint32_t a7r3_lut_active_now;
extern volatile uint32_t a7r3_aspect43_enabled;
extern volatile uint32_t a7r3_aspect11_active;
extern volatile uint32_t a7r3_aspect235_active;
extern volatile uint32_t a7r3_aspect43_bk_hits;
extern volatile uint32_t a7r3_aspect169_bc_orig[3];
volatile uint32_t a7r3_ar_fix_hits;
volatile uint32_t a7r3_av_fix_hits;
extern volatile A7r3VideoConfig a7r3_video_cfg;
extern void a7r3_read_snapshot(A7r3LiveSnapshot *snapshot);

volatile uint32_t a7r3_mat_mul_hits;
volatile uint32_t a7r3_mat_restore_hits;

volatile uint32_t a7r3_vid_enc_hits;
volatile uint32_t a7r3_vid_enc_applied;
volatile uint32_t a7r3_vid_last_stype;
volatile uint32_t a7r3_vid_last_w;
volatile uint32_t a7r3_vid_big_info[6]; /* stype,w,h,prof_before,prof_after,hits */
volatile uint32_t a7r3_vid_cch_info[6]; /* w<<16|h, bd<<24|orig_chroma<<16|codec<<8|dpb, ld<<8|cd, frm_sz, new_chroma, hits */
volatile uint32_t a7r3_vid_last_h;
volatile uint32_t a7r3_vid_last_orig_nal;
volatile uint32_t a7r3_vid_last_new_nal;
volatile uint32_t a7r3_vid_last_orig_lvl;
volatile uint32_t a7r3_vid_last_new_lvl;
volatile uint32_t a7r3_vid_last_orig_gop;
volatile uint32_t a7r3_vid_last_new_gop;
volatile uint32_t a7r3_vid_last_prof;
volatile uint32_t a7r3_vid_dm_hits;
volatile uint32_t a7r3_vid_dm_applied;
volatile uint32_t a7r3_vid_last_dm_kind;
volatile uint32_t a7r3_vid_last_dm_msize;
volatile uint32_t a7r3_vid_last_dm_orig;
volatile uint32_t a7r3_vid_last_dm_new;
volatile uint32_t a7r3_vid_nrmov_hits;
volatile uint32_t a7r3_vid_nrmov_applied;
volatile uint32_t a7r3_vid_nrstl_hits;
volatile uint32_t a7r3_vid_nrstl_applied;
volatile uint32_t a7r3_staple_human_hits;
volatile uint32_t a7r3_staple_animal_hits;

typedef struct {
    uint32_t b3;
    uint8_t  valid;
    uint8_t  coef_valid;
    int16_t  stock[9];
    int16_t  post[9];
    int16_t  coef_stock[8];
    int16_t  coef_post[8];
} MatCacheEntry;

static MatCacheEntry mat_cache[8];

static inline int16_t rd16(uint32_t a)
{
    return (int16_t)*(const volatile uint16_t *)(uintptr_t)a;
}

static inline void st16(uint32_t a, uint16_t v)
{
    *(volatile uint16_t *)(uintptr_t)a = v;
}

static void copy_out(uint32_t dst, const int16_t *src, int n)
{
    int i;
    for (i = 0; i < n; i++)
        st16(dst + (uint32_t)(2 * i), (uint16_t)src[i]);
}

static void write_mat_pair(uint32_t b3, uint32_t B, const int16_t mat[9])
{
    static const uint8_t tidx[9] = { 0, 3, 6, 1, 4, 7, 2, 5, 8 };
    uint32_t b0, t;
    int i;

    copy_out(b3 + 0x50u, mat, 9);
    b0 = *(volatile uint32_t *)(uintptr_t)B;
    t = b0 ? *(volatile uint32_t *)(uintptr_t)b0 : 0u;
    if (t != 0u) {
        for (i = 0; i < 9; i++)
            st16(t + 0xaeu + (uint32_t)(2 * i), (uint16_t)mat[tidx[i]]);
    }
}

static int mat_eq9(const int16_t a[9], const int16_t b[9])
{
    int i;
    for (i = 0; i < 9; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static int coef_eq8(const int16_t a[8], const int16_t b[8])
{
    int i;
    for (i = 0; i < 8; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static MatCacheEntry *find_mat_cache(uint32_t b3, int create)
{
    MatCacheEntry *empty = 0;
    MatCacheEntry *victim;
    unsigned i;
    for (i = 0u; i < 8u; i++) {
        if ((mat_cache[i].valid || mat_cache[i].coef_valid) && mat_cache[i].b3 == b3)
            return &mat_cache[i];
        if (!mat_cache[i].valid && !mat_cache[i].coef_valid && !empty)
            empty = &mat_cache[i];
    }
    if (!create)
        return 0;
    victim = empty ? empty : &mat_cache[(b3 >> 4) & 7u];
    if (victim->b3 != b3) {
        victim->valid = 0u;
        victim->coef_valid = 0u;
        victim->b3 = b3;
    }
    return victim;
}

static inline int target_matches_profile(uint32_t target, uint32_t prof)
{
    if (target == A7R3_LUT_TARGET_SLOG2)
        return prof == A7R3_GAMMA_PROF_SLOG2;
    if (target == A7R3_LUT_TARGET_SLOG3)
        return prof == A7R3_GAMMA_PROF_SLOG3;
    if (target == A7R3_LUT_TARGET_HLG)
        return prof == A7R3_GAMMA_PROF_HLG;
    return 0;
}

static inline int lut_allowed_in_current_mode(const A7r3LiveSnapshot *live)
{
    uint32_t prof, target;
    if (!live->sel)
        return 0;
    prof = a7r3_gamma_profile;
    target = (live->flags & A7R3_LUT_TARGET_MASK) >> A7R3_LUT_TARGET_SHIFT;
    if (target != A7R3_LUT_TARGET_STD) {
        if (!(live->flags & A7R3_LUT_FLAG_LOG_MATCH))
            return 0;
        return target_matches_profile(target, prof);
    }
    if (prof == A7R3_GAMMA_PROF_CS_STD)
        return 1;
    if (prof == A7R3_GAMMA_PROF_REC709 || prof == A7R3_GAMMA_PROF_CINE)
        return (live->flags & A7R3_LUT_FLAG_PP_ALLOW) != 0u;
    return 0;
}

static inline int gamma_can_apply(const A7r3LiveSnapshot *live)
{
    uint32_t target;
    if (!lut_allowed_in_current_mode(live) || !(live->mask & 4u))
        return 0;
    target = (live->flags & A7R3_LUT_TARGET_MASK) >> A7R3_LUT_TARGET_SHIFT;
    if (target != A7R3_LUT_TARGET_STD)
        return (live->flags & A7R3_LUT_FLAG_GAMMA_REL) == 0u;
    if (a7r3_gamma_profile == A7R3_GAMMA_PROF_CS_STD)
        return 1;
    return (live->flags & (A7R3_LUT_FLAG_PP_ALLOW | A7R3_LUT_FLAG_GAMMA_REL)) ==
           (A7R3_LUT_FLAG_PP_ALLOW | A7R3_LUT_FLAG_GAMMA_REL);
}

static inline uint32_t eval_rel_gamma129(const uint16_t *t, uint32_t y)
{
    uint32_t idx, frac;
    if (y >= 1023u)
        return (uint32_t)t[128];
    idx = y >> 3;
    frac = y & 7u;
    return ((uint32_t)t[idx] * (8u - frac) + (uint32_t)t[idx + 1u] * frac + 4u) >> 3;
}

static inline uint32_t eval_rel_gamma177(const uint16_t *t, uint32_t y)
{
    uint32_t d, idx, frac;
    if (y >= 1023u)
        return (uint32_t)t[176];
    if (y < 128u) {
        idx = y >> 1;
        frac = y & 1u;
        return ((uint32_t)t[idx] * (2u - frac) + (uint32_t)t[idx + 1u] * frac + 1u) >> 1;
    }
    if (y < 256u) {
        d = y - 128u;
        idx = 64u + (d >> 2);
        frac = d & 3u;
        return ((uint32_t)t[idx] * (4u - frac) + (uint32_t)t[idx + 1u] * frac + 2u) >> 2;
    }
    if (y < 768u) {
        d = y - 256u;
        idx = 96u + (d >> 3);
        frac = d & 7u;
        return ((uint32_t)t[idx] * (8u - frac) + (uint32_t)t[idx + 1u] * frac + 4u) >> 3;
    }
    d = y - 768u;
    idx = 160u + (d >> 4);
    frac = d & 15u;
    return ((uint32_t)t[idx] * (16u - frac) + (uint32_t)t[idx + 1u] * frac + 8u) >> 4;
}

static void write_coef_pair(uint32_t b3, uint32_t B, const int16_t coef[8])
{
    uint32_t b2;
    copy_out(b3 + 0x36u, coef, 8);
    b2 = *(volatile uint32_t *)(uintptr_t)(B + 0x08u);
    if (b2 != 0u)
        copy_out(b2 + 0x6au, coef, 8);
}

/* ---- Hook 1: Matrix + Coef at COORD_VA (0x63d7dd12) ---- */
static void stub_coord_impl(uint32_t C, uint32_t B)
{
    A7r3LiveSnapshot live;
    uint32_t mask, b3;
    MatCacheEntry *mc;
    int16_t cur[9];
    int16_t cur_coef[8];
    int16_t final_mat[9];
    const int16_t *obs_mat;
    const int16_t *obs_coef;
    int allowed, i;

    (void)C;
    if (!B)
        return;
    a7r3_read_snapshot(&live);
    a7r3_last_sampled[A7R3_HOOK_COORD] = live.generation;
    mask = live.mask;
    b3 = *(volatile uint32_t *)(uintptr_t)(B + 0x0cu);
    if (b3 == 0u)
        return;

    for (i = 0; i < 9; i++)
        cur[i] = rd16(b3 + 0x50u + (uint32_t)(2 * i));
    for (i = 0; i < 8; i++)
        cur_coef[i] = rd16(b3 + 0x36u + (uint32_t)(2 * i));

    mc = find_mat_cache(b3, 0);
    obs_mat = (mc && mc->valid == 2u && mat_eq9(cur, mc->post)) ? mc->stock : cur;
    for (i = 0; i < 9; i++)
        a7r3_obs_stock_mat[i] = obs_mat[i];
    a7r3_obs_stock_mat_ok = 1u;

    obs_coef = (mc && mc->coef_valid == 2u && coef_eq8(cur_coef, mc->coef_post)) ? mc->coef_stock : cur_coef;
    for (i = 0; i < 8; i++)
        a7r3_obs_stock_coef[i] = obs_coef[i];
    a7r3_obs_stock_coef_ok = 1u;

    allowed = lut_allowed_in_current_mode(&live);
    if (!allowed || !(mask & 1u)) {
        if (mc && mc->valid == 2u) {
            if (mat_eq9(cur, mc->post)) {
                write_mat_pair(b3, B, mc->stock);
                a7r3_mat_restore_hits++;
            }
            mc->valid = 0u;
        }
        if (!allowed) {
            if (mc && mc->coef_valid == 2u) {
                if (coef_eq8(cur_coef, mc->coef_post))
                    write_coef_pair(b3, B, mc->coef_stock);
                mc->coef_valid = 0u;
            }
            return;
        }
    } else {
        if (live.flags & A7R3_LUT_FLAG_MATRIX_MUL) {
            const int16_t *stock;
            int r, c, k;
            mc = find_mat_cache(b3, 1);
            if (mc->valid == 2u && mc->b3 == b3 && mat_eq9(cur, mc->post)) {
                stock = mc->stock;
            } else {
                mc->b3 = b3;
                for (i = 0; i < 9; i++)
                    mc->stock[i] = cur[i];
                stock = mc->stock;
            }
            for (r = 0; r < 3; r++) {
                for (c = 0; c < 3; c++) {
                    int32_t sum = 0;
                    for (k = 0; k < 3; k++)
                        sum += (int32_t)live.matrix[r * 3 + k] * (int32_t)stock[k * 3 + c];
                    sum = (sum + 512) >> 10;
                    if (sum > 32767) sum = 32767;
                    else if (sum < -32768) sum = -32768;
                    final_mat[r * 3 + c] = (int16_t)sum;
                }
            }
            write_mat_pair(b3, B, final_mat);
            for (i = 0; i < 9; i++)
                mc->post[i] = final_mat[i];
            mc->valid = 2u;
            a7r3_mat_mul_hits++;
        } else {
            if (mc)
                mc->valid = 0u;
            write_mat_pair(b3, B, live.matrix);
        }
    }

    if (mask & 2u) {
        mc = find_mat_cache(b3, 1);
        if (!(mc->coef_valid == 2u && mc->b3 == b3 && coef_eq8(cur_coef, mc->coef_post))) {
            mc->b3 = b3;
            for (i = 0; i < 8; i++)
                mc->coef_stock[i] = cur_coef[i];
        }
        write_coef_pair(b3, B, live.coef);
        for (i = 0; i < 8; i++)
            mc->coef_post[i] = live.coef[i];
        mc->coef_valid = 2u;
    } else if (mc && mc->coef_valid == 2u) {
        if (coef_eq8(cur_coef, mc->coef_post))
            write_coef_pair(b3, B, mc->coef_stock);
        mc->coef_valid = 0u;
    }
}

void stub_coord_c(uint32_t C, uint32_t B)
{
    stub_coord_impl(C, B);
}

__attribute__((naked, noinline)) void stub_entry(void)
{
    __asm__ volatile(
        "push {r0-r3,r12,lr}\n"
        "ldr  r12, =0x63ac87b9\n"   /* 0x5027b8 | 1: matrix/coef tail callee */
        "blx  r12\n"
        "ldr  r0, [sp, #0]\n"
        "ldr  r1, [sp, #4]\n"
        "bl   stub_coord_c\n"
        "pop  {r0-r3,r12,lr}\n"
        "mov  r0, r5\n"
        "mov  r1, r4\n"
        "ldmia sp!, {r4,r5,r6,lr}\n"
        "ldr  r12, =0x63d7df39\n"   /* 0x7b7f38 | 1: tail publish block */
        "bx   r12\n"
        ".ltorg\n"
    );
}

static void record_seg(volatile uint32_t dst[9], volatile uint32_t *flag, const uint32_t *seg)
{
    unsigned i;
    if (!seg)
        return;
    for (i = 0u; i < 9u; i++)
        dst[i] = seg[i];
    *flag = 1u;
}

static void record_native_gamma(const uint32_t *native)
{
    unsigned i;
    if (!native)
        return;
    for (i = 0u; i < 96u; i++)
        a7r3_obs_preview_native[i] = native[i];
    a7r3_obs_preview_nat_ok = 1u;
}

static int seg_eq9(const uint32_t *segment, const uint32_t ref[9])
{
    unsigned i;
    for (i = 0u; i < 9u; i++) {
        if (segment[i] != ref[i])
            return 0;
    }
    return 1;
}

static int known_segments(const uint32_t *segment)
{
    unsigned r;
    unsigned n_segs = (unsigned)(sizeof(A7R3_KNOWN_SEGS) / sizeof(A7R3_KNOWN_SEGS[0]));
    if (!segment)
        return 0;
    for (r = 0u; r < n_segs; r++) {
        if (seg_eq9(segment, A7R3_KNOWN_SEGS[r]))
            return 1;
    }
    return 0;
}

static uint32_t classify_gamma_profile(const uint32_t *segment, const uint32_t *native)
{
    static const uint32_t seg_rec709[9] = { 2u, 2u, 4u, 3u, 4u, 3u, 4u, 4u, 3u };
    static const uint32_t seg_cine_log[9] = { 3u, 3u, 4u, 4u, 3u, 3u, 4u, 3u, 3u };
    static const uint32_t seg_hlg[9] = { 3u, 4u, 4u, 3u, 3u, 3u, 4u, 3u, 3u };

    if (!segment)
        return A7R3_GAMMA_PROF_UNKNOWN;
    if (known_segments(segment))
        return A7R3_GAMMA_PROF_CS_STD;
    if (seg_eq9(segment, seg_rec709))
        return A7R3_GAMMA_PROF_REC709;
    if (seg_eq9(segment, seg_hlg))
        return A7R3_GAMMA_PROF_HLG;
    if (seg_eq9(segment, seg_cine_log)) {
        if (!native)
            return A7R3_GAMMA_PROF_UNKNOWN;
        if (native[0] >= 58u && native[15] >= 300u && native[95] <= 845u)
            return A7R3_GAMMA_PROF_SLOG3;
        if (native[15] >= 225u && native[47] >= 420u)
            return A7R3_GAMMA_PROF_SLOG2;
        return A7R3_GAMMA_PROF_CINE;
    }
    return A7R3_GAMMA_PROF_UNKNOWN;
}

/* ---- Hook 2: Photo (CAP) Gamma at GAMMA_SITE_VA (0x63db22d8 -> cave 0x63db7984) ---- */
void photo_gamma_submit(const uint32_t *ordinates, const uint32_t *segment,
                        void *context, uint32_t arg)
{
    A7r3LiveSnapshot live;
    record_seg(a7r3_obs_photo_seg, &a7r3_obs_photo_ok, segment);
    if (segment) {
        uint32_t prof = classify_gamma_profile(segment, ordinates);
        a7r3_gamma_profile = prof;
        a7r3_pp_active = (prof != A7R3_GAMMA_PROF_CS_STD) ? 1u : 0u;
    }
    a7r3_read_snapshot(&live);
    a7r3_last_sampled[A7R3_HOOK_PHOTO_GAMMA] = live.generation;
    a7r3_lut_active_now = lut_allowed_in_current_mode(&live) ? 1u : 0u;
    if (gamma_can_apply(&live)) {
        a7r3_gamma_applied[1]++;
        if ((live.flags & A7R3_LUT_FLAG_GAMMA_REL) && ordinates) {
            uint16_t rel_t[177];
            const uint16_t *src_rel = (const uint16_t *)live.gamma;
            unsigned n_knots = (live.flags & A7R3_LUT_FLAG_GAMMA_REL177) ? 177u : 129u;
            unsigned i;
            a7r3_gamma_rel_hits[1]++;
            for (i = 0u; i < n_knots; i++)
                rel_t[i] = src_rel[i];
            for (i = 0u; i < 96u; i++) {
                live.gamma[i] = (live.flags & A7R3_LUT_FLAG_GAMMA_REL177)
                    ? eval_rel_gamma177(rel_t, ordinates[i])
                    : eval_rel_gamma129(rel_t, ordinates[i]);
            }
        }
        ordinates = live.gamma;
    } else if (live.sel && (live.mask & 4u)) {
        a7r3_gamma_bypassed[1]++;
    }
    ((void (*)(const uint32_t *, const uint32_t *, void *, uint32_t))(uintptr_t)0x63bcf6cdu)(
        ordinates, segment, context, arg);
}

__attribute__((naked, noinline)) void photo_gamma_entry(void)
{
    __asm__ volatile(
        "push {r0, r1, r2, r3, r4, lr}\n"
        "bl photo_gamma_submit\n"
        "pop {r0, r1, r2, r3, r4, lr}\n"
        "bx lr\n"
    );
}

/* ---- Hook 3: 5x9x9 3D Color Grid adapter at GRID_VA (0x63d80826) ---- */
void grid_adapter_entry(uint8_t *dest, const uint8_t *compact)
{
    A7r3LiveSnapshot live;
    uint32_t native_ptr, pointer;
    uint8_t enabled;
    unsigned i;

    if (!dest || !compact)
        return;
    for (i = 0u; i < 18u; i++)
        dest[i] = compact[0x99u + i];

    a7r3_read_snapshot(&live);
    a7r3_last_sampled[A7R3_HOOK_GRID] = live.generation;
    native_ptr = (uint32_t)compact[0xacu] |
                 ((uint32_t)compact[0xadu] << 8) |
                 ((uint32_t)compact[0xaeu] << 16) |
                 ((uint32_t)compact[0xafu] << 24);
    pointer = native_ptr;
    enabled = compact[0xb0u];
    a7r3_obs_grid_en = enabled;
    a7r3_obs_grid_ptr = native_ptr;
    if (lut_allowed_in_current_mode(&live) && (live.mask & 8u)) {
        pointer = (uint32_t)(uintptr_t)live.grid;
        enabled = 1u;
    } else if (live.restore_grid) {
        pointer = native_ptr ? native_ptr : (uint32_t)(uintptr_t)A7R3_ZERO_GRID_1620;
        enabled = 1u;
    }
    *(volatile uint32_t *)(dest + 0x14u) = pointer;
    dest[0x18u] = enabled;
}

/* ---- Hook 4: Preview Gamma at PGAMMA_VA (0x63da8dcc) ---- */
void preview_gamma_copy(uint32_t *dest, const uint32_t *native)
{
    A7r3LiveSnapshot live;
    const uint32_t *seg = native ? (native + 96) : 0;
    unsigned i;

    record_seg(a7r3_obs_preview_seg, &a7r3_obs_preview_ok, seg);
    if (seg) {
        uint32_t prof = classify_gamma_profile(seg, native);
        a7r3_gamma_profile = prof;
        a7r3_pp_active = (prof != A7R3_GAMMA_PROF_CS_STD) ? 1u : 0u;
    }
    if (native)
        record_native_gamma(native);
    a7r3_read_snapshot(&live);
    a7r3_last_sampled[A7R3_HOOK_PREVIEW_GAMMA] = live.generation;
    a7r3_lut_active_now = lut_allowed_in_current_mode(&live) ? 1u : 0u;
    if (gamma_can_apply(&live)) {
        a7r3_gamma_applied[0]++;
        if ((live.flags & A7R3_LUT_FLAG_GAMMA_REL) && native) {
            const uint16_t *rel = (const uint16_t *)live.gamma;
            a7r3_gamma_rel_hits[0]++;
            for (i = 0u; i < 96u; i++) {
                dest[i] = (live.flags & A7R3_LUT_FLAG_GAMMA_REL177)
                    ? eval_rel_gamma177(rel, native[i])
                    : eval_rel_gamma129(rel, native[i]);
            }
            return;
        }
        for (i = 0u; i < 96u; i++)
            dest[i] = live.gamma[i];
        return;
    }
    if (live.sel && (live.mask & 4u))
        a7r3_gamma_bypassed[0]++;
    if (native) {
        for (i = 0u; i < 96u; i++)
            dest[i] = native[i];
    }
}

__attribute__((naked, noinline)) void preview_gamma_entry(void)
{
    __asm__ volatile(
        "str r0, [r7, #0x420]\n"
        "push {r0, r1, r2, r3, r12, lr}\n"
        "add r0, r7, #0x278\n"
        "mov r1, r4\n"
        "bl preview_gamma_copy\n"
        "pop {r0, r1, r2, r3, r12, lr}\n"
        "ldr r12, =0x63da8ddf\n"    /* 0x7e2dde | 1 */
        "bx r12\n"
        ".ltorg\n"
    );
}

/* ---- Hook 5: RTOS BackupRead (0x635e470c) Pure-RAM 4:3 / 1:1 / 2.35:1 Virtualization ---- */
int a7r3_backup_read_entry(uint32_t id, void *out_buf)
{
    uint32_t p0, p1, fn;
    unsigned int len = 0u;

    if (a7r3_aspect43_enabled && out_buf) {
        if (a7r3_aspect235_active && a7r3_aspect235_lookup(id, out_buf, &len)) {
            a7r3_aspect43_bk_hits++;
            return (int)len;
        }
        if (a7r3_aspect11_active && a7r3_aspect11_lookup(id, out_buf, &len)) {
            a7r3_aspect43_bk_hits++;
            return (int)len;
        }
        if (a7r3_aspect43_lookup(id, out_buf, &len)) {
            a7r3_aspect43_bk_hits++;
            return (int)len;
        }
    }

    p0 = *(volatile uint32_t *)(uintptr_t)A7R3_BACKUP_READ_GOT_PTR;
    p1 = p0 ? *(volatile uint32_t *)(uintptr_t)(p0 + 0x14u) : 0u;
    fn = p1 ? *(volatile uint32_t *)(uintptr_t)(p1 + 0x298u) : 0u;
    if (!fn)
        return -1;
    return ((int (*)(uint32_t, void *))(uintptr_t)fn)(id, out_buf);
}

/* ---- Hook 5b: LiveView SyncRCCalc BaseCrop wrapper (0x63d2d958) ----
 * Keeps LiveView EE readout at unstretched stock 16:9 / 4:3 while CaptureUtilityRC
 * (0x63911876 -> 0x6390c514) still crops Still Capture to native 2.35:1 / 1:1. */
void a7r3_lv_basecrop_entry(uint16_t *out_wh, uint32_t aspect, uint32_t size)
{
    if (a7r3_aspect43_enabled && out_wh && size < 3u) {
        if (a7r3_aspect235_active && aspect == 0u) {
            uint32_t dim = a7r3_aspect169_bc_orig[size];
            if (dim) {
                out_wh[0] = (uint16_t)(dim & 0xffffu);
                out_wh[1] = (uint16_t)(dim >> 16);
                return;
            }
        }
        if (a7r3_aspect11_active && aspect == 1u) {
            uint32_t dim = A7R3_BASECROP_43_DIMS[size];
            out_wh[0] = (uint16_t)(dim & 0xffffu);
            out_wh[1] = (uint16_t)(dim >> 16);
            return;
        }
    }
    ((void (*)(uint16_t *, uint32_t, uint32_t))(uintptr_t)A7R3_BASECROP_READ_FN)(out_wh, aspect, size);
}

/* Compute centered aspect-preserving fit rect inside a 16:9 (for 2.35:1) or 4:3 (for 1:1)
 * display buffer using pure 32-bit multiply/shift math (no division on ARMv5TE). */
static int a7r3_calc_ar_fit_rect(uint16_t bw, uint16_t bh, int is_235, int is_11,
                                 uint16_t *aw, uint16_t *ah, uint16_t *dx, uint16_t *dy)
{
    if (bw < 64u || bh < 64u)
        return 0;
    if (is_235) {
        /* 3384 / 7952 = 0.4255533... -> 27889 / 65536 = 0.4255524 */
        uint32_t h = (((uint32_t)bw * 27889u + 32768u) >> 16) & ~7u;
        if (h < 32u || h >= (uint32_t)bh)
            return 0;
        *aw = bw;
        *ah = (uint16_t)h;
        *dx = 0u;
        *dy = (uint16_t)((((uint32_t)bh - h) >> 1) & ~3u);
        return 1;
    }
    if (is_11) {
        uint32_t w = (uint32_t)bh & ~7u;
        if (w < 32u || w >= (uint32_t)bw)
            return 0;
        *aw = (uint16_t)w;
        *ah = bh;
        *dx = (uint16_t)((((uint32_t)bw - w) >> 1) & ~3u);
        *dy = 0u;
        return 1;
    }
    return 0;
}

/* ---- Hook 5c: Stage_RchRcv_Resize_AutoReview (via 0x63903a1c) ----
 * When Stage_RchRcv_Resize_AutoReview calls 0x63903a1c(ctx, param, r2=8) with fill_yuv==NULL,
 * temporarily narrow ctx[0x67d2..0x67d8] to the centered 2.35:1 / 1:1 rect and enable Sony's
 * own YUV black fill ({0, 128, 128}) so AutoReview renders unstretched with black bars. */
__attribute__((naked, noinline))
static uint32_t a7r3_resize_fill_orig(void *ctx, void *param, uint32_t flags)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, r10, lr}\n"
        "mov  r4, r1\n"
        "ldr  r3, =0x01f801f8\n"
        "sub  sp, sp, #872\n"
        "ldr  r12, =0x63903a29\n" /* 0x63903a28 | 1 */
        "bx   r12\n"
        ".ltorg\n"
    );
}

uint32_t a7r3_resize_fill_entry(void *ctx, void *param, uint32_t flags)
{
    if (a7r3_aspect43_enabled && flags == 8u && ctx && param) {
        uint8_t *p = (uint8_t *)param;
        uint32_t fill_ptr = *(volatile uint32_t *)(uintptr_t)(p + 4u);
        uint8_t mode = *(volatile uint8_t *)(uintptr_t)(p + 8u);
        if (fill_ptr == 0u && mode == 0u) {
            uint32_t aspect = *(const volatile uint32_t *)(uintptr_t)((uint8_t *)ctx + 0x34u);
            int is_235 = (a7r3_aspect235_active && aspect == 0u);
            int is_11  = (a7r3_aspect11_active  && aspect == 1u);
            if (is_235 || is_11) {
                volatile uint16_t *dr = (volatile uint16_t *)(uintptr_t)((uint8_t *)ctx + 0x67ceu);
                uint16_t bw = dr[0], bh = dr[1];
                uint16_t aw, ah, dx, dy;
                if (a7r3_calc_ar_fit_rect(bw, bh, is_235, is_11, &aw, &ah, &dx, &dy)) {
                    uint16_t orig2 = dr[2], orig3 = dr[3], orig4 = dr[4], orig5 = dr[5];
                    uint32_t ret;
                    /* Narrow dst active rect without invoking RC_FILL (0x63910848),
                     * keeping stack usage below Sony's stock SD path and avoiding RC_FILL panics. */
                    dr[2] = aw;
                    dr[3] = ah;
                    dr[4] = dx;
                    dr[5] = dy;
                    ret = a7r3_resize_fill_orig(ctx, param, flags);
                    dr[2] = orig2;
                    dr[3] = orig3;
                    dr[4] = orig4;
                    dr[5] = orig5;
                    a7r3_ar_fix_hits++;
                    return ret;
                }
            }
        }
    }
    return a7r3_resize_fill_orig(ctx, param, flags);
}

/* ---- Hook 5d: AfterViewContRcStart_DstRc / _Dst (via 0x63910ea4) ----
 * Strictly filters caller LR to 0x6390f3d9 (AfterViewContRcStart_DstRc pass 2) and
 * 0x6390f589 (AfterViewContRcStart_Dst); all other RC_Resize callers take a 4-instruction
 * zero-overhead fast path straight into a7r3_rc_resize_orig. */
__attribute__((naked, noinline))
static uint32_t a7r3_rc_resize_orig(void *rc_param, void *flags, uint32_t p2,
                                    void *out_rect, void *cb)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, r10, r11, lr}\n"
        "mov  r7, r0\n"
        "sub  sp, sp, #204\n"
        "mov  r4, r1\n"
        "mov  r6, r2\n"
        "ldr  r12, =0x63910eb1\n" /* 0x63910eb0 | 1 */
        "bx   r12\n"
        ".ltorg\n"
    );
}

__attribute__((noinline))
static void a7r3_afterview_fill_black(const void *rc_param, void *cb)
{
    typedef void     (*dmm_ctor_fn)(void *mgr);
    typedef void     (*dmm_dtor_fn)(void *mgr);
    typedef uint32_t (*dmm_alloc_fn)(void *mgr, uint32_t unit, uint32_t zero, void *info);
    typedef uint32_t (*rc_acq_fn)(void *mgr, uint32_t slot, uint32_t w0, uint32_t w1,
                                  uint32_t w2, uint32_t w3, uint32_t w4,
                                  void *opt, uint32_t *out_h, uint32_t flag);
    typedef uint32_t (*rc_rel_fn)(void *mgr, uint32_t slot, uint32_t h);
    typedef uint32_t (*rc_fill_fn)(void *fill_param, void *cb_fn);
    typedef uint32_t (*rc_id_fn)(uint32_t h);
    typedef void     (*rc_wait_fn)(uint32_t id, uint32_t flag);

    uint8_t mgr[164];
    uint8_t opt[12];
    uint8_t fp[180];
    uint32_t h = 0u;
    const uint8_t *src = (const uint8_t *)rc_param;
    void *use_cb = cb ? cb : (void *)(uintptr_t)0x63d24e83u;
    uint32_t dst_ebc = *(const uint32_t *)(uintptr_t)(src + 0x8cu);
    uint16_t bw = *(const uint16_t *)(uintptr_t)(src + 0x7cu);
    uint16_t bh = *(const uint16_t *)(uintptr_t)(src + 0x7eu);
    unsigned i;

    for (i = 0u; i < sizeof(opt); i++)
        opt[i] = 0u;
    ((dmm_ctor_fn)(uintptr_t)0x63d2779bu)(mgr);

    if (dst_ebc == 0u) {
        /* Uncompressed linear YCC422 dst: RC_FILL (0x63910848) writes pure black directly. */
        if (((rc_acq_fn)(uintptr_t)0x63914ac9u)(mgr, 1u, 1u, 0u, 0u, 0u, 1u, opt, &h, 1u)) {
            for (i = 0u; i < 176u; i++)
                fp[i] = src[i];
            *(uint32_t *)(uintptr_t)(fp + 0u) = h;
            *(uint16_t *)(uintptr_t)(fp + 0x80u) = bw;
            *(uint16_t *)(uintptr_t)(fp + 0x82u) = bh;
            *(uint16_t *)(uintptr_t)(fp + 0x84u) = 0u;
            *(uint16_t *)(uintptr_t)(fp + 0x86u) = 0u;
            fp[176] = 0x00u; /* Y  */
            fp[177] = 0x80u; /* Cb */
            fp[178] = 0x80u; /* Cr */
            fp[179] = 0x00u;
            if (((rc_fill_fn)(uintptr_t)0x63910849u)(fp, use_cb)) {
                uint32_t id = ((rc_id_fn)(uintptr_t)0x63d24ea5u)(h);
                ((rc_wait_fn)(uintptr_t)0x63908de9u)(id, 1u);
            }
            ((rc_rel_fn)(uintptr_t)0x63914b51u)(mgr, 1u, h);
        }
    } else {
        /* EBC-compressed dst (ctx+0x6850 == 1): rcct_Fill (0x63a2a3b4) hardcodes
         * outputImage.ebc = 0 (linear), which decodes as gray static on an EBC buffer.
         * Fix: allocate a temporary uncommitted DMM scratch buffer, fill a 256x256
         * linear pure-black patch via RC_FILL, then hardware RC_Resize (w2=1 -> bit
         * 0x200 output-EBC encoder) into AfterView's full dst buffer with dst_ebc=1. */
        uint8_t info[112];
        uint32_t alloc_rc;
        for (i = 0u; i < sizeof(info); i++)
            info[i] = 0u;
        /* r2 = 1u (lock_flag=1): allocate + lock + populate info+8/16/20 (memList)
         * and register unlock+free (flag=2) in mgr for automatic cleanup by dmm_dtor. */
        alloc_rc = ((dmm_alloc_fn)(uintptr_t)0x63914885u)(mgr, 0x00050b0bu, 1u, info);
        if (alloc_rc != 0u)
            alloc_rc = ((dmm_alloc_fn)(uintptr_t)0x63914885u)(mgr, 0x00050b2eu, 1u, info);
        if (alloc_rc == 0u) {
            uint16_t tmp_cnt  = *(const uint16_t *)(uintptr_t)(info + 8u);
            uint32_t tmp_addr = *(const uint32_t *)(uintptr_t)(info + 16u);
            uint32_t tmp_size = *(const uint32_t *)(uintptr_t)(info + 20u);
            uint32_t dst_addr = *(const uint32_t *)(uintptr_t)(src + 0x5cu);
            uint16_t sw = 256u, sh = 256u;
            if (sw > bw)
                sw = (uint16_t)(bw & ~1u);
            if (sh > bh)
                sh = (uint16_t)(bh & ~1u);
            while (sw > 64u && (uint32_t)sw * (uint32_t)sh * 2u > tmp_size) {
                sw >>= 1;
                sh >>= 1;
            }
            if (tmp_cnt >= 1u && tmp_addr != 0u && tmp_addr != dst_addr &&
                sw >= 32u && sh >= 32u && (uint32_t)sw * (uint32_t)sh * 2u <= tmp_size) {
                int filled = 0;
                /* Step 1: linear RC_FILL pure black into scratch buffer. */
                if (((rc_acq_fn)(uintptr_t)0x63914ac9u)(mgr, 1u, 1u, 0u, 0u, 0u, 1u, opt, &h, 1u)) {
                    for (i = 0u; i < 180u; i++)
                        fp[i] = 0u;
                    *(uint32_t *)(uintptr_t)(fp + 0x00u) = h;
                    *(uint32_t *)(uintptr_t)(fp + 0x58u) = 1u;
                    *(uint32_t *)(uintptr_t)(fp + 0x5cu) = tmp_addr;
                    *(uint32_t *)(uintptr_t)(fp + 0x60u) = tmp_size;
                    *(uint16_t *)(uintptr_t)(fp + 0x7cu) = sw;
                    *(uint16_t *)(uintptr_t)(fp + 0x7eu) = sh;
                    *(uint16_t *)(uintptr_t)(fp + 0x80u) = sw;
                    *(uint16_t *)(uintptr_t)(fp + 0x82u) = sh;
                    fp[176] = 0x00u; /* Y  */
                    fp[177] = 0x80u; /* Cb */
                    fp[178] = 0x80u; /* Cr */
                    if (((rc_fill_fn)(uintptr_t)0x63910849u)(fp, use_cb)) {
                        uint32_t id = ((rc_id_fn)(uintptr_t)0x63d24ea5u)(h);
                        ((rc_wait_fn)(uintptr_t)0x63908de9u)(id, 1u);
                        filled = 1;
                    }
                    ((rc_rel_fn)(uintptr_t)0x63914b51u)(mgr, 1u, h);
                }
                /* Step 2: hardware RC_Resize linear black -> EBC-encoded AfterView dst. */
                if (filled &&
                    ((rc_acq_fn)(uintptr_t)0x63914ac9u)(mgr, 1u, 1u, 0u, 1u, 0u, 0u, opt, &h, 1u)) {
                    uint16_t dummy_out[6];
                    for (i = 0u; i < 176u; i++)
                        fp[i] = 0u;
                    *(uint32_t *)(uintptr_t)(fp + 0x00u) = h;
                    *(uint32_t *)(uintptr_t)(fp + 0x08u) = 1u;
                    *(uint32_t *)(uintptr_t)(fp + 0x0cu) = tmp_addr;
                    *(uint32_t *)(uintptr_t)(fp + 0x10u) = tmp_size;
                    *(uint16_t *)(uintptr_t)(fp + 0x2cu) = sw;
                    *(uint16_t *)(uintptr_t)(fp + 0x2eu) = sh;
                    *(uint16_t *)(uintptr_t)(fp + 0x30u) = sw;
                    *(uint16_t *)(uintptr_t)(fp + 0x32u) = sh;
                    *(uint16_t *)(uintptr_t)(fp + 0x38u) = sw;
                    *(uint16_t *)(uintptr_t)(fp + 0x3au) = sh;
                    for (i = 0u; i < 36u; i++)
                        fp[0x58u + i] = src[0x58u + i];
                    *(uint16_t *)(uintptr_t)(fp + 0x7cu) = bw;
                    *(uint16_t *)(uintptr_t)(fp + 0x7eu) = bh;
                    *(uint16_t *)(uintptr_t)(fp + 0x80u) = bw;
                    *(uint16_t *)(uintptr_t)(fp + 0x82u) = bh;
                    *(uint32_t *)(uintptr_t)(fp + 0x88u) = *(const uint32_t *)(uintptr_t)(src + 0x88u);
                    *(uint32_t *)(uintptr_t)(fp + 0x8cu) = dst_ebc;
                    if (a7r3_rc_resize_orig(fp, opt, 0u, dummy_out, use_cb) != 0u) {
                        uint32_t id = ((rc_id_fn)(uintptr_t)0x63d24ea5u)(h);
                        ((rc_wait_fn)(uintptr_t)0x63908de9u)(id, 1u);
                    }
                    ((rc_rel_fn)(uintptr_t)0x63914b51u)(mgr, 1u, h);
                }
            }
        }
    }
    ((dmm_dtor_fn)(uintptr_t)0x63914d45u)(mgr);
}

uint32_t a7r3_afterview_rc_resize_c(void *rc_param, void *flags, uint32_t p2,
                                    void *out_rect, void *cb)
{
    if (a7r3_aspect43_enabled && rc_param && (a7r3_aspect235_active || a7r3_aspect11_active)) {
        uint8_t *rp = (uint8_t *)rc_param;
        volatile uint16_t *dr = (volatile uint16_t *)(uintptr_t)(rp + 0x7cu);
        uint16_t bw = dr[0], bh = dr[1];
        int is_235 = (a7r3_aspect235_active && (uint32_t)bw * 10u > (uint32_t)bh * 15u);
        int is_11  = (a7r3_aspect11_active  && (uint32_t)bw * 10u > (uint32_t)bh * 12u &&
                                               (uint32_t)bw * 10u < (uint32_t)bh * 15u);
        uint16_t aw, ah, dx, dy;
        if ((is_235 || is_11) &&
            a7r3_calc_ar_fit_rect(bw, bh, is_235, is_11, &aw, &ah, &dx, &dy)) {
            uint32_t ret;
            /* Pre-fill AfterView's full dst YCbCr buffer to pure black via a separate
             * standalone RC handle before ISP-pipelined RC_Resize draws the centered
             * 2.35:1 / 1:1 sub-rect, eliminating the 1-frame stale/garbage overlay. */
            a7r3_afterview_fill_black(rc_param, cb);
            dr[2] = aw;
            dr[3] = ah;
            dr[4] = dx;
            dr[5] = dy;
            ret = a7r3_rc_resize_orig(rc_param, flags, p2, out_rect, cb);
            if (ret != 0u && out_rect) {
                volatile uint16_t *o16 = (volatile uint16_t *)out_rect;
                o16[2] = bw;
                o16[3] = bh;
                o16[4] = 0u;
                o16[5] = 0u;
            }
            a7r3_av_fix_hits++;
            return ret;
        }
    }
    return a7r3_rc_resize_orig(rc_param, flags, p2, out_rect, cb);
}

__attribute__((naked, noinline))
void a7r3_rc_resize_entry(void)
{
    __asm__ volatile(
        "ldr  r12, =0x6390f3d9\n"
        "cmp  lr, r12\n"
        "beq  1f\n"
        "ldr  r12, =0x6390f589\n"
        "cmp  lr, r12\n"
        "bne  a7r3_rc_resize_orig\n"
        "1:\n"
        "b    a7r3_afterview_rc_resize_c\n"
        ".ltorg\n"
    );
}

/* ---- Hook 5e: Stage_RchRcv_Resize_AutoReview (0x63904210) ----
 * On LCD/EVF (disp_dev 1 or 2), stock Sony bypasses DrvRcHV_Base and displays the
 * stretched 16:9/4:3 ScreenNail (ctx+0x62fa) directly. For native 2.35:1 / 1:1 captures,
 * allocate a dedicated AutoReview buffer (0x00050b0b on LCD/EVF, 0x00050b2e on HDMI)
 * and invoke DrvRcHV_Base(ctx, param, 8) with fill_ptr={0, 0x80, 0x80} (pure black,
 * identical to Sony's own Stage_RchRcv_ResizeFill_PanoramaAutoReview at 0x63904050)
 * and centered dst active rect. Fails closed to stock Stage_RchRcv_Resize_AutoReview
 * on any allocation/dimension error. */
__attribute__((naked, noinline))
static uint32_t a7r3_ar_stage_orig(void *stage_arg)
{
    __asm__ volatile(
        "push {r4, r5, lr}\n"
        "sub  sp, sp, #420\n"
        "ldr  r12, =0x63d15a5f\n" /* 0x63d15a5e | 1 (Thumb: get ctx from stage_arg) */
        "blx  r12\n"
        "ldr  r5, =0x00e232d8\n"  /* exact PC-rel constant from [0x63904308] */
        "ldr  r3, =0x00001774\n"  /* exact PC-rel constant from [0x6390430c] */
        "ldr  r12, =0x6390421d\n" /* 0x6390421c | 1 (Thumb: add r5, pc; ldr r3, [r5, r3]) */
        "bx   r12\n"
        ".ltorg\n"
    );
}

__attribute__((noinline))
static int a7r3_ar_stage_impl(uint8_t *ctx, uint32_t unit_type, int is_235, int is_11)
{
    typedef void     (*dmm_ctor_fn)(void *dmm);
    typedef uint32_t (*dmm_alloc_fn)(void *dmm, uint32_t unit, uint32_t zero, void *info);
    typedef uint32_t (*dmm_commit_fn)(void *dmm, uint32_t buf_id);
    typedef void     (*dmm_dtor_fn)(void *dmm);
    typedef void     (*stage_mark_fn)(void *ctx, uint32_t id);

    volatile uint16_t *dr = (volatile uint16_t *)(uintptr_t)(ctx + 0x67ceu);
    uint16_t orig[6];
    uint16_t bw, bh, aw, ah, dx, dy;
    uint8_t dmm[164];
    uint8_t info[112];
    uint8_t param[28];
    uint16_t black_yuv[3];
    uint32_t rc;
    int ok = 0;
    unsigned i;

    for (i = 0u; i < 6u; i++)
        orig[i] = dr[i];
    bw = orig[0];
    bh = orig[1];
    if (unit_type == 0x00050b0bu && (bw == 0u || bh == 0u)) {
        const volatile uint16_t *sr = (const volatile uint16_t *)(uintptr_t)(ctx + 0x678eu);
        bw = sr[0];
        bh = sr[1];
    }
    if (!a7r3_calc_ar_fit_rect(bw, bh, is_235, is_11, &aw, &ah, &dx, &dy))
        return 0;

    ((dmm_ctor_fn)(uintptr_t)0x63d2779bu)(dmm);
    if (((dmm_alloc_fn)(uintptr_t)0x63914885u)(dmm, unit_type, 0u, info) == 0u) {
        uint16_t src_id = *(const volatile uint16_t *)(uintptr_t)(ctx + 0x62fau);
        uint16_t dst_id = *(const volatile uint16_t *)(uintptr_t)(info + 4u);

        ((stage_mark_fn)(uintptr_t)0x63d2516fu)(ctx, 0x189u);
        for (i = 0u; i < sizeof(param); i++)
            param[i] = 0u;
        black_yuv[0] = 0x00u;
        black_yuv[1] = 0x80u;
        black_yuv[2] = 0x80u;
        *(uint16_t *)(uintptr_t)(param + 0u) = src_id;
        *(uint16_t *)(uintptr_t)(param + 2u) = dst_id;
        *(uint32_t *)(uintptr_t)(param + 4u) = (uint32_t)(uintptr_t)black_yuv;

        dr[0] = bw;
        dr[1] = bh;
        dr[2] = aw;
        dr[3] = ah;
        dr[4] = dx;
        dr[5] = dy;
        rc = a7r3_resize_fill_orig(ctx, param, 8u);
        for (i = 0u; i < 6u; i++)
            dr[i] = orig[i];

        if (rc <= 1u) {
            uint32_t h = ((dmm_commit_fn)(uintptr_t)0x63d27833u)(dmm, dst_id);
            *(volatile uint16_t *)(uintptr_t)(ctx + 0x62feu) = (uint16_t)h;
            *(volatile uint32_t *)(uintptr_t)(ctx + 0x6718u) = unit_type;
            *(volatile uint8_t  *)(uintptr_t)(ctx + 0x6751u) = 0u;
            a7r3_ar_fix_hits++;
            ok = 1;
        }
    }
    ((dmm_dtor_fn)(uintptr_t)0x63914d45u)(dmm);
    return ok;
}

uint32_t a7r3_ar_stage_entry(void *stage_arg)
{
    if (a7r3_aspect43_enabled && (a7r3_aspect235_active || a7r3_aspect11_active) && stage_arg) {
        uint8_t *ctx = *(uint8_t * const *)(uintptr_t)stage_arg;
        if (ctx) {
            uint32_t aspect = *(const volatile uint32_t *)(uintptr_t)(ctx + 0x34u);
            int is_235 = (a7r3_aspect235_active && aspect == 0u);
            int is_11  = (a7r3_aspect11_active  && aspect == 1u);
            if (is_235 || is_11) {
                uint32_t disp_obj = *(const volatile uint32_t *)(uintptr_t)0x64728c6cu;
                uint32_t dev = disp_obj ? *(const volatile uint32_t *)(uintptr_t)(disp_obj + 0x2cu) : 1u;
                uint32_t unit_type = ((dev - 1u) <= 1u) ? 0x00050b0bu : 0x00050b2eu;
                if (a7r3_ar_stage_impl(ctx, unit_type, is_235, is_11))
                    return 0u;
            }
        }
    }
    return a7r3_ar_stage_orig(stage_arg);
}

/* ---- Hook 6: Imola AVC Encode Start Param (0x639e1a4c) ---- */
__attribute__((naked, noinline))
static int video_enc_orig_trampoline(void *enc_obj, void *start_param)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, lr}\n"
        "mov  r5, r0\n"
        "ldrb r3, [r0, #0x804]\n"
        "sub  sp, sp, #0x20\n"
        "ldr  r12, =0x639e1a59\n" /* 0x41ba58 | 1 */
        "bx   r12\n"
    );
}

int video_enc_param_entry(uint8_t *enc_obj, uint8_t *start_param)
{
    int ret = video_enc_orig_trampoline(enc_obj, start_param);
    uint32_t flags, mbps, gop_mode, stype;
    uint32_t off_gop_n, off_gop_m, off_prof, off_lvl, off_chroma, off_bd, off_ld, off_cd;
    uint8_t orig_prof, new_prof, new_chroma, new_bd, ebc_ld, ebc_cd;
    int is_hevc;

    if (!ret || !enc_obj || !start_param)
        return ret;

    stype = *(const volatile uint32_t *)(uintptr_t)(enc_obj + 0x6f8u);
    if (*(const volatile uint32_t *)(uintptr_t)(enc_obj + 0x6fcu) > 60u)
        return ret;
    is_hevc = (stype == 0x0eu);
    off_gop_n  = is_hevc ? 0x96u : 0x98u;
    off_gop_m  = is_hevc ? 0x98u : 0x9au;
    off_prof   = is_hevc ? 0x9bu : 0x9fu;
    off_lvl    = is_hevc ? 0x9cu : 0xa0u;
    off_chroma = is_hevc ? 0x9eu : 0xa1u;
    off_bd     = is_hevc ? 0x9fu : 0xa2u;
    off_ld     = is_hevc ? 0xa0u : 0xa3u;
    off_cd     = is_hevc ? 0xa1u : 0xa4u;

    orig_prof  = *(const volatile uint8_t *)(uintptr_t)(start_param + off_prof);
    new_prof   = orig_prof;
    new_chroma = *(const volatile uint8_t *)(uintptr_t)(start_param + off_chroma);
    new_bd     = *(const volatile uint8_t *)(uintptr_t)(start_param + off_bd);
    ebc_ld     = *(const volatile uint8_t *)(uintptr_t)(start_param + off_ld);
    ebc_cd     = *(const volatile uint8_t *)(uintptr_t)(start_param + off_cd);
    a7r3_vid_enc_hits++;
    a7r3_vid_last_stype    = stype;
    a7r3_vid_last_w        = *(const volatile uint16_t *)(uintptr_t)(enc_obj + 0x6ecu);
    a7r3_vid_last_h        = *(const volatile uint16_t *)(uintptr_t)(enc_obj + 0x6eeu);
    a7r3_vid_last_orig_nal = *(const volatile uint32_t *)(uintptr_t)(start_param + 0xb0u);
    a7r3_vid_last_orig_lvl = *(const volatile uint8_t *)(uintptr_t)(start_param + off_lvl);
    a7r3_vid_last_orig_gop = *(const volatile uint16_t *)(uintptr_t)(start_param + off_gop_n);
    a7r3_vid_last_new_nal  = a7r3_vid_last_orig_nal;
    a7r3_vid_last_new_lvl  = a7r3_vid_last_orig_lvl;
    a7r3_vid_last_new_gop  = a7r3_vid_last_orig_gop;
    a7r3_vid_last_prof     = ((uint32_t)(ebc_ld & 0xfu) << 28) |
                             ((uint32_t)(ebc_cd & 0xfu) << 24) |
                             ((uint32_t)orig_prof << 16) |
                             ((uint32_t)new_prof << 8) |
                             ((uint32_t)(new_chroma & 0xfu) << 4) |
                             (uint32_t)(new_bd & 0xfu);

    flags = a7r3_video_cfg.flags;
    mbps = a7r3_video_cfg.bitrate_mbps;
    gop_mode = a7r3_video_cfg.gop_mode;

    if ((flags & A7R3_VID_FLAG_ENABLED) && (stype == 4u || is_hevc)) {
        int modified = 0;

        if (mbps > 0u) {
            uint32_t tar_bps, nal_bps, cpb_bits;
            uint32_t tar_v1, nal_v1, cpb_v1;
            uint32_t nal_sh = is_hevc ? 12u : 13u;
            uint32_t nal_sc = is_hevc ? 6u  : 7u;
            uint32_t cpb_sh = is_hevc ? 8u  : 9u;
            uint32_t cpb_sc = is_hevc ? 4u  : 5u;
            uint8_t cur_lvl, new_lvl;

            if (mbps < 60u)
                mbps = 60u;
            else if (mbps > 260u)
                mbps = 260u;

            /* Pure shift/mul math (no division on ARMv5TE kernel build). */
            tar_bps = (mbps - 3u) * 1000000u;
            tar_v1 = (tar_bps >> 6) - 1u;

            nal_bps = mbps * 1000000u;
            nal_v1 = (nal_bps >> nal_sh) - 1u;

            cpb_bits = (mbps + 4u) * 1000000u;
            if (cpb_bits > 192000000u)
                cpb_bits = 192000000u;
            cpb_v1 = (cpb_bits >> cpb_sh) - 1u;

            *(volatile uint32_t *)(uintptr_t)(start_param + 0xacu) = (tar_v1 << 8) | 0u;
            *(volatile uint32_t *)(uintptr_t)(start_param + 0xb0u) = (nal_v1 << 8) | nal_sc;
            *(volatile uint32_t *)(uintptr_t)(start_param + 0xb4u) = (cpb_v1 << 8) | cpb_sc;

            cur_lvl = *(const volatile uint8_t *)(uintptr_t)(start_param + off_lvl);
            new_lvl = cur_lvl;
            if (!is_hevc) {
                if (mbps > 240u && new_lvl < 52u)
                    new_lvl = 52u;
                else if (mbps > 62u && new_lvl < 51u)
                    new_lvl = 51u;
                *(volatile uint8_t *)(uintptr_t)(start_param + off_lvl) = new_lvl;
            }

            a7r3_vid_last_new_nal = *(const volatile uint32_t *)(uintptr_t)(start_param + 0xb0u);
            a7r3_vid_last_new_lvl = new_lvl;
            modified = 1;
        }

        if (gop_mode == A7R3_VID_GOP_SHORT || gop_mode == A7R3_VID_GOP_ULTRA) {
            uint16_t orig_n = *(const volatile uint16_t *)(uintptr_t)(start_param + off_gop_n);
            uint16_t orig_m = *(const volatile uint16_t *)(uintptr_t)(start_param + off_gop_m);
            if (orig_n >= 8u) {
                uint16_t new_n = (gop_mode == A7R3_VID_GOP_ULTRA) ? 6u : (uint16_t)(orig_n >> 1);
                if (new_n < 6u)
                    new_n = 6u;
                *(volatile uint16_t *)(uintptr_t)(start_param + off_gop_n) = new_n;
                if (orig_m >= orig_n) {
                    *(volatile uint16_t *)(uintptr_t)(start_param + off_gop_m) =
                        (orig_m == orig_n) ? new_n : (uint16_t)(new_n * 2u);
                }
                a7r3_vid_last_new_gop = new_n;
                modified = 1;
            }
        }

        if (flags & A7R3_VID_FLAG_CHROMA422) {
            new_prof = is_hevc ? 4u : 0x7au; /* 4=HEVC RExt, 0x7a=H.264 High 4:2:2 */
            new_chroma = 2u;                 /* chroma_format_idc = 2 (4:2:2) */
            new_bd = (flags & A7R3_VID_FLAG_BIT10) ? 1u : 0u; /* 0=8-bit, 1=10-bit */
            *(volatile uint8_t *)(uintptr_t)(start_param + off_prof)   = new_prof;
            *(volatile uint8_t *)(uintptr_t)(start_param + off_chroma) = new_chroma;
            *(volatile uint8_t *)(uintptr_t)(start_param + off_bd)     = new_bd;
            if (new_bd != 0u) {
                ebc_ld = 4u; /* 10-bit 4:2:2 EbcModeLD */
                ebc_cd = (a7r3_vid_last_w > 1920u) ? 6u : 4u; /* 4K test (4,6); 1080p (4,4) */
                *(volatile uint8_t *)(uintptr_t)(start_param + off_ld) = ebc_ld;
                *(volatile uint8_t *)(uintptr_t)(start_param + off_cd) = ebc_cd;
            }
            a7r3_vid_last_prof = ((uint32_t)(ebc_ld & 0xfu) << 28) |
                                 ((uint32_t)(ebc_cd & 0xfu) << 24) |
                                 ((uint32_t)orig_prof << 16) |
                                 ((uint32_t)new_prof << 8) |
                                 ((uint32_t)(new_chroma & 0xfu) << 4) |
                                 (uint32_t)(new_bd & 0xfu);
            modified = 1;
        }

        if (modified)
            a7r3_vid_enc_applied++;
        if (a7r3_vid_last_w > 1920u) {
            a7r3_vid_big_info[0] = stype; a7r3_vid_big_info[1] = a7r3_vid_last_w;
            a7r3_vid_big_info[2] = a7r3_vid_last_h; a7r3_vid_big_info[3] = orig_prof;
            a7r3_vid_big_info[4] = a7r3_vid_last_prof; a7r3_vid_big_info[5]++;
        }
    }

    return ret;
}

/* ---- Hook 6c: ImolaCreateCh (0x639cc1bc): 4K 8-bit 4:2:2 channel setup ---- */
__attribute__((naked, noinline))
static int video_cch_orig_trampoline(void *ch_ctx, uint8_t *param, uint32_t mode)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, r10, r11, lr}\n"
        "mov  r5, r1\n"
        "sub  sp, sp, #0x34\n"
        "mov  r10, r2\n"
        "ldr  r0, [r1, #0x14]\n"
        "ldr  r12, =0x639cc1c9\n" /* 0x639cc1c8 | 1 */
        "bx   r12\n"
    );
}

/* Set by video_cfg_param_entry when capture fps (cfg+0x18) > 60 (S&Q / HFR). */
volatile uint32_t a7r3_vid_sq_block;

int video_cch_entry(void *ch_ctx, uint8_t *param, uint32_t mode)
{
    int ret;
    uint16_t w = 0u, h = 0u;
    uint8_t bd = 0u, chroma = 0u, codec = 0u, ld = 0u, cd = 0u, dpb = 0u, new_chroma = 0u;
    uint32_t frm_sz = 0u;

    if (param) {
        uint32_t flags = a7r3_video_cfg.flags;
        w      = *(const volatile uint16_t *)(uintptr_t)(param + 2u);
        h      = *(const volatile uint16_t *)(uintptr_t)(param + 4u);
        bd     = *(const volatile uint8_t *)(uintptr_t)(param + 6u);
        chroma = *(const volatile uint8_t *)(uintptr_t)(param + 7u);
        codec  = *(const volatile uint8_t *)(uintptr_t)(param + 8u);
        ld     = *(const volatile uint8_t *)(uintptr_t)(param + 0xau);
        cd     = *(const volatile uint8_t *)(uintptr_t)(param + 0xbu);
        dpb    = *(const volatile uint8_t *)(uintptr_t)(param + 0xcu);
        frm_sz = *(const volatile uint32_t *)(uintptr_t)(param + 0x18u);
        new_chroma = chroma;

        if (!a7r3_vid_sq_block &&
            (flags & (A7R3_VID_FLAG_ENABLED | A7R3_VID_FLAG_CHROMA422)) ==
                (A7R3_VID_FLAG_ENABLED | A7R3_VID_FLAG_CHROMA422) &&
            w >= 1920u && chroma == 1u) {
            *(volatile uint8_t *)(uintptr_t)(param + 7u) = 2u;
            new_chroma = 2u;
            if (flags & A7R3_VID_FLAG_BIT10) {
                *(volatile uint8_t *)(uintptr_t)(param + 6u) = 1u;   /* BitDepth = 10-bit */
                *(volatile uint8_t *)(uintptr_t)(param + 0xau) = 4u; /* EbcModeLD = 4 */
                *(volatile uint8_t *)(uintptr_t)(param + 0xbu) = (w > 1920u) ? 6u : 4u; /* 4K: 6 (fits 100M FrmBuf), 1080p: 4 */
                new_chroma = 0x12u;
            }
        }
    }

    ret = video_cch_orig_trampoline(ch_ctx, param, mode);

    if (param && (w >= 1920u || a7r3_vid_cch_info[5] == 0u)) {
        a7r3_vid_cch_info[0] = ((uint32_t)w << 16) | (uint32_t)h;
        a7r3_vid_cch_info[1] = ((uint32_t)bd << 24) |
                               ((uint32_t)chroma << 16) |
                               ((uint32_t)codec << 8) |
                               (uint32_t)dpb;
        a7r3_vid_cch_info[2] = ((uint32_t)ld << 8) | (uint32_t)cd;
        a7r3_vid_cch_info[3] = frm_sz;
        a7r3_vid_cch_info[4] = (uint32_t)new_chroma | (((uint32_t)ret & 0xffu) << 8);
        a7r3_vid_cch_info[5]++;
    }
    return ret;
}

/* ---- Hook 6b: Imola set_config_param (0x639e2608): 4K XAVC S AVC -> HEVC ---- */
volatile uint32_t a7r3_hevc_active;

__attribute__((naked, noinline))
static int video_cfg_orig_trampoline(void *enc_obj, const void *cfg_in)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, r9, lr}\n"
        "mov  r4, r0\n"
        "add  r0, r0, #0x6e0\n"
        "sub  sp, sp, #0x24\n"
        "ldr  r12, =0x639e2615\n" /* 0x41c614 | 1 */
        "bx   r12\n"
    );
}

int video_cfg_param_entry(uint8_t *enc_obj, const uint8_t *cfg_in)
{
    uint8_t local_cfg[0x88] __attribute__((aligned(4)));
    uint32_t stype, fps_idx, br_idx, cap_fps, new_br, flags;
    uint16_t w, h;
    unsigned int i;
    int ret;

    if (cfg_in) {
        cap_fps = *(const volatile uint32_t *)(uintptr_t)(cfg_in + 0x18u);
        a7r3_vid_sq_block = (cap_fps > 60u) ? 1u : 0u;
    } else {
        cap_fps = 0u;
    }

    flags = a7r3_video_cfg.flags;
    if (!enc_obj || !cfg_in || cap_fps > 60u ||
        (flags & (A7R3_VID_FLAG_ENABLED | A7R3_VID_FLAG_HEVC)) !=
            (A7R3_VID_FLAG_ENABLED | A7R3_VID_FLAG_HEVC)) {
        a7r3_hevc_active = 0u;
        return video_cfg_orig_trampoline(enc_obj, cfg_in);
    }

    stype   = *(const volatile uint32_t *)(uintptr_t)(cfg_in + 0x14u);
    w       = *(const volatile uint16_t *)(uintptr_t)(cfg_in + 0x08u);
    h       = *(const volatile uint16_t *)(uintptr_t)(cfg_in + 0x0au);
    fps_idx = *(const volatile uint32_t *)(uintptr_t)(cfg_in + 0x20u);
    br_idx  = *(const volatile uint32_t *)(uintptr_t)(cfg_in + 0x34u);

    if (stype != 4u) {
        a7r3_hevc_active = 0u;
        return video_cfg_orig_trampoline(enc_obj, cfg_in);
    }
    if (w == 3840u && h == 2160u && (fps_idx == 2u || fps_idx == 3u) &&
        (br_idx == 0x0bu || br_idx == 0x0cu)) {
        new_br = 0x0cu; /* 4K 30p/25p HEVC_MP4 60M row */
    } else if (w == 1920u && h == 1080u && (fps_idx == 0u || fps_idx == 1u)) {
        new_br = 0x0du; /* 1080p 60p/50p HEVC_MP4 50M row */
    } else {
        a7r3_hevc_active = 0u;
        return video_cfg_orig_trampoline(enc_obj, cfg_in);
    }

    for (i = 0u; i < 0x88u; i++)
        local_cfg[i] = cfg_in[i];
    *(volatile uint32_t *)(uintptr_t)(local_cfg + 0x14u) = 0x0eu; /* HEVC_MP4 */
    *(volatile uint32_t *)(uintptr_t)(local_cfg + 0x34u) = new_br;

    ret = video_cfg_orig_trampoline(enc_obj, local_cfg);
    if (*(const volatile uint32_t *)(uintptr_t)(enc_obj + 0x7e4u) == 0u) {
        /* No HEVC config row: fall back to the stock AVC configuration. */
        a7r3_hevc_active = 0u;
        return video_cfg_orig_trampoline(enc_obj, cfg_in);
    }
    a7r3_hevc_active = 1u;
    return ret;
}

/* ---- Hook 7-9: 1080p Sensor Oversampling (FF 4K / S35 5K) ---- */
__attribute__((naked, noinline))
static uint32_t video_dm_pal_orig_trampoline(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                             uint32_t movie_size, uint32_t arg4)
{
    __asm__ volatile(
        "push {r3, r4, r5, r6, r7, lr}\n"
        "mov  r5, r1\n"
        "ldr  r4, =0x647274f8\n"
        "mov  r6, r2\n"
        "ldr  r7, [sp, #0x18]\n"
        "ldr  r12, =0x639284b9\n" /* 0x3624b8 | 1 */
        "bx   r12\n"
    );
}

__attribute__((naked, noinline))
static uint32_t video_dm_ntsc_orig_trampoline(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                              uint32_t movie_size, uint32_t arg4, uint32_t arg5)
{
    __asm__ volatile(
        "push {r3, r4, r5, r6, r7, lr}\n"
        "mov  r6, r2\n"
        "ldr  r4, =0x647274f8\n"
        "mov  r5, r1\n"
        "ldr  r7, [sp, #0x18]\n"
        "ldr  r12, =0x6392858d\n" /* 0x36258c | 1 */
        "bx   r12\n"
    );
}

__attribute__((naked, noinline))
static uint32_t video_dm_24p_orig_trampoline(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                                             uint32_t movie_size, uint32_t arg4)
{
    __asm__ volatile(
        "push {r3, r4, r5, lr}\n"
        "mov  r4, r2\n"
        "ldr  r5, [sp, #0x10]\n"
        "cmp  r0, #0\n"
        "ldrne r12, =0x63d2b8db\n" /* 0x7658da | 1 */
        "bxne r12\n"
        "cmp  r3, #4\n"
        "ldrne r12, =0x63d2b8e7\n" /* 0x7658e6 | 1 */
        "bxne r12\n"
        "ldr  r12, =0x63d2b897\n"  /* 0x765896 | 1 */
        "bx   r12\n"
    );
}

static uint32_t pick_oversample_apsc(uint32_t orig_is_apsc, uint32_t os_mode)
{
    if (os_mode == A7R3_VID_OS_FF4K)
        return 0u;
    if (os_mode == A7R3_VID_OS_S35_5K)
        return 1u;
    return orig_is_apsc ? 1u : 0u;
}

uint32_t video_dm_pal_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                            uint32_t movie_size, uint32_t arg4)
{
    uint32_t orig_dm = video_dm_pal_orig_trampoline(is_apsc, r1, r2, movie_size, arg4);
    uint32_t flags = a7r3_video_cfg.flags;
    uint32_t os = a7r3_video_cfg.oversample;
    uint32_t new_dm = orig_dm;

    a7r3_vid_dm_hits++;
    a7r3_vid_last_dm_kind = 1u;
    a7r3_vid_last_dm_msize = movie_size;
    a7r3_vid_last_dm_orig = orig_dm;

    if (!a7r3_vid_sq_block && (flags & A7R3_VID_FLAG_ENABLED) &&
        os != A7R3_VID_OS_OFF && movie_size != 4u && arg4 <= 2u) {
        uint32_t eff_apsc = pick_oversample_apsc(is_apsc, os);
        new_dm = video_dm_pal_orig_trampoline(eff_apsc, r1, r2, 4u, arg4);
        a7r3_vid_dm_applied++;
    }
    a7r3_vid_last_dm_new = new_dm;
    return new_dm;
}

uint32_t video_dm_ntsc_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                             uint32_t movie_size, uint32_t arg4, uint32_t arg5)
{
    uint32_t orig_dm = video_dm_ntsc_orig_trampoline(is_apsc, r1, r2, movie_size, arg4, arg5);
    uint32_t flags = a7r3_video_cfg.flags;
    uint32_t os = a7r3_video_cfg.oversample;
    uint32_t new_dm = orig_dm;

    a7r3_vid_dm_hits++;
    a7r3_vid_last_dm_kind = 2u;
    a7r3_vid_last_dm_msize = movie_size;
    a7r3_vid_last_dm_orig = orig_dm;

    if (!a7r3_vid_sq_block && (flags & A7R3_VID_FLAG_ENABLED) &&
        os != A7R3_VID_OS_OFF && movie_size != 4u && arg4 <= 2u) {
        uint32_t eff_apsc = pick_oversample_apsc(is_apsc, os);
        new_dm = video_dm_ntsc_orig_trampoline(eff_apsc, r1, r2, 4u, arg4, arg5);
        a7r3_vid_dm_applied++;
    }
    a7r3_vid_last_dm_new = new_dm;
    return new_dm;
}

uint32_t video_dm_24p_entry(uint32_t is_apsc, uint32_t r1, uint32_t r2,
                            uint32_t movie_size, uint32_t arg4)
{
    uint32_t orig_dm = video_dm_24p_orig_trampoline(is_apsc, r1, r2, movie_size, arg4);
    uint32_t flags = a7r3_video_cfg.flags;
    uint32_t os = a7r3_video_cfg.oversample;
    uint32_t new_dm = orig_dm;

    a7r3_vid_dm_hits++;
    a7r3_vid_last_dm_kind = 3u;
    a7r3_vid_last_dm_msize = movie_size;
    a7r3_vid_last_dm_orig = orig_dm;

    if (!a7r3_vid_sq_block && (flags & A7R3_VID_FLAG_ENABLED) &&
        os != A7R3_VID_OS_OFF && movie_size != 4u && arg4 <= 2u) {
        uint32_t eff_apsc = pick_oversample_apsc(is_apsc, os);
        if (eff_apsc == 0u)
            new_dm = video_dm_24p_orig_trampoline(0u, r1, r2, 4u, arg4);
        else
            new_dm = video_dm_ntsc_orig_trampoline(1u, r1, r2, 4u, arg4, 0u);
        a7r3_vid_dm_applied++;
    }
    a7r3_vid_last_dm_new = new_dm;
    return new_dm;
}

/* ---- Hook 12: Movie NR Block 1 NR::CalcOnOff (0x63996930) ---- */
__attribute__((naked, noinline))
static void video_nrmov_orig_trampoline(uint8_t *out6, const uint8_t *param)
{
    __asm__ volatile(
        "ldr  r2, [r1, #0x5c]\n"
        "push {r3, r4, r5, r6, r7, lr}\n"
        "ldr  r3, =0x647274f8\n"
        "mov  r4, r0\n"
        "cmp  r2, #7\n"
        "ldr  r12, =0x6399693d\n" /* 0x6399693c | 1: bhi.w 0x63996a7e */
        "bx   r12\n"
        ".ltorg\n"
    );
}

void video_nrmov_entry(uint8_t *out6, const uint8_t *param)
{
    video_nrmov_orig_trampoline(out6, param);
    a7r3_vid_nrmov_hits++;

    if ((a7r3_video_cfg.flags & A7R3_VID_FLAG_NR_MOV) && out6 && param) {
        uint32_t api_idx = *(const volatile uint32_t *)(uintptr_t)(param + 0x5cu);
        if (api_idx <= 7u && (((1u << api_idx) & 0x94u) != 0u)) {
            unsigned int i;
            for (i = 0u; i < 6u; i++)
                out6[i] = 0u;
            a7r3_vid_nrmov_applied++;
        }
    }
}

/* ---- Hook 13: Movie NR Block 2 CAMNRSTL::CalcOnOff (0x6398f754) ---- */
__attribute__((naked, noinline))
static void video_nrstl_orig_trampoline(uint8_t *out8, uint8_t *out4, const uint8_t *param)
{
    __asm__ volatile(
        "push {r4, r5, r6, r7, r8, lr}\n"
        "mov  r6, r1\n"
        "ldr  r1, [r2, #0x44]\n"
        "mov  r4, r2\n"
        "ldr  r3, =0x647274f8\n"
        "mov  r5, r0\n"
        "sub  r2, r1, #1\n"
        "ldr  r12, =0x6398f767\n" /* 0x6398f766 | 1: cmp r2, #6; bhi.w; tbb */
        "bx   r12\n"
        ".ltorg\n"
    );
}

void video_nrstl_entry(uint8_t *out8, uint8_t *out4, const uint8_t *param)
{
    video_nrstl_orig_trampoline(out8, out4, param);
    a7r3_vid_nrstl_hits++;

    if ((a7r3_video_cfg.flags & A7R3_VID_FLAG_NR_STL) && out8 && out4 && param) {
        uint32_t api_idx = *(const volatile uint32_t *)(uintptr_t)(param + 0x44u);
        /* Strictly only Movie ApiIdx == 2; leave Still Photo ApiIdx == 1 untouched. */
        if (api_idx == 2u) {
            unsigned int i;
            for (i = 0u; i < 8u; i++)
                out8[i] = 0u;
            for (i = 0u; i < 4u; i++)
                out4[i] = 0u;
            a7r3_vid_nrstl_applied++;
        }
    }
}

/* ---- Hook 11: STAPLE Feature Binding (Human Face vs Animal) at 0x63b03bd0 ---- */
void a7r3_staple_feat_c(uint32_t fc_top, uint32_t msg)
{
    a7r3_staple_bind_feature_c(fc_top, msg, &a7r3_staple_human_hits, &a7r3_staple_animal_hits);
}

__attribute__((naked, noinline)) void a7r3_staple_feat_entry(void)
{
    __asm__ volatile(
        "push {r0-r3, r12, lr}\n"
        "mov  r0, r5\n"
        "mov  r1, r4\n"
        "bl   a7r3_staple_feat_c\n"
        "pop  {r0-r3, r12, lr}\n"
        "mov  r0, sp\n"
        "ldr  r12, =0x63b03be1\n"   /* StartMonObject_STAPLE next instr: 0x63b03be0 | 1 */
        "bx   r12\n"
        ".ltorg\n"
    );
}
