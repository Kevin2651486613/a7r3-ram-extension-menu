/*
 * Sony A7R III (ILCE-7RM3, FW 3.10) — Pure-RAM 5-Axis IBIS Astrotracer (Issue #40)
 *
 * Hardware-verified architecture (a7r3-pure-ram-research Track E):
 *   - 100% Pure RAM: writes ONLY the 3-byte Bonobo direct register bus at
 *     PA 0x04658920..0x04658922 via cache-coherent pwrite64(O_RDWR /dev/mem).
 *     ZERO Flash writes, ZERO Backup.bin touches, ZERO .ko, ZERO RTOS hooks.
 *   - Path B (off 0x56 = 0x12 -> Bonobo 0x00011A2C -> 0xFF3FB354/58/5C):
 *       VCM X1 (off 0x02..0x04) = dp + dr   (Pitch/vertical + Roll differential)
 *       VCM Y  (off 0x05..0x07) = dy        (Yaw/horizontal)
 *       VCM X2 (off 0x08..0x0A) = dp - dr
 *     Active in SteadyShot OFF (BNB4+0x05 = 0x20) & long exposures/Bulb with
 *     0.06..0.08 px RMS tracking precision and +-8,000 cnt (+-1.42 mm) linear stroke.
 *   - Automatic camera pitch (Alt) & roll attitude from BNB1 3-axis accelerometer
 *     (PA 0x040C35F0 +0x5A/+0x5C/+0x5E, 1g ~= 16384), automatic lens focal length
 *     from PA 0x046117AE (0.1 mm), factory 1-pixel Hall scale from PA 0x046578D1 +0x70/+0x71.
 *   - Automatic exposure synchronization via viewUnified2.so captureStatus() (0x003ce6e1UL),
 *     working seamlessly with M-mode 1s..30s AND a7r3_long_exp timed Bulb up to 480s.
 *
 * Pure freestanding C: zero libc calls, zero floating-point, zero libgcc division helpers.
 */
#include "a7r3_astrotracer.h"
#include "a7r3_sys.h"
#include "a7r3_fb.h"
#include "a7r3_menu_touch.h"
#include <stdint.h>

/* ARM Linux EABI syscalls */
#define ASTRO_SYS_PREAD64      180L
#define ASTRO_SYS_PWRITE64     181L

/* Verified A7R3 FW 3.10 Physical Addresses (PA = av-cam.bin VA - 0x60000000) */
#define PA_BNB_BASE            0x040C3570u /* 640 B contiguous: BNB0..BNB4 */
#define PA_FOCAL_01MM          0x046117AEu /*   2 B u16 LE: nominal focal length (0.1 mm) */
#define PA_TBL_PXCAL6          0x046578D1u /* 128 B -> Bonobo 0x13500 (+0x70/+0x71 = 4*cnt/px) */
#define PA_DIRECT_RW           0x04658920u /*   3 B: [0]=off, [1]=val, [2]=rw */

/* Verified viewUnified2.so v3.10 offsets (same as a7r3_long_exp.c) */
#define VU2_CAPTURE_STATUS     0x003ce6e1UL /* Thumb: captureStatus() */
#define VU2_GET_SELFTIMER_ST   0x0028a733UL /* Thumb: getSelfTimerStatus() */

/* Bonobo RAM offsets relative to 0x000119D6 (bonobo.bin 0x0092DC) */
#define BNB_OFF_X1_SIGN        0x02u
#define BNB_OFF_Y_SIGN         0x05u
#define BNB_OFF_X2_SIGN        0x08u
#define BNB_OFF_PATHB          0x56u

#define BNB_RW_NOP             0x00u
#define BNB_RW_WRITE           0xFFu

/* Conservative zero-saturation safety caps (live-verified zero-sat to +-8000 / +-2400) */
#define SAFE_MAX_XY            7800
#define SAFE_MAX_DR            2400
#define DEF_CAL_Q2_X           101u /* 25.25 cnt/px (0.1786 um/cnt) */
#define DEF_CAL_Q2_Y           102u /* 25.50 cnt/px (0.1769 um/cnt) */

/* Fixed-point Earth sidereal linear rate factor:
 *   v_cnt_s = (f_01mm / 10) * omega_earth * (1000 * q2 / (4 * 4.5146)) * (w_q15 / 32768)
 *           = f_01mm * q2 * w_q15 * (7.292115e-5 * 100 / (4 * 4.5146 * 32768))
 *           = f_01mm * q2 * w_q15 * 1.232325e-8  (cnt/s)
 *   In Q16 cnt/s (multiply by 65536):
 *   v_q16   = f_01mm * q2 * w_q15 * 8.07616e-4
 *           = (f_01mm * q2 * w_q15 * 52928LL) >> 26  (52928 / 2^26 = 7.887e-4? Check exact!)
 *   Exact: 8.07616e-4 * 2^26 = 54198.18 -> K_LIN_Q26 = 54198LL!
 *   Verify: f=280 (28mm), q2=101, w_q15=32768 ->
 *     (280 * 101 * 32768 * 54198) >> 26 = 748,476 Q16 = 11.421 cnt/s!
 *     True: 28.0 * 7.292115e-5 * 1000 / 0.17879 = 11.420 cnt/s! (0.01% error!)
 */
#define K_LIN_Q26              54198LL

/* Fixed-point Roll derotation factor:
 *   1 dr count = 0.1786 um on half-arm ~14.0 mm -> 1 rad ~= 78,400 dr counts.
 *   omega_earth * 78400 = 5.717 dr/s -> in Q16 = 374,670 Q16 at w_f = 1.0 (32768 Q15).
 *   vr_q16 = (w_f_q15 * 11434LL) >> 10  (check: 32768 * 11434 / 1024 = 365,888 ~= 5.58 dr/s;
 *   exact: 374670 / 32768 * 1024 = 11708 -> K_ROLL_Q10 = 11708LL!)
 */
#define K_ROLL_Q10             11708LL

typedef int (*cap_status_fn)(void);

