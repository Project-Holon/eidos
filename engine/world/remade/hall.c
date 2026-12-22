/*
 * engine/world/remade/hall.c -- a box hall: straight side walls under a roof
 * that stands out over both ends (the glass-roofed warehouse).  The map has
 * its front, its sides and its roof; its back wall, the roof's back end and
 * the back of what leans on a side are not in the model.
 *
 * What is made, all from the model's own faces and texture pixels:
 *   1. The back wall, where the side walls end, from one side wall to the
 *      other, as high as they are.  It wears the side wall's own texture:
 *      each end takes the side's corner columns (the corner goes on round),
 *      the rest the side's plain column, row by row (the plinth, the bands):
 *      the same wall as the sides, without their doors.
 *   2. The roof's back end: the front's end faces over the wall's top (the
 *      roof's edge band and the gable wall in it), turned to the back, as far
 *      out from the back wall as they are from the front wall, and the
 *      underside between them.
 *   3. `tanks=B:N:GAP`: the lean-to on a side drawn by draw command B (a flat
 *      face with a repeated picture of a tank, a slope of pipe ends over it) is
 *      N tanks: boxes from that face to the wall, GAP apart, each the picture
 *      once; and over each a square pipe that rises from the tank and bends
 *      into the wall, in the picture's own pipe pixels.
 *
 * Settings: corner=W (map units of the side's corner columns, default 8),
 * tanks=B:N:GAP, pipe=W (the pipes' width, default 1.6).
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

/* how a flat face's texture runs: u and v by two of the axes (a, b: 0 x, 1 y, 2 z) */
typedef struct {
    double u0, v0, ua, ub, va, vb, a0, b0;
    int a, b;
} Map;

static int map_of(const RmTri *t, int a, int b, Map *m)
{
    const double da1 = (double)t->p[1][a] - t->p[0][a], db1 = (double)t->p[1][b] - t->p[0][b];
    const double da2 = (double)t->p[2][a] - t->p[0][a], db2 = (double)t->p[2][b] - t->p[0][b];
    const double det = da1 * db2 - da2 * db1;
    const double du1 = (double)t->uv[1][0] - t->uv[0][0], du2 = (double)t->uv[2][0] - t->uv[0][0];
    const double dv1 = (double)t->uv[1][1] - t->uv[0][1], dv2 = (double)t->uv[2][1] - t->uv[0][1];

    if (fabs(det) < 1e-9) {
        return -1;
    }
    m->a = a;
    m->b = b;
    m->a0 = t->p[0][a];
    m->b0 = t->p[0][b];
    m->u0 = t->uv[0][0];
    m->v0 = t->uv[0][1];
    m->ua = (du1 * db2 - du2 * db1) / det;
    m->ub = (du2 * da1 - du1 * da2) / det;
    m->va = (dv1 * db2 - dv2 * db1) / det;
    m->vb = (dv2 * da1 - dv1 * da2) / det;
    return 0;
}

static void map_at(const Map *m, double pa, double pb, double uv[2])
{
    uv[0] = m->u0 + m->ua * (pa - m->a0) + m->ub * (pb - m->b0);
    uv[1] = m->v0 + m->va * (pa - m->a0) + m->vb * (pb - m->b0);
}

static double tri_n(const RmTri *t, int axis)
{
    double e1[3], e2[3], n[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = (double)t->p[1][k] - t->p[0][k];
        e2[k] = (double)t->p[2][k] - t->p[0][k];
    }
    rm_cross(e1, e2, n);
    if (rm_norm(n) <= 0.0) {
        return 0.0;
    }
    return n[axis];
}

