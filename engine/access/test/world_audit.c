/*
 * engine/access/test/world_audit.c -- EIDOS_ACCESS_WORLD=audit: can everything be
 * walked to?  Every zone of the game from its files, with the navigation's own
 * search (nav_path.c), no walking.  Two questions:
 *
 *   zone by zone: from the zone's exits (any of them), is each exit, person,
 *     item and sign reached on foot; or only with somebody or something in the
 *     way, over water, up a waterfall; or not at all?
 *   the whole game: from the player's room through every door, over all maps,
 *     which places are never reached?
 *
 * And EIDOS_ACCESS_WORLD=auditout: can one get out of everywhere again?  From each
 * place the first questions reached (each door one comes in by, each person, item
 * and sign inside), is there a way, over as many floors as it takes, to the open air?
 *
 * "Not at all" is the list to look into: closed by the game, or read wrong.
 * People stand where their zone's file puts them, whatever the story says.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "../nav_path.h"
#include "port.h"
#include "../world_map.h"

#define WEAK __attribute__((weak))

extern u32 ZONEDATA_GetMatrixId(u32 zone) WEAK;
extern u32 ZONEDATA_GetMapType(u32 zone) WEAK;

/* MmdlHeader (world.c) */
#define MH_CODE    0x02u
#define MH_FLAG    0x08u
#define MH_POSTYPE 0x18u
#define MH_X       0x1Cu
#define MH_Z       0x1Eu
#define MH_Y       0x20u

enum { ON_FOOT, PAST_SOMEBODY, BY_WATER, BY_HOLE, BY_FALL, NOT_AT_ALL, WAYS };
static const char *const k_way[WAYS] = { "on foot", "past somebody or something", "over water", "over a hole for a boulder", "by a waterfall", "NOT AT ALL" };

#define TARGETS 400
typedef struct Target { AccGoal goal; int kind; char name[64]; u32 flag; int way, from; } Target;
static Target g_t[TARGETS];
static int g_nt;

static AccSearch g_foot, g_all;
static int g_draw;

/* ---- what there is to reach ---------------------------------------- */

static void targets(int zone)
{
    const int n = acc_world_zone_list(zone);
    const WzZone *z = wz_get(zone);
    int i;

    g_nt = 0;
    for (i = 0; i < n && g_nt < TARGETS; i++) {
        const AccThing *t = acc_world_thing(i);
        Target *a = &g_t[g_nt];

        if (!acc_is_exit(t) && t->category != ACC_C_SIGN) {
            continue;
        }
        memset(a, 0, sizeof *a);
        a->goal.at = t->at;
        a->goal.w = t->w > 0 ? t->w : 1;
        a->goal.d = t->d > 0 ? t->d : 1;
        a->goal.faces = t->faces;
        a->goal.step_on = t->step_on;
        a->goal.exit = acc_is_exit(t) && (t->key & 0xF0000000u) != 0x40000000u;
        a->kind = acc_is_exit(t) ? ACC_C_DOOR : t->category;      /* (the two kinds of exit are one here) */
        a->from = i;
        snprintf(a->name, sizeof a->name, "%.63s", t->name);
        g_nt++;
    }
    for (i = 0; z != NULL && i < z->nnpc && g_nt < TARGETS; i++) {
        const u8 *h = z->npc + i * WZ_NPC;
        Target *a = &g_t[g_nt];
        char name[96];
        WmHit hit;
        int kind;

        if (rd32(h, MH_POSTYPE) != 0u || (kind = wn_object(rd16(h, MH_CODE), name, (int)sizeof name)) == WN_NOTHING) {
            continue;
        }
        memset(a, 0, sizeof *a);
        a->goal.at.map = wm_map_id();
        a->goal.at.x = (s16)rd16(h, MH_X);
        a->goal.at.z = (s16)rd16(h, MH_Z);
        a->goal.at.h = (s16)((wm_near(a->goal.at.x, a->goal.at.z, rds32(h, MH_Y), &hit) ? hit.height : rds32(h, MH_Y)) >> 12);
        a->goal.w = a->goal.d = 1;
        a->goal.faces = -1;
        a->kind = kind == WN_ITEM ? ACC_C_ITEM : kind == WN_TREE || kind == WN_BOULDER ? ACC_C_OBSTACLE : ACC_C_PERSON;
        a->flag = rd16(h, MH_FLAG);
        a->from = -1;
        snprintf(a->name, sizeof a->name, "%.63s", name);
        g_nt++;
    }
}