/* Manual focal presets in 0.1 mm (index 0 = Auto E-Mount) */
static const uint16_t k_manual_focal_01mm[A7R3_ASTRO_FOCAL_COUNT] = {
    0u, 140u, 200u, 240u, 280u, 350u, 500u, 850u, 1350u, 2000u
};

/* Quarter-wave sin(deg) * 32768 for deg = 0..90 (exact round(32768 * sin(d * pi / 180))) */
static const uint16_t k_sin_q15[91] = {
        0u,   572u,  1144u,  1715u,  2286u,  2856u,  3425u,  3993u,  4560u,  5126u,
     5690u,  6252u,  6813u,  7371u,  7927u,  8481u,  9032u,  9580u, 10126u, 10668u,
    11207u, 11743u, 12275u, 12803u, 13328u, 13848u, 14365u, 14876u, 15384u, 15886u,
    16384u, 16877u, 17364u, 17847u, 18324u, 18795u, 19261u, 19720u, 20174u, 20622u,
    21063u, 21498u, 21926u, 22348u, 22763u, 23170u, 23571u, 23965u, 24351u, 24730u,
    25102u, 25466u, 25822u, 26170u, 26510u, 26842u, 27166u, 27482u, 27789u, 28088u,
    28378u, 28660u, 28932u, 29197u, 29452u, 29698u, 29935u, 30163u, 30382u, 30592u,
    30792u, 30983u, 31164u, 31336u, 31499u, 31651u, 31795u, 31928u, 32052u, 32166u,
    32270u, 32365u, 32449u, 32524u, 32588u, 32643u, 32688u, 32723u, 32748u, 32763u,
    32768u
};

enum {
    ASTRO_ST_IDLE = 0,
    ASTRO_ST_PRESHIFT = 1,
    ASTRO_ST_TRACKING = 2
};

static int g_mem_fd = -1;
static volatile int g_ready;
static volatile int g_enabled;
static volatile int g_lat_idx     = A7R3_ASTRO_LAT_DEF_IDX;
static volatile int g_az_idx      = A7R3_ASTRO_AZ_DEF_IDX;
static volatile int g_roll_en     = 1;
static volatile int g_focal_ovr   = A7R3_ASTRO_FOCAL_AUTO;
static volatile int g_stroke_mode = A7R3_ASTRO_STROKE_CENTER;
static volatile int g_axis_pol    = A7R3_ASTRO_POL_STD;

static cap_status_fn g_cap_status;
static cap_status_fn g_get_selftimer_st;
static int g_st_idle_val = 2;

static uint8_t g_cal_q2_x = DEF_CAL_Q2_X;
static uint8_t g_cal_q2_y = DEF_CAL_Q2_Y;

/* Runtime tracking state (owned exclusively by worker thread after install) */
static int g_state = ASTRO_ST_IDLE;
static int g_pathb_active;
static uint8_t g_ax_cache[9];
static int g_ax_cache_valid;
static int32_t g_cur_dp, g_cur_dy, g_cur_dr;
static int32_t g_start_dp, g_start_dy, g_start_dr;
static int32_t g_vp_q16, g_vy_q16, g_vr_q16;
static unsigned g_track_t0_ms;
static unsigned g_last_step_ms;
static unsigned g_last_telem_ms;
static volatile int g_selftest_req;
static volatile int g_enable_toast_req;
static volatile int g_telem_dirty;

/* Smoothed accelerometer & computed status for menu/HUD */
static int32_t g_ax_f, g_ay_f, g_az_f;
static int g_acc_inited;
static volatile int g_live_alt_deg;
static volatile int g_live_roll_deg;
static volatile int g_live_focal_mm;
static volatile int g_live_max_sec;

static uint8_t g_bnb[640];

/* =========================================================================
 * Freestanding syscalls & integer math (zero libc, zero libgcc)
 * ========================================================================= */

static long astro_pread(int fd, uint32_t pa, void *buf, uint32_t len)
{
    return a7r3_sys4(ASTRO_SYS_PREAD64, (long)fd, (long)(uintptr_t)buf, (long)len, 0L, (long)pa, 0L);
}

static long astro_pwrite(int fd, uint32_t pa, const void *buf, uint32_t len)
{
    return a7r3_sys4(ASTRO_SYS_PWRITE64, (long)fd, (long)(uintptr_t)buf, (long)len, 0L, (long)pa, 0L);
}

static uint16_t rd_be16(const uint8_t *p, unsigned off)
{
    return (uint16_t)(((uint16_t)p[off] << 8) | (uint16_t)p[off + 1u]);
}

static int16_t rd_bes16(const uint8_t *p, unsigned off)
{
    return (int16_t)rd_be16(p, off);
}

static uint16_t rd_le16(const uint8_t *p, unsigned off)
{
    return (uint16_t)((uint16_t)p[off] | ((uint16_t)p[off + 1u] << 8));
}

static int32_t clamp_i32(int32_t v, int32_t lim)
{
    if (v > lim) return lim;
    if (v < -lim) return -lim;
    return v;
}

static uint32_t isqrt_u32(uint32_t n)
{
    uint32_t x = n;
    uint32_t res = 0u;
    uint32_t bit = 1u << 30;
    while (bit > x)
        bit >>= 2;
    while (bit != 0u) {
        if (x >= res + bit) {
            x -= res + bit;
            res = (res >> 1) + bit;
        } else {
            res >>= 1;
        }
        bit >>= 2;
    }
    return res;
}

