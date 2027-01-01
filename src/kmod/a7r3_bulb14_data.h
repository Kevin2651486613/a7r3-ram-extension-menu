/* Shared A7R3 v3.10 14-bit BULB v3 patch definition (av-cam.bin +0x345afe). */
#ifndef A7R3_BULB14_DATA_H
#define A7R3_BULB14_DATA_H

#include <stdint.h>

#define A7R3_BULB14_VA        0x6390bafeu /* legacy tail site (0x635c6000 + 0x00345afe) */
#define A7R3_BULB14_LEN       96u

/* Scheme A (pre-checksum/pre-[+0x784] hook in 0x6390b8c4):
 * Remaps 12-bit IDs (0x0b/0x35/0x4e/0x4f) to native paired 14-bit IDs
 * (0x37/0x38/0x50/0x51) BEFORE 0x638d38e0 ([+0x76c]) and 0x63cd60f4 ([+0x784]),
 * preserving stock [+0x7f6]/[+0x6390] guards and never touching [+0x1b8]. */
#define A7R3_BULB14_HOOK_VA   0x6390b932u /* ldr.w r0,[r4,#0x4f4]; bl 638d38e0; ldr.w r5,[r4,#0x4f4] */
#define A7R3_BULB14_HOOK_LEN  12u
#define A7R3_BULB14_RESUME    0x6390b93fu /* 0x6390b93e | 1 (str.w r0,[r4,#0x76c]) */
#define A7R3_BULB14_CHECK_FN  0x638d38e1u /* 0x638d38e0 | 1 */
#define A7R3_BULB14_G_SLOT    0x6472bea4u
#define A7R3_BULB14_G2_SLOT   0x64728c6cu

static const unsigned char A7R3_BULB14_ORIG12[A7R3_BULB14_HOOK_LEN] = {
    0xd4, 0xf8, 0xf4, 0x04, /* ldr.w r0, [r4, #0x4f4] */
    0xc7, 0xf7, 0xd3, 0xff, /* bl    0x638d38e0       */
    0xd4, 0xf8, 0xf4, 0x54, /* ldr.w r5, [r4, #0x4f4] */
};

static inline void a7r3_bulb14_build_patch(unsigned char out[A7R3_BULB14_HOOK_LEN],
                                           uint32_t target_addr)
{
    /* The hook entry is ARM code (modules are built with -marm): bit 0 must stay clear,
     * or bx r12 enters it in Thumb state. */
    uint32_t addr = target_addr;
    uint32_t lo = addr & 0xffffu;
    uint32_t hi = (addr >> 16) & 0xffffu;
    uint32_t imm4 = (lo >> 12) & 0xfu;
    uint32_t i = (lo >> 11) & 1u;
    uint32_t imm3 = (lo >> 8) & 7u;
    uint32_t imm8 = lo & 0xffu;
    uint16_t mw1 = (uint16_t)(0xf240u | (i << 10) | imm4);
    uint16_t mw2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);
    uint16_t mt1, mt2;

    imm4 = (hi >> 12) & 0xfu;
    i = (hi >> 11) & 1u;
    imm3 = (hi >> 8) & 7u;
    imm8 = hi & 0xffu;
    mt1 = (uint16_t)(0xf2c0u | (i << 10) | imm4);
    mt2 = (uint16_t)((imm3 << 12) | (12u << 8) | imm8);

    out[0]  = (unsigned char)mw1; out[1]  = (unsigned char)(mw1 >> 8);
    out[2]  = (unsigned char)mw2; out[3]  = (unsigned char)(mw2 >> 8);
    out[4]  = (unsigned char)mt1; out[5]  = (unsigned char)(mt1 >> 8);
    out[6]  = (unsigned char)mt2; out[7]  = (unsigned char)(mt2 >> 8);
    out[8]  = 0x60u; out[9]  = 0x47u; /* bx r12 */
    out[10] = 0x00u; out[11] = 0xbfu; /* nop    */
}

static inline int a7r3_bulb14_tail_reachable(uint32_t th)
{
    uint32_t mode = *(const volatile uint32_t *)(uintptr_t)(th + 0x200u);
    uint32_t c3c = *(const volatile uint32_t *)(uintptr_t)(th + 0x3cu);
    uint32_t c40;

    if (mode > 0x21u)
        return 0;
    if (c3c != 1u && c3c != 2u)
        return 0;

    /* Group A: {0x00, 0x03, 0x17, 0x1c} */
    if (mode == 0x00u || mode == 0x03u || mode == 0x17u || mode == 0x1cu)
        return 1;

    /* Group B: {1,2,7,8,9,0x13,0x14,0x18,0x1a,0x1b,0x1f,0x20,0x21} */
    if (mode == 0x01u || mode == 0x02u || mode == 0x07u || mode == 0x08u ||
        mode == 0x09u || mode == 0x13u || mode == 0x14u || mode == 0x18u ||
        mode == 0x1au || mode == 0x1bu || mode == 0x1fu || mode == 0x20u ||
        mode == 0x21u) {
        c40 = *(const volatile uint32_t *)(uintptr_t)(th + 0x40u);
        return (c40 == 1u) ? 1 : 0;
    }
    return 0;
}

