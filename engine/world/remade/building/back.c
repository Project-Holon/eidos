/*
 * engine/world/remade/building/back.c -- where a building's back wall stands: the edges the model
 * ends at behind, and the upright piece of wall under each.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "building.h"

/* Every edge of the triangles, once, with how many triangles have it: an edge of one is an end of the model. */
void bld_open_edges(Building *h)
{
    unsigned i, j;
    int k;

    for (i = 0; i < h->n; i++) {
        for (j = 0; j < 3; j++) {
            int qa[3], qb[3], sw = 0;
            unsigned e;

            for (k = 0; k < 3; k++) {
                qa[k] = (int)lround(h->tr[i].p[j][k] * 4.0);
                qb[k] = (int)lround(h->tr[i].p[(j + 1u) % 3u][k] * 4.0);
            }
            for (k = 0; k < 3 && !sw; k++) {
                if (qa[k] != qb[k]) {
                    sw = qa[k] > qb[k] ? 1 : -1;
                }
            }
            if (sw == 0) {
                continue;
            }
            if (sw > 0) {
                int t3[3];

                memcpy(t3, qa, sizeof t3); memcpy(qa, qb, sizeof qa); memcpy(qb, t3, sizeof qb);
            }
            for (e = 0; e < h->ne; e++) {
                if (memcmp(h->ed[e].a, qa, sizeof qa) == 0 && memcmp(h->ed[e].b, qb, sizeof qb) == 0) {
                    break;
                }
            }
            if (e == h->ne) {
                memcpy(h->ed[h->ne].a, qa, sizeof qa);
                memcpy(h->ed[h->ne].b, qb, sizeof qb);
                h->ed[h->ne].owner = (int)i;
                h->ed[h->ne].third = (int)((j + 2u) % 3u);
                h->ne++;
            }
            h->ed[e].count++;
        }
    }
}

typedef struct OpenEdge {
    double a[3], b[3], mid[3], len;
    double ox, oz;              /* the way out of the model, level, a unit       */
} OpenEdge;

/* Edge `e` as an end of the model high over the ground, and the way it looks.  0: it is none (two triangles have
 * it; short, steeper than `steep`, near the ground; the top of a wall, which has the wall under it). */
static int open_edge(const Building *h, unsigned e, double steep, OpenEdge *o)
{
    const Tr *t = &h->tr[h->ed[e].owner];
    const double *c = t->p[h->ed[e].third];
    double ex, ez;
    int k;

    if (h->ed[e].count != 1) {
        return 0;
    }
    for (k = 0; k < 3; k++) {
        o->a[k] = h->ed[e].a[k] / 4.0;
        o->b[k] = h->ed[e].b[k] / 4.0;
        o->mid[k] = (o->a[k] + o->b[k]) / 2.0;
    }
    ex = o->b[0] - o->a[0];
    ez = o->b[2] - o->a[2];
    o->len = sqrt(ex * ex + ez * ez);
    if (o->len < 0.5 || fabs(o->b[1] - o->a[1]) > steep * o->len || o->mid[1] - h->ground < 4.0) {
        return 0;
    }
    o->ox = -ez / o->len;
    o->oz = ex / o->len;
    if (fabs(t->n[1]) < 0.3) {
        /* (an upright triangle: only its lower edge, an eave's board, and the wall under it looks the way it looks) */
        if (c[1] < o->mid[1] + 0.25) {
            return 0;
        }
        if (o->ox * t->n[0] + o->oz * t->n[2] < 0.0) {
            o->ox = -o->ox;
            o->oz = -o->oz;
        }
    } else if (o->ox * (c[0] - o->a[0]) + o->oz * (c[2] - o->a[2]) > 0.0) {
        o->ox = -o->ox;
        o->oz = -o->oz;
    }
    return 1;
}

/* The nearest wall that looks along (ox, oz), met from 3 units outside the middle of the height under the edge:
 * its distance, or -1. */
static double wall_under(const Building *h, const OpenEdge *o)
{
    const double from[3] = { o->mid[0] + o->ox * 3.0, (h->ground + o->mid[1]) / 2.0, o->mid[2] + o->oz * 3.0 };
    const double d[3] = { -o->ox, 0.0, -o->oz };
    double best = -1.0;
    unsigned i;

    for (i = 0; i < h->n0; i++) {
        const double hd = h->tr[i].n[0] * o->ox + h->tr[i].n[2] * o->oz > 0.3 ? bld_ray_hit(&h->tr[i], from, d) : -1.0;

        if (hd > 0.0 && (best < 0.0 || hd < best)) {
            best = hd;
        }
    }
    return best;
}

