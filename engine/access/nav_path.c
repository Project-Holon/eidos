/*
 * engine/access/nav_path.c -- the way from one tile to a thing (nav_path.h).
 *
 * A* with a dearness of 32 a plain tile, so a turn can cost a little (4): of
 * two equal ways the one with fewer turns is spoken and followed more easily.
 * The estimate is the straight number of tiles, and no step may cost less
 * than the tiles it covers, so the way found is the cheapest.  Equal choices
 * are taken in the order they were met: the same map gives the same way.
 */
#include <stdlib.h>
#include <string.h>

#include "nav_path.h"

#define UNIT        32u
#define TURN        4u
#define THROUGH     (40u * UNIT)
#define RISK_WILD   (12u * UNIT)    /* a detour of so many tiles is worth it      */
#define RISK_SEEN   (60u * UNIT)
#define RISK_ZONE   (400u * UNIT)
#define HASH_SIZE   16384u          /* a power of two                            */
#define NODES_MAX   100000          /* 3 MB: more than any of the game's maps has */

static const int k_dx[4] = { 0, 0, -1, 1 }, k_dz[4] = { -1, 1, 0, 0 };

AccTile acc_tile_next(AccTile t, int dir)
{
    t.x = (s16)(t.x + k_dx[dir & 3]);
    t.z = (s16)(t.z + k_dz[dir & 3]);
    return t;
}

int acc_dir_back(int dir) { return dir ^ 1; }

static int gap(int v, int from, int len)
{
    return v < from ? from - v : v >= from + len ? v - (from + len - 1) : 0;
}

static int curved(const AccTile *t)
{
    return (t->map & ACC_MAP_CURVED) != 0;
}

/* The tile a step was aimed at, whatever came of it. */
static AccTile aimed_at(const AccTile *from, int dir, const AccStep *st)
{
    return curved(from) || curved(&st->to) ? st->to : acc_tile_next(*from, dir);
}

/* Tiles between a tile and the nearest of the goal's.  On a line only "is it
 * one of them" can be told. */
static int distance(const AccGoal *g, const AccTile *t)
{
    if (curved(&g->at)) {
        return t->map == g->at.map && t->h == g->at.h && t->x >= g->at.x && t->x < g->at.x + g->w && t->z >= g->at.z
               && t->z < g->at.z + g->d ? 0 : 1000;
    }
    return gap(t->x, g->at.x, g->w) + gap(t->z, g->at.z, g->d);
}

int acc_goal_at(const AccGoal *g, const AccTile *t, int *face)
{
    int dir;

    *face = -1;
    if (curved(&g->at)) {
        if (g->step_on) {
            return distance(g, t) == 0;
        }
        for (dir = 0; dir < 4 && t->map == g->at.map; dir++) {
            AccStep st;

            memset(&st, 0, sizeof st);
            acc_world_step(t, dir, ACC_ON_FOOT, &st);
            if (distance(g, &st.to) == 0 && distance(g, t) != 0) {
                *face = dir;
                return 1;
            }
        }
        return 0;
    }
    if (t->map != g->at.map || abs(t->h - g->at.h) > ACC_SAME_FLOOR) {
        return 0;
    }
    if (g->step_on) {
        return distance(g, t) == 0;
    }
    if (distance(g, t) == 2) {
        /* over a counter: the nurse, a shop's clerk */
        for (dir = 0; dir < 4; dir++) {
            const AccTile n = acc_tile_next(acc_tile_next(*t, dir), dir);
            AccStep st;

            if (distance(g, &n) != 0 || (g->faces >= 0 && g->faces != acc_dir_back(dir))) {
                continue;
            }
            memset(&st, 0, sizeof st);
            acc_world_step(t, dir, ACC_ON_FOOT, &st);
            if (st.kind == ACC_STEP_NO && (st.terrain & ACC_T_COUNTER) != 0) {
                *face = dir;
                return 1;
            }
        }
        return 0;
    }
    if (distance(g, t) != 1) {
        return 0;
    }
    for (dir = 0; dir < 4; dir++) {
        const AccTile n = acc_tile_next(*t, dir);

        if (distance(g, &n) == 0 && (g->faces < 0 || g->faces == acc_dir_back(dir))) {
            *face = dir;
            return 1;
        }
    }
    return 0;
}

