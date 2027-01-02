/*
 * tests/test_nav_push.c -- which way a boulder is pushed into its hole
 * (engine/access/world_boulder.c, with the real pathfinder) on small maps:
 * '#' a wall, 'O' the hole, 'B' the boulder's upper left tile (it is two by
 * two), '@' the player.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../engine/access/nav_int.h"
#include "../engine/access/world_int.h"
#include "../engine/access/world_map.h"

#define W 14
#define H 10

const int wt_dx[4] = { 0, 0, -1, 1 }, wt_dz[4] = { -1, 1, 0, 0 };

static const char *const *g_rows;
static AccThing g_boulder;
static AccTile g_me, g_hole;
static AccSearch g_reach;
static u8 g_npc[WZ_NPC];
static WzZone g_zone = { .zone = 1, .npc = g_npc, .nnpc = 1 };
static int g_failed, g_strength;

const char *ui_tr(const char *s) { return s; }
void nav_trace(const char *fmt, ...) { (void)fmt; }
const char *nav_dir_word(int dir) { (void)dir; return ""; }
u32 acc_world_risk(const AccTile *t) { (void)t; return 0; }
void acc_world_offset(const AccTile *from, const AccTile *to, int *dx, int *dz) { *dx = to->x - from->x; *dz = to->z - from->z; }
void *wz_event_work(void) { return &g_strength; }
u32 ZONEDATA_CheckEventFlag(void *ev, s32 flag) { return flag == 0x964 && *(int *)ev; }
const WzZone *wz_get(int zone) { return zone == 1 ? &g_zone : NULL; }
int acc_world_things(void) { return 1; }
const AccThing *acc_world_thing(int i) { return i == 0 ? &g_boulder : NULL; }
int wm_present(u32 attr) { return attr != WM_NO_ATTR; }
int wm_blocked(u32 attr) { return (attr & WM_BLOCKED) != 0u; }

int wm_near(int x, int z, s32 y, WmHit *out)
{
    const char c = x < 0 || z < 0 || x >= W || z >= H ? '#' : g_rows[z][x];

    (void)y;
    out->height = 0;
    out->attr = c == '#' ? WM_BLOCKED | 1u : c == 'O' ? WM_BLOCKED | T_HOLE : 0u;
    return 1;
}

/* On foot: a wall and the hole stop, and so does the boulder. */
void acc_world_step(const AccTile *from, int dir, int how, AccStep *out)
{
    WmHit h;

    (void)how;
    memset(out, 0, sizeof *out);
    out->thing = -1;
    out->cost = 1;
    out->to = acc_tile_next(*from, dir);
    (void)wm_near(out->to.x, out->to.z, 0, &h);
    out->kind = wm_blocked(h.attr) ? ACC_STEP_NO : ACC_STEP_OK;
    if (out->to.x >= g_boulder.at.x && out->to.x < g_boulder.at.x + 2 && out->to.z >= g_boulder.at.z && out->to.z < g_boulder.at.z + 2) {
        out->kind = ACC_STEP_BLOCKED;
        out->thing = 0;
    }
}

/* Everywhere the player gets to. */
static void walk_about(void)
{
    acc_path_start(&g_reach, &g_me, ACC_ON_FOOT, NULL, 0);
    while (acc_path_run(&g_reach, 1000) == ACC_PATH_BUSY) {
    }
}

static void map(const char *const rows[H], int home_x, int home_z)
{
    int x, z;

    g_rows = rows;
    memset(&g_boulder, 0, sizeof g_boulder);
    g_boulder.category = ACC_C_OBSTACLE;
    strcpy(g_boulder.name, "boulder");
    g_boulder.w = g_boulder.d = 2;
    g_boulder.key = KEY(KEY_PERSON, 1, 0);
    g_hole.x = -1;
    for (z = H - 1; z >= 0; z--) {
        for (x = W - 1; x >= 0; x--) {
            AccTile *t = rows[z][x] == 'B' ? &g_boulder.at : rows[z][x] == '@' ? &g_me : rows[z][x] == 'O' ? &g_hole : NULL;

            if (t != NULL) {
                memset(t, 0, sizeof *t);
                t->map = 1;
                t->x = (s16)x;
                t->z = (s16)z;
            }
        }
    }
    /* the file has a figure's lower left tile */
    home_x = home_x < 0 ? g_boulder.at.x : home_x;
    home_z = home_z < 0 ? g_boulder.at.z : home_z;
    memset(g_npc, 0, sizeof g_npc);
    g_npc[0x1C] = (u8)home_x;
    g_npc[0x1E] = (u8)(home_z + 1);
    walk_about();
}

