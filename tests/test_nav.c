/*
 * tests/test_nav.c -- the list, the directions and the auto-walk
 * (engine/access/field.c, nav.c, nav_route.c, nav_path.c) in a small world of
 * its own, with a player who walks as the game's does: a press the other way
 * turns first, a step takes eight frames and cannot be stopped.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../engine/access/nav_int.h"
#include "input.h"
#include "settings.h"

#define W 24
#define H 12

static const char *const k_rows[H] = {
    "########################",
    "#......#...............#",
    "#......#...#####.......#",
    "#......#...#...#.......#",
    "#......#...#.#.#.......#",
    "#..........#.#.#.......#",
    "#......#...#####.......#",
    "#......#.......#.......#",
    "#......#\"\"\"\"\"\"\"#.......#",
    "#......#.......D.......#",
    "#......#.......#.......#",
    "########################",
};

enum { PERSON, SIGN, DOOR, ISLAND, WILD, THINGS };
static int g_things = WILD;
static AccThing g_t[THINGS];
static AccPlayer g_p;
static int g_step_left, g_battle, g_map = 1;
static u32 g_change = 1, g_held, g_messages;
static int g_hold[12];
static char g_said[8192];
static int g_failed;
static const char *g_screen = "field";

/* ---- what the layer calls ------------------------------------------ */

static int g_ride = ACC_RIDE_NONE;
int acc_world_ride(void) { return g_ride; }
static int g_rods, g_maybe_n;           /* the Dowsing Machine */
static AccTile g_maybe[8];
int acc_world_rods(void) { return g_rods; }
const char *acc_world_rods_word(int level) { (void)level; return "up"; }
int acc_world_rods_maybe(int i, AccTile *t) { if (i >= g_maybe_n) return 0; t->x = g_maybe[i].x; t->z = g_maybe[i].z; return 1; }
int acc_world_push(const AccSearch *reach, const AccTile *closed, int going, AccPush *out) { (void)reach; (void)closed; (void)going; (void)out; return 0; }
int acc_world_hole(const AccSearch *reach, const AccTile *hole) { (void)reach; (void)hole; return ACC_HOLE_NONE; }
int acc_world_strength_on(void) { return 0; }
static int g_dark;
int acc_world_dark(void) { return g_dark; }
int acc_world_unseen(const AccThing *t) { return g_dark && (abs(t->at.x - g_p.at.x) > 1 || abs(t->at.z - g_p.at.z) > 1); }
int acc_world_ride_at(void) { return -1; }
static AccLead g_step = { .act = -1 };    /* the next one on the way to the Leader; act -1: none */
static u32 g_puzzle;
static int g_out;                       /* the exits lead out of a Gym */
int acc_world_leads_out(const AccThing *t) { return g_out && acc_is_exit(t); }
int acc_world_lead(const AccSearch *reach, int end, AccLead *out) { (void)reach; (void)end; *out = g_step; out->state = g_puzzle; return g_step.act >= 0; }
u32 acc_world_lead_state(void) { return g_puzzle; }
static int g_first;                     /* the Leader can be walked to, and something comes first */
int acc_world_lead_first(void) { return g_first; }
static const char *g_hint = "";
const char *acc_world_hint(int zone) { (void)zone; return g_hint; }
static u32 g_read;
void acc_world_was_read(u32 key) { g_read = key; }
int acc_world_player(AccPlayer *out) { *out = g_p; return g_map; }
int acc_world_things(void) { return g_things; }
const AccThing *acc_world_thing(int i) { return i >= 0 && i < g_things ? &g_t[i] : NULL; }
const char *acc_world_zone_name(int zone) { return zone == 1 ? "Test Town" : "Test Route"; }
const char *acc_world_place(int zone) { return acc_world_zone_name(zone); }
const char *acc_season_name(void) { return "Winter"; }
const char *acc_clock(void) { return "17:45"; }
const char *acc_daytime(void) { return ""; }
const char *ui_game_line(int arc, int member, u32 index) { (void)arc; (void)member; (void)index; return ""; }
int acc_fishing(void) { return 0; }
int acc_world_mark(char *who, int cap, int *mark) { (void)who; (void)cap; (void)mark; return 0; }
const char *acc_weather_name(void) { return ""; }
/* "press {A}": the braces away, as if every key had its button's name */
const char *acc_keys(const char *text)
{
    static char out[900];
    int n = 0;

    for (; *text != '\0' && n < (int)sizeof out - 1; text++) {
        if (*text != '{' && *text != '}') {
            out[n++] = *text;
        }
    }
    out[n] = '\0';
    return out;
}
int app_board_read(void) { return 0; }
int app_cgear_key(unsigned mods) { (void)mods; return 0; }
u32 acc_world_change(void) { return g_change; }
static u32 g_machines;
u32 acc_world_machines(void) { return g_machines; }
static AccThing g_wonder;               /* a phenomenon; special 0: none */
int acc_world_phenomenon(AccThing *out) { *out = g_wonder; return g_wonder.special != 0; }
int acc_world_patch_at(const AccTile *t) { return t->map == 1 && k_rows[t->z][t->x] == '"' ? 0 : -1; }
int acc_world_patch_of(const AccThing *t) { return t->category == ACC_C_WILD && t->special == 0 ? 0 : -1; }
u32 acc_world_risk(const AccTile *t) { return acc_world_patch_at(t) >= 0 ? ACC_RISK_WILD : 0u; }
u32 acc_world_first_exit(const AccSearch *reach, const AccGoal *goal, int zone, int pass) { (void)pass; (void)reach; (void)goal; (void)zone; return 0; }
void acc_world_offset(const AccTile *from, const AccTile *to, int *dx, int *dz) { *dx = to->x - from->x; *dz = to->z - from->z; }
int acc_world_other_season(const AccTile *from, const AccGoal *goal, int zone) { (void)from; (void)goal; (void)zone; return 0; }
const char *acc_world_field_move(int kind, int *known) { *known = 0; return kind == 0 ? "Surf" : kind == ACC_MOVE_FLASH ? "Flash" : "Cut"; }
int acc_world_exit_to(int i, AccTile *out) { (void)i; (void)out; return 0; }
void acc_world_step(const AccTile *from, int dir, int how, AccStep *out)
{
    const AccTile n = acc_tile_next(*from, dir);
    const char c = n.x < 0 || n.z < 0 || n.x >= W || n.z >= H ? '#' : k_rows[n.z][n.x];
    int i;

    (void)how;
    memset(out, 0, sizeof *out);
    out->thing = -1;
    out->to = n;
    out->cost = c == '"' ? 3 : 1;
    out->terrain = c == '"' ? ACC_T_GRASS : 0;
    out->kind = c == '#' ? ACC_STEP_NO : c == 'D' ? ACC_STEP_WARP : ACC_STEP_OK;
    if (c == 'D') {
        out->thing = DOOR;
    }
    for (i = 0; i < DOOR; i++) {
        if (g_t[i].at.x == n.x && g_t[i].at.z == n.z) {
            out->kind = ACC_STEP_BLOCKED;
            out->thing = i;
        }
    }
}