/* A four-cornered face, drawn from both sides, lit by the game; its corners turned so it looks along `out`. */
static void quad(RmOut *o, unsigned src, const unsigned char rgb[3], const double p[4][3], const double t[4][2],
                 const double outn[3])
{
    double e1[3], e2[3], n[3];
    unsigned first = o->ntri, i;
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = p[1][k] - p[0][k];
        e2[k] = p[2][k] - p[0][k];
    }
    rm_cross(e1, e2, n);
    if (rm_dot(n, outn) >= 0.0) {
        rm_tri(o, src, -1, 0, rgb, p[0], p[1], p[2], t[0], t[1], t[2], 0, 0);
        rm_tri(o, src, -1, 0, rgb, p[0], p[2], p[3], t[0], t[2], t[3], 0, 0);
    } else {
        rm_tri(o, src, -1, 0, rgb, p[0], p[2], p[1], t[0], t[2], t[1], 0, 0);
        rm_tri(o, src, -1, 0, rgb, p[0], p[3], p[2], t[0], t[3], t[2], 0, 0);
    }
    for (i = first; i < o->ntri; i++) {
        o->tri[i].lit = 1;
    }
}

/* A box from lo to hi, its faces in one flat place of the texture (a pipe: one colour across, its shading the
 * game's light); `skip` the faces left out: bit 0 -x, 1 +x, 2 -y, 3 +y, 4 -z, 5 +z (where it meets another) */
static void box(RmOut *o, unsigned src, const unsigned char rgb[3], const double lo[3], const double hi[3],
                const double uv0[2], const double uv1[2], unsigned skip)
{
    int f;

    for (f = 0; f < 6; f++) {
        const int ax = f / 2, s = f % 2, a = (ax + 1) % 3, b = (ax + 2) % 3;
        double p[4][3], t[4][2], n[3] = { 0, 0, 0 };
        int j;

        if (skip & (1u << f)) {
            continue;
        }
        n[ax] = s ? 1.0 : -1.0;
        for (j = 0; j < 4; j++) {
            p[j][ax] = s ? hi[ax] : lo[ax];
            p[j][a] = j == 0 || j == 3 ? lo[a] : hi[a];
            p[j][b] = j < 2 ? lo[b] : hi[b];
            t[j][0] = j == 0 || j == 3 ? uv0[0] : uv1[0];
            t[j][1] = j < 2 ? uv0[1] : uv1[1];
        }
        quad(o, src, rgb, p, t, n);
    }
}

/* The building: what the model has of it, and where its missing parts go. */
typedef struct {
    const RmBatch *b;
    unsigned nb;
    RmOut *out;
    double cw;                          /* `corner`: how wide the side's corner column is */
    const RmTri *se;                    /* the east side wall's face at the back corner, */
    const RmBatch *sb;                  /* its draw, */
    Map sm;                             /* and how its texture runs */
    double xw, xe, zb, y0, y1;          /* the side walls: west, east, the back's z, foot, top */
    double zr, zf, rx0, rx1;            /* the roof: its back and front ends, its sides */
    /* the tanks (`tanks=DRAW[:N[:GAP]]`) */
    int tb;                             /* the lean-to's draw, or -1 */
    unsigned tanks;                     /* N */
    double gap, pw;                     /* between two of them; a pipe's width (`pipe`) */
    const RmTri *of;                    /* the lean-to's outer face, */
    Map om;                             /* and how its texture runs */
    double side;                        /* which way that face looks (along x) */
    double xo, tz0, tz1, ty0, ty1;      /* where it stands, its ends, its foot and top */
    double ytop;                        /* the lean-to's highest point */
} Hall;

/* The side walls: tall upright faces that look east or west (not the lean-to's). */
static void find_walls(Hall *h)
{
    unsigned bi, i;

    for (bi = 0; bi < h->nb; bi++) {
        for (i = 0; !h->b[bi].bb && (int)bi != h->tb && i < h->b[bi].n; i++) {
            const RmTri *t = &h->b[bi].tri[i];
            const double nx = tri_n(t, 0);
            double tlo = 1e30, thi = -1e30;
            int k;

            if (fabs(nx) < 0.9) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                tlo = t->p[k][1] < tlo ? t->p[k][1] : tlo;
                thi = t->p[k][1] > thi ? t->p[k][1] : thi;
            }
            if (thi - tlo < 20.0) {
                continue;               /* (the roof's eave boards) */
            }
            for (k = 0; k < 3; k++) {
                h->xw = nx < 0.0 && t->p[k][0] < h->xw ? t->p[k][0] : h->xw;
                h->xe = nx > 0.0 && t->p[k][0] > h->xe ? t->p[k][0] : h->xe;
                h->zb = t->p[k][2] < h->zb ? t->p[k][2] : h->zb;
                h->y0 = tlo < h->y0 ? tlo : h->y0;
                h->y1 = thi > h->y1 ? thi : h->y1;
            }
        }
    }
}