#define arrive ww_arrive

static void begin(AccSearch *s, unsigned flags)
{
    static const AccTile nowhere = { -1, 0, 0, 0 };

    /* a start that leads nowhere: the real ones are added after it */
    acc_path_start(s, &nowhere, ACC_ON_FOOT, NULL, flags);
    (void)acc_path_run(s, 1000);
}

static void run(AccSearch *s)
{
    while (acc_path_run(s, 1 << 20) == ACC_PATH_BUSY) {
    }
    if (s->state == ACC_PATH_LIMIT) {
        fprintf(stderr, "audit: a search gave up at %d tiles\n", s->nodes);
    }
}

/* ---- what is in the way of the best way -------------------------------- */

static int way_to(const AccGoal *g, int *blocked_x, int *blocked_z)
{
    s32 at;
    int way = PAST_SOMEBODY;

    if (acc_path_reach(&g_foot, g) >= 0) {
        return ON_FOOT;
    }
    if (acc_path_reach(&g_all, g) < 0) {
        return NOT_AT_ALL;
    }
    at = acc_path_reach_node(&g_all, g);
    for (; at >= 0; at = g_all.node[at].parent) {
        const AccPathNode *n = &g_all.node[at];

        if (n->kind == ACC_STEP_NO) {
            way = (n->terrain & ACC_T_FALL) != 0 ? BY_FALL : (n->terrain & ACC_T_HOLE) != 0 && way < BY_FALL ? BY_HOLE : way > BY_WATER ? way : BY_WATER;
        } else if (n->kind == ACC_STEP_BLOCKED) {
            *blocked_x = n->at.x;
            *blocked_z = n->at.z;
        }
    }
    return way;
}

/* ---- zone by zone --------------------------------------------------- */

static const char *const k_cat[ACC_CATEGORIES] = { "exit", "person", "item", "sign", "wild", "obstacle", "place" };

/* EIDOS_ACCESS_WORLD=auditmap: the ground around a thing that is not reached.
 * '.' reached on foot, ':' with help, ',' floor, '#' solid, '~' water, '=' ledge,
 * 'B' a person's or thing's tile, 'E' exit, 'X' it; and each tile's terrain and height. */
static void draw(const Target *t)
{
    static const char digit[] = "0123456789abcdefghijklmnopqrstuvwxyz";
    int x, z, k;

    for (z = t->goal.at.z - 9; z <= t->goal.at.z + 9; z++) {
        char pic[40], high[40], what[80];
        int n = 0;

        for (x = t->goal.at.x - 15; x <= t->goal.at.x + 15; x++, n++) {
            WmHit h;
            u32 bits;
            s32 i;

            what[2 * n] = what[2 * n + 1] = high[n] = pic[n] = ' ';
            if (!wm_near(x, z, t->goal.at.h * 0x1000, &h)) {
                continue;
            }
            bits = wm_terrain_bits(h.attr);
            pic[n] = !wm_present(h.attr) ? ' ' : (bits & ACC_T_LEDGE) != 0u ? '=' : wm_blocked(h.attr) ? '#' : (bits & ACC_T_WATER) != 0u ? '~' : ',';
            if (wm_present(h.attr)) {
                const int steps = (h.height >> 12) / 8 + 10;

                high[n] = steps >= 0 && steps < 36 ? digit[steps] : '?';
                what[2 * n] = digit[WM_TERRAIN(h.attr) >> 4 & 15];
                what[2 * n + 1] = digit[WM_TERRAIN(h.attr) & 15];
            }
            for (i = 0; i < g_all.nodes; i++) {
                if (g_all.node[i].at.x == x && g_all.node[i].at.z == z && pic[n] != '~') {
                    pic[n] = ':';
                }
            }
            for (i = 0; i < g_foot.nodes; i++) {
                if (g_foot.node[i].at.x == x && g_foot.node[i].at.z == z) {
                    pic[n] = '.';
                }
            }
            for (k = 0; k < g_nt; k++) {
                const AccGoal *g = &g_t[k].goal;

                if (x >= g->at.x && x < g->at.x + g->w && z >= g->at.z && z < g->at.z + g->d) {
                    pic[n] = g_t[k].kind == ACC_C_DOOR ? 'E' : g_t[k].kind == ACC_C_SIGN ? 'S' : 'B';
                }
            }
            if (x == t->goal.at.x && z == t->goal.at.z) {
                pic[n] = 'X';
            }
        }
        fprintf(stderr, "audit: %4d |%.*s| |%.*s| |%.*s|\n", z, n, pic, n, high, 2 * n, what);
    }
}

