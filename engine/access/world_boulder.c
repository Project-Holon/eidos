/*
 * engine/access/world_boulder.c -- which way to push a boulder into its hole.
 *
 * A boulder is two tiles wide and deep and is pushed a tile at a time, once
 * somebody has used Strength on this visit.  With all four of its tiles over a hole
 * it falls in and is floor for good (FIELD_PLAYER_GRID_EVENT_StartBoulderDrop).
 * There are two dozen in the game, each a few tiles from a hole of its own.
 *
 * The pushes are searched on the real ground, from where the boulder is now; no
 * place is named here.  Only the first is told: after it the search is made anew,
 * so a wrong push does no harm as long as there is a way at all.
 */
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "nav_int.h"
#include "ui_lang.h"
#include "world_int.h"

#define WEAK __attribute__((weak))

extern u32 ZONEDATA_CheckEventFlag(void *ev, s32 flagId) WEAK;

#define STRENGTH_FLAG 0x964         /* set by the move, cleared on a new map (FIELD_MAP_CHANGE_SetupZone) */
#define SPAN 25                     /* tiles around the boulder that are looked at */
#define TURN 4                      /* a walk round the boulder, in pushes        */

enum { NO, FLOOR, HOLE };

int acc_world_strength_on(void)
{
    void *ev = wz_event_work();

    return ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, STRENGTH_FLAG) != 0u;
}

static int is_boulder(const AccThing *t)
{
    return t->category == ACC_C_OBSTACLE && t->w == 2 && t->d == 2 && (t->at.map & ACC_MAP_CURVED) == 0
        && (t->key & 0xF0000000u) == KEY_PERSON && strcmp(t->name, ui_tr("boulder")) == 0;
}

static int ground(int x, int z, s32 y)
{
    WmHit h;

    if (!wm_near(x, z, y, &h) || h.height - y >= HEIGHT_MAX || y - h.height >= HEIGHT_MAX) {
        return NO;
    }
    return WM_TERRAIN(h.attr) == T_HOLE ? HOLE : wm_blocked(h.attr) || (h.attr & WM_WATER) != 0u ? NO : FLOOR;
}

/* A boulder with its upper left tile there: NO, FLOOR, or HOLE when it falls in. */
static int lies(int x, int z, s32 y)
{
    int i, holes = 0;

    for (i = 0; i < 4; i++) {
        const int g = ground(x + (i & 1), z + (i >> 1), y);

        if (g == NO) {
            return NO;
        }
        holes += g == HOLE;
    }
    return holes == 4 ? HOLE : FLOOR;
}

/* It has fallen in: it is floor, and lower than it was. */
int wb_in_hole(const AccThing *t)
{
    WmHit h;
    int i;

    for (i = 0; i < 4; i++) {
        if (!wm_near(t->at.x + (i & 1), t->at.z + (i >> 1), (s32)t->at.h * 0x1000, &h) || WM_TERRAIN(h.attr) != T_HOLE) {
            return 0;
        }
    }
    return 1;
}

/* Somebody can stand behind it to push it that way. */
static int stands(int x, int z, s32 y, int dir)
{
    const int back = dir ^ 1, bx = wt_dx[back] > 0 ? x + 2 : x + wt_dx[back], bz = wt_dz[back] > 0 ? z + 2 : z + wt_dz[back];
    const int along = dir == ACC_UP || dir == ACC_DOWN;

    return ground(bx, bz, y) == FLOOR || ground(bx + along, bz + !along, y) == FLOOR;
}

static int covers(int x, int z, const AccTile *t)
{
    return t->x >= x && t->x < x + 2 && t->z >= z && t->z < z + 2;
}

/* The pushes that bring `t` into a hole; with `hole` into the one with that tile.
 * `anybody`: by somebody who stands on the right side, wherever the player is.
 * `going`: the way it is being pushed, which stays the next one if it is as good; -1.
 * Their number, turns dearer; 0: none. */
