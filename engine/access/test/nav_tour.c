/*
 * engine/access/test/nav_tour.c -- EIDOS_ACCESS_TOUR: a test that lets the auto-walk
 * go everywhere and writes down what came of it.  It chooses a thing and
 * starts the walk as Shift+K does; from there on nothing is different from a
 * player's walk.  No wild Pokemon and no trainers meanwhile (world_trace.c).
 *
 *   EIDOS_ACCESS_TOUR="Z34,all,doors"
 *     Z34         wait until the player is in zone 34
 *     W90         wait 90 frames
 *     all         to every person, item, sign and patch in reach, the nearest first
 *     far         the same, and to what is not in reach from here: over other floors
 *     doors       through every exit in reach and back by the way it came
 *     to:Name     to the thing whose name begins so (_ for a space), of the
 *                 nearest ones; out:Name the same, through an exit
 *     zone:35     through the exit that leads to zone 35
 *     say         the whole list as it is spoken, each thing with its way
 *     at:X:Z      to a tile
 *   The game ends with the list, unless
 *   EIDOS_ACCESS_TOUR_STAY is set.
 *   tour: ok ...     the player stands where the thing is used from
 *   tour: FAIL ...   not so, and what the walk said
 *   tour: none ...   nothing leads there; that is said, not walked
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "input.h"
#include "../nav_int.h"

#define DONE_MAX 600

static struct {
    const char *s;              /* what is still to do                        */
    int state;                  /* 0 choose, 1 walking                        */
    u32 done[DONE_MAX];
    int ndone;
    AccThing thing;
    AccPlayer from;
    int home;                   /* doors: the zone to come back to            */
    int away;                   /* doors: 1 while inside                      */
    int frames, waited, event, ok, bad, none;
    AccTile spot;               /* at:X:Z                                     */
} g;

static int word(const char *w)
{
    const size_t n = strlen(w);

    return strncmp(g.s, w, n) == 0;
}

static void next(void)
{
    while (*g.s != 0 && *g.s != ',') {
        g.s++;
    }
    g.s += *g.s == ',';
    g.ndone = g.waited = g.away = 0;
    g.home = -1;
    g.state = 0;
    if (*g.s == 0) {
        fprintf(stderr, "tour: done, %d ok, %d failed, %d with no way\n", g.ok, g.bad, g.none);
        if (getenv("EIDOS_ACCESS_TOUR_STAY") == NULL) {
            exit(0);
        }
    }
}

static int was_done(u32 key)
{
    int i;

    for (i = 0; i < g.ndone; i++) {
        if (g.done[i] == key) {
            return 1;
        }
    }
    return 0;
}

static int named(const char *name, const char *want)
{
    int i;

    for (i = 0; want[i] != 0 && want[i] != ','; i++) {
        if ((want[i] == '_' ? ' ' : want[i]) != name[i]) {
            return 0;
        }
    }
    return 1;
}

/* The nearest thing that fits; its steps, -1 when none is in reach. */
static const AccThing *pick(const AccPlayer *p, int *steps)
{
    const int n = acc_world_things();
    const AccSearch *reach = nav_reach();
    const AccThing *best = NULL;
    int i;

    *steps = -1;
    for (i = 0; i < n && reach != NULL; i++) {
        const AccThing *t = acc_world_thing(i);
        AccGoal goal;
        int d;

        if (t->category == ACC_C_PLACE || (!word("to:") && was_done(t->key))) {
            continue;
        }
        if (g.away ? !acc_is_exit(t) || t->hops > 0 || t->to_zone != g.home
            : word("all") || word("far") ? acc_is_exit(t)
            : word("doors") ? !acc_is_exit(t) || t->to_zone < 0 || t->hops > 0 || (t->key & 0xF0000000u) != 0x20000000u
            : word("to:") ? !named(t->name, g.s + 3)
            : word("out:") ? !acc_is_exit(t) || !named(t->name, g.s + 4)
            : !acc_is_exit(t) || t->hops > 0 || t->to_zone != atoi(g.s + 5)) {
            continue;
        }
        goal = nav_goal(t);
        d = acc_path_reach(reach, &goal);
        if (best == NULL || (d >= 0 && (*steps < 0 || d < *steps))) {
            best = t;
            *steps = d;
        }
    }
    (void)p;
    return best;
}

static void result(const AccPlayer *p, int good, const char *why)
{
    fprintf(stderr, "tour: %s %s \"%s\" (%d, %d) from zone %d (%d, %d): %s, now zone %d (%d, %d) h %d%s facing %d, %d frames%s\n",
            good ? "ok" : "FAIL", acc_is_exit(&g.thing) ? "exit" : g.thing.category == ACC_C_PERSON ? "person" : "thing", g.thing.name,
            g.thing.at.x, g.thing.at.z, g.from.zone, g.from.at.x, g.from.at.z, why, p->zone, p->at.x, p->at.z, p->at.h,
            (p->at.map & ACC_MAP_CURVED) != 0 ? " curved" : "", p->dir, g.frames, g.event ? ", an event on the way" : "");
    g.ok += good;
    g.bad += !good;
}