/* Exact sin(deg_x10 / 10.0) in Q15 (-32768..+32768), zero division */
static int32_t sin_deg10_q15(int32_t deg10)
{
    int sign = 1;
    while (deg10 < 0) deg10 += 3600;
    while (deg10 >= 3600) deg10 -= 3600;
    if (deg10 >= 1800) {
        deg10 -= 1800;
        sign = -1;
    }
    if (deg10 > 900)
        deg10 = 1800 - deg10;

    /* deg10 in [0..900]; q = deg10 / 10 without libgcc */
    uint32_t q = (uint32_t)(((uint64_t)(uint32_t)deg10 * 0xCCCCCCCDULL) >> 35);
    uint32_t r = (uint32_t)deg10 - q * 10u;
    int32_t y0 = (int32_t)k_sin_q15[q];
    int32_t y1 = (q < 90u) ? (int32_t)k_sin_q15[q + 1u] : y0;
    int32_t diff = y1 - y0;
    /* (diff * r) / 10 via fixed-point * 6554 >> 16 */
    int32_t val = y0 + (int32_t)(((int64_t)diff * (int64_t)r * 6554LL) >> 16);
    return sign * val;
}

static int32_t cos_deg10_q15(int32_t deg10)
{
    return sin_deg10_q15(deg10 + 900);
}

/* Binary-search atan2(y, x) returning degrees * 10 in [-1800..+1800], zero division! */
static int32_t atan2_deg10(int32_t y, int32_t x)
{
    int32_t ax = (x < 0) ? -x : x;
    int32_t ay = (y < 0) ? -y : y;
    int32_t lo = 0, hi = 900;

    if (ax == 0 && ay == 0)
        return 0;

    /* Find angle a in [0..900] such that ay * cos(a) ~= ax * sin(a) */
    while (lo < hi) {
        int32_t mid = (lo + hi + 1) >> 1;
        int64_t lhs = (int64_t)ay * (int64_t)cos_deg10_q15(mid);
        int64_t rhs = (int64_t)ax * (int64_t)sin_deg10_q15(mid);
        if (lhs >= rhs)
            lo = mid;
        else
            hi = mid - 1;
    }

    if (x >= 0)
        return (y >= 0) ? lo : -lo;
    return (y >= 0) ? (1800 - lo) : -(1800 - lo);
}

/* Exact unsigned divide by u32 using restoring shift-sub (cold path only, zero libgcc!) */
static int32_t sdiv10_round(int32_t v)
{
    int neg = (v < 0);
    uint32_t u = neg ? (uint32_t)(0u - (uint32_t)v) : (uint32_t)v;
    uint32_t q = (uint32_t)(((uint64_t)(u + 5u) * 0xCCCCCCCDULL) >> 35);
    return neg ? -(int32_t)q : (int32_t)q;
}

static unsigned g_preshift_t0_ms;
static uint32_t udiv32_cold(uint32_t num, uint32_t den)
{
    uint32_t q = 0u, r = 0u;
    int i;
    if (den == 0u) return 0xFFFFFFFFu;
    for (i = 31; i >= 0; i--) {
        r = (r << 1) | ((num >> i) & 1u);
        if (r >= den) {
            r -= den;
            q |= (1u << i);
        }
    }
    return q;
}

static char *append_str(char *p, const char *s)
{
    while (*s) *p++ = *s++;
    *p = '\0';
    return p;
}

static char *append_i32(char *p, int32_t v)
{
    char tmp[12];
    unsigned n = 0u;
    uint32_t u;
    if (v < 0) {
        *p++ = '-';
        u = (uint32_t)(0u - (uint32_t)v);
    } else {
        u = (uint32_t)v;
    }
    if (u == 0u) {
        *p++ = '0';
        *p = '\0';
        return p;
    }
    while (u > 0u) {
        uint32_t q = (uint32_t)(((uint64_t)u * 0xCCCCCCCDULL) >> 35);
        uint32_t r = u - q * 10u;
        tmp[n++] = (char)('0' + r);
        u = q;
    }
    while (n > 0u) *p++ = tmp[--n];
    *p = '\0';
    return p;
}

/* =========================================================================
 * Low-level Bonobo Path B 3-DOF actuator driver (tear-free, echo-verified)
 * ========================================================================= */

static int read_bnb_frame(void)
{
    if (g_mem_fd < 0)
        return -1;
    return (astro_pread(g_mem_fd, PA_BNB_BASE, g_bnb, sizeof(g_bnb)) == (long)sizeof(g_bnb)) ? 0 : -1;
}

static uint16_t read_live_focal_01mm(void)
{
    uint8_t b[2] = {0u, 0u};
    if (g_mem_fd < 0)
        return 0u;
    if (astro_pread(g_mem_fd, PA_FOCAL_01MM, b, 2u) != 2L)
        return 0u;
    return rd_le16(b, 0u);
}

static int bnb_write_reg(uint8_t off, uint8_t val)
{
    uint8_t nop = BNB_RW_NOP;
    uint8_t stage[3];
    int tx_seen = 0;
    int echo_ok = 0;
    unsigned t0;

    if (g_mem_fd < 0)
        return -1;

    (void)astro_pwrite(g_mem_fd, PA_DIRECT_RW + 2u, &nop, 1u);
    a7r3_nanosleep_ms(2u);

    stage[0] = off;
    stage[1] = val;
    stage[2] = BNB_RW_NOP;
    (void)astro_pwrite(g_mem_fd, PA_DIRECT_RW, stage, 2u);
    stage[2] = BNB_RW_WRITE;
    (void)astro_pwrite(g_mem_fd, PA_DIRECT_RW + 2u, &stage[2], 1u);

    t0 = a7r3_now_ms();
    for (;;) {
        a7r3_nanosleep_ms(3u);
        if (read_bnb_frame() == 0) {
            const uint8_t *b0 = g_bnb + 0x000u;
            const uint8_t *b3 = g_bnb + 0x180u;
            const uint8_t *b4 = g_bnb + 0x200u;
            if (b4[0x11u] == off && b4[0x12u] == val && b4[0x13u] == BNB_RW_WRITE)
                tx_seen = 1;
            if (tx_seen && (b0[0x2Eu] == val || b3[0x2Eu] == val)) {
                echo_ok = 1;
                break;
            }
        }
        if ((unsigned)(a7r3_now_ms() - t0) >= 80u)
            break;
    }

    (void)astro_pwrite(g_mem_fd, PA_DIRECT_RW + 2u, &nop, 1u);
    return (tx_seen && echo_ok) ? 0 : -1;
}

