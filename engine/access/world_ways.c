/*
 * engine/access/world_ways.c -- a way over other floors: which exit to take
 * first when nothing on this map leads to a thing.
 *
 * Caves and towers are puzzles of stairs: down here, along a lower floor and up
 * again behind the wall.  This walks through the doors in the files, floor by
 * floor, the fewest doors first, and gives the first one.  It runs in one go,
 * when the player asks and there is no way: some ten milliseconds.
 * People of other floors are not in anybody's way here; on the player's own map
 * they, and Chargestone Cave's stones, stand where they are now.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nav_int.h"
#include "access.h"
#include "ui_lang.h"
#include "world_map.h"

extern u8 GAME_DATA_GetSeason(const void *gameData) __attribute__((weak));

#define LISTED     256              /* things of a map: more than there ever are */
#define DOORS_MAX  300
#define FLOORS_MAX 48               /* floods, at most                        */
#define TILES_MAX  12000            /* tiles a flood looks at                 */

typedef struct Door { s16 zone, exit, x, y, z; u32 first; } Door;     /* come out at an exit, or fallen to x, z */
static Door g_door[DOORS_MAX];
static int g_ndoor;

/* Exits that were in reach of a flood: coming in there shows nothing new. */
static struct { s16 zone, exit; } g_seen[700];
static int g_nseen;

static void note_seen(int zone, int exit)
{
    if (zone >= 0xC3 && zone <= 0xC5) {
        return;                         /* (Chargestone's stones are back in place then) */
    }
    if (g_nseen < (int)(sizeof g_seen / sizeof g_seen[0])) {
        g_seen[g_nseen].zone = (s16)zone;
        g_seen[g_nseen++].exit = (s16)exit;
    }
}

static int was_seen(int zone, int exit)
{
    int i;

    for (i = 0; i < g_nseen; i++) {
        if (g_seen[i].zone == zone && g_seen[i].exit == exit) {
            return 1;
        }
    }
    return 0;
}

static int g_place;                 /* the player's zone: ways stay inside its place */
static int same_place(int a, int b);
static int is_part(int zone);
static int g_pass;                  /* acc_world_first_exit's try              */
static s32 g_goal_map;

static void add(const WzExit *e, u32 first)
{
    int i;
    Door d;

    if (!same_place(g_place, e->to_zone)
        && (g_pass == 0 || (!ACC_SAME_MAP(wz_map_of(e->to_zone), g_goal_map) && !is_part(e->to_zone)))) {
        return;
    }
    d.zone = (s16)e->to_zone;
    d.exit = (s16)e->to_exit;
    d.x = (s16)e->fall_x;
    d.y = (s16)e->fall_y;
    d.z = (s16)e->fall_z;
    d.first = first;
    for (i = 0; i < g_ndoor; i++) {
        if (g_door[i].zone == d.zone && g_door[i].exit == d.exit && g_door[i].x == d.x && g_door[i].z == d.z) {
            return;
        }
    }
    if (g_ndoor < DOORS_MAX) {
        g_door[g_ndoor++] = d;
    }
}

static void goal_of(const WzExit *e, AccGoal *g)
{
    WmHit h;

    memset(g, 0, sizeof *g);
    if (e->rail) {
        g->at.map = wm_map_id() | ACC_MAP_CURVED;
        g->at.x = (s16)e->x;
        g->at.z = (s16)e->z;
        g->at.h = (s16)e->line;
        g->w = e->w;
        g->d = e->d;
        g->step_on = e->type == 0 || e->type == 5 || e->type == 6 || e->type == 1;
        g->faces = g->step_on && e->type != 1 ? -1 : e->dir < 0 ? -1 : e->dir ^ 1;
        g->exit = 1;
        return;
    }
    g->at.map = wm_map_id();
    g->at.x = (s16)e->x;
    g->at.z = (s16)e->z;
    g->at.h = (s16)(wm_near(e->x, e->z, e->y * 0x1000, &h) ? (h.height + 0x800) >> 12 : e->y);
    g->w = e->w;
    g->d = e->d;
    g->step_on = e->type == 0 || e->type == 5 || e->type == 6 || e->type == 1;
    g->faces = e->type == 0 || e->type == 5 || e->type == 6 || e->dir < 0 ? -1 : e->dir ^ 1;
    g->exit = 1;
}