/* The east wall's face that reaches the back corner: its texture goes on round the corner. */
static void find_corner(Hall *h)
{
    unsigned bi, i;

    for (bi = 0; bi < h->nb; bi++) {
        for (i = 0; !h->b[bi].bb && (int)bi != h->tb && i < h->b[bi].n; i++) {
            const RmTri *t = &h->b[bi].tri[i];
            int k, at = 0, east = 1;

            for (k = 0; k < 3; k++) {
                east &= fabs(t->p[k][0] - h->xe) < 0.05;
                at |= fabs(t->p[k][2] - h->zb) < 0.05;
            }
            if (east && at && h->se == NULL && tri_n(t, 0) > 0.9) {
                h->se = t;
                h->sb = &h->b[bi];
            }
        }
    }
}

/* The roof: its slopes' ends and sides. */
static void find_roof(Hall *h)
{
    unsigned bi, i;

    for (bi = 0; bi < h->nb; bi++) {
        for (i = 0; !h->b[bi].bb && i < h->b[bi].n; i++) {
            const RmTri *t = &h->b[bi].tri[i];
            int k;

            if (tri_n(t, 1) > 0.25) {
                for (k = 0; k < 3; k++) {
                    if (t->p[k][1] > h->y1 - 0.05) {
                        h->zr = t->p[k][2] < h->zr ? t->p[k][2] : h->zr;
                        h->zf = t->p[k][2] > h->zf ? t->p[k][2] : h->zf;
                        h->rx0 = t->p[k][0] < h->rx0 ? t->p[k][0] : h->rx0;
                        h->rx1 = t->p[k][0] > h->rx1 ? t->p[k][0] : h->rx1;
                    }
                }
            }
        }
    }
}

/* 1. The back wall: corner columns at each end, the plain column between. */
static void back_wall(Hall *h)
{
    unsigned i;
    const double outn[3] = { 0, 0, -1 };
    const double zp = h->zb + h->cw - 0.3;        /* (the side's plain column, just inside its corner) */
    double p[4][3], t[4][2];
    int e;

    for (e = 0; e < 2; e++) {
        const double xo = e == 0 ? h->xe : h->xw, xi = e == 0 ? h->xe - h->cw : h->xw + h->cw;

        p[0][0] = xo; p[0][1] = h->y0;
        p[1][0] = xi; p[1][1] = h->y0;
        p[2][0] = xi; p[2][1] = h->y1;
        p[3][0] = xo; p[3][1] = h->y1;
        for (i = 0; i < 4u; i++) {
            p[i][2] = h->zb;
            map_at(&h->sm, h->zb + fabs(p[i][0] - xo), p[i][1], t[i]);
        }
        quad(h->out, h->se->id, h->sb->rgb, p, t, outn);
    }
    p[0][0] = h->xe - h->cw; p[0][1] = h->y0;
    p[1][0] = h->xw + h->cw; p[1][1] = h->y0;
    p[2][0] = h->xw + h->cw; p[2][1] = h->y1;
    p[3][0] = h->xe - h->cw; p[3][1] = h->y1;
    for (i = 0; i < 4u; i++) {
        p[i][2] = h->zb;
        map_at(&h->sm, zp, p[i][1], t[i]);
    }
    quad(h->out, h->se->id, h->sb->rgb, p, t, outn);
}

/* 2. The roof's back end: the front's end faces over the wall's top, turned to the back; a later draw a hair further
 * out, as the front draws it over the earlier in the same plane. */