static int by_size(const void *a, const void *b)
{
    const double x = *(const double *)a, y = *(const double *)b;

    return x < y ? -1 : x > y;
}

/* How far the front wall is set in from the front eave: the middle one of its edges' distances.  The back wall is
 * set in as far (`over=D`: D; 0: flush with the roof's back edge, a gable closed at the roof's end, so nobody looks
 * up under the roof from behind). */
void bld_front_setback(Building *h)
{
    double *d = (double *)malloc((size_t)h->ne * sizeof *d + 8u), mid = 0.0;
    unsigned nd = 0, e;

    for (e = 0; d != NULL && e < h->ne; e++) {
        OpenEdge o;

        if (open_edge(h, e, 1.2, &o) && o.oz >= 0.7) {
            const double hd = wall_under(h, &o);

            if (hd >= 2.5 && hd <= 11.0) {
                d[nd++] = hd - 3.0;
            }
        }
    }
    if (nd > 0) {
        qsort(d, nd, sizeof *d, by_size);
        mid = d[nd / 2u] < 0.0 ? 0.0 : d[nd / 2u];
    }
    free(d);
    h->setback = rm_optf(h->opt, "over", mid);
}

/* Where the side walls stand: the big upright triangles that look east and west. */
void bld_side_walls(Building *h)
{
    unsigned i, j;
    int k;

    h->wx0 = h->wzn = 1e30;
    h->wx1 = h->wzs = -1e30;
    for (i = 0; i < h->n0; i++) {
        double e1[3], e2[3], c3[3];

        if (fabs(h->tr[i].n[0]) < 0.7 || fabs(h->tr[i].n[1]) > 0.3) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = h->tr[i].p[1][k] - h->tr[i].p[0][k];
            e2[k] = h->tr[i].p[2][k] - h->tr[i].p[0][k];
        }
        rm_cross(e1, e2, c3);
        if (sqrt(rm_dot(c3, c3)) < 0.02 * (h->hi[1] - h->ground) * (h->hi[2] - h->lo[2])) {
            continue;                   /* (a small one: a chimney's side, a post's) */
        }
        /* (`groundwalls=1`: a side wall stands on the ground: a board under the eaves further out is the roof's) */
        if (rm_optf(h->opt, "groundwalls", 0) != 0.0
            && !(h->tr[i].p[0][1] < h->ground + 3.0 || h->tr[i].p[1][1] < h->ground + 3.0 || h->tr[i].p[2][1] < h->ground + 3.0)) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            h->wzs = h->tr[i].p[j][2] > h->wzs ? h->tr[i].p[j][2] : h->wzs;
        }
        for (j = 0; j < 3u; j++) {
            h->wx0 = h->tr[i].p[j][0] < h->wx0 ? h->tr[i].p[j][0] : h->wx0;
            h->wx1 = h->tr[i].p[j][0] > h->wx1 ? h->tr[i].p[j][0] : h->wx1;
            h->wzn = h->tr[i].p[j][2] < h->wzn ? h->tr[i].p[j][2] : h->wzn;
        }
    }
}

/* `pipes=W:YTOP:U:V`: a drainpipe at each corner of the walls, W square, from the ground up to YTOP, in the pixel U, V
 * of the walls' own texture (the grey the model paints as a flat stripe on each wall at the corner): a pipe has sides,
 * shaded by the way they look. */