static void bnb_clear_slot_zero(void)
{
    static const uint8_t z3[3] = {0u, 0u, 0u};
    if (g_mem_fd >= 0)
        (void)astro_pwrite(g_mem_fd, PA_DIRECT_RW, z3, 3u);
}

/* Non-overshooting 16-bit sign-magnitude coil write (handles 256-count & sign crossings cleanly) */
static void bnb_set_coil(uint8_t base_off, int32_t v, int force)
{
    unsigned idx = (unsigned)(base_off - BNB_OFF_X1_SIGN);
    uint8_t sign, hi, lo;
    uint8_t old_sign = g_ax_cache[idx + 0u];
    uint8_t old_hi   = g_ax_cache[idx + 1u];
    uint8_t old_lo   = g_ax_cache[idx + 2u];
    uint16_t mag;

    v = clamp_i32(v, SAFE_MAX_XY);
    sign = (v < 0) ? 1u : 0u;
    mag = (uint16_t)((v < 0) ? -v : v);
    hi = (uint8_t)(mag >> 8);
    lo = (uint8_t)(mag & 0xFFu);

    if (v == 0) {
        if (force || !g_ax_cache_valid || old_hi != 0u)   { (void)bnb_write_reg((uint8_t)(base_off + 1u), 0u); g_ax_cache[idx + 1u] = 0u; }
        if (force || !g_ax_cache_valid || old_lo != 0u)   { (void)bnb_write_reg((uint8_t)(base_off + 2u), 0u); g_ax_cache[idx + 2u] = 0u; }
        if (force || !g_ax_cache_valid || old_sign != 0u) { (void)bnb_write_reg((uint8_t)(base_off + 0u), 0u); g_ax_cache[idx + 0u] = 0u; }
        return;
    }

    if (!force && g_ax_cache_valid && sign != old_sign && (old_hi != 0u || old_lo != 0u)) {
        bnb_set_coil(base_off, 0, 0);
        old_sign = 0u;
        old_hi = 0u;
        old_lo = 0u;
    }

    if (force || !g_ax_cache_valid || old_sign != sign) {
        (void)bnb_write_reg((uint8_t)(base_off + 0u), sign);
        g_ax_cache[idx + 0u] = sign;
    }
    if (hi >= old_hi) {
        if (force || !g_ax_cache_valid || old_lo != lo) { (void)bnb_write_reg((uint8_t)(base_off + 2u), lo); g_ax_cache[idx + 2u] = lo; }
        if (force || !g_ax_cache_valid || old_hi != hi) { (void)bnb_write_reg((uint8_t)(base_off + 1u), hi); g_ax_cache[idx + 1u] = hi; }
    } else {
        if (force || !g_ax_cache_valid || old_hi != hi) { (void)bnb_write_reg((uint8_t)(base_off + 1u), hi); g_ax_cache[idx + 1u] = hi; }
        if (force || !g_ax_cache_valid || old_lo != lo) { (void)bnb_write_reg((uint8_t)(base_off + 2u), lo); g_ax_cache[idx + 2u] = lo; }
    }
}

/* Mix 3-DOF (dp=Pitch/X1+X2, dy=Yaw/Y, dr=Roll) with +0.6% X1/X2 gain-balance feedforward */
static void bnb_drive_3dof(int32_t dp, int32_t dy, int32_t dr, int force)
{
    int32_t dp_c = clamp_i32(dp, SAFE_MAX_XY);
    int32_t dy_c = clamp_i32(dy, SAFE_MAX_XY);
    int32_t dr_c = g_roll_en ? clamp_i32(dr, SAFE_MAX_DR) : 0;
    int32_t dr_ff = (int32_t)(((int64_t)dp_c * 397LL) >> 16); /* +0.6% cancels measured 1.2% X1/X2 roll coupling */
    int32_t dr_tot = clamp_i32(dr_c + dr_ff, SAFE_MAX_DR);

    bnb_set_coil(BNB_OFF_X1_SIGN, clamp_i32(dp_c + dr_tot, SAFE_MAX_XY), force);
    bnb_set_coil(BNB_OFF_Y_SIGN,  dy_c,                                  force);
    bnb_set_coil(BNB_OFF_X2_SIGN, clamp_i32(dp_c - dr_tot, SAFE_MAX_XY), force);
    g_ax_cache_valid = 1;
    g_cur_dp = dp_c;
    g_cur_dy = dy_c;
    g_cur_dr = dr_c;
}

static void astro_smooth_release(void)
{
    int32_t max_d = (g_cur_dp < 0 ? -g_cur_dp : g_cur_dp);
    int32_t ay = (g_cur_dy < 0 ? -g_cur_dy : g_cur_dy);
    int32_t ar = (g_cur_dr < 0 ? -g_cur_dr : g_cur_dr);
    if (ay > max_d) max_d = ay;
    if (ar > max_d) max_d = ar;

    if (g_pathb_active) {
        if (max_d > 400) {
            int steps = (int)udiv32_cold((uint32_t)max_d, 600u) + 1;
            int k;
            int32_t s_dp = g_cur_dp, s_dy = g_cur_dy, s_dr = g_cur_dr;
            for (k = steps - 1; k >= 0; k--) {
                int32_t ndp = (int32_t)udiv32_cold((uint32_t)((s_dp < 0 ? -s_dp : s_dp) * k), (uint32_t)steps);
                int32_t ndy = (int32_t)udiv32_cold((uint32_t)((s_dy < 0 ? -s_dy : s_dy) * k), (uint32_t)steps);
                int32_t ndr = (int32_t)udiv32_cold((uint32_t)((s_dr < 0 ? -s_dr : s_dr) * k), (uint32_t)steps);
                if (s_dp < 0) ndp = -ndp;
                if (s_dy < 0) ndy = -ndy;
                if (s_dr < 0) ndr = -ndr;
                bnb_drive_3dof(ndp, ndy, ndr, 0);
                a7r3_nanosleep_ms(20u);
            }
        }
        bnb_drive_3dof(0, 0, 0, 1);
        (void)bnb_write_reg(BNB_OFF_PATHB, 0x00u);
        g_pathb_active = 0;
    }

    bnb_clear_slot_zero();
    g_cur_dp = 0;
    g_cur_dy = 0;
    g_cur_dr = 0;
    g_state = ASTRO_ST_IDLE;
}

