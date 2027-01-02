/*
 * sdk/battle_more.h -- more that a mod's battle code can ask and do
 * (docs/battle-code.md): the kinds of a move, chance, what a Pokemon did this
 * turn, and the game's own battle commands for switching, forms, abilities,
 * stat stages, PP, items, the turn order, and the effects of a side and of the
 * field.
 */
#ifndef BW_BATTLE_MORE_H
#define BW_BATTLE_MORE_H

#include "types.h"

/* The value `name` (a state field of the rules): 1 when it is one of these,
 * with its answer in *rc (0, or -1 when it cannot be told) and *out. */
int bw_bm_ask(const char *name, s32 sub, s32 *out, int *rc);

/* An action by its name in a rule (`battle <name>`), -1 for none, and how many
 * values it takes. */
int bw_bm_verb_by_name(const char *name, u32 *values);

/* The action of that number with its values: 0, or -1
 * when no battle code runs or a value is out of range. */
s32 bw_bm_do(u32 verb, s32 a, s32 b, s32 c);

/* The dispatch of a battle event begins: what the values above remember. */
void bw_bm_watch(void *flow, int event);

/* Whether a rule keeps this Pokemon from picking this move (0: no), the line it gave for it (0 none) and the move the
 * line names; and the flag a rule gives the move that runs: 0 when it gives none. */
int bw_bm_forbids(u32 who, u32 move, int damaging, s32 *line, u32 *named);
int bw_bm_move_flag(u32 move, u32 flag, u32 *value);

/* How a rule says a move meets one type (or, `all`, the whole Pokemon): 1 with the doublings (-3 to 3, 99 no effect),
 * asked once; and whether the move that runs puts its status on any type. */
int bw_bm_matchup(int all, s32 *doublings);
int bw_bm_status_any(void);

/* A Ball that did not hold the Pokemon (`failed_ball`); whether a Pokemon counts as asleep for what asks it inside a
 * handler (`asleep`), and whether its ability cannot be changed or switched off (`ability_lock`): both hold while the code
 * that said so is on the field. */
void bw_bm_ball_failed(u32 ball);

/* A move of this Pokemon missed a target; the weather as the Pokemon the running event is about has it (`weather_for`), from
 * the one that is up; the turns of a terrain it starts (`terrain_turns`), 0 the usual; the damage class a rule gives the
 * move that runs (`move_class`), 0 its own; and the game's table of the effects on the two sides (HAND_SIDE). */
void bw_bm_missed(u32 who);
int  bw_bm_weather_for(int weather);
u32  bw_bm_terrain_turns(u32 who);
u32  bw_bm_move_class(u32 move);
void bw_bm_sides(void *table);
int  bw_bm_asleep(u32 who);
int  bw_bm_ability_locked(u32 who);

/* Whether the `if=[...]` of handler row `row` holds: 1 too when it has none. */
struct BtlEventFactor;
int bw_bm_row_holds(void *flow, struct BtlEventFactor *factor, int type, int id, int row, u32 owner, int event);

/* Opt-in battle formula overrides (default: Gen 5 values): crit ratio (8192 = 2x),
 * paralysis speed percent (25), and per-status (1..5) physical/special damage ratios
 * and end-of-turn chip damage divisors (0 = no chip). */
int bw_bm_formula_get(const char *name, s32 sub, s32 *out, int *rc);
int bw_bm_formula_set(const char *name, s32 sub, s32 value, int *rc);
void bw_bm_formula_reset(void);
u32 bw_bm_crit_ratio(void);
u32 bw_bm_status_damage_ratio(int status, int category);

#endif
