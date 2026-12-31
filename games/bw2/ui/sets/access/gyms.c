/*
 * games/bw2/ui/sets/access/gyms.c -- the machines of this game's Gyms and of the
 * Plasma Frigate, in the place of Black's world_gimmick.c: what the field
 * gimmicks put on the map that the zones' own files do not say.
 *
 * Castelia's cocoons (ov091 gym_insect.c), Driftveil's conveyors and levers
 * (ov096), Mistralton's cannon and wind (ov094), Opelucid's dragon statues
 * (ov099), Humilau's lily pads (ov101), the frigate's floor switches (ov117).
 *
 * A machine that always goes to the same place is a step of a way (wg_carry):
 * the pathfinder rides it.  What another ride changes is not: lead.c works out
 * the order of those.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "world_int.h"
#include "gyms.h"

#define WEAK __attribute__((weak))

extern u32  ZONEDATA_CheckEventFlag(void *ev, s32 flagId) WEAK;
extern void *GAME_DATA_GetFieldSave(const void *gameData) WEAK;
extern s32  *GIMMICK_WORK_GetWork(void *gimmick, u32 id) WEAK;
extern s32   GIMMICK_WORK_GetId(void *gimmick) WEAK;
extern void *ov036_FIELDMAP_GetCommonWork(void *fieldMap, int id) WEAK;
extern void *ov036_FIELDMAP_GetExpObj(void *fieldMap) WEAK;
extern void *ov036_FLD_EXP_OBJ_GetModelStatus(void *expObj, u16 unit, u16 actor) WEAK;
extern int   bw_overlay_is_loaded(u32 id);

static const s8 k_dx[4] = { 0, 0, -1, 1 }, k_dz[4] = { -1, 1, 0, 0 };

/* The save's words of gimmick `id`, when it is the one of this map. */
const u8 *wg_saved(int id)
{
    void *gd = acc_game_data();
    void *g = gd != NULL && GAME_DATA_GetFieldSave != NULL ? GAME_DATA_GetFieldSave(gd) : NULL;

    return g != NULL && GIMMICK_WORK_GetId != NULL && GIMMICK_WORK_GetWork != NULL && GIMMICK_WORK_GetId(g) == id
        ? (const u8 *)GIMMICK_WORK_GetWork(g, (u32)id) : NULL;
}

static AccThing *put(AccThing *out, int *n, int cap, int key, int x, int z, int h, const char *name)
{
    AccThing *t;

    if (*n >= cap) {
        return NULL;
    }
    t = &out[(*n)++];
    memset(t, 0, sizeof *t);
    t->category = ACC_C_SIGN;
    t->key = 0x80000000u | (u32)key;
    t->at.map = wm_map_id();
    t->at.x = (s16)x;
    t->at.z = (s16)z;
    t->at.h = (s16)h;
    t->w = t->d = 1;
    t->faces = t->to_zone = -1;
    t->machine = ACC_MACHINE;
    snprintf(t->name, sizeof t->name, "%s", ui_tr(name));
    return t;
}

/* The height of the floor on a tile, in a room with one floor: the player's own
 * changes on a bridge. */
static int floor_at(int x, int z)
{
    WmHit h;

    return wm_near(x, z, 0, &h) ? wt_height(h.height) : 0;
}

/* ---- Castelia ---------------------------------------------------------------- */

/* gGymInsectRides: where a cocoon hangs open, the way the player steps into it,
 * and where it lets them out (two tiles below the place in the table).  h in map units. */
