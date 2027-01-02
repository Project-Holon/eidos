/*
 * sdk/long_name.h -- species names of more than ten letters.
 *
 * The record of a Pokemon holds a name of ten letters, so the name of a mod's
 * species of eleven or twelve is saved without its end.  The game compared the
 * two, found them different and took the Pokemon for nicknamed.  Here such a
 * name counts as the species' own, and where the game asks for the name as a
 * string it gets the whole one.  The record does not change.
 */
#ifndef BW_LONG_NAME_H
#define BW_LONG_NAME_H

#include "types.h"

#define BW_SAVED_NAME 10u               /* the letters the record holds */

/* The species' whole name when it is longer than the record's ten and begins
 * with `saved` (the record's letters): its units with the end mark.  NULL
 * otherwise. */
const u16 *bw_long_name(u32 species, const u16 *saved);
void bw_long_name_clear(void);          /* the mods changed */

#endif
