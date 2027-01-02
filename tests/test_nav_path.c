/*
 * tests/test_nav_path.c -- the pathfinder (engine/access/nav_path.c) over
 * small worlds of its own, with no game.
 *
 *   # wall   . floor   " tall grass   v a ledge hopped over downwards
 *   i ice    D a door  P a person     T a tree to cut   = a counter
 */
#include <stdio.h>
#include <string.h>
#include <time.h>

#include "../engine/access/nav_path.h"

static const char *const *g_map;
static int g_w, g_d;
static int g_failed;

static void check(const char *what, int got, int want)
{
    if (got != want) {
        printf("FAIL %s: %d, not %d\n", what, got, want);
        g_failed++;
    }
}

static char at(int x, int z)
{
    if (x < 0 || z < 0 || x >= g_w || z >= g_d) {
        return '#';
    }
    return g_map != NULL ? g_map[z][x] : '.';
}

void acc_world_offset(const AccTile *from, const AccTile *to, int *dx, int *dz) { *dx = to->x - from->x; *dz = to->z - from->z; }
u32 acc_world_risk(const AccTile *t) { (void)t; return 0; }
void acc_world_step(const AccTile *from, int dir, int how, AccStep *out)
{
    AccTile n = acc_tile_next(*from, dir);
    char c = at(n.x, n.z);

    (void)how;
    memset(out, 0, sizeof *out);
    out->thing = -1;
    out->to = n;
    out->cost = 1;
    out->kind = ACC_STEP_OK;
    switch (c) {
    case '#': out->kind = ACC_STEP_NO; break;
    case '"': out->cost = 3; out->terrain = ACC_T_GRASS; break;
    case 'D': out->kind = ACC_STEP_WARP; out->thing = 7; break;
    case 'P': out->kind = ACC_STEP_BLOCKED; out->thing = 1; break;
    case 'T': out->kind = ACC_STEP_BLOCKED; out->thing = 2; break;
    case 'v':
        out->kind = dir == ACC_DOWN ? ACC_STEP_LEDGE : ACC_STEP_NO;
        out->to = acc_tile_next(n, dir);
        out->cost = 2;
        break;
    case 'i':
        out->kind = ACC_STEP_SLIDE;
        for (;;) {
            AccTile m = acc_tile_next(out->to, dir);

            if (at(m.x, m.z) == '#') {
                break;
            }
            out->to = m;
            if (at(m.x, m.z) != 'i') {
                break;
            }
        }
        break;
    case '=': out->kind = ACC_STEP_NO; out->terrain = ACC_T_COUNTER; break;
    default: break;
    }
}

static AccSearch g_s;

static AccGoal goal(int x, int z, int step_on)
{
    AccGoal g = { { 0, 0, 0, 0 }, 1, 1, -1, 0, 0 };

    g.at.x = (s16)x;
    g.at.z = (s16)z;
    g.step_on = step_on;
    return g;
}

static const char *way(int x, int z, const AccGoal *g, unsigned flags)
{
    static char s[256];
    AccTile from = { 0, 0, 0, 0 };
    int i, n = 0;

    from.x = (s16)x;
    from.z = (s16)z;
    acc_path_start(&g_s, &from, ACC_ON_FOOT, g, flags);
    while (acc_path_run(&g_s, 7) == ACC_PATH_BUSY) {
    }
    if (g_s.state != ACC_PATH_FOUND) {
        return g_s.state == ACC_PATH_NONE ? "none" : "limit";
    }
    for (i = 0; i < g_s.steps && n < 250; i++) {
        s[n++] = "UDLR"[g_s.step[i].dir];
    }
    s[n] = '\0';
    return s;
}

static void expect(const char *what, const char *got, const char *want)
{
    if (strcmp(got, want) != 0) {
        printf("FAIL %s: %s, not %s\n", what, got, want);
        g_failed++;
    }
}

static void world(const char *const *rows, int d)
{
    g_map = rows;
    g_w = (int)strlen(rows[0]);
    g_d = d;
}