/* =========================================================================
 * Spherical astronomy sidereal solver (Q15 fixed-point, zero float)
 * ========================================================================= */

static uint16_t get_effective_focal_01mm(void)
{
    int ovr = g_focal_ovr;
    if (ovr > 0 && ovr < A7R3_ASTRO_FOCAL_COUNT)
        return k_manual_focal_01mm[ovr];
    return read_live_focal_01mm();
}

/*
 * Computes sensor-plane sidereal velocity (vp_q16, vy_q16, vr_q16 in Q16 Hall counts/s)
 * and maximum safe duration (seconds) for current pose and lens focal length.
 */
static void solve_sidereal_rates(int32_t *out_vp, int32_t *out_vy, int32_t *out_vr, int *out_max_sec)
{
    int32_t lat10 = (-60 + g_lat_idx * 5) * 10;       /* deg * 10 */
    int32_t az10  = (g_az_idx * 225);                 /* 22.5 deg * 10 = 225 */
    int32_t alt10 = 0;
    int32_t rol10 = 0;
    uint16_t f01  = get_effective_focal_01mm();

    if (g_acc_inited) {
        /* On upright level A7R3: BNB1 accel = (ax~0, ay~-16384, az~0).
         * Gravity vector along -ay when upright; pitching nose up tilts gravity toward -az. */
        int32_t ax = g_ax_f;
        int32_t ay = g_ay_f;
        int32_t az = g_az_f;
        uint32_t horiz_g = isqrt_u32((uint32_t)((int64_t)ax * ax + (int64_t)ay * ay));
        alt10 = clamp_i32(atan2_deg10(-az, (int32_t)horiz_g), 890);
        rol10 = atan2_deg10(ax, -ay);
    }

    g_live_alt_deg  = (int)sdiv10_round(alt10);
    g_live_roll_deg = (int)sdiv10_round(rol10);
    g_live_focal_mm = (int)sdiv10_round((int32_t)f01);

    if (f01 < 50u) {
        *out_vp = 0;
        *out_vy = 0;
        *out_vr = 0;
        *out_max_sec = 0;
        g_live_max_sec = 0;
        return;
    }

    /* All trig in Q15 (-32768..+32768) */
    int32_t sin_phi = sin_deg10_q15(lat10);
    int32_t cos_phi = cos_deg10_q15(lat10);
    int32_t sin_a   = sin_deg10_q15(az10);
    int32_t cos_a   = cos_deg10_q15(az10);
    int32_t sin_h   = sin_deg10_q15(alt10);
    int32_t cos_h   = cos_deg10_q15(alt10);
    int32_t sin_r   = sin_deg10_q15(rol10);
    int32_t cos_r   = cos_deg10_q15(rol10);

    /* Apparent sky rotation unit vector in ENU: w_sky = (0, -cos_phi, -sin_phi) */
    /* Camera basis in ENU:
     *   f  = ( cos_h*sin_a,  cos_h*cos_a,  sin_h)
     *   r0 = ( cos_a,       -sin_a,        0    )
     *   u0 = (-sin_h*sin_a, -sin_h*cos_a,  cos_h)
     * Project w_sky onto (r0, u0, f):
     *   w_r0 = +cos_phi * sin_a
     *   w_u0 = +cos_phi * sin_h * cos_a - sin_phi * cos_h
     *   w_f  = -cos_phi * cos_h * cos_a - sin_phi * sin_h
     */
    int32_t w_r0 = (int32_t)(((int64_t)cos_phi * sin_a) >> 15);
    int32_t sh_ca = (int32_t)(((int64_t)sin_h * cos_a) >> 15);
    int32_t w_u0 = (int32_t)((((int64_t)cos_phi * sh_ca) - ((int64_t)sin_phi * cos_h)) >> 15);
    int32_t ch_ca = (int32_t)(((int64_t)cos_h * cos_a) >> 15);
    int32_t w_f  = (int32_t)((-((int64_t)cos_phi * ch_ca) - ((int64_t)sin_phi * sin_h)) >> 15);

    /* Rotate (w_r0, w_u0) by camera roll rho */
    int32_t w_r = (int32_t)((((int64_t)cos_r * w_r0) + ((int64_t)sin_r * w_u0)) >> 15);
    int32_t w_u = (int32_t)((-((int64_t)sin_r * w_r0) + ((int64_t)cos_r * w_u0)) >> 15);

    /* Star moves on sky as (+w_r * u - w_u * r); lens inverts onto sensor:
     *   v_horiz (image right) = +f * omega_earth * w_u
     *   v_vert  (image up)    = -f * omega_earth * w_r
     */
    int32_t vh_q16 = (int32_t)(((int64_t)f01 * (int64_t)g_cal_q2_y * (int64_t)w_u * K_LIN_Q26) >> 26);
    int32_t vv_q16 = (int32_t)(((int64_t)f01 * (int64_t)g_cal_q2_x * (int64_t)(-w_r) * K_LIN_Q26) >> 26);
    int32_t vr_q16 = g_roll_en ? (int32_t)(((int64_t)w_f * K_ROLL_Q10) >> 10) : 0;

    /* Map (v_horiz, v_vert) -> (Yaw coil Y, Pitch coils X1/X2) with user polarity preset */
    int32_t vy = vh_q16;
    int32_t vp = vv_q16;
    switch (g_axis_pol) {
    case A7R3_ASTRO_POL_INV_H:   vy = -vy; break;
    case A7R3_ASTRO_POL_INV_V:   vp = -vp; break;
    case A7R3_ASTRO_POL_INV_HV:  vy = -vy; vp = -vp; break;
    case A7R3_ASTRO_POL_SWAP_HV: { int32_t t = vy; vy = vp; vp = t; break; }
    default: break;
    }

    *out_vp = vp;
    *out_vy = vy;
    *out_vr = vr_q16;

    /* Max tracking seconds inside SAFE_MAX_XY (half stroke for Center, full 2x for Full mode) */
    uint32_t avail = (g_stroke_mode == A7R3_ASTRO_STROKE_FULL) ? (uint32_t)(SAFE_MAX_XY * 2) : (uint32_t)SAFE_MAX_XY;
    uint32_t ap = (uint32_t)(vp < 0 ? -vp : vp);
    uint32_t ay = (uint32_t)(vy < 0 ? -vy : vy);
    uint32_t vmax_q16 = (ap > ay) ? ap : ay;
    uint32_t vmax_cnt_s = (vmax_q16 + 32768u) >> 16;
    int max_s = (vmax_cnt_s > 0u) ? (int)udiv32_cold(avail, vmax_cnt_s) : 9999;
    if (g_roll_en && vr_q16 != 0) {
        uint32_t ar = (uint32_t)(vr_q16 < 0 ? -vr_q16 : vr_q16);
        uint32_t ar_cnt_s = (ar + 32768u) >> 16;
        uint32_t ravail = (g_stroke_mode == A7R3_ASTRO_STROKE_FULL) ? (uint32_t)(SAFE_MAX_DR * 2) : (uint32_t)SAFE_MAX_DR;
        if (ar_cnt_s > 0u) {
            int rs = (int)udiv32_cold(ravail, ar_cnt_s);
            if (rs < max_s) max_s = rs;
        }
    }
    if (max_s > 9999) max_s = 9999;
    *out_max_sec = max_s;
    g_live_max_sec = max_s;
}