/* What lies round a thing that is not reached: how far one can walk from it,
 * the exits there, and the kinds of ground at the edge with the first place of each. */
static void around(const Target *t)
{
    static AccSearch s;
    static const int dx[4] = { 0, 0, -1, 1 }, dz[4] = { -1, 1, 0, 0 };
    WmHit h;
    AccTile from = t->goal.at;
    u16 seen[64];
    int i, k, n = 0, dir, reached = 0;

    for (k = 0; k < 5; k++) {
        from.x = (s16)(t->goal.at.x + (k > 0 ? dx[k - 1] : 0));
        from.z = (s16)(t->goal.at.z + (k > 0 ? dz[k - 1] : 0));
        if (wm_near(from.x, from.z, t->goal.at.h * 0x1000, &h) && !wm_blocked(h.attr)) {
            break;
        }
    }
    if (k == 5) {
        fprintf(stderr, "audit:     no floor beside it\n");
        return;
    }
    from.h = (s16)((h.height + 0x800) >> 12);
    acc_path_start(&s, &from, ACC_ON_FOOT, NULL, ACC_PATH_THROUGH);
    while (acc_path_run(&s, 1 << 20) == ACC_PATH_BUSY) {
    }
    fprintf(stderr, "audit:     from it %d tiles;", s.nodes);
    for (i = 0; i < s.nodes; i++) {
        const AccTile *at = &s.node[i].at;

        for (k = 0; k < g_all.nodes && !reached; k++) {
            reached = memcmp(&g_all.node[k].at, at, sizeof *at) == 0;
            if (reached) {
                fprintf(stderr, " comes to reached ground at (%d, %d)", at->x, at->z);
            }
        }
        for (dir = 0; dir < 4; dir++) {
            u32 ter;

            if (!wm_near(at->x + dx[dir], at->z + dz[dir], at->h * 0x1000, &h) || !wm_blocked(h.attr) || (ter = WM_TERRAIN(h.attr)) <= 3u || ter == 0xFFu) {
                continue;
            }
            for (k = 0; k < n && seen[k] != ter; k++) {
            }
            if (k == n && n < 64) {
                seen[n++] = (u16)ter;
                fprintf(stderr, " edge %02x (%d, %d)", (unsigned)ter, at->x + dx[dir], at->z + dz[dir]);
            }
        }
    }
    for (k = 0; k < g_nt; k++) {
        if (g_t[k].kind == ACC_C_DOOR && acc_path_reach(&s, &g_t[k].goal) >= 0) {
            fprintf(stderr, " exit \"%s\"", g_t[k].name);
        }
    }
    fprintf(stderr, "\n");
}

