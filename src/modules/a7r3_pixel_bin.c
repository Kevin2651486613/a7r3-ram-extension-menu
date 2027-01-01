#include "a7r3_pixel_bin.h"
#include "a7r3_sys.h"

/* Verified on ILCE-7RM3 v3.10 libObj.so (matches " MakeRawInfoArea :" xref @ 0x102686f). */
#define PBIN_LIBOBJ_OFF       0x00ca752cu
#define PBIN_SYS_MPROTECT     125L
#define PBIN_SYS_CACHEFLUSH   0x000f0002L
#define PBIN_PROT_RWX         7L

#define PBIN_BLACK_LEVEL      512
#define PBIN_MAX_IN_W         8000u
#define PBIN_MAX_IN_H         5360u
#define PBIN_MAX_OUT_W        4000u

struct pbin_phys_ext {
    uint32_t phys_addr;
    uint32_t size;
};

typedef int (*pbin_orig_fn_t)(uint8_t *raw_info_area, void *src, void *out);

static int g_installed = 0;
static int g_ready = 0;
static int g_enabled = 0;
static int g_hooked = 0;
static uintptr_t g_hook_addr = 0u;
static uint8_t g_orig_bytes[12];
static uint32_t g_tramp_words[5]; /* 12-byte prologue + ldr pc, [pc, #0] + ret_addr */

static uint32_t g_frames_binned = 0u;
static uint32_t g_last_in_wh = 0u;
static uint32_t g_last_out_wh = 0u;
static uint32_t g_last_out_bytes = 0u;
static uint32_t g_last_ext_cnt = 0u;
static uint32_t g_add_valid = 0u;

static uint16_t g_curve_lut[2048];
static uint16_t g_row_ring[8][PBIN_MAX_IN_W];
static uint16_t g_out_row[PBIN_MAX_OUT_W];
static uint8_t  g_in_raw_row[PBIN_MAX_IN_W * 2u];
static uint8_t  g_out_raw_row[PBIN_MAX_OUT_W * 2u];
static uint8_t  g_add_buf[1024];

static const uint8_t k_prologue[12] = {
    0x2du, 0xe9u, 0xf0u, 0x4fu, /* push.w {r4-r11, lr} */
    0x85u, 0xb0u,               /* sub sp, #0x14 */
    0x02u, 0xafu,               /* add r7, sp, #8 */
    0x04u, 0x46u,               /* mov r4, r0 */
    0x0eu, 0x46u                /* mov r6, r1 */
};

static void pbin_cacheflush(uintptr_t start, uintptr_t end)
{
    register long r0 __asm__("r0") = (long)start;
    register long r1 __asm__("r1") = (long)end;
    register long r2 __asm__("r2") = 0L;
    register long r7 __asm__("r7") = PBIN_SYS_CACHEFLUSH;
    __asm__ volatile("svc #0" : "+r"(r0) : "r"(r1), "r"(r2), "r"(r7) : "memory");
}

static int pbin_mprotect_page(uintptr_t addr, long len, long prot)
{
    uintptr_t pg = addr & ~0xfffu;
    uintptr_t end = (addr + (uintptr_t)len + 0xfffu) & ~0xfffu;
    return (int)a7r3_sys3(PBIN_SYS_MPROTECT, (long)pg, (long)(end - pg), prot);
}

static uint16_t rd_u16_le(const uint8_t *p)
{
    return (uint16_t)((uint32_t)p[0] | ((uint32_t)p[1] << 8));
}

static uint32_t rd_u32_le(const uint8_t *p)
{
    return (uint32_t)p[0] | ((uint32_t)p[1] << 8) |
           ((uint32_t)p[2] << 16) | ((uint32_t)p[3] << 24);
}

static void wr_u16_le(uint8_t *p, uint16_t v)
{
    volatile uint8_t *vp = p;
    vp[0] = (uint8_t)(v & 0xffu);
    vp[1] = (uint8_t)(v >> 8);
}

static void wr_u32_le(uint8_t *p, uint32_t v)
{
    volatile uint8_t *vp = p;
    vp[0] = (uint8_t)(v & 0xffu);
    vp[1] = (uint8_t)((v >> 8) & 0xffu);
    vp[2] = (uint8_t)((v >> 16) & 0xffu);
    vp[3] = (uint8_t)(v >> 24);
}

