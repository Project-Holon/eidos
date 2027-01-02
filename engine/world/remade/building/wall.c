/*
 * engine/world/remade/building/wall.c -- a building's back wall as triangles,
 * in its picture, and what joins it to the house: the gable's pillars and
 * ledge, the corners, the eaves.
 */

#include <math.h>
#include <stdio.h>
#include <string.h>

#include "building.h"

/* A four-cornered piece in the back wall's picture. */
static void put_quad(const Building *h, double q[4][3], double t[4][2], const unsigned char *rgb)
{
    rm_tri(h->out, h->src, h->out->ntex, 1, rgb, q[0], q[1], q[2], t[0], t[1], t[2], 0, 0);
    rm_tri(h->out, h->src, h->out->ntex, 1, rgb, q[0], q[2], q[3], t[0], t[2], t[3], 0, 0);
}

/* The same, seen from its other side. */
static void put_back(const Building *h, double q[4][3], double t[4][2], const unsigned char *rgb)
{
    rm_tri(h->out, h->src, h->out->ntex, 1, rgb, q[0], q[2], q[1], t[0], t[2], t[1], 0, 0);
    rm_tri(h->out, h->src, h->out->ntex, 1, rgb, q[0], q[3], q[2], t[0], t[3], t[2], 0, 0);
}

/* The picture's plain place across, 0..1. */
static double plain_u(const Building *h)
{
    return h->plain < 1e29 ? (h->plain - h->xa) / (h->xb - h->xa) : 0.5;
}

/* Height y in the picture, 0 (top)..1. */
static double at_v(const Building *h, double y)
{
    return (h->yb - y) / (h->yb - h->ground);
}

/* A piece of plain stone, both ways: seen from either side, nothing behind it. */
static void put_stone(const Building *h, double q[4][3])
{
    double t[4][2];
    int j;

    for (j = 0; j < 4; j++) {
        t[j][0] = plain_u(h);
        t[j][1] = at_v(h, q[j][1]);
    }
    put_quad(h, q, t, h->white);
    put_back(h, q, t, h->white);
}

/* --- `gable` --- */

/* Is piece q set into the house by `gable`?  (It stands on the ledge, not on the ground.) */
static int set_in(const Building *h, unsigned q)
{
    unsigned j;

    for (j = 0; j < h->ngq; j++) {
        if (h->gq[j] == q) {
            return 1;
        }
    }
    return 0;
}

/* The pieces cut at the pillars' sides: corners 0 and 3 at one x, 1 and 2 at the other, 0 and 1 the top. */
static void cut_at_pillars(Building *h)
{
    unsigned q, n = h->nq, c;
    int k;

    for (c = 0; c < 4u; c++) {
        for (q = 0; q < n && h->nq < h->n * 3u; q++) {
            double (*s)[3] = h->quad[q], (*d)[3] = h->quad[h->nq];
            const double xc = h->gb[c], a = s[0][0], b = s[1][0];
            double f;

            if (!((xc > a + 0.05 && xc < b - 0.05) || (xc > b + 0.05 && xc < a - 0.05))) {
                continue;
            }
            f = (xc - a) / (b - a);
            memcpy(d, s, sizeof h->quad[q]);
            h->qside[h->nq] = h->qside[q];
            for (k = 0; k < 3; k++) {
                const double top = s[0][k] + (s[1][k] - s[0][k]) * f, bot = s[3][k] + (s[2][k] - s[3][k]) * f;

                s[1][k] = top;          /* (this one: from corner 0 to the cut) */
                s[2][k] = bot;
                d[0][k] = top;          /* (the new one: from the cut to corner 1) */
                d[3][k] = bot;
            }
            h->nq++;
        }
        n = h->nq;
    }
}

/* The way out of a piece of wall, a unit. */
static void way_out(double q[4][3], double n[3])
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = q[1][k] - q[0][k];
        e2[k] = q[2][k] - q[0][k];
    }
    rm_cross(e1, e2, n);
    rm_norm(n);
}

/* `gable=XA:XB:XC:XD:YI:YO:D`: the gable under a roof band copied by `rim` built as the front's is: the band's feet
 * stand on two pillars (XA..XB, XC..XD) in the wall's plane, cut to the band's lower end (YI at the inner side, YO at
 * the outer), and the wall between them over YI is set D into the house, behind the band.  Without it the band lay on
 * a flat wall, in front of it. */