static void roof_end(Hall *h)
{
    unsigned bi, i;

    for (bi = 0; bi < h->nb; bi++) {
        for (i = 0; !h->b[bi].bb && (int)bi != h->tb && i < h->b[bi].n; i++) {
            const RmTri *t = &h->b[bi].tri[i];
            double p[3][3], uv[3][2], ylo = 1e30;
            int k, j, end = 1;

            if (tri_n(t, 2) < 0.9) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                end &= fabs(t->p[k][2] - h->zf) < 0.3;
                ylo = t->p[k][1] < ylo ? t->p[k][1] : ylo;
            }
            if (!end || ylo < h->y1 - 0.05) {
                continue;
            }
            for (j = 0; j < 3; j++) {
                const int s = j == 0 ? 0 : 3 - j;

                p[j][0] = t->p[s][0];
                p[j][1] = t->p[s][1];
                p[j][2] = h->zr + (h->zf - t->p[s][2]) - 0.02 * bi;
                uv[j][0] = t->uv[s][0];
                uv[j][1] = t->uv[s][1];
            }
            rm_tri(h->out, t->id, -1, 1, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        }
    }
    /* the underside of the roof's end where it stands out over the back wall, in the wall's top row */
    if (h->zb - h->zr > 0.2 && h->rx1 > h->rx0) {
        const double outn[3] = { 0, -1, 0 };
        double p[4][3], t[4][2];

        p[0][0] = h->rx0; p[0][2] = h->zr;
        p[1][0] = h->rx1; p[1][2] = h->zr;
        p[2][0] = h->rx1; p[2][2] = h->zb;
        p[3][0] = h->rx0; p[3][2] = h->zb;
        for (i = 0; i < 4u; i++) {
            p[i][1] = h->y1;
            map_at(&h->sm, h->zb + h->cw - 0.3, h->y1 - 0.3, t[i]);
        }
        quad(h->out, h->se->id, h->sb->rgb, p, t, outn);
    }
}

/* The lean-to's outer face, the map's own picture of the tanks; its other faces are left out.  0: there is none. */
static int find_tanks(Hall *h)
{
    unsigned i;
    double best = 0.0;
    const RmBatch *k0 = &h->b[h->tb];

    for (i = 0; i < k0->n; i++) {
        const RmTri *t = &k0->tri[i];
        const double nx = tri_n(t, 0);
        double e1[3], e2[3], nn[3], len;
        int k;

        for (k = 0; k < 3; k++) {
            h->ytop = t->p[k][1] > h->ytop ? t->p[k][1] : h->ytop;
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[0][k];
        }
        rm_cross(e1, e2, nn);
        len = rm_norm(nn);
        if (fabs(nx) > 0.9 && len > best) {
            best = len;
            h->of = t;
            h->side = nx;
        }
    }
    if (h->of == NULL || h->tanks < 1u || h->tanks > 16u || map_of(h->of, 2, 1, &h->om) != 0) {
        return 0;
    }
    h->xo = h->of->p[0][0];
    for (i = 0; i < 3u; i++) {
        h->tz0 = h->of->p[i][2] < h->tz0 ? h->of->p[i][2] : h->tz0;
        h->tz1 = h->of->p[i][2] > h->tz1 ? h->of->p[i][2] : h->tz1;
    }
    for (i = 0; i < k0->n; i++) {
        const RmTri *t = &k0->tri[i];
        int k;

        if (fabs(tri_n(t, 0)) > 0.9) {
            for (k = 0; k < 3; k++) {
                h->ty0 = t->p[k][1] < h->ty0 ? t->p[k][1] : h->ty0;
                h->ty1 = t->p[k][1] > h->ty1 ? t->p[k][1] : h->ty1;
            }
        }
        /* (its front end stays as the map has it: the field's camera sees it; the tank's end stands behind) */
        if (tri_n(t, 2) < 0.9) {
            rm_drop(h->out, t->id);
        }
    }
    return 1;
}

/* The middle bar of the picture on the lean-to's face: where its texture repeats. */
static double tank_column(const Hall *h)
{
    double vt[2];

    map_at(&h->om, h->tz0, h->ty1, vt);
    return floor(vt[0]);
}