/* Where one stands after an exit: on it, or beside a door in a wall. */
int ww_arrive(AccSearch *s, const WzExit *e)
{
    static const int dx[5] = { 0, 0, 0, -1, 1 }, dz[5] = { 0, 1, -1, 0, 0 };
    int x, z, k, n = 0;

    for (z = e->z; e->rail && z < e->z + e->d; z++) {
        for (x = e->x; x < e->x + e->w; x++) {
            AccTile at;

            at.map = wm_map_id() | ACC_MAP_CURVED;
            at.x = (s16)x;
            at.z = (s16)z;
            at.h = (s16)e->line;
            n += acc_path_also_from(s, &at);
        }
    }
    for (k = 0; k < 5 && n == 0 && !e->rail; k++) {
        for (z = e->z; z < e->z + e->d; z++) {
            for (x = e->x; x < e->x + e->w; x++) {
                AccTile at;
                WmHit h;

                if (!wm_near(x + dx[k], z + dz[k], e->y * 0x1000, &h) || wm_blocked(h.attr) || abs((h.height >> 12) - e->y) > ACC_SAME_FLOOR) {
                    continue;
                }
                at.map = wm_map_id();
                at.x = (s16)(x + dx[k]);
                at.z = (s16)(z + dz[k]);
                at.h = (s16)((h.height + 0x800) >> 12);
                n += acc_path_also_from(s, &at);
            }
        }
    }
    return n;
}

/* The exits of a flooded map that can be taken: every zone the flood was in. */
static void doors_of(const AccSearch *s, u32 first)
{
    s16 seen[24];
    int n = 0, i, k;

    for (i = 0; i < s->nodes && n < 24; i++) {
        const int zone = (s->node[i].at.map & ACC_MAP_CURVED) != 0 ? wm_off_zone()
                       : s->node[i].at.x < 0 ? -1 : wm_zone_at(s->node[i].at.x, s->node[i].at.z);
        const WzZone *z;

        for (k = 0; k < n && seen[k] != zone; k++) {
        }
        if (zone < 0 || k < n) {
            continue;
        }
        seen[n++] = (s16)zone;
        z = wz_get(zone);
        for (k = 0; wz_index(z, k) >= 0; k++) {
            WzExit e;
            AccGoal g;

            if (!wz_exit(z, wz_index(z, k), &e)) {
                continue;
            }
            goal_of(&e, &g);
            if (acc_path_reach(s, &g) >= 0) {
                note_seen(zone, e.index);
                add(&e, first);
            }
            z = wz_get(zone);           /* (its file may have been let go) */
        }
    }
}

