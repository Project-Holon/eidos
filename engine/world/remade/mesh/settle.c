/*
 * engine/world/remade/mesh/settle.c -- `settle`: the pieces of a room set down
 * onto what is under them.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../remade.h"
#include "mesh.h"

typedef struct {
    double lo[3], hi[3];
    double shift;                       /* how far down it goes */
    int live;                           /* a triangle of it is still drawn */
    int big;                            /* the room's own floor or walls */
    int flat;                           /* a shadow sheet, a rug */
    int steep, foot;                    /* it has a steep face; a level upward face at its lowest height */
    int sheet;                          /* a sheet that is not flat: a foot and no steep face */
    int done;
} Piece;

/* One room part being set down. */
typedef struct {
    const RmBatch *b;
    RmOut *out;
    int log;                            /* RM_SETTLE_LOG */
    unsigned n, np;
    const RmTri **tri;                  /* the triangles, all draws' together */
    unsigned *bat;                      /* each one's draw */
    unsigned *lab;                      /* each one's piece */
    unsigned *par;
    unsigned char *up;                  /* each one looks up */
    unsigned char *gone;                /* each one was left out by an earlier builder */
    Piece *pc;
} Settle;

/* the height of the upward face `t` (shifted down by `sh`) at (x, z), or -1e30 when (x, z) is not over it */
static double up_at(const RmTri *t, double sh, double x, double z)
{
    const double ax = t->p[0][0], az = t->p[0][2], bx = t->p[1][0], bz = t->p[1][2], cx = t->p[2][0], cz = t->p[2][2];
    const double den = (bz - cz) * (ax - cx) + (cx - bx) * (az - cz);
    double w0, w1, w2;

    if (fabs(den) < 1e-9) {
        return -1e30;
    }
    w0 = ((bz - cz) * (x - cx) + (cx - bx) * (z - cz)) / den;
    w1 = ((cz - az) * (x - cx) + (ax - cx) * (z - cz)) / den;
    w2 = 1.0 - w0 - w1;
    if (w0 < -1e-4 || w1 < -1e-4 || w2 < -1e-4) {
        return -1e30;
    }
    return w0 * t->p[0][1] + w1 * t->p[1][1] + w2 * t->p[2][1] - sh;
}

/* *up: the upward part of a triangle's normal, 1 level and looking up, 0 upright.  0: the triangle has no size. */
static int upward(const RmTri *t, double *up)
{
    double e1[3], e2[3], n[3], l;
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = t->p[1][k] - t->p[0][k];
        e2[k] = t->p[2][k] - t->p[0][k];
    }
    rm_cross(e1, e2, n);
    l = sqrt(rm_dot(n, n));
    *up = l > 1e-9 ? n[1] / l : 0.0;
    return l > 1e-9;
}

static int dropped(const RmOut *out, unsigned id)
{
    unsigned w;

    for (w = 0; w < out->ndrop; w++) {
        if (out->drop[w] == id) {
            return 1;
        }
    }
    return 0;
}

/* `join=X0:X1:Y0:Y1:Z0:Z1+..`: the triangles inside each box are one piece (a chair whose legs and seat the map draws
 * apart: it goes down whole, its legs under its seat). */
static void join_boxes(Settle *st, const char *opt)
{
    char buf[1024];
    const char *jp = rm_opt(opt, "join", buf, sizeof buf);
    unsigned i, k;

    for (; jp != NULL && *jp != '\0'; jp = strchr(jp, '+'), jp = jp != NULL ? jp + 1 : NULL) {
        double bx[6];
        unsigned first = st->n;

        if (sscanf(jp, "%lf:%lf:%lf:%lf:%lf:%lf", &bx[0], &bx[1], &bx[2], &bx[3], &bx[4], &bx[5]) != 6) {
            continue;
        }
        for (i = 0; i < st->n; i++) {
            int in = 1;

            for (k = 0; k < 9 && in; k++) {
                const double v = st->tri[i]->p[k / 3][k % 3];

                in = v >= bx[2 * (k % 3)] && v <= bx[2 * (k % 3) + 1];
            }
            if (in && first == st->n) {
                first = i;
            } else if (in) {
                st->par[rm_root(st->par, i)] = rm_root(st->par, first);
            }
        }
    }
}