void bld_drainpipes(const Building *h)
{
    unsigned i;
    int k;

    char pb2[64];
    double pw, ptop, pu, pv;

    if (h->wx1 > h->wx0 && h->wzs > h->wzn && rm_opt(h->opt, "pipes", pb2, sizeof pb2) != NULL
        && sscanf(pb2, "%lf:%lf:%lf:%lf", &pw, &ptop, &pu, &pv) == 4) {
        unsigned src = 0;
        unsigned char rgb[3] = { 255, 255, 255 };
        int c4, f;

        /* (the material: a side wall's, the texture the stripe is in) */
        for (i = 0; i < h->n0; i++) {
            if (fabs(h->tr[i].n[0]) > 0.9 && (h->tr[i].p[0][1] < h->ground + 3.0 || h->tr[i].p[1][1] < h->ground + 3.0)) {
                src = h->tr[i].id;
                memcpy(rgb, h->tr[i].rgb, 3u);
                break;
            }
        }
        for (c4 = 0; c4 < 4; c4++) {
            const double cx2 = c4 & 1 ? h->wx1 : h->wx0, cz2 = c4 & 2 ? h->wzs : h->wzn, half = pw / 2.0;
            const double uvp[2] = { pu, pv };

            for (f = 0; f < 4; f++) {
                /* the four sides: east, west, south, north */
                static const double sh4[4] = { 0.86, 0.86, 1.0, 0.72 };
                double q[4][3], e1[3], e2[3], cr[3], nn[3] = { 0, 0, 0 };
                unsigned char col[3];

                if (f < 2) {
                    const double x2 = cx2 + (f == 0 ? half : -half);

                    nn[0] = f == 0 ? 1 : -1;
                    q[0][0] = q[1][0] = q[2][0] = q[3][0] = x2;
                    q[0][2] = q[3][2] = cz2 - half; q[1][2] = q[2][2] = cz2 + half;
                } else {
                    const double z2 = cz2 + (f == 2 ? half : -half);

                    nn[2] = f == 2 ? 1 : -1;
                    q[0][2] = q[1][2] = q[2][2] = q[3][2] = z2;
                    q[0][0] = q[3][0] = cx2 - half; q[1][0] = q[2][0] = cx2 + half;
                }
                q[0][1] = q[1][1] = h->ground;
                q[2][1] = q[3][1] = ptop;
                for (k = 0; k < 3; k++) {
                    e1[k] = q[1][k] - q[0][k];
                    e2[k] = q[2][k] - q[0][k];
                    col[k] = (unsigned char)(rgb[k] * sh4[f]);
                }
                rm_cross(e1, e2, cr);
                if (rm_dot(cr, nn) >= 0.0) {
                    rm_tri(h->out, src, -1, 1, col, q[0], q[1], q[2], uvp, uvp, uvp, 0, 0);
                    rm_tri(h->out, src, -1, 1, col, q[0], q[2], q[3], uvp, uvp, uvp, 0, 0);
                } else {
                    rm_tri(h->out, src, -1, 1, col, q[0], q[2], q[1], uvp, uvp, uvp, 0, 0);
                    rm_tri(h->out, src, -1, 1, col, q[0], q[3], q[2], uvp, uvp, uvp, 0, 0);
                }
            }
        }
    }
}

/* Is a roof under the air beside the edge?  (An edge over the roof, a chimney's foot, is no place for a wall.) */
static int over_a_roof(const Building *h, const OpenEdge *o)
{
    const double from[3] = { o->mid[0] + o->ox * 2.0, o->mid[1] + 0.5, o->mid[2] + o->oz * 2.0 }, down[3] = { 0.0, -1.0, 0.0 };
    unsigned i;

    for (i = 0; i < h->n; i++) {
        const double hd = h->tr[i].n[1] > 0.25 ? bld_ray_hit(&h->tr[i], from, down) : -1.0;

        if (hd > 0.0 && hd < 0.6 * (o->mid[1] + 0.5 - h->ground)) {     /* (not the base slab on the ground) */
            return 1;
        }
    }
    return 0;
}

/* Does something stand close outside the edge, or across from it half way down?  (An edge inside the model, a
 * courtyard's rim, the far wall of a basin, is no place for a wall.) */
static int looks_into_the_model(const Building *h, const OpenEdge *o)
{
    const double out[3] = { o->ox, 0.0, o->oz };
    double from[3] = { o->mid[0], o->mid[1] - 0.5, o->mid[2] };
    double far = 12.0;
    unsigned i;
    int at;

    for (at = 0; at < 2; at++, far = 120.0, from[1] = (h->ground + o->mid[1]) / 2.0) {
        for (i = 0; i < h->n0; i++) {
            const double hd = bld_ray_hit(&h->tr[i], from, out);

            if (hd > 0.5 && hd < far) {
                return 1;
            }
        }
    }
    return 0;
}