static void copy_mem_words(uint8_t *dst, const uint8_t *src, uint32_t n)
{
    uint32_t i = 0u;
    if ((((uintptr_t)dst | (uintptr_t)src) & 3u) == 0u) {
        for (; i + 4u <= n; i += 4u)
            *(volatile uint32_t *)(dst + i) = *(const volatile uint32_t *)(src + i);
    }
    for (; i < n; i++)
        dst[i] = src[i];
}

static void build_arw2_lut(uint16_t *lut, const uint8_t *src_data)
{
    uint32_t knots[6];
    uint32_t cur = 0u, idx = 0u;
    knots[0] = 0u;
    knots[1] = (uint32_t)(rd_u16_le(src_data + 0x40u) >> 2) & 0xfffu;
    knots[2] = (uint32_t)(rd_u16_le(src_data + 0x44u) >> 2) & 0xfffu;
    knots[3] = (uint32_t)(rd_u16_le(src_data + 0x48u) >> 2) & 0xfffu;
    knots[4] = (uint32_t)(rd_u16_le(src_data + 0x4cu) >> 2) & 0xfffu;
    knots[5] = 4095u;
    if (!(knots[1] > 0u && knots[1] < knots[2] && knots[2] < knots[3] &&
          knots[3] < knots[4] && knots[4] < 4095u)) {
        knots[1] = 520u;
        knots[2] = 1104u;
        knots[3] = 2040u;
        knots[4] = 3064u;
    }
    lut[0] = 0u;
    for (uint32_t seg = 0u; seg < 5u; seg++) {
        uint32_t step = 1u << seg;
        uint32_t end = knots[seg + 1u];
        while (idx < end && idx < 4095u) {
            idx++;
            cur += step;
            if (cur > 16383u) cur = 16383u;
            if ((idx & 1u) == 0u) lut[idx >> 1] = (uint16_t)cur;
        }
    }
    while ((idx >> 1) < 2047u) {
        idx += 2u;
        lut[idx >> 1] = (uint16_t)cur;
    }
}

static uint16_t arw2_lin_to_11b(const uint16_t *lut, uint16_t v14)
{
    uint32_t lo = 0u, hi = 2047u;
    while (lo < hi) {
        uint32_t mid = (lo + hi + 1u) >> 1;
        if (lut[mid] <= v14) lo = mid;
        else hi = mid - 1u;
    }
    if (lo < 2047u) {
        uint32_t d0 = (uint32_t)v14 - (uint32_t)lut[lo];
        uint32_t d1 = (uint32_t)lut[lo + 1u] - (uint32_t)v14;
        if (d1 < d0) lo++;
    }
    return (uint16_t)lo;
}

static void decode_arw2_block(const uint8_t *dp, const uint16_t *lut, uint16_t *dst_stride2)
{
    uint32_t val = rd_u32_le(dp);
    uint32_t max_v = val & 0x7ffu;
    uint32_t min_v = (val >> 11) & 0x7ffu;
    uint32_t imax  = (val >> 22) & 0x0fu;
    uint32_t imin  = (val >> 26) & 0x0fu;
    uint32_t sh = 0u, bit = 30u;
    while (sh < 4u && (0x80u << sh) <= (max_v - min_v)) sh++;

    for (uint32_t i = 0u; i < 16u; i++) {
        uint32_t p11;
        if (i == imax) {
            p11 = max_v;
        } else if (i == imin) {
            p11 = min_v;
        } else {
            uint32_t bpos = bit >> 3;
            uint32_t raw2 = (bpos < 15u) ? rd_u16_le(dp + bpos) : (uint32_t)dp[15];
            uint32_t delta = (raw2 >> (bit & 7u)) & 0x7fu;
            p11 = (delta << sh) + min_v;
            if (p11 > 0x7ffu) p11 = 0x7ffu;
            bit += 7u;
        }
        dst_stride2[i << 1] = lut[p11];
    }
}

