/*
 * tests/test_shade_moves.c -- the shade of a sprite that moves (engine/world/shade/poses.c, docs/sprite-shading.md).
 *
 * The game sets a sprite's pieces between two dots, so of a piece that lies under another a sliver can show that is thinner
 * than a dot.  When that sliver has another light than both its sides, a thin line runs over the body.  This draws the
 * poses four times as large and looks for such lines, three dots long or more, that are not there at rest.
 *
 * It also goes through too little of an animation on purpose: a way to stand that is not known has to get the nearest pose.
 *
 *     test_shade_moves DATA_ROOT          five sheets that had them once
 *     ALL=1 test_shade_moves DATA_ROOT    every sheet, some minutes; it names those with a line
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "port_test.h"
#include "pose.h"

#define BIG 4               /* times the size */
#define LONG (3 * BIG - 1)
#define TICKS 600           /* of the animation */

static int g_small[NFIG], g_big[NFIG * BIG * BIG];
static u8 g_shown[SHADE_TEXELS], g_thin[NFIG * BIG * BIG];

static int read_files(const ShadeWho *w, ShadeFiles *f)
{
    static const u8 poke[SHADE_FILES] = { 2, 5, 6, 7, 8, 18 };
    BwArcFile arc;
    int i, rc = 0;

    memset(f, 0, sizeof *f);
    if (bw_arc_open(&arc, "a/0/0/4") != 0) {
        return -1;
    }
    for (i = 0; i < SHADE_FILES && rc == 0; i++) {
        const u32 m = w->num * 20u + poke[i] + (i == SHADE_SHEET ? w->female : 0u) + (w->back && i < SHADE_FIGURE ? 9u : 0u);
        const long n = bw_arc_member_size(&arc, m);

        f->f[i].p = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
        f->f[i].n = n > 0 ? (u32)n : 0u;
        rc = f->f[i].p != NULL && bw_arc_read_member(&arc, m, f->f[i].p, (u32)n) == n ? 0 : -1;
    }
    bw_arc_close(&arc);
    return rc;
}

/* The frame of a sequence at tick t. */
static int frame(const Seq *q, int t)
{
    int i, all = 0, lead = 0;

    for (i = 0; i < q->n; i++) {
        lead += i < q->loop ? q->fr[i].n : 0;
        all += q->fr[i].n;
    }
    if (all <= 0) {
        return 0;
    }
    if (t >= all) {
        t = (q->mode == 2 || q->mode == 4) && all > lead ? lead + (t - lead) % (all - lead) : all - 1;
    }
    for (i = 0; i < q->n - 1 && t >= q->fr[i].n; i++) {
        t -= q->fr[i].n;
    }
    return i;
}

/* The figure at tick t, `by` times the size, and the key of its pose. */
static u16 g_node[256];     /* the frames of its nodes, and how many */
static int g_nodes, g_top;

static u64 draw(const Side *s, int t, int by, int *tx)
{
    static Quad quad[256];
    const int at = frame(&s->top[0], t);
    const Fr *top = &s->top[0].fr[at];
    const Multi *m = &s->multi[top->ix];
    u16 node[256];
    int i, j, n = 0;

    for (i = 0; i < m->cnt && i < 256; i++) {
        const Seq *q = &s->cells[m->n[i].sq];
        const Fr *p = &q->fr[node[i] = (u16)frame(q, t)];

        if (p->ix < s->nhead) {
            quad[n].c = p->ix;
            quad[n].T = shade_place_of(top, p, m->n[i].x, m->n[i].y);
            for (j = 0; j < 6; j++) {
                quad[n].T.m[j] *= by;
            }
            n++;
        }
    }
    memcpy(g_node, node, sizeof node);
    g_nodes = i;
    g_top = at;
    shade_quads(s, quad, n, tx, FW * by, FH * by, FCX * by, FCY * by, 1);
    return shade_pose_key(0, (u32)at, node, (u32)i);
}

static int light(const ShadeSheet *s, int texel)
{
    return s->pen[s->at[texel]].light;
}

