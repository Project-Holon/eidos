/*
 * engine/world/remade/turned.c -- a thing that is alike front and back and
 * has no back: a table (its back edge and its two back legs are not in the
 * model, and a leg has no inner side), a cardboard box (its north side is
 * not).  The field's camera never shows those, so the model leaves them out.
 *
 * Two steps:
 *   1. The back is the front turned half round about the upright through
 *      the thing's middle: every triangle gets a turned copy, lit as the
 *      game lights the model, unless a triangle is already there (a table's
 *      top turned is its top again; its east side turned is its west side).
 *      So a table gets its back edge and its two other legs.
 *   2. Each piece is closed: a side that looks south gets its twin that
 *      looks north on the other end of the same piece (a leg's inner side),
 *      and the other way round, unless something is there.  These are new
 *      triangles in the same pixels.
 *   3. A face its makers painted black is repainted.  The model paints
 *      the sides the field's camera never shows plain black (a table
 *      leg's east and west sides), a cheap shadow.  From a battle camera
 *      that is a black block.  Such a face, and every face made in steps
 *      1 and 2 from one, takes the colour of the brightest face of its
 *      own piece, a little darker by the way it looks (sides, back,
 *      underside), in its own pixels.
 * The middle is the middle of the thing's box, without its flat pieces: a
 * shadow sheet on the floor under it is no part of the thing.
 *
 * The thing rests on the floor (the map holds furniture a few units over a
 * room's floor, and its shadow sheet with it).
 *
 * Right for a thing with two alike halves only.  A building is never made
 * this way: its back is not its front.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

typedef struct {
    float p[3][3];              /* the triangle's corners                        */
    float uv[3][2];
    unsigned id;                /* the model's triangle it is, or comes from     */
    const RmBatch *bt;
    int piece, flat;
    double pz;                  /* the middle of its piece, north to south       */
    unsigned char rgb[3];       /* its colour as the model paints it             */
    unsigned char ref[3];       /* the brightest colour of its piece             */
    int black;                  /* painted black by the model                    */
    int own;                    /* `round=2`: turned about its piece's own axis (pax, pz) */
    double pax;
} Tr;

/* The thing being completed. */
typedef struct {
    const char *opt;
    RmOut *out;
    Tr *tr;                     /* the model's triangles, their turned copies, the twins of both (room: 4 each) */
    unsigned *parent;           /* by triangle: its way to its piece's root */
    unsigned n, n0;             /* how many now; the model's own */
    double lo[3], hi[3];        /* the thing's box, without its flat pieces */
    double cx, cz;              /* its middle */
    int even;                   /* `even=1`: no shading by the way a face looks */
} Body;

/* Two corners at one place (to half a map unit, as the pieces are told apart). */
static int same_pt(const float *a, const float *b)
{
    return lround(a[0] * 2.0) == lround(b[0] * 2.0) && lround(a[1] * 2.0) == lround(b[1] * 2.0) && lround(a[2] * 2.0) == lround(b[2] * 2.0);
}

static void normal_of(const float p[3][3], double n[3])
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = (double)p[1][k] - p[0][k];
        e2[k] = (double)p[2][k] - p[0][k];
    }
    rm_cross(e1, e2, n);
}

/* `even`: does the face look outward from the upright through (cx, cz) (or up)? */
static int outward(const Tr *q, double cx, double cz)
{
    double n[3], c[3];
    int k;

    normal_of(q->p, n);
    if (rm_norm(n) <= 1e-6) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        c[k] = (q->p[0][k] + q->p[1][k] + q->p[2][k]) / 3.0;
    }
    return n[1] > 0.7 || n[0] * (c[0] - cx) + n[2] * (c[2] - cz) > 0.0;
}

/* A triangle in its piece's colour, shaded by the way it looks, in its own pixels. */
static void painted(const Body *bd, const Tr *q)
{
    double c0[3], c1[3], c2[3], t0[2], t1[2], t2[2], n[3], f;
    unsigned char rgb[3];
    int k;

    normal_of(q->p, n);
    rm_norm(n);
    f = bd->even ? 1.0 : n[1] > 0.7 ? 1.0 : n[1] < -0.7 ? 0.55 : n[2] > 0.5 ? 1.0 : n[2] < -0.5 ? 0.78 : 0.86;
    for (k = 0; k < 3; k++) {
        c0[k] = q->p[0][k]; c1[k] = q->p[1][k]; c2[k] = q->p[2][k];
        rgb[k] = (unsigned char)(q->ref[k] * f);
    }
    t0[0] = q->uv[0][0]; t0[1] = q->uv[0][1];
    t1[0] = q->uv[1][0]; t1[1] = q->uv[1][1];
    t2[0] = q->uv[2][0]; t2[1] = q->uv[2][1];
    rm_tri(bd->out, q->id, -1, 1, rgb, c0, c1, c2, t0, t1, t2, 0, 0);
}