enum { UPWARD, DOWNWARD, TO_LEADER, WAY_BACK };
static const struct { u8 x, z; s16 h; u8 dir, to; u8 out_x, out_z; s16 out_h; } k_ride[] = {
    { 16, 11, 0, ACC_UP, UPWARD, 16, 13, 160 },         { 16, 11, 160, ACC_UP, DOWNWARD, 16, 13, 0 },
    { 16, 11, 0, ACC_LEFT, UPWARD, 3, 5, 160 },         { 3, 3, 160, ACC_UP, DOWNWARD, 16, 13, 0 },
    { 26, 4, 0, ACC_UP, UPWARD, 25, 17, 320 },          { 25, 15, 320, ACC_UP, DOWNWARD, 26, 6, 0 },
    { 26, 4, 0, ACC_LEFT, UPWARD, 11, 5, 320 },         { 11, 3, 320, ACC_UP, DOWNWARD, 26, 6, 0 },
    { 8, 4, 0, ACC_UP, TO_LEADER, 0, 0, 0 },            { 28, 3, 160, ACC_UP, UPWARD, 20, 7, 320 },
    { 20, 5, 320, ACC_UP, DOWNWARD, 28, 5, 160 },       { 11, 3, 320, ACC_LEFT, DOWNWARD, 4, 16, 320 },
    { 4, 14, 320, ACC_UP, DOWNWARD, 11, 5, 320 },       { 4, 14, 320, ACC_RIGHT, TO_LEADER, 0, 0, 0 }
};
#define RIDES        (int)(sizeof k_ride / sizeof k_ride[0])
#define FLAGGED      8              /* RIDE_OBJECT_0: opened from the other side */
#define FLAG_OPEN    0x109
static const struct { u8 x, z; } k_back[2] = { { 9, 13 }, { 15, 20 } };        /* in the Leader's room, from any side */

int wg_flag(u32 id)
{
    void *ev = wz_event_work();

    return ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, (s32)id) != 0u;
}

static void cocoons(int zone, AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "cocoon, goes up", "cocoon, goes down", "cocoon, to the Leader", "cocoon, the way back" };
    const int count = zone == Z_CASTELIA ? RIDES : 2;
    AccThing *t;
    int i;

    for (i = 0; i < count; i++) {
        if (zone == Z_CASTELIA && i == FLAGGED && !wg_flag(FLAG_OPEN)) {
            continue;
        }
        /* the player stands two tiles from it and pushes on (GYM_INSECT_FindRide); in the Leader's room, one */
        t = zone == Z_CASTELIA ? put(out, n, cap, WG_COCOON + i, k_ride[i].x - k_dx[k_ride[i].dir], k_ride[i].z - k_dz[k_ride[i].dir], k_ride[i].h, name[k_ride[i].to])
                               : put(out, n, cap, WG_COCOON + i, k_back[i].x, k_back[i].z, 0, name[WAY_BACK]);
        if (t != NULL) {
            t->faces = zone == Z_CASTELIA ? k_ride[i].dir ^ 1 : -1;
            t->machine = ACC_MACHINE_RIDE;
        }
    }
}

/* ---- Driftveil ---------------------------------------------------------------- */

