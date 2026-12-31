/*
 * sdk/party_moves.h -- the field moves a mod lets a Pokemon use without
 * knowing them (move.known, site BW_MOVE_SITE_PARTY_MENU), as entries of the
 * party list's menu.  The game's entry for a field move names one of the
 * Pokemon's four move slots; these name the move, so they have ids of their
 * own and are carried out as the first slot's with another answer.
 */
#ifndef BW_PARTY_MOVES_H
#define BW_PARTY_MOVES_H

#include "types.h"

#define BW_PARTY_MOVES     13       /* the moves POKELIST_GetFieldMoveMenuIndex knows */
#define BW_PARTY_MOVE_ID0  0x40     /* after the game's own ids, before the egg menu's (egg_menu.h) */

/* The entries for `mon` (a party record), `cap` at most: their ids.  Asked
 * each time the menu is made; what was chosen before is forgotten. */
int bw_party_moves(void *mon, u16 *ids, int cap);

/* The move of an entry, 0 when it is not one of these. */
int bw_party_moves_move(int id);

/* The id the menu's choice is carried out with: `id`, or the first move
 * slot's for one of these, whose move then stays chosen. */
int bw_party_moves_chosen(int id);

/* What POKELIST_GetFieldMoveMenuIndex says of the chosen move, 0: none. */
int bw_party_moves_index(void);

#endif