void acc_say(unsigned how, const char *s)
{
    size_t n = strlen(g_said);

    if (s != NULL && s[0] != '\0') {
        snprintf(g_said + n, sizeof g_said - n, "%s%s|", (how & ACC_NOW) ? "" : "+", s);
    }
}
void acc_sayf(unsigned how, const char *fmt, ...)
{
    char s[256];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(s, sizeof s, fmt, ap);
    va_end(ap);
    acc_say(how, s);
}
const char *acc_screen_name(void) { return g_screen; }
u32 acc_message_count(void) { return g_messages; }
void *ui_game_system(void) { return &g_p; }
const char *acc_message_last(void) { return ""; }
int acc_battle_on(void) { return g_battle; }
int acc_on_pad(void) { return 0; }
const char *ui_tr(const char *en) { return en; }
const char *ui_trf(const char *fmt) { return fmt; }
int eidos_ui_text_wanted(void) { return 0; }
static int g_detail = 1, g_full_route, g_cardinal, g_hide_unreachable;
int eidos_settings_get(int id)
{
    if (id == EIDOS_OPT_NAV_DETAIL) {
        return g_detail;
    }
    if (id == EIDOS_OPT_NAV_GUIDANCE) {
        return g_full_route;
    }
    if (id == EIDOS_OPT_NAV_DIRECTIONS) {
        return g_cardinal;
    }
    return id == EIDOS_OPT_NAV_HIDE_UNREACHABLE ? g_hide_unreachable : 0;
}
int bw_overlay_is_loaded(u32 id) { (void)id; return 0; }
u32 bw_input_player_buttons(void) { return g_held; }
u32 bw_input_frame_number(void) { static u32 n; return ++n; }
u32 bw_input_raw_buttons(void) { return g_held; }
void bw_input_inject_clear(void) { memset(g_hold, 0, sizeof g_hold); }
int bw_input_inject(u32 buttons, u32 frames)
{
    int i;

    for (i = 0; i < 12; i++) {
        if ((buttons & (1u << i)) != 0 && g_hold[i] < (int)frames) {
            g_hold[i] = (int)frames;
        }
    }
    return 0;
}

/* ---- the game ------------------------------------------------------- */