static inline int a7r3_bulb14_prereq_ok(void)
{
    uint32_t g  = *(const volatile uint32_t *)(uintptr_t)A7R3_BULB14_G_SLOT;
    uint32_t g2 = *(const volatile uint32_t *)(uintptr_t)A7R3_BULB14_G2_SLOT;

    if (g2 && *(const volatile uint32_t *)(uintptr_t)(g2 + 0x34u) == 1u)
        return 1;
    if (g && (*(const volatile uint8_t *)(uintptr_t)(g + 0x78u) & 0x40u) != 0u)
        return 1;
    return 0;
}

static inline void a7r3_bulb14_remap_id(uint32_t th, int enabled)
{
    uint32_t id, nid;

    if (!enabled || !th)
        return;
    id = *(const volatile uint32_t *)(uintptr_t)(th + 0x4f4u);
    switch (id) {
    case 0x0bu: nid = 0x37u; break;
    case 0x35u: nid = 0x38u; break;
    case 0x4eu: nid = 0x50u; break;
    case 0x4fu: nid = 0x51u; break;
    default: return;
    }
    if (*(const volatile uint32_t *)(uintptr_t)(th + 0x637cu) != 0u)
        return;
    if (!a7r3_bulb14_tail_reachable(th))
        return;
    if (!a7r3_bulb14_prereq_ok())
        return;
    *(volatile uint32_t *)(uintptr_t)(th + 0x4f4u) = nid;
}

static inline void a7r3_bulb14_flush_hook_caches(void)
{
    unsigned long addr;
    unsigned long start = A7R3_BULB14_HOOK_VA & ~31ul;
    unsigned long end = (A7R3_BULB14_HOOK_VA + A7R3_BULB14_HOOK_LEN - 1u) & ~31ul;

    for (addr = start; addr <= end; addr += 32ul)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(addr) : "memory");
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

static const unsigned char A7R3_BULB14_ORIG[A7R3_BULB14_LEN] = {
    0x2a, 0xd0, 0x90, 0xf8, 0x78, 0x30, 0x13, 0xf0,
    0x40, 0x0f, 0x29, 0xd0, 0x24, 0xe0, 0x04, 0xf5,
    0xc6, 0x43, 0xd3, 0xf8, 0x90, 0x30, 0x1b, 0xbb,
    0xd4, 0xf8, 0xf4, 0x34, 0x4e, 0x2b, 0x0a, 0xd0,
    0x04, 0xdc, 0x0b, 0x2b, 0x05, 0xd0, 0x35, 0x2b,
    0x1a, 0xd1, 0x06, 0xe0, 0x4f, 0x2b, 0x17, 0xd1,
    0x05, 0xe0, 0x37, 0x23, 0x04, 0xe0, 0x50, 0x23,
    0x02, 0xe0, 0x38, 0x23, 0x00, 0xe0, 0x51, 0x23,
    0xc4, 0xf8, 0xf4, 0x34, 0xd4, 0xf8, 0xf4, 0x04,
    0xc7, 0xf7, 0xcb, 0xfe, 0x01, 0x23, 0xc4, 0xf8,
    0xac, 0x39, 0xc4, 0xf8, 0x6c, 0x07, 0x70, 0xbd,
    0x94, 0xf8, 0xf6, 0x37, 0x00, 0x2b, 0xd6, 0xd0,
};

static const unsigned char A7R3_BULB14_PATCH[A7R3_BULB14_LEN] = {
    0x05, 0xd0, 0x90, 0xf8, 0x78, 0x30, 0x13, 0xf0,
    0x40, 0x0f, 0x29, 0xd0, 0x00, 0xbf, 0x04, 0xf5,
    0xc6, 0x43, 0xd3, 0xf8, 0x90, 0x30, 0xfb, 0xb9,
    0xd4, 0xf8, 0xf4, 0x34, 0x4e, 0x2b, 0x0a, 0xd0,
    0x04, 0xdc, 0x0b, 0x2b, 0x05, 0xd0, 0x35, 0x2b,
    0x1a, 0xd1, 0x06, 0xe0, 0x4f, 0x2b, 0x17, 0xd1,
    0x05, 0xe0, 0x37, 0x23, 0x04, 0xe0, 0x50, 0x23,
    0x02, 0xe0, 0x38, 0x23, 0x00, 0xe0, 0x51, 0x23,
    0xc4, 0xf8, 0xf4, 0x34, 0xd4, 0xf8, 0xf4, 0x04,
    0xc7, 0xf7, 0xcb, 0xfe, 0x01, 0x23, 0xc4, 0xf8,
    0xac, 0x39, 0xc4, 0xf8, 0x6c, 0x07, 0x70, 0xbd,
    0xd4, 0xf8, 0xb8, 0x31, 0x00, 0x2b, 0xdb, 0xd0,
};

