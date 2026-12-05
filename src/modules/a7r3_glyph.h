#ifndef A7R3_GLYPH_H
#define A7R3_GLYPH_H

/*
 * JIS glyph fallback for the Tab 7 menu text.
 *
 * The menu strings are Simplified Chinese UTF-8 rendered by Sony's system font.
 * Japanese-market bodies (language 日本語) render with a JIS X 0208 font that has
 * no glyphs for Simplified-only characters (单/门/关/闭 ...), which show as boxes.
 * In JIS mode every such character is swapped for its Japanese kanji form
 * (単/門/関/閉 ...), which stays readable for Chinese readers; strings that are
 * already JIS-safe are passed through untouched.
 */

#define A7R3_GLYPH_MODE_GB   0  /* pass strings through unchanged (Chinese font) */
#define A7R3_GLYPH_MODE_JIS  1  /* fold Simplified-only characters to JIS forms */

/* Decide the mode once, before the text hook is installed. */
void a7r3_glyph_init(void);
int  a7r3_glyph_mode(void);

/*
 * Return `utf8` itself, or a converted copy for JIS mode. The copy lives in a
 * per-source-pointer slot, so it stays valid exactly as long as the source
 * string would have; callers must not free or modify it.
 */
const char *a7r3_glyph_adapt(const char *utf8);

#endif /* A7R3_GLYPH_H */
