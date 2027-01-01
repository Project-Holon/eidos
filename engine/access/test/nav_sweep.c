/*
 * engine/access/test/nav_sweep.c -- EIDOS_ACCESS_SWEEP: can a player who sees nothing
 * get everywhere?  Every thing the list offers in a zone, from each of the
 * zone's entrances, in each of these ways:
 *
 *   auto   Shift+K, the auto-walk
 *   hand   K, and then a pretended player who knows nothing but the lines that
 *          are spoken: "6 right, through tall grass" is six steps to the right on
 *          the real buttons, then it waits for the next line, until "Arrived".
 *          In every third zone the thing is found and asked for on a gamepad:
 *          the trigger held, the D-pad through the list, A
 *   run    the same with B held, by one who counts badly: on a longer stretch
 *          they let go late and are past the corner, so the directions must cope
 *   ear    nothing is chosen: walks against each kind of thing there is and
 *          listens for its tone or word, once, and for silence on open ground
 *   use    walks there and presses A: does the thing answer from that spot?
 *
 *   play   a Gym's puzzle from its door to its Leader, with no fresh start in
 *          between: to everything in reach, by hand and by auto-walk in turn, and
 *          when nothing new is, a switch, lever, cart or cannon once more, the
 *          least used first, until everything was reached
 *
 *   moves  the auto-walk and by hand with a party that knows Surf, Waterfall and Cut
 *          (EIDOS_DEBUG_MOVES): where the way ends at water, a waterfall or a
 *          small tree and asks for A, A is pressed, and it must go on to the thing
 *
 * tools/access_sweep.py runs it over the zones, several games side by side, and
 * makes the table.  No wild Pokemon and no trainers (world_trace.c).
 *
 *   EIDOS_ACCESS_SWEEP="34"             the zone (or several, "34,35")
 *   EIDOS_ACCESS_SWEEP_WAYS="auto,hand" all but `use` when not given
 *   EIDOS_ACCESS_SWEEP_FROM=12          `use`: from this thing on
 *   EIDOS_ACCESS_SWEEP_AT=2:7           goes on at entrance 2 with thing 7
 *   EIDOS_ACCESS_SWEEP_IN=15:21:800     comes in there (a place only a script leads to)
 *   EIDOS_ACCESS_SWEEP_ONLY=Name        only things whose name begins so
 *
 * The season is the clock's (EIDOS_RTC), set at each warp; a zone that is another
 * one in this season is left out.  From the second entrance on less is done
 * (left_out).
 *
 * Every result is one line on stderr, "sweep: WAY|zone|entrance|RESULT|...".
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "input.h"
#include "../nav_int.h"
#include "../world_map.h"

#define WEAK __attribute__((weak))

extern void *EVENT_MAPCHANGE_CreateWarpEventPlain(void *gsys, void *fieldMap, u16 zoneId, const s32 *pos, short dir) WEAK;
extern void *EVENT_MAPCHANGE_CreateRailWarpEvent(void *gsys, void *fieldMap, u16 zoneId, const void *rail, u16 dir, int season) WEAK;
extern void  GAMESYSTEM_SetEvent(void *gsys, void *event) WEAK;
extern void *GAMESYSTEM_GetEvent(void *gsys) WEAK;
extern void  COMM_PLAYER_SUPPORT_SetSeason(void *gameData, s32 season) WEAK;
extern u8    COMM_PLAYER_SUPPORT_GetSeasonFromClock(void) WEAK;
extern unsigned ZONEDATA_GetChangedZoneId(u32 zone) WEAK;

#define SPOTS      40
#define KEYS       260
#define SAMPLES    160
#define SC_K       14
#define LATE       10           /* frames the runner holds on after the count    */
#define SILENT     150          /* ... nothing more is said                      */
#define PUSHING    90           /* ... against something                         */

enum { W_AUTO, W_HAND, W_RUN, W_USE, W_EAR, WAYS };
static const char *const k_way[WAYS] = { "auto", "hand", "run", "use", "ear" };
static const u32 k_key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
static const char *const k_dir[4] = { "up", "down", "left", "right" };

enum { S_ZONE, S_WARP, S_ARRIVE, S_PICK, S_BROWSE, S_GO, S_ANSWER, S_SAMPLE, S_PLAY, S_WORK };

typedef struct Spot { AccTile at; int dir; } Spot;

/* what the ear is tested on */
enum { E_WALL, E_WATER, E_COUNTER, E_PERSON, E_ITEM, E_THING, E_OBSTACLE, E_LEDGE, E_DOOR, E_GRASS, E_LEAVE, E_ICE, E_SAND, E_OPEN, E_KINDS };
static const char *const k_ear[E_KINDS] = { "wall", "water", "counter", "person", "item", "sign or thing", "obstacle", "ledge", "door", "into grass", "out of grass", "ice", "quicksand", "open ground" };
typedef struct Sample { int kind, first, dir, beside; AccTile from, at; } Sample;
#define OPEN_STEPS 5

static struct {
    const char *todo;
    int state, ways[WAYS];
    int zone, spot, spots, way, thing, things, use_from, go_on;
    Spot in[SPOTS];
    u32 key[KEYS];
    Spot want;                  /* where the warp goes                        */
    int fresh, wait, held_up, frames;
    AccThing to;
    /* the pretended player */
    int dir, left, next_dir, next_left, next_in, once;
    int quiet, push, lines, moved, strayed, late, there, scene, pad, warned, patient, through, jumped, slow, behind, led;
    int arrived, face, closed, stopped;
    AccTile was, start, before;
    char said[400];
    u32 held, messages;
    /* the ear */
    Sample s[SAMPLES];
    int nsample, sample, phase, tones[NAV_TONES], tone_dir[NAV_TONES], words, clash;
    char heard[400];
    /* the whole puzzle */
    int all_moves, asked, asking, barrier;
    int all_play, play, entries, idle, uses[KEYS], tries[KEYS];
    u8 seen[KEYS];
} g;

static u32 now(void)
{
    return bw_input_frame_number();
}

/* The buttons, as a player's: through the script, which the port takes for the
 * keyboard (the auto-walk's own injection is another thing). */
static void hold(u32 keys)
{
    if (g.held & ~keys) {
        (void)bw_input_script_release(now(), g.held & ~keys);
    }
    if (keys & ~g.held) {
        (void)bw_input_script_press(now(), keys & ~g.held, 0);
    }
    g.held = keys;
}

/* ---- the ears ------------------------------------------------------- */

static int dir_of(const char *s, size_t n)
{
    static const char *const compass[4] = { "north", "south", "west", "east" };
    int i;

    for (i = 0; i < 4; i++) {
        if ((strlen(k_dir[i]) == n && strncmp(s, k_dir[i], n) == 0)
            || (strlen(compass[i]) == n && strncmp(s, compass[i], n) == 0)) {
            return i;
        }
    }
    return -1;
}