/* From the doors found so far on, floor by floor: what `goal` is reached by. */
static u32 through_doors(const AccGoal *goal, s32 home, int pass)
{
    static AccSearch s;
    static const AccTile nowhere = { -1, 0, 0, 0 };
    const WzZone *z;
    AccGoal want = *goal;
    u32 found = 0;
    int i, floors = 0;

    for (i = 0; i < g_ndoor && found == 0 && floors < FLOORS_MAX; i++) {
        const Door d = g_door[i];
        const s32 map = wz_map_of(d.zone);
        WzExit e;

        if (d.exit >= 0 && was_seen(d.zone, d.exit)) {
            continue;
        }
        if (!is_part(d.zone) && !ACC_SAME_MAP(map, goal->at.map)) {
            continue;                   /* a shop, a room: no way through */
        }
        z = wz_get(d.zone);
        if (d.exit >= 0) {
            if (!wz_arrival(z, d.exit, &e)) {
                continue;
            }
        } else {
            memset(&e, 0, sizeof e);
            e.x = d.x;
            e.y = d.y;
            e.z = d.z;
            e.w = e.d = 1;
        }
        if (!wm_offline(d.zone)) {
            continue;
        }
        floors++;
        acc_world_bodies(d.zone, map == home);
        acc_path_start(&s, &nowhere, ACC_ON_FOOT, NULL, pass == 2 ? ACC_PATH_THROUGH : 0u);
        (void)acc_path_run(&s, 10);
        if (ww_arrive(&s, &e) == 0) {
            continue;
        }
        (void)acc_path_run(&s, TILES_MAX);
        if (ACC_SAME_MAP(map, goal->at.map)) {
            want.at.map = wm_map_id() | (goal->at.map & ACC_MAP_CURVED);
            if (acc_path_reach(&s, &want) >= 0) {
                found = d.first;
                break;
            }
        }
        doors_of(&s, d.first);
        nav_trace("  over zone %d, in by its exit %d: %d tiles, %d doors so far", d.zone, d.exit, s.nodes, g_ndoor);
    }
    return found;
}

/*
 * The first exit (its thing's key) on a way to `goal`, on this map or another,
 * from what `reach` has found here: 0 none.  `pass` 0: inside the place; 1: also
 * through gates and other places in between; 2: also over what a move opens.
 */
u32 acc_world_first_exit(const AccSearch *reach, const AccGoal *goal, int zone, int pass)
{
    static AccSearch all;
    static int steps[LISTED];
    const s32 home = wm_map_id();
    const int things = acc_world_things();
    u32 found = 0;
    int i, last, next;

    if (reach == NULL) {
        return 0;
    }
    g_ndoor = g_nseen = 0;
    g_place = zone;
    g_pass = pass;
    g_goal_map = goal->at.map;
    if (pass == 2) {
        acc_path_start(&all, &reach->from, reach->how, NULL, ACC_PATH_THROUGH);
        (void)acc_path_run(&all, TILES_MAX);
        reach = &all;
    }
    /* the nearest first: of two ways with as many doors the shorter start is taken */
    for (i = 0; i < things && i < LISTED; i++) {
        const AccThing *t = acc_world_thing(i);
        AccGoal g;

        steps[i] = -1;
        if (!acc_is_exit(t) || (t->key & 0xF0000000u) != 0x20000000u) {
            continue;                   /* (a border is on this map) */
        }
        memset(&g, 0, sizeof g);
        g.at = t->at;
        g.w = t->w;
        g.d = t->d;
        g.faces = t->faces;
        g.step_on = t->step_on;
        g.exit = 1;
        steps[i] = acc_path_reach(reach, &g);
    }
    for (last = -1;; last = next) {
        int from = 1 << 30;

        next = 1 << 30;
        for (i = 0; i < things && i < LISTED; i++) {
            if (steps[i] >= 0 && steps[i] * LISTED + i > last && steps[i] * LISTED + i < next) {
                next = steps[i] * LISTED + i;
                from = i;
            }
        }
        if (from == 1 << 30) {
            break;
        }
        {
            const u32 key = acc_world_thing(from)->key;
            WzExit e;

            if (wz_exit(wz_get((int)(key >> 16 & 0xFFFu)), (int)(key & 0xFFFFu), &e)) {
                note_seen((int)(key >> 16 & 0xFFFu), e.index);
                add(&e, key);
            }
        }
    }
    found = through_doors(goal, home, pass);
    acc_world_bodies(-1, 0);
    wm_online();
    return found;
}

/* From where the player stands, on foot and over other floors, with the ground
 * of `season`, all of it from the files. */