/* Is the triangle q a triangle of the list already: the same three corners, or lying on one that faces the
 * same way (a wall's two triangles may be cut along the other diagonal on the other side)? */
static int there(const Tr *tr, unsigned n, const float q[3][3])
{
    double nq[3], c[3];
    unsigned j;
    int x;

    normal_of(q, nq);
    if (rm_norm(nq) <= 1e-6) {
        return 1;                       /* (no area: nothing to add) */
    }
    for (x = 0; x < 3; x++) {
        c[x] = ((double)q[0][x] + q[1][x] + q[2][x]) / 3.0;
    }
    for (j = 0; j < n; j++) {
        double nj[3], f1[3], f2[3], d[3], den, w1, w2;
        int m0 = 0, m1 = 0, m2 = 0, p;

        if (tr[j].flat) {
            continue;
        }
        for (p = 0; p < 3; p++) {
            m0 |= same_pt(q[0], tr[j].p[p]);
            m1 |= same_pt(q[1], tr[j].p[p]);
            m2 |= same_pt(q[2], tr[j].p[p]);
        }
        normal_of(tr[j].p, nj);
        if (rm_norm(nj) <= 1e-6 || rm_dot(nq, nj) <= 0.98) {
            continue;
        }
        if (m0 && m1 && m2) {
            return 1;
        }
        for (x = 0; x < 3; x++) {
            f1[x] = (double)tr[j].p[1][x] - tr[j].p[0][x];
            f2[x] = (double)tr[j].p[2][x] - tr[j].p[0][x];
            d[x] = c[x] - tr[j].p[0][x];
        }
        if (fabs(rm_dot(d, nj)) >= 0.25) {
            continue;
        }
        den = rm_dot(f1, f1) * rm_dot(f2, f2) - rm_dot(f1, f2) * rm_dot(f1, f2);
        if (fabs(den) <= 1e-9) {
            continue;
        }
        w1 = (rm_dot(d, f1) * rm_dot(f2, f2) - rm_dot(d, f2) * rm_dot(f1, f2)) / den;
        w2 = (rm_dot(d, f2) * rm_dot(f1, f1) - rm_dot(d, f1) * rm_dot(f1, f2)) / den;
        if (1.0 - w1 - w2 >= -0.02 && w1 >= -0.02 && w2 >= -0.02) {
            return 1;
        }
    }
    return 0;
}

/* The pieces: triangles that share a corner.  A flat piece has all its triangles in one plane's direction. */
static void find_pieces(Body *bd)
{
    Tr *tr = bd->tr;
    unsigned i, j;
    int p, q;

    for (i = 0; i < bd->n0; i++) {
        bd->parent[i] = i;
    }
    for (i = 0; i < bd->n0; i++) {
        for (j = 0; j < i; j++) {
            int share = 0;

            for (p = 0; p < 3 && !share; p++) {
                for (q = 0; q < 3 && !share; q++) {
                    share = same_pt(tr[i].p[p], tr[j].p[q]);
                }
            }
            if (share) {
                bd->parent[rm_root(bd->parent, i)] = rm_root(bd->parent, j);
            }
        }
    }
    for (i = 0; i < bd->n0; i++) {
        tr[i].piece = (int)rm_root(bd->parent, i);
        tr[i].flat = 1;
    }
}