static const unsigned char A7R3_BULB14_CLEAN_PATCH[A7R3_BULB14_LEN] = {
    0x2a, 0xd0, 0x90, 0xf8, 0x78, 0x30, 0x13, 0xf0,
    0x40, 0x0f, 0x29, 0xd0, 0x24, 0xe0, 0x04, 0xf5,
    0xc6, 0x43, 0xd3, 0xf8, 0x90, 0x30, 0x00, 0xbf, /* +22: nop (was cbnz r3, bb5e) */
    0xd4, 0xf8, 0xf4, 0x34, 0x4e, 0x2b, 0x0a, 0xd0,
    0x04, 0xdc, 0x0b, 0x2b, 0x05, 0xd0, 0x35, 0x2b,
    0x1a, 0xd1, 0x06, 0xe0, 0x4f, 0x2b, 0x17, 0xd1,
    0x05, 0xe0, 0x37, 0x23, 0x04, 0xe0, 0x50, 0x23,
    0x02, 0xe0, 0x38, 0x23, 0x00, 0xe0, 0x51, 0x23,
    0xc4, 0xf8, 0xf4, 0x34, 0xd4, 0xf8, 0xf4, 0x04,
    0xc7, 0xf7, 0xcb, 0xfe, 0x01, 0x23, 0xc4, 0xf8,
    0xac, 0x39, 0xc4, 0xf8, 0x6c, 0x07, 0x70, 0xbd,
    0x00, 0x23, 0x00, 0xbf, 0x00, 0x2b, 0xd6, 0xd0, /* +88: movs r3,#0; nop (was ldrb.w r3,[r4,#0x7f6]) */
};

static inline int a7r3_bulb14_bytes_eq(const unsigned char *a,
                                       const unsigned char *b,
                                       unsigned int n)
{
    unsigned int i;
    for (i = 0u; i < n; i++)
        if (a[i] != b[i])
            return 0;
    return 1;
}

static inline void a7r3_bulb14_write_halfwords(int enable)
{
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 0u)  = enable ? 0xd005u : 0xd02au;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 12u) = enable ? 0xbf00u : 0xe024u;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 22u) = enable ? 0xb9fbu : 0xbb1bu;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 88u) = enable ? 0xf8d4u : 0xf894u;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 90u) = enable ? 0x31b8u : 0x37f6u;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 94u) = enable ? 0xd0dbu : 0xd0d6u;
}

static inline void a7r3_bulb14_write_clean(int enable)
{
    /* Restore the 3 non-clean legacy halfwords to stock ORIG first. */
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 0u)  = 0xd02au;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 12u) = 0xe024u;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 94u) = 0xd0d6u;
    /* Clean in-place toggle: preserves [G2+0x34]/[G+0x78], [9ac]=1, [76c] sync; never reads [+0x1b8]. */
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 22u) = enable ? 0xbf00u : 0xbb1bu;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 88u) = enable ? 0x2300u : 0xf894u;
    *(volatile uint16_t *)(uintptr_t)(A7R3_BULB14_VA + 90u) = enable ? 0xbf00u : 0x37f6u;
}

static inline void a7r3_bulb14_flush_caches(void)
{
    unsigned long addr;
    unsigned long start = A7R3_BULB14_VA & ~31ul;
    unsigned long end = (A7R3_BULB14_VA + A7R3_BULB14_LEN - 1u) & ~31ul;

    for (addr = start; addr <= end; addr += 32ul)
        __asm__ volatile("mcr p15, 0, %0, c7, c10, 1" :: "r"(addr) : "memory");
    __asm__ volatile(".inst 0xf57ff04f" ::: "memory"); /* dsb */
    __asm__ volatile("mcr p15, 0, %0, c7, c1, 0" :: "r"(0) : "memory"); /* ICIALLUIS */
    __asm__ volatile(".inst 0xf57ff04f\n\t.inst 0xf57ff06f" ::: "memory"); /* dsb; isb */
}

#endif /* A7R3_BULB14_DATA_H */