static u32 estimate(const AccSearch *s, const AccTile *t)
{
    int d;

    if (!s->has_goal || (curved(&s->goal.at) && curved(t))) {
        return 0;
    }
    if (curved(&s->goal.at) || curved(t)) {
        /* between a line and square ground: how far to the eye, and half of
         * it, as the outside of a bend has fewer steps than tiles */
        int dx, dz;

        acc_world_offset(t, &s->goal.at, &dx, &dz);
        d = (abs(dx) + abs(dz)) / 2 - s->goal.w - s->goal.d;
        return d > 0 ? (u32)d * UNIT : 0u;
    }
    d = distance(&s->goal, t);
    if (!s->goal.step_on) {
        d = d > 2 ? d - 2 : 0;          /* beside it, or over a counter */
    }
    return (u32)d * UNIT;
}

/* ---- the open list: a heap, the smallest first --------------------- */

static int before(const AccPathOpen *a, const AccPathOpen *b)
{
    return a->f != b->f ? a->f < b->f : a->seq < b->seq;
}

static void *grown(void *p, int *cap, int first, size_t size)
{
    const int n = *cap == 0 ? first : *cap * 2;
    void *q = realloc(p, (size_t)n * size);

    if (q != NULL) {
        *cap = n;
    }
    return q;
}

static int push(AccSearch *s, u32 f, s32 node)
{
    AccPathOpen o;
    int i;

    if (s->opens == s->open_cap) {
        void *q = grown(s->open, &s->open_cap, 2048, sizeof *s->open);

        if (q == NULL) {
            return 0;
        }
        s->open = q;
    }
    o.f = f;
    o.seq = s->seq++;
    o.node = node;
    for (i = s->opens++; i > 0 && before(&o, &s->open[(i - 1) / 2]); i = (i - 1) / 2) {
        s->open[i] = s->open[(i - 1) / 2];
    }
    s->open[i] = o;
    return 1;
}

static s32 pop(AccSearch *s)
{
    const s32 best = s->open[0].node;
    const AccPathOpen last = s->open[--s->opens];
    int i = 0, k;

    for (;;) {
        k = 2 * i + 1;
        if (k >= s->opens) {
            break;
        }
        if (k + 1 < s->opens && before(&s->open[k + 1], &s->open[k])) {
            k++;
        }
        if (!before(&s->open[k], &last)) {
            break;
        }
        s->open[i] = s->open[k];
        i = k;
    }
    s->open[i] = last;
    return best;
}

/* ---- the tiles met ------------------------------------------------- */

static u32 slot(int x, int z)
{
    return ((u32)(u16)x * 0x9E3Bu ^ (u32)(u16)z * 0x6A09u ^ ((u32)(u16)z >> 3)) & (HASH_SIZE - 1u);
}

static s32 find(const AccSearch *s, const AccTile *t)
{
    s32 i;

    for (i = s->hash[slot(t->x, t->z)]; i >= 0; i = s->node[i].chain) {
        const AccTile *a = &s->node[i].at;

        if (a->x == t->x && a->z == t->z && a->h == t->h && a->map == t->map) {
            return i;
        }
    }
    return -1;
}

static AccPathNode *add(AccSearch *s, const AccTile *t, int hashed)
{
    AccPathNode *n;

    if (s->nodes == s->node_cap) {
        void *q = grown(s->node, &s->node_cap, 2048, sizeof *s->node);

        if (q == NULL) {
            return NULL;
        }
        s->node = q;
    }
    n = &s->node[s->nodes];
    memset(n, 0, sizeof *n);
    n->at = *t;
    n->chain = -1;
    if (hashed) {
        s32 *h = &s->hash[slot(t->x, t->z)];

        n->chain = *h;
        *h = s->nodes;
    }
    s->nodes++;
    return n;
}

