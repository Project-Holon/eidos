/*
 * engine/access/apps_mon.h -- words about a Pokemon, shared by the readers of
 * apps_*.c.
 */
#ifndef EIDOS_ACCESS_APPS_MON_H
#define EIDOS_ACCESS_APPS_MON_H

#include "access.h"

/* A Pokemon's types in the game's words, "Fire" or "Fire and Fighting". */
void app_types(int t1, int t2, char *out, int cap);
/* A species' name, "" when the game has none for it. */
const char *app_species(int species);

/* A box or party Pokemon's record (BoxPokemon), as a list names it: name,
 * species when the nickname hides it, level, gender, item.  `more` adds the
 * types, the ability, the moves and the marks. */
void app_mon_line(AccLine *l, void *box_mon, int more);
/* Its types, "Fire and Fighting type". */
void app_mon_types(AccLine *l, void *box_mon);
const char *app_mark_name(int i);

#endif
