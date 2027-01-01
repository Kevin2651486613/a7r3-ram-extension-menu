#ifndef A7R3_ASPECT43_H
#define A7R3_ASPECT43_H

/* Synthetic UTF-8 string IDs resolved by a7r3_native_tab7.c TextSprite::SetString hook */
#define A7R3_STR_SYN_ASPECT_235_T   0x7f010900u
#define A7R3_STR_SYN_ASPECT_235_G   0x7f010901u
#define A7R3_STR_SYN_SIZE_235_FF_L  0x7f010902u
#define A7R3_STR_SYN_SIZE_235_FF_M  0x7f010903u
#define A7R3_STR_SYN_SIZE_235_FF_S  0x7f010904u
#define A7R3_STR_SYN_SIZE_235_AP_L  0x7f010905u
#define A7R3_STR_SYN_SIZE_235_AP_M  0x7f010906u
#define A7R3_STR_SYN_SIZE_235_AP_S  0x7f010907u

int  a7r3_aspect43_install(void);
void a7r3_aspect43_remove(void);
int  a7r3_aspect43_is_ready(void);
int  a7r3_aspect43_get_enabled(void);
void a7r3_aspect43_set_enabled(int on);
int  a7r3_aspect43_is_11_active(void);
int  a7r3_aspect43_is_235_active(void);
void a7r3_aspect43_reset(void);
void a7r3_aspect43_on_menu_root(void *menu_root);
void a7r3_aspect43_on_popup_open(void *node);
void a7r3_aspect43_ui_pulse(void);
void a7r3_aspect43_tick(void);

#endif /* A7R3_ASPECT43_H */