void acc_path_start(AccSearch *s, const AccTile *from, int how, const AccGoal *goal, unsigned flags)
{
    AccPathNode *n;

    s->state = ACC_PATH_LIMIT;
    s->how = how;
    s->flags = flags;
    s->from = *from;
    s->has_goal = goal != NULL;
    if (goal != NULL) {
        s->goal = *goal;
    }
    s->nodes = s->opens = s->steps = s->looked = 0;
    s->seq = 0;
    s->face = s->blocker = -1;
    if (s->hash == NULL) {
        s->hash = malloc(HASH_SIZE * sizeof *s->hash);
    }
    if (s->hash == NULL) {
        return;
    }
    memset(s->hash, 0xFF, HASH_SIZE * sizeof *s->hash);
    n = add(s, from, 1);
    if (n == NULL) {
        return;
    }
    n->parent = -1;
    n->thing = -1;
    n->dir = 0xFF;
    if (push(s, estimate(s, from), 0)) {
        s->state = ACC_PATH_BUSY;
    }
}

int acc_path_also_from(AccSearch *s, const AccTile *from)
{
    AccPathNode *n;

    if (s->hash == NULL || s->nodes >= NODES_MAX || find(s, from) >= 0 || (n = add(s, from, 1)) == NULL) {
        return 0;
    }
    n->parent = -1;
    n->thing = -1;
    n->dir = 0xFF;
    if (push(s, estimate(s, from), s->nodes - 1)) {
        s->state = ACC_PATH_BUSY;
        return 1;
    }
    return 0;
}

/* The way back from node `i`, turned round. */
static int trace(AccSearch *s, s32 i)
{
    const int count = s->node[i].steps;
    int k;

    if (count > ACC_PATH_MAX_STEPS) {
        return ACC_PATH_LIMIT;
    }
    if (s->step == NULL && (s->step = malloc(ACC_PATH_MAX_STEPS * sizeof *s->step)) == NULL) {
        return ACC_PATH_LIMIT;
    }
    s->steps = count;
    s->blocker = -1;
    s->water = 0;
    s->risk = 0;
    for (k = count - 1; k >= 0; k--) {
        const AccPathNode *n = &s->node[i];
        AccPathStep *p = &s->step[k];

        p->from = s->node[n->parent].at;
        p->to = n->at;
        p->dir = n->dir;
        p->kind = n->kind;
        p->terrain = n->terrain;
        p->thing = n->thing;
        if (n->kind == ACC_STEP_BLOCKED) {
            s->blocker = n->thing;
        }
        s->water |= n->kind != ACC_STEP_NO ? 0 : (n->terrain & ACC_T_FALL) != 0 ? 2 : (n->terrain & ACC_T_HOLE) != 0 ? 4 : 1;
        if ((s->flags & ACC_PATH_CAREFUL) != 0 && k < count - 1) {
            s->risk |= acc_world_risk(&p->to);  /* the last tile is the thing's own */
        }
        i = n->parent;
    }
    return ACC_PATH_FOUND;
}

/* 1 when the goal is a door taken by this step: a push against the door, a
 * step into it, or a push to its side while standing on it (a mat). */
static int takes(const AccGoal *g, const AccStep *st, const AccTile *from, int dir)
{
    const AccTile next = aimed_at(from, dir, st);

    return g->exit && st->kind == ACC_STEP_WARP && from->map == g->at.map && (curved(from) || abs(from->h - g->at.h) <= ACC_SAME_FLOOR)
        && (distance(g, &next) == 0 || (g->step_on && distance(g, from) == 0));
}

static int door_from(const AccSearch *s, const AccStep *st, const AccTile *from, int dir)
{
    return s->has_goal && takes(&s->goal, st, from, dir);
}