static void encode_arw2_block(const uint16_t *src_stride2, const uint16_t *lut, uint8_t *dp)
{
    uint16_t p11[16];
    uint32_t max_v = 0u, min_v = 0x7ffu, imax = 0u, imin = 0u;
    uint32_t sh = 0u, bit = 30u, half_step, hdr;
    for (uint32_t i = 0u; i < 16u; i++) {
        uint16_t c = arw2_lin_to_11b(lut, src_stride2[i << 1]);
        p11[i] = c;
        if (i == 0u || c > max_v) { max_v = c; imax = i; }
        if (i == 0u || c < min_v) { min_v = c; imin = i; }
    }
    if (imax == imin) imin = (imax == 0u) ? 1u : 0u;
    while (sh < 4u && (0x80u << sh) <= (max_v - min_v)) sh++;

    for (uint32_t k = 0u; k < 16u; k++) dp[k] = 0u;
    hdr = (max_v & 0x7ffu) | ((min_v & 0x7ffu) << 11) |
          ((imax & 0x0fu) << 22) | ((imin & 0x0fu) << 26);
    wr_u32_le(dp, hdr);

    half_step = sh ? (1u << (sh - 1u)) : 0u;
    for (uint32_t i = 0u; i < 16u; i++) {
        uint32_t diff, delta, byte_pos, bit_off;
        if (i == imax || i == imin) continue;
        diff = (uint32_t)p11[i] - min_v;
        delta = (diff + half_step) >> sh;
        if (delta > 0x7fu) delta = 0x7fu;
        byte_pos = bit >> 3;
        bit_off  = bit & 7u;
        if (byte_pos < 15u) {
            uint32_t cur = rd_u16_le(dp + byte_pos) | (delta << bit_off);
            wr_u16_le(dp + byte_pos, (uint16_t)cur);
        } else {
            dp[15] = (uint8_t)(dp[15] | (delta << bit_off));
        }
        bit += 7u;
    }
}

static void decode_input_row(const uint8_t *raw_base, uint32_t in_row_bytes, uint32_t in_w,
                             uint16_t in_comp, const uint16_t *lut, uint32_t y, uint16_t *dst)
{
    const uint8_t *rp = g_in_raw_row;
    copy_mem_words(g_in_raw_row, raw_base + y * in_row_bytes, in_row_bytes);
    if (in_comp == 32767u) {
        uint32_t col = 0u;
        const uint8_t *dp = rp;
        for (; col + 31u < in_w; col += 32u, dp += 32u) {
            decode_arw2_block(dp,       lut, dst + col);
            decode_arw2_block(dp + 16u, lut, dst + col + 1u);
        }
        if (col < in_w && (uint32_t)(dp - rp) + 32u <= in_row_bytes) {
            uint16_t tmp[32];
            decode_arw2_block(dp,       lut, tmp);
            decode_arw2_block(dp + 16u, lut, tmp + 1u);
            for (uint32_t k = 0u; col + k < in_w; k++) dst[col + k] = tmp[k];
        } else {
            for (; col < in_w; col++) dst[col] = (col >= 2u) ? dst[col - 2u] : PBIN_BLACK_LEVEL;
        }
    } else {
        for (uint32_t x = 0u; x < in_w; x++)
            dst[x] = rd_u16_le(rp + (x << 1));
    }
}

static inline uint32_t above_black(uint16_t px)
{
    return px > (uint16_t)PBIN_BLACK_LEVEL ? (uint32_t)(px - (uint16_t)PBIN_BLACK_LEVEL) : 0u;
}

static inline uint32_t clamp_idx(int32_t idx, uint32_t limit_minus_2, uint32_t parity)
{
    if (idx < 0) return parity;
    if ((uint32_t)idx > limit_minus_2 + parity) return limit_minus_2 + parity;
    return (uint32_t)idx;
}

/* +0 EV average (preserves stock ISO/exposure) clamped to 14-bit max (16383). */
static inline uint16_t finish_avg14(uint32_t sum, uint32_t avg_sh)
{
    uint32_t add = avg_sh ? (1u << (avg_sh - 1u)) : 0u;
    uint32_t out = (uint32_t)PBIN_BLACK_LEVEL + ((sum + add) >> avg_sh);
    if (out > 16383u) out = 16383u;
    return (uint16_t)out;
}