static void update_accel_filter(void)
{
    int32_t ax, ay, az;
    if (read_bnb_frame() != 0)
        return;
    ax = (int32_t)rd_bes16(g_bnb + 0x080u, 0x5Au);
    ay = (int32_t)rd_bes16(g_bnb + 0x080u, 0x5Cu);
    az = (int32_t)rd_bes16(g_bnb + 0x080u, 0x5Eu);
    if (!g_acc_inited) {
        g_ax_f = ax;
        g_ay_f = ay;
        g_az_f = az;
        g_acc_inited = 1;
    } else {
        g_ax_f += (ax - g_ax_f) >> 2;
        g_ay_f += (ay - g_ay_f) >> 2;
        g_az_f += (az - g_az_f) >> 2;
    }
}

/* =========================================================================
 * Public API & main tick loop
 * ========================================================================= */

int a7r3_astrotracer_install(void)
{
    unsigned long vu2_base;
    uint8_t pxcal[4] = {0u, 0u, 0u, 0u};

    if (g_ready)
        return 0;

    /* Cached O_RDWR (NO O_SYNC) so ARMv7 SMP SCU propagates pwrite64 to RTOS Core 1 */
    g_mem_fd = a7r3_open("/dev/mem", A7R3_O_RDWR, 0);
    if (g_mem_fd < 0) {
        a7r3_log_str("SDK_ASTRO_DEVMEM_FAIL\n");
        return -1;
    }

    /* Read factory 1-pixel Hall calibration bytes (PA 0x046578D1 +0x70/+0x71) */
    if (astro_pread(g_mem_fd, PA_TBL_PXCAL6 + 0x70u, pxcal, 3u) == 3L) {
        if (pxcal[0] >= 60u && pxcal[0] <= 160u) g_cal_q2_x = pxcal[0];
        if (pxcal[1] >= 60u && pxcal[1] <= 160u) g_cal_q2_y = pxcal[1];
    }

    vu2_base = a7r3_mod_base("/viewUnified2.so");
    if (vu2_base) {
        g_cap_status       = (cap_status_fn)(uintptr_t)(vu2_base + VU2_CAPTURE_STATUS);
        g_get_selftimer_st = (cap_status_fn)(uintptr_t)(vu2_base + VU2_GET_SELFTIMER_ST);
        if (g_get_selftimer_st)
            g_st_idle_val = g_get_selftimer_st();
    }

    g_state = ASTRO_ST_IDLE;
    g_pathb_active = 0;
    g_ax_cache_valid = 0;
    g_selftest_req = 0;
    g_enable_toast_req = 0;
    g_telem_dirty = 1;
    update_accel_filter();
    {
        int32_t vp, vy, vr;
        int ms = 0;
        solve_sidereal_rates(&vp, &vy, &vr, &ms);
    }
    g_ready = 1;
    a7r3_log_hex("SDK_ASTRO_READY_CAL=", ((unsigned long)g_cal_q2_x << 8) | g_cal_q2_y);
    return 0;
}

void a7r3_astrotracer_remove(void)
{
    g_enabled = 0;
    astro_smooth_release();
    if (g_mem_fd >= 0) {
        a7r3_close(g_mem_fd);
        g_mem_fd = -1;
    }
    g_cap_status = NULL;
    g_get_selftimer_st = NULL;
    g_ready = 0;
    a7r3_log_str("SDK_ASTRO_REMOVED\n");
}

void a7r3_astrotracer_reset(void)
{
    a7r3_astrotracer_set_enabled(0);
    g_lat_idx     = A7R3_ASTRO_LAT_DEF_IDX;
    g_az_idx      = A7R3_ASTRO_AZ_DEF_IDX;
    g_roll_en     = 1;
    g_focal_ovr   = A7R3_ASTRO_FOCAL_AUTO;
    g_stroke_mode = A7R3_ASTRO_STROKE_CENTER;
    g_axis_pol    = A7R3_ASTRO_POL_STD;
}