static void gable(Building *h)
{
    double *g = h->gb;
    char buf[256];
    unsigned q, n, j;
    int k;

    if (rm_opt(h->opt, "gable", buf, sizeof buf) == NULL
        || sscanf(buf, "%lf:%lf:%lf:%lf:%lf:%lf:%lf", &g[0], &g[1], &g[2], &g[3], &g[4], &g[5], &g[6]) != 7) {
        return;
    }
    cut_at_pillars(h);
    for (q = 0, n = h->nq; q < n; q++) {
        double (*s)[3] = h->quad[q], (*d)[3] = h->quad[h->nq];
        const double mid = (s[0][0] + s[1][0]) / 2.0;
        const int left = mid > g[0] && mid < g[1], right = mid > g[2] && mid < g[3];

        if (left || right) {            /* (a pillar: its top is the band's lower end) */
            for (j = 0; j < 2u; j++) {
                const double f = left ? (g[1] - s[j][0]) / (g[1] - g[0]) : (s[j][0] - g[2]) / (g[3] - g[2]);
                const double top = g[4] + (g[5] - g[4]) * f;

                s[j][1] = s[j][1] > top ? top : s[j][1];
            }
        } else if (mid > g[1] && mid < g[2] && s[0][1] > g[4] + 0.05 && s[1][1] > g[4] + 0.05
                   && h->nq < h->n * 3u && h->ngq < 16u) {
            double out[3];              /* (between the pillars: the part over YI goes into the house) */

            way_out(s, out);
            memcpy(d, s, sizeof h->quad[q]);
            h->qside[h->nq] = h->qside[q];
            d[2][1] = g[4];
            d[3][1] = g[4];
            for (j = 0; j < 4u; j++) {
                for (k = 0; k < 3; k++) {
                    d[j][k] -= out[k] * g[6];
                }
            }
            s[0][1] = g[4];
            s[1][1] = g[4];
            for (k = 0; k < 3; k++) {
                h->gd[h->ngq][k] = out[k] * g[6];
            }
            h->gq[h->ngq++] = h->nq;
            h->nq++;
        }
    }
}

/* `gable`'s ledge at YI and the pillars' inner sides, from the wall's plane to the set-in gable. */
static void gable_ledge(const Building *h)
{
    unsigned q;
    int s, k;

    for (q = 0; q < h->ngq; q++) {
        double (*g)[3] = h->quad[h->gq[q]], f[4][3];
        const double *d = h->gd[q];

        for (k = 0; k < 3; k++) {       /* (the ledge under this piece of the set-in gable) */
            f[0][k] = g[3][k];
            f[1][k] = g[2][k];
            f[2][k] = g[2][k] + d[k];
            f[3][k] = g[3][k] + d[k];
        }
        put_stone(h, f);
        for (s = 0; s < 2; s++) {       /* (a pillar's inner side where this piece ends at XB or XC) */
            const double *top = g[s == 0 ? 0 : 1], *bot = g[s == 0 ? 3 : 2];

            if (fabs(top[0] - h->gb[1]) > 0.05 && fabs(top[0] - h->gb[2]) > 0.05) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                f[0][k] = bot[k];
                f[1][k] = top[k];
                f[2][k] = top[k] + d[k];
                f[3][k] = bot[k] + d[k];
            }
            put_stone(h, f);
        }
    }
}

/* --- the wall --- */

/* Where in the model's units the place x of piece `q` (its corners' x: `ux`) is across the picture. */
static double across(const Building *h, unsigned q, const double ux[4], double x)
{
    const double mid = (ux[0] + ux[1] + ux[2] + ux[3]) / 4.0;
    unsigned s;

    if ((h->qside[q] || h->flatw) && h->plain < 1e29) {
        return h->plain;                /* (a side wall runs along the house: all of it is the plain place) */
    }
    if (!h->east) {
        return x;
    }
    /* `spans=X0:X1:Z0:Z1+..`: the back's stretch X0..X1 (a wing, a middle block) takes the side's stretch Z0..Z1, at
     * the side's own scale: each part of a back its own window column, not the whole side spread over the whole back
     * (the piece by its middle) */
    for (s = 0; s < h->nspan; s++) {
        const double *p = h->spn[s];

        if (mid >= p[0] - 0.01 && mid <= p[1] + 0.01 && p[1] > p[0]) {
            return p[2] + (x - p[0]) / (p[1] - p[0]) * (p[3] - p[2]);
        }
    }
    /* (`span=A:B`: that stretch of the side lies across the back) */
    return h->qx1 > h->qx0 ? h->sp1 + (x - h->qx0) / (h->qx1 - h->qx0) * (h->sp0 - h->sp1) : h->sp0;
}

