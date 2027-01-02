/*
 * engine/access/nav.c -- the list of what is on the map: browsing it, its
 * words, and where the player is.
 *
 * The order is by the steps to walk, nearest first; what cannot be reached
 * comes after, by the straight distance.  It is made when the player browses
 * and kept while they stand still, so "2 of 5" stays the same thing between
 * two presses even when somebody on the map walks about.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "nav_int.h"
#include "settings.h"
#include "ui_lang.h"

#define ORDER_MAX    256
#define REACH_TILES  6000       /* tiles looked at for the order, at most     */
#define FILTER_SLICE  500
#define FILTER_TILES 12000

static struct {
    int cat;                    /* -1 all                                     */
    u32 chosen;                 /* a thing's key                              */
    int has_chosen;
    u32 key[ORDER_MAX];
    int n;
    AccTile from;
    int things, made;
    u32 asked;                  /* a story event nothing leads to: it is spoken once it is known why */
    int asked_how;
    u32 machines, change;
    int filter;
} g_list = { .cat = -1 };

static struct {
    u32 key;
    AccTile place;
    int zone, valid;
    char name[sizeof(((AccThing *)0)->name)];
} g_spoken;

static AccSearch g_reach;
static u32 g_reach_change;

/* A deliberately permissive flood for filtering. It keeps a target visible
 * if a temporary obstruction or a possible re-entry could open a way. */
static AccSearch g_filter;
static u32 g_filter_change;
static int g_filter_zone, g_filter_uncertain;

static const char *category_name(int c)
{
    static const char *const names[ACC_CATEGORIES] = {
        "Doors", "Connections", "People", "Items", "Signs and things", "Wild Pok\xC3\xA9mon", "Obstacles", "Ground", "Story"
    };

    return ui_tr(c < 0 ? "Everything" : names[c]);
}

/* What a thing is, beside its name in the list of everything. */
static const char *category_word(int c)
{
    static const char *const words[ACC_CATEGORIES] = { "exit", "exit", "person", "item", "", "wild Pok\xC3\xA9mon", "", "", "" };

    return c >= 0 && c < ACC_CATEGORIES && words[c][0] != '\0' ? ui_tr(words[c]) : "";
}

const char *nav_dir_word(int dir)
{
    static const char *const words[4] = { "up", "down", "left", "right" };

    return ui_tr(words[dir & 3]);
}

int nav_cardinal_at(s32 map)
{
    /* On the grid, Up moves along -Z and Right along +X. Rails use the
     * line's movement axes, which turn with the camera. */
    return map >= 0 && (map & ACC_MAP_CURVED) == 0
        && eidos_settings_get(EIDOS_OPT_NAV_DIRECTIONS) != 0;
}

const char *nav_dir_word_at(int dir, s32 map)
{
    static const char *const words[4] = { "north", "south", "west", "east" };

    return nav_cardinal_at(map) ? ui_tr(words[dir & 3]) : nav_dir_word(dir);
}

const AccThing *nav_thing_by_key(u32 key)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t != NULL && t->key == key) {
            return t;
        }
    }
    return NULL;
}

/* ---- patches of wild Pokemon ---------------------------------------- */

#define PATCHES 64

static struct { AccGoal goal; int steps; } g_patch[PATCHES];
static AccTile g_patch_from;
static u32 g_patch_change;
static int g_patch_how = -1;

/*
 * A patch has many tiles: its goal is the one with the shortest way.  All of
 * them at once, from the search of everything in reach.  Water, for somebody
 * on foot, is walked up to.
 */
