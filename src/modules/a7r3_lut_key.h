#ifndef A7R3_LUT_KEY_H
#define A7R3_LUT_KEY_H

/*
 * LUT hot key: one physical button (typically a custom key C1-C4 set to "Not set" in the native
 * menu) cycles the creative LUT on each press and shows the style name in a toast.
 *
 * Configured from the host through RAM-only flag files, re-read about once a second so the key can
 * be bound or changed without redeploying (deploy_ram.py / a7r3_addon_console.py --lut-key):
 *   /tmp_bt/addon_lutkey    key code as hex text ("0x7095"); missing / empty / 0 = off
 *   /tmp_bt/addon_keytrace  present = log every physical key as SDK_KEY=<code> ST=<status>
 * The binding never touches Backup or any persistent camera setting.
 */
void a7r3_lut_key_install(void);
void a7r3_lut_key_remove(void);
void a7r3_lut_key_tick(void); /* worker thread */

#endif /* A7R3_LUT_KEY_H */
