/*
 * engine/ui/ui_lang.h -- the one-screen interface's labels in the game's
 * language (engine/ui/ui_lang.c).
 */
#ifndef EIDOS_UI_LANG_H
#define EIDOS_UI_LANG_H

#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The game's language (src/game/version.h ids: 2 English, 3 French, 4
 * Italian, 5 German, 7 Spanish); anything else is English. */
void ui_lang_set(int game_language);

/* 1: the interface has its words in the game's language (English is one of them). */
int ui_lang_has_words(void);

/* `en` in a mod's words when a mod has it, else in the game's language when
 * the interface's table has it, else `en`.  The kit draws what it is
 * handed: each place that draws an interface label asks for it here, and
 * names, the game's text and a mod's text are drawn as they are. */
const char *ui_tr(const char *en);
/* "Type" as what a key does; ui_tr("Type") is the type of a Pokemon or a move. */
const char *ui_tr_type_key(void);

/* A date as the game writes it in its language: 12/28/2026 in English,
 * 28/12/2026 in French and Italian, 28.12.2026 in German, 28-12-2026 in
 * Spanish.  `pad`: the day and the month always with two digits. */
void ui_date(char *out, size_t n, unsigned year, unsigned month, unsigned day, int pad);
/* The two numbers of a template's date in the order of its language (the
 * templates of ui_trf that have one: "Last saved: %u/%u/20%02u"). */
unsigned ui_date_first(unsigned month, unsigned day);
unsigned ui_date_second(unsigned month, unsigned day);

/* Text a mod puts on the interface (a pop-up, a `show` row, the Tracker) in
 * a mod's words when a mod's ui_text file has it, else as it is: the
 * interface's own table is not asked (docs/mod-ui-text.md). */
const char *ui_tr_mod(const char *text);

/* The kit's text drawing tells this what it draws, for the test switch
 * EIDOS_UI_TEXT_UNTRANSLATED (engine/ui/ui_lang.c). */
void ui_lang_note_drawn(const char *text);

/* A printf template ("PWR %d  ACC %d") in a mod's words or the game's
 * language, to be filled in after: a label built from numbers or names is
 * translated before its values go in.  The translation is taken only when
 * its conversions are the English's, the same kinds in the same order
 * (flags and widths may differ); else the English, so a translator's slip
 * cannot make the program read the wrong value (docs/mod-ui-text.md). */
#if defined(__GNUC__)
const char *ui_trf(const char *fmt) __attribute__((format_arg(1)));
#else
const char *ui_trf(const char *fmt);
#endif

/* A mod's `ui_text` file (docs/mod-ui-text.md): "English = translation"
 * lines; '#' starts a comment.  `owner` names the mod for
 * ui_lang_mod_clear.  Returns the number of pairs taken. */
int ui_lang_mod_add(u32 owner, const char *text, size_t len);

/* Forget one mod's words, or every mod's with UI_LANG_ALL_MODS. */
#define UI_LANG_ALL_MODS 0xFFFFFFFFu
void ui_lang_mod_clear(u32 owner);

#ifdef __cplusplus
}
#endif

#endif