/* Each piece's middle, north to south, and whether it is flat. */
static void piece_shapes(Body *bd)
{
    unsigned i, j, k;

    for (i = 0; i < bd->n0; i++) {
        double n1v[3], n2v[3], zlo = 1e30, zhi = -1e30, pymin = 1e30;
        int first = -1;

        for (j = 0; j < bd->n0; j++) {
            if (bd->tr[j].piece == bd->tr[i].piece) {
                for (k = 0; k < 3; k++) {
                    pymin = bd->tr[j].p[k][1] < pymin ? bd->tr[j].p[k][1] : pymin;
                }
            }
        }
        for (j = 0; j < bd->n0; j++) {
            if (bd->tr[j].piece == bd->tr[i].piece) {
                double nj[3];

                first = first < 0 ? (int)j : first;
                normal_of(bd->tr[j].p, nj);
                if (rm_norm(nj) > 1e-6 && fabs(nj[1]) > 0.98 && bd->tr[j].p[0][1] < pymin + 0.3) {
                    continue;           /* (the level sheet at its foot, a shadow: no part of its shape) */
                }
                for (k = 0; k < 3; k++) {
                    zlo = bd->tr[j].p[k][2] < zlo ? bd->tr[j].p[k][2] : zlo;
                    zhi = bd->tr[j].p[k][2] > zhi ? bd->tr[j].p[k][2] : zhi;
                }
            }
        }
        bd->tr[i].pz = (zlo + zhi) / 2.0;
        normal_of(bd->tr[i].p, n1v);
        normal_of(bd->tr[first].p, n2v);
        if (rm_norm(n1v) > 1e-6 && rm_norm(n2v) > 1e-6 && fabs(rm_dot(n1v, n2v)) <= 0.98) {
            for (j = 0; j < bd->n0; j++) {
                if (bd->tr[j].piece == bd->tr[i].piece) {
                    bd->tr[j].flat = 0;
                }
            }
        }
    }
}

/* The box of the thing, without its flat pieces.  0: it has no others. */
static int thing_box(Body *bd)
{
    unsigned i;
    int any = 0, j, k;

    for (k = 0; k < 3; k++) {
        bd->lo[k] = 1e30;
        bd->hi[k] = -1e30;
    }
    for (i = 0; i < bd->n0; i++) {
        for (j = 0; !bd->tr[i].flat && j < 3; j++) {
            any = 1;
            for (k = 0; k < 3; k++) {
                bd->lo[k] = fmin(bd->lo[k], bd->tr[i].p[j][k]);
                bd->hi[k] = fmax(bd->hi[k], bd->tr[i].p[j][k]);
            }
        }
    }
    return any;
}

/* `round=1`: a round thing whose far side is missing (a pot): its box ends short at the north, so the box's middle
 * is not its axis.  It is as deep as it is wide: its axis stands half its width behind its south end, and every piece's
 * middle is the axis.  Its far side is then its near side turned, lit by the game as the near side is (the same smooth
 * light, corner by corner), and no twin is made beside it. */
static void round_thing(Body *bd)
{
    unsigned i;

    bd->cz = bd->hi[2] - (bd->hi[0] - bd->lo[0]) / 2.0;
    for (i = 0; i < bd->n0; i++) {
        if (!bd->tr[i].flat) {
            bd->tr[i].pz = bd->cz;
        }
    }
}

/* `round=2`: each piece is round about its own axis (a chandelier's ring, each dish under a candle, its column): a
 * piece's axis stands half the piece's width behind its south end, and its far side is its near side turned about it. */
static void round_pieces(Body *bd)
{
    unsigned i, j, k;

    for (i = 0; i < bd->n0; i++) {
        double px0 = 1e30, px1 = -1e30, pz1 = -1e30;

        if (bd->tr[i].flat) {
            continue;
        }
        for (j = 0; j < bd->n0; j++) {
            if (bd->tr[j].piece == bd->tr[i].piece) {
                for (k = 0; k < 3; k++) {
                    px0 = bd->tr[j].p[k][0] < px0 ? bd->tr[j].p[k][0] : px0;
                    px1 = bd->tr[j].p[k][0] > px1 ? bd->tr[j].p[k][0] : px1;
                    pz1 = bd->tr[j].p[k][2] > pz1 ? bd->tr[j].p[k][2] : pz1;
                }
            }
        }
        bd->tr[i].pax = (px0 + px1) / 2.0;
        bd->tr[i].pz = pz1 - (px1 - px0) / 2.0;
        bd->tr[i].own = 1;
    }
}

/* Each piece's brightest colour (a piece painted black all over: the thing's brightest). */
static void brightest(Body *bd)
{
    unsigned i, j;
    unsigned char top[3] = { 0, 0, 0 };

    for (i = 0; i < bd->n0; i++) {
        if (!bd->tr[i].flat && !bd->tr[i].black && bd->tr[i].rgb[0] + bd->tr[i].rgb[1] + bd->tr[i].rgb[2] > top[0] + top[1] + top[2]) {
            memcpy(top, bd->tr[i].rgb, 3u);
        }
    }
    for (i = 0; i < bd->n0; i++) {
        int best = -1;

        memcpy(bd->tr[i].ref, top, 3u);
        for (j = 0; j < bd->n0; j++) {
            if (bd->tr[j].piece == bd->tr[i].piece && !bd->tr[j].black && bd->tr[j].rgb[0] + bd->tr[j].rgb[1] + bd->tr[j].rgb[2] > best) {
                best = bd->tr[j].rgb[0] + bd->tr[j].rgb[1] + bd->tr[j].rgb[2];
                memcpy(bd->tr[i].ref, bd->tr[j].rgb, 3u);
            }
        }
    }
}

