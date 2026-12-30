/*
 * games/bw2/game_numbers.h -- sdk/game_numbers.h's numbers for Black 2 and
 * White 2, which are the same in both.
 *
 * 12 more items, and 35 more form records.  The archives of pictures begin
 * their forms later, and the icon archive has one more member at its front.
 */
#ifndef EIDOS_BW2_GAME_NUMBERS_H
#define EIDOS_BW2_GAME_NUMBERS_H

#define GAME_ITEM_LAST     638u
#define GAME_MOVE_LAST     559u
#define GAME_SPECIES_LAST  649u

/* a/0/0/4 has 15065 members: sets 0 to 750, then palettes up to where set
 * 753 would begin. */
#define GAME_FIRST_SLOT    754u

#define GAME_SPRITE_SETS   751u
#define GAME_EGG_SET       683u
#define GAME_FORM_SET      685u
#define GAME_FORM_PALETTES 0x3AB9u
#define GAME_ICON_FIRST    8u
#define GAME_EGG_ROW       685u
#define GAME_FORM_ROW      687u
#define GAME_ICON_ROWS     756u

/* Species 652 to 684 are the actors of Pokestar Studios, 650 and 651 the Egg
 * and the Bad Egg, which have no set: an actor's is two below its number. */
#define GAME_FIRST_ACTOR   652u

#define GAME_STATS_BYTES   0x4Cu
#define GAME_REGIONAL      709u

#define GAME_DEX_ARCHIVE   "a/0/9/7"
#define GAME_FIELD_EFFECTS "a/0/7/4"
#define GAME_DEX_RECORDS   733u

#define GAME_MACHINE_TABLE "sMachineMoves"

#endif