static void find_patches(void)
{
    const AccSearch *reach = nav_reach();
    int i, k, dir;

    if (reach == NULL || (g_patch_how == reach->how && memcmp(&g_patch_from, &reach->from, sizeof g_patch_from) == 0
                          && g_patch_change == g_reach_change)) {
        return;
    }
    g_patch_how = reach->how;
    g_patch_from = reach->from;
    g_patch_change = g_reach_change;
    for (i = 0; i < PATCHES; i++) {
        g_patch[i].steps = -1;
    }
    for (k = 0; k < reach->nodes && (reach->from.map & ACC_MAP_CURVED) == 0; k++) {
        const AccPathNode *n = &reach->node[k];
        const int in = acc_world_patch_at(&n->at);

        for (dir = -1; dir < 4; dir++) {
            const AccTile t = dir < 0 ? n->at : acc_tile_next(n->at, dir);
            const int p = dir < 0 ? in : acc_world_patch_at(&t);
            AccStep st;

            if (p < 0 || p >= PATCHES || (dir >= 0 && p == in) || (g_patch[p].steps >= 0 && g_patch[p].steps <= n->steps)) {
                continue;
            }
            if (dir >= 0) {
                /* beside: only what cannot be stepped on, and is water */
                memset(&st, 0, sizeof st);
                acc_world_step(&n->at, dir, reach->how, &st);
                if (st.kind != ACC_STEP_NO || (st.terrain & ACC_T_WATER) == 0) {
                    continue;
                }
            }
            g_patch[p].steps = n->steps;
            g_patch[p].goal.at = t;
            g_patch[p].goal.w = g_patch[p].goal.d = 1;
            g_patch[p].goal.faces = dir < 0 ? -1 : acc_dir_back(dir);
            g_patch[p].goal.step_on = dir < 0;
            g_patch[p].goal.exit = 0;
        }
    }
}

/* The patch's nearest tile that can be walked to; 0: none, or no patch. */
static int patch_goal(const AccThing *t, AccGoal *g, int *steps)
{
    const int p = acc_world_patch_of(t);

    if (p < 0 || p >= PATCHES || nav_reach() == NULL) {
        return 0;
    }
    find_patches();
    if (g_patch[p].steps < 0) {
        return 0;
    }
    *g = g_patch[p].goal;
    if (steps != NULL) {
        *steps = g_patch[p].steps;
    }
    return 1;
}

AccGoal nav_goal(const AccThing *t)
{
    AccGoal g;

    if (patch_goal(t, &g, NULL)) {
        return g;
    }

    g.at = t->at;
    g.w = t->w > 0 ? t->w : 1;
    g.d = t->d > 0 ? t->d : 1;
    g.faces = t->faces;
    g.step_on = t->step_on;
    g.exit = acc_is_exit(t);
    return g;
}

static void nav_offset_here(const AccThing *t, const AccTile *from, int *dx, int *dz);

/* ---- distances ----------------------------------------------------- */

const AccSearch *nav_reach(void)
{
    const AccPlayer *p = nav_player();

    if (p == NULL || !p->grid) {
        return NULL;
    }
    if (g_reach.state == ACC_PATH_IDLE || !same_tile(&g_reach.from, &p->at) || g_reach.how != p->how
        || g_reach_change != acc_world_change()) {
        const double t = nav_ms();

        g_reach_change = acc_world_change();
        acc_path_start(&g_reach, &p->at, p->how, NULL, 0);
        (void)acc_path_run(&g_reach, REACH_TILES);
        nav_trace("reach from %d %d: %d tiles, state %d, %.2f ms", p->at.x, p->at.z, g_reach.looked, g_reach.state, nav_ms() - t);
    }
    return &g_reach;
}

/* An exit of another part of this place: the exit here that leads toward it,
 * the nearest of those with as few doors. */
const AccThing *nav_via(const AccThing *t)
{
    const AccSearch *reach = nav_reach();
    const int n = acc_world_things();
    const AccThing *best = NULL;
    int i, k, least = 0;

    for (i = 0; t->hops > 0 && i < n; i++) {
        const AccThing *e = acc_world_thing(i);

        for (k = 0; k < ACC_VIAS && (acc_is_exit(e) || e->machine == ACC_MACHINE_LEVER) && e->hops == 0; k++) {
            if (t->via[k] >= 0 && e->to_zone == t->via[k]) {
                const AccGoal g = nav_goal(e);
                const int steps = reach != NULL ? acc_path_reach(reach, &g) : -1;

                if (best == NULL || (steps >= 0 && (least < 0 || steps < least))) {
                    best = e;
                    least = steps;
                }
            }
        }
    }
    return best;
}

s32 nav_offset(const AccThing *t, const AccTile *from, int *dx, int *dz)
{
    if (t->hops > 0) {
        const AccThing *via = nav_via(t);

        if (via != NULL) {
            return nav_offset(via, from, dx, dz);
        }
        *dx = *dz = 0;
        return -1;
    }
    nav_offset_here(t, from, dx, dz);
    /* Return the movement frame for those offsets, including rail transitions. */
    return from->map < 0 || t->at.map < 0 ? -1 : from->map | (t->at.map & ACC_MAP_CURVED);
}

