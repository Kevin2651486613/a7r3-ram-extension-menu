#ifndef A7R3_KMOD_H
#define A7R3_KMOD_H

/* Loads the card-side kernel module for the custom LUT (a7r3_fl4.ko) once per boot.
 *
 * Order, all from the SD card (A7R3EXT\LUT_PRB.KO and A7R3EXT\FL4.KO, any mounted /dev/mmc drive):
 *   1. a7r3_fl4 already in /proc/modules  -> return 1 (nothing else happens)
 *   2. load the read-only probe (a7r3_lut_probe.ko) from RAM and read the kernel log;
 *      the probe must report "verified X/X sites" (X >= 6, every site matched) with no MISMATCH / unreadable line
 *   3. unload the probe, then load a7r3_fl4.ko
 *
 * Fail closed: any failed check leaves a7r3_fl4 unloaded and returns 0; the LUT page then stays greyed.
 * Must run after a7r3_shutter_sfx_install() (it reads the card) and before a7r3_lut_install(). */
int a7r3_kmod_ensure_fl4(void);

/* Loads the card-side DMA330 helper module (A7R3EXT\A7R3_DMA.KO) into RAM once per boot
 * and creates /tmp_bt/a7r3_dma using the dynamic major parsed from /proc/devices.
 * Returns 1 if ready, 0 on failure (non-fatal for USB bench / INFO). */
int a7r3_kmod_ensure_dma(void);

#endif /* A7R3_KMOD_H */
