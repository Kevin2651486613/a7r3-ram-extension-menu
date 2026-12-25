#ifndef A7R3_WB_EXT_H
#define A7R3_WB_EXT_H

#include <stdint.h>

/* Shutter / Burst / Video AWB Lock trigger modes */
#define A7R3_WBL_OFF      0
#define A7R3_WBL_S1       1   /* lock while S1 half-press is held */
#define A7R3_WBL_S2_BURST 2   /* lock while S2 / burst shutter is held */
#define A7R3_WBL_REC      3   /* lock while Movie REC is active */
#define A7R3_WBL_MANUAL   4   /* permanently locked until turned off */
#define A7R3_WBL_COUNT    5

/* Extended Kelvin bounds (beyond stock 2500K..9900K) */
#define A7R3_WB_KELVIN_MIN 1500
#define A7R3_WB_KELVIN_MAX 15000

/* AWB LPF damping presets (mirrors A7R3_WB_LPF_*) */
#define A7R3_WB_DAMP_STOCK     0
#define A7R3_WB_DAMP_FAST      1
#define A7R3_WB_DAMP_SLOW      2
#define A7R3_WB_DAMP_VERY_SLOW 3
#define A7R3_WB_DAMP_FREEZE    4
#define A7R3_WB_DAMP_COUNT     5

/* Extended WB operating mode */
#define A7R3_WB_EXT_OFF        0  /* stock camera WB (no RTOS hooks active) */
#define A7R3_WB_EXT_MONITOR    1  /* hooks armed, passive telemetry / lock / LPF / flash bias */
#define A7R3_WB_EXT_KELVIN     2  /* extended Kelvin + tint override (1500..15000 K) */
#define A7R3_WB_EXT_RAW_GAIN   3  /* direct raw Rgain/Bgain override (IR / full-spectrum) */
#define A7R3_WB_EXT_BIAS_ONLY  4  /* multiplicative bias stacked onto native AWB (e.g. LUT comp) */

/* Custom WB sampling box geometry (in 640x426 Live-View coordinates) */
struct a7r3_wb_box {
    uint16_t x;
    uint16_t y;
    uint16_t w;
    uint16_t h;
};

/* Snapshot of live WB telemetry + active state */
struct a7r3_wb_info {
    int ready;
    int hooks_state;
    int mode;
    int lock_mode;
    int lock_active;
    int kelvin;
    int tint;              /* -15..+15 (+magenta / -green) */
    uint16_t raw_r;
    uint16_t raw_b;
    uint16_t obs_r;
    uint16_t obs_b;
    uint16_t obs_strb_r;
    uint16_t obs_strb_b;
    uint8_t  obs_strb_amb;
    uint8_t  lpf_mode;
    uint32_t aim_hits;
    uint32_t strb_hits;
    struct a7r3_wb_box box;
};

int  a7r3_wb_ext_install(void);
void a7r3_wb_ext_remove(void);
void a7r3_wb_ext_tick(void);
void a7r3_wb_ext_reset(void);
int  a7r3_wb_ext_is_ready(void);

/* 1. Shutter / Burst / Video AWB Lock */
void a7r3_wb_ext_set_lock_mode(int lock_mode);
int  a7r3_wb_ext_get_lock_mode(void);
void a7r3_wb_ext_set_manual_lock(int locked);

/* 2. Extended Kelvin (1500..15000K) + Tint + Smooth Ramp + Raw R/B Gain */
void a7r3_wb_ext_set_mode(int mode);
int  a7r3_wb_ext_get_mode(void);
void a7r3_wb_ext_set_kelvin(int kelvin, int tint);
void a7r3_wb_ext_ramp_kelvin(int target_kelvin, int target_tint, unsigned duration_ms);
void a7r3_wb_ext_set_raw_gains(uint16_t r_gain, uint16_t b_gain);
void a7r3_wb_ext_set_bias_q10(uint16_t r_scale_q10, uint16_t b_scale_q10);
void a7r3_wb_ext_capture_ref_gain(void);

/* 3. Custom WB movable sampling box (640x426 Live-View UYVY grey-world capture) */
void a7r3_wb_ext_set_box(uint16_t x, uint16_t y, uint16_t w, uint16_t h);
void a7r3_wb_ext_get_box(struct a7r3_wb_box *out);
void a7r3_wb_ext_set_box_overlay(int enable);
int  a7r3_wb_ext_get_box_overlay(void);
int  a7r3_wb_ext_sample_box_apply(int slot_idx); /* computes neutral gains & applies; optional save */

/* Full AWB enhancement floating sidebar panel (Live View) */
void a7r3_wb_ext_request_open_from_menu(void);
int  a7r3_wb_ext_is_view_open(void);
void a7r3_wb_ext_close_view(void);
void a7r3_wb_ext_set_shortcut(int mode); /* 0=Off, 1=Fn, 2=MENU, 3=C1, 4=C2, 5=C3, 6=C4 */
int  a7r3_wb_ext_get_shortcut(void);
void a7r3_wb_ext_set_takeover_wb(int enable);
int  a7r3_wb_ext_get_takeover_wb(void);

/* AWB accuracy suite (White-Patch highlight assist, zone bias, anti-runaway clamp) */
void a7r3_wb_ext_set_wp_assist(int level); /* 0=Off, 1=20%, 2=40% */
int  a7r3_wb_ext_get_wp_assist(void);
void a7r3_wb_ext_set_zone_warm(int pct);   /* -20..+20 */
int  a7r3_wb_ext_get_zone_warm(void);
void a7r3_wb_ext_set_zone_mid_gm(int val); /* -10..+10 */
int  a7r3_wb_ext_get_zone_mid_gm(void);
void a7r3_wb_ext_set_zone_cool(int pct);   /* -20..+20 */
int  a7r3_wb_ext_get_zone_cool(void);
void a7r3_wb_ext_set_awb_clamp(int level); /* 0=Off, 1=Mid, 2=High */
int  a7r3_wb_ext_get_awb_clamp(void);

/* 4. Video / Burst AWB LPF damping speed */
void a7r3_wb_ext_set_damping(int damp_mode);
int  a7r3_wb_ext_get_damping(void);

/* 5. Flash mixed-light WB tuning (StrbPre bias) */
void a7r3_wb_ext_set_flash_bias(int r_pct, int b_pct, int amb_off);
void a7r3_wb_ext_get_flash_bias(int *out_r_pct, int *out_b_pct, int *out_amb_off);

/* Simple getters for UI */
int  a7r3_wb_ext_get_kelvin(void);
int  a7r3_wb_ext_get_tint(void);

/* 6. Unlimited SD card WB presets (A7R3EXT\WB\WB_NNNN.WBP, mmc only) */
int  a7r3_wb_ext_save_preset(int slot_idx);
int  a7r3_wb_ext_load_preset(int slot_idx);

/* Telemetry query */
void a7r3_wb_ext_get_info(struct a7r3_wb_info *out);

#endif /* A7R3_WB_EXT_H */