static void one_zone(int zone, int total[ACC_CATEGORIES][WAYS])
{
    const WzZone *z = wz_get(zone);
    int i, k, starts = 0, seen[WAYS] = { 0 };
    int apart = 0, pairs = 0;

    targets(zone);
    begin(&g_foot, 0);
    begin(&g_all, ACC_PATH_THROUGH);
    for (i = 0; z != NULL && i < z->ncon; i++) {
        WzExit e;

        if (wz_arrival(z, i, &e)) {
            starts += arrive(&g_foot, &e) > 0;
            (void)arrive(&g_all, &e);
        }
    }
    for (i = 0; i < g_nt; i++) {
        if (g_t[i].kind == ACC_C_DOOR && !g_t[i].goal.exit) {
            starts += acc_path_also_from(&g_foot, &g_t[i].goal.at);     /* over a border */
            (void)acc_path_also_from(&g_all, &g_t[i].goal.at);
        }
    }
    if (g_foot.nodes > 1) {
        fprintf(stderr, "audit: warp \"%d %d %d %d 1\"\n", zone, g_foot.node[1].at.x * 16 + 8, g_foot.node[1].at.h, g_foot.node[1].at.z * 16 + 8);
    }
    run(&g_foot);
    run(&g_all);
    for (i = 0; i < g_nt; i++) {
        Target *t = &g_t[i];
        int bx = -1, bz = -1;

        t->way = way_to(&t->goal, &bx, &bz);
        seen[t->way]++;
        total[t->kind][t->way]++;
        if (t->way == NOT_AT_ALL || t->way == PAST_SOMEBODY) {
            fprintf(stderr, "audit:   %s: %s \"%s\" (%d, %d) h %d side %d%s", k_way[t->way], k_cat[t->kind], t->name, t->goal.at.x,
                    t->goal.at.z, t->goal.at.h, t->goal.faces, t->goal.step_on ? " on" : "");
            if (t->flag != 0u) {
                fprintf(stderr, " flag %u", (unsigned)t->flag);
            }
            for (k = 0; bx >= 0 && k < g_nt; k++) {
                if (g_t[k].goal.at.x == bx && g_t[k].goal.at.z == bz && g_t[k].kind != ACC_C_DOOR) {
                    fprintf(stderr, " behind %s \"%s\" (%d, %d)", k_cat[g_t[k].kind], g_t[k].name, bx, bz);
                    break;
                }
            }
            fprintf(stderr, "\n");
            if (t->way == NOT_AT_ALL && (t->goal.at.map & ACC_MAP_CURVED) == 0) {
                around(t);
            }
            if (t->way == NOT_AT_ALL && g_draw) {
                draw(t);
            }
        }
    }
    /* from each exit alone: which other exits? */
    for (i = 0; z != NULL && i < z->ncon; i++) {
        WzExit e;

        if (!wz_arrival(z, i, &e)) {
            continue;
        }
        begin(&g_all, ACC_PATH_THROUGH);
        if (arrive(&g_all, &e) == 0) {
            {
                fprintf(stderr, "audit:   nowhere to stand at exit %d (%d, %d) h %d type %d dir %d to %d%s\n", i, e.x, e.z, e.y, e.type,
                        e.dir, e.to_zone, wz_exit(z, i, &e) ? "" : " (closed)");
            }
            continue;
        }
        run(&g_all);
        for (k = 0; k < g_nt; k++) {
            if (g_t[k].kind == ACC_C_DOOR) {
                pairs++;
                apart += acc_path_reach(&g_all, &g_t[k].goal) < 0;
            }
        }
    }
    fprintf(stderr, "audit: zone %d \"%s\" type %u: %d starts, %d things: %d on foot, %d past somebody, %d over water, %d over a hole, %d by a waterfall, %d not at all; %d of %d ways between exits closed\n",
            zone, acc_world_place(zone), ZONEDATA_GetMapType != NULL ? (unsigned)ZONEDATA_GetMapType((u32)zone) : 0u, starts, g_nt,
            seen[0], seen[1], seen[2], seen[3], seen[4], seen[5], apart, pairs);
}

/* ---- the whole game --------------------------------------------------- */

#define ZONES_MAX 700
#define SEEDS 3000
static struct { s16 zone, exit; } g_seed[SEEDS];
static int g_nseed;
static u8 g_been[ZONES_MAX], g_dirty[ZONES_MAX];
static s32 g_mapof[ZONES_MAX];

static struct { s16 zone, x, y, z; } g_fall[64];
static int g_nfall;

static void seed_fall(const WzExit *e)
{
    int i;

    for (i = 0; i < g_nfall; i++) {
        if (g_fall[i].zone == e->to_zone && g_fall[i].x == e->fall_x && g_fall[i].z == e->fall_z) {
            return;
        }
    }
    if (g_nfall < 64) {
        g_fall[g_nfall].zone = (s16)e->to_zone;
        g_fall[g_nfall].x = (s16)e->fall_x;
        g_fall[g_nfall].y = (s16)e->fall_y;
        g_fall[g_nfall++].z = (s16)e->fall_z;
        g_dirty[e->to_zone] = 1;
    }
}

static void seed(int zone, int exit)
{
    int i;

    for (i = 0; i < g_nseed; i++) {
        if (g_seed[i].zone == zone && g_seed[i].exit == exit) {
            return;
        }
    }
    if (g_nseed < SEEDS && zone >= 0 && zone < ZONES_MAX) {
        g_seed[g_nseed].zone = (s16)zone;
        g_seed[g_nseed++].exit = (s16)exit;
        g_dirty[zone] = 1;
    }
}