/* The pieces, in the order of their first triangles: their boxes and what they are.  0: no memory. */
static int find_pieces(Settle *st)
{
    unsigned *root = (unsigned *)calloc(st->n, sizeof *root);
    unsigned i, j, k;

    if (root == NULL) {
        return 0;
    }
    for (i = 0; i < st->n; i++) {
        const unsigned r = rm_root(st->par, i);

        for (j = 0; j < st->np && root[j] != r; j++) {
        }
        if (j == st->np) {
            root[st->np++] = r;
            for (k = 0; k < 3; k++) {
                st->pc[j].lo[k] = 1e30;
                st->pc[j].hi[k] = -1e30;
            }
        }
        st->lab[i] = j;
        st->pc[j].live |= !st->gone[i];
        for (k = 0; k < 9; k++) {
            const double v = st->tri[i]->p[k / 3][k % 3];

            st->pc[j].lo[k % 3] = fmin(st->pc[j].lo[k % 3], v);
            st->pc[j].hi[k % 3] = fmax(st->pc[j].hi[k % 3], v);
        }
    }
    free(root);
    for (j = 0; j < st->np; j++) {
        Piece *p = &st->pc[j];

        p->flat = p->hi[1] - p->lo[1] < 0.2;
        p->big = !p->flat && (p->hi[0] - p->lo[0] > 100.0 || p->hi[2] - p->lo[2] > 100.0);
        p->done = p->big || !p->live;
    }
    /* (a sheet that is not flat: a piece with no steep face (a body has sides) and a level upward face at its lowest
     * height, which would lie in the plane of what the piece is set down on) */
    for (i = 0; i < st->n; i++) {
        const RmTri *t = st->tri[i];
        Piece *p = &st->pc[st->lab[i]];
        const double foot = p->lo[1] + 0.05;
        double up;

        if (!st->gone[i]) {
            p->steep |= upward(t, &up) && fabs(up) <= 0.7;
            p->foot |= st->up[i] && t->p[0][1] <= foot && t->p[1][1] <= foot && t->p[2][1] <= foot;
        }
    }
    for (j = 0; j < st->np; j++) {
        st->pc[j].sheet = st->pc[j].foot && !st->pc[j].steep;
    }
    return 1;
}

/* Is (x, z) over piece p? */
static int over(const Piece *p, double x, double z)
{
    return x >= p->lo[0] && x <= p->hi[0] && z >= p->lo[2] && z <= p->hi[2];
}

/* The height of the highest upward face under piece j's foot, of the room's shell or a piece already set down: under
 * its middle and up to eight of its lowest corners, a little inward.  -1e30: none. */
static double support_of(const Settle *st, unsigned j)
{
    const Piece *p = &st->pc[j];
    double sx[9], sz[9], sup = -1e30;
    int ns = 1, k, c;
    unsigned i;

    sx[0] = (p->lo[0] + p->hi[0]) * 0.5;
    sz[0] = (p->lo[2] + p->hi[2]) * 0.5;
    for (i = 0; i < st->n && ns < 9; i++) {
        for (k = 0; st->lab[i] == j && k < 3 && ns < 9; k++) {
            const float *q = st->tri[i]->p[k];

            if (q[1] <= p->lo[1] + 0.3) {
                sx[ns] = q[0] + (sx[0] - q[0]) * 0.05;
                sz[ns++] = q[2] + (sz[0] - q[2]) * 0.05;
            }
        }
    }
    for (i = 0; i < st->n; i++) {
        const Piece *o = &st->pc[st->lab[i]];

        if (!st->up[i] || st->gone[i] || st->lab[i] == j || (!o->big && !o->done)) {
            continue;
        }
        for (c = 0; c < ns; c++) {
            const double h = up_at(st->tri[i], o->shift, sx[c], sz[c]);

            if (h <= p->lo[1] + 0.3 && h > sup) {
                sup = h;
            }
        }
    }
    return sup;
}