static void frame(void)
{
    static const u32 key[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    u32 in = g_held;
    int i, dir = -1;

    for (i = 0; i < 12; i++) {
        if (g_hold[i] > 0) {
            in |= 1u << i;
            g_hold[i]--;
        }
    }
    if ((in & BW_KEY_A) != 0) {
        acc_say(ACC_NOW, "THE GAME GOT A");
    }
    for (i = 0; i < 4; i++) {
        if ((in & key[i]) != 0) {
            dir = i;
        }
    }
    if (g_step_left > 0 && --g_step_left == 0) {
        g_p.moving = 0;
        if (k_rows[g_p.at.z][g_p.at.x] == 'D') {
            g_p.at.map = 2;             /* through the door */
            g_p.zone = 1;
        }
    }
    if (g_step_left == 0 && g_p.free && dir >= 0 && g_p.at.map == 1) {
        AccStep st;

        if (dir != g_p.dir) {
            g_p.dir = dir;
            g_p.moving = 1;
            g_step_left = 4;
        } else {
            acc_world_step(&g_p.at, dir, 0, &st);
            if (st.kind == ACC_STEP_OK || st.kind == ACC_STEP_WARP) {
                g_p.at = st.to;
                g_p.moving = 1;
                g_step_left = 8;
            }
        }
    }
    acc_group_field.tick();
}

static void frames(int n)
{
    while (n-- > 0) {
        frame();
    }
}

static const char *key(int sc, unsigned mods, int n)
{
    g_said[0] = '\0';
    (void)acc_group_field.key(sc, mods);
    frames(n);
    return g_said;
}

/* A button pressed with L: the walk's command keys as binds.c has them. */
static const char *pad(u32 button)
{
    g_said[0] = '\0';
    if ((acc_group_field.at() & ACC_AT_WALK) != 0) {
        (void)acc_group_field.key((button & (BW_KEY_LEFT | BW_KEY_UP)) != 0 ? 13 : (button & (BW_KEY_RIGHT | BW_KEY_DOWN)) != 0 ? 15
                                  : button == BW_KEY_Y ? 19 : 14,
                                  (button & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_X)) != 0 ? ACC_MOD_SHIFT : 0u);
    }
    frames(4);
    return g_said;
}

static void expect(const char *what, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL %s:\n  got  %s\n  want %s\n", what, got, want);
        g_failed++;
    }
}

static void put(int x, int z, int dir)
{
    memset(&g_p, 0, sizeof g_p);
    g_p.at.map = 1;
    g_p.at.x = (s16)x;
    g_p.at.z = (s16)z;
    g_p.dir = dir;
    g_p.free = g_p.grid = 1;
    g_step_left = 0;
    g_held = 0;
    frames(3);
}

static void thing(int i, int cat, const char *name, int x, int z)
{
    memset(&g_t[i], 0, sizeof g_t[i]);
    g_t[i].category = cat;
    snprintf(g_t[i].name, sizeof g_t[i].name, "%s", name);
    g_t[i].at.map = 1;
    g_t[i].at.x = (s16)x;
    g_t[i].at.z = (s16)z;
    g_t[i].w = g_t[i].d = 1;
    g_t[i].faces = -1;
    g_t[i].to_zone = -1;
    g_t[i].key = 100u + (u32)i;
}

#define J 13
#define K 14
#define L 15
#define P 19
#define SHIFT ACC_MOD_SHIFT