/* All the pretended player knows: a line as it is spoken. */
static void understand(const char *line)
{
    const char *p = line;
    int dir = -1, left = 0, once = 0;

    if (strstr(line, "water is in the way,") != NULL || strstr(line, "waterfall is in the way,") != NULL || strstr(line, "small tree is in the way,") != NULL) {
        g.barrier = 1;
    }
    g.slow = strstr(line, "do not run") != NULL || (g.slow && strstr(line, "Firm ground") == NULL);
    g.led |= strstr(line, "next: ") != NULL;
    if (strncmp(line, "Arrived", 7) == 0 || (strstr(line, " is in the way, ") != NULL && strstr(line, "press ") != NULL)) {
        const char *f = strstr(line, "face ");

        g.arrived = 1;
        g.face = f != NULL ? dir_of(f + 5, strcspn(f + 5, ",.")) : -1;
        g.next_dir = -1;
        g.dir = -1;
        return;
    }
    if (strncmp(line, "No way there", 12) == 0 || strncmp(line, "No directions", 13) == 0) {
        g.closed = 1;
        return;
    }
    if (strstr(line, "walks about here, wait") != NULL) {
        g.dir = g.next_dir = -1;
        g.patient = 1;
        return;
    }
    if (strncmp(line, "Not now", 7) == 0 || strncmp(line, "Stopped", 7) == 0 || strstr(line, "keeps moving") != NULL || strstr(line, "has walked off") != NULL) {
        g.stopped = 1;
        return;
    }
    g.warned |= strstr(line, "is in the way,") != NULL || (g.way != W_AUTO && strstr(line, "is in the way") != NULL) || (g.way == W_AUTO && strstr(line, "steps, ") != NULL && strstr(line, "is in the way") != NULL);
    while (*p != 0) {
        const size_t n = strcspn(p, ",");
        char part[100];
        char way[20];
        char unit[6];
        int count, used = 0;

        snprintf(part, sizeof part, "%.*s", (int)(n < 99 ? n : 99), p);
        if (sscanf(part, "%d %5s %19s%n", &count, unit, way, &used) != 3
            || (strcmp(unit, "step") != 0 && strcmp(unit, "steps") != 0)) {
            used = 0;
            (void)sscanf(part, "%d %19s%n", &count, way, &used);
        }
        if (used > 0 && part[used] == 0 && dir_of(way, strlen(way)) >= 0) {
            dir = dir_of(way, strlen(way));
            left = count;
            once = 0;
        } else if (dir_of(part, strlen(part)) >= 0) {
            dir = dir_of(part, strlen(part));
            left = 1;
            once = 1;
        }
        p += n;
        p += strspn(p, ", ");
    }
    if (dir >= 0) {
        g.lines++;
        g.next_dir = dir;
        g.next_left = left;
        g.once = once;
        g.through = strstr(line, "hold on to push") != NULL;
        g.next_in = 1;
    }
}

void nav_sweep_heard(unsigned how, const char *line)
{
    (void)how;
    if (g.todo == NULL) {
        return;
    }
    snprintf(g.said, sizeof g.said, "%s", line);
    if (g.state == S_GO) {
        understand(line);
    }
    if (g.state == S_SAMPLE) {
        const size_t n = strlen(g.heard);

        if (strcmp(line, acc_message_last()) == 0 || strstr(line, "weather") != NULL || strcmp(line, acc_weather_name()) == 0) {
            return;                     /* the game's own: a passer-by says "Sorry" */
        }
        g.words++;
        snprintf(g.heard + n, sizeof g.heard - n, "[%s]", line);
    }
}

void nav_sweep_tone(int kind, int dir)
{
    if (g.todo == NULL || g.state != S_SAMPLE) {
        return;
    }
    g.tones[kind]++;
    if (dir >= 0) {
        g.tone_dir[kind] |= 1 << dir;
    }
}

/* The sides of a tile where a step is of that kind, a bit each. */
static int beside_of(const AccTile *t, int how, int kind)
{
    int dir, seen = 0;

    for (dir = 0; dir < 4; dir++) {
        AccStep st;

        acc_world_step(t, dir, how, &st);
        seen |= (st.kind == kind) << dir;
    }
    return seen;
}

/* ---- the entrances --------------------------------------------------- */

static void add_spot(const AccTile *at, int dir)
{
    int i;

    for (i = 0; i < g.spots; i++) {
        if (g.in[i].at.map == at->map && abs(g.in[i].at.h - at->h) <= ACC_SAME_FLOOR && abs(g.in[i].at.x - at->x) + abs(g.in[i].at.z - at->z) <= 2) {
            return;
        }
    }
    if (g.spots < SPOTS) {
        g.in[g.spots].at = *at;
        g.in[g.spots++].dir = dir;
    }
}

/* From the files: where one stands after coming in by each exit, and on this
 * side of each border that is walked over. */
static int entrances(int zone)
{
    static AccSearch s;
    static const AccTile nowhere = { -1, 0, 0, 0 };
    const WzZone *z;
    int i, k, n;

    const char *in = getenv("EIDOS_ACCESS_SWEEP_IN");

    g.spots = 0;
    if (in != NULL) {
        int x = 0, y = 0, h = 0;

        (void)sscanf(in, "%d:%d:%d", &x, &y, &h);
        memset(&g.in[0], 0, sizeof g.in[0]);
        g.in[0].at.x = (s16)x;
        g.in[0].at.z = (s16)y;
        g.in[0].at.h = (s16)h;
        return g.spots = 1;
    }
    if (!wm_offline(zone)) {
        wm_online();
        return 0;
    }
    acc_path_start(&s, &nowhere, ACC_ON_FOOT, NULL, 0);
    (void)acc_path_run(&s, 100);
    z = wz_get(zone);
    for (i = 0; wz_index(z, i) >= 0; i++) {
        WzExit e;
        const int had = s.nodes;

        if (wz_index(z, i) >= WZ_FALL || !wz_arrival(z, wz_index(z, i), &e) || ww_arrive(&s, &e) == 0) {
            continue;
        }
        {
            AccTile at = s.node[had + (s.nodes - had) / 2].at, to;
            u32 attr;

            /* an exit in the wall of a street: one stands before it */
            for (k = 0; e.rail && wm_blocked(wr_attr(&at)) && k < 4; k++) {
                if (wr_step(&at, k, &to, &attr) == 0u) {
                    at = to;
                    break;
                }
            }
            add_spot(&at, e.dir >= 0 ? e.dir ^ 1 : ACC_DOWN);
        }
    }
    n = acc_world_zone_list(zone);
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (!acc_is_exit(t) || (t->key & 0xF0000000u) != 0x40000000u) {
            continue;
        }
        for (k = 0; k < 4; k++) {
            AccTile at = acc_tile_next(t->at, k);
            WmHit h;

            if (wm_zone_at(at.x, at.z) == zone && wm_near(at.x, at.z, t->at.h * 0x1000, &h) && !wm_blocked(h.attr) && (h.attr & WM_WATER) == 0u) {
                at.h = (s16)((h.height + 0x800) >> 12);
                add_spot(&at, acc_dir_back(k) ^ 1);
                break;
            }
        }
    }
    wm_online();
    return g.spots;
}