static int way_in_season(const AccTile *from, const AccGoal *goal, int zone, int season)
{
    static AccSearch all;
    AccTile at = *from;
    AccGoal want = *goal;
    WmHit h;

    wm_try_season = season;
    if (!wm_offline(zone) || (from->map & ACC_MAP_CURVED) != 0 || !wm_near(from->x, from->z, from->h * 0x1000, &h) || wm_blocked(h.attr)) {
        return 0;
    }
    acc_world_bodies(zone, 0);
    at.map = wm_map_id();
    at.h = (s16)((h.height + 0x800) >> 12);
    acc_path_start(&all, &at, ACC_ON_FOOT, NULL, 0);
    (void)acc_path_run(&all, TILES_MAX);
    want.at.map = wm_map_id() | (goal->at.map & ACC_MAP_CURVED);
    if (acc_path_reach(&all, &want) >= 0) {
        return 1;
    }
    g_ndoor = g_nseen = 0;
    g_place = zone;
    g_pass = 0;
    g_goal_map = goal->at.map;
    doors_of(&all, 1u);
    return through_doors(goal, -1, 0) != 0u;
}

/*
 * Snow lies over ledges and closes the ways of a mine: is this a place one gets
 * to in another season?  Only when the files prove it: from here there is no way
 * now, and in another season there is one.
 */
int acc_world_other_season(const AccTile *from, const AccGoal *goal, int zone)
{
    void *gd = acc_game_data();
    const int now = gd != NULL && GAME_DATA_GetSeason != NULL ? (int)GAME_DATA_GetSeason(gd) & 3 : -1;
    int s, other = 0;

    if (now >= 0 && !way_in_season(from, goal, zone, now)) {
        for (s = 0; s < 4 && !other; s++) {
            other = s != now && way_in_season(from, goal, zone, s);
        }
    }
    wm_try_season = -1;
    acc_world_bodies(-1, 0);
    wm_online();
    return other;
}

/* ---- the other parts of the place the player is in -------------------- */

/*
 * To the player Castelia is one city, to the game a dozen maps.  What the next
 * parts lead to is listed behind the exits of this one: gates, the Pokemon
 * Center, the Gym, the way out of a cave.  Only what has a name of its own, and
 * only inside the place: a part has the same place name as the player's zone.
 */
#define PARTS 64
#define PARTS_DEEP 30              /* doors from here to a part, at most: Relic Castle is a maze of thirty floors */
#define BEYOND 24
static AccThing g_beyond[BEYOND];
static int g_nbeyond;

static int same_place(int a, int b)
{
    char name[64];

    snprintf(name, sizeof name, "%s", acc_world_zone_name(a));
    return name[0] != 0 && strcmp(name, acc_world_zone_name(b)) == 0;
}

/* A part to walk through: more than one way out. */
static int is_part(int zone)
{
    const WzZone *z = wz_get(zone);
    int i, first = -1;

    for (i = 0; wz_index(z, i) >= 0; i++) {
        WzExit e;

        if (!wz_exit(z, wz_index(z, i), &e)) {
            continue;
        }
        if (first >= 0 && e.to_zone != first) {
            return 1;
        }
        first = e.to_zone;
    }
    return 0;
}

static int in_list(const s16 *list, int n, int zone)
{
    int i;

    for (i = 0; i < n && list[i] != zone; i++) {
    }
    return i < n;
}

/* Places the player gets out of by the game's own doing alone: a script or a
 * scene, and no door that could be walked to.  When, in a few words. */
static const char *out_by_the_game(int zone)
{
    switch (zone) {
    case 52:  return "when the ship is back in port";
    case 75: case 76: return "when the battles are over";
    case 78:  return "when the show is over";
    case 137: case 138: case 144: case 145: return "only once you have won or lost here";
    default:  return NULL;
    }
}

