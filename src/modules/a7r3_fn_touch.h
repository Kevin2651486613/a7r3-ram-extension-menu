#ifndef A7R3_FN_TOUCH_H
#define A7R3_FN_TOUCH_H

/* -1: unhandled view; 0: Fn tap ignored; 1: Fn key action sent. */
int a7r3_fn_touch_tap(int x, int y);
void a7r3_fn_touch_reset(void);
void a7r3_fn_touch_refresh(void);
#endif
