#include "a7r3_i18n.h"

#include <limits.h>
#include <stdio.h>
#include <string.h>

static unsigned g_failures;

#define CHECK(expr) do { \
    if (!(expr)) { \
        fprintf(stderr, "FAIL %s:%d: %s\n", __FILE__, __LINE__, #expr); \
        g_failures++; \
    } \
} while (0)

static const char *const g_test_table[A7R3_LANG_COUNT][A7R3_MSG_COUNT] = {
    [A7R3_LANG_ZH] = {
        [MSG_LANG_TITLE] = "中文标题",
        [MSG_LANG_GUIDE] = "中文说明",
        [MSG_LANG_OPT_ZH] = "Count %%: %u",
    },
    [A7R3_LANG_EN] = {
        [MSG_LANG_TITLE] = "English title",
        [MSG_LANG_GUIDE] = "",
        [MSG_LANG_OPT_ZH] = "Count %%: %u",
    },
};

static void test_real_catalogs(void)
{
    char out[64];
    unsigned written;

    CHECK(a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_ZH);
    CHECK(strcmp(a7r3_tr(MSG_LANG_TITLE), "语言 / Language") == 0);

    a7r3_i18n_set_lang((unsigned)A7R3_LANG_EN);
    CHECK(a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);
    CHECK(strcmp(a7r3_tr(MSG_LANG_TITLE), "Language / 语言") == 0);

    written = a7r3_tr_fmt_u(out, (unsigned)sizeof(out), MSG_SFX_SCAN_ROW_ONE, 123u);
    CHECK(strcmp(out, "123 SFX") == 0);
    CHECK(written == (unsigned)strlen(out));

    written = a7r3_tr_fmt_u(out, (unsigned)sizeof(out), MSG_SFX_SCAN_ROW_ONE, UINT_MAX);
    CHECK(strcmp(out, "4294967295 SFX") == 0);
    CHECK(written == (unsigned)strlen(out));

    a7r3_i18n_set_lang((unsigned)A7R3_LANG_ZH);
    written = a7r3_tr_fmt_u(out, (unsigned)sizeof(out), MSG_SFX_SCAN_ROW_ONE, 123u);
    CHECK(strcmp(out, "123 个音效") == 0);
    CHECK(written == (unsigned)strlen(out));
}

static void test_bounds_and_truncation(void)
{
    char tiny[2] = { 'X', 'Y' };
    char short_out[5] = { 'X', 'X', 'X', 'X', 'Y' };
    unsigned written;

    CHECK(a7r3_tr_fmt_u(NULL, 10u, MSG_SFX_SCAN_ROW_ONE, 1u) == 0u);
    CHECK(a7r3_tr_fmt_u(tiny, 0u, MSG_SFX_SCAN_ROW_ONE, 1u) == 0u);
    CHECK(tiny[0] == 'X' && tiny[1] == 'Y');

    written = a7r3_tr_fmt_u(tiny, 1u, MSG_SFX_SCAN_ROW_ONE, 12u);
    CHECK(written == 0u);
    CHECK(tiny[0] == '\0' && tiny[1] == 'Y');

    written = a7r3_tr_fmt_u(short_out, 4u, MSG_SFX_SCAN_ROW_ONE, 123u);
    CHECK(written <= 3u);
    CHECK(short_out[3] == '\0');
    CHECK(short_out[4] == 'Y');
}

static void test_custom_table_fallbacks(void)
{
    char out[32];
    unsigned written;

    a7r3_i18n_test_set_table(g_test_table);
    a7r3_i18n_set_lang((unsigned)A7R3_LANG_EN);

    CHECK(strcmp(a7r3_tr(MSG_LANG_TITLE), "English title") == 0);
    CHECK(strcmp(a7r3_tr(MSG_LANG_GUIDE), "中文说明") == 0);
    CHECK(strcmp(a7r3_tr(MSG_LANG_OPT_EN), "?") == 0);
    CHECK(strcmp(a7r3_tr((enum a7r3_msg_id)A7R3_MSG_COUNT), "?") == 0);

    CHECK(strcmp(a7r3_tr_plural(MSG_LANG_TITLE, MSG_LANG_GUIDE, 1u),
                 "English title") == 0);
    CHECK(strcmp(a7r3_tr_plural(MSG_LANG_TITLE, MSG_LANG_GUIDE, 2u),
                 "中文说明") == 0);

    written = a7r3_tr_fmt_u(out, (unsigned)sizeof(out), MSG_LANG_OPT_ZH, 42u);
    CHECK(strcmp(out, "Count %: 42") == 0);
    CHECK(written == (unsigned)strlen(out));

    a7r3_i18n_set_lang((unsigned)A7R3_LANG_COUNT);
    CHECK(a7r3_i18n_get_lang() == (unsigned)A7R3_LANG_EN);

    a7r3_i18n_test_set_table(NULL);
    a7r3_i18n_set_lang((unsigned)A7R3_LANG_ZH);
    CHECK(strcmp(a7r3_tr(MSG_LANG_TITLE), "语言 / Language") == 0);
}

int main(void)
{
    test_real_catalogs();
    test_bounds_and_truncation();
    test_custom_table_fallbacks();

    if (g_failures != 0u) {
        fprintf(stderr, "%u i18n host test(s) failed\n", g_failures);
        return 1;
    }

    puts("ALL HOST I18N C TESTS PASSED");
    return 0;
}