/* A side is never brighter than the front.  The model lights each face by the field's one light: a table top's
 * east and west edges come out much brighter than its south edge, and read as part of the top.  An upright face that
 * looks east or west and is brighter than the south faces of its piece takes their colour (and painted() shades it as
 * a side). */
static void dim_sides(Body *bd)
{
    unsigned i, j;

    for (i = 0; i < bd->n0; i++) {
        double nv[3], fr[3] = { 0.0, 0.0, 0.0 };
        unsigned cnt = 0;

        if (bd->tr[i].flat || bd->tr[i].black) {
            continue;
        }
        normal_of(bd->tr[i].p, nv);
        if (rm_norm(nv) <= 1e-6 || fabs(nv[0]) < 0.7 || fabs(nv[1]) > 0.3) {
            continue;
        }
        for (j = 0; j < bd->n0; j++) {
            double nj[3];

            if (bd->tr[j].piece != bd->tr[i].piece || bd->tr[j].black) {
                continue;
            }
            normal_of(bd->tr[j].p, nj);
            if (rm_norm(nj) > 1e-6 && nj[2] > 0.9) {
                fr[0] += bd->tr[j].rgb[0]; fr[1] += bd->tr[j].rgb[1]; fr[2] += bd->tr[j].rgb[2];
                cnt++;
            }
        }
        if (cnt > 0 && bd->tr[i].rgb[0] + bd->tr[i].rgb[1] + bd->tr[i].rgb[2] > (fr[0] + fr[1] + fr[2]) / cnt + 12.0) {
            bd->tr[i].ref[0] = (unsigned char)(fr[0] / cnt);
            bd->tr[i].ref[1] = (unsigned char)(fr[1] / cnt);
            bd->tr[i].ref[2] = (unsigned char)(fr[2] / cnt);
            bd->tr[i].black = 1;            /* (repainted below, and its turned copy and twin with it) */
        }
    }
}

/* `even`: one colour a piece: its clearest outside face's. */
static void one_colour(Body *bd)
{
    unsigned i, j;

    for (i = 0; i < bd->n0; i++) {
        int best = -1, bs = -1;

        for (j = 0; j < bd->n0; j++) {
            const int sum = bd->tr[j].rgb[0] + bd->tr[j].rgb[1] + bd->tr[j].rgb[2];

            if (bd->tr[j].piece == bd->tr[i].piece && !bd->tr[j].black && outward(&bd->tr[j], bd->cx, bd->cz) && sum > bs) {
                bs = sum;
                best = (int)j;
            }
        }
        if (best >= 0) {
            memcpy(bd->tr[i].ref, bd->tr[best].rgb, 3u);
        }
    }
}

/* `axis=AX:AY:AZ:CX:CY:CZ`: a thing lying on its side (a pot knocked over: its far half, the one the field camera
 * never shows, is missing): the back is the front turned half round about its own axis, the line through ac along ax.
 * Each face's copy is p' = 2 (c + ((p - c) . a) a) - p, a turn, so it keeps looking outward, in the face's own picture;
 * no twins (step 2 is for things that stand). */
static void turn_lying(Body *bd, const double ax[3], const double ac[3])
{
    unsigned i, j, k;

    for (i = 0; i < bd->n0; i++) {
        Tr q = bd->tr[i];
        double nv[3];

        if (bd->tr[i].flat) {
            continue;
        }
        normal_of(bd->tr[i].p, nv);
        if (rm_norm(nv) > 1e-9 && fabs(rm_dot(nv, ax)) > 0.9) {
            continue;                   /* (an end across the axis, a pot's rim or base: turned, it lies on
                                         * itself, a little off, over its own picture) */
        }
        for (j = 0; j < 3; j++) {
            double d[3], t;

            for (k = 0; k < 3; k++) {
                d[k] = (double)bd->tr[i].p[j][k] - ac[k];
            }
            t = rm_dot(d, ax);
            for (k = 0; k < 3; k++) {
                q.p[j][k] = (float)(2.0 * (ac[k] + t * ax[k]) - bd->tr[i].p[j][k]);
            }
        }
        if (!there(bd->tr, bd->n, q.p)) {
            memcpy(q.ref, bd->tr[i].black ? bd->tr[i].ref : bd->tr[i].rgb, 3u);
            painted(bd, &q);
            bd->tr[bd->n++] = q;
        }
    }
}