/* The wall's pieces, and their inner sides, dark: through an open door or a window the house is dark inside, as the
 * field shows it.  (In the wall's own plane: the two look opposite ways, one is drawn.) */
static void put_wall(Building *h)
{
    const double foot = rm_optf(h->opt, "foot", h->ground), lean = rm_optf(h->opt, "lean", 0.0), flare = rm_optf(h->opt, "flare", 0.0);
    unsigned q, j;

    h->qx0 = 1e30;
    h->qx1 = -1e30;
    for (q = 0; q < h->nq; q++) {
        for (j = 0; j < 4u; j++) {
            h->qx0 = h->quad[q][j][0] < h->qx0 ? h->quad[q][j][0] : h->qx0;
            h->qx1 = h->quad[q][j][0] > h->qx1 ? h->quad[q][j][0] : h->qx1;
        }
    }
    gable(h);
    for (q = 0; q < h->nq; q++) {
        double (*s)[3] = h->quad[q], t[4][2];
        const double ux[4] = { s[0][0], s[1][0], s[2][0], s[3][0] };
        const int high = set_in(h, q);

        for (j = 0; j < 4u; j++) {
            if (j >= 2u && !h->fitted && !high) {
                s[j][1] = foot;         /* (a house on posts: its wall ends at its floor) */
                s[j][2] -= lean;        /* (`lean`: the foot stands out, as the sides' feet do) */
                if (flare != 0.0 && h->qx1 > h->qx0) {
                    const double mid = (h->qx0 + h->qx1) / 2.0;

                    s[j][0] = mid + (s[j][0] - mid) * (1.0 + 2.0 * flare / (h->qx1 - h->qx0));
                }
            }
            t[j][0] = (across(h, q, ux, ux[j]) - h->xa) / (h->xb - h->xa);
            t[j][1] = at_v(h, s[j][1]);
        }
        put_quad(h, s, t, h->white);
        put_back(h, s, t, h->dark);
    }
}

/* `flush=1`: the side walls carried on from where they end to the back wall, as tall as the back wall is at that end,
 * in the back wall's own picture at its end column (the corner post). */
static void close_corners(const Building *h)
{
    unsigned q, j;
    int e;

    if (rm_optf(h->opt, "flush", 0) == 0.0 || h->wzn >= 1e29 || h->wx1 <= h->wx0) {
        return;
    }
    for (e = 0; e < 2; e++) {
        const double xe = e == 0 ? h->wx0 : h->wx1;
        double top = -1e30, zb = 1e30, u = (xe - h->xa) / (h->xb - h->xa);

        for (q = 0; q < h->nq; q++) {
            for (j = 0; j < 2u; j++) {
                if (fabs(h->quad[q][j][0] - xe) < 0.6 && h->quad[q][j][1] > top) {
                    top = h->quad[q][j][1];
                }
            }
            zb = h->quad[q][0][2] < zb ? h->quad[q][0][2] : zb;
        }
        if (top < h->ground + 1.0 || h->wzn <= zb + 0.05) {
            continue;
        }
        u = u < 0.002 ? 0.002 : u > 0.998 ? 0.998 : u;
        {
            double a[4][3] = { { xe, h->ground, zb }, { xe, h->ground, h->wzn }, { xe, top, h->wzn }, { xe, top, zb } };
            double t[4][2] = { { u, 1.0 }, { u, 1.0 }, { u, at_v(h, top) }, { u, at_v(h, top) } };

            /* (corners counter-clockwise seen from outside: from the west for the west end) */
            if (e == 0) {
                put_quad(h, a, t, h->white);
                put_back(h, a, t, h->dark);
            } else {
                put_back(h, a, t, h->white);
                put_quad(h, a, t, h->dark);
            }
        }
    }
}

/* `eaves=1`: each side wall carried up from its top to the roof's underside over it, in its own picture carried on (a
 * hut on posts, whose side walls stop under the slope: through the gap one saw into the hut). */