/* Thin lines in g_big, across it (down 0) or down it. */
static int lines(const ShadeSheet *now, const ShadeSheet *rest, int down)
{
    const int w = FW * BIG, across = down ? w : 1, along = down ? 1 : w, len = down ? FH * BIG : w, n = down ? w : FH * BIG;
    int x, y, e, found = 0;

    memset(g_thin, 0, sizeof g_thin);
    for (y = 0; y < n; y++) {
        const int *row = g_big + y * along;

        for (x = 1; x < len; x++) {
            const int first = x, z = row[x * across];
            int a, b;

            if (z == row[(x - 1) * across]) {
                continue;
            }
            while (x + 1 < len && row[(x + 1) * across] == z) {
                x++;
            }
            if (x + 1 >= len || x - first + 1 >= BIG - 1 || z < 0 || g_shown[z]) {
                continue;
            }
            a = row[(first - 1) * across];
            b = row[(x + 1) * across];
            if (a >= 0 && b >= 0 && a != b && light(now, z) < 2 && light(now, a) < 2 && light(now, a) == light(now, b)
                && light(now, z) != light(now, a) && light(rest, z) == light(now, a)) {
                g_thin[y * along + first * across] = 1;
            }
        }
    }
    for (x = 0; x < len; x++) {
        int run = 0;

        for (y = 0; y <= n; y++) {
            int on = 0;

            for (e = -1; e <= 1 && y < n; e++) {
                on |= x + e >= 0 && x + e < len && g_thin[y * along + (x + e) * across];
            }
            found += !on && run >= LONG;
            run = on ? run + 1 : 0;
        }
    }
    return found;
}

/* The lines in all poses of one sheet, -1: it could not be made. */
static int sheet(const ShadeWho *who)
{
    static ShadeSheet rest, now;
    ShadeFiles f;
    ShadeMoves *m = NULL;
    Arena *a = shade_arena_new(8u << 20, NULL);
    Side *s = a != NULL ? (Side *)shade_arena_get(&a, sizeof *s) : NULL;
    u8 *rec = NULL, *did = NULL;
    u32 n = 0;
    int t, i, found = -1;

    if (read_files(who, &f) == 0 && s != NULL && shade_make(who, &f, 34, NULL, &rec, &n) == 0 && shade_open(rec, n, 34, &rest) == 0
        && shade_moves(who, &f, 34, NULL, &m) == 0 && (did = (u8 *)calloc(m->keys, 1)) != NULL) {
        shade_side_read(s, &f, &a);
        for (found = t = 0; t < TICKS; t++) {
            const u64 key = draw(s, t, 1, g_small);
            u32 k;

            for (k = 0; k < m->keys && m->key[k] != key; k++) {
            }
            if (k == m->keys || did[k]) {
                BW_CHECK_EQ("the pose is known", k < m->keys, 1);
                continue;
            }
            did[k] = 1;                 /* (each way to stand, also those that share a pose) */
            shade_moves_put(m, (int)m->to[k], &rest, &now);
            memset(g_shown, 0, sizeof g_shown);
            for (i = 0; i < NFIG; i++) {
                if (g_small[i] >= 0 && g_small[i] < (int)SHADE_TEXELS) {
                    g_shown[g_small[i]] = 1;
                }
            }
            (void)draw(s, t, BIG, g_big);
            found += lines(&now, &rest, 0) + lines(&now, &rest, 1);
        }
    }
    for (i = 0; i < SHADE_FILES; i++) {
        free(f.f[i].p);
    }
    free(did);
    free(m);
    free(rec);
    if (a != NULL) {
        shade_arena_free(a);
    }
    return found;
}

static int differ(const ShadeSheet *a, const ShadeSheet *b)
{
    int i, n = 0;

    for (i = 0; i < (int)SHADE_TEXELS; i++) {
        n += memcmp(&a->pen[a->at[i]], &b->pen[b->at[i]], sizeof(ShadePen)) != 0;
    }
    return n;
}