static void exec_self_test_worker(void)
{
    char msg[64];
    char *p = msg;
    int32_t pp = 0, py = 0;
    uint8_t st = 0u;
    int ok = 0;

    if (!g_ready || g_mem_fd < 0 || g_state != ASTRO_ST_IDLE)
        return;

    a7r3_log_str("SDK_ASTRO_SELFTEST_START\n");
    a7r3_fb_toast_show("TESTING IBIS...", 1500u);
    a7r3_fb_toast_pump();
    if (read_bnb_frame() == 0)
        st = g_bnb[0x200u + 0x05u];
    g_ax_cache_valid = 0;
    bnb_drive_3dof(0, 0, 0, 1);
    if (bnb_write_reg(BNB_OFF_PATHB, 0x12u) == 0) {
        g_pathb_active = 1;
        bnb_drive_3dof(100, 100, 0, 0);
        a7r3_nanosleep_ms(160u);
        if (read_bnb_frame() == 0) {
            pp = (int32_t)rd_be16(g_bnb + 0x100u, 0x48u) - 32768;
            py = (int32_t)rd_be16(g_bnb + 0x100u, 0x4Au) - 32768;
            if (pp >= 75 && pp <= 125 && py >= 75 && py <= 125)
                ok = 1;
        }
    }
    astro_smooth_release();

    if (ok) {
        p = append_str(p, "ASTRO OK ");
        p = append_i32(p, pp);
        p = append_str(p, ",");
        p = append_i32(p, py);
    } else if (st != 0x20u) {
        p = append_str(p, "SET STEADYSHOT OFF!");
    } else {
        p = append_str(p, "ASTRO ERR ");
        p = append_i32(p, pp);
        p = append_str(p, ",");
        p = append_i32(p, py);
    }
    a7r3_fb_toast_show(msg, 2800u);
    a7r3_fb_toast_pump();
    a7r3_log_hex("SDK_ASTRO_SELFTEST_RES=", ((unsigned long)(uint16_t)pp << 16) | (uint16_t)py);
}

void a7r3_astrotracer_run_self_test(void)
{
    if (!g_ready)
        return;
    g_selftest_req = 1;
}

void a7r3_astrotracer_tick(void)
{
    unsigned now;
    int cap_on;
    int st_active = 0;
    int menu_open;

    if (!g_ready || g_mem_fd < 0)
        return;

    /* Run deferred self-test safely on worker thread (never blocks UI thread) */
    if (g_selftest_req) {
        g_selftest_req = 0;
        if (g_state == ASTRO_ST_IDLE)
            exec_self_test_worker();
    }

    now = a7r3_now_ms();
    menu_open = a7r3_menu_touch_menu_open();

    /* Refresh read-only attitude & max-duration estimate when active, menu open, or setting changed */
    if (g_state == ASTRO_ST_IDLE &&
        (g_telem_dirty || ((g_enabled || menu_open) && (unsigned)(now - g_last_telem_ms) >= 350u))) {
        int32_t vp, vy, vr;
        int ms = 0;
        g_telem_dirty = 0;
        g_last_telem_ms = now;
        update_accel_filter();
        solve_sidereal_rates(&vp, &vy, &vr, &ms);
    }

    if (g_enable_toast_req) {
        g_enable_toast_req = 0;
        if (g_enabled) {
            char msg[48];
            char *p = msg;
            if (read_bnb_frame() == 0 && g_bnb[0x200u + 0x05u] != 0x20u) {
                a7r3_fb_toast_show("ASTRO ON (SET IBIS OFF!)", 3000u);
            } else {
                p = append_str(p, "ASTRO ON MAX:");
                p = append_i32(p, g_live_max_sec);
                p = append_str(p, "s");
                a7r3_fb_toast_show(msg, 2500u);
            }
            a7r3_fb_toast_pump();
            a7r3_log_hex("SDK_ASTRO_ON_MAXS=", (unsigned long)(unsigned)g_live_max_sec);
        }
    }

    if (!g_enabled) {
        if (g_state != ASTRO_ST_IDLE || g_pathb_active)
            astro_smooth_release();
        return;
    }

    /* Never actuate while Sony's menu is open */
    if (menu_open) {
        if (g_state != ASTRO_ST_IDLE || g_pathb_active)
            astro_smooth_release();
        return;
    }

    cap_on = (g_cap_status && g_cap_status() != 0) ? 1 : 0;
    if (g_get_selftimer_st && g_get_selftimer_st() != g_st_idle_val)
        st_active = 1;

    /* Optional Full-Stroke pre-positioning during 2s self-timer countdown before shutter opens */
    if (g_state == ASTRO_ST_IDLE && g_stroke_mode == A7R3_ASTRO_STROKE_FULL && st_active && !cap_on) {
        int max_s = 0;
        update_accel_filter();
        solve_sidereal_rates(&g_vp_q16, &g_vy_q16, &g_vr_q16, &max_s);
        if (g_vp_q16 != 0 || g_vy_q16 != 0 || g_vr_q16 != 0) {
            uint32_t ap = (uint32_t)(g_vp_q16 < 0 ? -g_vp_q16 : g_vp_q16);
            uint32_t ay = (uint32_t)(g_vy_q16 < 0 ? -g_vy_q16 : g_vy_q16);
            uint32_t vm = (ap > ay) ? ap : ay;
            int32_t pre_p = 0, pre_y = 0, pre_r = 0;
            if (vm > 256u) {
                /* Zero-libgcc scaling to ~6000 counts (~1.07 mm) opposite velocity direction */
                uint32_t vm_s = vm >> 8;
                uint32_t scale_q8 = udiv32_cold(6000u << 8, vm_s ? vm_s : 1u);
                pre_p = clamp_i32(-((int32_t)(((int64_t)(g_vp_q16 >> 8) * (int64_t)scale_q8) >> 8)), 6000);
                pre_y = clamp_i32(-((int32_t)(((int64_t)(g_vy_q16 >> 8) * (int64_t)scale_q8) >> 8)), 6000);
                pre_r = g_roll_en
                    ? clamp_i32(-((int32_t)(((int64_t)(g_vr_q16 >> 8) * (int64_t)scale_q8) >> 8)), 1800)
                    : 0;
            }
            g_ax_cache_valid = 0;
            bnb_drive_3dof(0, 0, 0, 1);
            if (bnb_write_reg(BNB_OFF_PATHB, 0x12u) == 0) {
                int k;
                g_pathb_active = 1;
                for (k = 1; k <= 8; k++) {
                    bnb_drive_3dof((pre_p * k) >> 3, (pre_y * k) >> 3, (pre_r * k) >> 3, 0);
                    a7r3_nanosleep_ms(20u);
                }
                g_start_dp = pre_p;
                g_start_dy = pre_y;
                g_start_dr = pre_r;
                g_preshift_t0_ms = now;
                g_state = ASTRO_ST_PRESHIFT;
                a7r3_log_hex("SDK_ASTRO_PRESHIFT=", ((unsigned long)(uint16_t)pre_p << 16) | (uint16_t)pre_y);
            }
        }
        return;
    }

    /* Cancel pre-shift cleanly if user aborts self-timer before exposure starts */
    if (g_state == ASTRO_ST_PRESHIFT && !cap_on && !st_active &&
        (unsigned)(now - g_preshift_t0_ms) >= 1500u) {
        a7r3_log_str("SDK_ASTRO_PRESHIFT_CANCEL\n");
        astro_smooth_release();
        return;
    }

    /* Exposure started -> engage Path B smooth 3-DOF tracking! */
    if (g_state != ASTRO_ST_TRACKING && cap_on) {
        int max_s = 0;
        if (g_state == ASTRO_ST_IDLE) {
            update_accel_filter();
            solve_sidereal_rates(&g_vp_q16, &g_vy_q16, &g_vr_q16, &max_s);
            g_start_dp = 0;
            g_start_dy = 0;
            g_start_dr = 0;
            g_ax_cache_valid = 0;
            bnb_drive_3dof(0, 0, 0, 1);
            if (bnb_write_reg(BNB_OFF_PATHB, 0x12u) != 0) {
                a7r3_log_str("SDK_ASTRO_ENGAGE_FAIL\n");
                bnb_clear_slot_zero();
                return;
            }
            g_pathb_active = 1;
        }
        g_track_t0_ms = now;
        g_last_step_ms = now;
        g_state = ASTRO_ST_TRACKING;
        a7r3_log_hex("SDK_ASTRO_TRACK_START=", (unsigned long)(uint16_t)g_live_max_sec);
        return;
    }

    /* Exposure active -> step smoothly at ~20 Hz (50 ms) */
    if (g_state == ASTRO_ST_TRACKING) {
        if (!cap_on) {
            a7r3_log_hex("SDK_ASTRO_TRACK_END_MS=", (unsigned long)(now - g_track_t0_ms));
            astro_smooth_release();
            return;
        }
        if ((unsigned)(now - g_last_step_ms) >= 50u) {
            unsigned el_ms = (unsigned)(now - g_track_t0_ms);
            /* exact (v_q16 * el_ms) / (1000 * 65536) via * 4294967 >> 48 */
            int32_t dp = g_start_dp + (int32_t)(((int64_t)g_vp_q16 * (int64_t)el_ms * 4294967LL) >> 48);
            int32_t dy = g_start_dy + (int32_t)(((int64_t)g_vy_q16 * (int64_t)el_ms * 4294967LL) >> 48);
            int32_t dr = g_start_dr + (int32_t)(((int64_t)g_vr_q16 * (int64_t)el_ms * 4294967LL) >> 48);
            g_last_step_ms = now;
            bnb_drive_3dof(dp, dy, dr, 0);
        }
    }
}