/* ---- to a place ------------------------------------------------------- */

static void season(void)
{
    if (COMM_PLAYER_SUPPORT_SetSeason != NULL && COMM_PLAYER_SUPPORT_GetSeasonFromClock != NULL) {
        COMM_PLAYER_SUPPORT_SetSeason(acc_game_data(), (s32)COMM_PLAYER_SUPPORT_GetSeasonFromClock());
    }
}

/* Somebody talks, or a scene runs: read on, and say no to most things. */
static void read_on(int patience, const char *stuck)
{
    if (++g.held_up > 60 && g.held_up % 24 == 0) {
        (void)bw_input_inject(acc_battle_on() || g.held_up / 3000 % 2 == 1 ? BW_KEY_A : g.held_up < 1500 || (g.held_up / 24) % 6 != 0 ? BW_KEY_B : BW_KEY_A, 2);
    }
    if (g.held_up > patience) {
        fprintf(stderr, "%ssweep: stuck\n", stuck);
        exit(3);
    }
}

static int warp(void)
{
    void *gs = (void *)(uintptr_t)ui_game_system();
    void *field = wm_field(), *ev;

    if (gs == NULL || field == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        return 0;
    }
    season();
    if ((g.want.at.map & ACC_MAP_CURVED) != 0) {
        struct { u16 line; u8 type, key; s16 across; u16 along; } rail = { (u16)g.want.at.h, 0, 0, g.want.at.z, (u16)g.want.at.x };

        ev = EVENT_MAPCHANGE_CreateRailWarpEvent(gs, field, (u16)g.zone, &rail, (u16)g.want.dir, 0);
    } else {
        const s32 pos[3] = { (g.want.at.x * 16 + 8) * 4096, g.want.at.h * 4096, (g.want.at.z * 16 + 8) * 4096 };

        ev = EVENT_MAPCHANGE_CreateWarpEventPlain(gs, field, (u16)g.zone, pos, (short)g.want.dir);
    }
    if (ev == NULL) {
        return 0;
    }
    GAMESYSTEM_SetEvent(gs, ev);
    return 1;
}

static void go_to(const Spot *s)
{
    hold(0);
    g.want = *s;
    g.state = S_WARP;
    g.fresh = 0;
    g.wait = g.held_up = 0;
}

static void result(const char *res, const char *detail)
{
    const AccPlayer *p = nav_player();
    char d[300];
    char *c;

    snprintf(d, sizeof d, "%s", detail);
    for (c = d; *c != 0; c++) {
        *c = *c == '|' ? '/' : *c;
    }
    fprintf(stderr, "sweep: %s|%d|%d|%s|%d|%s|(%d, %d, %d)|%s|at zone %d (%d, %d, %d) facing %s|%d lines, %d frames, %d pushes\n", k_way[g.way], g.zone, g.spot,
            res, g.to.category, g.to.name, g.to.at.x, g.to.at.z, g.to.at.h, d, p != NULL ? p->zone : -1, p != NULL ? p->at.x : 0, p != NULL ? p->at.z : 0,
            p != NULL ? p->at.h : 0, p != NULL ? k_dir[p->dir & 3] : "-", g.lines, g.frames, g.strayed);
}

/* ---- the ear's places ------------------------------------------------ */

static void sample(int kind, const AccSearch *r, int node, int dir)
{
    static const int most[E_KINDS] = { 4, 3, 3, 6, 4, 6, 4, 4, 8, 3, 3, 2, 2, 3 };
    const AccPathNode *n = &r->node[node];
    Sample *s;
    int i, k = 0;

    for (i = 0; i < g.nsample; i++) {
        if (g.s[i].kind == kind) {
            k++;
            if (abs(g.s[i].at.x - n->at.x) + abs(g.s[i].at.z - n->at.z) < 2) {
                return;
            }
        }
    }
    if ((n->at.map & ACC_MAP_CURVED) == 0 && wm_zoned()
        && (wm_zone_at(n->at.x, n->at.z) != g.zone || (n->parent >= 0 && wm_zone_at(r->node[n->parent].at.x, r->node[n->parent].at.z) != g.zone))) {
        return;                         /* over the border: that zone's own turn */
    }
    if ((kind == E_DOOR || kind == E_LEDGE) && n->parent >= 0
        && (beside_of(&r->node[n->parent].at, r->how, kind == E_DOOR ? ACC_STEP_WARP : ACC_STEP_LEDGE) & 1 << dir) != 0) {
        return;                         /* it sounded a step before */
    }
    if (k >= most[kind] || g.nsample >= SAMPLES || n->parent < 0 || r->node[n->parent].thing >= 0) {
        return;
    }
    s = &g.s[g.nsample++];
    s->kind = kind;
    s->from = r->node[n->parent].at;
    s->first = n->dir;
    s->at = n->at;
    s->dir = dir;
}

/* One tile of the open ground: nothing beside it that may sound. */
static int plain(const AccSearch *r, int node, int how)
{
    const AccPathNode *n = &r->node[node];

    return n->terrain == 0u || n->terrain == ACC_T_CAVE ? beside_of(&n->at, how, ACC_STEP_WARP) == 0 && beside_of(&n->at, how, ACC_STEP_LEDGE) == 0 : 0;
}

static void find_samples(const AccPlayer *p)
{
    const AccSearch *r = nav_reach();
    int i, k, dir;

    g.nsample = 0;
    if (r == NULL) {
        return;
    }
    for (i = 0; i < r->nodes; i++) {
        const int at = (int)((u32)i * 7919u % (u32)r->nodes);      /* here and there, not all near the entrance */
        const AccPathNode *n = &r->node[at];

        if (n->parent < 0 || n->kind != ACC_STEP_OK || (n->terrain & ACC_T_PUSH) != 0u || r->node[n->parent].parent < 0) {
            continue;
        }
        for (dir = 0; dir < 4; dir++) {
            AccPlayer q = *p;
            AccStep st;
            const AccThing *t;
            const char *what;
            int kind = -1;

            q.at = n->at;
            what = nav_ahead(&q, dir, &st);
            t = st.thing >= 0 ? acc_world_thing(st.thing) : NULL;
            if (st.kind == ACC_STEP_BLOCKED) {
                kind = t == NULL || t->category == ACC_C_PERSON ? E_PERSON : t->category == ACC_C_ITEM ? E_ITEM : t->category == ACC_C_OBSTACLE ? E_OBSTACLE : E_THING;
            } else if (st.kind == ACC_STEP_NO) {
                kind = (st.terrain & ACC_T_WATER) != 0u ? E_WATER : (st.terrain & ACC_T_COUNTER) != 0u ? E_COUNTER : strcmp(what, "wall") == 0 ? E_WALL : E_THING;
            } else if (st.kind == ACC_STEP_LEDGE) {
                kind = E_LEDGE;
            } else if (st.kind == ACC_STEP_WARP) {
                kind = E_DOOR;
            } else if (st.kind == ACC_STEP_SLIDE) {
                kind = (n->terrain & ACC_T_ICE) == 0u && (st.terrain & ACC_T_OVER_ICE) != 0u ? E_ICE : -1;     /* (from ice on it is no news) */
            } else if ((st.terrain & (ACC_T_GRASS | ACC_T_DARK)) != 0u && (n->terrain & (ACC_T_GRASS | ACC_T_DARK)) == 0u) {
                kind = E_GRASS;
            } else if ((n->terrain & (ACC_T_GRASS | ACC_T_DARK)) != 0u && (st.terrain & (ACC_T_GRASS | ACC_T_DARK)) == 0u) {
                kind = E_LEAVE;
            } else if ((st.terrain & ACC_T_QUICK) != 0u && (n->terrain & ACC_T_QUICK) == 0u) {
                kind = E_SAND;
            }
            if (kind >= 0) {
                sample(kind, r, at, dir);
            }
        }
        /* a straight piece of nothing */
        for (k = 0, dir = at; k < OPEN_STEPS && r->node[dir].parent >= 0 && r->node[dir].dir == n->dir && r->node[dir].kind == ACC_STEP_OK && plain(r, dir, p->how); k++) {
            dir = r->node[dir].parent;
        }
        if (k == OPEN_STEPS && plain(r, dir, p->how)) {
            sample(E_OPEN, r, at, n->dir);
            if (g.nsample > 0 && g.s[g.nsample - 1].kind == E_OPEN && memcmp(&g.s[g.nsample - 1].at, &n->at, sizeof n->at) == 0) {
                g.s[g.nsample - 1].from = r->node[dir].at;
            }
        }
    }
}

