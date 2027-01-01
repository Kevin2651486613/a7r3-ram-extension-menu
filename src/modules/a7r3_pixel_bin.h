#ifndef A7R3_PIXEL_BIN_H
#define A7R3_PIXEL_BIN_H

/* Pure-RAM 2x2 pixel binning RAW (42.4 MP -> ~10.6 MP) for ILCE-7RM3 v3.10.
 * Hooks ImageBuilder::MakeRawInfoArea (libObj.so + 0x00ca752c) inside im.elf.
 * Default OFF. Reverts immediately when toggled OFF or on reboot. */
int  a7r3_pixel_bin_install(void);
void a7r3_pixel_bin_remove(void);
void a7r3_pixel_bin_reset(void);

int  a7r3_pixel_bin_is_ready(void);
int  a7r3_pixel_bin_get_enabled(void);
void a7r3_pixel_bin_set_enabled(int on);

#endif /* A7R3_PIXEL_BIN_H */