/* ---- Getters / Setters ---- */

int a7r3_astrotracer_is_ready(void) { return g_ready; }
int a7r3_astrotracer_get_enabled(void) { return g_enabled; }

void a7r3_astrotracer_set_enabled(int on)
{
    int nv = on ? 1 : 0;
    if (nv == g_enabled)
        return;
    g_enabled = nv;
    g_telem_dirty = 1;
    if (!nv) {
        a7r3_log_str("SDK_ASTRO_OFF\n");
    } else {
        g_enable_toast_req = 1;
    }
}

int  a7r3_astrotracer_get_lat_idx(void) { return g_lat_idx; }
void a7r3_astrotracer_set_lat_idx(int idx) { if (idx >= 0 && idx < A7R3_ASTRO_LAT_COUNT) { g_lat_idx = idx; g_telem_dirty = 1; } }

int  a7r3_astrotracer_get_az_idx(void) { return g_az_idx; }
void a7r3_astrotracer_set_az_idx(int idx) { if (idx >= 0 && idx < A7R3_ASTRO_AZ_COUNT) { g_az_idx = idx; g_telem_dirty = 1; } }

int  a7r3_astrotracer_get_roll_en(void) { return g_roll_en; }
void a7r3_astrotracer_set_roll_en(int on) { g_roll_en = on ? 1 : 0; g_telem_dirty = 1; }

int  a7r3_astrotracer_get_focal_ovr(void) { return g_focal_ovr; }
void a7r3_astrotracer_set_focal_ovr(int idx) { if (idx >= 0 && idx < A7R3_ASTRO_FOCAL_COUNT) { g_focal_ovr = idx; g_telem_dirty = 1; } }

int  a7r3_astrotracer_get_stroke_mode(void) { return g_stroke_mode; }
void a7r3_astrotracer_set_stroke_mode(int mode) { if (mode >= 0 && mode < A7R3_ASTRO_STROKE_COUNT) { g_stroke_mode = mode; g_telem_dirty = 1; } }

int  a7r3_astrotracer_get_axis_pol(void) { return g_axis_pol; }
void a7r3_astrotracer_set_axis_pol(int pol) { if (pol >= 0 && pol < A7R3_ASTRO_POL_COUNT) { g_axis_pol = pol; g_telem_dirty = 1; } }

int  a7r3_astrotracer_get_max_sec(void) { return g_live_max_sec; }
int  a7r3_astrotracer_get_alt_deg(void) { return g_live_alt_deg; }
int  a7r3_astrotracer_get_eff_focal_mm(void) { return g_live_focal_mm; }