/* One tile: every step from it.  0: no memory. */
static int expand(AccSearch *s, s32 at, const AccStep st[4])
{
    int dir;

    for (dir = 0; dir < 4; dir++) {
        const AccPathNode from = s->node[at];
        const AccTile next = aimed_at(&from.at, dir, &st[dir]);
        AccTile to = st[dir].to;
        AccPathNode *n;
        u32 cost, g;
        s32 i;
        int tiles, end = 0;

        switch (st[dir].kind) {
        case ACC_STEP_OK:
        case ACC_STEP_LEDGE:
        case ACC_STEP_SLIDE:
        case ACC_STEP_PUSH:
            break;
        case ACC_STEP_WARP:
            if (!door_from(s, &st[dir], &from.at, dir)) {
                continue;
            }
            to = next;
            end = 1;
            break;
        case ACC_STEP_BLOCKED:
            if ((s->flags & ACC_PATH_THROUGH) == 0) {
                continue;
            }
            to = next;
            break;
        case ACC_STEP_NO:
            /* water, on foot; a waterfall, from the water; a hole */
            if ((s->flags & ACC_PATH_THROUGH) == 0 || (st[dir].terrain & (ACC_T_WATER | ACC_T_FALL | ACC_T_HOLE)) == 0
                || (((from.terrain & ACC_T_WATER) != 0 || (from.parent < 0 && s->how == ACC_ON_WATER))
                    && (st[dir].terrain & (ACC_T_FALL | ACC_T_HOLE)) == 0)) {
                continue;
            }
            break;
        default:
            continue;
        }
        tiles = curved(&to) || curved(&from.at) ? 1 : abs(to.x - from.at.x) + abs(to.z - from.at.z);
        cost = (u32)(st[dir].cost > tiles ? st[dir].cost : tiles > 0 ? tiles : 1) * UNIT;
        if (st[dir].kind == ACC_STEP_BLOCKED || st[dir].kind == ACC_STEP_NO) {
            cost += THROUGH;
        }
        if ((s->flags & ACC_PATH_CAREFUL) != 0 && !end) {
            const u32 risk = acc_world_risk(&to);

            cost += ((risk & ACC_RISK_WILD) != 0 ? RISK_WILD : 0u) + ((risk & ACC_RISK_TRAINER) != 0 ? RISK_SEEN : 0u)
                    + ((risk & ACC_RISK_ZONE) != 0 ? RISK_ZONE : 0u);
        }
        g = from.g + cost + (from.dir <= 3 && from.dir != dir ? TURN : 0u);
        i = end ? -1 : find(s, &to);
        if (i >= 0) {
            n = &s->node[i];
            if (n->closed || n->g <= g) {
                continue;
            }
        } else {
            if (s->nodes >= NODES_MAX) {
                return 0;
            }
            n = add(s, &to, !end);
            if (n == NULL) {
                return 0;
            }
            i = s->nodes - 1;
        }
        n->g = g;
        n->parent = at;
        n->dir = (u8)dir;
        n->kind = (u8)st[dir].kind;
        n->terrain = (u16)st[dir].terrain;
        n->thing = (s16)st[dir].thing;
        n->steps = (u16)(from.steps + 1);
        n->end = (u8)end;
        if (!push(s, g + (end ? 0u : estimate(s, &to)), i)) {
            return 0;
        }
    }
    return 1;
}

int acc_path_run(AccSearch *s, int budget)
{
    AccStep st[4];

    while (s->state == ACC_PATH_BUSY && budget > 0) {
        AccPathNode *n;
        s32 i;
        int dir, face, door = 0;

        if (s->opens == 0) {
            s->state = ACC_PATH_NONE;
            break;
        }
        i = pop(s);
        n = &s->node[i];
        if (n->closed) {
            continue;
        }
        n->closed = 1;
        if (n->end) {
            s->state = trace(s, i);
            break;
        }
        budget--;
        s->looked++;
        for (dir = 0; dir < 4; dir++) {
            memset(&st[dir], 0, sizeof st[dir]);
            st[dir].thing = -1;
            /* a search through everything swims once it is on the water */
            acc_world_step(&n->at, dir, (n->terrain & ACC_T_WATER) != 0 ? ACC_ON_WATER : s->how, &st[dir]);
            door |= door_from(s, &st[dir], &n->at, dir);
        }
        n->no_door = (n->terrain & ACC_T_WATER) == 0 && st[0].kind != ACC_STEP_WARP && st[1].kind != ACC_STEP_WARP
            && st[2].kind != ACC_STEP_WARP && st[3].kind != ACC_STEP_WARP;
        /* beside a door is not yet through it; nor is standing on stairs one has
         * just come up by: they take who steps on them, so off and on again */
        if (s->has_goal && !door && !(s->goal.exit && n->parent < 0) && (!s->goal.exit || s->goal.step_on) && acc_goal_at(&s->goal, &n->at, &face)) {
            s->face = face;
            s->state = trace(s, i);
            break;
        }
        if (!expand(s, i, st)) {
            s->state = ACC_PATH_LIMIT;
        }
    }
    return s->state;
}

