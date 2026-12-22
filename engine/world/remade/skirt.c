/*
 * engine/world/remade/skirt.c -- a room of walkways over a pit (Dragonspiral
 * Tower's floors): a wall under every edge of a walk surface that ends in
 * the air.
 *
 * The room is paths on tall blocks, joined by ramps.  The map gives a block
 * its sides, but a ramp is a sloped sheet alone and a door's landing a level
 * sheet alone: the field's steep camera sees their tops only.  A battle's low
 * camera sees sheets that hang in the air between the blocks.  So:
 *   - a walk surface is a face of the room that looks up (level or sloped);
 *   - its outline is every edge that belongs to one such face only;
 *     (a face laid on another walk surface, within `lay` units over it, is
 *     a picture on the floor, an emblem's tile the map hangs 4 over the
 *     floor and the battle lays on it: it has no edges of its own);
 *   - an edge of the outline is open when no walk surface goes on beside it
 *     (within `step` units under the point just outside the edge: a ramp's
 *     end on its landing) and the room's own upright faces under it, in the
 *     edge's upright plane and looking the edge's way out (a block's rim and
 *     side, a ramp's rim), stop over the pit's foot;
 *   - an open edge gets a wall from where those faces stop (the edge itself
 *     when there are none) down to the pit's foot (`foot`; default: the
 *     lowest corner of the room's upright faces), looking out,
 *     in the picture of the room's own block sides (the upright faces that
 *     hang under a walk surface's edge already; a room with none, walkways
 *     that hang in the air by design, gets no walls): the one that reaches
 *     lowest and is the largest gives the picture and how it is laid
 *     (a picture pixel a map unit along the wall; down the wall as that face
 *     lays it by the height, so the new wall's bands lie at the heights of the
 *     blocks' beside it), fading by the height as the block sides do (their
 *     colour at their top and at their foot, in six bands).
 *
 * Settings: foot (the pit's height), step (default 1), lay (default 6: the
 * height the battle lays a floor's picture from), min (an edge shorter than
 * this is left; default 2), minh (a wall lower than this is not made; 8).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

#define SK_BANDS 6              /* a new wall's bands of colour, top to foot */

typedef struct {
    const RmTri *t;
    unsigned batch;
    double n[3];
} SkFace;

#define SK_WALKED 0.3           /* a face whose normal's y is this or more is walked on */

/* The room, and how its new walls look. */
typedef struct {
    const RmBatch *b;
    unsigned nb;
    RmOut *out;
    double step, lay, min_len, min_h;   /* the settings */
    SkFace *f;                          /* its faces */
    unsigned nf;
    unsigned char *under;               /* by face: a block side, an upright face that hangs under a walk surface's edge */
    double low, foot;                   /* the block sides' lowest corner; the pit's foot */
    const SkFace *src;                  /* the block side that gives the picture, */
    double vy0, vdy;                    /* and how it lays it by the height: v = vy0 + vdy y */
    double fade_lo, fade_hi;            /* that side's foot and top, */
    double col_lo[3], col_hi[3];        /* and the colours there */
} Skirt;

/* Edge e of a walk surface: its ends, its length on the ground, its way (dx, dz) and its way out (ox, oz): across the
 * edge, away from the face's third corner.  0: shorter than `min`. */
typedef struct {
    const float *pa, *pb;
    double len, dx, dz, ox, oz;
} SkEdge;

static int sk_edge(const Skirt *s, const RmTri *t, int e, SkEdge *g)
{
    const float *pc = t->p[(e + 2) % 3];
    double dx, dz;

    g->pa = t->p[e];
    g->pb = t->p[(e + 1) % 3];
    dx = (double)g->pb[0] - g->pa[0];
    dz = (double)g->pb[2] - g->pa[2];
    g->len = sqrt(dx * dx + dz * dz);
    if (g->len < s->min_len) {
        return 0;
    }
    g->dx = dx / g->len;
    g->dz = dz / g->len;
    g->ox = dz / g->len;
    g->oz = -dx / g->len;
    if (((double)pc[0] - g->pa[0]) * g->ox + ((double)pc[2] - g->pa[2]) * g->oz > 0.0) {
        g->ox = -g->ox;
        g->oz = -g->oz;
    }
    return 1;
}