/* Knowing the animation only until each picture was there once, the nearest pose is far better than going on with the last known one. */
static void nearest(const ShadeWho *who)
{
    static ShadeSheet rest, right, got, kept;
    const int all = shade_walk_most;
    ShadeFiles f;
    ShadeMoves *m = NULL, *few = NULL;
    Arena *a = shade_arena_new(8u << 20, NULL);
    Side *s = a != NULL ? (Side *)shade_arena_get(&a, sizeof *s) : NULL;
    u8 *rec = NULL;
    u32 n = 0;
    int t, i, ticks = 0, last = 0, unknown = 0, none = 0;
    long near_by = 0, last_by = 0;

    if (read_files(who, &f) == 0 && s != NULL && shade_make(who, &f, 34, NULL, &rec, &n) == 0 && shade_open(rec, n, 34, &rest) == 0
        && shade_moves(who, &f, 34, NULL, &m) == 0) {
        shade_side_read(s, &f, &a);
        for (i = 0; i < s->top[0].n; i++) {
            ticks += s->top[0].fr[i].n;
        }
        shade_walk_most = ticks;
        (void)shade_moves(who, &f, 34, NULL, &few);
        shade_walk_most = all;
        for (t = 0; few != NULL && t < 10 * ticks; t++) {
            const u64 key = draw(s, t, 1, g_small);
            const int k = shade_moves_find(few, key), full = shade_moves_find(m, key);
            int by;

            if (k >= 0) {
                last = k;
                continue;
            }
            by = shade_moves_near(few, 0, (u32)g_top, g_node, (u32)g_nodes);
            unknown++;
            if (by < 0 || full < 0) {
                none++;
                continue;
            }
            shade_moves_put(m, full, &rest, &right);
            shade_moves_put(few, by, &rest, &got);
            shade_moves_put(few, last, &rest, &kept);
            near_by += differ(&right, &got);
            last_by += differ(&right, &kept);
        }
    }
    printf("  %u after %d ticks: %d of %d ticks unknown, %d without a pose; %ld texels off a tick, %ld with the last known pose\n", who->num, ticks,
           unknown, 10 * ticks, none, unknown > 0 ? near_by / unknown : 0, unknown > 0 ? last_by / unknown : 0);
    BW_CHECK_EQ("there were unknown ways", unknown > 0, 1);
    BW_CHECK_EQ("each has a pose", none, 0);
    BW_CHECK_EQ("the nearest is less than half as far off", 2 * near_by < last_by, 1);
    for (i = 0; i < SHADE_FILES; i++) {
        free(f.f[i].p);
    }
    free(few);
    free(m);
    free(rec);
    if (a != NULL) {
        shade_arena_free(a);
    }
}

int main(int argc, char **argv)
{
    static const ShadeWho k[] = { { 0, 0, 0, 641 }, { 0, 1, 0, 644 }, { 0, 1, 0, 558 }, { 0, 1, 0, 530 }, { 0, 0, 0, 643 } };
    static const ShadeWho k_long[] = { { 0, 1, 0, 637 }, { 0, 1, 0, 609 } };     /* long rounds */
    ShadeWho w;
    unsigned i;

    if (argc > 1) {
        BW_TEST_SETUP(argc, argv);
        for (i = 0; getenv("ALL") == NULL && i < sizeof k / sizeof k[0]; i++) {
            BW_CHECK_EQ("no line over the body", sheet(&k[i]), 0);
        }
        if (getenv("ALL") == NULL) {
            for (i = 0; i < sizeof k_long / sizeof k_long[0]; i++) {
                nearest(&k_long[i]);
            }
        }
        for (i = 0; getenv("ALL") != NULL && shade_recipe_at(i, &w); i++) {
            const int n = w.kind == 0 ? sheet(&w) : 0;

            if (n != 0) {
                printf("  %u%s%s: %d\n", w.num, w.back ? " back" : "", w.female ? " female" : "", n);
            }
        }
    }
    BW_REPORT("test_shade_moves");
}