static void nav_offset_here(const AccThing *t, const AccTile *from, int *dx, int *dz)
{
    const int w = t->w > 0 ? t->w : 1, d = t->d > 0 ? t->d : 1;
    AccGoal g;

    if (patch_goal(t, &g, NULL)) {
        *dx = g.at.x - from->x;
        *dz = g.at.z - from->z;
        return;
    }
    if (((from->map | t->at.map) & ACC_MAP_CURVED) != 0) {
        /* On curved ground the keys turn with the street: what counts is how
         * far to go with each, not where the thing lies on a map. */
        const AccPlayer *p = nav_player();
        const AccSearch *reach = p != NULL && same_tile(&p->at, from) ? nav_reach() : NULL;

        g = nav_goal(t);
        if (reach == NULL || !acc_path_presses(reach, &g, dx, dz)) {
            acc_world_offset(from, &t->at, dx, dz);
        }
        return;
    }

    *dx = from->x < t->at.x ? t->at.x - from->x : from->x >= t->at.x + w ? t->at.x + w - 1 - from->x : 0;
    *dz = from->z < t->at.z ? t->at.z - from->z : from->z >= t->at.z + d ? t->at.z + d - 1 - from->z : 0;
}

/* ---- the order ----------------------------------------------------- */

typedef struct Entry { int far; int index; } Entry;

static int nearer(const void *a, const void *b)
{
    const Entry *x = a, *y = b;

    return x->far != y->far ? (x->far < y->far ? -1 : 1) : x->index - y->index;
}

/* A shelf behind a shop's counter: nobody can ever read it, so it is no thing
 * to go to.  (Furniture has a kind of key of its own, world_things.c.)  Only furniture:
 * the same rule for people took swimmers and Bianca out of the list. */
int nav_out_of_use(const AccThing *t)
{
    const AccSearch *reach = nav_reach();
    AccGoal g;

    if (reach == NULL || reach->state != ACC_PATH_NONE || t->category != ACC_C_SIGN || (t->key & 0xF0000000u) != 0x60000000u || t->state != NULL) {
        return 0;
    }
    g = nav_goal(t);
    return acc_path_reach(reach, &g) < 0;
}

/* What cannot be reached yet of a Gym's machines, or belongs to a row further
 * on, stays out of the list until the player gets there; a change is told all
 * the same (field.c goes through the world's things, not the list). */
int nav_not_now(const AccThing *t)
{
    const AccSearch *reach = nav_reach();
    AccGoal g;

    if (nav_out_of_use(t) || t->later) {
        return 1;
    }
    if (t->machine == ACC_NO_MACHINE || reach == NULL || reach->state != ACC_PATH_NONE) {
        return 0;
    }
    g = nav_goal(t);
    return acc_path_reach(reach, &g) < 0;
}

static int filter_matches(const AccPlayer *p, u32 change)
{
    return g_filter.state != ACC_PATH_IDLE && g_filter_zone == p->zone
        && g_filter_change == change && g_filter.how == p->how
        && same_tile(&g_filter.from, &p->at);
}

static void filter_advance(void)
{
    int i;

    if (acc_path_run(&g_filter, FILTER_SLICE) == ACC_PATH_NONE) {
        nav_trace("reachability filter checked %d tiles", g_filter.looked);
        for (i = 0; i < g_filter.nodes; i++) {
            if (g_filter.node[i].parent >= 0 && g_filter.node[i].kind == ACC_STEP_NO) {
                /* Water, falls and holes can change how the player travels. */
                g_filter_uncertain = 1;
                break;
            }
        }
        g_list.made = 0;
    } else if (g_filter.looked >= FILTER_TILES) {
        g_filter.state = ACC_PATH_LIMIT;
    }
}