/* q's corners: face t's, mirrored north to south at z, the other way round, so that it looks outward. */
static void mirrored(const Tr *t, double z, Tr *q)
{
    int j;

    for (j = 0; j < 3; j++) {
        const int s = j == 0 ? 0 : 3 - j;

        q->p[j][0] = t->p[s][0];
        q->p[j][1] = t->p[s][1];
        q->p[j][2] = (float)(2.0 * z - t->p[s][2]);
        q->uv[j][0] = t->uv[s][0];
        q->uv[j][1] = t->uv[s][1];
    }
}

/* 1. The turned copies (`mirror=1`: mirrored ones).  A level sheet at the thing's foot, its shadow on the floor, gets
 * none. */
static void turned_copies(Body *bd, int mirror)
{
    unsigned i;
    int j;

    for (i = 0; i < bd->n0; i++) {
        const Tr *t = &bd->tr[i];
        const double x = t->own ? t->pax : bd->cx, z = t->own ? t->pz : bd->cz;
        double n[3];
        Tr q = *t;

        normal_of(t->p, n);
        if (t->flat || (rm_norm(n) > 1e-6 && fabs(n[1]) > 0.98 && t->p[0][1] < bd->lo[1] + 0.3)) {
            continue;
        }
        q.pz = 2.0 * z - t->pz;
        if (mirror) {
            mirrored(t, bd->cz, &q);
            memcpy(q.ref, t->rgb, 3u);
        } else {
            for (j = 0; j < 3; j++) {
                q.p[j][0] = (float)(2.0 * x - t->p[j][0]);
                q.p[j][2] = (float)(2.0 * z - t->p[j][2]);
            }
        }
        if (there(bd->tr, bd->n, q.p)) {
            continue;
        }
        if (mirror || q.black || (bd->even && outward(&q, bd->cx, bd->cz))) {
            painted(bd, &q);
        } else {
            rm_turn(bd->out, t->id, x, z);
        }
        bd->tr[bd->n++] = q;
    }
}

/* `plainback=1`: twin q does not wear the front's picture (a television's back has no screen): it is plain, in one
 * pixel of its piece's side, the middle of the biggest face that looks east or west. */
static void plain(const Body *bd, Tr *q)
{
    const Tr *side = NULL;
    double best = 0.0;
    unsigned j;
    int k;

    for (j = 0; j < bd->n0; j++) {
        double n[3], area;

        normal_of(bd->tr[j].p, n);
        area = rm_norm(n);
        if (bd->tr[j].piece == q->piece && area > best && fabs(n[0]) > 0.7) {
            best = area;
            side = &bd->tr[j];
        }
    }
    if (side != NULL) {
        const float u = (side->uv[0][0] + side->uv[1][0] + side->uv[2][0]) / 3.0f;
        const float v = (side->uv[0][1] + side->uv[1][1] + side->uv[2][1]) / 3.0f;

        for (k = 0; k < 3; k++) {
            q->uv[k][0] = u;
            q->uv[k][1] = v;
        }
        q->id = side->id;
        q->bt = side->bt;
        memcpy(q->ref, side->black ? side->ref : side->rgb, 3u);
    }
}

/* 2. Each piece closed: a side that looks south or north gets its twin on the other end of its piece, looking the other
 * way. */
static void close_pieces(Body *bd, int plainback)
{
    const unsigned n1 = bd->n;
    unsigned i;

    for (i = 0; i < n1; i++) {
        Tr q = bd->tr[i];
        double n[3];

        normal_of(q.p, n);
        if (q.flat || rm_norm(n) <= 1e-6 || fabs(n[2]) < 0.7) {
            continue;
        }
        mirrored(&bd->tr[i], q.pz, &q);
        if (plainback) {
            plain(bd, &q);
        }
        if (!there(bd->tr, bd->n, q.p)) {
            painted(bd, &q);
            bd->tr[bd->n++] = q;
        }
    }
}