static inline uint32_t horiz_phase_tap(const uint16_t *row, int32_t x0, uint32_t ox_odd, uint32_t w_m2)
{
    if (!ox_odd) {
        uint32_t xm2 = clamp_idx(x0 - 2, w_m2, 0u);
        uint32_t x00 = clamp_idx(x0,     w_m2, 0u);
        uint32_t xp2 = clamp_idx(x0 + 2, w_m2, 0u);
        return above_black(row[xm2]) + (above_black(row[x00]) << 1) + above_black(row[xp2]);
    } else {
        uint32_t xm1 = clamp_idx(x0 - 1, w_m2, 1u);
        uint32_t xp1 = clamp_idx(x0 + 1, w_m2, 1u);
        uint32_t xp3 = clamp_idx(x0 + 3, w_m2, 1u);
        uint32_t xp5 = clamp_idx(x0 + 5, w_m2, 1u);
        uint32_t mid = above_black(row[xp1]) + above_black(row[xp3]);
        return above_black(row[xm1]) + mid + (mid << 1) + above_black(row[xp5]);
    }
}

static void update_additional_ifd(uint8_t *raw_info_area, uint16_t out_w, uint16_t out_h,
                                  uint16_t crop_x, uint16_t crop_y, uint16_t crop_w, uint16_t crop_h,
                                  uint16_t white_level)
{
    uint32_t add_va = rd_u32_le(raw_info_area + 0x120u);
    uint32_t add_sz = rd_u32_le(raw_info_area + 0x124u);
    uint8_t *base, *ifd;
    uint32_t ifd_off, cnt, room;
    if (!add_va || add_sz < 16u) return;
    base = (uint8_t *)(uintptr_t)add_va;
    if (rd_u32_le(base) != 1u) return;
    ifd_off = rd_u32_le(base + 8u);
    if (ifd_off + 4u > add_sz) return;
    cnt = rd_u32_le(base + ifd_off);
    if (cnt > 64u || ifd_off + 4u + cnt * 12u > add_sz) return;
    ifd = base + ifd_off;
    room = add_sz - ifd_off;
    for (uint32_t i = 0u; i < cnt; i++) {
        uint8_t *ent = ifd + 4u + i * 12u;
        uint16_t tag  = rd_u16_le(ent + 0u);
        uint16_t type = rd_u16_le(ent + 2u);
        uint32_t ecnt = rd_u32_le(ent + 4u);
        uint32_t val  = rd_u32_le(ent + 8u);
        if (tag == 0xC61Fu && ecnt == 2u) {
            if (type == 3u) { wr_u16_le(ent + 8u, crop_x); wr_u16_le(ent + 10u, crop_y); }
            else if (type == 4u && val <= room && room - val >= 8u) {
                wr_u32_le(ifd + val, crop_x); wr_u32_le(ifd + val + 4u, crop_y);
            }
        } else if (tag == 0xC620u && ecnt == 2u) {
            if (type == 3u) { wr_u16_le(ent + 8u, crop_w); wr_u16_le(ent + 10u, crop_h); }
            else if (type == 4u && val <= room && room - val >= 8u) {
                wr_u32_le(ifd + val, crop_w); wr_u32_le(ifd + val + 4u, crop_h);
            }
        } else if (tag == 0xC68Du && ecnt == 4u && val <= room) {
            if (type == 3u && room - val >= 8u) {
                wr_u16_le(ifd + val, 0u); wr_u16_le(ifd + val + 2u, 0u);
                wr_u16_le(ifd + val + 4u, out_h); wr_u16_le(ifd + val + 6u, out_w);
            } else if (type == 4u && room - val >= 16u) {
                wr_u32_le(ifd + val, 0u); wr_u32_le(ifd + val + 4u, 0u);
                wr_u32_le(ifd + val + 8u, out_h); wr_u32_le(ifd + val + 12u, out_w);
            }
        } else if (tag == 0xC61Du && ecnt == 1u) {
            if (type == 3u) wr_u16_le(ent + 8u, white_level);
            else if (type == 4u) wr_u32_le(ent + 8u, white_level);
        }
    }
}