void wy_build(int zone)
{
    struct { s16 zone, hops, via[ACC_VIAS]; } part[PARTS];
    s16 here[64], said[BEYOND];
    int n = 0, nhere = 0, nsaid = 0, i, k, m;

    g_nbeyond = 0;
    if (out_by_the_game(zone) != NULL) {
        AccThing *t = &g_beyond[g_nbeyond++];

        memset(t, 0, sizeof *t);
        t->category = ACC_C_DOOR;
        t->key = 0x80000000u | (u32)zone << 16 | 0xFFFFu;
        t->at.map = -1;
        t->w = t->d = 1;
        t->faces = t->to_zone = -1;
        t->nowhere = 1;
        t->state = ui_tr(out_by_the_game(zone));
        snprintf(t->name, sizeof t->name, "%s", ui_tr("way out"));
    }
    part[n].zone = (s16)zone;
    part[n].hops = 0;
    memset(part[n].via, 0xFF, sizeof part[n].via);
    n++;
    if (zone == 97) {
        /* Driftveil's mine: no door, a lever takes one up to the hall */
        part[n].zone = part[n].via[0] = 98;
        part[n].hops = 1;
        part[n].via[1] = part[n].via[2] = part[n].via[3] = -1;
        n++;
    }
    for (i = 0; i < n; i++) {
        for (k = 0; wz_index(wz_get(part[i].zone), k) >= 0; k++) {
            WzExit e;
            AccThing *t;

            if (!wz_exit(wz_get(part[i].zone), wz_index(wz_get(part[i].zone), k), &e) || e.to_zone == zone) {
                continue;
            }
            if (i == 0 && nhere < 64) {
                here[nhere++] = (s16)e.to_zone;
            }
            if (same_place(zone, e.to_zone) && wp_alike(zone, e.to_zone) && is_part(e.to_zone)) {
                for (m = 0; m < n && part[m].zone != e.to_zone; m++) {
                }
                if (m == n && n < PARTS && part[i].hops < PARTS_DEEP) {
                    part[n].zone = (s16)e.to_zone;
                    part[n].hops = (s16)(part[i].hops + 1);
                    memset(part[n].via, 0xFF, sizeof part[n].via);
                    n++;
                }
                if (m < n && part[m].hops == part[i].hops + 1) {
                    /* the first parts that lead there in as few doors */
                    int a, b;

                    for (a = 0; a < ACC_VIAS; a++) {
                        const s16 v = i == 0 ? a == 0 ? (s16)e.to_zone : (s16)-1 : part[i].via[a];

                        for (b = 0; v >= 0 && b < ACC_VIAS && part[m].via[b] >= 0 && part[m].via[b] != v; b++) {
                        }
                        if (v >= 0 && b < ACC_VIAS) {
                            part[m].via[b] = v;
                        }
                    }
                }
                continue;
            }
            if (i == 0 || in_list(here, nhere, e.to_zone) || in_list(said, nsaid, e.to_zone) || g_nbeyond >= BEYOND || !wp_named(part[i].zone, e.to_zone)) {
                continue;               /* it is among this map's own exits, or has no name */
            }
            said[nsaid++] = (s16)e.to_zone;
            t = &g_beyond[g_nbeyond++];
            memset(t, 0, sizeof *t);
            t->category = wp_exit_kind(part[i].zone, e.to_zone);
            t->key = 0x80000000u | (u32)part[i].zone << 16 | (u32)e.index;
            t->at.map = wz_map_of(part[i].zone) | (e.rail ? ACC_MAP_CURVED : 0);
            t->at.x = (s16)e.x;
            t->at.z = (s16)e.z;
            t->at.h = (s16)(e.rail ? e.line : e.y);
            t->w = e.w;
            t->d = e.d;
            t->step_on = e.type == 0 || e.type == 5 || e.type == 6 || e.type == 1;
            t->faces = e.type == 0 || e.type == 5 || e.type == 6 || e.dir < 0 ? -1 : e.dir ^ 1;
            t->to_zone = e.to_zone;
            t->far = 1;
            t->hops = part[i].hops;
            memcpy(t->via, part[i].via, sizeof t->via);
            wz_exit_name(part[i].zone, &e, t->name, (int)sizeof t->name);
        }
    }
}

int wy_count(void)
{
    return g_nbeyond;
}

void wy_thing(int i, AccThing *out)
{
    *out = g_beyond[i];
}