/* sPads: the tile before a conveyor, the way it goes, and how far on it lets the player off. */
static const struct { u8 x, z, dir, far; } k_pad[82] = {
    { 6, 8, 1, 9 }, { 6, 17, 0, 9 }, { 16, 8, 1, 9 }, { 16, 17, 0, 9 }, { 26, 8, 1, 9 }, { 26, 17, 0, 9 },
    { 36, 8, 1, 9 }, { 36, 17, 0, 9 }, { 6, 19, 1, 9 }, { 6, 28, 0, 9 }, { 16, 19, 1, 9 }, { 16, 28, 0, 9 },
    { 26, 19, 1, 9 }, { 26, 28, 0, 9 }, { 56, 19, 1, 9 }, { 56, 28, 0, 9 }, { 6, 30, 1, 9 }, { 6, 39, 0, 9 },
    { 26, 30, 1, 9 }, { 26, 39, 0, 9 }, { 56, 30, 1, 9 }, { 56, 39, 0, 9 }, { 16, 41, 1, 9 }, { 16, 50, 0, 9 },
    { 56, 41, 1, 9 }, { 56, 50, 0, 9 }, { 6, 52, 1, 9 }, { 6, 61, 0, 9 }, { 16, 52, 1, 9 }, { 16, 61, 0, 9 },
    { 36, 52, 1, 9 }, { 36, 61, 0, 9 }, { 46, 52, 1, 9 }, { 46, 61, 0, 9 }, { 56, 52, 1, 9 }, { 56, 61, 0, 9 },
    { 8, 7, 3, 6 }, { 14, 7, 2, 6 }, { 38, 7, 3, 6 }, { 44, 7, 2, 6 }, { 48, 7, 3, 6 }, { 54, 7, 2, 6 },
    { 8, 18, 3, 6 }, { 14, 18, 2, 6 }, { 18, 18, 3, 6 }, { 24, 18, 2, 6 }, { 28, 18, 3, 6 }, { 34, 18, 2, 6 },
    { 18, 29, 3, 6 }, { 24, 29, 2, 6 }, { 28, 29, 3, 6 }, { 34, 29, 2, 6 }, { 38, 29, 3, 6 }, { 44, 29, 2, 6 },
    { 48, 29, 3, 6 }, { 54, 29, 2, 6 }, { 38, 40, 3, 6 }, { 44, 40, 2, 6 }, { 8, 51, 3, 6 }, { 14, 51, 2, 6 },
    { 48, 51, 3, 6 }, { 54, 51, 2, 6 }, { 38, 62, 3, 6 }, { 44, 62, 2, 6 }, { 48, 62, 3, 6 }, { 54, 62, 2, 6 },
    { 28, 51, 3, 6 }, { 34, 51, 2, 6 }, { 38, 51, 3, 6 }, { 44, 51, 2, 6 }, { 18, 62, 3, 6 }, { 24, 62, 2, 6 },
    { 28, 62, 3, 6 }, { 34, 62, 2, 6 }, { 36, 19, 1, 20 }, { 36, 39, 0, 20 }, { 46, 19, 1, 20 }, { 46, 39, 0, 20 },
    { 26, 41, 1, 20 }, { 26, 61, 0, 20 }, { 18, 7, 3, 16 }, { 34, 7, 2, 16 }
};
#define ROOM_X(x) (((x) - 1) / 10)
#define ROOM_Z(z) (((z) - 3) / 11)

static int room_of(const AccPlayer *p)
{
    return ROOM_Z(p->at.z) * 8 + ROOM_X(p->at.x);
}

/* The conveyors at the platform the player is on: the hall has eighty. */
static void conveyors(AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "conveyor, goes up", "conveyor, goes down", "conveyor, goes left", "conveyor, goes right" };
    AccPlayer me;
    int i;

    if (!acc_world_player(&me)) {
        return;
    }
    for (i = 0; i < 82; i++) {
        AccThing *t;

        if (ROOM_Z(k_pad[i].z) * 8 + ROOM_X(k_pad[i].x) != room_of(&me)) {
            continue;
        }
        t = put(out, n, cap, WG_CONVEYOR + i, k_pad[i].x + k_dx[k_pad[i].dir], k_pad[i].z + k_dz[k_pad[i].dir], floor_at(k_pad[i].x, k_pad[i].z), name[k_pad[i].dir]);
        if (t != NULL) {
            t->faces = k_pad[i].dir ^ 1;
            t->machine = ACC_MACHINE_RIDE;
        }
    }
}

/* ---- Mistralton ----------------------------------------------------------------- */

/* sMistraltonGrid: the cannon below the Leader's platform shoots who walks into it
 * from there out of the Gym, down to the row of the door. */
enum { CANNON_X = 11, CANNON_Z = 8, CANNON_END = 50 };
/* MistraltonWork (the save gets it on the way out): from the first step in the hall its clock runs, thirty
 * ticks a second; at 60 the wind grows and at 120 it blows the player down to the next wall or person. */
#define WIND_STARTED 0x4u
#define WIND_STEPS   0x8u

int wg_wind_steps(void)
{
    const u8 *s = wg_saved(5) != NULL && bw_overlay_is_loaded(94) && ov036_FIELDMAP_GetCommonWork != NULL ? ov036_FIELDMAP_GetCommonWork(wm_field(), 1) : NULL;

    return s == NULL || rd32(s, WIND_STARTED) == 0u ? -1 : (int)rd16(s, WIND_STEPS);
}

static int wind(void)
{
    const int steps = wg_wind_steps();

    return steps < 0 ? 0 : steps >= 60 ? 2 : 1;
}

