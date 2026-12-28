/*
 * tests/test_shade_moves.c -- the shade of a sprite that moves (engine/world/shade/poses.c, docs/sprite-shading.md).
 *
 * The game sets a sprite's pieces between two dots, so of a piece that lies under another a sliver can show that is thinner
 * than a dot.  When that sliver has another light than both its sides, a thin line runs over the body.  This draws the
 * poses four times as large and looks for such lines, three dots long or more, that are not there at rest.
 *
 *     test_shade_moves DATA_ROOT          five trainers that move (a Pokemon's shade stays with it)
 *     ALL=1 test_shade_moves DATA_ROOT    every trainer; it names those with a line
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
    static const u8 people[SHADE_FILES] = { 1, 3, 4, 5, 6, 0 };
    BwArcFile arc;
    int i, rc = 0;

    memset(f, 0, sizeof *f);
    if (bw_arc_open(&arc, w->back ? "a/0/7/3" : "a/0/7/2") != 0) {
        return -1;
    }
    for (i = 0; i < SHADE_FILES && rc == 0; i++) {
        const u32 m = w->num * 8u + people[i];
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

int main(int argc, char **argv)
{
    static const ShadeWho k[] = { { 1, 0, 0, 37 }, { 1, 0, 0, 38 }, { 1, 0, 0, 40 }, { 1, 1, 0, 0 }, { 1, 1, 0, 3 } };
    ShadeWho w;
    unsigned i;

    if (argc > 1) {
        BW_TEST_SETUP(argc, argv);
        for (i = 0; getenv("ALL") == NULL && i < sizeof k / sizeof k[0]; i++) {
            BW_CHECK_EQ("no line over the body", sheet(&k[i]), 0);
        }
        for (i = 0; getenv("ALL") != NULL && shade_recipe_at(i, &w); i++) {
            const int n = w.kind != 0 ? sheet(&w) : 0;

            if (n != 0) {
                printf("  %u%s%s: %d\n", w.num, w.back ? " back" : "", w.female ? " female" : "", n);
            }
        }
    }
    BW_REPORT("test_shade_moves");
}