/* ---- one after the other ---------------------------------------------- */

static void next_spot(void);

static void next_zone(void)
{
    int zone = atoi(g.todo);

    if (*g.todo == 0) {
        fprintf(stderr, "sweep: all done\n");
        exit(0);
    }
    g.todo += strcspn(g.todo, ",");
    g.todo += *g.todo == ',';
    g.zone = zone;
    g.spot = g.way = g.thing = g.sample = 0;
    g.things = -1;
    if (entrances(zone) == 0) {
        fprintf(stderr, "sweep: zone|%d|%s|no entrance on foot\n", zone, acc_world_place(zone));
        return;
    }
    season();
    if (ZONEDATA_GetChangedZoneId != NULL && (int)ZONEDATA_GetChangedZoneId((u32)zone) != zone) {
        fprintf(stderr, "sweep: zone|%d|%s|is zone %d now\nsweep: zone done|%d\n", zone, acc_world_place(zone), (int)ZONEDATA_GetChangedZoneId((u32)zone), zone);
        return;
    }
    fprintf(stderr, "sweep: zone|%d|%s|%d entrances\n", zone, acc_world_place(zone), g.spots);
    {
        const char *at = getenv("EIDOS_ACCESS_SWEEP_AT");

        g.go_on = 0;
        if (at != NULL && sscanf(at, "%d:%d", &g.spot, &g.go_on) >= 1 && g.spot >= g.spots) {
            g.spot = g.spots - 1;
            next_spot();
            return;
        }
        fprintf(stderr, "sweep: at %d:-1\n", g.spot);
    }
    go_to(&g.in[g.spot]);
}

static void next_spot(void)
{
    g.thing = g.way = 0;
    g.things = -1;
    g.go_on = 0;
    fprintf(stderr, "sweep: at %d:-1\n", g.spot + 1);
    if (++g.spot >= g.spots) {
        fprintf(stderr, "sweep: zone done|%d\n", g.zone);
        g.state = S_ZONE;
        return;
    }
    go_to(&g.in[g.spot]);
}

/* What the list has here, once an entrance; and what in it sounds the same. */
static void read_list(const AccPlayer *p)
{
    const char *only = getenv("EIDOS_ACCESS_SWEEP_ONLY");
    const int n = acc_world_things();
    int i, k, dx, dz, ex, ez;

    g.things = 0;
    for (i = 0; i < n && g.things < KEYS; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->passing || nav_not_now(t) || (only != NULL && strncmp(only, t->name, strlen(only)) != 0)) {
            continue;
        }
        g.key[g.things++] = t->key;
        nav_offset(t, &p->at, &dx, &dz);
        for (k = 0; k < i; k++) {
            const AccThing *u = acc_world_thing(k);

            nav_offset(u, &p->at, &ex, &ez);
            if (u->category == t->category && strcmp(u->name, t->name) == 0 && dx == ex && dz == ez) {
                fprintf(stderr, "sweep: twin|%d|%d|%d|%s|%d right, %d down\n", g.zone, g.spot, t->category, t->name, dx, dz);
                break;
            }
        }
    }
}

static void begin_walk(const AccPlayer *p, const AccThing *t)
{
    g.to = *t;
    g.dir = g.next_dir = -1;
    g.left = g.next_left = g.once = 0;
    g.quiet = g.push = g.lines = g.moved = g.strayed = g.frames = g.held_up = 0;
    g.arrived = g.closed = g.stopped = g.there = g.scene = g.warned = g.patient = g.through = g.jumped = g.slow = g.behind = g.led = 0;
    g.asked = g.asking = g.barrier = 0;
    g.messages = acc_message_count();
    g.before = p->at;
    g.face = -1;
    g.was = g.start = p->at;
    g.said[0] = 0;
    g.state = S_GO;
    g.fresh = 0;
    if (nav_route_mode() != NAV_OFF) {
        nav_route_stop(0);              /* the last one went on by itself: K would only end it */
    }
    if (t->category == ACC_C_PLACE || t->later || g.zone % 3 != 0 || g.way != W_HAND) {
        nav_choose(t);
    }
    fprintf(stderr, "sweep: at %d:%d\n", g.spot, g.thing);
    fprintf(stderr, "sweep: go %s|%d|%d|%s\n", k_way[g.way], g.zone, g.spot, t->name);
    g.pad = g.zone % 3 == 0 && g.way == W_HAND && t->category != ACC_C_PLACE && !t->later;   /* (the ground is not in the list of everything) */
    if (g.pad) {
        g.state = S_BROWSE;
        g.wait = 0;
        return;
    }
    acc_key_event(SC_K, g.way == W_HAND || g.way == W_RUN ? 0u : (unsigned)ACC_MOD_SHIFT);
}

/* The thing that was asked for.  A patch gets another number when the patches are
 * counted anew (at the zone's border, after a scene): then it is the one on its tile. */
static int is_it(const AccThing *t)
{
    if (t == NULL || t->key == g.to.key) {
        return t != NULL;
    }
    if (t->category != ACC_C_WILD || g.to.category != ACC_C_WILD || t->special != 0 || g.to.special != 0
        || acc_world_patch_of(t) != acc_world_patch_at(&g.to.at)) {
        return 0;
    }
    g.to.key = t->key;
    return 1;
}