static void fans(AccThing *out, int *n, int cap)
{
    static const char *const how[3] = { "still", "weak", "strong, it will soon blow you back" };
    const int h = floor_at(CANNON_X, CANNON_Z - 1);
    AccThing *t = put(out, n, cap, WG_CANNON, CANNON_X, CANNON_Z, h, "cannon, shoots you to the way out");

    if (t != NULL) {
        t->faces = ACC_UP;
        t->machine = ACC_MACHINE_RIDE;
    }
    /* the wind comes from the great fan over the hall: told when it changes */
    t = put(out, n, cap, WG_WIND, CANNON_X, 1, h, "wind");
    if (t != NULL) {
        t->state = ui_tr(how[wind()]);
    }
}

/* ---- Opelucid ------------------------------------------------------------------- */

/* The statue under the player: where its middle is, by tier and column (left, right,
 * middle), and the event works that say where it can go from there.  A step onto the
 * tile of a way starts it. */
int wg_statue(int *tier, int *column, At *middle)
{
    static const At k_middle[4][3] = {
        { { 0, 0, 0 }, { 0, 0, 0 }, { 15, 28, 96 } }, { { 4, 16, 354 }, { 18, 16, 354 }, { 11, 20, 354 } },
        { { 9, 21, 736 }, { 25, 21, 736 }, { 17, 25, 736 } }, { { 0, 0, 0 }, { 0, 0, 0 }, { 15, 21, 912 } }
    };
    const u8 *s = wg_saved(10);

    if (s == NULL || rd8(s, 0) > 2u || rd8(s, 1) > 3u) {
        return 0;
    }
    *column = (int)rd8(s, 0);
    *tier = (int)rd8(s, 1);
    *middle = k_middle[*tier][*column];
    return middle->x != 0;
}

static void statues(AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "dragon statue, goes up", "dragon statue, goes down", "dragon statue, goes left", "dragon statue, goes right" };
    int tier, column, dir;
    At m;
    AccThing *t;

    if (!wg_statue(&tier, &column, &m)) {
        return;
    }
    for (dir = 0; dir < 4; dir++) {
        if (wg_event_work(0x4000u + (u32)dir) == 1 && (t = put(out, n, cap, WG_STATUE + dir, m.x + k_dx[dir], m.z + k_dz[dir], m.h, name[dir])) != NULL) {
            t->step_on = 1;
        }
    }
    if (tier == 0 && wg_event_work(0x40CF) == 1 && (t = put(out, n, cap, WG_STATUE + 4, m.x, m.z, m.h, "floor switch")) != NULL) {
        t->step_on = 1;
    }
}

/* ---- Humilau --------------------------------------------------------------------- */

/* gGymHumilauRides: a push from the tile onto the pad whose middle is two tiles on sends
 * it that way, three tiles less than the length. */
const WgPadRide wg_pad_ride[WG_PAD_RIDES] = {
    { 5, 10, 3, 3 }, { 9, 10, 2, 3 }, { 10, 11, 1, 15 }, { 16, 11, 1, 51 }, { 22, 11, 1, 12 }, { 25, 11, 1, 3 },
    { 25, 15, 0, 3 }, { 5, 19, 3, 6 }, { 12, 19, 2, 6 }, { 7, 21, 0, 12 }, { 8, 22, 3, 15 }, { 24, 22, 2, 15 },
    { 22, 24, 0, 12 }, { 10, 27, 0, 15 }, { 6, 29, 1, 9 }, { 4, 31, 3, 19 }, { 24, 31, 2, 19 }, { 9, 35, 1, 3 },
    { 25, 35, 1, 3 }, { 4, 37, 3, 22 }, { 6, 39, 0, 9 }, { 9, 39, 0, 3 }, { 25, 39, 0, 3 }, { 19, 47, 1, 6 },
    { 25, 47, 1, 3 }, { 14, 49, 3, 12 }, { 25, 51, 0, 3 }, { 19, 54, 0, 6 }, { 13, 56, 1, 6 }, { 25, 56, 1, 3 },
    { 5, 58, 3, 21 }, { 25, 60, 0, 3 }, { 13, 63, 0, 6 }, { 16, 63, 0, 51 }, { 5, 64, 3, 6 }, { 12, 64, 2, 6 },
    { 5, 13, 3, 21 }
};

