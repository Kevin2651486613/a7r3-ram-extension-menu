#ifndef A7R3_LAEA5_H
#define A7R3_LAEA5_H

/* Pure-RAM LA-EA5 screwdriver A-mount AF baseline (a7r3_laea5_af.ko).
 * Loads A7R3EXT\LAEA5_AF.KO from the SD card on demand (default OFF).
 * After enabling post-boot, re-seat the LA-EA5 adapter once so the mount
 * handshake executes with the patched handlers. */
int  a7r3_laea5_install(void);
void a7r3_laea5_remove(void);
void a7r3_laea5_reset(void);

int  a7r3_laea5_is_ready(void);
int  a7r3_laea5_get_enabled(void);
void a7r3_laea5_set_enabled(int on);

#endif /* A7R3_LAEA5_H */