/* Is there a roof over the ground `out` units outside the edge? */
static int roofed(const Building *h, const OpenEdge *o, double out)
{
    const double from[3] = { o->mid[0] + o->ox * out, (h->ground + o->mid[1]) / 2.0, o->mid[2] + o->oz * out };
    const double up[3] = { 0.0, 1.0, 0.0 };
    unsigned i;

    for (i = 0; i < h->n; i++) {
        if (fabs(h->tr[i].n[1]) > 0.1 && bld_ray_hit(&h->tr[i], from, up) > 0.0) {
            return 1;
        }
    }
    return 0;
}

/* Is the edge an awning's or an arch's, over a door?  Its north side has the house behind it; its east and west
 * side stand before the house's front.  A wall under it was a black slab beside the door. */
static int at_the_door(const Building *h, const OpenEdge *o, int side)
{
    if (side) {
        /* (the way north from before it: the house's front is behind its middle, not at its south end) */
        const double south = o->a[2] > o->b[2] ? o->a[2] : o->b[2], north[3] = { 0.0, 0.0, -1.0 };
        const double from[3] = { o->mid[0] - o->ox, (h->ground + o->mid[1]) / 2.0, south + 3.0 };
        double best = -1.0;
        unsigned i;

        for (i = 0; i < h->n0; i++) {
            const double hd = h->tr[i].n[2] > 0.3 ? bld_ray_hit(&h->tr[i], from, north) : -1.0;

            if (hd > 0.0 && (best < 0.0 || hd < best)) {
                best = hd;
            }
        }
        return best > south + 3.0 - o->mid[2];
    }
    return roofed(h, o, h->setback + 5.0) && roofed(h, o, h->setback + 9.0);
}

/* Does a wall of the model that stands on the ground end at (x, z)? */
static int wall_ends_at(const Building *h, double x, double z)
{
    unsigned i, j;

    for (i = 0; i < h->n0; i++) {
        for (j = 0; fabs(h->tr[i].n[1]) < 0.3 && j < 3u; j++) {
            const double *v = h->tr[i].p[j];

            if (fabs(v[0] - x) < 0.5 && fabs(v[2] - z) < 0.5 && v[1] < h->ground + 3.0) {
                return 1;
            }
        }
    }
    return 0;
}

/* The wall under an edge: set in from it, up to the roof over it, down to the ground.  A back wall is set in
 * straight south, so two pieces of it share their corners exactly and no crack opens between them; a side wall
 * along its own way in. */
static void wall_from_edge(const Building *h, const OpenEdge *o, int side, double q[4][3])
{
    const double up[3] = { 0.0, 1.0, 0.0 };
    /* (from the end of one wall to the end of another: the open corner between them, closed where it is) */
    const double in = wall_ends_at(h, o->a[0], o->a[2]) && wall_ends_at(h, o->b[0], o->b[2]) ? 0.0 : h->setback;
    unsigned i, j;

    for (j = 0; j < 2u; j++) {
        const double *v = j == 0 ? o->a : o->b;
        double top[3] = { side ? v[0] - o->ox * in : v[0], v[1], side ? v[2] - o->oz * in : v[2] + in };

        if (in > 0.0) {
            const double from[3] = { top[0], top[1] - 0.2, top[2] };
            double best = -1.0;

            for (i = 0; i < h->n; i++) {
                const double hd = h->tr[i].n[1] > 0.1 || h->tr[i].n[1] < -0.1 ? bld_ray_hit(&h->tr[i], from, up) : -1.0;

                if (hd > 0.0 && hd < 12.0 && (best < 0.0 || hd < best)) {
                    best = hd;
                }
            }
            if (best > 0.0) {
                top[1] = from[1] + best;
            }
        }
        memcpy(q[j == 0 ? 0 : 1], top, sizeof top);
        top[1] = h->ground;
        memcpy(q[j == 0 ? 3 : 2], top, sizeof top);
    }
}

