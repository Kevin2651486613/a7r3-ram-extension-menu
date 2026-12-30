#ifndef A7R3_AED_SWITCHER_H
#define A7R3_AED_SWITCHER_H

/* Pure-RAM sa_aed.bin model switcher for Sony ILCE-7RM3 (v3.10).
 *
 * Slots:
 *   0: Factory (unmounts bind-mount, restores original human/animal AED)
 *   1: Bird-Eye C3b    (SD:\A7R3EXT\MODELS\bird_c3b.bin)
 *   2: Bird-Eye C2c    (SD:\A7R3EXT\MODELS\bird_c2c.bin)
 *   3: Bird-Eye C2_soup(SD:\A7R3EXT\MODELS\bird_c2_soup.bin)
 *
 * Safety:
 *   - Pure RAM only (/tmp_bt tmpfs + MS_BIND onto /usr/sabin/sa_aed.bin).
 *   - NEVER writes Flash or /tmp (Flash vfat).
 *   - Verifies exact size (1,080,708 B) and trailer sum32LE before bind-mount.
 */

#define A7R3_AED_SLOT_COUNT 4

void a7r3_aed_switcher_install(void);
void a7r3_aed_switcher_remove(void);
int  a7r3_aed_switcher_get_slot(void);
int  a7r3_aed_switcher_set_slot(int slot);

#endif /* A7R3_AED_SWITCHER_H */
