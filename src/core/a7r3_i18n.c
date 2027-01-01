#define A7R3_I18N_DEFINE_TABLES 1
#include "a7r3_i18n.h"

/* Only static .bss state in the i18n engine: 4-byte atomic active language. */
static unsigned g_ui_lang = A7R3_LANG_ZH;

#ifdef A7R3_I18N_HOST_TEST
static const char *const (*g_active_tbl)[A7R3_MSG_COUNT] = g_a7r3_i18n_tbl;

void a7r3_i18n_test_set_table(const char *const (*tbl)[A7R3_MSG_COUNT])
{
    g_active_tbl = tbl ? tbl : g_a7r3_i18n_tbl;
}
#define I18N_TBL g_active_tbl
#else
#define I18N_TBL g_a7r3_i18n_tbl
#endif

void a7r3_i18n_set_lang(unsigned lang)
{
    if (lang >= (unsigned)A7R3_LANG_COUNT)
        return;
    __atomic_store_n(&g_ui_lang, lang, __ATOMIC_RELEASE);
}

unsigned a7r3_i18n_get_lang(void)
{
    unsigned lang = __atomic_load_n(&g_ui_lang, __ATOMIC_ACQUIRE);
    if (lang >= (unsigned)A7R3_LANG_COUNT)
        return (unsigned)A7R3_LANG_ZH;
    return lang;
}

static const char *pick_non_empty(unsigned lang, unsigned idx)
{
    const char *s = I18N_TBL[lang][idx];
    if (s && s[0] != '\0')
        return s;
    return (const char *)0;
}

const char *a7r3_tr(enum a7r3_msg_id id)
{
    unsigned idx = (unsigned)id;
    unsigned lang;
    const char *s;

    if (idx >= (unsigned)A7R3_MSG_COUNT)
        return "?";

    lang = a7r3_i18n_get_lang();
    s = pick_non_empty(lang, idx);
    if (s)
        return s;

    if (lang != (unsigned)A7R3_LANG_EN) {
        s = pick_non_empty((unsigned)A7R3_LANG_EN, idx);
        if (s)
            return s;
    }

    if (lang != (unsigned)A7R3_LANG_ZH) {
        s = pick_non_empty((unsigned)A7R3_LANG_ZH, idx);
        if (s)
            return s;
    }

    return "?";
}

const char *a7r3_tr_plural(enum a7r3_msg_id id_one, enum a7r3_msg_id id_other, unsigned n)
{
    return a7r3_tr((n == 1u) ? id_one : id_other);
}

/* Subtraction-based unsigned decimal formatter (no snprintf, no __aeabi_idiv). */
static unsigned append_u32_dec(char *dst, unsigned cap, unsigned pos, unsigned val)
{
    static const unsigned powers[10] = {
        1000000000u, 100000000u, 10000000u, 1000000u, 100000u,
        10000u, 1000u, 100u, 10u, 1u
    };
    unsigned started = 0u;
    unsigned i;

    for (i = 0u; i < 10u; i++) {
        unsigned p = powers[i];
        unsigned digit = 0u;
        while (val >= p) {
            val -= p;
            digit++;
        }
        if (digit != 0u || started || i == 9u) {
            started = 1u;
            if (pos + 1u < cap)
                dst[pos] = (char)('0' + digit);
            if (pos + 1u < cap)
                pos++;
            else
                return pos;
        }
    }
    return pos;
}

unsigned a7r3_tr_fmt_u(char *dst, unsigned cap, enum a7r3_msg_id id, unsigned val)
{
    const char *fmt;
    unsigned pos = 0u;
    unsigned i = 0u;

    if (!dst || cap == 0u)
        return 0u;

    fmt = a7r3_tr(id);
    while (fmt[i] != '\0' && pos + 1u < cap) {
        if (fmt[i] == '%') {
            if (fmt[i + 1u] == '%') {
                dst[pos++] = '%';
                i += 2u;
                continue;
            }
            if (fmt[i + 1u] == 'u') {
                pos = append_u32_dec(dst, cap, pos, val);
                i += 2u;
                continue;
            }
        }
        dst[pos++] = fmt[i++];
    }
    dst[pos] = '\0';
    return pos;
}