/* Where the pads are now: the middle of each.  They are models, and only their own
 * records know. */
int wg_pads(At pad[WG_PADS])
{
    void *exp = wm_field() != NULL && bw_overlay_is_loaded(101) && ov036_FIELDMAP_GetCommonWork != NULL && ov036_FIELDMAP_GetExpObj != NULL
                && ov036_FLD_EXP_OBJ_GetModelStatus != NULL && ov036_FIELDMAP_GetCommonWork(wm_field(), 1) != NULL ? ov036_FIELDMAP_GetExpObj(wm_field()) : NULL;
    int i;

    for (i = 0; exp != NULL && i < WG_PADS; i++) {
        const u8 *at = ov036_FLD_EXP_OBJ_GetModelStatus(exp, 0, (u16)i);

        if (at == NULL) {
            return 0;
        }
        pad[i].x = (s16)(rds32(at, 0) >> 16);
        pad[i].z = (s16)(rds32(at, 8) >> 16);
        pad[i].h = 0;
    }
    return exp != NULL;
}

int wg_pad_at(const At pad[WG_PADS], int x, int z)
{
    int i;

    for (i = 0; i < WG_PADS; i++) {
        if (pad[i].x == x && pad[i].z == z) {
            return i;
        }
    }
    return -1;
}

static void lily_pads(AccThing *out, int *n, int cap)
{
    static const char *const name[4] = { "lily pad, goes up", "lily pad, goes down", "lily pad, goes left", "lily pad, goes right" };
    At pad[WG_PADS];
    int i;

    if (!wg_pads(pad)) {
        return;
    }
    for (i = 0; i < WG_PAD_RIDES; i++) {
        const WgPadRide *r = &wg_pad_ride[i];
        AccThing *t = wg_pad_at(pad, r->x + 2 * k_dx[r->dir], r->z + 2 * k_dz[r->dir]) >= 0 ? put(out, n, cap, WG_LILY + i, r->x + k_dx[r->dir], r->z + k_dz[r->dir], floor_at(r->x, r->z), name[r->dir]) : NULL;

        if (t != NULL) {
            t->faces = r->dir ^ 1;
            t->machine = ACC_MACHINE_RIDE;
        }
    }
}

/* ---- the Plasma Frigate ------------------------------------------------------------ */

/* Four floor switches, one pressed at a time, open and close the barriers around them. */
static const struct { u8 x, z; } k_frigate[4] = { { 8, 44 }, { 8, 51 }, { 22, 44 }, { 22, 51 } };

static void frigate(AccThing *out, int *n, int cap)
{
    int i;

    for (i = 0; i < 4; i++) {
        AccThing *t = put(out, n, cap, WG_FRIGATE + i, k_frigate[i].x, k_frigate[i].z, floor_at(k_frigate[i].x, k_frigate[i].z), "floor switch");

        if (t != NULL) {
            t->step_on = 1;
            t->state = ui_tr(wg_event_work(0x4000u + (u32)i) != 0 ? "pressed" : "not pressed");
        }
    }
}

/* ---- all of them ------------------------------------------------------------------- */

int wg_fill(int zone, AccThing *out, int cap)
{
    int n = 0;

    switch (zone) {
    case Z_CASTELIA:
    case Z_CASTELIA_LEADER: cocoons(zone, out, &n, cap); break;
    case Z_DRIFTVEIL:       conveyors(out, &n, cap); break;
    case Z_MISTRALTON:      fans(out, &n, cap); break;
    case Z_OPELUCID:        statues(out, &n, cap); break;
    case Z_HUMILAU:         lily_pads(out, &n, cap); break;
    case Z_FRIGATE:
    case Z_FRIGATE_LATER:   frigate(out, &n, cap); break;
    default: break;
    }
    return n;
}

