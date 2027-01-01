#ifndef A7R3_ASTROTRACER_H
#define A7R3_ASTROTRACER_H

/*
 * Sony A7R III (ILCE-7RM3, FW 3.10) — Pure-RAM 5-Axis IBIS Astrotracer (Issue #40)
 *
 * 100% Pure RAM, zero Flash writes, zero Backup.bin touches, zero kernel modules,
 * zero RTOS hooks, zero floating-point / libgcc helpers.
 *
 * Drives Sony Bonobo DSP1 Path B (off 0x56 = 0x12 -> 0x00011A2C -> 0xFF3FB354/58/5C)
 * via cache-coherent pwrite64(O_RDWR /dev/mem) to the 3-byte direct RAM slot at
 * PA 0x04658920..0x04658922 with hardware echo verification (BNB0/BNB3 +0x2E).
 */

/* Latitude presets: index 0..25 -> -60 deg .. +65 deg in 5-deg steps (default 19 = +35N) */
#define A7R3_ASTRO_LAT_COUNT     26
#define A7R3_ASTRO_LAT_DEF_IDX   19   /* +35 deg N */

/* Pointing azimuth presets: 16 compass points (22.5 deg steps, 0=N, 4=E, 8=S, 12=W) */
#define A7R3_ASTRO_AZ_COUNT      16
#define A7R3_ASTRO_AZ_DEF_IDX    8    /* S (180 deg) */

/* Manual focal length override (0 = Auto live E-Mount PA 0x046117AE, 1..9 = manual mm) */
#define A7R3_ASTRO_FOCAL_COUNT   10
#define A7R3_ASTRO_FOCAL_AUTO    0

/* Stroke mode: 0 = Center (0 -> +1.39 mm, no pre-shift), 1 = Full (-1.39 -> +1.39 mm w/ 2s timer) */
#define A7R3_ASTRO_STROKE_CENTER 0
#define A7R3_ASTRO_STROKE_FULL   1
#define A7R3_ASTRO_STROKE_COUNT  2

/* Axis polarity presets for field verification / inverted rigs */
#define A7R3_ASTRO_POL_STD       0    /* Standard upright */
#define A7R3_ASTRO_POL_INV_H     1    /* Invert horizontal */
#define A7R3_ASTRO_POL_INV_V     2    /* Invert vertical */
#define A7R3_ASTRO_POL_INV_HV    3    /* Invert both H and V */
#define A7R3_ASTRO_POL_SWAP_HV   4    /* Swap H and V */
#define A7R3_ASTRO_POL_COUNT     5

int  a7r3_astrotracer_install(void);
void a7r3_astrotracer_remove(void);
void a7r3_astrotracer_tick(void);
void a7r3_astrotracer_reset(void);

int  a7r3_astrotracer_is_ready(void);

int  a7r3_astrotracer_get_enabled(void);
void a7r3_astrotracer_set_enabled(int on);

int  a7r3_astrotracer_get_lat_idx(void);
void a7r3_astrotracer_set_lat_idx(int idx);

int  a7r3_astrotracer_get_az_idx(void);
void a7r3_astrotracer_set_az_idx(int idx);

int  a7r3_astrotracer_get_roll_en(void);
void a7r3_astrotracer_set_roll_en(int on);

int  a7r3_astrotracer_get_focal_ovr(void);
void a7r3_astrotracer_set_focal_ovr(int idx);

int  a7r3_astrotracer_get_stroke_mode(void);
void a7r3_astrotracer_set_stroke_mode(int mode);

int  a7r3_astrotracer_get_axis_pol(void);
void a7r3_astrotracer_set_axis_pol(int pol);

/* Safe 2-second +-100 count (~+-17.8 um) closed-loop IBIS dry-run check */
void a7r3_astrotracer_run_self_test(void);

/* Live telemetry helpers for dynamic menu status string */
int  a7r3_astrotracer_get_max_sec(void);
int  a7r3_astrotracer_get_alt_deg(void);
int  a7r3_astrotracer_get_eff_focal_mm(void);

#endif /* A7R3_ASTROTRACER_H */
