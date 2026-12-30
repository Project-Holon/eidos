/*
 * sdk/game_numbers.h -- how many species, items and moves the game has, and
 * where its archives keep their pictures and tables.
 *
 * The numbers here are Black's and White's.  Another game names a header
 * with its own in EIDOS_GAME_NUMBERS_H (games/).
 */
#ifndef BW_PORT_GAME_NUMBERS_H
#define BW_PORT_GAME_NUMBERS_H

#ifdef EIDOS_GAME_NUMBERS_H
#include EIDOS_GAME_NUMBERS_H
#else

#define GAME_ITEM_LAST     626u
#define GAME_MOVE_LAST     559u
#define GAME_SPECIES_LAST  649u

/* The first number a mod's species or form can have: past the game's stats
 * records, sprites and icons alike.  From here on a slot's sprites are at
 * slot * 20 of a/0/0/4, its icons at slot * 2 + GAME_ICON_FIRST of a/0/0/7
 * and its icon palette in row `slot`. */
#define GAME_FIRST_SLOT    715u

/* The pictures (arm9 pokegra.c, poke_tool_ext.c): sets of 20 sprite members,
 * the Egg's and the first form's set, the first member of the palettes of
 * forms that only change colour, the first icon, and the icon palette
 * table's rows (_IconPaletteTable) of the Egg and of the first form. */
#define GAME_SPRITE_SETS   712u
#define GAME_EGG_SET       650u
#define GAME_FORM_SET      652u
#define GAME_FORM_PALETTES 0x37ADu
#define GAME_ICON_FIRST    7u
#define GAME_EGG_ROW       650u
#define GAME_FORM_ROW      652u
#define GAME_ICON_ROWS     712u

/* a/0/1/6: the bytes of a stats record, the member of the regional Pokedex */
#define GAME_STATS_BYTES   0x3Cu
#define GAME_REGIONAL      668u

/* The Pokedex's archive and its records (sdk/dex_data.c) */
#define GAME_DEX_ARCHIVE   "a/0/9/8"
#define GAME_FIELD_EFFECTS "a/0/7/5"
#define GAME_DEX_RECORDS   727u

/* The name of the table of the moves TMs teach (arm9 file_util.c) */
#define GAME_MACHINE_TABLE "g_0209EAA0"

#endif
#endif