static void filter_start(const AccPlayer *p, u32 change, int things)
{
    int i;

    if (filter_matches(p, change)) {
        return;
    }
    g_filter_change = change;
    g_filter_zone = p->zone;
    g_filter_uncertain = 0;
    acc_path_start(&g_filter, &p->at, p->how, NULL, ACC_PATH_THROUGH);
    if (g_filter.state != ACC_PATH_BUSY) {
        return;
    }

    /* Treat entrances as possible starts even when their route is unknown. */
    for (i = 0; i < things; i++) {
        const AccThing *t = acc_world_thing(i);
        int x, z, dir;

        if (t == NULL || !acc_is_exit(t) || t->nowhere || t->hops != 0
            || t->at.map != p->at.map) {
            continue;
        }
        for (z = 0; z < (t->d > 0 ? t->d : 1); z++) {
            for (x = 0; x < (t->w > 0 ? t->w : 1); x++) {
                AccTile at = t->at;

                at.x += (s16)x;
                at.z += (s16)z;
                if (t->step_on) {
                    (void)acc_path_also_from(&g_filter, &at);
                } else {
                    for (dir = 0; dir < 4; dir++) {
                        const AccTile beside = acc_tile_next(at, dir);

                        (void)acc_path_also_from(&g_filter, &beside);
                    }
                }
            }
        }
    }
    filter_advance();
}

static int filter_target(const AccThing *t, const AccPlayer *p)
{
    AccGoal goal;

    if (g_filter.state != ACC_PATH_NONE || g_filter_uncertain || t->at.map != p->at.map
        || abs(t->at.h - p->at.h) > ACC_SAME_FLOOR || t->hops || t->far || t->nowhere
        || t->story || t->leader || t->machine || t->special || t->player || acc_is_exit(t)
        || t->category == ACC_C_WILD || t->category == ACC_C_PLACE || t->key == ACC_KEY_HIDDEN) {
        return 0;
    }
    goal = nav_goal(t);
    const int steps = acc_path_reach(&g_filter, &goal);

    nav_trace("reachability filter for %s: %d", t->name, steps);
    return steps < 0;
}

static void make_order(void)
{
    static Entry e[ORDER_MAX];
    const AccPlayer *p = nav_player();
    const AccSearch *reach = nav_reach();
    const int things = acc_world_things(), dark = acc_world_dark();
    const int filter = eidos_settings_get(EIDOS_OPT_NAV_HIDE_UNREACHABLE);
    const int filter_here = filter && p->grid && (p->at.map & ACC_MAP_CURVED) == 0 && !dark;
    const u32 change = filter_here ? acc_world_change() : 0;
    int i, n = 0;

    if (filter_here) {
        filter_start(p, change, things);
    }
    for (i = 0; i < things && n < ORDER_MAX; i++) {
        const AccThing *t = acc_world_thing(i);
        AccGoal g;
        int dx, dz, steps;

        /* the nearest grass is beside every other thing, and a crowd is thirty
         * people who will be gone: only in their own kind */
        if (t == NULL || (g_list.cat == ACC_C_STORY ? t->story == 0
                          : g_list.cat >= 0 ? t->category != g_list.cat : t->category == ACC_C_PLACE || t->passing)) {
            continue;
        }
        if (nav_not_now(t) || (dark && acc_world_unseen(t))) {
            continue;
        }
        steps = -1;
        if (reach != NULL && acc_world_patch_of(t) >= 0) {
            (void)patch_goal(t, &g, &steps);
        } else if (reach != NULL) {
            g = nav_goal(t);
            steps = acc_path_reach(reach, &g);
        }
        if (steps < 0 && filter_here && filter_target(t, p)) {
            if (g_list.has_chosen && g_list.chosen == t->key) {
                g_list.has_chosen = 0;
                g_spoken.valid = 0;
            }
            continue;
        }
        if (t->hops > 0) {
            e[n].far = 0x200000 + t->hops * 256;    /* behind all that is here, the next part first */
            e[n].index = i;
            n++;
            continue;
        }
        nav_offset(t, &p->at, &dx, &dz);
        if (t->player == ACC_PLAYER_HERE || t->player == ACC_PLAYER_AWAY) {
            /* the friends one plays with: before everybody else, in their own kind */
            e[n].far = t->player == ACC_PLAYER_AWAY ? (g_list.cat >= 0 ? -1 : 0x300000) : g_list.cat < 0 ? (steps >= 0 ? steps : 0x100000 + abs(dx) + abs(dz))
                       : -0x200000 + (steps >= 0 ? steps : 0x100000 + abs(dx) + abs(dz));
            e[n].index = i;
            n++;
            continue;
        }
        /* shaking grass does not wait: first in its kind */
        e[n].far = (t->special != 0 || t->key == ACC_KEY_HIDDEN) && g_list.cat >= 0 ? -1 : t->nowhere && t->key == ACC_KEY_HIDDEN ? 0x100000 : steps >= 0 ? steps : 0x100000 + abs(dx) + abs(dz);
        e[n].index = i;
        n++;
    }
    qsort(e, (size_t)n, sizeof e[0], nearer);
    g_list.n = 0;
    for (i = 0; i < n; i++) {
        const AccThing *t = acc_world_thing(e[i].index);
        int k = i;

        /* of the places that start one and the same event the nearest is enough */
        while (t->category == ACC_C_STORY && --k >= 0 && acc_world_thing(e[k].index)->story != t->story) {
        }
        if (t->category != ACC_C_STORY || k < 0) {
            g_list.key[g_list.n++] = t->key;
        }
    }
    g_list.from = p->at;
    g_list.things = things;
    g_list.machines = acc_world_machines();
    g_list.filter = filter;
    g_list.change = change;
    g_list.made = 1;
}

