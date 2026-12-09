#ifndef A7R3_CONFIG_H
#define A7R3_CONFIG_H

/* Load A7R3EXT\CONFIG.CFG (falling back to legacy A7R3EXT\DCAL.CFG) and apply
 * saved parameters in dependency order. Call after all modules and native_tab7 install. */
int  a7r3_config_load_and_apply(void);

/* Periodic worker-thread tick: flushes manual save requests and 1.5s debounced auto-saves. */
void a7r3_config_tick(void);

/* Schedule a debounced auto-save if auto-save is enabled and not currently loading/quitting. */
void a7r3_config_mark_dirty(void);

/* Schedule a debounced save regardless of g_auto_save (used when toggling auto-save itself). */
void a7r3_config_mark_dirty_force(void);

/* Request an immediate async save on the worker thread with toast confirmation. */
void a7r3_config_request_save_now(void);

int  a7r3_config_get_auto_save(void);
void a7r3_config_set_auto_save(int on);

/* Reset config manager defaults (auto-save stays on by default) and mark dirty if enabled. */
void a7r3_config_reset(void);

/* Suppress any further dirty-marking or SD writes during GATE_QUIT teardown. */
void a7r3_config_shutdown(void);

#endif /* A7R3_CONFIG_H */