static void side_walls_to_eaves(const Building *h)
{
    unsigned i, j;
    int e;

    if (rm_optf(h->opt, "eaves", 0) == 0.0) {
        return;
    }
    for (e = 0; e < 2; e++) {
        const double sgn = e == 0 ? -1.0 : 1.0;
        const Tr *s = NULL;
        double top = -1e30, z0 = 1e30, z1 = -1e30, xs = 0.0, rise = 1e30;

        /* the side wall: the upright triangles that look this way; the highest one is the picture's */
        for (i = 0; i < h->n0; i++) {
            if (fabs(h->tr[i].n[1]) > 0.3 || h->tr[i].n[0] * sgn < 0.7) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                z0 = h->tr[i].p[j][2] < z0 ? h->tr[i].p[j][2] : z0;
                z1 = h->tr[i].p[j][2] > z1 ? h->tr[i].p[j][2] : z1;
                if (h->tr[i].p[j][1] > top) {
                    top = h->tr[i].p[j][1];
                    xs = h->tr[i].p[j][0];
                    s = &h->tr[i];
                }
            }
        }
        if (s == NULL || z1 - z0 < 1.0) {
            continue;
        }
        /* the roof's underside straight over the wall's top, the lowest along it */
        for (j = 0; j < 5u; j++) {
            const double o[3] = { xs - sgn * 0.05, top + 0.01, z0 + (z1 - z0) * (0.1 + 0.2 * j) }, up[3] = { 0.0, 1.0, 0.0 };

            for (i = 0; i < h->n0; i++) {
                const double hd = fabs(h->tr[i].n[1]) > 0.25 ? bld_ray_hit(&h->tr[i], o, up) : -1.0;

                if (hd > 0.0 && hd < rise) {
                    rise = hd;
                }
            }
        }
        if (rise < 0.05 || rise > 24.0) {
            continue;
        }
        {
            /* the picture's place as a function of (z, y) on the wall, from its highest triangle */
            const double ax = s->p[0][2], ay = s->p[0][1];
            const double bx = s->p[1][2] - ax, by = s->p[1][1] - ay, cx = s->p[2][2] - ax, cy = s->p[2][1] - ay;
            const double det = bx * cy - cx * by;
            double q4[4][3], t4[4][2];
            int c;

            if (fabs(det) < 1e-9) {
                continue;
            }
            for (j = 0; j < 4u; j++) {
                const double zz = j == 0 || j == 3 ? z0 : z1, yy = j < 2 ? top : top + rise;

                q4[j][0] = xs;
                q4[j][1] = yy;
                q4[j][2] = zz;
                for (c = 0; c < 2; c++) {
                    const double d1 = (double)s->uv[1][c] - s->uv[0][c], d2 = (double)s->uv[2][c] - s->uv[0][c];
                    const double mz = (d1 * cy - d2 * by) / det, my = (d2 * bx - d1 * cx) / det;

                    t4[j][c] = s->uv[0][c] + mz * (zz - ax) + my * (yy - ay);
                }
            }
            /* (looking out: from the east for the east wall) */
            if (sgn > 0.0) {
                rm_tri(h->out, s->id, -1, 1, s->rgb, q4[0], q4[2], q4[1], t4[0], t4[2], t4[1], 0, 0);
                rm_tri(h->out, s->id, -1, 1, s->rgb, q4[0], q4[3], q4[2], t4[0], t4[3], t4[2], 0, 0);
            } else {
                rm_tri(h->out, s->id, -1, 1, s->rgb, q4[0], q4[1], q4[2], t4[0], t4[1], t4[2], 0, 0);
                rm_tri(h->out, s->id, -1, 1, s->rgb, q4[0], q4[2], q4[3], t4[0], t4[2], t4[3], 0, 0);
            }
        }
    }
}