static void order_now(void)
{
    const AccPlayer *p = nav_player();
    const int filter = eidos_settings_get(EIDOS_OPT_NAV_HIDE_UNREACHABLE);
    const u32 change = filter && p->grid && (p->at.map & ACC_MAP_CURVED) == 0 && !acc_world_dark() ? acc_world_change() : 0;

    if (!g_list.made || !same_tile(&g_list.from, &p->at) || g_list.things != acc_world_things()
        || g_list.machines != acc_world_machines() || g_list.filter != filter || g_list.change != change) {
        make_order();
    }
}

static int chosen_place(void)
{
    int i;

    for (i = 0; g_list.has_chosen && i < g_list.n; i++) {
        if (g_list.key[i] == g_list.chosen) {
            return i;
        }
    }
    return -1;
}

void nav_choose(const AccThing *t)
{
    g_spoken.valid = 0;
    g_list.chosen = t->key;
    g_list.has_chosen = 1;
}

const AccThing *nav_chosen(void)
{
    const AccThing *t;

    if (nav_player() != NULL && eidos_settings_get(EIDOS_OPT_NAV_HIDE_UNREACHABLE)) {
        order_now();
    }
    t = g_list.has_chosen ? nav_thing_by_key(g_list.chosen) : NULL;
    if (t == NULL && nav_player() != NULL) {
        make_order();
        if (g_list.n > 0) {
            g_list.chosen = g_list.key[0];
            g_list.has_chosen = 1;
            t = nav_thing_by_key(g_list.chosen);
        }
    }
    return t;
}

int nav_chosen_was_spoken(const AccThing *t)
{
    const AccPlayer *p = nav_player();

    return g_spoken.valid && p != NULL && t->key == g_spoken.key
        && p->zone == g_spoken.zone && p->at.map == g_spoken.place.map
        && strcmp(t->name, g_spoken.name) == 0;
}

/* ---- the words ----------------------------------------------------- */

void nav_part_offset(AccLine *l, const AccThing *t, const AccPlayer *p)
{
    int dx, dz;

    const s32 map = nav_offset(t, &p->at, &dx, &dz);

    if (dx == 0 && dz == 0) {
        acc_part(l, "%s", ui_tr("here"));
        return;
    }
    if (dz != 0) {
        acc_part(l, "%d %s", abs(dz), nav_dir_word_at(dz < 0 ? ACC_UP : ACC_DOWN, p->grid ? map : -1));
    }
    if (dx != 0) {
        acc_part(l, "%d %s", abs(dx), nav_dir_word_at(dx < 0 ? ACC_LEFT : ACC_RIGHT, p->grid ? map : -1));
    }
}

/* Out of a Gym its machines lead, from most places (nav_route.c goes there). */
static int by_machines(const AccSearch *reach, int out)
{
    AccLead step;

    return out && acc_world_lead(reach, ACC_END_OUT, &step);
}

/* Among machines there are floors over floors, and much that is seen long
 * before there is a way to it. */
