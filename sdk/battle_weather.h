/*
 * sdk/battle_weather.h -- the weathers mods make (docs/game-tables.md,
 * weathers.txt).
 *
 * A weather of a mod stands on one of the game's (or on none): the game's
 * own code sees that one, with its ball colours, its heal amounts and its
 * abilities.  What is its own is kept here: whether it hurts, whether only
 * its like takes its place, its lines, and the mod's code that answers the
 * battle's events while it is up.
 *
 * Both the battle's rules and its screen side run here and go by the same
 * command, so the number of the weather travels in the game's own one.
 */
#ifndef BW_PORT_BATTLE_WEATHER_H
#define BW_PORT_BATTLE_WEATHER_H

#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_WEATHER_FIRST 5              /* the game's are 1 sun, 2 rain, 3 hail, 4 sandstorm */
#define BW_WEATHER_LAST  63
#define BW_WEATHER_END   255            /* in the place of a weather's number: a rule ends the one that is up */
#define BW_WEATHER_CODE_MAX 12

#define BW_WEATHER_NAME_MAX 32

typedef struct BwWeather {
    u8  used, base;                     /* the game's weather it counts as, 0 none */
    u8  strong;                         /* only a strong one takes its place */
    u8  hurts;                          /* hail's and sand's damage */
    s16 start, end;                     /* lines of the battle's text (bank 15): -1 the base's own, -2 none */
    int root;                           /* the mod's place in the load order */
    u32 code_n;
    u16 code[BW_WEATHER_CODE_MAX];      /* the events its rules answer, event.kind 7 */
} BwWeather;

void bw_bw_clear(void);
void bw_bw_load(void);
int  bw_bw_parse_line(const char *text, int root, char *why, int why_size);
/* A weather written by a name instead of a number gets a number no mod uses, when every line has been looked at
 * (bw_bw_note_line) and before they are read: the lowest ones, in the order of the alphabet. */
void bw_bw_note_line(const char *text);
void bw_bw_number(void);
/* The number of a weather's name, the game's (sun, rain, hail, sand) and `none` included; -1: no such one. */
int  bw_bw_named(const char *s, size_t n);
const BwWeather *bw_bw_get(u32 id);     /* NULL: none of a mod's */

/* The battle: which weather is up, by its own number (0 none, 1 to 4 the
 * game's).  The rules' side and the screen's each have theirs. */
void bw_bw_battle_begins(void);
u32  bw_bw_now(u32 game);               /* `game`: what the game's own record says */
void bw_bw_set(u32 id);
int  bw_bw_may(u32 id, u32 turns, u32 game, u32 count);         /* 1: it may take the place of the one that is up */
int  bw_bw_hurts(u32 game);
u32  bw_bw_shown(void);
void bw_bw_show(u32 id);

u32  bw_bw_base(u32 id);                /* the game's weather it counts as */
int  bw_bw_line(u32 id, int end, int game);     /* the line it begins or ends with, `game` the game's own; -1 none */
u32  bw_bw_over(u32 id);                /* the screen hears that `id` is over: the number of the one it shows */
void bw_bw_code_start(u32 id, void *flow);      /* its code begins to answer the battle's events */

#ifdef __cplusplus
}
#endif
#endif