static int sk_same(const float a[3], const float b[3])
{
    return fabs((double)a[0] - b[0]) < 0.05 && fabs((double)a[1] - b[1]) < 0.05 && fabs((double)a[2] - b[2]) < 0.05;
}

/* Is (x, z) inside the triangle seen from above?  *y: the triangle's height there. */
static int sk_over(const RmTri *t, double x, double z, double *y)
{
    const double ax = t->p[0][0], az = t->p[0][2], bx = t->p[1][0], bz = t->p[1][2], cx = t->p[2][0], cz = t->p[2][2];
    const double d = (bx - ax) * (cz - az) - (cx - ax) * (bz - az);
    double w1, w2;

    if (fabs(d) < 1e-9) {
        return 0;
    }
    w1 = ((x - ax) * (cz - az) - (cx - ax) * (z - az)) / d;
    w2 = ((bx - ax) * (z - az) - (x - ax) * (bz - az)) / d;
    if (w1 < -1e-6 || w2 < -1e-6 || w1 + w2 > 1.0 + 1e-6) {
        return 0;
    }
    *y = t->p[0][1] + w1 * ((double)t->p[1][1] - t->p[0][1]) + w2 * ((double)t->p[2][1] - t->p[0][1]);
    return 1;
}

/* How far down the room's own upright faces go under the point (x, z) of an edge, from the height y: the faces in
 * the edge's upright plane that look its way out, each taken where the upright line through the point crosses it; the
 * lowest height reached without a gap.  mark: the faces that took it down. */
static double sk_cover(const Skirt *s, const SkEdge *g, double x, double z, double y, unsigned char *mark)
{
    const SkFace *f = s->f;
    const unsigned nf = s->nf;
    const double dx = g->dx, dz = g->dz, ox = g->ox, oz = g->oz;
    unsigned j;
    int again = 1, turns = 0, k;

    while (again && turns++ < 16) {
        again = 0;
        for (j = 0; j < nf; j++) {
            const RmTri *u = f[j].t;
            double lo = 1e30, hi = -1e30;
            int n = 0, in_plane = 1;

            if (fabs(f[j].n[1]) >= 0.3 || f[j].n[0] * ox + f[j].n[2] * oz < 0.7) {
                continue;
            }
            for (k = 0; k < 3 && in_plane; k++) {
                in_plane = fabs(((double)u->p[k][0] - x) * ox + ((double)u->p[k][2] - z) * oz) < 0.1;
            }
            if (!in_plane) {
                continue;
            }
            /* (the upright line through the point: where it crosses the face's edges) */
            for (k = 0; k < 3; k++) {
                const float *p = u->p[k], *q = u->p[(k + 1) % 3];
                const double a0 = ((double)p[0] - x) * dx + ((double)p[2] - z) * dz, a1 = ((double)q[0] - x) * dx + ((double)q[2] - z) * dz;

                if ((a0 <= 0.0 && a1 >= 0.0) || (a1 <= 0.0 && a0 >= 0.0)) {
                    const double t = fabs(a1 - a0) < 1e-9 ? 0.0 : -a0 / (a1 - a0);
                    const double yy = p[1] + t * ((double)q[1] - p[1]);

                    lo = yy < lo ? yy : lo;
                    hi = yy > hi ? yy : hi;
                    n++;
                    if (fabs(a1 - a0) < 1e-9) {
                        lo = fmin(lo, fmin(p[1], q[1]));
                        hi = fmax(hi, fmax(p[1], q[1]));
                    }
                }
            }
            if (n >= 2 && hi >= y - 0.3 && lo < y - 0.05) {
                y = lo;
                again = 1;
                if (mark != NULL) {
                    mark[j] = 1;        /* (a face that hangs under the edge) */
                }
            }
        }
    }
    return y;
}