/* A back wall ends where the side walls stand (a roof's edge runs on past them).  0: nothing of it is left. */
static int cut_at_side_walls(const Building *h, double q[4][3])
{
    unsigned j;
    int k;

    for (j = 0; j < 2u; j++) {
        const double xv = q[j][0], xo = q[1u - j][0], cl = xv < h->wx0 ? h->wx0 : xv > h->wx1 ? h->wx1 : xv;
        double f;

        if (cl == xv) {
            continue;
        }
        if ((xo <= h->wx0 && xv <= h->wx0) || (xo >= h->wx1 && xv >= h->wx1) || fabs(xo - xv) < 1e-9) {
            return 0;
        }
        f = (cl - xo) / (xv - xo);
        for (k = 0; k < 3; k++) {
            q[j][k] = q[1u - j][k] + (q[j][k] - q[1u - j][k]) * f;
            if (k != 1) {
                q[3u - j][k] = q[2u + j][k] + (q[3u - j][k] - q[2u + j][k]) * f;
            }
        }
    }
    /* (`groundwalls=1`: and a back wall that ends short of a side wall, under a roof that ends short of it too,
     * goes on to it: the corner is closed, no wall floats beside the building) */
    if (rm_optf(h->opt, "groundwalls", 0) != 0.0) {
        for (j = 0; j < 2u; j++) {
            const double xe = q[j][0], to = xe > (h->wx0 + h->wx1) / 2.0 ? h->wx1 : h->wx0;

            if (fabs(to - xe) > 0.05 && fabs(to - xe) < 6.0) {
                q[j][0] = to;
                q[3u - j][0] = to;
            }
        }
        if (fabs(q[0][0] - q[1][0]) < 0.05) {
            return 0;                   /* (a piece that was the corner's alone) */
        }
    }
    return 1;
}

/* Is the house before the back wall at x: does the way straight south from it meet a wall, low and half way up?  (A
 * bay window alone has air under it.) */
static int house_before(const Building *h, const double q[4][3], double x)
{
    const double south[3] = { 0.0, 0.0, 1.0 }, top = q[0][1] < q[1][1] ? q[0][1] : q[1][1];
    const double f = (x - q[0][0]) / (q[1][0] - q[0][0]), z = q[0][2] + (q[1][2] - q[0][2]) * f;
    unsigned i;
    int at;

    for (at = 1; at < 4; at++) {
        const double from[3] = { x, h->ground + (top - h->ground) * at / 6.0, z };

        for (i = 0; i < h->n0 && !(bld_ray_hit(&h->tr[i], from, south) > 0.05); i++) {
        }
        if (i == h->n0) {
            return 0;
        }
    }
    return 1;
}

/* The back wall ends where the house ends, not where its roof's edge does: past the corner its inner side was a
 * black strip seen from the front.  0: the whole piece was past the corner. */
static int cut_at_the_house(const Building *h, double q[4][3])
{
    enum { STEPS = 48 };                /* a quarter unit each */
    const double w = fabs(q[1][0] - q[0][0]);
    unsigned j;
    int k, i;

    if (w < 0.5) {
        return 1;
    }
    for (j = 0; j < 2u; j++) {
        const double sx = q[1u - j][0] > q[j][0] ? 0.25 : -0.25, x0 = q[j][0] + sx * 0.4;
        double f;

        for (i = 0; i < STEPS && i * 0.25 < w && !house_before(h, (const double (*)[3])q, x0 + sx * i); i++) {
        }
        if (i == 0 || i == STEPS) {
            continue;                   /* (it is there; or nothing is: an open hall) */
        }
        if (i * 0.25 >= w) {
            return 0;
        }
        f = i * 0.25 / w;
        for (k = 0; k < 3; k++) {
            q[j][k] += (q[1u - j][k] - q[j][k]) * f;
            if (k != 1) {
                q[3u - j][k] += (q[2u + j][k] - q[3u - j][k]) * f;
            }
        }
    }
    return 1;
}

static void swap3(double a[3], double b[3])
{
    double t[3];

    memcpy(t, a, sizeof t);
    memcpy(a, b, sizeof t);
    memcpy(b, t, sizeof t);
}

/* A piece of wall under every edge at the model's north side (and, without `sides=0`, at its east and west) that
 * has none. */