/* On the pad: the left trigger, and right through the list until the thing is the one that is on. */
static void browse(void)
{
    const AccThing *t;

    acc_pad_test_held = 1;
    if (++g.wait < 6 || g.wait % 8 != 0) {
        return;
    }
    t = nav_chosen();
    if (is_it(t)) {
        (void)bw_input_script_press(now(), BW_KEY_A, 3);
        g.frames = 0;
        g.state = S_GO;
    } else if (g.wait > 8 * 300) {
        result("FAIL", "not found in the list");
        acc_pad_test_held = 0;
        g.way++;
        g.state = S_PICK;
    } else {
        (void)bw_input_script_press(now(), BW_KEY_RIGHT, 3);
    }
}

/* From the first entrance everything in every way; from the others less, as the
 * ways soon run together. */
static int left_out(const AccThing *t)
{
    const int turn = g.thing + g.spot;

    if (t->category == ACC_C_STORY) {
        return 1;                       /* it would play the story on: other people and doors for all that follows */
    }
    if (g.spot == 0) {
        return 0;
    }
    if (t->hops > 0) {
        return 1;
    }
    if (g.spot < 4) {
        return !acc_is_exit(t) && g.way != W_HAND && turn % 6 != g.way;
    }
    return acc_is_exit(t) ? turn % 3 != g.way : g.way != W_HAND || turn % 4 != 0;
}

static void pick(const AccPlayer *p)
{
    if (g.play) {
        g.wait = 0;
        g.state = S_PLAY;
        return;
    }
    if (g.all_play && g.spot == 0) {
        g.entries = g.idle = 0;
        g.play = 1;
        g.things = g.wait = 0;
        memset(g.uses, 0, sizeof g.uses);
        memset(g.tries, 0, sizeof g.tries);
        memset(g.seen, 0, sizeof g.seen);
        g.state = S_PLAY;
        return;
    }
    if (g.things < 0) {
        read_list(p);
        g.thing = g.ways[W_USE] ? g.use_from : g.go_on;
    }
    for (;;) {
        while (g.way < W_EAR && !g.ways[g.way]) {
            g.way++;
        }
        if (g.way >= W_EAR) {
            g.way = 0;
            if (++g.thing < g.things) {
                continue;
            }
        }
        if (g.thing >= g.things) {
            break;
        }
        if (!g.fresh) {
            go_to(&g.in[g.spot]);
            return;
        }
        {
            const AccThing *t = nav_thing_by_key(g.key[g.thing]);

            if (t != NULL && !left_out(t) && !(g.all_moves && t->category >= ACC_C_WILD) && !(g.way == W_USE && (acc_is_exit(t) || t->category == ACC_C_WILD || t->category == ACC_C_PLACE || t->category == ACC_C_OBSTACLE))) {
                if (g.way == W_USE) {
                    fprintf(stderr, "sweep: using %d\n", g.thing);
                }
                begin_walk(p, t);
                return;
            }
        }
        g.way++;
    }
    if (g.ways[W_EAR] && g.spot == 0) {
        if (!g.fresh) {
            go_to(&g.in[0]);
            return;
        }
        find_samples(p);
        g.way = W_EAR;
        g.sample = -1;
        g.state = S_SAMPLE;
        g.phase = 9;
        return;
    }
    if (g.ways[W_USE]) {
        g.spot = g.spots;               /* one entrance is enough for that */
    }
    next_spot();
}

/* Something the player sets going, there or by pressing A. */
static int works(const AccThing *t)
{
    return t->machine != 0;
}

static void walked(const char *res, const char *detail)
{
    hold(0);
    if (g.scene && strcmp(res, "FAIL") == 0) {
        res = "scene";                  /* the story took over on the way */
    }
    if (g.warned && strcmp(res, "FAIL") == 0 && (g.stopped || g.behind > 0)) {
        res = "blocked";                /* the first line said that somebody stands in the way */
    }
    if (g.led && strcmp(res, "FAIL") == 0) {
        res = "led";                    /* to a Gym's Leader: as far as the next thing to do, which the player here does not know how to */
    }
    nav_route_stop(0);                  /* (also when it only waits for a step to be done) */
    result(res, detail);
    if (g.play) {
        g.seen[g.thing] |= strcmp(res, "ok") == 0;
        g.tries[g.thing]++;
        g.state = S_PLAY;
        if (strcmp(res, "ok") == 0 && works(&g.to)) {
            g.uses[g.thing]++;
            g.state = S_WORK;
            g.held_up = 0;
        }
        g.wait = 0;
        return;
    }
    if (g.way == W_USE && strcmp(res, "ok") == 0) {
        g.state = S_ANSWER;
        g.wait = 0;
        return;
    }
    g.way++;
    g.fresh = nav_player() != NULL && same_tile(&nav_player()->at, &g.start) && nav_player()->zone == g.zone && g.push == 0 && !g.scene;       /* nothing happened: no need to come in again */
    g.state = S_PICK;
}

/* The walk has ended: is the player where the thing is used from? */
static void judge(const AccPlayer *p)
{
    const AccThing *t;
    AccGoal goal;
    int face = -1;

    if (g.closed) {
        walked("closed", g.said);
        return;
    }
    if ((t = nav_route_item()) != NULL && t->key != g.to.key) {
        goal = nav_goal(t);
        if (acc_goal_at(&goal, &p->at, &face)) {
            walked("closed", "led to the item in the way");     /* this player does not pick it up */
            return;
        }
        face = -1;
    }
    if (acc_is_exit(&g.to)) {
        /* (the Big Stadium's pitch is another one every day, and only the name is the same) */
        const int there = g.to.to_zone >= 0 ? (p->zone == g.to.to_zone && (p->zone != g.zone || g.jumped)) || (p->zone != g.zone && strcmp(acc_world_place(p->zone), acc_world_place(g.to.to_zone)) == 0)
                        : p->zone != g.zone;

        char s[200];

        snprintf(s, sizeof s, "to zone %d: %.150s", g.to.to_zone, g.said);
        walked(there || (g.arrived && p->zone != g.zone) ? "ok" : "FAIL", there ? "through" : s);
        return;
    }
    t = g.to.category == ACC_C_PLACE ? NULL : nav_thing_by_key(g.to.key);
    goal = nav_goal(t != NULL ? t : &g.to);
    if (g.stopped) {
        walked("FAIL", g.said);
    } else if (t != NULL && t->category == ACC_C_PERSON && !acc_goal_at(&goal, &p->at, &face) && abs(t->at.x - p->at.x) + abs(t->at.z - p->at.z) <= 3) {
        walked("ok", "and then they walked off");
    } else if (!acc_goal_at(&goal, &p->at, &face)) {
        walked("FAIL", t == NULL ? "it is gone, or not there" : "said to be there, and is not");
    } else if (g.way == W_HAND || g.way == W_RUN || g.to.machine >= ACC_MACHINE_HOP || g.to.category == ACC_C_PLACE ? !(g.face >= 0 ? g.face == face : face < 0 || face == p->dir) : face >= 0 && face != p->dir) {
        walked("FAIL", "there, but told to look elsewhere");
    } else {
        walked("ok", "");
    }
}

