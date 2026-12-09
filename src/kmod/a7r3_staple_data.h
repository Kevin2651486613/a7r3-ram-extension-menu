/* Shared A7R3 v3.10 BT -> STAPLE tracking AF pure-RAM patch definitions (av-cam.bin base 0x635c6000). */
#ifndef A7R3_STAPLE_DATA_H
#define A7R3_STAPLE_DATA_H

#include <stdint.h>

#define A7R3_STAPLE_FEAT_VA            0x63b03bd0u /* StartMonObject_STAPLE feature hook (16B) */
#define A7R3_STAPLE_FEAT_LEN           16u
#define A7R3_STAPLE_FEAT_RET_VA        0x63b03be1u /* Thumb: 0x63b03be0 | 1 (bl #-21452) */

#define A7R3_STAPLE_FACE_FEAT_GUARD_VA 0x643aee28u
#define A7R3_STAPLE_FACE_FEAT_OBJ_VA   0x643aee50u
#define A7R3_STAPLE_FACE_FEAT_CTOR_VA  0x63b036a5u /* Thumb: FeatureMonObjForFace ctor */
#define A7R3_STAPLE_ANIM_FEAT_OBJ_VA   0x643aee5cu
#define A7R3_STAPLE_SITE_COUNT         13u

typedef struct {
    uint32_t addr;
    uint8_t  len;
    uint8_t  orig[8];
    uint8_t  patch[8];
} A7r3StapleSite;

static const unsigned char A7R3_STAPLE_FEAT_ORIG[A7R3_STAPLE_FEAT_LEN] = {
    0x27, 0x4b, 0x68, 0x46, 0xb5, 0xf8, 0xee, 0x20,
    0x7b, 0x44, 0xc4, 0xf8, 0x44, 0x31, 0x9a, 0x80
};

static const A7r3StapleSite A7R3_STAPLE_SITES[A7R3_STAPLE_SITE_COUNT] = {
    /* 1. StartMonObject_BT dispatch bl 0x63b036c4 -> bl 0x63b03960 (StartMonObject_STAPLE) */
    { 0x63b04904u, 4u, { 0xfe, 0xf7, 0xde, 0xfe }, { 0xff, 0xf7, 0x2c, 0xf8 } },
    /* 2. ExecApiStartTrackInit_BT (0x63b0710c) prologue: push {r4-r7,lr} (f0 b5) -> b 0x63b0702c (8e e7) in .text (immune to liro resume .data re-init) */
    { 0x63b0710cu, 2u, { 0xf0, 0xb5 }, { 0x8e, 0xe7 } },
    /* 3. CancelTracking: ev=7,[r4,#234] -> ev=10,[r4,#236] */
    { 0x63b0685eu, 8u, { 0x07, 0x33, 0x43, 0x70, 0xb4, 0xf8, 0xea, 0x40 },
                       { 0x0a, 0x33, 0x43, 0x70, 0xb4, 0xf8, 0xec, 0x40 } },
    /* 4. ExecApiTouch: ldrh.w r2, [r5, #234] -> #236 */
    { 0x63b07334u, 4u, { 0xb5, 0xf8, 0xea, 0x20 }, { 0xb5, 0xf8, 0xec, 0x20 } },
    /* 5. FeatureTouch sub1: movs r2, #4 -> #6 (SetInitMeta) */
    { 0x63b0ce18u, 2u, { 0x04, 0x22 }, { 0x06, 0x22 } },
    /* 6. FeatureTouch sub2: adds r3, #5 -> #7 (SetInitResult) */
    { 0x63b0ce7au, 2u, { 0x05, 0x33 }, { 0x07, 0x33 } },
    /* 7. StartMonFace: ldrh.w r2, [r5, #234] -> #236 */
    { 0x63b0451au, 4u, { 0xb5, 0xf8, 0xea, 0x20 }, { 0xb5, 0xf8, 0xec, 0x20 } },
    /* 8. FeatureMonFace sub1: movs r3, #6 -> #8 (SetFaceResult) */
    { 0x63b0c70eu, 2u, { 0x06, 0x23 }, { 0x08, 0x23 } },
    /* 9. ExecApiReInit: ldrh.w r2, [r5, #234] -> #236 */
    { 0x63b076b6u, 4u, { 0xb5, 0xf8, 0xea, 0x20 }, { 0xb5, 0xf8, 0xec, 0x20 } },
    /* 10. FeatureReInit s2: adds r3, #4 -> #6 (SetInitMeta) */
    { 0x63b0d734u, 2u, { 0x04, 0x33 }, { 0x06, 0x33 } },
    /* 11. AlgStaple param1: movne r2, #0 -> #1 (use opened StapleWork/slot 0x3b in Movie LV, fixes err=11) */
    { 0x63d91a62u, 2u, { 0x00, 0x22 }, { 0x01, 0x22 } },
    /* 12. AlgStaple param2: movs r2, #0 -> #1 (use opened StapleWork/slot 0x3b in Movie LV) */
    { 0x63d91bd0u, 2u, { 0x00, 0x22 }, { 0x01, 0x22 } },
    /* 13. AlgStaple Track param3: movs r2, #0 -> #1 (use opened StapleWork/slot 0x3b in Movie LV) */
    { 0x63d9250au, 2u, { 0x00, 0x22 }, { 0x01, 0x22 } },
};