static void pbin_process(uint8_t *raw_info_area)
{
    uint32_t src_va, src_sz, raw_va, raw_sz, ext_va, ext_cnt;
    uint8_t *src_data, *raw_buf = NULL;
    uint16_t in_w, in_h, in_bps, in_comp, out_w, out_h, crop_x, crop_y, crop_w, crop_h;
    uint32_t in_row_bytes, out_row_bytes, new_raw_bytes, x_off = 0u, y_off = 0u;
    int is_craw, mapped_fd = -1;
    void *mapped_base = NULL;
    uint32_t mapped_len = 0u;
    uint32_t w_m2, h_m2, decoded_next_y = 0u, qh, qw;

    if (!raw_info_area || !g_enabled) return;

    src_va  = rd_u32_le(raw_info_area + 0x0d0u);
    src_sz  = rd_u32_le(raw_info_area + 0x0d4u);
    raw_va  = rd_u32_le(raw_info_area + 0x110u);
    raw_sz  = rd_u32_le(raw_info_area + 0x114u);
    ext_va  = rd_u32_le(raw_info_area + 0x118u);
    ext_cnt = rd_u32_le(raw_info_area + 0x11cu);
    if (!src_va || src_sz < 0x64u || !raw_sz) return;

    src_data = (uint8_t *)(uintptr_t)src_va;
    in_w    = rd_u16_le(src_data + 0x00u);
    in_h    = rd_u16_le(src_data + 0x04u);
    in_bps  = rd_u16_le(src_data + 0x08u);
    in_comp = rd_u16_le(src_data + 0x0cu);

    a7r3_log_hex("SDK_PBIN_IN_WH=", ((uint32_t)in_w << 16) | in_h);
    a7r3_log_hex("SDK_PBIN_BPSC=", ((uint32_t)in_bps << 16) | in_comp);
    a7r3_log_hex("SDK_PBIN_EXTCNT=", ext_cnt);

    /* Call 2 re-apply if already binned. */
    if (g_frames_binned && (((uint32_t)in_w << 16) | in_h) == g_last_out_wh) {
        if (g_last_out_bytes) wr_u32_le(raw_info_area + 0x114u, g_last_out_bytes);
        if (g_last_ext_cnt) wr_u32_le(raw_info_area + 0x11cu, g_last_ext_cnt);
        if (g_add_valid) wr_u32_le(raw_info_area + 0x120u, (uint32_t)(uintptr_t)g_add_buf);
        return;
    }

    if (in_w < 64u || in_w > PBIN_MAX_IN_W || (in_w & 3u) != 0u ||
        in_h < 16u || in_h > PBIN_MAX_IN_H || (in_h & 3u) != 0u ||
        (in_comp != 32767u && in_comp != 1u) ||
        (in_bps != 12u && in_bps != 14u && in_bps != 16u)) {
        a7r3_log_str("SDK_PBIN=SKIP_GEOM\n");
        return;
    }

    is_craw = (in_comp == 32767u);
    if (is_craw) {
        uint32_t aligned32 = ((uint32_t)in_w + 31u) & ~31u;
        in_row_bytes = ((uint32_t)in_w * (uint32_t)in_h == raw_sz) ? (uint32_t)in_w : aligned32;
    } else {
        in_row_bytes = (uint32_t)in_w << 1;
    }
    if (in_row_bytes * (uint32_t)in_h > raw_sz) {
        a7r3_log_str("SDK_PBIN=SKIP_ROWBYTES\n");
        return;
    }

    out_w = (uint16_t)(in_w >> 1);
    out_h = (uint16_t)(in_h >> 1);
    crop_x = 0u; crop_y = 0u; crop_w = out_w; crop_h = out_h;
    if (is_craw && (out_w & 31u) != 0u) {
        uint16_t trim_w = (uint16_t)(out_w & ~31u);
        x_off = (uint32_t)(out_w - trim_w) & ~1u;
        out_w = trim_w;
        crop_w = out_w;
    }

    out_row_bytes = is_craw ? (uint32_t)out_w : ((uint32_t)out_w << 1);
    new_raw_bytes = out_row_bytes * (uint32_t)out_h;
    if (new_raw_bytes > raw_sz) return;

    raw_buf = (uint8_t *)(uintptr_t)raw_va;
    if (!raw_buf && ext_va && ext_cnt == 1u) {
        struct pbin_phys_ext *ext = (struct pbin_phys_ext *)(uintptr_t)ext_va;
        if (ext[0].phys_addr && ext[0].size >= raw_sz) {
            mapped_fd = a7r3_open("/dev/mem", A7R3_O_RDWR, 0);
            if (mapped_fd >= 0) {
                uint32_t pg_off = ext[0].phys_addr & 0xfffu;
                mapped_len = (raw_sz + pg_off + 0xfffu) & ~0xfffu;
                mapped_base = a7r3_mmap2(NULL, mapped_len,
                                         A7R3_PROT_READ | A7R3_PROT_WRITE,
                                         A7R3_MAP_SHARED, mapped_fd,
                                         ext[0].phys_addr >> 12);
                if (mapped_base && (uintptr_t)mapped_base < (uintptr_t)-4096L) {
                    raw_buf = (uint8_t *)mapped_base + pg_off;
                } else {
                    mapped_base = NULL;
                    a7r3_close(mapped_fd);
                    mapped_fd = -1;
                }
            }
        }
    }
    if (!raw_buf) {
        a7r3_log_str("SDK_PBIN=SKIP_NO_RAWBUF\n");
        return;
    }

    if (is_craw) build_arw2_lut(g_curve_lut, src_data);

    w_m2 = (uint32_t)in_w - 2u;
    h_m2 = (uint32_t)in_h - 2u;
    qh = (uint32_t)(out_h >> 1);
    qw = (uint32_t)(out_w >> 1);

    for (uint32_t qy = 0u; qy < qh; qy++) {
        int32_t y0 = (int32_t)(y_off + (qy << 2));
        uint32_t max_need_y = clamp_idx(y0 + 5, h_m2, 1u);
        while (decoded_next_y <= max_need_y && decoded_next_y < (uint32_t)in_h) {
            decode_input_row(raw_buf, in_row_bytes, in_w, in_comp, g_curve_lut,
                             decoded_next_y, g_row_ring[decoded_next_y & 7u]);
            decoded_next_y++;
        }
        for (uint32_t dy = 0u; dy < 2u; dy++) {
            uint32_t oy = (qy << 1) + dy;
            uint8_t *wp = g_out_raw_row;
            if (dy == 0u) {
                const uint16_t *ym2 = g_row_ring[clamp_idx(y0 - 2, h_m2, 0u) & 7u];
                const uint16_t *y00 = g_row_ring[clamp_idx(y0,     h_m2, 0u) & 7u];
                const uint16_t *yp2 = g_row_ring[clamp_idx(y0 + 2, h_m2, 0u) & 7u];
                for (uint32_t qx = 0u; qx < qw; qx++) {
                    int32_t x0 = (int32_t)(x_off + (qx << 2));
                    uint32_t s_r = horiz_phase_tap(ym2, x0, 0u, w_m2) +
                                   (horiz_phase_tap(y00, x0, 0u, w_m2) << 1) +
                                   horiz_phase_tap(yp2, x0, 0u, w_m2);
                    uint32_t s_gr = horiz_phase_tap(ym2, x0, 1u, w_m2) +
                                    (horiz_phase_tap(y00, x0, 1u, w_m2) << 1) +
                                    horiz_phase_tap(yp2, x0, 1u, w_m2);
                    g_out_row[(qx << 1) + 0u] = finish_avg14(s_r,  4u);
                    g_out_row[(qx << 1) + 1u] = finish_avg14(s_gr, 5u);
                }
            } else {
                const uint16_t *ym1 = g_row_ring[clamp_idx(y0 - 1, h_m2, 1u) & 7u];
                const uint16_t *yp1 = g_row_ring[clamp_idx(y0 + 1, h_m2, 1u) & 7u];
                const uint16_t *yp3 = g_row_ring[clamp_idx(y0 + 3, h_m2, 1u) & 7u];
                const uint16_t *yp5 = g_row_ring[clamp_idx(y0 + 5, h_m2, 1u) & 7u];
                for (uint32_t qx = 0u; qx < qw; qx++) {
                    int32_t x0 = (int32_t)(x_off + (qx << 2));
                    uint32_t m_gb = horiz_phase_tap(yp1, x0, 0u, w_m2) +
                                    horiz_phase_tap(yp3, x0, 0u, w_m2);
                    uint32_t s_gb = horiz_phase_tap(ym1, x0, 0u, w_m2) +
                                    m_gb + (m_gb << 1) +
                                    horiz_phase_tap(yp5, x0, 0u, w_m2);
                    uint32_t m_b  = horiz_phase_tap(yp1, x0, 1u, w_m2) +
                                    horiz_phase_tap(yp3, x0, 1u, w_m2);
                    uint32_t s_b  = horiz_phase_tap(ym1, x0, 1u, w_m2) +
                                    m_b + (m_b << 1) +
                                    horiz_phase_tap(yp5, x0, 1u, w_m2);
                    g_out_row[(qx << 1) + 0u] = finish_avg14(s_gb, 5u);
                    g_out_row[(qx << 1) + 1u] = finish_avg14(s_b,  6u);
                }
            }
            if (is_craw) {
                for (uint32_t col = 0u; col + 31u < (uint32_t)out_w; col += 32u, wp += 32u) {
                    encode_arw2_block(g_out_row + col,      g_curve_lut, wp);
                    encode_arw2_block(g_out_row + col + 1u, g_curve_lut, wp + 16u);
                }
            } else {
                for (uint32_t ox = 0u; ox < (uint32_t)out_w; ox++)
                    wr_u16_le(wp + (ox << 1), g_out_row[ox]);
            }
            copy_mem_words(raw_buf + oy * out_row_bytes, g_out_raw_row, out_row_bytes);
        }
    }

    if (mapped_fd >= 0) {
        a7r3_dsb();
        a7r3_munmap(mapped_base, mapped_len);
        a7r3_close(mapped_fd);
    }

    wr_u16_le(src_data + 0x00u, out_w);
    wr_u16_le(src_data + 0x04u, out_h);
    wr_u16_le(src_data + 0x08u, 14u);
    wr_u16_le(src_data + 0x0cu, is_craw ? 32767u : 1u);
    wr_u16_le(src_data + 0x38u, is_craw ? 2u : 1u);
    wr_u16_le(src_data + 0x60u, out_h);
    wr_u32_le(raw_info_area + 0x114u, new_raw_bytes);

    if (ext_va && ext_cnt > 0u && ext_cnt <= 64u) {
        struct pbin_phys_ext *ext = (struct pbin_phys_ext *)(uintptr_t)ext_va;
        uint32_t rem = new_raw_bytes, kept = 0u;
        for (uint32_t i = 0u; i < ext_cnt && rem > 0u; i++) {
            uint32_t want = (rem + 0xfffu) & ~0xfffu;
            if (ext[i].size > want) ext[i].size = want;
            rem = (rem > ext[i].size) ? rem - ext[i].size : 0u;
            kept++;
        }
        wr_u32_le(raw_info_area + 0x11cu, kept);
        g_last_ext_cnt = kept;
    }

    {
        uint32_t add_va = rd_u32_le(raw_info_area + 0x120u);
        uint32_t add_sz = rd_u32_le(raw_info_area + 0x124u);
        if (add_va && add_sz >= 16u && add_sz <= sizeof(g_add_buf)) {
            copy_mem_words(g_add_buf, (const uint8_t *)(uintptr_t)add_va, add_sz);
            wr_u32_le(raw_info_area + 0x120u, (uint32_t)(uintptr_t)g_add_buf);
            g_add_valid = 1u;
        } else {
            g_add_valid = 0u;
        }
        update_additional_ifd(raw_info_area, out_w, out_h, crop_x, crop_y, crop_w, crop_h, 16383u);
    }

    g_frames_binned++;
    g_last_in_wh     = ((uint32_t)in_w << 16) | in_h;
    g_last_out_wh    = ((uint32_t)out_w << 16) | out_h;
    g_last_out_bytes = new_raw_bytes;
    a7r3_log_hex("SDK_PBIN_OUT_WH=", g_last_out_wh);
    a7r3_log_hex("SDK_PBIN_OUT_SZ=", new_raw_bytes);
}