/* Every zone on the map of `first`: goes in at all its known starts, out at
 * every exit that is reached. */
static void one_map(int first, int zones, int say)
{
    int zone, i;

    if (!wm_offline(first)) {
        return;
    }
    begin(&g_all, ACC_PATH_THROUGH);
    for (i = 0; i < g_nseed; i++) {
        WzExit e;

        if (g_mapof[g_seed[i].zone] == g_mapof[first] && wz_arrival(wz_get(g_seed[i].zone), g_seed[i].exit, &e)) {
            (void)arrive(&g_all, &e);
        }
    }
    for (i = 0; i < g_nfall; i++) {
        WzExit e;

        if (g_mapof[g_fall[i].zone] == g_mapof[first]) {
            memset(&e, 0, sizeof e);
            e.x = g_fall[i].x;
            e.y = g_fall[i].y;
            e.z = g_fall[i].z;
            e.w = e.d = 1;
            (void)arrive(&g_all, &e);
        }
    }
    run(&g_all);
    for (zone = 0; zone < zones; zone++) {
        const WzZone *z;

        if (g_mapof[zone] != g_mapof[first]) {
            continue;
        }
        g_dirty[zone] = 0;
        targets(zone);
        z = wz_get(zone);
        for (i = 0; i < g_nt; i++) {
            const AccThing *t = g_t[i].from >= 0 ? acc_world_thing(g_t[i].from) : NULL;
            const int there = acc_path_reach(&g_all, &g_t[i].goal) >= 0;
            WzExit e;

            if (there) {
                g_been[zone] = 1;
                if (g_t[i].goal.exit && t != NULL && wz_exit(z, (int)(t->key & 0xFFFFu), &e)) {
                    if (e.index >= WZ_FALL) {
                        seed_fall(&e);
                    } else {
                        seed(e.to_zone, e.to_exit);
                    }
                }
            } else if (say && g_been[zone]) {
                fprintf(stderr, "audit: never: zone %d \"%s\" %s \"%s\" (%d, %d) flag %u\n", zone, acc_world_place(zone), k_cat[g_t[i].kind],
                        g_t[i].name, g_t[i].goal.at.x, g_t[i].goal.at.z, (unsigned)g_t[i].flag);
            }
        }
    }
}

static void whole_game(int zones)
{
    int zone, again = 1, round = 0, lost = 0;

    for (zone = 0; zone < zones && zone < ZONES_MAX; zone++) {
        g_mapof[zone] = wz_map_of(zone);
    }
    seed(391, 0);                       /* the player's room */
    while (again && round++ < 200) {
        again = 0;
        for (zone = 0; zone < zones; zone++) {
            if (g_dirty[zone]) {
                again = 1;
                one_map(zone, zones, 0);
            }
        }
    }
    for (zone = 0; zone < zones; zone++) {
        int k;

        for (k = 0; k < zone && g_mapof[k] != g_mapof[zone]; k++) {
        }
        if (k == zone) {
            one_map(zone, zones, 1);
        }
    }
    for (zone = 0; zone < zones; zone++) {
        if (!g_been[zone]) {
            lost++;
            fprintf(stderr, "audit: zone never reached: %d \"%s\"\n", zone, acc_world_place(zone));
        }
    }
    fprintf(stderr, "audit: the whole game: %d of %d zones reached, %d exits taken\n", zones - lost, zones, g_nseed);
}

/* EIDOS_ACCESS_WORLD=map161: one zone's ground whole.  '1', '2' ..: reached from
 * exit 0, 1 .. alone, the first that does it (help counted); the rest as in draw(). */