/* The room's faces, those with a size.  0: no memory. */
static int read_faces(Skirt *s)
{
    unsigned bi, j, n = 0;
    int k;

    for (bi = 0; bi < s->nb; bi++) {
        n += s->b[bi].bb ? 0u : s->b[bi].n;
    }
    s->f = (SkFace *)malloc((n > 0 ? n : 1) * sizeof *s->f);
    s->under = (unsigned char *)calloc(n > 0 ? n : 1, 1);
    if (s->f == NULL || s->under == NULL) {
        return 0;
    }
    for (bi = 0; bi < s->nb; bi++) {
        for (j = 0; !s->b[bi].bb && j < s->b[bi].n; j++) {
            SkFace *f = &s->f[s->nf];
            double e1[3], e2[3];

            f->t = &s->b[bi].tri[j];
            f->batch = bi;
            for (k = 0; k < 3; k++) {
                e1[k] = (double)f->t->p[1][k] - f->t->p[0][k];
                e2[k] = (double)f->t->p[2][k] - f->t->p[0][k];
            }
            rm_cross(e1, e2, f->n);
            s->nf += rm_norm(f->n) >= 1e-9;
        }
    }
    return 1;
}

/* The block sides: the upright faces that hang under an edge of a walk surface already, of the draw that has the most of
 * them (a door's landing can lie against the tower's own wall, which then hangs under it too, larger and lower than any
 * block). */
static void find_block_sides(Skirt *s)
{
    unsigned i, bi, best = 0, best_n = 0;
    int e, k;

    for (i = 0; i < s->nf; i++) {
        for (e = 0; e < 3 && s->f[i].n[1] >= SK_WALKED; e++) {
            SkEdge g;

            if (sk_edge(s, s->f[i].t, e, &g)) {
                (void)sk_cover(s, &g, 0.5 * ((double)g.pa[0] + g.pb[0]), 0.5 * ((double)g.pa[2] + g.pb[2]),
                               0.5 * ((double)g.pa[1] + g.pb[1]), s->under);
            }
        }
    }
    for (bi = 0; bi < s->nb; bi++) {
        unsigned n = 0;

        for (i = 0; i < s->nf; i++) {
            n += s->under[i] && s->f[i].batch == bi && fabs(s->f[i].n[1]) < 0.1;
        }
        if (n > best_n) {
            best_n = n;
            best = bi;
        }
    }
    s->low = 1e30;
    for (i = 0; i < s->nf; i++) {
        s->under[i] = s->under[i] && s->f[i].batch == best;
        for (k = 0; k < 3 && s->under[i]; k++) {
            s->low = fmin(s->low, s->f[i].t->p[k][1]);
        }
    }
}

/* A face's foot and top, and how many of its corners are in its upper half. */
static int corners_high(const RmTri *t, double *lo, double *hi)
{
    int k, n = 0;

    *lo = fmin(fmin(t->p[0][1], t->p[1][1]), t->p[2][1]);
    *hi = fmax(fmax(t->p[0][1], t->p[1][1]), t->p[2][1]);
    for (k = 0; k < 3; k++) {
        n += t->p[k][1] > 0.5 * (*lo + *hi);
    }
    return n;
}

/* The block side that gives the picture: the largest of those that reach the lowest corner; and how it lays the picture by
 * the height.  0: there is none. */
static int find_picture(Skirt *s)
{
    double best = 0.0;
    unsigned i;
    int k;

    for (i = 0; i < s->nf; i++) {
        const RmTri *t = s->f[i].t;
        double lo, hi, e1[3], e2[3], c[3], area;
        int a0 = 0, a1 = 1;             /* two corners at two heights */

        if (!s->under[i] || fabs(s->f[i].n[1]) >= 0.1 || s->b[s->f[i].batch].tex < 0) {
            continue;
        }
        (void)corners_high(t, &lo, &hi);
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[0][k];
        }
        rm_cross(e1, e2, c);
        area = rm_norm(c);
        if (lo >= s->low + 1.0 || hi - lo <= 16.0 || area <= best) {
            continue;
        }
        if (fabs((double)t->p[1][1] - t->p[0][1]) < 1.0) {
            a1 = 2;
        }
        if (fabs((double)t->p[a1][1] - t->p[a0][1]) < 1.0) {
            a0 = 1;
            a1 = 2;
        }
        if (fabs((double)t->p[a1][1] - t->p[a0][1]) >= 1.0) {
            best = area;
            s->src = &s->f[i];
            s->vdy = ((double)t->uv[a1][1] - t->uv[a0][1]) / ((double)t->p[a1][1] - t->p[a0][1]);
            s->vy0 = t->uv[a0][1] - s->vdy * t->p[a0][1];
        }
    }
    return s->src != NULL && s->low < 1e29;
}