static inline int a7r3_staple_bytes_eq(const unsigned char *a,
                                       const unsigned char *b,
                                       unsigned int n)
{
    unsigned int i;
    for (i = 0u; i < n; i++) {
        if (a[i] != b[i])
            return 0;
    }
    return 1;
}

static inline void a7r3_staple_write_bytes(uint32_t addr, const unsigned char *src, unsigned int n)
{
    volatile unsigned char *dst = (volatile unsigned char *)(uintptr_t)addr;
    unsigned int i;
    for (i = 0u; i < n; i++)
        dst[i] = src[i];
}

static inline void a7r3_staple_build_feat_patch(unsigned char out[A7R3_STAPLE_FEAT_LEN],
                                                uint32_t target)
{
    uint16_t lo = (uint16_t)target;
    uint16_t hi = (uint16_t)(target >> 16);
    unsigned imm4, i, imm3, imm8;
    uint16_t mw1, mw2, mt1, mt2;

    imm4 = (lo >> 12) & 0xfu; i = (lo >> 11) & 1u; imm3 = (lo >> 8) & 7u; imm8 = lo & 0xffu;
    mw1 = (uint16_t)(0xf240u | (i << 10) | imm4);
    mw2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);
    imm4 = (hi >> 12) & 0xfu; i = (hi >> 11) & 1u; imm3 = (hi >> 8) & 7u; imm8 = hi & 0xffu;
    mt1 = (uint16_t)(0xf2c0u | (i << 10) | imm4);
    mt2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);

    out[0]  = (unsigned char)mw1; out[1]  = (unsigned char)(mw1 >> 8);
    out[2]  = (unsigned char)mw2; out[3]  = (unsigned char)(mw2 >> 8);
    out[4]  = (unsigned char)mt1; out[5]  = (unsigned char)(mt1 >> 8);
    out[6]  = (unsigned char)mt2; out[7]  = (unsigned char)(mt2 >> 8);
    out[8]  = 0x60u; out[9]  = 0x47u; /* bx r12 */
    out[10] = 0x00u; out[11] = 0xbfu; /* nop */
    out[12] = 0x00u; out[13] = 0xbfu; /* nop */
    out[14] = 0x00u; out[15] = 0xbfu; /* nop */
}

static inline void a7r3_staple_flush_caches(void)
{
    unsigned int i;
    unsigned long a0, a1;

    for (i = 0u; i < A7R3_STAPLE_SITE_COUNT; i++) {
        a0 = (unsigned long)A7R3_STAPLE_SITES[i].addr & ~31ul;
        a1 = (unsigned long)(A7R3_STAPLE_SITES[i].addr + A7R3_STAPLE_SITES[i].len - 1u) & ~31ul;
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a0) : "memory");
        if (a1 != a0)
            __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a1) : "memory");
    }
    a0 = (unsigned long)A7R3_STAPLE_FEAT_VA & ~31ul;
    a1 = (unsigned long)(A7R3_STAPLE_FEAT_VA + A7R3_STAPLE_FEAT_LEN - 1u) & ~31ul;
    __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a0) : "memory");
    if (a1 != a0)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(a1) : "memory");

    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

