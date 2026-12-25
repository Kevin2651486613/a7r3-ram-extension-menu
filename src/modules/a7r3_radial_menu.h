#ifndef A7R3_RADIAL_MENU_H
#define A7R3_RADIAL_MENU_H

#define A7R3_RADIAL_SHORTCUT_OFF   0
#define A7R3_RADIAL_SHORTCUT_FN    1
#define A7R3_RADIAL_SHORTCUT_MENU  2
#define A7R3_RADIAL_SHORTCUT_C1    3
#define A7R3_RADIAL_SHORTCUT_C2    4
#define A7R3_RADIAL_SHORTCUT_C3    5
#define A7R3_RADIAL_SHORTCUT_C4         6
#define A7R3_RADIAL_SHORTCUT_JOY_CENTER 7
#define A7R3_RADIAL_SHORTCUT_COUNT      8

/* Assignable radial ring slot actions (8 slots: 0=top clockwise .. 7=top-left) */
enum {
    A7R3_RAD_ACT_NONE = 0,
    A7R3_RAD_ACT_LUT,
    A7R3_RAD_ACT_DEXP,
    A7R3_RAD_ACT_CAL,
    A7R3_RAD_ACT_FB,
    A7R3_RAD_ACT_WAVE,
    A7R3_RAD_ACT_WB,
    A7R3_RAD_ACT_A43,
    A7R3_RAD_ACT_B14,
    A7R3_RAD_ACT_MASK,
    A7R3_RAD_ACT_LEXP,
    A7R3_RAD_ACT_COUNT
};

#define A7R3_RAD_TRIG_KEY_RELEASE 0  /* hold sector & release shortcut key */
#define A7R3_RAD_TRIG_JOY_RELEASE 1  /* release joystick from sector immediately */
#define A7R3_RAD_TRIG_COUNT       2

int  a7r3_radial_menu_install(void);
void a7r3_radial_menu_remove(void);
int  a7r3_radial_menu_is_ready(void);
int  a7r3_radial_menu_is_open(void);
int  a7r3_radial_menu_is_cfg_open(void);

int  a7r3_radial_menu_get_shortcut(void);
void a7r3_radial_menu_set_shortcut(int mode);
int  a7r3_radial_menu_get_trigger(void);
void a7r3_radial_menu_set_trigger(int mode);
int  a7r3_radial_menu_get_slot(int slot);
void a7r3_radial_menu_set_slot(int slot, int act);
void a7r3_radial_menu_request_cfg_open(void);
void a7r3_radial_menu_reset(void);
void a7r3_radial_menu_tick(void);

#endif /* A7R3_RADIAL_MENU_H */