void bld_back_pieces(Building *h)
{
    /* (`flush=1` or `rim=1`: a steep roof's edge too: a gable's steep side is no less a gable) */
    const double steep = rm_optf(h->opt, "flush", 0) != 0.0 || rm_optf(h->opt, "rim", 0) != 0.0 ? 4.0 : 1.2;
    const int no_sides = rm_optf(h->opt, "sides", 1) == 0.0;
    double tw0 = 1e30, tw1 = -1e30;
    char buf[48];
    unsigned e;

    /* (`twin`'s band, a ledge round the building: its edges are its own, no roof's edge with a wall under it) */
    if (rm_opt(h->opt, "twin", buf, sizeof buf) != NULL) {
        sscanf(buf, "%lf:%lf", &tw0, &tw1);
    }
    for (e = 0; e < h->ne; e++) {
        double (*q)[3] = h->quad[h->nq], e1[3], e2[3], n[3], hd;
        OpenEdge o;
        int side, k;

        if (!open_edge(h, e, steep, &o) || (o.mid[1] > tw0 - 0.1 && o.mid[1] < tw1 + 0.1)
            || o.oz > 0.35) {           /* (the front has its wall) */
            continue;
        }
        side = o.oz > -0.35;            /* looks east or west: a side wall */
        if ((side && no_sides) || over_a_roof(h, &o) || looks_into_the_model(h, &o) || at_the_door(h, &o, side)) {
            continue;
        }
        hd = wall_under(h, &o);
        if (hd > 0.0 && hd < h->setback + 11.0) {
            continue;                   /* (a wall stands there already) */
        }
        wall_from_edge(h, &o, side, q);
        if (!side && h->wx1 > h->wx0 && !cut_at_side_walls(h, q)) {
            continue;
        }
        if (!side && !cut_at_the_house(h, q)) {
            continue;
        }
        /* (kept facing outward: its corners counter-clockwise seen from outside) */
        for (k = 0; k < 3; k++) {
            e1[k] = q[1][k] - q[0][k];
            e2[k] = q[2][k] - q[0][k];
        }
        rm_cross(e1, e2, n);
        if (n[0] * o.ox + n[2] * o.oz < 0.0) {
            swap3(q[0], q[1]);
            swap3(q[3], q[2]);
        }
        h->qside[h->nq] = (unsigned char)side;
        h->nq++;
    }
}

/* Is triangle `t` a side wall of the body: it looks east or west and reaches the ground (a chimney's side does not)? */
static int body_side(const Building *h, const Tr *t)
{
    return fabs(t->n[0]) > 0.5 && fabs(t->n[1]) < 0.45
           && (t->p[0][1] < h->ground + 1.0 || t->p[1][1] < h->ground + 1.0 || t->p[2][1] < h->ground + 1.0);
}

/* `fit=1`: the back is one wall from the west side wall's north edge to the east side wall's (a kiln, whose sides
 * lean: a wall under the roof's edge met neither side). */
void bld_fit_to_sides(Building *h)
{
    unsigned i, j;
    double c[2][2][3], ytop = -1e30, cxm = (h->lo[0] + h->hi[0]) / 2.0;      /* [west, east][foot, top] */
    int have[2][2] = { { 0, 0 }, { 0, 0 } }, sd, lv;

    if (h->nq == 0 || rm_optf(h->opt, "fit", 0) == 0.0) {
        return;
    }
    for (i = 0; i < h->n0; i++) {
        if (body_side(h, &h->tr[i])) {
            for (j = 0; j < 3u; j++) {
                ytop = h->tr[i].p[j][1] > ytop ? h->tr[i].p[j][1] : ytop;
            }
        }
    }
    for (i = 0; i < h->n0; i++) {
        if (!body_side(h, &h->tr[i])) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            const double *v = h->tr[i].p[j];

            sd = v[0] > cxm;
            lv = v[1] > ytop - 1.0 ? 1 : v[1] < h->ground + 1.0 ? 0 : -1;
            if (lv >= 0 && (!have[sd][lv] || v[2] < c[sd][lv][2])) {
                memcpy(c[sd][lv], v, sizeof c[sd][lv]);
                have[sd][lv] = 1;
            }
        }
    }
    if (have[0][0] && have[0][1] && have[1][0] && have[1][1]) {
        /* (corners counter-clockwise seen from the north: outside) */
        memcpy(h->quad[0][0], c[0][1], sizeof h->quad[0][0]);
        memcpy(h->quad[0][1], c[1][1], sizeof h->quad[0][1]);
        memcpy(h->quad[0][2], c[1][0], sizeof h->quad[0][2]);
        memcpy(h->quad[0][3], c[0][0], sizeof h->quad[0][3]);
        h->qside[0] = 0;
        h->nq = 1;
        h->fitted = 1;
    }
}