int main(void)
{
    static const char *const grass[] = { ".\"\".", "....", };
    static const char *const wide[] = {
        "##########", "#.\"\".#...#", "#.##.#...#", "#.##.#...#", "#.##.#...#", "#....#...#", "##########" };
    static const char *const ledge[] = { "#####", "#...#", "#v#.#", "#...#", "#####" };
    static const char *const pit[] = { "#####", "#...#", "#vvv#", "#...#", "#####" };
    static const char *const ice[] = { "########", "#.iii..#", "#.####.#", "########" };
    static const char *const door[] = { "##D##", "#...#", "#...#", "#####" };
    static const char *const tree[] = { "#######", "#..T..#", "#######" };
    static const char *const person[] = { "#####", "#.P.#", "#...#", "#####" };
    AccGoal g;

    /* grass: a short way round is taken, a long one is not */
    world(grass, 2);
    g = goal(3, 0, 1);
    expect("round the grass", way(0, 0, &g, 0), "DRRRU");
    world(wide, 7);
    g = goal(4, 1, 1);
    expect("through the grass", way(1, 1, &g, 0), "RRR");
    /* few turns */
    world(pit, 5);
    g_map = NULL;
    g_w = g_d = 20;
    g = goal(3, 3, 1);
    expect("one turn", way(0, 0, &g, 0), "DDDRRR");
    /* a ledge goes one way */
    world(ledge, 5);
    g = goal(1, 3, 1);
    expect("hop down", way(1, 1, &g, 0), "D");
    g = goal(1, 1, 1);
    expect("round again", way(1, 3, &g, 0), "RRUULL");
    world(pit, 5);
    expect("no way up", way(1, 3, &g, 0), "none");
    /* ice carries on */
    world(ice, 4);
    g = goal(6, 2, 1);
    expect("slide", way(1, 1, &g, 0), "RRD");
    /* a door is gone through */
    world(door, 4);
    g = goal(2, 0, 1);
    g.exit = 1;
    expect("door", way(1, 2, &g, 0), "URU");
    check("door's last step", g_s.step[g_s.steps - 1].kind, ACC_STEP_WARP);
    {
        AccTile from = { 0, 1, 2, 0 };

        acc_path_start(&g_s, &from, ACC_ON_FOOT, NULL, 0);
        while (acc_path_run(&g_s, 5) == ACC_PATH_BUSY) {
        }
        check("all looked at", g_s.state, ACC_PATH_NONE);
        check("door's distance", acc_path_reach(&g_s, &g), 3);
        g = goal(9, 9, 1);
        check("not reached", acc_path_reach(&g_s, &g), -1);
    }
    /* what is in the way */
    world(tree, 3);
    g = goal(5, 1, 1);
    expect("tree", way(1, 1, &g, 0), "none");
    expect("through the tree", way(1, 1, &g, ACC_PATH_THROUGH), "RRRR");
    check("the tree", g_s.blocker, 2);
    /* beside a person, on the side asked for */
    world(person, 4);
    g = goal(2, 1, 0);
    expect("beside", way(1, 1, &g, 0), "");
    check("face right", g_s.face, ACC_RIGHT);
    g.faces = ACC_DOWN;
    expect("from below", way(1, 1, &g, 0), "DR");
    check("face up", g_s.face, ACC_UP);
    /* over a counter */
    {
        static const char *const shop[] = { "#####", "#..##", "#===#", "#...#", "#####" };

        world(shop, 5);
        g = goal(2, 1, 0);
        expect("counter", way(1, 3, &g, 0), "R");
        check("face the clerk", g_s.face, ACC_UP);
    }
    /* the same way every time, and how long a hard search takes */
    g_map = NULL;
    g_w = g_d = 300;
    g = goal(299, 299, 1);
    {
        clock_t t = clock();
        AccTile from = { 0, 0, 0, 0 };

        acc_path_start(&g_s, &from, ACC_ON_FOOT, NULL, 0);
        while (acc_path_run(&g_s, 1000) == ACC_PATH_BUSY) {
        }
        printf("%d tiles looked at in %.1f ms\n", g_s.looked, 1000.0 * (double)(clock() - t) / CLOCKS_PER_SEC);
        check("the far corner", acc_path_reach(&g_s, &g), 598);
    }
    printf(g_failed != 0 ? "%d failed\n" : "all passed\n", g_failed);
    return g_failed != 0;
}