static int pbin_hook_entry(uint8_t *raw_info_area, void *src, void *out)
{
    pbin_orig_fn_t orig = (pbin_orig_fn_t)((uintptr_t)g_tramp_words | 1u);
    int rc = orig(raw_info_area, src, out);
    if (rc == 0 && g_enabled)
        pbin_process(raw_info_area);
    return rc;
}

static void pbin_install_hook(void)
{
    uint32_t *dst;
    uintptr_t patch_words[2];
    if (g_hooked || !g_hook_addr) return;

    if (pbin_mprotect_page((uintptr_t)g_tramp_words, (long)sizeof(g_tramp_words), PBIN_PROT_RWX) != 0) {
        a7r3_log_str("SDK_PBIN=TRAMP_MPROTECT_FAIL\n");
        return;
    }
    copy_mem_words((uint8_t *)g_tramp_words, g_orig_bytes, 12u);
    g_tramp_words[3] = 0xf000f8dfu; /* ldr.w pc, [pc, #0] (Thumb-2 LE: df f8 00 f0) */
    g_tramp_words[4] = (uint32_t)(g_hook_addr + 12u + 1u);
    pbin_cacheflush((uintptr_t)g_tramp_words, (uintptr_t)g_tramp_words + sizeof(g_tramp_words));

    if (pbin_mprotect_page(g_hook_addr, 12L, PBIN_PROT_RWX) != 0) {
        a7r3_log_str("SDK_PBIN=HOOK_MPROTECT_FAIL\n");
        return;
    }
    patch_words[0] = 0xf000f8dfu; /* ldr.w pc, [pc, #0] */
    patch_words[1] = (uint32_t)(uintptr_t)pbin_hook_entry;
    dst = (uint32_t *)g_hook_addr;
    dst[0] = (uint32_t)patch_words[0];
    dst[1] = (uint32_t)patch_words[1];
    a7r3_dsb();
    pbin_cacheflush(g_hook_addr, g_hook_addr + 8u);
    g_hooked = 1;
    a7r3_log_str("SDK_PBIN=HOOKED\n");
}

