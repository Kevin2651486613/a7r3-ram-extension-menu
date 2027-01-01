#ifndef A7R3_I18N_H
#define A7R3_I18N_H

#include "a7r3_i18n_table.h"

/*
 * Runtime i18n engine (Phase 1 core).
 *
 * - Default language is A7R3_LANG_ZH (0) to preserve upstream behavior.
 * - Tables are immutable .rodata; g_ui_lang uses __atomic_* acquire/release.
 * - No mutexes, no blocking calls, no shared mutable format buffers.
 * - Fallback chain: active -> A7R3_LANG_EN -> A7R3_LANG_ZH -> "?".
 * - Never returns NULL.
 */

void a7r3_i18n_set_lang(unsigned lang);
unsigned a7r3_i18n_get_lang(void);

const char *a7r3_tr(enum a7r3_msg_id id);
const char *a7r3_tr_plural(enum a7r3_msg_id id_one, enum a7r3_msg_id id_other, unsigned n);
unsigned a7r3_tr_fmt_u(char *dst, unsigned cap, enum a7r3_msg_id id, unsigned val);

/* Runtime inline bilingual helper for new modules (follows active a7r3_i18n_get_lang()). */
#define A7R3_TR(zh, en) (a7r3_i18n_get_lang() == A7R3_LANG_EN ? (en) : (zh))

#ifdef A7R3_I18N_HOST_TEST
/* Host-test hook to inject a custom table without modifying generated tables. */
void a7r3_i18n_test_set_table(const char *const (*tbl)[A7R3_MSG_COUNT]);
#endif

#endif /* A7R3_I18N_H */