void acc_world_map(int zone)
{
    static char (*pic)[1024], (*ter)[2048];
    static const char digit[] = "0123456789abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ";
    const WzZone *z;
    int w, d, x, y, i, x0 = 1023, x1 = 0;

    if (pic == NULL) {
        pic = malloc(1024 * sizeof *pic);
        ter = malloc(1024 * sizeof *ter);
    }
    if (pic == NULL || ter == NULL || !wm_offline(zone)) {
        return;
    }
    targets(zone);
    z = wz_get(zone);
    wm_size(&w, &d);
    for (y = 0; y < d && y < 1024; y++) {
        for (x = 0; x < w && x < 1024; x++) {
            WmHit h[16];
            const int n = wm_zone_at(x, y) == zone ? wm_hits(x, y, h) : 0;
            u32 bits;

            pic[y][x] = ' ';
            ter[y][2 * x] = ter[y][2 * x + 1] = ' ';
            for (i = 0; i < n && !wm_present(h[i].attr); i++) {
            }
            if (i == n) {
                continue;
            }
            x0 = x < x0 ? x : x0;
            x1 = x > x1 ? x : x1;
            bits = wm_terrain_bits(h[i].attr);
            pic[y][x] = WM_TERRAIN(h[i].attr) == 0x32u ? '%' : (bits & ACC_T_LEDGE) != 0u ? '=' : wm_blocked(h[i].attr) ? '#' : (bits & ACC_T_WATER) != 0u ? '~' : ',';
            ter[y][2 * x] = digit[WM_TERRAIN(h[i].attr) >> 4 & 15];
            ter[y][2 * x + 1] = digit[WM_TERRAIN(h[i].attr) & 15];
        }
    }
    for (i = 0; wz_index(z, i) >= 0; i++) {
        WzExit e;
        int k;

        if (!wz_arrival(z, wz_index(z, i), &e)) {
            continue;
        }
        fprintf(stderr, "map: exit %c (%d, %d) %dx%d h %d type %d dir %d to zone %d exit %d%s%s\n", digit[(i + 1) % 62], e.x, e.z, e.w, e.d, e.y, e.type, e.dir,
                e.to_zone, e.to_exit, e.rail ? " curved" : "", wz_exit(z, i, &e) ? "" : " closed");
        for (y = e.z - 3; e.sand && y <= e.z + 3; y++) {
            fprintf(stderr, "map: heights %3d", y);
            for (x = e.x - 3; x <= e.x + 3; x++) {
                WmHit h;

                fprintf(stderr, " %5.1f", wm_near(x, y, 0, &h) ? (double)h.height / 4096.0 : 999.0);
            }
            fprintf(stderr, "\n");
        }
        begin(&g_all, ACC_PATH_THROUGH);
        (void)arrive(&g_all, &e);
        run(&g_all);
        fprintf(stderr, "map:   %d tiles; to exits", g_all.nodes);
        for (k = 0; k < g_nt; k++) {
            if (g_t[k].kind == ACC_C_DOOR && acc_path_reach(&g_all, &g_t[k].goal) >= 0) {
                fprintf(stderr, " (%d, %d, %d)", g_t[k].goal.at.x, g_t[k].goal.at.z, g_t[k].goal.at.h);
            }
        }
        fprintf(stderr, "\n");
        /* the edges of a stretch on lines: the ground that is refused there, once a kind and way */
        for (k = 0; e.rail && k < g_all.nodes; k++) {
            static u32 told[64];
            static int ntold;
            int dir, m;

            ntold = k == 0 ? 0 : ntold;
            for (dir = 0; dir < 4 && (g_all.node[k].at.map & ACC_MAP_CURVED) != 0; dir++) {
                AccTile to = g_all.node[k].at;
                AccStep st;
                u32 attr, hit;

                acc_world_step(&g_all.node[k].at, dir, ACC_ON_FOOT, &st);
                hit = wr_step(&g_all.node[k].at, dir, &to, &attr);
                for (m = 0; m < ntold && told[m] != (attr << 4 | (u32)dir << 2 | (u32)(st.kind != ACC_STEP_NO)); m++) {
                }
                if (m == ntold && ntold < 64) {
                    told[ntold++] = attr << 4 | (u32)dir << 2 | (u32)(st.kind != ACC_STEP_NO);
                    fprintf(stderr, "map:     from (%d, %d) line %d, dir %d: ground %x, hit %x, step kind %d to (%d, %d) line %d\n", g_all.node[k].at.x,
                            g_all.node[k].at.z, g_all.node[k].at.h, dir, (unsigned)attr, (unsigned)hit, st.kind, st.to.x, st.to.z, st.to.h);
                }
            }
        }
        for (k = 0; k < g_all.nodes && (g_all.node[k].at.map & ACC_MAP_CURVED) == 0; k++) {
            const AccTile *t = &g_all.node[k].at;

            if (t->x >= 0 && t->x < 1024 && t->z < 1024 && t->z >= 0 && (pic[t->z][t->x] == ',' || pic[t->z][t->x] == '~')) {
                pic[t->z][t->x] = digit[(i + 1) % 62];
            }
        }
    }
    for (i = 0; i < g_nt; i++) {
        fprintf(stderr, "map: %s \"%s\" (%d, %d) h %d side %d\n", k_cat[g_t[i].kind], g_t[i].name, g_t[i].goal.at.x, g_t[i].goal.at.z, g_t[i].goal.at.h,
                g_t[i].goal.faces);
    }
    for (y = 0; y < d && y < 1024; y++) {
        for (x = x0; x <= x1 && pic[y][x] == ' '; x++) {
        }
        if (x <= x1) {
            fprintf(stderr, "map: %4d |%.*s| |%.*s|\n", y, x1 - x0 + 1, &pic[y][x0], x1 - x0 < 70 ? 2 * (x1 - x0 + 1) : 0, &ter[y][2 * x0]);
        }
    }
    fprintf(stderr, "map: zone %d, from x %d\n", zone, x0);
}