/* Tank q: its face, its ends and its top, in the picture's tank (the bottom part, as the lean-to's face shows it). */
static void put_tank(Hall *h, unsigned q)
{
    unsigned i;
    const double xin = h->side < 0.0 ? h->xw : h->xe;
    const double L = (h->tz1 - h->tz0) / h->tanks;
    double vt[2], vb[2];
    const double za = h->tz0 + q * L + (q > 0 ? h->gap / 2 : 0.0), zz = h->tz0 + (q + 1) * L - (q + 1 < h->tanks ? h->gap / 2 : 0.0);
    const double xa = h->xo < xin ? h->xo : xin, xb = h->xo < xin ? xin : h->xo;
    const double fl = tank_column(h);
    double p[4][3], t[4][2];
    const double n_out[3] = { h->side < 0.0 ? -1.0 : 1.0, 0, 0 }, n_up[3] = { 0, 1, 0 };
    int e;

    map_at(&h->om, h->tz0, h->ty1, vt);
    map_at(&h->om, h->tz0, h->ty0, vb);

    /* its face: the picture once, from its middle bar to the next: the bar (a pipe down the picture)
     * is where two tanks meet, as the map shows them */
    p[0][0] = h->xo; p[0][1] = h->ty0; p[0][2] = za;
    p[1][0] = h->xo; p[1][1] = h->ty0; p[1][2] = zz;
    p[2][0] = h->xo; p[2][1] = h->ty1; p[2][2] = zz;
    p[3][0] = h->xo; p[3][1] = h->ty1; p[3][2] = za;
    for (i = 0; i < 4u; i++) {
        t[i][0] = fl + 0.5 + (p[i][2] - za) / (zz - za);
        t[i][1] = p[i][1] > h->ty0 + 0.01 ? vt[1] : vb[1];
    }
    quad(h->out, h->of->id, h->b[h->tb].rgb, p, t, n_out);
    /* its ends: the picture's middle bar, as the map's front end shows it */
    for (e = 0; e < 2; e++) {
        const double ze = e == 0 ? za : q + 1 == h->tanks ? zz - 0.05 : zz, n_end[3] = { 0, 0, e == 0 ? -1.0 : 1.0 };

        p[0][0] = xa; p[0][1] = h->ty0; p[0][2] = ze;
        p[1][0] = xb; p[1][1] = h->ty0; p[1][2] = ze;
        p[2][0] = xb; p[2][1] = h->ty1; p[2][2] = ze;
        p[3][0] = xa; p[3][1] = h->ty1; p[3][2] = ze;
        for (i = 0; i < 4u; i++) {
            t[i][0] = fl + 0.42 + 0.16 * (p[i][0] - xa) / (xb - xa);
            t[i][1] = p[i][1] > h->ty0 + 0.01 ? vt[1] : vb[1];
        }
        quad(h->out, h->of->id, h->b[h->tb].rgb, p, t, n_end);
    }
    /* its top: the picture's top row */
    p[0][0] = xa; p[0][1] = h->ty1; p[0][2] = za;
    p[1][0] = xb; p[1][1] = h->ty1; p[1][2] = za;
    p[2][0] = xb; p[2][1] = h->ty1; p[2][2] = zz;
    p[3][0] = xa; p[3][1] = h->ty1; p[3][2] = zz;
    for (i = 0; i < 4u; i++) {
        t[i][0] = fl + 0.5 + (p[i][2] - za) / (zz - za);
        t[i][1] = vt[1] + 0.02;
    }
    quad(h->out, h->of->id, h->b[h->tb].rgb, p, t, n_up);
}

/* A pipe where tank q meets the tank before it (and one at the last tank's far end; the front end keeps the map's own):
 * up from the tanks' outer half, then along into the wall.  In the pipe of the picture's top part, its middle column. */
