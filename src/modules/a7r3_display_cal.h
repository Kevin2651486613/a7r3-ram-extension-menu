#ifndef A7R3_DISPLAY_CAL_H
#define A7R3_DISPLAY_CAL_H

#define A7R3_DCAL_PRESET_STOCK    0
#define A7R3_DCAL_PRESET_DEGREEN  1
#define A7R3_DCAL_PRESET_WARM     2
#define A7R3_DCAL_PRESET_COOL     3
#define A7R3_DCAL_PRESET_VIVID    4
#define A7R3_DCAL_PRESET_CUSTOM   5
#define A7R3_DCAL_PRESET_RED      6
#define A7R3_DCAL_PRESET_COUNT    7

/* Manual parameters, laid out by sidebar page (page size <= 8):
 *   page 0 (basic):  0..6
 *   page 1 (tone):   7..14
 */
#define A7R3_DCAL_PARAM_TEMP      0
#define A7R3_DCAL_PARAM_TINT      1
#define A7R3_DCAL_PARAM_SAT       2
#define A7R3_DCAL_PARAM_HUE       3
#define A7R3_DCAL_PARAM_RGAIN     4
#define A7R3_DCAL_PARAM_GGAIN     5
#define A7R3_DCAL_PARAM_BGAIN     6

#define A7R3_DCAL_PARAM_GAMMA     7
#define A7R3_DCAL_PARAM_CONTRAST  8
#define A7R3_DCAL_PARAM_BRIGHT    9
#define A7R3_DCAL_PARAM_BLACK     10
#define A7R3_DCAL_PARAM_WHITE     11
#define A7R3_DCAL_PARAM_GAMMA_R   12
#define A7R3_DCAL_PARAM_GAMMA_G   13
#define A7R3_DCAL_PARAM_GAMMA_B   14
#define A7R3_DCAL_PARAM_COUNT     15

#define A7R3_DCAL_PAGE_COUNT      2
#define A7R3_DCAL_PARAM_MAX       30
#define A7R3_DCAL_SLIDER_MIN      (-A7R3_DCAL_PARAM_MAX)
#define A7R3_DCAL_SLIDER_MAX      (A7R3_DCAL_PARAM_MAX)
#define A7R3_DCAL_SLIDER_STEPS    21 /* native menu coarse steps: -30..+30 step 3 */
#define A7R3_DCAL_NATIVE_STEP     3

/* Sidebar page indices for request_open_from_menu_page() */
#define A7R3_DCAL_PAGE_BASIC     0
#define A7R3_DCAL_PAGE_TONE      1

#define A7R3_DCAL_SIDE_LEFT       0
#define A7R3_DCAL_SIDE_RIGHT      1
#define A7R3_DCAL_SIDE_COUNT      2

#define A7R3_DCAL_SHORTCUT_OFF    0
#define A7R3_DCAL_SHORTCUT_FN     1
#define A7R3_DCAL_SHORTCUT_MENU   2
#define A7R3_DCAL_SHORTCUT_C1     3
#define A7R3_DCAL_SHORTCUT_C2     4
#define A7R3_DCAL_SHORTCUT_C3     5
#define A7R3_DCAL_SHORTCUT_C4     6
#define A7R3_DCAL_SHORTCUT_COUNT  7

int  a7r3_display_cal_install(void);
void a7r3_display_cal_remove(void);
int  a7r3_display_cal_is_ready(void);
int  a7r3_display_cal_get_preset(void);
void a7r3_display_cal_set_preset(int preset);
int  a7r3_display_cal_get_param(int param);
void a7r3_display_cal_set_param(int param, int val);
void a7r3_display_cal_set_param_noapply(int param, int val);
int  a7r3_display_cal_get_shortcut(void);
void a7r3_display_cal_set_shortcut(int mode);
int  a7r3_display_cal_get_side(void);
void a7r3_display_cal_set_side(int side);
int  a7r3_display_cal_get_s1_exit(void);
void a7r3_display_cal_set_s1_exit(int enable);
void a7r3_display_cal_request_open_from_menu(void);
void a7r3_display_cal_request_open_from_menu_page(int page);
void a7r3_display_cal_view_force_close(int save_cfg);
void a7r3_display_cal_request_save_sd(void);
int  a7r3_display_cal_is_view_open(void);
void a7r3_display_cal_reset(void);
void a7r3_display_cal_tick(void);
void a7r3_display_cal_view_tick(void);

#endif /* A7R3_DISPLAY_CAL_H */