static int plan(const AccThing *t, const AccTile *hole, const AccSearch *reach, int anybody, int going, AccPush *out)
{
    static struct { s16 cost; u8 dir, times, turned; } at[SPAN * SPAN * 4];
    static s16 queue[SPAN * SPAN * 16];
    const int x0 = t->at.x - SPAN / 2, z0 = t->at.z - SPAN / 2;
    const s32 y = (s32)t->at.h * 0x1000;
    int head = 0, tail = 0, i, d, best = -1;

    for (i = 0; i < SPAN * SPAN * 4; i++) {
        at[i].cost = 0x7FFF;
    }
    for (d = -1; head < tail || d < 0; ) {
        const int node = d < 0 ? (SPAN / 2 * SPAN + SPAN / 2) * 4 : queue[head++], first = d < 0;
        const int x = x0 + node / 4 % SPAN, z = z0 + node / 4 / SPAN, was = node & 3;

        d = 0;
        for (i = 0; i < 4; i++) {
            const int nx = x + wt_dx[i], nz = z + wt_dz[i], in = nx > x0 && nx < x0 + SPAN - 1 && nz > z0 && nz < z0 + SPAN - 1;
            const int land = in && stands(x, z, y, i) ? lies(nx, nz, y) : NO, to = ((nz - z0) * SPAN + nx - x0) * 4 + i;
            const int cost = first ? 1 + (going >= 0 && i != going ? TURN : 0) : at[node].cost + 1 + (i != was ? TURN : 0);

            if (land == NO || at[to].cost <= cost || tail >= (int)(sizeof queue / sizeof queue[0])) {
                continue;
            }
            if (first && !anybody) {
                const AccGoal behind = { t->at, 2, 2, i ^ 1, 0, 0 };

                if (reach == NULL || acc_path_reach(reach, &behind) < 0) {
                    continue;
                }
            }
            at[to].cost = (s16)cost;
            at[to].dir = first ? (u8)i : at[node].dir;
            at[to].times = first ? 1u : at[node].times + (i == was && !at[node].turned ? 1u : 0u);
            at[to].turned = !first && (i != was || at[node].turned);
            if (land == HOLE) {
                if ((hole == NULL || covers(nx, nz, hole)) && (best < 0 || cost < at[best].cost)) {
                    best = to;
                }
            } else {
                queue[tail++] = (s16)to;
            }
        }
    }
    if (best < 0) {
        return 0;
    }
    out->boulder = *t;
    out->dir = at[best].dir;
    out->times = at[best].times;
    out->hole = t->at;
    out->hole.x = (s16)(x0 + best / 4 % SPAN);
    out->hole.z = (s16)(z0 + best / 4 / SPAN);
    return at[best].cost;
}

int acc_world_push(const AccSearch *reach, const AccTile *closed, int going, AccPush *out)
{
    const int n = acc_world_things();
    const s32 y = (s32)closed->h * 0x1000;
    const AccTile *hole = ground(closed->x, closed->z, y) == HOLE ? closed : NULL;
    int i, least = 0;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        AccPush push = { { 0 } };
        int cost;

        if (!is_boulder(t) || t->far || wb_in_hole(t)
            || (hole == NULL && !covers(t->at.x, t->at.z, closed))) {
            continue;
        }
        cost = plan(t, hole, reach, 0, going, &push);
        nav_trace("boulder at %d %d h %d for %d %d h %d%s: %d, %s, %d times", t->at.x, t->at.z, t->at.h, closed->x, closed->z, closed->h,
                  hole != NULL ? ", a hole" : "", cost, nav_dir_word(push.dir), push.times);
        if (cost > 0 && (least == 0 || cost < least)) {
            least = cost;
            *out = push;
        }
    }
    return least > 0;
}

/* It is not where the zone's file puts it: the game keeps no other place than the one in a hole. */
static int was_pushed(const AccThing *t)
{
    const WzZone *zone = wz_get((int)(t->key >> 16 & 0xFFFu));
    int i;

    for (i = 0; zone != NULL && i < zone->nnpc; i++) {
        const u8 *npc = zone->npc + i * WZ_NPC;

        if (rd16(npc, 0) == (t->key & 0xFFFFu)) {
            return (int)rds16(npc, 0x1C) != t->at.x || (int)rds16(npc, 0x1E) != t->at.z + t->d - 1;
        }
    }
    return 0;
}

int acc_world_hole(const AccSearch *reach, const AccTile *hole)
{
    const int n = acc_world_things();
    const s32 y = (s32)hole->h * 0x1000;
    const AccTile *into = ground(hole->x, hole->z, y) == HOLE ? hole : NULL;      /* else a tile under the boulder */
    int i, found = ACC_HOLE_NONE;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        AccPush push = { { 0 } };

        if (!is_boulder(t) || t->far || abs(t->at.x - hole->x) > SPAN / 2 || abs(t->at.z - hole->z) > SPAN / 2 || wb_in_hole(t)
            || (into == NULL && !covers(t->at.x, t->at.z, hole))) {
            continue;
        }
        if (plan(t, into, reach, 0, -1, &push) > 0) {
            return ACC_HOLE_HERE;
        }
        if (plan(t, into, reach, 1, -1, &push) > 0) {
            found = ACC_HOLE_FAR;
        } else if (found == ACC_HOLE_NONE && was_pushed(t)) {
            found = ACC_HOLE_STUCK;
        }
    }
    return found;
}