static void part_storey(AccLine *l, const AccThing *t)
{
    const AccPlayer *p = nav_player();
    const int up = t->at.h - p->at.h, out = acc_world_leads_out(t);

    const AccSearch *reach = nav_reach();
    AccGoal g;

    if (acc_world_hint(p->zone)[0] == '\0') {
        return;
    }
    if (abs(up) >= 24 && t->leader != ACC_LEADER_FAR && t->at.map == p->at.map && (t->at.map & ACC_MAP_CURVED) == 0) {
        acc_part(l, "%s", ui_tr(up > 0 ? "higher up" : "lower down"));
    }
    if (t->hops > 0 && nav_via(t) != NULL) {
        t = nav_via(t);                 /* some doors on: what counts is the first */
    }
    g = nav_goal(t);
    if (reach != NULL && !t->leader && acc_path_reach(reach, &g) < 0 && !by_machines(reach, out)) {      /* (to the Leader there is always one, nav_route.c) */
        acc_part(l, "%s", ui_tr("no way there now"));
    }
}

/* On this map, and nothing on it leads there: why, or by another floor, is
 * found out in the next frames (nav_route.c). */
static int out_of_reach(const AccThing *t)
{
    const AccSearch *reach = nav_reach();
    const AccGoal g = nav_goal(t);

    return t->story != 0 && !t->nowhere && t->leader == ACC_NOT_LEADER && reach != NULL && reach->state == ACC_PATH_NONE && acc_path_reach(reach, &g) < 0;
}

static void say_chosen(int with_category)
{
    const int at = chosen_place();
    const AccThing *t = at >= 0 ? nav_thing_by_key(g_list.key[at]) : NULL;
    char why[256] = "";
    AccLine l;

    g_spoken.valid = 0;
    if (t != NULL && out_of_reach(t)) {
        const int closed = nav_closed(t, why, (int)sizeof why);

        if (closed < 0) {
            g_list.asked = t->key;
            g_list.asked_how = with_category;
            return;                     /* nav_list_tick asks again */
        }
        if (closed != 0 && acc_world_hint(nav_player()->zone)[0] == '\0') {     /* (part_storey says it there) */
            char all[sizeof why];

            snprintf(all, sizeof all, "%s%s%s", closed == 1 ? ui_tr("no way there now") : "", closed == 1 && why[0] != '\0' ? ", " : "", why);
            memcpy(why, all, sizeof why);
        }
    }
    g_list.asked = 0;
    if (t == NULL && acc_world_dark()) {
        nav_too_dark();
        return;
    }
    acc_line_start(&l);
    if (with_category) {
        acc_part(&l, "%s", category_name(g_list.cat));
    }
    if (t == NULL) {
        acc_part(&l, "%s", ui_tr(with_category ? "none" : "Nothing here"));
        acc_line_say(&l, ACC_NOW);
        return;
    }
    if (g_list.cat == ACC_C_STORY && t->category != ACC_C_STORY) {
        acc_part(&l, "%s", ui_tr("story event"));
    }
    acc_part(&l, "%s", t->name);
    if (t->player != ACC_NO_PLAYER) {
        acc_part(&l, "%s", ui_tr("player"));
    }
    acc_part(&l, "%s", t->state != NULL ? t->state : "");
    /* (a Pokemon that stands there is among the people, and is none) */
    if (g_list.cat < 0 && t->story != 0) {
        acc_part(&l, "%s", t->category != ACC_C_STORY ? ui_tr("story event") : "");
    } else if (g_list.cat < 0 && t->player == ACC_NO_PLAYER && strcmp(t->name, category_word(t->category)) != 0 && t->key != ACC_KEY_HIDDEN
        && !t->creature) {
        acc_part(&l, "%s", category_word(t->category));
    }
    if (t->creature && strcmp(t->name, ui_tr("Pok\xC3\xA9mon")) != 0) {
        acc_part(&l, "%s", ui_tr("Pok\xC3\xA9mon"));        /* "Minccino, Pokemon" */
    }
    if (t->hops > 0 && nav_via(t) != NULL) {
        acc_part(&l, "%s %s", ui_tr("through"), nav_via(t)->name);
    }
    if (t->player != ACC_PLAYER_AWAY && !t->nowhere) {
        static const char *const faces[4] = { "faces up", "faces down", "faces left", "faces right" };
        static const char *const compass[4] = { "faces north", "faces south", "faces west", "faces east" };
        const AccPlayer *p = nav_player();
        const s32 map = p->grid && ACC_SAME_MAP(p->at.map, t->at.map) ? p->at.map | t->at.map : -1;
        const char *const *facing = nav_cardinal_at(map) ? compass : faces;

        nav_part_offset(&l, t, p);
        acc_part(&l, "%s", t->turned > 0 ? ui_tr(facing[(t->turned - 1) & 3]) : "");
        part_storey(&l, t);
        acc_part(&l, "%s", why);
    }
    acc_position(&l, at + 1, g_list.n);
    g_spoken.key = t->key;
    g_spoken.place = nav_player()->at;
    g_spoken.zone = nav_player()->zone;
    memcpy(g_spoken.name, t->name, sizeof g_spoken.name);
    g_spoken.valid = 1;
    acc_line_say(&l, ACC_NOW);
}