/* ---- out again --------------------------------------------------------- */

#define PLACES 6000
#define LEADS  40
static struct Place {
    s16 zone, exit, x, y, z;            /* come in by an exit (exit >= 0), or at a tile */
    int target;                         /* a thing's name follows, else 0          */
    char name[40];
    int n, good;
    s16 lead[LEADS];
} *g_place;
static int g_nplace;

static int place_of(int zone, int exit, int x, int y, int z)
{
    int i;

    for (i = 0; i < g_nplace; i++) {
        if (g_place[i].zone == zone && g_place[i].exit == exit && (exit >= 0 || (g_place[i].x == x && g_place[i].z == z && g_place[i].y == y))) {
            return i;
        }
    }
    if (g_nplace == PLACES) {
        return -1;
    }
    memset(&g_place[g_nplace], 0, sizeof g_place[0]);
    g_place[g_nplace].zone = (s16)zone;
    g_place[g_nplace].exit = (s16)exit;
    g_place[g_nplace].x = (s16)x;
    g_place[g_nplace].y = (s16)y;
    g_place[g_nplace].z = (s16)z;
    return g_nplace++;
}

/* The ground from one place: the exits it leads to, and (`things`) what lies there. */
static void leave(int p, int things)
{
    const int zone = g_place[p].zone;
    const WzZone *z;
    WzExit e;
    int i, zk;

    if (!wm_offline(zone)) {
        return;
    }
    begin(&g_all, ACC_PATH_THROUGH);
    if (g_place[p].exit >= 0) {
        if (!wz_arrival(wz_get(zone), g_place[p].exit, &e)) {
            return;
        }
    } else {
        memset(&e, 0, sizeof e);
        e.x = g_place[p].x;
        e.y = g_place[p].y;
        e.z = g_place[p].z;
        e.w = e.d = 1;
    }
    if (arrive(&g_all, &e) == 0) {
        g_place[p].good = 1;            /* nowhere to stand: nobody is there */
        return;
    }
    run(&g_all);
    for (zk = 0; zk < wp_zones(); zk++) {
        if (g_mapof[zk] != g_mapof[zone]) {
            continue;
        }
        targets(zk);
        z = wz_get(zk);
        for (i = 0; i < g_nt; i++) {
            const AccThing *t = g_t[i].from >= 0 ? acc_world_thing(g_t[i].from) : NULL;

            if (acc_path_reach(&g_all, &g_t[i].goal) < 0) {
                continue;
            }
            if (g_t[i].goal.exit && t != NULL && wz_exit(z, (int)(t->key & 0xFFFFu), &e)) {
                const int q = e.index >= WZ_FALL ? place_of(e.to_zone, -1, e.fall_x, e.fall_y, e.fall_z) : place_of(e.to_zone, e.to_exit, 0, 0, 0);

                if (wp_depth(e.to_zone) == 0) {
                    g_place[p].good = 1;
                }
                if (q >= 0 && g_place[p].n < LEADS) {
                    g_place[p].lead[g_place[p].n++] = (s16)q;
                }
            } else if (things && !g_t[i].goal.exit && g_t[i].kind != ACC_C_DOOR && zk == zone) {
                /* from beside it, where the search ended */
                const s32 at = acc_path_reach_node(&g_all, &g_t[i].goal);
                const AccTile *a = &g_all.node[at].at;

                if (at >= 0 && (a->map & ACC_MAP_CURVED) == 0) {
                    const int had = g_nplace, q = place_of(zone, -1, a->x, a->h, a->z);

                    if (q >= had) {
                        g_place[q].target = 1;
                        snprintf(g_place[q].name, sizeof g_place[q].name, "%.39s", g_t[i].name);
                    }
                }
            } else if (g_t[i].kind == ACC_C_DOOR && !g_t[i].goal.exit) {
                g_place[p].good |= t != NULL && t->to_zone >= 0 && wp_depth(t->to_zone) == 0;
            }
        }
    }
}