/* How far each piece goes down, the lowest first: onto the shell and the pieces set down before it. */
static void set_down(Settle *st, double maxd, int base)
{
    double ymin = 1e30;
    unsigned j, at;

    for (j = 0; j < st->np; j++) {
        if (st->pc[j].live && st->pc[j].lo[1] < ymin) {
            ymin = st->pc[j].lo[1];
        }
    }
    for (;;) {
        Piece *p;
        double sup, cx, cz;

        for (j = 0, at = st->np; j < st->np; j++) {
            if (!st->pc[j].done && (at == st->np || st->pc[j].lo[1] < st->pc[at].lo[1])) {
                at = j;
            }
        }
        if (at == st->np) {
            return;
        }
        p = &st->pc[at];
        p->done = 1;
        sup = support_of(st, at);
        if (base && ymin <= p->lo[1] + 0.3 && ymin > sup) {
            sup = ymin;                 /* (the model's own foot: the floor it stands on) */
        }
        if (sup > -1e29) {
            const double gap = p->lo[1] - (p->flat || p->sheet ? sup + 0.15 : sup);

            if (gap > 0.3 && gap <= maxd) {
                p->shift = gap;
            }
        }
        if (p->shift != 0.0 || p->flat) {
            continue;
        }
        /* (sunk into a piece already set down: its middle over that one, its foot between that one's foot and top: they
         * go down together) */
        cx = (p->lo[0] + p->hi[0]) * 0.5;
        cz = (p->lo[2] + p->hi[2]) * 0.5;
        for (j = 0; j < st->np; j++) {
            const Piece *o = &st->pc[j];

            if (j != at && !o->big && o->live && o->shift > p->shift && over(o, cx, cz) && p->lo[1] > o->lo[1] + 0.3
                && p->lo[1] < o->hi[1] - 0.3) {
                p->shift = o->shift;
            }
        }
    }
}

/* Is triangle i the skirt of a body: a level face that looks up at the body's own foot (the shadow painted round a
 * partition, joined to it at its corners)?  Set down with the body it would lie in the plane of the floor, and the two
 * would flicker through one another: it keeps the 0.15 a flat sheet keeps. */
static int skirt(const Settle *st, unsigned i)
{
    const Piece *p = &st->pc[st->lab[i]];
    const RmTri *t = st->tri[i];
    const double foot = p->lo[1] + 0.05;

    return !p->flat && !p->sheet && st->up[i] && t->p[0][1] <= foot && t->p[1][1] <= foot && t->p[2][1] <= foot;
}