static inline int a7r3_staple_probe_live(const unsigned char feat_patch[A7R3_STAPLE_FEAT_LEN])
{
    unsigned int i;
    int all_orig = 1;
    int all_patch = 1;

    for (i = 0u; i < A7R3_STAPLE_SITE_COUNT; i++) {
        const unsigned char *live = (const unsigned char *)(uintptr_t)A7R3_STAPLE_SITES[i].addr;
        if (!a7r3_staple_bytes_eq(live, A7R3_STAPLE_SITES[i].orig, A7R3_STAPLE_SITES[i].len))
            all_orig = 0;
        if (!a7r3_staple_bytes_eq(live, A7R3_STAPLE_SITES[i].patch, A7R3_STAPLE_SITES[i].len))
            all_patch = 0;
    }
    {
        const unsigned char *feat_live = (const unsigned char *)(uintptr_t)A7R3_STAPLE_FEAT_VA;
        if (!a7r3_staple_bytes_eq(feat_live, A7R3_STAPLE_FEAT_ORIG, A7R3_STAPLE_FEAT_LEN))
            all_orig = 0;
        if (!a7r3_staple_bytes_eq(feat_live, feat_patch, A7R3_STAPLE_FEAT_LEN))
            all_patch = 0;
    }

    if (all_orig)
        return 0;
    if (all_patch)
        return 1;
    return -22;
}

static inline void a7r3_staple_write_all_raw(const unsigned char feat_patch[A7R3_STAPLE_FEAT_LEN],
                                             int enable)
{
    unsigned int i;
    for (i = 0u; i < A7R3_STAPLE_SITE_COUNT; i++) {
        const unsigned char *src = enable ? A7R3_STAPLE_SITES[i].patch : A7R3_STAPLE_SITES[i].orig;
        a7r3_staple_write_bytes(A7R3_STAPLE_SITES[i].addr, src, A7R3_STAPLE_SITES[i].len);
    }
    a7r3_staple_write_bytes(A7R3_STAPLE_FEAT_VA,
                            enable ? feat_patch : A7R3_STAPLE_FEAT_ORIG,
                            A7R3_STAPLE_FEAT_LEN);
}

static inline int a7r3_staple_apply_all(const unsigned char feat_patch[A7R3_STAPLE_FEAT_LEN],
                                        int enable)
{
    int cur = a7r3_staple_probe_live(feat_patch);
    int want = enable ? 1 : 0;

    if (cur < 0)
        return cur;
    if (cur == want)
        return 0;

    a7r3_staple_write_all_raw(feat_patch, want);
    a7r3_staple_flush_caches();
    if (a7r3_staple_probe_live(feat_patch) != want) {
        a7r3_staple_write_all_raw(feat_patch, cur);
        a7r3_staple_flush_caches();
        return -5;
    }
    return 0;
}

static inline void a7r3_staple_bind_feature_c(uint32_t fc_top,
                                              uint32_t msg,
                                              volatile uint32_t *human_hits,
                                              volatile uint32_t *animal_hits)
{
    uint8_t is_animal = *(const volatile uint8_t *)(uintptr_t)(fc_top + 258u);
    if (is_animal == 0u) {
        uint32_t guard = *(const volatile uint32_t *)(uintptr_t)A7R3_STAPLE_FACE_FEAT_GUARD_VA;
        if ((guard & 1u) == 0u) {
            ((void (*)(uint32_t))(uintptr_t)A7R3_STAPLE_FACE_FEAT_CTOR_VA)(A7R3_STAPLE_FACE_FEAT_OBJ_VA);
            *(volatile uint32_t *)(uintptr_t)A7R3_STAPLE_FACE_FEAT_GUARD_VA = 1u;
        }
        *(volatile uint16_t *)(uintptr_t)(A7R3_STAPLE_FACE_FEAT_OBJ_VA + 4u) =
            *(const volatile uint16_t *)(uintptr_t)(fc_top + 232u);
        *(volatile uint32_t *)(uintptr_t)(A7R3_STAPLE_FACE_FEAT_OBJ_VA + 8u) =
            *(const volatile uint32_t *)(uintptr_t)(fc_top + 628u);
        *(volatile uint32_t *)(uintptr_t)(msg + 324u) = A7R3_STAPLE_FACE_FEAT_OBJ_VA;
        (*human_hits)++;
    } else {
        *(volatile uint16_t *)(uintptr_t)(A7R3_STAPLE_ANIM_FEAT_OBJ_VA + 4u) =
            *(const volatile uint16_t *)(uintptr_t)(fc_top + 238u);
        *(volatile uint32_t *)(uintptr_t)(msg + 324u) = A7R3_STAPLE_ANIM_FEAT_OBJ_VA;
        (*animal_hits)++;
    }
}

#endif /* A7R3_STAPLE_DATA_H */