static int g_dark_told;
int nav_dark_told(void)
{
    const int was = g_dark_told;

    g_dark_told = 0;
    return was;
}

void nav_too_dark(void)
{
    AccLine l;
    char use[96];
    int known;

    acc_line_start(&l);
    snprintf(use, sizeof use, ui_trf("Use %s."), acc_world_field_move(ACC_MOVE_FLASH, &known));
    acc_part(&l, "%s %s", ui_tr("Too dark."), use);
    g_dark_told = 1;
    acc_line_say(&l, ACC_NOW);
}

void nav_list_tick(void)
{
    const AccPlayer *p = nav_player();

    if (p != NULL && p->free && !p->moving && g_filter.state == ACC_PATH_BUSY
        && eidos_settings_get(EIDOS_OPT_NAV_HIDE_UNREACHABLE) && filter_matches(p, acc_world_change())) {
        filter_advance();
    }
    if (g_list.asked != 0 && nav_player() != NULL && g_list.asked == g_list.chosen) {
        say_chosen(g_list.asked_how);
    } else {
        g_list.asked = 0;
    }
}

static int can_browse(void)
{
    const AccPlayer *p = nav_player();

    if (p == NULL) {
        return 0;
    }
    if (acc_world_things() == 0) {
        g_spoken.valid = 0;
        acc_say(ACC_NOW, ui_tr("Nothing here"));
        return 0;
    }
    return 1;
}

void nav_browse(int step)
{
    int at, i;

    if (!can_browse()) {
        return;
    }
    order_now();
    if (g_list.n > 0) {
        at = chosen_place();
        at = at < 0 ? 0 : (at + step + g_list.n) % g_list.n;
        for (i = 0; i < g_list.n && nav_thing_by_key(g_list.key[at]) == NULL; i++) {
            at = (at + step + g_list.n) % g_list.n;     /* a dust cloud that has just gone */
        }
        g_list.chosen = g_list.key[at];
        g_list.has_chosen = 1;
    }
    say_chosen(0);
}

void nav_browse_category(int step)
{
    int tries;

    if (!can_browse()) {
        return;
    }
    /* -1 (everything) to the last one, round; one with nothing in it is passed over */
    for (tries = 0; tries <= ACC_CATEGORIES; tries++) {
        g_list.cat = (g_list.cat + 1 + step + ACC_CATEGORIES + 1) % (ACC_CATEGORIES + 1) - 1;
        make_order();
        if (g_list.n > 0) {
            break;
        }
    }
    g_list.has_chosen = g_list.n > 0;
    if (g_list.n > 0) {
        g_list.chosen = g_list.key[0];
    }
    say_chosen(1);
}

/* ---- where am I ---------------------------------------------------- */

static const char *thing_on(const AccTile *t)
{
    const int n = acc_world_things();
    int i;

    for (i = 0; i < n; i++) {
        const AccThing *a = acc_world_thing(i);

        if (a != NULL && a->category != ACC_C_PLACE && a->category != ACC_C_WILD && a->category != ACC_C_STORY && a->at.map == t->map && abs(a->at.h - t->h) <= ((t->map & ACC_MAP_CURVED) != 0 ? 0 : ACC_SAME_FLOOR)
            && t->x >= a->at.x && t->x < a->at.x + (a->w > 0 ? a->w : 1)
            && t->z >= a->at.z && t->z < a->at.z + (a->d > 0 ? a->d : 1)) {
            if (a->state != NULL) {
                static char both[160];

                snprintf(both, sizeof both, "%s, %s", a->name, a->state);
                return both;
            }
            return a->name;
        }
    }
    return NULL;
}