/* The block sides' colours at their top and at their foot.  A side is two triangles, one with two corners at the top and
 * one with two at the foot; a triangle's colour here is the mean of its corners', so with the means m2 (two at the top)
 * and m1 (one at the top): top = 2 m2 - m1, foot = 2 m1 - m2. */
static void find_fade(Skirt *s)
{
    const RmTri *src = s->src->t, *two, *one = NULL;
    const int high = corners_high(src, &s->fade_lo, &s->fade_hi);
    unsigned i;
    int k;

    for (i = 0; i < s->nf && one == NULL; i++) {
        double lo, hi;
        const int n = s->under[i] && &s->f[i] != s->src ? corners_high(s->f[i].t, &lo, &hi) : 0;

        if ((n == 1 || n == 2) && n != high && fabs(lo - s->fade_lo) < 0.5 && fabs(hi - s->fade_hi) < 0.5) {
            one = s->f[i].t;            /* (the other triangle of the side) */
        }
    }
    one = one != NULL ? one : src;
    two = high == 2 ? src : one;
    one = high == 2 ? one : src;
    for (k = 0; k < 3; k++) {
        const double m2 = two->rgb[k], m1 = one->rgb[k];

        s->col_hi[k] = fmin(255.0, fmax(0.0, 2.0 * m2 - m1));
        s->col_lo[k] = fmin(255.0, fmax(0.0, 2.0 * m1 - m2));
    }
}

/* Is face i laid on another walk surface: a picture on the floor? */
static int laid_on_floor(const Skirt *s, unsigned i)
{
    const RmTri *t = s->f[i].t;
    const double x = ((double)t->p[0][0] + t->p[1][0] + t->p[2][0]) / 3.0, z = ((double)t->p[0][2] + t->p[1][2] + t->p[2][2]) / 3.0;
    const double y = ((double)t->p[0][1] + t->p[1][1] + t->p[2][1]) / 3.0;
    unsigned j;
    double yy;

    for (j = 0; j < s->nf; j++) {
        if (j != i && s->f[j].n[1] >= SK_WALKED && sk_over(s->f[j].t, x, z, &yy) && yy < y - 0.01 && yy >= y - s->lay) {
            return 1;
        }
    }
    return 0;
}

/* Does another walk surface than face i lie on the same edge, or go on just outside it? */
static int goes_on(const Skirt *s, unsigned i, const SkEdge *g)
{
    const double x = 0.5 * ((double)g->pa[0] + g->pb[0]) + 0.5 * g->ox, z = 0.5 * ((double)g->pa[2] + g->pb[2]) + 0.5 * g->oz;
    const double y = 0.5 * ((double)g->pa[1] + g->pb[1]);
    unsigned j;
    double yy;
    int k;

    for (j = 0; j < s->nf; j++) {
        const RmTri *u = s->f[j].t;
        int ca = 0, cb = 0;

        if (j == i || s->f[j].n[1] < SK_WALKED) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            ca |= sk_same(u->p[k], g->pa);
            cb |= sk_same(u->p[k], g->pb);
        }
        if ((ca && cb) || (sk_over(u, x, z, &yy) && yy <= y + 0.05 && yy >= y - s->step)) {
            return 1;
        }
    }
    return 0;
}

/* A wall under the edge, from the heights ya and yb under its ends down to the foot, looking out: SK_BANDS bands, each in
 * the block sides' colour at its height. */