/* The moved pieces' triangles again, lower. */
static void move_pieces(Settle *st)
{
    RmOut *out = st->out;
    unsigned i, w;
    int a;

    for (i = 0; i < st->n; i++) {
        const double down = st->pc[st->lab[i]].shift, shift = down != 0.0 && skirt(st, i) ? down - 0.15 : down;
        const RmTri *t = st->tri[i];
        const unsigned first = out->ntri;
        int cull = st->b[st->bat[i]].cull;
        double q[3][3], uv[3][2];

        if (shift == 0.0 || dropped(out, t->id)) {
            continue;
        }
        for (w = 0; w < out->ntwo; w++) {
            if (out->two[w] == t->id) {
                cull = 0;
            }
        }
        for (a = 0; a < 3; a++) {
            q[a][0] = t->p[a][0];
            q[a][1] = t->p[a][1] - shift;
            q[a][2] = t->p[a][2];
            uv[a][0] = t->uv[a][0];
            uv[a][1] = t->uv[a][1];
        }
        rm_tri(out, t->id, -1, cull, t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
        /* (its turned copy, if an earlier builder turned it: the game draws a turned copy only beside the model's own
         * triangle, which is left out now, so the copy goes down as a triangle of its own, half round about the same
         * upright, the corners in the same order) */
        for (w = 0; w < out->nturn && out->turn[w].id != t->id; w++) {
        }
        if (w < out->nturn) {
            for (a = 0; a < 3; a++) {
                q[a][0] = 2.0 * out->turn[w].cx - q[a][0];
                q[a][2] = 2.0 * out->turn[w].cz - q[a][2];
            }
            rm_tri(out, t->id, -1, cull, t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
        }
        for (w = first; w < out->ntri; w++) {
            out->tri[w].lit = 1;
        }
        rm_drop(out, t->id);
    }
}

/* ---- what earlier builders made ----
 *
 * What a builder made from one triangle of the model is one body: a pouffe, a console.  Each of its triangles finds the
 * piece it goes down with; the body goes down with it when all of them found the same piece, and with the piece it
 * stands on otherwise.  Taken triangle by triangle, a body that reaches out of the moved piece's box was torn: its top
 * down with the piece, its foot left behind. */
typedef struct {
    unsigned src;                       /* the model's triangle it was made from */
    unsigned tri;                       /* out->tri[tri] */
    unsigned piece;                     /* the piece it goes down with; NO_PIECE: none; MOVED: gone down already */
} Made;

#define NO_PIECE 0xFFFFFFFFu
#define MOVED    0xFFFFFFFEu

static int made_cmp(const void *a, const void *b)
{
    const Made *x = (const Made *)a, *y = (const Made *)b;

    return x->src < y->src ? -1 : x->src > y->src;
}

static void lower_tri(RmNew *t, double by)
{
    int k;

    for (k = 0; by != 0.0 && k < 3; k++) {
        t->p[k][1] = (float)(t->p[k][1] - by);
    }
}

/* The smallest moved piece whose box holds t's middle. */
static unsigned piece_round(const Settle *st, const RmNew *t)
{
    double c[3] = { 0, 0, 0 }, vol = 1e30;
    unsigned pick = NO_PIECE, j, k;

    for (k = 0; k < 3; k++) {
        for (j = 0; j < 3; j++) {
            c[j] += t->p[k][j] / 3.0;
        }
    }
    for (j = 0; j < st->np; j++) {
        const Piece *p = &st->pc[j];
        double v = 1.0;
        int in = p->shift != 0.0 && !p->flat;

        for (k = 0; k < 3; k++) {
            in = in && c[k] >= p->lo[k] - 0.5 && c[k] <= p->hi[k] + 0.5;
            v *= p->hi[k] - p->lo[k] + 1;
        }
        if (in && v < vol) {
            vol = v;
            pick = j;
        }
    }
    return pick;
}

/* The piece a body of `n` made triangles stands on: the one whose upward face is the highest under the body's middle at
 * its foot's height or under it (a cup on a table that is set down goes down with the table; a pouffe on the room's
 * floor stays). */
static unsigned stands_on(const Settle *st, const Made *m, unsigned n)
{
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, sup = -1e30, cx, cz;
    unsigned pick = NO_PIECE, i, k;

    for (i = 0; i < n; i++) {
        for (k = 0; k < 9; k++) {
            const double v = st->out->tri[m[i].tri].p[k / 3][k % 3];

            lo[k % 3] = fmin(lo[k % 3], v);
            hi[k % 3] = fmax(hi[k % 3], v);
        }
    }
    cx = (lo[0] + hi[0]) * 0.5;
    cz = (lo[2] + hi[2]) * 0.5;
    for (i = 0; i < st->n; i++) {
        const double h = st->up[i] && !st->gone[i] ? up_at(st->tri[i], 0.0, cx, cz) : -1e30;

        if (h <= lo[1] + 0.3 && h > sup) {
            sup = h;
            pick = st->lab[i];
        }
    }
    if (st->log) {
        fprintf(stderr, "settle: a body of %u triangles (x %.1f..%.1f y %.2f..%.2f z %.1f..%.1f) lies partly in a moved "
                        "piece's box: it stands on %.2f (-1000: nothing) and goes down %.2f whole\n",
                n, lo[0], hi[0], lo[1], hi[1], lo[2], hi[2], pick != NO_PIECE ? sup : -1000.0,
                pick != NO_PIECE ? st->pc[pick].shift : 0.0);
    }
    return pick;
}

/* The first `made` triangles of the output go down with the pieces they belong to.  0: no memory. */
static int move_made(Settle *st, unsigned made)
{
    Made *m = (Made *)calloc(made ? made : 1u, sizeof *m);
    unsigned i, j, w;

    if (m == NULL) {
        return 0;
    }
    for (i = 0; i < made; i++) {
        RmNew *t = &st->out->tri[i];

        m[i].src = t->src;
        m[i].tri = i;
        /* (made from a triangle of the model: with that triangle's piece) */
        for (w = 0; w < st->n && st->tri[w]->id != t->src; w++) {
        }
        if (w < st->n && st->pc[st->lab[w]].live) {
            lower_tri(t, st->pc[st->lab[w]].shift);
            m[i].piece = MOVED;
        } else {
            m[i].piece = piece_round(st, t);
        }
    }
    qsort(m, made, sizeof *m, made_cmp);
    for (i = 0; i < made; i = j) {
        unsigned piece = m[i].piece;
        int same = 1;

        for (j = i; j < made && m[j].src == m[i].src; j++) {
            same = same && m[j].piece == piece;
        }
        if (piece == MOVED) {
            continue;
        }
        piece = same ? piece : stands_on(st, &m[i], j - i);
        for (w = i; piece != NO_PIECE && w < j; w++) {
            lower_tri(&st->out->tri[m[w].tri], st->pc[piece].shift);
        }
    }
    free(m);
    return 1;
}

/* ---- `feet=1` ----
 *
 * The big pieces stay where they are, and a wall among them may end over the ground as the small things do (the
 * Dreamyard's ruin: 3 units).  Moved down it would leave what it carries, so its foot is drawn longer instead: a lowest
 * corner of an upright face goes down to the lowest floor close round it. */

#define FEET_ROUND 2.0          /* the floor is looked up this far from the corner, on its four sides */

static int upright(const float p[3][3])
{
    RmTri t;
    double up;

    memcpy(t.p, p, sizeof t.p);
    return upward(&t, &up) && fabs(up) < 0.2;
}

static double top_of(const RmTri *t)
{
    return fmax(fmax(t->p[0][1], t->p[1][1]), t->p[2][1]);
}

/* The height a wall's foot at q goes down to; q's own height: it stays. */
static double foot_to(const Settle *st, const float *q, double maxd)
{
    double low = 1e30;
    unsigned i;
    int s, k;

    for (i = 0; i < st->n; i++) {
        for (k = 0; k < 3 && !st->gone[i]; k++) {
            const float *o = st->tri[i]->p[k];

            /* (the wall goes on under it: a face whose top is at q's height.  One beside it with a lower foot does not
             * count, nor the ground's own side at the chunk's edge.) */
            if (fabs(o[0] - q[0]) < 0.1 && fabs(o[2] - q[2]) < 0.1 && o[1] < q[1] - 0.05 && upright(st->tri[i]->p)
                && fabs(top_of(st->tri[i]) - q[1]) <= 0.05) {
                return q[1];
            }
        }
    }
    for (s = 0; s < 4; s++) {
        const double x = q[0] + (s & 1 ? FEET_ROUND : -FEET_ROUND), z = q[2] + (s & 2 ? FEET_ROUND : -FEET_ROUND);
        double sup = -1e30;

        for (i = 0; i < st->n; i++) {
            const double h = st->up[i] && !st->gone[i] ? up_at(st->tri[i], st->pc[st->lab[i]].shift, x, z) : -1e30;

            sup = h <= q[1] + 0.3 && h > sup ? h : sup;
        }
        /* (past the chunk's edge only the sheet far under the map is left: no floor of this wall) */
        low = sup >= q[1] - maxd && sup < low ? sup : low;
    }
    return low < q[1] - 0.3 ? low : q[1];
}

/* The big pieces' own walls, and those the earlier builders made from them (the output's first `made` triangles). */
static void lower_feet(Settle *st, unsigned made, double maxd)
{
    unsigned i, w, moved = 0;
    int a;

    for (i = 0; i < made; i++) {
        RmNew *t = &st->out->tri[i];

        for (w = 0; w < st->n && st->tri[w]->id != t->src; w++) {
        }
        if (w < st->n && st->pc[st->lab[w]].big && upright(t->p)) {
            for (a = 0; a < 3; a++) {
                t->p[a][1] = (float)foot_to(st, t->p[a], maxd);
            }
        }
    }
    for (i = 0; i < st->n; i++) {
        const RmTri *t = st->tri[i];
        int cull = st->b[st->bat[i]].cull, down = 0;
        const unsigned first = st->out->ntri;
        double q[3][3], uv[3][2];

        if (!st->pc[st->lab[i]].big || st->gone[i] || !upright(t->p)) {
            continue;
        }
        for (a = 0; a < 3; a++) {
            q[a][0] = t->p[a][0];
            q[a][1] = foot_to(st, t->p[a], maxd);
            q[a][2] = t->p[a][2];
            uv[a][0] = t->uv[a][0];
            uv[a][1] = t->uv[a][1];
            down |= q[a][1] != t->p[a][1];
        }
        if (!down) {
            continue;
        }
        for (w = 0; w < st->out->ntwo; w++) {
            if (st->out->two[w] == t->id) {
                cull = 0;
            }
        }
        rm_tri(st->out, t->id, -1, cull, t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
        for (w = first; w < st->out->ntri; w++) {
            st->out->tri[w].lit = 1;
        }
        rm_drop(st->out, t->id);
        moved++;
    }
    if (st->log) {
        fprintf(stderr, "settle: feet: %u faces of the big pieces reach the ground\n", moved);
    }
}

/* ---- RM_SETTLE_LOG ---- */

static void log_moved(const Settle *st)
{
    unsigned j;

    for (j = 0; j < st->np; j++) {
        const Piece *p = &st->pc[j];

        if (p->shift != 0.0) {
            fprintf(stderr, "settle: piece x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f down %.2f\n", p->lo[0], p->hi[0],
                    p->lo[1], p->hi[1], p->lo[2], p->hi[2], p->shift);
        }
    }
}

/* A check, no rule: a piece whose foot lies at another's top in the map, its middle over that one, and that did not go
 * down as far as it or went down farther.  The map draws a body without its top where something stands on it, so the body
 * carries nothing here: a statue's cap stayed in the air over its base.  Such a thing needs a `join` box. */
static void log_apart(const Settle *st)
{
    unsigned j, k;

    for (j = 0; j < st->np; j++) {
        const Piece *p = &st->pc[j];

        for (k = 0; p->live && !p->big && k < st->np; k++) {
            const Piece *o = &st->pc[k];

            if (k != j && o->live && !o->big && !o->flat && fabs(p->lo[1] - o->hi[1]) <= 0.3
                && over(o, (p->lo[0] + p->hi[0]) * 0.5, (p->lo[2] + p->hi[2]) * 0.5) && fabs(p->shift - o->shift) > 0.3) {
                fprintf(stderr, "settle: apart: the piece x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f (down %.2f) stood on the "
                                "piece x %.1f..%.1f y %.1f..%.1f z %.1f..%.1f (down %.2f)\n",
                        p->lo[0], p->hi[0], p->lo[1], p->hi[1], p->lo[2], p->hi[2], p->shift, o->lo[0], o->hi[0], o->lo[1],
                        o->hi[1], o->lo[2], o->hi[2], o->shift);
            }
        }
    }
}

/* `skip=A+B+..`: the textures (their numbers in the piece's own list) whose faces stay where they are and carry nothing. */
static int skipped(const char *opt, int tex)
{
    char buf[80];
    const char *s = rm_opt(opt, "skip", buf, sizeof buf);

    while (s != NULL && *s != '\0') {
        char *end;
        const long v = strtol(s, &end, 10);

        if (end == s) {
            break;
        }
        if (v == tex) {
            return 1;
        }
        s = *end == '+' ? end + 1 : end;
    }
    return 0;
}

/* `settle|max=M`: every piece in the box (triangles joined at their corners: a cabinet, a pillow, a box on a shelf)
 * set down onto what is under it.  The room's own floor and walls (pieces wider than 100 units that are not flat)
 * stay; the others, the lowest first, go down onto the highest upward face under their foot (the floor, or a piece
 * already set down: a pillow onto its bed, a toy onto its cabinet) when that face lies at most M units (default 6)
 * under them: furniture drawn for the field's steep camera a few units over the floor.  A flat piece (a shadow sheet,
 * a rug) keeps 0.15 over what it lies on, and so does a sheet that is not flat (a piece with no steep face and a
 * level upward face at its lowest height: a rug with a corner turned up): set down exactly, that face and the floor's
 * lie in one plane and the two flicker through each other.  A flat piece is set down however wide it is: a shadow sheet over 100 units
 * wide is not the room's shell (a flat floor has nothing under it and stays by that).  Things hung higher (a picture,
 * a ceiling pipe's joint) stay.  Runs last: the parts the earlier builders made inside a moved piece's box go down
 * with it, each body whole (a body that lies only partly in the box goes with the piece it stands on).
 * `skip=A+B`: a tree drawn as sheets one over the other keeps their distances.
 * `feet=1`: the walls among the pieces that stay get longer feet, down to the ground (lower_feet). */
void rm_settle(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const unsigned made = out->ntri;
    Settle st;
    unsigned total = 0, i, j;
    int ok = 0;

    for (i = 0; i < nb; i++) {
        total += b[i].n;
    }
    if (total == 0) {
        return;
    }
    memset(&st, 0, sizeof st);
    st.b = b;
    st.out = out;
    st.log = getenv("RM_SETTLE_LOG") != NULL;
    st.tri = (const RmTri **)calloc(total, sizeof *st.tri);
    st.bat = (unsigned *)calloc(total, sizeof *st.bat);
    st.lab = (unsigned *)calloc(total, sizeof *st.lab);
    st.par = (unsigned *)calloc(total, sizeof *st.par);
    st.up = (unsigned char *)calloc(total, 1);
    st.gone = (unsigned char *)calloc(total, 1);
    st.pc = (Piece *)calloc(total, sizeof *st.pc);
    if (st.tri != NULL && st.bat != NULL && st.lab != NULL && st.par != NULL && st.up != NULL && st.gone != NULL && st.pc != NULL) {
        for (i = 0; i < nb; i++) {
            const int stays = skipped(opt, b[i].tex) || (b[i].tex >= 0 && (unsigned)b[i].tex < ntex && tex[b[i].tex].grass);

            for (j = 0; j < b[i].n; j++) {
                const RmTri *t = &b[i].tri[j];
                double up;

                st.tri[st.n] = t;
                st.bat[st.n] = i;
                /* (the layers of the tall grass stay: the map builds the tufts from them where they lie) */
                st.gone[st.n] = stays || dropped(out, t->id);
                st.up[st.n] = upward(t, &up) && up > 0.7;
                st.n++;
            }
        }
        ok = rm_join(st.tri, st.n, st.par);
        if (ok) {
            join_boxes(&st, opt);
            ok = find_pieces(&st);
        }
    }
    if (ok) {
        set_down(&st, rm_optf(opt, "max", 6.0), rm_optf(opt, "base", 0.0) != 0.0);
        move_pieces(&st);
        ok = move_made(&st, made);
        if (ok && rm_optf(opt, "feet", 0.0) != 0.0) {
            lower_feet(&st, made, rm_optf(opt, "max", 6.0));
        }
        if (st.log) {
            log_apart(&st);
            log_moved(&st);
        }
    }
    if (!ok) {
        out->fail = 1;
    }
    free(st.tri);
    free(st.bat);
    free(st.lab);
    free(st.par);
    free(st.up);
    free(st.gone);
    free(st.pc);
}