const char *nav_ahead(const AccPlayer *p, int dir, AccStep *st)
{
    AccTile next = acc_tile_next(p->at, dir);
    const AccThing *t;
    const char *name;

    memset(st, 0, sizeof *st);
    st->thing = -1;
    acc_world_step(&p->at, dir, p->how, st);
    if ((p->at.map & ACC_MAP_CURVED) != 0) {
        next = st->to;
    }
    t = st->thing >= 0 ? acc_world_thing(st->thing) : NULL;
    if (t != NULL && t->name[0] != '\0') {
        return t->name;
    }
    if (st->kind == ACC_STEP_LEDGE) {
        return ui_tr("ledge");
    }
    if (st->kind == ACC_STEP_SLIDE && (st->terrain & ACC_T_LEDGE) != 0) {
        return ui_tr("slope, you slide down");
    }
    name = st->kind != ACC_STEP_OK ? thing_on(&next) : NULL;
    if (name != NULL && name[0] != '\0') {
        return name;
    }
    if ((st->terrain & ACC_T_WATER) != 0 && p->how != ACC_ON_WATER) {
        return ui_tr("water");
    }
    if (st->kind == ACC_STEP_NO && (st->terrain & ACC_T_COUNTER) != 0) {
        const AccTile over = acc_tile_next(next, dir);

        name = thing_on(&over);
        return name != NULL && name[0] != '\0' ? name : ui_tr("counter");
    }
    switch (st->kind) {
    case ACC_STEP_NO:      return ui_tr("wall");
    case ACC_STEP_WARP:    return ui_tr("exit");
    case ACC_STEP_BLOCKED: return ui_tr("something in the way");
    default: break;
    }
    if ((st->terrain & (ACC_T_GRASS | ACC_T_DARK)) != 0) {
        return (st->terrain & ACC_T_DARK) != 0 ? ui_tr("dark grass") : ui_tr("tall grass");
    }
    return (st->terrain & ACC_T_ICE) != 0 ? ui_tr("ice") : "";
}

/* Another player on the next tile, who is no hindrance and so is not in the step's answer. */
static const char *player_ahead(const AccPlayer *p)
{
    const AccTile next = acc_tile_next(p->at, p->dir);
    const int n = acc_world_things();
    int i;

    for (i = 0; (p->at.map & ACC_MAP_CURVED) == 0 && i < n; i++) {
        const AccThing *t = acc_world_thing(i);

        if (t->player == ACC_PLAYER_HERE && t->at.map == next.map && t->at.x == next.x && t->at.z == next.z && abs(t->at.h - next.h) <= ACC_SAME_FLOOR) {
            return t->name;
        }
    }
    return "";
}

void nav_where_am_i(void)
{
    const AccPlayer *p = nav_player();
    const char *ahead;
    AccStep st;
    AccLine l;

    if (p == NULL) {
        return;
    }
    acc_line_start(&l);
    acc_part(&l, "%s", nav_place_name());
    acc_part(&l, "%s", acc_season_name());
    acc_part(&l, "%s", acc_clock());
    acc_part(&l, "%s", acc_daytime());
    acc_part(&l, "%s", acc_weather_name());
    acc_part(&l, "%s", acc_world_dark() ? ui_tr("dark") : "");
    if (p->grid && (p->at.map & ACC_MAP_CURVED) == 0) {
        acc_part(&l, "%s %d %d", ui_tr("tile"), p->at.x, p->at.z);
    }
    acc_part(&l, "%s %s", ui_tr("facing"), nav_dir_word_at(p->dir, p->grid ? p->at.map : -1));
    if (p->grid) {
        ahead = nav_ahead(p, p->dir, &st);
        ahead = ahead[0] != '\0' ? ahead : player_ahead(p);
        acc_part(&l, "%s: %s", ui_tr("ahead"), ahead[0] != '\0' ? ahead : ui_tr("free"));
    }
    acc_line_say(&l, ACC_NOW);
}
