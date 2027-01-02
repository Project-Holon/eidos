/*
 * sdk/battle_code.h -- a mod's own battle code (docs/battle-code.md).
 *
 * The handler table patches (stubs/ov/patch_ov093_hand_tokusei.c,
 * hand_waza.c, hand_item.c) put an id's code rows in its factor's table
 * with bw_bc_rows; the event dispatch (patch_ov093_btl_event.c) names the
 * row it is about to call with bw_bc_dispatch.  The services are the
 * battle_* entries of the mod services table (sdk/mod_state.h).
 */
#ifndef BW_PORT_BATTLE_CODE_H
#define BW_PORT_BATTLE_CODE_H

#include "types.h"
#include "mod_state.h"

#ifdef __cplusplus
extern "C" {
#endif

struct BtlEventFactor;

/* The rows of an id's code part (one per battle event it answers), written
 * to `out` (room for 24 rows of bw_bc_row_size bytes); *count rows.
 * Returns 1 when the id has a code part. */
int  bw_bc_rows(int type, int id, void *out, u32 *count);
u32  bw_bc_row_size(void);

/* A factor with code rows came onto the field (its battle_work starts at 0). */
void bw_bc_factor_added(struct BtlEventFactor *factor);

/* The factor type and the event of the row the dispatch calls next. */
void bw_bc_dispatch(int type, int event);

/* The mod (bw_mod_root_at's index) whose battle code runs, -1 when none. */
int  bw_bc_root(void);

/* Fills the battle_* services. */
void bw_bc_services(BwModServices *s);

/* The services themselves (sdk/mod_state.h's battle_*), for the rules:
 * 0, or -1 when no battle code runs or the call is refused. */
s32 bw_bc_var(u32 key, s32 *out);
s32 bw_bc_var_set(u32 key, s32 value);
s32 bw_bc_var_mul(u32 key, u32 ratio);
s32 bw_bc_mon(u32 battle_id, BwMonRef *out);
s32 bw_bc_banner(u32 battle_id, u32 show);
s32 bw_bc_line(u32 set, u32 line, u32 battle_id);
s32 bw_bc_heal(u32 battle_id, u32 amount);
s32 bw_bc_damage(u32 battle_id, u32 amount);
s32 bw_bc_stat(u32 battle_id, u32 stat, s32 stages);
s32 bw_bc_status(u32 battle_id, u32 status, u32 turns);
s32 bw_bc_cure(u32 battle_id, u32 status);
s32 bw_bc_types(u32 battle_id, u32 type1, u32 type2);
s32 bw_bc_weather(u32 weather, u32 turns);
s32 bw_bc_flinch(u32 battle_id, u32 chance);
s32 bw_bc_counter(u32 battle_id, u32 counter, u32 value);
s32 bw_bc_item(u32 battle_id, u32 item);
s32 bw_bc_work(u32 slot, s32 *out);
s32 bw_bc_work_set(u32 slot, s32 value);
s32 bw_bc_field_add(u32 kind, u32 side, u32 id, const u16 *points, u32 count);
s32 bw_bc_field_remove(u32 kind, u32 side, u32 id);
s32 bw_bc_terrain_get(s32 *terrain, s32 *turns);
s32 bw_bc_weather_get(s32 *weather, s32 *turns);
s32 bw_bc_grounded(u32 battle_id, s32 *out);
s32 bw_bc_bad_poison(u32 battle_id);
s32 bw_bc_terrain_start(u32 terrain, u32 turns, u32 ratio, u32 hp);
s32 bw_bc_terrain_end(void);

/* For sdk/battle_more.c: the battle and the Pokemon of the code that runs
 * (NULL and -1 with none), and a frame for an `if=[...]` that is worked out:
 * 0, or -1 when too many run inside one another. */
struct BtlEventFactor;
void *bw_bc_flow(struct BtlEventFactor **factor);

/* A state of the field whose code is a table's line: added, one of a kind, and ended. */
s32 bw_bc_state_add(void *flow, u32 kind, u32 side, u32 id, int root, const u16 *points, u32 count);
void bw_bc_state_end(u32 kind);
int   bw_bc_owner(void);
int   bw_bc_enter(void *flow, struct BtlEventFactor *factor, int type, int id, int root, u32 owner);
void  bw_bc_leave(void);
void  bw_bc_mon_left(u32 battle_id);    /* it left the field: the effects on it go */

#ifdef __cplusplus
}
#endif

#endif