/* Where a piece of the back wall set in by `in` ends at a wall that stays: a return wall between the two, as tall
 * as the one that stays is there (`x0`, `x1`: the stretch that is set in). */
static void return_walls(Building *h, unsigned q, double x0, double x1, double in)
{
    unsigned e, r, c;

    for (e = 0; e < 2u; e++) {
        const double xe = h->quad[q][e][0];
        double top = -1e30;

        for (r = 0; r < h->nq; r++) {
            const double mid = (h->quad[r][0][0] + h->quad[r][1][0] + h->quad[r][2][0] + h->quad[r][3][0]) / 4.0;

            if (r == q || h->qside[r] || (mid > x0 && mid < x1)) {
                continue;
            }
            for (c = 0; c < 2u; c++) {
                if (fabs(h->quad[r][c][0] - xe) < 0.3 && h->quad[r][c][1] > top) {
                    top = h->quad[r][c][1];
                }
            }
        }
        if (top > h->ground + 1.0 && h->nret < 16u) {
            h->ret[h->nret][0] = xe;
            h->ret[h->nret][1] = h->quad[q][0][2];
            h->ret[h->nret][2] = h->quad[q][0][2] + in;
            h->ret[h->nret][3] = top;
            h->nret++;
        }
    }
}

/* `inset=X0:X1:D+..`: the back wall pieces between X0 and X1 (by their middles) stand D further in, as the front's
 * wall there stands in from its roof's end (a gable set back in the roof's frame).  `back`: the back wall's z. */
static void inset_pieces(Building *h, double back)
{
    char buf[128], *s;
    unsigned q, j;

    if (rm_opt(h->opt, "inset", buf, sizeof buf) == NULL) {
        return;
    }
    for (s = buf; s != NULL && *s != '\0'; s = bld_next(s)) {
        double x0, x1, in;

        if (sscanf(s, "%lf:%lf:%lf", &x0, &x1, &in) != 3) {
            continue;
        }
        for (q = 0; q < h->nq; q++) {
            const double mid = (h->quad[q][0][0] + h->quad[q][1][0] + h->quad[q][2][0] + h->quad[q][3][0]) / 4.0;

            /* (a piece of the back only: within a unit of the back wall's line) */
            if (!h->qside[q] && mid > x0 && mid < x1 && fabs(h->quad[q][0][2] - back) < 1.0) {
                return_walls(h, q, x0, x1, in);
                for (j = 0; j < 4u; j++) {
                    h->quad[q][j][2] += in;
                }
            }
        }
    }
}

/* Back wall pieces that stand within 8 units of the northmost are one plane: no slit between them. */
void bld_back_plane(Building *h)
{
    unsigned i, j, q;
    double zn = 1e30, zroof = 1e30;

    for (q = 0; q < h->nq; q++) {
        for (j = 0; !h->qside[q] && j < 4u; j++) {
            zn = h->quad[q][j][2] < zn ? h->quad[q][j][2] : zn;
        }
    }
    if (h->wzn < 1e29 && fabs(zn - h->wzn) < 8.0) {
        zn = h->wzn;                   /* where the side walls end */
    }
    /* (the roof's back edge: the northmost corner of a slope; a sheet on the ground can reach further) */
    for (i = 0; i < h->n0; i++) {
        if (h->tr[i].n[1] > 0.25 && h->tr[i].n[1] < 0.98) {
            for (j = 0; j < 3u; j++) {
                zroof = h->tr[i].p[j][2] < zroof ? h->tr[i].p[j][2] : zroof;
            }
        }
    }
    /* `flush=1`: the back wall stands at the roof's back edge (its northmost corner), not where the side
     * walls end: seen from behind, nothing under the roof shows (its underside, the top of the storey under
     * it).  The side walls are carried on to it (below, the corner strips). */
    if (rm_optf(h->opt, "flush", 0) != 0.0 && zroof < 1e29) {
        zn = zroof;
    }
    for (q = 0; !h->fitted && q < h->nq; q++) {
        for (j = 0; !h->qside[q] && j < 4u; j++) {
            if (fabs(h->quad[q][j][2] - zn) < 8.0) {
                h->quad[q][j][2] = zn;
            }
        }
    }
    inset_pieces(h, zn);
}