/* The pretended player's hands. */
static void follow(const AccPlayer *p)
{
    const int moved = !same_tile(&p->at, &g.was);

    if (g.next_dir >= 0 && !(g.once && p->moving) && --g.next_in <= 0) {     /* (a slide begins from rest) */
        g.dir = g.next_dir;
        g.left = g.next_left;
        g.next_dir = -1;
        g.quiet = g.push = g.patient = 0;
        g.late = g.way == W_RUN && !g.once && g.left > 2 ? LATE : 0;
    } else if (moved && g.dir >= 0) {
        g.left--;
    }
    if (moved) {
        g.moved++;
        g.push = 0;
        g.was = p->at;
    }
    if (g.dir >= 0 && (g.left > 0 || g.late > 0)) {
        hold(k_key[g.dir] | (g.way == W_RUN && !g.slow ? BW_KEY_B : 0u));
        g.quiet = 0;
        g.late -= g.left <= 0;
        g.push += !p->moving && !moved;
        g.strayed += g.push == 30;
        if (g.push > 30 && (beside_of(&p->at, p->how, ACC_STEP_BLOCKED) >> g.dir & 1) != 0 && ++g.behind < 900) {
            hold(g.behind / 60 % 2 != 0 ? k_key[g.dir] : 0u);   /* somebody stands there, and may go on */
            g.push = 31;
        } else if (g.push > PUSHING) {
            walked("FAIL", g.said[0] != 0 ? g.said : "against something");
            return;
        }
    } else {
        hold(0);
        g.quiet += !p->moving;
    }
    if (g.quiet > (g.patient ? 1500 : SILENT)) {
        char s[200];

        snprintf(s, sizeof s, "nothing more is said after: %.150s", g.said);
        walked("FAIL", s);
    }
}

/* `moves`: the walk or the directions have ended at the water: turned as told, A, and
 * yes, until they go on.  1 while that lasts. */
static int opening(const AccPlayer *p)
{
    if (!g.all_moves) {
        return 0;
    }
    if (nav_route_mode() != NAV_OFF) {
        if (g.asking > 0) {
            g.asking = 0;
            g.dir = -1;
            g.quiet = g.push = 0;
            g.was = p->at;
        }
        return 0;
    }
    if (g.asking == 0) {
        if (!g.barrier || g.asked > 8 || !p->free || p->moving || g.closed || g.stopped) {
            return 0;
        }
        g.barrier = g.arrived = 0;
        g.asked++;
    }
    if (++g.asking % 30 == 10) {
        (void)bw_input_script_press(now(), BW_KEY_A, 3);
    }
    hold(g.asking < 5 && g.way != W_AUTO && g.face >= 0 && g.face != p->dir ? k_key[g.face] : 0u);
    if (g.asking > 1500) {
        walked("FAIL", "A opened nothing");
    }
    return 1;
}

static void go(const AccPlayer *p)
{
    g.frames++;
    if (g.frames > 3 && opening(p)) {
        return;
    }
    g.jumped |= abs(p->at.x - g.before.x) + abs(p->at.z - g.before.z) > 3 && (p->at.map & ACC_MAP_CURVED) == 0 && (g.before.map & ACC_MAP_CURVED) == 0;
    g.before = p->at;
    if (acc_is_exit(&g.to) && g.to.to_zone == g.zone && g.jumped && p->free && !p->moving && nav_route_mode() == NAV_OFF) {
        judge(p);                       /* a door to another corner of the same place */
        return;
    }
    if (acc_is_exit(&g.to) && p->zone != g.zone && p->free && (g.to.to_zone < 0 || p->zone == g.to.to_zone || nav_route_mode() == NAV_OFF)
        && (g.to.hops == 0 || nav_route_mode() == NAV_OFF)) {
        judge(p);
        return;
    }
    if (!p->free && g.through && g.dir >= 0 && g.held_up < 600) {
        g.held_up++;                    /* inside a wall that gives way while one pushes */
        hold(k_key[g.dir]);
        return;
    }
    if (!p->free) {
        hold(0);
        read_on(12000, "sweep: scene|a scene on the way does not end\n");
        g.scene |= g.held_up > 60 && (!acc_is_exit(&g.to) || acc_message_count() != g.messages);
        return;
    }
    g.held_up = 0;
    if (g.frames > 30000) {
        walked("FAIL", "it never ends");
        return;
    }
    if (g.frames < (g.pad ? 12 : 3)) {
        acc_pad_test_held = g.pad && g.frames < 8;
        hold(0u);
        return;
    }
    if (g.way == W_HAND || g.way == W_RUN) {
        if (g.arrived || g.closed || g.stopped) {
            hold(0);
            if (!p->moving && (!acc_is_exit(&g.to) || g.closed || ++g.there > 20)) {
                judge(p);
            }
            return;
        }
        follow(p);
        return;
    }
    if (nav_route_mode() == NAV_OFF && !p->moving && (!acc_is_exit(&g.to) || ++g.there > 20)) {
        judge(p);                       /* (over a border the zone changes a moment later) */
    }
}

/* `play`: the next thing to go to, or the end. */
static void play(const AccPlayer *p)
{
    const AccSearch *reach = nav_reach();
    const int n = acc_world_things();
    int i, k, best = -1, far = 0, all = 0, had = 0;

    if (!p->free || p->moving || acc_world_ride() != ACC_RIDE_NONE) {
        g.wait = 0;
        hold(acc_world_ride() == ACC_RIDE_STOPPED ? BW_KEY_DOWN : 0u);     /* as it is said: hold down to get out */
        if (!p->free) {
            read_on(12000, "sweep: scene|a scene in the puzzle does not end\n");
        }
        return;
    }
    hold(0);
    g.held_up = 0;
    if (++g.wait < 40 || reach == NULL) {
        return;
    }
    if (p->zone != g.zone && g.entries < 5) {
        g.entries++;                    /* a lift back up to the hall: in again */
        go_to(&g.in[0]);
        return;
    }
    if (p->zone != g.zone) {
        fprintf(stderr, "sweep: play|%d|0|FAIL|0||(0, 0, 0)|out of the place, in zone %d|\n", g.zone, p->zone);
        g.play = 0;
        g.spot = g.spots;
        next_spot();
        return;
    }
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);
        AccGoal goal;
        int d, rank;

        if (t->category == ACC_C_PLACE || t->category == ACC_C_WILD || t->hops > 0) {
            continue;
        }
        for (k = 0; k < g.things && g.key[k] != t->key; k++) {
        }
        if (k == g.things) {
            if (k == KEYS) {
                continue;
            }
            g.key[g.things++] = t->key;
        }
        goal = nav_goal(t);
        d = acc_path_reach(reach, &goal);
        if (acc_is_exit(t) && t->to_zone != g.zone) {
            g.seen[k] |= d >= 0;        /* not left by it */
            continue;
        }
        if (d < 0 || (g.seen[k] && !works(t)) || g.uses[k] >= 25 || g.tries[k] >= 40 || (!g.seen[k] && g.tries[k] >= 4)) {
            continue;
        }
        rank = g.seen[k] ? 1000000 * (1 + g.uses[k]) + d : d;       /* something new before a switch once more */
        if (t->machine == ACC_MACHINE_RIDE && t->state != NULL && strstr(t->state, "no cart") != NULL) {
            rank += 500000000;
        }
        if (best < 0 || rank < far) {
            best = i;
            far = rank;
            g.thing = k;
        }
    }
    for (k = 0; k < g.things; k++) {
        const AccThing *t = nav_thing_by_key(g.key[k]);

        all += t != NULL;
        had += t != NULL && g.seen[k];
    }
    g.idle = best >= 0 && far >= 500000000 ? g.idle + 1 : 0;
    if (had < all && (best < 0 || g.idle > 3) && g.entries < 5) {
        /* a wrong switch: out of the Gym and in again, as a player would */
        g.entries++;
        g.idle = 0;
        memset(g.tries, 0, sizeof g.tries);
        go_to(&g.in[0]);
        return;
    }
    if (best < 0 || had == all || g.idle > 3) {
        for (k = 0; k < g.things; k++) {
            const AccThing *t = nav_thing_by_key(g.key[k]);

            if (t != NULL && !g.seen[k]) {
                fprintf(stderr, "sweep: play never|%d|%s|(%d, %d, %d)\n", g.zone, t->name, t->at.x, t->at.z, t->at.h);
            }
        }
        fprintf(stderr, "sweep: play|%d|0|%s|0||(0, 0, 0)|%d of %d things reached, in again %d times|\n", g.zone, had == all ? "ok" : "FAIL", had, all, g.entries);
        g.play = 0;
        g.spot = g.spots;
        next_spot();
        return;
    }
    g.way = g.way == W_HAND ? W_AUTO : W_HAND;
    begin_walk(p, acc_world_thing(best));
}