/* Nothing is walking any more: did it get there? */
static void judge(const AccPlayer *p)
{
    const AccThing *t;
    AccGoal goal;
    int face;

    g.state = 0;
    if (acc_is_exit(&g.thing)) {
        const int there = g.thing.to_zone >= 0 ? p->zone == g.thing.to_zone : p->zone != g.from.zone;

        result(p, there, there ? "through" : "not through");
        if (word("doors")) {
            if (g.away) {
                g.away = 0;
            } else if (there && p->zone != g.home) {
                g.away = 1;
            }
            if (!there && p->zone != g.home) {
                next();                 /* lost: what follows would mean nothing */
            }
            return;
        }
        next();
        return;
    }
    t = nav_thing_by_key(g.thing.key);
    goal = nav_goal(t != NULL ? t : &g.thing);
    if (acc_goal_at(&goal, &p->at, &face)) {
        result(p, face < 0 || face == p->dir, face < 0 || face == p->dir ? "there" : "there, looking elsewhere");
    } else {
        result(p, 0, t == NULL ? "it is gone" : "not there");
    }
    if (!word("all") && !word("far")) {
        next();
    }
}

void nav_tour_tick(void)
{
    static int on = -1;
    const AccPlayer *p = nav_player();
    const AccThing *t;
    int steps;

    if (on < 0) {
        g.s = getenv("EIDOS_ACCESS_TOUR");
        on = g.s != NULL;
        g.home = -1;
    }
    if (!on || *g.s == 0 || p == NULL) {
        return;
    }
    g.frames++;
    if (!p->free) {
        /* a talk or a scene: read on, as a player would */
        g.event |= ++g.waited > 240;
        if (g.waited > 240 && g.waited % 24 == 0) {
            (void)bw_input_inject(BW_KEY_A, 2);
        }
        return;
    }
    if (g.state == 1) {
        g.waited = 0;
        if (nav_route_mode() == NAV_WALK) {
            if (g.frames > 30000) {
                nav_route_stop(1);
            }
            return;
        }
        if (!p->moving) {
            judge(p);
        }
        return;
    }
    if (p->moving || ++g.waited < 30) {
        return;
    }
    if (*g.s == 'Z' || *g.s == 'W') {
        if (*g.s == 'Z' ? p->zone == atoi(g.s + 1) : g.waited > atoi(g.s + 1)) {
            next();
        }
        return;
    }
    g.waited = 0;
    if (word("doors") && g.home < 0) {
        g.home = p->zone;
    }
    if (word("say")) {
        static const char *const names[4] = { "up", "down", "left", "right" };
        const int n = acc_world_things();
        const AccSearch *reach = nav_reach();
        int i;

        fprintf(stderr, "tour: say, at zone %d (%d, %d) h %d%s\n", p->zone, p->at.x, p->at.z, p->at.h, (p->at.map & ACC_MAP_CURVED) != 0 ? " curved" : "");
        for (i = 0; i < n; i++) {
            const AccThing *u = acc_world_thing(i);
            const AccGoal goal = nav_goal(u);
            const s32 end = reach != NULL ? acc_path_reach_node(reach, &goal) : -1;
            char way[200];
            s32 at;
            int dx, dz, count[4] = { 0, 0, 0, 0 }, first = -1;

            for (at = end; at >= 0 && reach->node[at].parent >= 0; at = reach->node[at].parent) {
                first = reach->node[at].dir & 3;
                count[first]++;
            }
            nav_offset(u, &p->at, &dx, &dz);
            snprintf(way, sizeof way, "keys %d up %d down %d left %d right, first %s", count[0], count[1], count[2], count[3], first >= 0 ? names[first] : "-");
            fprintf(stderr, "tour: say %-34s%s said %d %s, %d %s; %s\n", u->name, u->story != 0 ? " (story)" : "", abs(dz), dz < 0 ? "up" : "down", abs(dx), dx < 0 ? "left" : "right",
                    end >= 0 ? way : u->hops > 0 && nav_via(u) != NULL ? nav_via(u)->name : "NOT IN REACH");
        }
        next();
        return;
    }
    if (word("at:")) {
        int x = 0, z = 0;

        (void)sscanf(g.s + 3, "%d:%d", &x, &z);
        memset(&g.thing, 0, sizeof g.thing);
        g.thing.category = ACC_C_SIGN;
        snprintf(g.thing.name, sizeof g.thing.name, "tile");
        g.thing.at = p->at;
        g.thing.at.x = (s16)x;
        g.thing.at.z = (s16)z;
        g.thing.w = g.thing.d = 1;
        g.thing.faces = -1;
        g.thing.step_on = 1;
        g.thing.key = 1u;
        t = &g.thing;
        steps = 0;
    } else {
        t = pick(p, &steps);
    }
    if (t == NULL || (steps < 0 && (word("all") || (word("doors") && !g.away)))) {
        const int n = acc_world_things();
        int i;

        for (i = 0; t != NULL && i < n; i++) {
            const AccThing *u = acc_world_thing(i);

            if (u->category != ACC_C_PLACE && !was_done(u->key) && (acc_is_exit(u)) == !word("all") && u->to_zone != p->zone) {
                fprintf(stderr, "tour: none \"%s\" (%d, %d) h %d cat %d from zone %d (%d, %d)\n", u->name, u->at.x, u->at.z, u->at.h, u->category,
                        p->zone, p->at.x, p->at.z);
                g.none++;
            }
        }
        if (t == NULL && !word("all") && !word("far") && !word("doors")) {
            fprintf(stderr, "tour: FAIL no such thing: %.30s\n", g.s);
            g.bad++;
        } else if (g.away) {
            fprintf(stderr, "tour: FAIL no way back to zone %d from zone %d (%d, %d)\n", g.home, p->zone, p->at.x, p->at.z);
            g.bad++;
        }
        next();
        return;
    }
    g.thing = *t;
    g.from = *p;
    g.frames = g.event = 0;
    if (g.ndone < DONE_MAX && !g.away) {
        g.done[g.ndone++] = t->key;
    }
    nav_route_to(NAV_WALK, &g.thing);
    g.state = 1;
}
