/*
 * sdk/battle_terrain.h -- the terrains (Misty, Grassy, Electric, Psychic)
 * and the states of the field a handler line's `while` names
 * (docs/battle-handlers.md).
 *
 * One terrain is up at a time.  It is a field factor of the game's own
 * event list, with handlers of eidos's; the terrain moves
 * (stubs/ov/patch_ov093_hand_waza.c), the ability base start_terrain
 * (patch_ov093_hand_tokusei.c) and battle code (sdk/battle_code.c) all
 * start, read and end it here.
 */
#ifndef BW_PORT_BATTLE_TERRAIN_H
#define BW_PORT_BATTLE_TERRAIN_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The kinds: BW_TERRAIN_* of sdk/mod_api.h (0: no terrain is up). */

/* The terrain that is up, 0 for none; the turns it has left. */
int  bw_bt_kind(void);
int  bw_bt_turns(void);

/*
 * Starts terrain `kind` in the running battle `flow` for `turns` turns with
 * its own numbers: `ratio` (Misty: a Dragon move's damage; the others: the
 * power of a move of their type, in 4096ths) and `hp` (Grassy's heal, a
 * divisor); 0 for any of the three is the terrain's normal value.  Another
 * kind that is up goes.  `pokeId` starts it; `popup` shows that Pokemon's
 * ability pop-up around the line; `move` is the move that starts it, 0 for
 * none (bw_bh_terrain_move names one for the lines then).  The background
 * the view holds meanwhile is the running line's `background` key, or the
 * terrain's move's (docs/battle-handlers.md).
 * 1 when it started, 0 when it was up already (nothing is shown).
 */
int  bw_bt_start(void *flow, int pokeId, int kind, u32 turns, u32 ratio, u32 hp, u32 move, int popup);

/* The background the battle's view holds (sdk/battle_held_bg.h), for the
 * client that shows it: whether the picture `file` of a/0/9/5 is there, the
 * picture shown (-1: the battle's own view), the one up now, and whether the
 * battle stands on the real map.  A program without that view has none. */
int  bw_bt_picture_ready(int file);
void bw_bt_picture_show(int file, int scroll_x, int scroll_y);
int  bw_bt_picture(void);
int  bw_bt_real_map(void);

/* The background of terrain `kind` by its own move's line (its first file of a/0/9/5) and how it moves; -1: it has none. */
int  bw_bt_background(int kind, int *scroll_x, int *scroll_y);

/* Ends the terrain that is up, with its line: 1, or 0 when none is. */
int  bw_bt_end(void *flow);

/* Whether a Pokemon is on the ground, as the terrains count it (not a
 * Flying type, no Levitate, Magnet Rise or Air Balloon, or Gravity). */
int  bw_bt_grounded(void *flow, int pokeId);

/* The weather as the game counts it (Cloud Nine and Air Lock switch it
 * off): 0 none, 1 sun, 2 rain, 3 hail, 4 sand. */
int  bw_bt_weather(void *flow);
/* The turns it has left, 0 for a weather with no end or none. */
int  bw_bt_weather_turns(void *flow);

/* Whether the state `cond` (BW_BH_WHILE_*, sdk/battle_handlers.h) holds now,
 * for a handler that answers battle event `event`. */
int  bw_bt_holds(void *flow, int cond, int event);

/* How many terrain events may run inside one another: a handler that starts
 * a terrain from the event fires it again; past this many the terrain still
 * changes, with no further event until the first one is done. */
#define BW_BT_EVENT_DEPTH 4

/* (no value of a key) */
#define BW_BT_NO_KEY (-0x10000)

#ifdef __cplusplus
}
#endif

#endif