static void hang_wall(const Skirt *s, const SkEdge *g, double ya, double yb)
{
    const float *pa = g->pa, *pb = g->pb;
    const double foot = s->foot, across = g->len / 32.0;
    const unsigned id = s->src->t->id;
    int i, k;

    for (i = 0; i < SK_BANDS; i++) {
        const double t0 = (double)i / SK_BANDS, t1 = (double)(i + 1) / SK_BANDS;
        const double ya0 = ya + (foot - ya) * t0, ya1 = ya + (foot - ya) * t1;
        const double yb0 = yb + (foot - yb) * t0, yb1 = yb + (foot - yb) * t1;
        const double a[3] = { pa[0], ya0, pa[2] }, b[3] = { pb[0], yb0, pb[2] };
        const double af[3] = { pa[0], ya1, pa[2] }, bf[3] = { pb[0], yb1, pb[2] };
        const double ua[2] = { 0.0, s->vy0 + s->vdy * ya0 }, ub[2] = { across, s->vy0 + s->vdy * yb0 };
        const double uaf[2] = { 0.0, s->vy0 + s->vdy * ya1 }, ubf[2] = { across, s->vy0 + s->vdy * yb1 };
        const double ym = 0.25 * (ya0 + ya1 + yb0 + yb1);
        const double w = s->fade_hi > s->fade_lo ? fmin(1.0, fmax(0.0, (ym - s->fade_lo) / (s->fade_hi - s->fade_lo))) : 1.0;
        unsigned char rgb[3];
        double e1[3], e2[3], n[3];

        if (ya0 - ya1 < 1e-6 && yb0 - yb1 < 1e-6) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            rgb[k] = (unsigned char)(s->col_lo[k] + (s->col_hi[k] - s->col_lo[k]) * w);
            e1[k] = b[k] - a[k];
            e2[k] = bf[k] - a[k];
        }
        rm_cross(e1, e2, n);
        if (n[0] * g->ox + n[2] * g->oz >= 0.0) {
            rm_tri(s->out, id, -1, 1, rgb, a, b, bf, ua, ub, ubf, 0, 0);
            rm_tri(s->out, id, -1, 1, rgb, a, bf, af, ua, ubf, uaf, 0, 0);
        } else {
            rm_tri(s->out, id, -1, 1, rgb, a, bf, b, ua, ubf, ub, 0, 0);
            rm_tri(s->out, id, -1, 1, rgb, a, af, bf, ua, uaf, ubf, 0, 0);
        }
    }
}

/* The walls under the open edges of walk surface i, each from where the room's own faces under it stop (taken a little
 * inside each of its ends). */
static void close_edges(const Skirt *s, unsigned i)
{
    const double in = 0.25;
    int e;

    for (e = 0; e < 3; e++) {
        SkEdge g;
        double ya, yb;

        if (!sk_edge(s, s->f[i].t, e, &g) || goes_on(s, i, &g)) {
            continue;
        }
        ya = sk_cover(s, &g, g.pa[0] + in * g.dx, g.pa[2] + in * g.dz, g.pa[1], NULL);
        yb = sk_cover(s, &g, g.pb[0] - in * g.dx, g.pb[2] - in * g.dz, g.pb[1], NULL);
        if (ya <= s->foot + s->min_h && yb <= s->foot + s->min_h) {
            continue;                   /* (the room's own faces reach the foot, or nearly: a tower wall's skirting) */
        }
        hang_wall(s, &g, fmax(ya, s->foot), fmax(yb, s->foot));
    }
}

void rm_skirt(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    Skirt s;
    unsigned i;

    (void)tex;
    (void)ntex;
    memset(&s, 0, sizeof s);
    s.b = b;
    s.nb = nb;
    s.out = out;
    s.step = rm_optf(opt, "step", 1.0);
    s.lay = rm_optf(opt, "lay", 6.0);
    s.min_len = rm_optf(opt, "min", 2.0);
    s.min_h = rm_optf(opt, "minh", 8.0);
    if (read_faces(&s)) {
        find_block_sides(&s);
        s.foot = rm_optf(opt, "foot", s.low);
        if (find_picture(&s)) {         /* (a room without block sides: walkways that hang, left as they are) */
            find_fade(&s);
            for (i = 0; i < s.nf; i++) {
                if (s.f[i].n[1] >= SK_WALKED && !laid_on_floor(&s, i)) {
                    close_edges(&s, i);
                }
            }
        }
    } else {
        out->fail = 1;
    }
    free(s.under);
    free(s.f);
}