/* The faces painted black, repainted; the back and the missing sides. */
static void complete(Body *bd)
{
    char ab[128];
    double ax[3] = { 0.0, 1.0, 0.0 }, ac[3];
    unsigned i;

    brightest(bd);
    dim_sides(bd);
    if (bd->even) {
        one_colour(bd);
    }
    /* 3. (first, for the model's own triangles) */
    for (i = 0; i < bd->n0; i++) {
        if (!bd->tr[i].flat && bd->tr[i].black) {
            rm_drop(bd->out, bd->tr[i].id);
            painted(bd, &bd->tr[i]);
        }
    }
    if (rm_opt(bd->opt, "axis", ab, sizeof ab) != NULL
        && sscanf(ab, "%lf:%lf:%lf:%lf:%lf:%lf", &ax[0], &ax[1], &ax[2], &ac[0], &ac[1], &ac[2]) == 6 && rm_norm(ax) > 1e-9) {
        turn_lying(bd, ax, ac);
        return;
    }
    if (rm_optf(bd->opt, "copies", 1) != 0.0) {
        turned_copies(bd, rm_optf(bd->opt, "mirror", 0) != 0.0);
    }
    close_pieces(bd, rm_optf(bd->opt, "plainback", 0) != 0.0);
}

/* The model's triangles.  0: none, or no memory. */
static int load(Body *bd, const RmBatch *b, unsigned nb)
{
    unsigned bi, i, n = 0;

    for (bi = 0; bi < nb; bi++) {
        n += b[bi].bb ? 0u : b[bi].n;
    }
    if (n == 0) {
        return 0;
    }
    bd->tr = (Tr *)calloc((size_t)n * 4u, sizeof *bd->tr);
    bd->parent = (unsigned *)malloc(n * sizeof *bd->parent);
    if (bd->tr == NULL || bd->parent == NULL) {
        bd->out->fail = 1;
        return 0;
    }
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            Tr *q = &bd->tr[bd->n++];

            memcpy(q->p, t->p, sizeof q->p);
            memcpy(q->uv, t->uv, sizeof q->uv);
            memcpy(q->rgb, t->rgb, 3u);
            q->id = t->id;
            q->bt = &b[bi];
            q->black = t->rgb[0] < 16 && t->rgb[1] < 16 && t->rgb[2] < 16;
        }
    }
    bd->n0 = bd->n;
    return 1;
}

/* What every thing gets, completed or not: its cards, upright flat pieces (a plant's leaves), shown from both sides;
 * with `even`, its own faces in their piece's one colour. */
static void finish(Body *bd)
{
    unsigned i;

    for (i = 0; i < bd->n0; i++) {
        double n[3];

        normal_of(bd->tr[i].p, n);
        if (bd->tr[i].flat && rm_norm(n) > 1e-6 && fabs(n[1]) < 0.9) {
            rm_two(bd->out, bd->tr[i].id);
        }
    }
    for (i = 0; bd->even && i < bd->n0; i++) {
        if (!bd->tr[i].flat && !bd->tr[i].black && outward(&bd->tr[i], bd->cx, bd->cz)) {
            painted(bd, &bd->tr[i]);
            rm_drop(bd->out, bd->tr[i].id);
        }
    }
}

void rm_turned(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double round = rm_optf(opt, "round", 0);
    char cb[48];
    Body bd;

    (void)tex;
    (void)ntex;
    memset(&bd, 0, sizeof bd);
    bd.opt = opt;
    bd.out = out;
    bd.even = rm_optf(opt, "even", 0) != 0.0;
    if (load(&bd, b, nb)) {
        find_pieces(&bd);
        piece_shapes(&bd);
        if (thing_box(&bd)) {
            bd.cx = (bd.lo[0] + bd.hi[0]) / 2.0;
            bd.cz = (bd.lo[2] + bd.hi[2]) / 2.0;
            if (rm_opt(opt, "centre", cb, sizeof cb) != NULL) {
                sscanf(cb, "%lf:%lf", &bd.cx, &bd.cz);
            }
            if (round == 1.0) {
                round_thing(&bd);
            } else if (round == 2.0) {
                round_pieces(&bd);
            }
            if (rm_optf(opt, "turn", 1) != 0.0) {       /* (`turn=0`: only the cards from both sides) */
                complete(&bd);
            }
            finish(&bd);
            if (rm_optf(opt, "rest", 1) != 0.0) {
                out->flags |= RM_FLAG_REST;
            }
            rm_seal(b, nb, out, 0.7);
        }
    }
    free(bd.tr);
    free(bd.parent);
}
