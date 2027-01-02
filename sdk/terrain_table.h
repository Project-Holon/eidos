/*
 * sdk/terrain_table.h -- the terrains mods make (eidos/tables/terrains.txt,
 * docs/game-tables.md).
 *
 * A terrain of a mod is a name.  The names get the numbers 5 and up when the
 * mods are loaded, in the order of the alphabet, so the two machines of a
 * battle with the same mods agree on them.  sdk/battle_terrain.c runs it.
 */
#ifndef BW_PORT_TERRAIN_TABLE_H
#define BW_PORT_TERRAIN_TABLE_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_TT_FIRST    5                /* eidos's own are 1 to 4 (BW_TERRAIN_*) */
#define BW_TT_LAST     63
#define BW_TT_TYPES    8
#define BW_TT_CODE_MAX 12
#define BW_TT_NAME_MAX 32
#define BW_TT_PRIORITY (1u << 31)       /* `block`: moves of raised priority; the others are 1 << the game's status */

typedef struct BwTerrain {
    char name[BW_TT_NAME_MAX];
    u8   used, all;                     /* all: Pokemon in the air too */
    u8   turns;                         /* 0: until something ends it */
    u8   heal, hurt;                    /* each turn's end, a share of the HP: 16 is 1/16, 0 none */
    u8   n_power, n_taken, n_spare, n_code;
    s8   scroll[2];
    s16  start, end, blocked, hurts;    /* its lines (bank 15), -1 none */
    int  background;                    /* -1 none */
    int  root;                          /* the mod's place in the load order */
    u32  block;
    struct { u8 type; u16 ratio; } power[BW_TT_TYPES], taken[BW_TT_TYPES];      /* in 4096ths */
    u8   spare[BW_TT_TYPES];            /* types it does not hurt */
    u16  code[BW_TT_CODE_MAX];          /* the events its rules answer, event.kind 8 */
} BwTerrain;

void bw_tt_clear(void);
void bw_tt_load(void);
int  bw_tt_parse_line(const char *text, int root, char *why, int why_size);
void bw_tt_number(void);

const BwTerrain *bw_tt_get(int kind);   /* NULL: none of a mod's */
/* The number of a terrain's name, eidos's own (misty, grassy, electric, psychic) and `none` included; -1: no such one. */
int  bw_tt_named(const char *s, size_t n);

#ifdef __cplusplus
}
#endif
#endif