static void ways_out(int zones)
{
    int i, k, again = 1, bad = 0;

    g_place = calloc(PLACES, sizeof *g_place);
    if (g_place == NULL) {
        return;
    }
    for (i = 0; i < g_nseed; i++) {
        (void)place_of(g_seed[i].zone, g_seed[i].exit, 0, 0, 0);
    }
    for (i = 0; i < g_nfall; i++) {
        (void)place_of(g_fall[i].zone, -1, g_fall[i].x, g_fall[i].y, g_fall[i].z);
    }
    /* what only a script or a scene leads into: from each of its exits */
    for (i = 0; i < zones; i++) {
        const WzZone *z = g_been[i] ? NULL : wz_get(i);

        for (k = 0; z != NULL && k < z->ncon; k++) {
            (void)place_of(i, k, 0, 0, 0);
        }
    }
    for (i = 0; i < g_nplace; i++) {
        if (g_place[i].zone < 0 || g_place[i].zone >= zones || wp_depth(g_place[i].zone) == 0) {
            g_place[i].good = 1;
            continue;
        }
        leave(i, !g_place[i].target);
    }
    while (again) {
        again = 0;
        for (i = 0; i < g_nplace; i++) {
            for (k = 0; k < g_place[i].n && !g_place[i].good; k++) {
                if (g_place[g_place[i].lead[k]].good) {
                    g_place[i].good = again = 1;
                }
            }
        }
    }
    for (i = 0; i < g_nplace; i++) {
        const struct Place *p = &g_place[i];

        if (p->good) {
            continue;
        }
        bad++;
        fprintf(stderr, "out: no way out: zone %d \"%s\" %s %d (%d, %d) h %d \"%s\"; leads to", p->zone, acc_world_place(p->zone),
                p->exit >= 0 ? "in by exit" : "at", p->exit, p->x, p->z, p->y, p->name);
        for (k = 0; k < p->n; k++) {
            fprintf(stderr, " %d:%d", g_place[p->lead[k]].zone, g_place[p->lead[k]].exit);
        }
        fprintf(stderr, "\n");
    }
    fprintf(stderr, "out: %d places looked at, %d without a way out\n", g_nplace, bad);
    free(g_place);
    g_place = NULL;
}

void acc_world_audit_out(void)
{
    whole_game(wp_zones());
    ways_out(wp_zones());
    wm_online();
}

void acc_world_audit(int draw_maps)
{
    static int total[ACC_CATEGORIES][WAYS];
    const int zones = wp_zones();
    int zone, i, k;
    u32 loaded = ~0u;

    g_draw = draw_maps;

    for (zone = 0; zone < zones; zone++) {
        const u32 id = ZONEDATA_GetMatrixId((u32)zone);
        if ((loaded != id || !wm_zoned()) && !wm_offline(zone)) {
            fprintf(stderr, "audit: zone %d \"%s\": no map\n", zone, acc_world_place(zone));
            loaded = ~0u;
            continue;
        }
        loaded = id;
        one_zone(zone, total);
    }
    whole_game(zones);
    wm_online();
    for (i = 0; i < ACC_CATEGORIES; i++) {
        int sum = 0;

        for (k = 0; k < WAYS; k++) {
            sum += total[i][k];
        }
        if (sum > 0) {
            fprintf(stderr, "audit: total %s: %d; %d on foot, %d past somebody, %d over water, %d over a hole, %d by a waterfall, %d not at all\n", k_cat[i],
                    sum, total[i][0], total[i][1], total[i][2], total[i][3], total[i][4], total[i][5]);
        }
    }
}
