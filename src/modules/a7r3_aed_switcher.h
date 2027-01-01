#ifndef A7R3_AED_SWITCHER_H
#define A7R3_AED_SWITCHER_H

/* Pure-RAM dynamic sa_aed.bin model switcher for Sony ILCE-7RM3 (v3.10).
 *
 * Slots:
 *   0:      Factory (unmounts bind-mount, restores original human/animal AED)
 *   1..12:  Dynamically discovered *.bin files in SD:\A7R3EXT\MODELS\
 *
 * Safety:
 *   - Pure RAM only (/tmp_bt tmpfs + MS_BIND onto /usr/sabin/sa_aed.bin).
 *   - NEVER writes Flash or /tmp (Flash vfat).
 *   - Stages to /tmp_bt/sa_aed_next.bin, verifies exact size (1,080,708 B) and
 *     trailer sum32LE, then atomically umounts + renames to sa_aed_active.bin +
 *     bind-mounts (always at most 1 active ~1.03 MB file in /tmp_bt).
 */

#define A7R3_AED_MAX_MODELS 12
#define A7R3_AED_SLOT_COUNT (1 + A7R3_AED_MAX_MODELS)

void        a7r3_aed_switcher_install(void);
void        a7r3_aed_switcher_remove(void);
int         a7r3_aed_switcher_scan(void);
int         a7r3_aed_switcher_get_count(void);
const char *a7r3_aed_switcher_get_label(int slot);
int         a7r3_aed_switcher_get_slot(void);
int         a7r3_aed_switcher_set_slot(int slot);

#endif /* A7R3_AED_SWITCHER_H */