static void pbin_remove_hook(void)
{
    if (!g_hooked || !g_hook_addr) return;
    copy_mem_words((uint8_t *)g_hook_addr, g_orig_bytes, 8u);
    a7r3_dsb();
    pbin_cacheflush(g_hook_addr, g_hook_addr + 8u);
    g_hooked = 0;
    a7r3_log_str("SDK_PBIN=UNHOOKED\n");
}

int a7r3_pixel_bin_install(void)
{
    unsigned long obj_base;
    if (g_installed) return 0;
    g_installed = 1;
    g_enabled = 0;
    obj_base = a7r3_mod_base("libObj.so");
    if (!obj_base) {
        a7r3_log_str("SDK_PBIN=NO_LIBOBJ\n");
        return 0;
    }
    g_hook_addr = (uintptr_t)(obj_base + PBIN_LIBOBJ_OFF);
    if (!a7r3_pm_readable((const void *)g_hook_addr, 12u)) {
        a7r3_log_str("SDK_PBIN=UNREADABLE\n");
        return 0;
    }
    for (unsigned i = 0u; i < 12u; i++) {
        uint8_t b = ((const uint8_t *)g_hook_addr)[i];
        g_orig_bytes[i] = b;
        if (b != k_prologue[i]) {
            a7r3_log_hex("SDK_PBIN=SIG_MISMATCH@", i);
            return 0;
        }
    }
    g_ready = 1;
    a7r3_log_str("SDK_PBIN=READY\n");
    return 0;
}

void a7r3_pixel_bin_remove(void)
{
    if (!g_installed) return;
    g_enabled = 0;
    pbin_remove_hook();
    g_installed = 0;
}

void a7r3_pixel_bin_reset(void)
{
    a7r3_pixel_bin_set_enabled(0);
}

int a7r3_pixel_bin_is_ready(void)
{
    return g_ready;
}

int a7r3_pixel_bin_get_enabled(void)
{
    return g_enabled;
}

void a7r3_pixel_bin_set_enabled(int on)
{
    int want = on ? 1 : 0;
    if (!g_installed || !g_ready || want == g_enabled) return;
    if (want) {
        pbin_install_hook();
        if (g_hooked) g_enabled = 1;
    } else {
        g_enabled = 0;
        pbin_remove_hook();
    }
}