/* ... and what it does there: push on to get in, or A. */
static void work(const AccPlayer *p)
{
    const int rides = g.to.machine >= ACC_MACHINE_HOP;

    g.wait++;
    if (!p->free || acc_world_ride() != ACC_RIDE_NONE) {
        if (!p->free && acc_world_ride() == ACC_RIDE_NONE && ++g.held_up % 24 == 0 && g.held_up > 24) {
            (void)bw_input_inject(BW_KEY_A, 2);     /* "Pull the lever?" */
        }
        hold(0);
        if (g.held_up > 3000 || acc_world_ride() != ACC_RIDE_NONE) {
            g.held_up = 0;
            g.wait = 0;
            g.state = S_PLAY;
        }
        return;
    }
    if (g.held_up > 0 || g.wait > (rides ? 2400 : 60)) {
        hold(0);
        g.wait = g.held_up = 0;
        g.state = S_PLAY;
        return;
    }
    if (rides) {
        hold(k_key[(g.face >= 0 ? g.face : p->dir) & 3]);     /* "push on to get in" */
    } else if (g.to.step_on == 0) {
        hold(g.wait > 10 && g.wait < 14 ? BW_KEY_A : g.wait < 6 && g.face >= 0 && g.face != p->dir ? k_key[g.face] : 0u);
    }
}

/* `use`: A at the end of the way. */
static void answer(const AccPlayer *p)
{
    g.wait++;
    if (g.wait == 10) {
        (void)bw_input_script_press(now(), BW_KEY_A, 3);
    }
    if (g.wait >= 10 && !p->free) {
        if (g.phase == 0) {
            g.phase = 1;
            g.held_up = 0;
            result("answers", g.to.name);
        }
        read_on(4000, "");
        return;
    }
    if (g.wait > 70 && (g.phase == 0 || p->free)) {
        if (g.phase == 0) {
            result("NO ANSWER", g.said);
        }
        g.phase = 0;
        g.way++;
        g.state = S_PICK;
        g.fresh = 0;
    }
}

/* ---- by ear ------------------------------------------------------------ */

static void judge_sample(const Sample *s, int stood)
{
    char d[300];
    const char *bad = NULL;

    switch (s->kind) {
    case E_WALL:   bad = g.tones[NAV_TONE_WALL] != 1 ? "no knock, or more than one" : g.words != 0 ? "words at a plain wall" : NULL; break;
    case E_LEDGE:  bad = g.tones[NAV_TONE_LEDGE] < 1 || (g.tone_dir[NAV_TONE_LEDGE] & 1 << s->dir) == 0 ? "the ledge did not sound" : NULL; break;
    case E_DOOR:   bad = g.tones[NAV_TONE_DOOR] < 1 || (g.tone_dir[NAV_TONE_DOOR] & 1 << s->dir) == 0 ? "the door did not sound" : NULL; break;
    case E_GRASS:  bad = strstr(g.heard, "all grass]") == NULL && strstr(g.heard, "ark grass]") == NULL ? "the grass was not said" : NULL; break;
    case E_LEAVE:  bad = strstr(g.heard, "[Out of the grass]") == NULL ? "leaving the grass was not said" : NULL; break;
    case E_ICE:    bad = strstr(g.heard, "[On ice]") == NULL ? "the ice was not said" : NULL; break;
    case E_SAND:   bad = strstr(g.heard, "[Quicksand") == NULL ? "the quicksand was not said" : NULL; break;
    case E_OPEN:   bad = g.words + g.tones[0] + g.tones[1] + g.tones[2] != 0 ? "something sounded on open ground" : NULL; break;
    case E_WATER:  bad = strstr(g.heard, "[water]") == NULL ? "the water was not said" : g.words != 1 ? "more than one word" : NULL; break;
    default:       bad = g.words == 0 ? "nothing was said" : g.words != 1 ? "more than one line" : g.tones[NAV_TONE_WALL] != 0 ? "a knock too" : NULL; break;
    }
    if (s->kind == E_PERSON && bad != NULL && !stood) {
        fprintf(stderr, "sweep: ear skipped|%d|%s walked off|(%d, %d)\n", g.zone, k_ear[s->kind], s->at.x, s->at.z);
        return;
    }
    if (s->kind == E_OPEN && bad != NULL && g.words == 1 && g.tones[0] + g.tones[1] + g.tones[2] == 0) {
        const int n = acc_world_things();
        int i;

        for (i = 0; i < n; i++) {
            const AccThing *t = acc_world_thing(i);

            if (t->category == ACC_C_PERSON && strncmp(g.heard + 1, t->name, strlen(t->name)) == 0) {
                fprintf(stderr, "sweep: ear skipped|%d|somebody came by|(%d, %d)\n", g.zone, s->at.x, s->at.z);
                return;
            }
        }
    }
    snprintf(d, sizeof d, "%s; heard %s knocks %d doors %d ledges %d", bad != NULL ? bad : "", g.heard, g.tones[NAV_TONE_WALL], g.tones[NAV_TONE_DOOR],
             g.tones[NAV_TONE_LEDGE]);
    memset(&g.to, 0, sizeof g.to);
    g.to.category = s->kind;
    g.to.at = s->at;
    snprintf(g.to.name, sizeof g.to.name, "%s, %s", k_ear[s->kind], k_dir[s->dir]);
    result(bad != NULL ? "FAIL" : "ok", d);
}

