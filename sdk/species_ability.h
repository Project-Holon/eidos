/*
 * sdk/species_ability.h -- a species' abilities past 255
 * (eidos/tables/species_abilities.txt, docs/game-tables.md).
 */
#ifndef BW_SPECIES_ABILITY_H
#define BW_SPECIES_ABILITY_H

#include "types.h"

/* One line, `<species>[.<form>] = <first> <second> <hidden>`: 0 taken, 1 a
 * blank or a comment, -1 refused with the reason in `why`. */
int  bw_species_ability_line(const char *line, char *why, int why_size);
void bw_species_ability_clear(void);
void bw_species_ability_load(void);     /* every enabled mod's file, a later mod's line winning */

#endif