/* `inset`'s return walls: from the wall that stays to the one set in, in plain stone. */
static void put_return_walls(const Building *h)
{
    unsigned q, i, j;
    int k;

    for (q = 0; q < h->nret; q++) {
        const double x = h->ret[q][0], z0 = h->ret[q][1], z1 = h->ret[q][2], top = h->ret[q][3];
        double c[4][3] = { { x, h->ground, z0 }, { x, h->ground, z1 }, { x, top, z1 }, { x, top, z0 } };

        put_stone(h, c);
        /* the set-in block's own side wall in that plane (painted dark, above the wing's roof its side) reached the
         * old back line: its corners there go to the new one, so it does not stand in the step */
        for (i = 0; i < h->n0; i++) {
            const Tr *t = &h->tr[i];
            int hit = fabs(t->n[0]) > 0.9, at_old = 0;
            double p[3][3], uv[3][2];

            for (j = 0; j < 3u && hit; j++) {
                hit = fabs(t->p[j][0] - x) < 0.05;
                at_old |= fabs(t->p[j][2] - z0) < 0.05;
            }
            if (!hit || !at_old) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                for (k = 0; k < 3; k++) {
                    p[j][k] = t->p[j][k];
                }
                if (fabs(p[j][2] - z0) < 0.05) {
                    p[j][2] = z1;
                }
                uv[j][0] = t->uv[j][0];
                uv[j][1] = t->uv[j][1];
            }
            rm_drop(h->out, t->id);
            rm_tri(h->out, t->id, -1, t->bt != NULL ? t->bt->cull : 1, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        }
    }
}

/* `ledge=1`: a roof slope that looks to the back and ends short of the back wall, at the wall's top (a wing's roof
 * behind a parapet): a level ledge from the slope's foot back to the wall, at that height, in the wall's plain stone;
 * seen from behind the roof then meets the wall, and nobody looks down into the house. */
static void roof_ledge(const Building *h)
{
    unsigned i, j, q;
    const double tu = plain_u(h);

    if (rm_optf(h->opt, "ledge", 0) == 0.0) {
        return;
    }
    for (i = 0; i < h->n0; i++) {
        double ylo = 1e30, ex0 = 1e30, ex1 = -1e30, ez = 0.0;
        int nlow = 0;

        if (!(h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98 && h->tr[i].n[2] < -0.3)) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            ylo = h->tr[i].p[j][1] < ylo ? h->tr[i].p[j][1] : ylo;
        }
        for (j = 0; j < 3u; j++) {
            if (h->tr[i].p[j][1] < ylo + 0.3) {
                ex0 = h->tr[i].p[j][0] < ex0 ? h->tr[i].p[j][0] : ex0;
                ex1 = h->tr[i].p[j][0] > ex1 ? h->tr[i].p[j][0] : ex1;
                ez = h->tr[i].p[j][2];
                nlow++;
            }
        }
        if (nlow < 2 || ex1 - ex0 < 0.5) {
            continue;               /* (the slope's foot is a corner, not an edge) */
        }
        for (q = 0; q < h->nq; q++) {
            double qx0l = 1e30, qx1l = -1e30, qtop = -1e30, zq = h->quad[q][0][2], a0, a1;

            if (h->qside[q]) {
                continue;
            }
            for (j = 0; j < 4u; j++) {
                qx0l = h->quad[q][j][0] < qx0l ? h->quad[q][j][0] : qx0l;
                qx1l = h->quad[q][j][0] > qx1l ? h->quad[q][j][0] : qx1l;
                qtop = h->quad[q][j][1] > qtop ? h->quad[q][j][1] : qtop;
            }
            a0 = ex0 > qx0l ? ex0 : qx0l;
            a1 = ex1 < qx1l ? ex1 : qx1l;
            if (a1 - a0 < 0.5 || zq > ez - 0.5 || fabs(qtop - ylo) > 1.5) {
                continue;           /* (not under it, not behind it, or not as tall as its foot) */
            }
            {
                const double tv = (h->yb - ylo) / (h->yb - h->ground) + 0.5 / h->Hm;
                double c0[3] = { a0, ylo, zq }, c1[3] = { a1, ylo, zq }, c2[3] = { a1, ylo, ez }, c3[3] = { a0, ylo, ez };
                double tt[2] = { tu, tv };

                /* (looking up) */
                rm_tri(h->out, h->src, h->out->ntex, 1, h->white, c0, c2, c1, tt, tt, tt, 0, 0);
                rm_tri(h->out, h->src, h->out->ntex, 1, h->white, c0, c3, c2, tt, tt, tt, 0, 0);
            }
        }
    }
}

/* The back wall, in the picture bld_picture made, and what joins it to the house. */
void bld_wall(Building *h)
{
    put_wall(h);
    gable_ledge(h);
    close_corners(h);
    side_walls_to_eaves(h);
    put_return_walls(h);
    roof_ledge(h);
}
