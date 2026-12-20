#ifndef A7R3_UI_LOCALE_H
#define A7R3_UI_LOCALE_H

#ifndef A7R3_LOCALE_EN
#define A7R3_LOCALE_EN 0
#endif

#if A7R3_LOCALE_EN
#define A7R3_UI_TEXT(zh, en) (en)
#else
#define A7R3_UI_TEXT(zh, en) (zh)
#endif

#endif