/* A number that changes when a machine does. */
u32 wg_sum(int zone, int player_z)
{
    AccPlayer me;
    At pad[WG_PADS], m;
    u32 sum = 0;
    int i, tier, column;

    (void)player_z;
    if (zone == Z_CASTELIA) {
        sum = (u32)wg_flag(FLAG_OPEN);
    } else if (zone == Z_DRIFTVEIL) {
        sum = acc_world_player(&me) ? (u32)room_of(&me) + 1u : 0u;
    } else if (zone == Z_MISTRALTON) {
        sum = (u32)wind();
    } else if (zone == Z_HUMILAU && wg_pads(pad)) {
        for (i = 0; i < WG_PADS; i++) {
            sum = sum * 31u + (u32)(pad[i].x * 128 + pad[i].z);
        }
    } else if (zone == Z_OPELUCID || zone == Z_FRIGATE || zone == Z_FRIGATE_LATER) {
        for (i = 0; i < 4; i++) {
            sum = sum * 2u + (u32)(wg_event_work(0x4000u + (u32)i) == 1);
        }
        if (zone == Z_OPELUCID && wg_statue(&tier, &column, &m)) {
            sum = ((sum * 4u + (u32)tier) * 4u + (u32)column) * 4u + (u32)wg_event_work(tier < 3 ? 0x40CFu + (u32)tier : 0x40CFu);
        }
    }
    return sum;
}

/* A floor switch, which works for whoever steps onto it. */
int wg_switch(int zone, int x, int z)
{
    At m;
    int i, tier, column;

    if (zone == Z_FRIGATE || zone == Z_FRIGATE_LATER) {
        for (i = 0; i < 4 && (k_frigate[i].x != x || k_frigate[i].z != z); i++) {
        }
        return i < 4;
    }
    if (zone == Z_OPELUCID) {
        return wg_statue(&tier, &column, &m) && abs(x - m.x) + abs(z - m.z) == 1
            && wg_event_work(z < m.z ? 0x4000u : z > m.z ? 0x4001u : x < m.x ? 0x4002u : 0x4003u) == 1;
    }
    return 0;
}

int wg_carry(int zone, const AccTile *from, int dir, AccTile *to)
{
    int i;

    if (zone == Z_CASTELIA) {
        for (i = 0; i < RIDES; i++) {
            if (k_ride[i].to != TO_LEADER && k_ride[i].dir == dir && from->x == k_ride[i].x - 2 * k_dx[dir] && from->z == k_ride[i].z - 2 * k_dz[dir]
                && abs(from->h - k_ride[i].h) <= ACC_SAME_FLOOR) {
                to->x = k_ride[i].out_x;
                to->z = k_ride[i].out_z;
                to->h = k_ride[i].out_h;
                return 1;
            }
        }
    } else if (zone == Z_DRIFTVEIL) {
        for (i = 0; i < 82; i++) {
            if (k_pad[i].dir == dir && k_pad[i].x == from->x && k_pad[i].z == from->z) {
                to->x = (s16)(from->x + k_pad[i].far * k_dx[dir]);
                to->z = (s16)(from->z + k_pad[i].far * k_dz[dir]);
                return 1;
            }
        }
    } else if (zone == Z_MISTRALTON && from->x + k_dx[dir] == CANNON_X && from->z + k_dz[dir] == CANNON_Z) {
        to->x = CANNON_X;
        to->z = CANNON_END;
        return 1;
    }
    return 0;
}

/* The levers are sign records: the elevator's at the entrance and at the bottom, and those of the
 * lifts, which go up for a look over the hall and come down again (scripts 4 to 7). */
int wg_sign(int zone, unsigned script, int x, int z, int h, AccThing *out)
{
    const char *name = zone == Z_DRIFTVEIL_TOP && script == 1u ? "elevator lever, down"
                       : zone == Z_DRIFTVEIL && script == 8u ? "elevator lever, up"
                       : zone == Z_DRIFTVEIL && script >= 4u && script <= 7u ? "lift, up for a look and down again" : NULL;

    (void)x; (void)z; (void)h;
    memset(out, 0, sizeof *out);
    out->w = 1;
    if (name == NULL) {
        return 0;
    }
    snprintf(out->name, sizeof out->name, "%s", ui_tr(name));
    out->machine = ACC_MACHINE_LEVER;
    out->to_zone = -1;
    return 1;
}