static void expect(const char *what, int hole, int dir, int times)
{
    AccPush push = { .dir = -1 };
    const int found = acc_world_push(&g_reach, &g_hole, -1, &push), is = acc_world_hole(&g_reach, &g_hole);

    if (is != hole || found != (dir >= 0) || (found && (push.dir != dir || push.times != times))) {
        printf("FAIL %s: hole %d (want %d), push %d dir %d times %d (want dir %d times %d)\n", what, is, hole, found, push.dir, push.times, dir, times);
        g_failed++;
    }
}

int main(void)
{
    static const char *const straight[H] = {
        "##############", "#...........##", "#....B..OO..##", "#@......OO..##", "#...........##", "##############", "##############", "##############", "##############", "##############" };
    static const char *const corridor[H] = {        /* a dead end behind the hole: the only side is the left */
        "##############", "##############", "#....B..OO...#", "#@......OO...#", "##############", "##############", "##############", "##############", "##############", "##############" };
    static const char *const beyond[H] = {          /* the player on the hole's far side */
        "##############", "##############", "#....B..OO...#", "#.......OO..@#", "##############", "##############", "##############", "##############", "##############", "##############" };
    static const char *const wall_behind[H] = {     /* nobody can stand on its left */
        "##############", "##############", "#B..OO.......#", "#...OO......@#", "##############", "##############", "##############", "##############", "##############", "##############" };
    static const char *const corner[H] = {          /* round a corner: right, then down */
        "##############", "##.........###", "##..B......###", "#@.........###", "##.........###", "######..######", "######OO######", "######OO######", "######..######", "##############" };
    static const char *const in_the_corner[H] = {   /* pushed up against two walls */
        "##############", "##.......B.###", "##.........###", "#@.........###", "##.........###", "######..######", "######OO######", "######OO######", "######..######", "##############" };
    static const char *const either[H] = {          /* right and down, or down and right */
        "##############", "#............#", "#............#", "#@.B.........#", "#............#", "#.....OO.....#", "#.....OO.....#", "#............#", "#............#", "##############" };
    AccPush push;

    map(straight, -1, -1);
    expect("straight on", ACC_HOLE_HERE, ACC_RIGHT, 3);
    map(corridor, -1, -1);
    expect("in a corridor", ACC_HOLE_HERE, ACC_RIGHT, 3);
    if (acc_world_push(&g_reach, &g_hole, -1, &push) && (push.hole.x != 8 || push.hole.z != 2)) {
        printf("FAIL the place in the hole: %d %d\n", push.hole.x, push.hole.z);
        g_failed++;
    }
    /* it is one tile further after each push, and the rest is told anew */
    g_boulder.at.x++;
    walk_about();
    expect("after a push", ACC_HOLE_HERE, ACC_RIGHT, 2);
    map(beyond, -1, -1);
    expect("from the wrong side", ACC_HOLE_FAR, -1, 0);
    map(wall_behind, -1, -1);
    expect("a wall behind it", ACC_HOLE_NONE, -1, 0);
    map(corner, -1, -1);
    expect("round a corner", ACC_HOLE_HERE, ACC_RIGHT, 2);
    /* two ways as good as each other: the one begun goes on */
    map(either, -1, -1);
    if (!acc_world_push(&g_reach, &g_hole, ACC_RIGHT, &push) || push.dir != ACC_RIGHT || !acc_world_push(&g_reach, &g_hole, ACC_DOWN, &push) || push.dir != ACC_DOWN) {
        printf("FAIL the push begun does not go on: %d\n", push.dir);
        g_failed++;
    }
    map(in_the_corner, -1, -1);
    expect("in a corner from the start", ACC_HOLE_NONE, -1, 0);
    map(in_the_corner, 4, 2);
    expect("pushed into a corner", ACC_HOLE_STUCK, -1, 0);
    /* in its hole it is floor */
    map(corridor, -1, -1);
    g_boulder.at = g_hole;
    walk_about();
    expect("in the hole", ACC_HOLE_NONE, -1, 0);
    if (acc_world_strength_on()) {
        printf("FAIL Strength is on before it was used\n");
        g_failed++;
    }
    g_strength = 1;
    if (!acc_world_strength_on()) {
        printf("FAIL Strength is off after it was used\n");
        g_failed++;
    }
    printf(g_failed == 0 ? "all passed\n" : "%d failed\n", g_failed);
    return g_failed != 0;
}