/* In from the tile before it, a stop, then six pushes' time against it. */
static void listen(const AccPlayer *p)
{
    const Sample *s = g.sample >= 0 && g.sample < g.nsample ? &g.s[g.sample] : NULL;

    if (g.phase == 9) {
        Spot at;

        if (++g.sample >= g.nsample) {
            g.way = 0;
            next_spot();
            return;
        }
        s = &g.s[g.sample];
        at.at = s->from;
        at.dir = s->first;
        go_to(&at);
        g.phase = 0;
        return;
    }
    g.wait++;
    if (g.phase == 0) {                 /* arrived at `from` */
        memset(g.tones, 0, sizeof g.tones);
        memset(g.tone_dir, 0, sizeof g.tone_dir);
        g.words = 0;
        g.heard[0] = 0;
        g.frames = g.lines = g.strayed = 0;
        g.was = p->at;
        g.wait = 0;
        g.phase = p->at.x == s->from.x && p->at.z == s->from.z && p->at.h == s->from.h ? 1 : 8;
        return;
    }
    if (g.phase > 1 && g.phase < 8 && !p->free) {
        g.phase = 8;                    /* the place starts a scene */
    }
    if (g.phase == 8) {
        hold(0);
        fprintf(stderr, "sweep: ear skipped|%d|%s|(%d, %d)\n", g.zone, k_ear[s->kind], s->at.x, s->at.z);
        g.phase = 9;
        return;
    }
    if (g.phase == 1) {                 /* the first step(s) */
        const int there = same_tile(&p->at, &s->at);

        hold(there ? 0 : k_key[s->first]);
        if (there && !p->moving) {
            g.phase = s->kind == E_OPEN ? 4 : 2;
            g.wait = 0;
        } else if (!p->free || g.wait > (s->kind == E_OPEN ? 120 : 400)) {
            hold(0);
            g.phase = 8;
        }
        return;
    }
    if (g.phase == 2) {
        if (g.wait == 10 && s->kind != E_LEDGE && s->kind != E_DOOR) {
            g.words = 0;                /* what the step itself said */
            g.heard[0] = 0;
            g.tones[NAV_TONE_WALL] = 0;
        }
        if (g.wait > 10) {
            g.phase = 3;
            g.wait = 0;
        }
        return;
    }
    if (g.phase == 3) {
        const int step = s->kind == E_GRASS || s->kind == E_LEAVE || s->kind == E_ICE || s->kind == E_SAND;
        const int gone = !same_tile(&p->at, &s->at);

        hold(step && gone ? 0 : s->kind == E_LEDGE || s->kind == E_DOOR ? 0 : k_key[s->dir]);
        if (g.wait > (s->kind == E_LEDGE || s->kind == E_DOOR ? 5 : 60) || (step && gone && g.wait > 40)) {
            hold(0);
            g.phase = 4;
            g.wait = 0;
        }
        return;
    }
    if (g.wait > 6) {
        judge_sample(s, p->at.x == s->at.x && p->at.z == s->at.z && beside_of(&s->at, p->how, ACC_STEP_BLOCKED) >> s->dir & 1);
        g.phase = 9;
    }
}

/* ---- the frame ---------------------------------------------------------- */

void nav_sweep_tick(void)
{
    static int on = -1;
    const AccPlayer *p = nav_player();
    int i;

    if (on < 0) {
        const char *w = getenv("EIDOS_ACCESS_SWEEP_WAYS"), *from = getenv("EIDOS_ACCESS_SWEEP_FROM");

        g.todo = getenv("EIDOS_ACCESS_SWEEP");
        on = g.todo != NULL && EVENT_MAPCHANGE_CreateWarpEventPlain != NULL && EVENT_MAPCHANGE_CreateRailWarpEvent != NULL && GAMESYSTEM_SetEvent != NULL
          && GAMESYSTEM_GetEvent != NULL;
        for (i = 0; i < WAYS; i++) {
            g.ways[i] = w != NULL ? strstr(w, k_way[i]) != NULL : i != W_USE;
        }
        g.all_moves = w != NULL && strstr(w, "moves") != NULL;
        if (g.all_moves && strstr(w, "auto") == NULL && strstr(w, "hand") == NULL && strstr(w, "run") == NULL) {
            g.ways[W_AUTO] = g.ways[W_HAND] = 1;
        }
        g.all_play = w != NULL && strstr(w, "play") != NULL;
        g.use_from = from != NULL ? atoi(from) : 0;
        g.state = S_ZONE;
    }
    if (!on || (p == NULL && g.state == S_ZONE)) {
        return;
    }
    if (p == NULL) {
        read_on(20000, "sweep: scene|another program came up and does not end\n");
        return;
    }
    if (g.state == S_GO) {
        go(p);
        return;
    }
    if (g.state == S_BROWSE) {
        browse();
        return;
    }
    if (g.state == S_ANSWER) {
        answer(p);
        return;
    }
    if (g.state == S_PLAY) {
        play(p);
        return;
    }
    if (g.state == S_WORK) {
        work(p);
        return;
    }
    if (g.state == S_SAMPLE) {
        listen(p);
        return;
    }
    if (g.state == S_ZONE) {
        if (p->free && !p->moving && ++g.wait > 60) {
            g.wait = 0;
            next_zone();
        }
        return;
    }
    if (g.state == S_WARP) {
        if (p->free && warp()) {
            g.state = S_ARRIVE;
            g.wait = g.held_up = 0;
            g.fresh = 0;
        } else {
            read_on(12000, "");
        }
        return;
    }
    if (g.state == S_ARRIVE) {
        if (!p->free || p->moving) {
            g.wait = 0;
            read_on(12000, "sweep: scene|a scene that does not end holds whoever comes in\n");
            return;
        }
        if (++g.wait < 24) {
            return;
        }
        if (p->zone != g.zone || p->at.x != g.want.at.x || p->at.z != g.want.at.z || p->at.h != g.want.at.h) {
            if (++g.lines > 100000 || g.way != W_EAR) {
                static int told_zone = -1, told_spot = -1;

                if (told_zone != g.zone || told_spot != g.spot) {
                    told_zone = g.zone;
                    told_spot = g.spot;
                    fprintf(stderr, "sweep: entered elsewhere|%d|%d|(%d, %d, %d) wanted, now zone %d (%d, %d, %d)%s\n", g.zone, g.spot, g.want.at.x, g.want.at.z,
                            g.want.at.h, p->zone, p->at.x, p->at.z, p->at.h, g.held_up > 600 ? ", a scene" : "");
                }
            }
            if (p->zone != g.zone && g.way == W_EAR) {
                g.state = S_SAMPLE;
                g.phase = 9;
                return;
            }
            if (p->zone != g.zone) {
                next_spot();
                return;
            }
        }
        g.fresh = 1;
        g.state = g.way == W_EAR ? S_SAMPLE : S_PICK;
        return;
    }
    pick(p);
}
