/*
 * sdk/battle_text.h -- lines of a mod's own in the battle's message window,
 * by a name (eidos/tables/battle_text.txt, docs/game-tables.md).
 *
 * Each name becomes a line past the game's in the battle's text, so it goes
 * to every player's screen as the game's own lines do: by its number, and in
 * the language of the one who reads it.
 */
#ifndef BW_PORT_BATTLE_TEXT_H
#define BW_PORT_BATTLE_TEXT_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_BATTLE_TEXT_FIRST 1024       /* the lines' first number: no game has one there */
#define BW_BATTLE_TEXT_MAX   1024

void bw_btx_clear(void);
void bw_btx_load(void);                 /* the mods' files: every name has its number from here on */
void bw_btx_apply(void);                /* the lines are put in the game's text */

/* One line of a file of the mod `root`: 1 it has a text, 0 nothing, -1 with the reason in `why`. */
int  bw_btx_parse_line(const char *text, int root, const char *lang, char *why, int why_size);
void bw_btx_number(void);               /* the names get their numbers, in the order of the alphabet */

/* The number of the mod's text `key` (`n` letters), -1 when it has none. */
int  bw_btx_line(int root, const char *key, size_t n);
/* `300` or `@key` after `start=` and its like, -2 for `-2` (no line): 0, or -1 when it is none of them. */
int  bw_btx_value(const char *s, size_t n, int root, int *out);

#ifdef __cplusplus
}
#endif
#endif
