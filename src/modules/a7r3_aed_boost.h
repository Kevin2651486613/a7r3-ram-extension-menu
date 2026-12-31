#ifndef A7R3_AED_BOOST_H
#define A7R3_AED_BOOST_H

/* Pure-RAM SA-AED Animal/Bird Eye burst tracking boost (a7r3_aed_boost.ko v3).
 * Loads A7R3EXT\AED_BST.KO from SD (or /tmp_bt/a7r3_aed_boost.ko in RAM-only
 * USB sessions) on demand (default OFF). Applies 6 atomic av-cam.bin .text
 * patches (60Hz 2-ROI 1.5x/2.0x + true Tlow/Thigh hysteresis + 2-frame lock)
 * and cleanly restores stock FW 3.10 bytes when toggled OFF or removed. */
int  a7r3_aed_boost_install(void);
void a7r3_aed_boost_remove(void);
void a7r3_aed_boost_reset(void);

int  a7r3_aed_boost_is_ready(void);
int  a7r3_aed_boost_get_enabled(void);
void a7r3_aed_boost_set_enabled(int on);

#endif /* A7R3_AED_BOOST_H */
