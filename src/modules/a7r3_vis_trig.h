#ifndef A7R3_VIS_TRIG_H
#define A7R3_VIS_TRIG_H

/*
 * Sony ILCE-7RM3 (A7R3 v3.10) — Pure-RAM Photo-Mode Visual Auto-Trigger
 *
 * Monitors the 160x106 half-resolution photo live-view UYVY luma ring
 * (PA 0x240C5000, read-only) plus 60 Hz Bonobo tripod stillness tracking
 * to automatically fire the shutter on:
 *   - Lightning / Fireworks (4x3 ROI instantaneous luma jump + adaptive MAD)
 *   - Motion / Wildlife (2-consecutive-frame pixel diff, supports both MF and AF-C/AF-S)
 *
 * Zero RAM/CPU/mmap overhead while mode == A7R3_VTRIG_MODE_OFF.
 */

#define A7R3_VTRIG_MODE_OFF    0
#define A7R3_VTRIG_MODE_FLASH  1
#define A7R3_VTRIG_MODE_MOTION 2
#define A7R3_VTRIG_MODE_COUNT  3

#define A7R3_VTRIG_SENS_LOW    0
#define A7R3_VTRIG_SENS_MID    1
#define A7R3_VTRIG_SENS_HIGH   2
#define A7R3_VTRIG_SENS_COUNT  3

#define A7R3_VTRIG_ZONE_FULL   0
#define A7R3_VTRIG_ZONE_CENTER 1
#define A7R3_VTRIG_ZONE_COUNT  2

int  a7r3_vis_trig_install(void);
void a7r3_vis_trig_remove(void);

int  a7r3_vis_trig_is_ready(void);
int  a7r3_vis_trig_get_mode(void);
void a7r3_vis_trig_set_mode(int mode);
int  a7r3_vis_trig_get_sens(void);
void a7r3_vis_trig_set_sens(int sens);
int  a7r3_vis_trig_get_zone(void);
void a7r3_vis_trig_set_zone(int zone);
void a7r3_vis_trig_reset(void);

#endif /* A7R3_VIS_TRIG_H */