/* On a line, where can one stand for a goal?  On it, or a step from it. */
static int reach_curved(const AccSearch *s, const AccGoal *goal, s32 *node)
{
    int x, z, k, best = -1, face;

    for (x = goal->at.x; x < goal->at.x + goal->w; x++) {
        for (z = goal->at.z; z < goal->at.z + goal->d; z++) {
            static const int dx[5] = { 0, 0, 0, -1, 1 }, dz[5] = { 0, -1, 1, 0, 0 };

            for (k = 0; k < 9; k++) {
                AccTile t = goal->at;
                AccStep st;
                s32 i;
                int dir, door = 0;

                t.x = (s16)x;
                t.z = (s16)z;
                if (k < 5) {
                    t.x = (s16)(t.x + dx[k]);
                    t.z = (s16)(t.z + dz[k]);
                } else {
                    memset(&st, 0, sizeof st);
                    acc_world_step(&t, k - 5, s->how, &st);
                    t = st.to;
                }
                i = find(s, &t);
                if (i < 0 || (best >= 0 && s->node[i].steps >= best)) {
                    continue;
                }
                for (dir = 0; dir < 4 && goal->exit; dir++) {
                    memset(&st, 0, sizeof st);
                    st.thing = -1;
                    acc_world_step(&t, dir, s->how, &st);
                    door |= takes(goal, &st, &t, dir);
                }
                if (door || ((!goal->exit || goal->step_on) && acc_goal_at(goal, &t, &face))) {
                    best = s->node[i].steps + door;
                    *node = i;
                }
            }
        }
    }
    /* A door where lines cross is walked into from another line too (the stairs of
     * Dragonspiral Tower, from above): any tile that was met can be the one. */
    for (k = 0; goal->exit && best < 0 && k < s->nodes; k++) {
        int dir;

        for (dir = 0; dir < 4 && curved(&s->node[k].at) && !s->node[k].end && !s->node[k].no_door; dir++) {
            AccStep st;

            memset(&st, 0, sizeof st);
            st.thing = -1;
            acc_world_step(&s->node[k].at, dir, s->how, &st);
            if (takes(goal, &st, &s->node[k].at, dir) && (best < 0 || s->node[k].steps + 1 < best)) {
                best = s->node[k].steps + 1;
                *node = k;
            }
        }
    }
    return best;
}

static int reach(const AccSearch *s, const AccGoal *goal, s32 *node)
{
    int x, z, best = -1, face;
    s32 i;

    if (s->hash == NULL || s->nodes == 0) {
        return -1;
    }
    if (curved(&goal->at)) {
        return reach_curved(s, goal, node);
    }
    for (z = goal->at.z - 2; z <= goal->at.z + goal->d + 1; z++) {
        for (x = goal->at.x - 2; x <= goal->at.x + goal->w + 1; x++) {
            for (i = s->hash[slot(x, z)]; i >= 0; i = s->node[i].chain) {
                const AccPathNode *n = &s->node[i];
                int steps = n->steps, dir, door;

                if (n->at.x != x || n->at.z != z || (best >= 0 && steps >= best)) {
                    continue;
                }
                for (dir = 0, door = 0; dir < 4 && goal->exit; dir++) {
                    AccStep st;

                    memset(&st, 0, sizeof st);
                    st.thing = -1;
                    acc_world_step(&n->at, dir, s->how, &st);
                    door |= takes(goal, &st, &n->at, dir);
                }
                if (door || ((!goal->exit || goal->step_on) && acc_goal_at(goal, &n->at, &face))) {
                    best = steps + door;
                    *node = i;
                }
            }
        }
    }
    return best;
}

int acc_path_reach(const AccSearch *s, const AccGoal *goal)
{
    s32 node = -1;

    return reach(s, goal, &node);
}

int acc_path_presses(const AccSearch *s, const AccGoal *goal, int *dx, int *dz)
{
    s32 node = -1;

    *dx = *dz = 0;
    if (reach(s, goal, &node) < 0) {
        return 0;
    }
    for (; node >= 0 && s->node[node].parent >= 0; node = s->node[node].parent) {
        *dx += k_dx[s->node[node].dir & 3];
        *dz += k_dz[s->node[node].dir & 3];
    }
    return 1;
}

s32 acc_path_reach_node(const AccSearch *s, const AccGoal *goal)
{
    s32 node = -1;

    (void)reach(s, goal, &node);
    return node;
}