static void put_pipes(Hall *h, unsigned q)
{
    const double xin = h->side < 0.0 ? h->xw : h->xe, dir = h->side < 0.0 ? 1.0 : -1.0;
    const double L = (h->tz1 - h->tz0) / h->tanks;
    double vt[2];
    const double fl = tank_column(h);
    int e;

    map_at(&h->om, h->tz0, h->ty1, vt);

    for (e = 0; e < (q == 0 ? 2 : 1); e++) {
        const double zj = e == 1 ? h->tz0 + h->pw / 2 : q + 1 == h->tanks ? -1e30 : h->tz0 + (q + 1) * L;
        const double px = h->xo + dir * (h->pw / 2 + 0.8), yh = h->ytop - h->pw;
        const double uv0[2] = { fl + 0.44, floor(vt[1]) + 0.05 }, uv1[2] = { fl + 0.56, floor(vt[1]) + 0.2 };
        double lo[3], hi[3];

        if (zj < -1e29) {
            continue;
        }
        lo[0] = px - h->pw / 2; hi[0] = px + h->pw / 2;
        lo[1] = h->ty1; hi[1] = yh + h->pw / 2;
        lo[2] = zj - h->pw / 2; hi[2] = zj + h->pw / 2;
        box(h->out, h->of->id, h->b[h->tb].rgb, lo, hi, uv0, uv1, 1u << 2);
        if (dir > 0.0) {
            lo[0] = px + h->pw / 2; hi[0] = xin;
        } else {
            lo[0] = xin; hi[0] = px - h->pw / 2;
        }
        lo[1] = yh - h->pw / 2; hi[1] = yh + h->pw / 2;
        box(h->out, h->of->id, h->b[h->tb].rgb, lo, hi, uv0, uv1, 3u);
    }
}

/* The rail along the tanks' tops at their outer edge, that the pipes rise from (the map's picture draws it at the foot of
 * its pipes). */
static void put_rail(Hall *h)
{
    const double dir = h->side < 0.0 ? 1.0 : -1.0;
    double vt[2], lo[3], hi[3], uv0[2], uv1[2];

    map_at(&h->om, h->tz0, h->ty1, vt);
    uv0[0] = 0.44; uv0[1] = floor(vt[1]) + 0.05;
    uv1[0] = 0.56; uv1[1] = floor(vt[1]) + 0.2;
    lo[0] = dir > 0.0 ? h->xo : h->xo - h->pw; hi[0] = dir > 0.0 ? h->xo + h->pw : h->xo;
    lo[0] += dir * 0.3; hi[0] += dir * 0.3;
    lo[1] = h->ty1; hi[1] = h->ty1 + h->pw;
    lo[2] = h->tz0; hi[2] = h->tz1 - 0.1;
    box(h->out, h->of->id, h->b[h->tb].rgb, lo, hi, uv0, uv1, 1u << 2);
}

void rm_hall(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    char eb[64];
    const char *more;
    Hall h;
    unsigned q;

    (void)tex;
    (void)ntex;
    memset(&h, 0, sizeof h);
    h.b = b;
    h.nb = nb;
    h.out = out;
    h.cw = rm_optf(opt, "corner", 8.0);
    h.xw = h.zb = h.y0 = h.zr = h.rx0 = h.tz0 = h.ty0 = 1e30;
    h.xe = h.y1 = h.zf = h.rx1 = h.tz1 = h.ty1 = h.ytop = -1e30;
    h.tb = -1;
    h.tanks = 6;
    h.gap = 0.8;
    h.pw = rm_optf(opt, "pipe", 1.6);
    if (rm_opt(opt, "tanks", eb, sizeof eb) != NULL) {
        h.tb = atoi(eb);
        more = strchr(eb, ':');
        if (more != NULL) {
            sscanf(more + 1, "%u:%lf", &h.tanks, &h.gap);
        }
    }
    find_walls(&h);
    find_corner(&h);
    find_roof(&h);
    if (h.se == NULL || h.xe - h.xw < 4.0 * h.cw || h.y1 - h.y0 < 1.0 || map_of(h.se, 2, 1, &h.sm) != 0) {
        return;
    }
    back_wall(&h);
    if (h.zf - h.zr > 1.0) {
        roof_end(&h);
    }
    if (h.tb >= 0 && (unsigned)h.tb < nb) {
        if (!find_tanks(&h)) {
            return;
        }
        for (q = 0; q < h.tanks; q++) {
            put_tank(&h, q);
            put_pipes(&h, q);
        }
        put_rail(&h);
    }
    /* (the model's own walls end a hair short of a corner here and there: their insides get a back) */
    rm_seal(b, nb, out, 0.7);
}