int main(void)
{
    int i;

    thing(PERSON, ACC_C_PERSON, "Youngster", 9, 3);
    thing(SIGN, ACC_C_SIGN, "sign", 5, 1);
    thing(DOOR, ACC_C_DOOR, "Pokemon Center", 15, 9);
    thing(ISLAND, ACC_C_ITEM, "item", 12, 4);
    g_t[DOOR].step_on = 1;
    put(3, 5, ACC_UP);

    /* the list */
    expect("first", key(L, 0, 1), "sign, 4 up, 2 right, 1 of 4|");
    expect("next", key(L, 0, 1), "Youngster, person, 2 up, 6 right, 2 of 4|");
    expect("last, unreachable", key(L, 0, 1), "Pokemon Center, exit, 4 down, 12 right, 3 of 4|");
    expect("back", key(J, 0, 1), "Youngster, person, 2 up, 6 right, 2 of 4|");
    /* something that goes between two presses is stepped over, not "Nothing here" */
    {
        const u32 was = g_t[DOOR].key;

        g_t[DOOR].key = 0x7FFFFFFFu;
        expect("over a gap", key(L, 0, 1), "item, 1 up, 9 right, 4 of 4|");
        g_t[DOOR].key = was;
        expect("back over the gap", key(J, 0, 1), "Pokemon Center, exit, 4 down, 12 right, 3 of 4|");
        expect("and on", key(J, 0, 1), "Youngster, person, 2 up, 6 right, 2 of 4|");
    }
    g_hide_unreachable = 1;
    expect("filter retains the exit", key(L, 0, 1), "Pokemon Center, exit, 4 down, 12 right, 3 of 3|");
    expect("filter skips the enclosed item", key(L, 0, 1), "sign, 4 up, 2 right, 1 of 3|");
    g_hide_unreachable = 0;
    (void)key(L, 0, 1);
    expect("exits", key(L, SHIFT, 1), "Doors, Pokemon Center, 4 down, 12 right, 1 of 1|");
    expect("people", key(L, SHIFT, 1), "People, Youngster, 2 up, 6 right, 1 of 1|");
    g_t[PERSON].turned = ACC_LEFT + 1;
    expect("which way a trainer faces", key(L, 0, 1), "Youngster, 2 up, 6 right, faces left, 1 of 1|");
    g_t[PERSON].turned = 0;
    g_t[PERSON].creature = 1;
    expect("a Pokemon is no person", key(L, 0, 1), "Youngster, Pok\xC3\xA9mon, 2 up, 6 right, 1 of 1|");
    g_t[PERSON].creature = 0;
    expect("where", key(P, 0, 1), "Test Route, Winter, 17:45, tile 3 5, facing up, ahead: free|");

    g_detail = 0;
    expect("brief route to spoken selection", key(K, 0, 1), "6 steps right|");
    nav_route_stop(0);
    nav_choose(&g_t[PERSON]);
    expect("brief names an unspoken selection", key(K, 0, 1), "Youngster, 7 steps, 6 right|");
    nav_route_stop(0);
    (void)key(L, 0, 1);
    g_full_route = 1;
    expect("full route names both legs at once", key(K, 0, 1), "6 steps right, 1 step up|");
    g_said[0] = '\0';
    frames(12);
    expect("full route is not repeated each frame", g_said, "");
    g_held = BW_KEY_RIGHT;
    frames(4 + 8 * 6);
    g_held = 0;
    frames(10);
    expect("full route stays quiet at the announced turn", g_said, "");
    g_held = BW_KEY_RIGHT;
    frames(4);
    g_held = 0;
    frames(20);
    expect("full route speaks a replacement after going off course", g_said, "2 steps up|");
    nav_route_stop(0);
    put(3, 5, ACC_UP);
    g_full_route = 0;
    g_detail = 1;

    g_cardinal = 1;
    expect("grid up is north", nav_dir_word_at(ACC_UP, 1), "north");
    expect("grid down is south", nav_dir_word_at(ACC_DOWN, 1), "south");
    expect("grid left is west", nav_dir_word_at(ACC_LEFT, 1), "west");
    expect("grid right is east", nav_dir_word_at(ACC_RIGHT, 1), "east");
    expect("rail directions stay relative to the controls", nav_dir_word_at(ACC_RIGHT, 1 | ACC_MAP_CURVED), "right");
    expect("unresolved movement directions stay relative to the controls", nav_dir_word_at(ACC_UP, -1), "up");
    g_t[PERSON].turned = ACC_LEFT + 1;
    expect("cardinal scanner and trainer facing", key(L, 0, 1), "Youngster, 2 north, 6 east, faces west, 1 of 1|");
    g_t[PERSON].turned = 0;
    expect("cardinal player heading", key(P, 0, 1), "Test Route, Winter, 17:45, tile 3 5, facing north, ahead: free|");
    expect("cardinal step by step", key(K, 0, 1), "Youngster, 7 steps, 6 east|");
    nav_route_stop(0);
    g_full_route = 1;
    expect("cardinal directions across two legs", key(K, 0, 1), "Youngster, 7 steps, 6 steps east, 1 step north|");
    nav_route_stop(0);
    g_full_route = 0;
    g_detail = 0;
    g_full_route = EIDOS_GUIDANCE_ON_DEMAND;
    expect("on-demand route", key(K, 0, 1), "6 east, 1 north|");
    expect("on demand repeats on K", key(K, 0, 1), "6 east, 1 north|");
    g_said[0] = '\0';
    g_held = BW_KEY_RIGHT;
    frames(4 + 8);
    g_held = 0;
    frames(5);
    expect("on demand does not track movement", g_said, "");
    expect("on demand recalculates from the current tile", key(K, 0, 1), "5 east, 1 north|");
    put(3, 5, ACC_UP);
    g_full_route = 0;
    g_detail = 1;
    g_cardinal = 0;

    /* the auto-walk stops beside the person and faces them */
    expect("walk", key(K, SHIFT, 400), "Walking to Youngster, 7 steps|Arrived, Youngster|");
    if (g_p.at.x != 9 || g_p.at.z != 4 || g_p.dir != ACC_UP) {
        printf("FAIL: stands at %d %d facing %d\n", g_p.at.x, g_p.at.z, g_p.dir);
        g_failed++;
    }

    /* through the door; the grass has no way round */
    (void)key(J, SHIFT, 1);
    expect("into the door", key(K, SHIFT, 600), "Walking to Pokemon Center, 11 steps|+Tall grass|+Out of the grass|Test Town|");

    /* directions, followed by hand */
    put(3, 5, ACC_UP);
    (void)key(L, SHIFT, 1);
    expect("directions", key(K, 0, 5), "Youngster, 7 steps, 6 right|");
    g_said[0] = '\0';
    g_held = BW_KEY_RIGHT;
    frames(4 + 8 * 6);
    g_held = 0;
    frames(10);
    expect("the turn", g_said, "1 up|");
    g_said[0] = '\0';
    g_held = BW_KEY_RIGHT;              /* past it */
    frames(4);
    g_held = 0;
    frames(20);
    expect("off the way", g_said, "2 up|");
    g_said[0] = '\0';
    g_held = BW_KEY_UP;
    frames(4 + 8 * 2);
    g_held = 0;
    frames(20);
    expect("the end", g_said, "Arrived, face left|");

    /* any key stops; a battle does not */
    put(3, 5, ACC_UP);
    (void)key(K, SHIFT, 20);
    expect("a key stops it", key(44, 0, 60), "Stopped|");
    (void)key(K, SHIFT, 20);
    g_said[0] = '\0';
    g_held = BW_KEY_B;
    frames(3);
    g_held = 0;
    frames(60);
    expect("a button stops it", g_said, "Stopped|");
    put(3, 5, ACC_UP);
    (void)key(K, SHIFT, 20);
    g_said[0] = '\0';
    g_battle = 1;
    g_p.free = 0;
    g_held = BW_KEY_A;
    frames(1);
    g_held = 0;
    frames(100);
    g_battle = 0;
    g_p.free = 1;
    g_said[0] = '\0';
    frames(300);
    expect("on after a battle", g_said, "+Walking on|Arrived, Youngster|");

    /* nothing leads there */
    put(3, 5, ACC_UP);
    (void)key(L, SHIFT, 1);
    expect("unreachable", key(K, 0, 20), "No way there|");
    /* a person in the only gap; they step aside */
    thing(SIGN, ACC_C_PERSON, "Lass", 7, 5);
    g_change++;
    (void)key(J, SHIFT, 1);
    expect("somebody in the way", key(L, 0, 1), "Youngster, 2 up, 6 right, 2 of 2|");
    expect("waits", key(K, SHIFT, 100), "Walking to Youngster, 7 steps, Lass is in the way|");
    thing(SIGN, ACC_C_PERSON, "Lass", 5, 2);
    g_change++;
    g_said[0] = '\0';
    frames(200);
    expect("goes on", g_said, "Arrived, Youngster|");

    /* the pad's table */
    put(3, 5, ACC_UP);
    expect("pad next", pad(BW_KEY_RIGHT), "Lass, 3 up, 2 right, 1 of 2|");
    expect("pad kind", pad(BW_KEY_DOWN), "Items, item, 1 up, 9 right, 1 of 1|");
    expect("pad where", pad(BW_KEY_Y), "Test Route, Winter, 17:45, tile 3 5, facing up, ahead: free|");
    (void)pad(BW_KEY_A);
    frames(3);                          /* one frame for each try over other floors */
    expect("pad directions", g_said, "No way there|");
    if (g_p.at.x != 3 || g_p.at.z != 5) {
        printf("FAIL: the pad walked the player\n");
        g_failed++;
    }
    g_p.free = 0;
    frames(1);
    expect("no pad command in a talk", acc_group_field.at() == 0u ? "none" : "some", "none");
    g_p.free = 1;

    /* a wall, once */
    put(1, 1, ACC_UP);
    g_said[0] = '\0';
    g_held = BW_KEY_UP;
    frames(60);
    g_held = 0;
    frames(5);
    g_held = BW_KEY_UP;
    frames(20);
    g_held = 0;
    expect("wall", g_said, "wall|");

    /* wild Pokemon: the patch by its nearest tile, a phenomenon first */
    thing(WILD, ACC_C_WILD, "tall grass, small patch", 13, 8);
    g_things = THINGS;
    g_change++;
    put(9, 5, ACC_UP);
    expect("the patch", key(L, SHIFT, 1), "Wild Pokémon, tall grass, small patch, 3 down, 1 of 1|");
    expect("into the grass", key(K, SHIFT, 200), "Walking to tall grass, small patch, 3 steps|+Tall grass|Arrived, tall grass, small patch|");
    put(9, 5, ACC_UP);
    g_wonder = g_t[WILD];
    snprintf(g_wonder.name, sizeof g_wonder.name, "dust cloud");
    g_wonder.special = ACC_DUST_CLOUD;
    g_wonder.step_on = 1;
    g_wonder.key = 900;
    g_wonder.at.x = 9;
    g_wonder.at.z = 10;
    g_said[0] = '\0';
    frames(20);
    expect("told once", g_said, "+dust cloud, 5 down|");
    g_t[WILD] = g_wonder;
    g_change++;
    (void)key(J, SHIFT, 1);
    (void)key(L, SHIFT, 1);
    expect("a warning", key(K, SHIFT, 1), "Walking to dust cloud, 5 steps, no way around the wild Pokémon, a battle would end it|");
    g_said[0] = '\0';
    g_wonder.special = 0;
    g_things = WILD;
    g_change++;
    frames(60);
    expect("gone, and the walk with it", g_said, "+The dust cloud is gone|");

    /* a part of a Gym: its state, a change told when it comes, the platform one pushes toward */
    g_things = WILD;
    thing(WILD, ACC_C_SIGN, "honey wall", 5, 8);
    g_t[WILD].machine = ACC_MACHINE;
    g_t[WILD].state = "behind bars";
    g_things = THINGS;
    g_change++;
    put(4, 8, ACC_RIGHT);
    frames(3);
    g_said[0] = '\0';
    g_t[WILD].state = "push through";
    g_change++;
    frames(3);
    expect("a machine's change", g_said, "+honey wall, push through, 1 right|");
    g_t[WILD].machine = ACC_MACHINE_RIDE;
    g_said[0] = '\0';
    g_t[WILD].state = "no cart now";
    g_change++;
    put(9, 5, ACC_UP);
    frames(3);
    expect("a cart far off", g_said, "");
    g_p.free = 0;
    frames(2);
    expect("in a talk", key(K, SHIFT, 1), "+Not now|");
    g_p.free = 1;

    /* a machine behind walls and one of another row: not in the list, and told when they change */
    g_hint = "look for a lever";
    thing(ISLAND, ACC_C_SIGN, "lever", 13, 4);
    g_t[ISLAND].machine = ACC_MACHINE_LEVER;
    thing(WILD, ACC_C_SIGN, "curtain", 5, 8);
    g_t[WILD].machine = ACC_MACHINE;
    g_t[WILD].state = "closed";
    g_t[WILD].later = 1;
    g_change++;
    put(4, 8, ACC_RIGHT);
    (void)key(L, SHIFT, 1);
    for (i = 0; i < 6 && strncmp(key(L, SHIFT, 1), "Everything", 10) != 0; i++) {
    }
    expect("kept out", key(J, 0, 1), "Pokemon Center, exit, 1 down, 11 right, 3 of 3|");
    g_said[0] = '\0';
    g_t[WILD].state = "open";
    g_change++;
    frames(3);
    expect("told all the same", g_said, "+curtain, open, 1 right|");

    /* what a machine's change brings within reach is in the list, though the player has not moved */
    g_t[WILD].later = 0;
    g_change++;
    g_machines++;
    expect("in the list now", key(L, 0, 1), "curtain, open, 1 right, 1 of 4|");

    /* a shelf counts as read once its question was answered and something was told */
    g_p.free = 0;
    frames(2);
    g_screen = "choice";
    frames(2);
    g_screen = "field";
    g_p.free = 1;
    frames(2);
    expect("asked, and no", g_read == 0 ? "not read" : "read", "not read");
    g_p.free = 0;
    g_screen = "choice";
    frames(2);
    g_screen = "field";
    g_messages++;
    frames(2);
    g_p.free = 1;
    frames(2);
    expect("asked, and read", g_read == g_t[WILD].key ? "read" : "not read", "read");

    /* to the Leader, whom nothing leads to: onto a switch, then to a lever that wants A, then there */
    g_hint = "";
    thing(PERSON, ACC_C_PERSON, "Leader Test", 13, 4);          /* in the closed room */
    g_t[PERSON].leader = ACC_LEADER_HERE;
    thing(SIGN, ACC_C_SIGN, "floor switch", 40, 1);
    thing(ISLAND, ACC_C_ITEM, "item", 41, 1);
    thing(WILD, ACC_C_SIGN, "floor switch", 5, 8);
    g_t[WILD].machine = ACC_MACHINE;
    g_t[WILD].step_on = 1;
    g_step.to = g_t[WILD];
    g_step.act = ACC_ACT_STEP;
    g_step.ride_to = -1;
    g_puzzle = 1;
    g_change++;
    g_machines++;
    put(3, 8, ACC_RIGHT);
    nav_choose(&g_t[PERSON]);
    expect("the next step", key(K, SHIFT, 60), "Leader Test, next: floor switch, 2 steps|");
    thing(WILD, ACC_C_SIGN, "lever", 6, 8);
    g_t[WILD].machine = ACC_MACHINE_LEVER;
    g_t[WILD].key = 777;
    g_t[WILD].at.z = 7;
    g_t[WILD].faces = ACC_DOWN;
    g_step.to = g_t[WILD];
    g_step.act = ACC_ACT_PULL;
    g_puzzle = 2;                       /* the switch has worked */
    g_change++;
    g_said[0] = '\0';
    frames(80);
    expect("on by itself", g_said, "next: lever, 1 step|Arrived, press A to pull it|");
    g_said[0] = '\0';
    frames(200);
    expect("waits for the player", g_said, "");
    thing(PERSON, ACC_C_PERSON, "Leader Test", 3, 10);          /* a way opens */
    g_t[PERSON].leader = ACC_LEADER_HERE;
    g_puzzle = 3;
    g_change++;
    frames(120);
    expect("and there", g_said, "Walking to Leader Test, 4 steps|Arrived, Leader Test|");

    /* a Leader whom one could walk to, but not in time (the wind of Black 2's Mistralton Gym): first to a
     * place to wait at, where the walk stands until the Gym has done something, then the straight way */
    g_first = 1;
    thing(PERSON, ACC_C_PERSON, "Leader Test", 3, 10);
    g_t[PERSON].leader = ACC_LEADER_HERE;
    memset(&g_step.to, 0, sizeof g_step.to);
    snprintf(g_step.to.name, sizeof g_step.to.name, "shelter");
    g_step.to.category = ACC_C_PLACE;
    g_step.to.at.map = 1;
    g_step.to.at.x = 5;
    g_step.to.at.z = 8;
    g_step.to.w = g_step.to.d = g_step.to.step_on = 1;
    g_step.to.faces = g_step.to.to_zone = -1;
    g_step.to.key = 0xF0000100u;
    g_step.act = ACC_ACT_WAIT;
    g_puzzle = 4;
    g_change++;
    put(3, 8, ACC_RIGHT);
    nav_choose(&g_t[PERSON]);
    expect("first to the shelter", key(K, SHIFT, 60), "Leader Test, next: shelter, 2 steps|Arrived|");
    g_said[0] = '\0';
    frames(300);
    g_p.free = 0;                       /* the Gym is at work */
    frames(60);
    expect("and it stands there", g_said, "");
    expect("on the spot", g_p.at.x == 5 && g_p.at.z == 8 ? "there" : "elsewhere", "there");
    g_puzzle = 5;                       /* the gust is over, and the Leader is in time now */
    g_step.act = -1;
    g_p.free = 1;
    frames(120);
    expect("then the straight way", g_said, "Walking to Leader Test, 3 steps|Arrived, Leader Test|");
    g_first = 0;

    /* nothing the player can do leads there: said, and no walk */
    thing(PERSON, ACC_C_PERSON, "Leader Test", 13, 4);
    g_t[PERSON].leader = ACC_LEADER_HERE;
    g_step.act = -1;
    g_change++;
    put(3, 8, ACC_RIGHT);
    nav_choose(&g_t[PERSON]);
    expect("no step", key(K, 0, 20), "No way there|");
    g_t[PERSON].leader = ACC_LEADER_GONE;
    g_t[PERSON].state = "not here now";
    expect("gone", key(K, 0, 5), "No way there, not here now|");

    /* out of the Gym: a door nothing leads to now is reached by its machines, a step at a time */
    thing(PERSON, ACC_C_PERSON, "Lass", 1, 1);
    thing(ISLAND, ACC_C_DOOR, "Test City", 13, 4);              /* in the closed room */
    thing(WILD, ACC_C_SIGN, "track switch", 5, 8);
    g_t[WILD].machine = ACC_MACHINE;
    g_t[WILD].step_on = 1;
    g_hint = "look for a switch";
    g_step.to = g_t[WILD];
    g_step.act = ACC_ACT_STEP;
    g_puzzle = 10;
    g_change++;
    put(3, 8, ACC_RIGHT);
    for (i = 0; i < 9 && strncmp(key(J, SHIFT, 1), "Doors", 5) != 0; i++) {
    }
    while (strncmp(key(L, 0, 1), "Test City", 9) != 0) {
    }
    expect("a door out of reach", g_said, "Test City, 4 up, 10 right, no way there now, 2 of 2|");
    g_out = 1;
    (void)key(L, 0, 1);
    expect("a door the machines lead to", key(L, 0, 1), "Test City, 4 up, 10 right, 2 of 2|");
    expect("the next step out", key(K, SHIFT, 60), "Test City, next: track switch, 2 steps|");
    thing(ISLAND, ACC_C_DOOR, "Test City", 15, 9);              /* a way opens */
    g_t[ISLAND].step_on = 1;
    g_puzzle = 11;
    g_change++;
    g_said[0] = '\0';
    frames(20);
    expect("on to the door", g_said, "Walking to Test City, 17 steps|");
    (void)key(44, 0, 1);
    g_out = 0;
    g_step.act = -1;
    thing(ISLAND, ACC_C_ITEM, "item", 12, 4);

    /* story events: a section of their own, one line for the two places of one event, the
     * person one waits for, and why nothing leads there, all in one call */
    g_hint = "";
    g_step.act = -1;
    thing(PERSON, ACC_C_PERSON, "Clerk", 13, 4);                /* in the closed room */
    g_t[PERSON].story = 7;
    thing(SIGN, ACC_C_STORY, "story event, Lass", 3, 1);
    g_t[SIGN].story = 8;
    g_t[SIGN].step_on = 1;
    thing(ISLAND, ACC_C_STORY, "story event, Lass", 5, 5);
    g_t[ISLAND].story = 8;
    g_t[ISLAND].step_on = 1;
    thing(WILD, ACC_C_SIGN, "sign", 3, 9);
    g_change++;
    put(3, 5, ACC_RIGHT);
    for (i = 0; i < 9 && strncmp(key(J, SHIFT, 1), "Story", 5) != 0; i++) {
    }
    expect("story, the nearest place", g_said, "Story, story event, Lass, 2 right, 1 of 2|");
    expect("story, out of reach", key(L, 0, 6), "story event, Clerk, 1 up, 10 right, no way there now, 2 of 2|");
    (void)key(J, 0, 1);
    expect("goes onto it", key(K, SHIFT, 60), "Walking to story event, Lass, 2 steps|Arrived, story event, Lass|");
    g_t[PERSON].story = g_t[SIGN].story = g_t[ISLAND].story = 0;
    thing(SIGN, ACC_C_SIGN, "sign", 5, 1);
    thing(ISLAND, ACC_C_ITEM, "item", 12, 4);
    g_change++;
    put(3, 5, ACC_RIGHT);
    for (i = 0; i < 9 && strncmp(key(J, SHIFT, 1), "Story", 5) != 0; i++) {
    }
    expect("no event, no section", i == 9 ? "none" : g_said, "none");

    /* the Dowsing Machine: a side and no place; the walk tries what the rods leave, and
     * takes the item from beside it once it is marked */
    thing(ISLAND, ACC_C_ITEM, "hidden item", 3, 5);
    g_t[ISLAND].key = ACC_KEY_HIDDEN;
    g_t[ISLAND].nowhere = 1;
    g_t[ISLAND].state = "up";
    g_rods = ACC_RODS_POINT;
    g_maybe_n = 2;
    g_maybe[0].x = 3;
    g_maybe[0].z = 2;
    g_maybe[1].x = 4;
    g_maybe[1].z = 1;
    g_change++;
    put(3, 5, ACC_RIGHT);
    for (i = 0; i < 9 && strncmp(key(L, SHIFT, 1), "Items", 5) != 0; i++) {
    }
    expect("a side, not how far", g_said, "Items, hidden item, up, 1 of 1|");
    expect("directions: the rods", key(K, 0, 3), "hidden item, up|");
    expect("after the rods", key(K, SHIFT, 1), "Walking where the rods point, up|");
    g_said[0] = '\0';
    for (i = 0; i < 200 && !(g_p.at.x == 3 && g_p.at.z == 2 && !g_p.moving); i++) {
        frame();
    }
    g_rods = ACC_RODS_MARKED;
    g_maybe_n = 1;
    frames(120);
    expect("marked", g_said, "Arrived, hidden item|");
    if (abs(g_p.at.x - 3) + abs(g_p.at.z - 2) != 1) {
        printf("FAIL not beside it: %d %d\n", g_p.at.x, g_p.at.z);
        g_failed++;
    }
    g_rods = ACC_RODS_OFF;

    /* a dark cave: what lies in the light, no directions */
    thing(ISLAND, ACC_C_ITEM, "item", 4, 5);
    g_dark = 1;
    g_change++;
    put(3, 5, ACC_RIGHT);
    for (i = 0; i < 9 && strncmp(key(L, SHIFT, 1), "Everything", 10) != 0; i++) {
    }
    expect("only what one sees", g_said, "Everything, item, 1 right, 1 of 1|");
    expect("no directions in the dark", key(K, 0, 3), "Too dark. Use Flash.|");
    expect("no walk either", key(K, SHIFT, 3), "Too dark. Use Flash.|");
    put(19, 5, ACC_RIGHT);
    expect("nothing in the light", key(L, SHIFT, 1), "Too dark. Use Flash.|");
    g_dark = 0;

    /* A person standing in the only opening is a temporary blocker. */
    g_things = 2;
    thing(PERSON, ACC_C_PERSON, "Youngster", 7, 5);
    thing(SIGN, ACC_C_SIGN, "sign", 9, 5);
    g_change++;
    put(3, 5, ACC_RIGHT);
    g_hide_unreachable = 1;
    (void)key(L, 0, 1);
    expect("filter retains an object beyond a temporary blocker", key(L, 0, 1),
           "sign, 6 right, 2 of 2|");

    printf(g_failed != 0 ? "%d failed\n" : "all passed\n", g_failed);
    return g_failed != 0;
}
