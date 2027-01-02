/*
 * engine/world/remade/bench.c -- the wooden bench of the towns and routes
 * (the picture nagaisu), wherever a map chunk's mesh has one.
 *
 * The map draws the bench with one picture, 16 x 32, that is its outside laid
 * out as a strip from the top of the backrest to the foot of the front: the
 * backrest's top, the backrest's front, the seat, and the board under the
 * seat's front edge with the frame's rail and two legs, the space between the
 * legs see-through.  The back shows the strip from the seat on (wood, rail,
 * legs), and each side has its own two legs in the same rows.
 *
 * Two things are missing for a camera low over the ground:
 *
 *   - The maps have the bench with the faces the field's camera saw.  Lacunosa
 *     Town's has them all.  A bench that looks north (Village Bridge) has no
 *     front under the seat and no front on its backrest; one that looks south
 *     has no back.  Each missing face is made where the strip puts it: the
 *     backrest's front between the backrest top's near edge and the seat's far
 *     edge, the front from the seat's near edge down to the foot, the back from
 *     the backrest top's far edge down to the foot in the rows from the seat on.
 *     It takes the light of the faces that look the other way.
 *
 *   - A leg is the picture's two pixels at the end of a sheet, so at each
 *     corner of the bench two sheets meet and nothing is behind them: from any
 *     side but straight on, the leg is paper.  Each leg is made a post: where
 *     the see-through space of a sheet ends against its leg, a face goes in
 *     from that edge as deep as the leg is wide on the sheet round the corner,
 *     in the leg's own pixel column.  The side sheets map the picture onto a
 *     slanted piece (the back leg leans with the backrest), so the edge is
 *     read from each triangle's own mapping and the back posts lean with it.
 *
 * Nothing closes the space under the seat: no camera of a battle is under it.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "remade.h"

#define BN_MAX 512              /* triangles of the picture in one chunk        */
#define BN_NEAR 0.05            /* corners this close are one place             */

typedef struct {
    double p[3][3], uv[3][2], c[3][3];
    double n[3];                /* the way it looks                             */
    unsigned id;                /* its own name; a made one: the one it stands in for */
    int made;
} BnTri;

/* A sheet's see-through space ending against a leg: the edge from a (upper) to b, on a sheet that looks along n,
 * the leg lying from it toward l. */
typedef struct {
    double a[3], b[3], va, vb, u, ca[3], cb[3], n[3], l[3];
    unsigned src;
} BnEdge;

typedef struct {
    RmOut *o;
    BnTri *t;
    unsigned n;
} Bn;

static void bn_normal(BnTri *t, int cull)
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = t->p[1][k] - t->p[0][k];
        e2[k] = t->p[2][k] - t->p[0][k];
    }
    rm_cross(e1, e2, t->n);
    (void)rm_norm(t->n);
    if (cull == 2) {
        for (k = 0; k < 3; k++) {
            t->n[k] = -t->n[k];
        }
    }
}

static int bn_same(const double a[3], const double b[3])
{
    return fabs(a[0] - b[0]) < BN_NEAR && fabs(a[1] - b[1]) < BN_NEAR && fabs(a[2] - b[2]) < BN_NEAR;
}

/* A quad p0 p1 p2 p3 (round its edge) that looks along `want`, a colour a corner; lit by the game where it lights
 * the bench by its faces' directions.  It is kept in x->t as a sheet when `keep`. */
static void bn_quad(Bn *x, unsigned src, const double p[4][3], const double uv[4][2], const double c[4][3],
                    const double want[3], int keep)
{
    static const int k_fwd[2][3] = { { 0, 1, 2 }, { 0, 2, 3 } }, k_rev[2][3] = { { 0, 2, 1 }, { 0, 3, 2 } };
    double e1[3], e2[3], fn[3];
    const int (*ord)[3];
    int i, k, q;

    for (k = 0; k < 3; k++) {
        e1[k] = p[1][k] - p[0][k];
        e2[k] = p[2][k] - p[0][k];
    }
    rm_cross(e1, e2, fn);
    if (rm_norm(fn) < 1e-9) {
        for (k = 0; k < 3; k++) {       /* (corners 0 and 1 in one place: the other half says which way) */
            e1[k] = p[2][k] - p[0][k];
            e2[k] = p[3][k] - p[0][k];
        }
        rm_cross(e1, e2, fn);
    }
    ord = rm_dot(fn, want) >= 0.0 ? k_fwd : k_rev;
    for (i = 0; i < 2; i++) {
        const int *v = ord[i];
        unsigned char rgb[3];
        double a[3];
        RmNew *nt;

        for (k = 0; k < 3; k++) {
            e1[k] = p[v[1]][k] - p[v[0]][k];
            e2[k] = p[v[2]][k] - p[v[0]][k];
            rgb[k] = (unsigned char)((c[v[0]][k] + c[v[1]][k] + c[v[2]][k]) / 3.0 + 0.5);
        }
        rm_cross(e1, e2, a);
        if (rm_norm(a) < 1e-9) {
            continue;                   /* (no area) */
        }
        rm_tri(x->o, src, -1, 1, rgb, p[v[0]], p[v[1]], p[v[2]], uv[v[0]], uv[v[1]], uv[v[2]], 0, 0);
        if (x->o->fail) {
            return;
        }
        nt = &x->o->tri[x->o->ntri - 1u];
        nt->lit = 1;
        nt->corners = 1;
        for (q = 0; q < 3; q++) {
            for (k = 0; k < 3; k++) {
                nt->crgb[q][k] = (unsigned char)(c[v[q]][k] + 0.5);
            }
        }
        if (keep && x->n < BN_MAX) {
            BnTri *t = &x->t[x->n++];

            memset(t, 0, sizeof *t);
            for (q = 0; q < 3; q++) {
                memcpy(t->p[q], p[v[q]], sizeof t->p[q]);
                memcpy(t->uv[q], uv[v[q]], sizeof t->uv[q]);
                memcpy(t->c[q], c[v[q]], sizeof t->c[q]);
            }
            t->id = src;
            t->made = 1;
            bn_normal(t, 1);
        }
    }
}

/* The four corners of the level faces at height y among triangles `ix`: each place once; their count (4 for a
 * board).  Each with the picture's place there. */
static unsigned bn_board(const Bn *x, const unsigned *ix, unsigned n, double y, double p[4][3], double uv[4][2])
{
    unsigned i, got = 0, j;
    int k;

    for (i = 0; i < n; i++) {
        const BnTri *t = &x->t[ix[i]];

        if (t->n[1] < 0.9 || fabs(t->p[0][1] - y) > BN_NEAR) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            for (j = 0; j < got && !bn_same(p[j], t->p[k]); j++) {
            }
            if (j < got) {
                continue;
            }
            if (got == 4u) {
                return 5;
            }
            memcpy(p[got], t->p[k], sizeof p[got]);
            memcpy(uv[got], t->uv[k], sizeof uv[got]);
            got++;
        }
    }
    return got;
}

/* A board's corners in the order far-left, far-right, near-right, near-left (far and near along f, left and right
 * along r). */
static void bn_order(double p[4][3], double uv[4][2], const double f[3], const double r[3])
{
    double mf = 0.0, mr = 0.0, q[4][3], quv[4][2];
    int i, at;

    for (i = 0; i < 4; i++) {
        mf += rm_dot(p[i], f) / 4.0;
        mr += rm_dot(p[i], r) / 4.0;
    }
    for (i = 0; i < 4; i++) {
        const int nearer = rm_dot(p[i], f) > mf, right = rm_dot(p[i], r) > mr;

        at = nearer ? (right ? 2 : 3) : (right ? 1 : 0);
        memcpy(q[at], p[i], sizeof q[at]);
        memcpy(quv[at], uv[i], sizeof quv[at]);
    }
    memcpy(p, q, sizeof q);
    memcpy(uv, quv, sizeof quv);
}

/* Is there an upright face among `ix` that looks along dir, lies in the plane through `on` and has its middle
 * between heights y0 and y1? */
static int bn_has(const Bn *x, const unsigned *ix, unsigned n, const double dir[3], const double on[3], double y0,
                  double y1)
{
    unsigned i;
    int k;

    for (i = 0; i < n; i++) {
        const BnTri *t = &x->t[ix[i]];
        const double my = (t->p[0][1] + t->p[1][1] + t->p[2][1]) / 3.0;
        int in = rm_dot(t->n, dir) > 0.9 && my > y0 && my < y1;

        for (k = 0; k < 3 && in; k++) {
            double d[3];

            d[0] = t->p[k][0] - on[0]; d[1] = 0.0; d[2] = t->p[k][2] - on[2];
            in = fabs(rm_dot(d, dir)) < 2.0 * BN_NEAR;
        }
        if (in) {
            return 1;
        }
    }
    return 0;
}

/* The light of the upright faces among `ix` that look along dir, at height y: between their lowest corners' and
 * their highest corners'.  0: there is no such face. */
static int bn_light(const Bn *x, const unsigned *ix, unsigned n, const double dir[3], double y, double out[3])
{
    double lo = 1e30, hi = -1e30, clo[3] = { 0, 0, 0 }, chi[3] = { 0, 0, 0 }, f;
    unsigned i, nlo = 0, nhi = 0;
    int k, q, pass;

    for (pass = 0; pass < 2; pass++) {
        for (i = 0; i < n; i++) {
            const BnTri *t = &x->t[ix[i]];

            if (t->made || rm_dot(t->n, dir) < 0.9) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                if (pass == 0) {
                    lo = fmin(lo, t->p[k][1]);
                    hi = fmax(hi, t->p[k][1]);
                } else {
                    if (fabs(t->p[k][1] - lo) < BN_NEAR) {
                        for (q = 0; q < 3; q++) clo[q] += t->c[k][q];
                        nlo++;
                    }
                    if (fabs(t->p[k][1] - hi) < BN_NEAR) {
                        for (q = 0; q < 3; q++) chi[q] += t->c[k][q];
                        nhi++;
                    }
                }
            }
        }
    }
    if (nlo == 0u || nhi == 0u) {
        return 0;
    }
    f = hi - lo > 1e-6 ? (y - lo) / (hi - lo) : 0.0;
    f = f < 0.0 ? 0.0 : f > 1.0 ? 1.0 : f;
    for (q = 0; q < 3; q++) {
        out[q] = clo[q] / nlo + f * (chi[q] / nhi - clo[q] / nlo);
    }
    return 1;
}

/* An upright face of the bench that the map left out: between the edge a-b above and the edge c-d below (a over d,
 * b over c), the picture's rows va (above) to vb, looking along dir; its light the faces' that look the other
 * way. */
static void bn_face(Bn *x, const unsigned *ix, unsigned n, unsigned src, const double a[3], const double b[3],
                    double ua, double ub, double ytop, double ybot, double va, double vb, const double dir[3])
{
    double p[4][3], uv[4][2], c[4][3], back[3], top[3] = { 255, 255, 255 }, bot[3] = { 255, 255, 255 };
    int k;

    for (k = 0; k < 3; k++) {
        back[k] = -dir[k];
    }
    if (!bn_light(x, ix, n, back, ytop, top) || !bn_light(x, ix, n, back, ybot, bot)) {
        return;                         /* (a bench with neither side of a pair: not this one) */
    }
    memcpy(p[0], a, sizeof p[0]);
    memcpy(p[1], b, sizeof p[1]);
    memcpy(p[2], b, sizeof p[2]);
    memcpy(p[3], a, sizeof p[3]);
    p[0][1] = p[1][1] = ytop;
    p[2][1] = p[3][1] = ybot;
    uv[0][0] = ua; uv[0][1] = va;
    uv[1][0] = ub; uv[1][1] = va;
    uv[2][0] = ub; uv[2][1] = vb;
    uv[3][0] = ua; uv[3][1] = vb;
    memcpy(c[0], top, sizeof top);
    memcpy(c[1], top, sizeof top);
    memcpy(c[2], bot, sizeof bot);
    memcpy(c[3], bot, sizeof bot);
    bn_quad(x, src, p, uv, c, dir, 1);
}

typedef struct { double p[3], uv[2], c[3]; } BnPt;

/* Polygon `in` cut to the side of the picture line (axis 0: u, 1: v) at `at` where `keep_more` says: its count. */
static int bn_clip(const BnPt *in, int n, int axis, double at, int keep_more, BnPt *out)
{
    int i, k, m = 0;

    for (i = 0; i < n; i++) {
        const BnPt *a = &in[i], *b = &in[(i + 1) % n];
        const double da = keep_more ? a->uv[axis] - at : at - a->uv[axis];
        const double db = keep_more ? b->uv[axis] - at : at - b->uv[axis];

        if (da >= 0.0) {
            out[m++] = *a;
        }
        if ((da > 0.0 && db < 0.0) || (da < 0.0 && db > 0.0)) {
            const double f = da / (da - db);
            BnPt *q = &out[m++];

            for (k = 0; k < 3; k++) {
                q->p[k] = a->p[k] + f * (b->p[k] - a->p[k]);
                q->c[k] = a->c[k] + f * (b->c[k] - a->c[k]);
            }
            q->uv[0] = a->uv[0] + f * (b->uv[0] - a->uv[0]);
            q->uv[1] = a->uv[1] + f * (b->uv[1] - a->uv[1]);
            q->uv[axis] = at;
        }
    }
    return m;
}

/* The edges where the see-through space (picture columns h[0] to h[1], rows h[2] to h[3], a part of the picture)
 * ends against a leg on upright sheet t: added to e; the count after. */
static unsigned bn_edges(const BnTri *t, const double h[4], double half, BnEdge *e, unsigned ne, unsigned max)
{
    const double du1 = t->uv[1][0] - t->uv[0][0], dv1 = t->uv[1][1] - t->uv[0][1];
    const double du2 = t->uv[2][0] - t->uv[0][0], dv2 = t->uv[2][1] - t->uv[0][1];
    const double det = du1 * dv2 - du2 * dv1;
    const double ku = floor((t->uv[0][0] + t->uv[1][0] + t->uv[2][0]) / 3.0);
    const double kv = floor((t->uv[0][1] + t->uv[1][1] + t->uv[2][1]) / 3.0);
    BnPt a[12], b[12];
    double along[3];
    int n = 3, i, k, side;

    if (fabs(det) < 1e-12 || fabs(t->n[1]) > 0.1) {
        return ne;                      /* (one pixel over the whole face: no picture on it; or not upright) */
    }
    for (k = 0; k < 3; k++) {
        /* the way the picture's columns run on the sheet (toward a higher column) */
        along[k] = ((t->p[1][k] - t->p[0][k]) * dv2 - (t->p[2][k] - t->p[0][k]) * dv1) / det;
    }
    along[1] = 0.0;
    if (rm_norm(along) < 1e-9) {
        return ne;
    }
    for (i = 0; i < 3; i++) {
        memcpy(a[i].p, t->p[i], sizeof a[i].p);
        memcpy(a[i].uv, t->uv[i], sizeof a[i].uv);
        memcpy(a[i].c, t->c[i], sizeof a[i].c);
    }
    n = bn_clip(a, n, 0, ku + h[0], 1, b);
    n = bn_clip(b, n, 0, ku + h[1], 0, a);
    n = bn_clip(a, n, 1, kv + h[2], 1, b);
    n = bn_clip(b, n, 1, kv + h[3], 0, a);
    for (i = 0; n >= 3 && i < n && ne < max; i++) {
        const BnPt *p = &a[i], *q = &a[(i + 1) % n];

        for (side = 0; side < 2; side++) {
            const double at = ku + h[side];
            BnEdge *x;

            if (fabs(p->uv[0] - at) > 1e-7 || fabs(q->uv[0] - at) > 1e-7 || fabs(p->p[1] - q->p[1]) < 1e-6) {
                continue;
            }
            x = &e[ne++];
            if (p->p[1] < q->p[1]) {
                const BnPt *s = p;

                p = q;
                q = s;
            }
            memcpy(x->a, p->p, sizeof x->a);
            memcpy(x->b, q->p, sizeof x->b);
            memcpy(x->ca, p->c, sizeof x->ca);
            memcpy(x->cb, q->c, sizeof x->cb);
            x->va = p->uv[1];
            x->vb = q->uv[1];
            x->u = side == 0 ? at - half : at + half;       /* (the leg's own column, half a pixel in) */
            memcpy(x->n, t->n, sizeof x->n);
            for (k = 0; k < 3; k++) {
                x->l[k] = side == 0 ? -along[k] : along[k];
            }
            x->src = t->id;
            break;
        }
    }
    return ne;
}

static int bn_depth_cmp(const void *pa, const void *pb)
{
    const double *a = (const double *)pa, *b = (const double *)pb;

    return a[0] < b[0] ? 1 : a[0] > b[0] ? -1 : 0;         /* (from the top down) */
}

/* How deep the leg is at height y: d holds (height, depth) pairs from the top down. */
static double bn_depth(const double (*d)[2], int n, double y)
{
    int i;

    if (y >= d[0][0]) {
        return d[0][1];
    }
    for (i = 0; i + 1 < n; i++) {
        if (y >= d[i + 1][0]) {
            const double span = d[i][0] - d[i + 1][0];

            return span > 1e-9 ? d[i + 1][1] + (y - d[i + 1][0]) / span * (d[i][1] - d[i + 1][1]) : d[i][1];
        }
    }
    return d[n - 1][1];
}

/* The legs made posts: from each edge a face goes in, as deep as the leg is wide on the sheet round the corner. */
static void bn_posts(Bn *x, const BnEdge *e, unsigned ne)
{
    unsigned i, j;
    int k;

    for (i = 0; i < ne; i++) {
        const BnEdge *s = &e[i];
        double d[32][2], ys[34], want[3];
        int nd = 0, ny = 0, a;

        /* the same corner's leg on the sheet round it: that sheet looks the way this leg lies, and its leg lies the
         * way this sheet looks */
        for (j = 0; j < ne && nd + 2 <= 32; j++) {
            const BnEdge *g = &e[j];
            double v[3];

            if (j == i || fabs(rm_dot(s->n, g->n)) > 0.2 || rm_dot(g->n, s->l) < 0.8 || rm_dot(g->l, s->n) < 0.8) {
                continue;
            }
            for (k = 0; k < 3; k++) v[k] = s->a[k] - g->a[k];
            d[nd][0] = g->a[1];
            d[nd++][1] = rm_dot(v, s->n);
            for (k = 0; k < 3; k++) v[k] = s->a[k] - g->b[k];
            d[nd][0] = g->b[1];
            d[nd++][1] = rm_dot(v, s->n);
        }
        if (nd == 0) {
            continue;                   /* (no sheet round this corner: the leg stays as the map has it) */
        }
        qsort(d, (size_t)nd, sizeof d[0], bn_depth_cmp);
        ys[ny++] = s->a[1];
        for (a = 0; a < nd; a++) {
            if (d[a][0] < ys[ny - 1] - 1e-6 && d[a][0] > s->b[1] + 1e-6) {
                ys[ny++] = d[a][0];
            }
        }
        ys[ny++] = s->b[1];
        for (k = 0; k < 3; k++) {
            want[k] = -s->l[k];         /* (it looks from the leg into the open space) */
        }
        for (a = 0; a + 1 < ny; a++) {
            double p[4][3], uv[4][2], c[4][3];
            int q;

            for (q = 0; q < 2; q++) {
                const double y = ys[a + q], span = s->a[1] - s->b[1];
                const double f = span > 1e-9 ? (s->a[1] - y) / span : 0.0, deep = bn_depth((const double (*)[2])d, nd, y);
                const int near_at = q == 0 ? 0 : 1, far_at = q == 0 ? 3 : 2;

                for (k = 0; k < 3; k++) {
                    p[near_at][k] = s->a[k] + f * (s->b[k] - s->a[k]);
                    p[far_at][k] = p[near_at][k] - s->n[k] * deep;
                    c[near_at][k] = c[far_at][k] = s->ca[k] + f * (s->cb[k] - s->ca[k]);
                }
                uv[near_at][0] = uv[far_at][0] = s->u;
                uv[near_at][1] = uv[far_at][1] = s->va + f * (s->vb - s->va);
            }
            bn_quad(x, s->src, p, uv, c, want, 0);
        }
    }
}

/* One bench: triangles ix[0..n) of x->t. */
static void bn_one(Bn *x, const unsigned *ix, unsigned n, const double h[4], double half, int holed)
{
    double top[4][3], tuv[4][2], seat[4][3], suv[4][2], f[3], r[3], back[3], foot = 1e30, ytop = -1e30, yseat = -1e30;
    double vend;
    BnEdge e[64];
    unsigned i, ne = 0, first = x->n, src = 0;
    int k;

    for (i = 0; i < n; i++) {
        const BnTri *t = &x->t[ix[i]];

        for (k = 0; k < 3; k++) {
            foot = fmin(foot, t->p[k][1]);
        }
        if (t->n[1] > 0.9) {
            ytop = fmax(ytop, t->p[0][1]);
        }
    }
    for (i = 0; i < n; i++) {
        const BnTri *t = &x->t[ix[i]];

        if (t->n[1] > 0.9 && t->p[0][1] < ytop - BN_NEAR) {
            if (yseat > -1e29 && fabs(t->p[0][1] - yseat) > BN_NEAR) {
                return;                 /* (level faces at three heights: not this bench) */
            }
            yseat = t->p[0][1];
            src = t->id;
        }
    }
    if (yseat < -1e29 || bn_board(x, ix, n, ytop, top, tuv) != 4u || bn_board(x, ix, n, yseat, seat, suv) != 4u) {
        return;                         /* (no backrest top over a seat, each a board of four corners) */
    }
    /* near: from the backrest toward the seat's front */
    for (k = 0; k < 3; k++) {
        f[k] = (seat[0][k] + seat[1][k] + seat[2][k] + seat[3][k] - top[0][k] - top[1][k] - top[2][k] - top[3][k]) / 4.0;
    }
    f[1] = 0.0;
    if (rm_norm(f) < 1e-6) {
        return;
    }
    r[0] = -f[2]; r[1] = 0.0; r[2] = f[0];
    for (k = 0; k < 3; k++) {
        back[k] = -f[k];
    }
    bn_order(top, tuv, f, r);
    bn_order(seat, suv, f, r);
    /* (the strip's rows: the backrest's top from its far edge, the seat from its far edge; the picture ends one
     * repeat on from where the backrest's top began) */
    vend = floor(tuv[0][1] + 1e-6) + 1.0;
    if (!(tuv[3][1] > tuv[0][1] && suv[0][1] >= tuv[3][1] && suv[3][1] > suv[0][1] && vend > suv[3][1])) {
        return;                         /* (the picture does not run down the bench as a strip) */
    }
    /* the faces the map left out */
    if (!bn_has(x, ix, n, f, top[3], yseat, ytop)) {
        /* the backrest's front: from the backrest top's near edge down to the seat's far edge */
        bn_face(x, ix, n, src, top[3], top[2], tuv[3][0], tuv[2][0], ytop, yseat, tuv[3][1], suv[0][1], f);
    }
    if (!bn_has(x, ix, n, f, seat[3], foot, yseat)) {
        /* the front under the seat: from the seat's near edge down to the foot */
        bn_face(x, ix, n, src, seat[3], seat[2], suv[3][0], suv[2][0], yseat, foot, suv[3][1], vend, f);
    }
    if (!bn_has(x, ix, n, back, top[0], foot, ytop)) {
        /* the back: from the backrest top's far edge down to the foot, the rows from the seat on */
        bn_face(x, ix, n, src, top[0], top[1], tuv[0][0], tuv[1][0], ytop, foot, suv[0][1], vend, back);
    }
    if (x->o->fail || !holed) {
        return;
    }
    /* the legs: the map's sheets and the made ones */
    for (i = 0; i < n; i++) {
        ne = bn_edges(&x->t[ix[i]], h, half, e, ne, 64);
    }
    for (i = first; i < x->n; i++) {
        ne = bn_edges(&x->t[i], h, half, e, ne, 64);
    }
    bn_posts(x, e, ne);
}

void rm_bench(const RmBatch *b, unsigned nb, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    BnTri *t = (BnTri *)malloc(BN_MAX * sizeof *t);
    unsigned *grp = (unsigned *)malloc(2u * BN_MAX * sizeof *grp), *ix = grp != NULL ? grp + BN_MAX : NULL;
    double h[4] = { 0, 0, 0, 0 }, half = 0.0;
    const RmTex *pic = NULL;
    unsigned i, j, n = 0, base;
    int holed = 0, k, q;
    Bn x;

    (void)opt;
    if (t == NULL || grp == NULL) {
        out->fail = 1;
        goto done;
    }
    /* the picture's triangles: the first draw's picture, and every draw of it */
    for (i = 0; i < nb; i++) {
        if (b[i].bb || b[i].tex < 0 || (unsigned)b[i].tex >= ntex || tex[b[i].tex].rgba == NULL) {
            continue;
        }
        if (pic == NULL) {
            pic = &tex[b[i].tex];
        }
        if (&tex[b[i].tex] != pic) {
            continue;
        }
        for (j = 0; j < b[i].n && n < BN_MAX; j++) {
            const RmTri *s = &b[i].tri[j];
            BnTri *d = &t[n++];

            memset(d, 0, sizeof *d);
            for (k = 0; k < 3; k++) {
                for (q = 0; q < 3; q++) {
                    d->p[k][q] = s->p[k][q];
                    d->c[k][q] = s->crgb[k][q];
                }
                d->uv[k][0] = s->uv[k][0];
                d->uv[k][1] = s->uv[k][1];
            }
            d->id = s->id;
            bn_normal(d, b[i].cull);
        }
    }
    if (pic == NULL || n == 0u) {
        goto done;
    }
    /* the see-through space of the picture: one box of pixels, nothing else in it */
    {
        int x0 = pic->w, y0 = pic->h, x1 = -1, y1 = -1, px, py;

        for (py = 0; py < pic->h; py++) {
            for (px = 0; px < pic->w; px++) {
                if (pic->rgba[((size_t)py * (size_t)pic->w + (size_t)px) * 4u + 3u] == 0u) {
                    x0 = px < x0 ? px : x0;
                    x1 = px > x1 ? px : x1;
                    y0 = py < y0 ? py : y0;
                    y1 = py > y1 ? py : y1;
                }
            }
        }
        holed = x1 >= x0;
        for (py = y0; holed && py <= y1; py++) {
            for (px = x0; px <= x1; px++) {
                if (pic->rgba[((size_t)py * (size_t)pic->w + (size_t)px) * 4u + 3u] != 0u) {
                    holed = 0;
                    break;
                }
            }
        }
        if (holed) {
            h[0] = (double)x0 / pic->w;
            h[1] = (double)(x1 + 1) / pic->w;
            h[2] = (double)y0 / pic->h;
            h[3] = (double)(y1 + 1) / pic->h;
            half = 0.5 / pic->w;
        }
    }
    /* the benches: triangles that share a corner */
    for (i = 0; i < n; i++) {
        grp[i] = i;
    }
    for (i = 0; i < n; i++) {
        for (j = i + 1; j < n; j++) {
            int joined = 0;

            if (grp[i] == grp[j]) {
                continue;
            }
            for (k = 0; k < 3 && !joined; k++) {
                for (q = 0; q < 3 && !joined; q++) {
                    joined = bn_same(t[i].p[k], t[j].p[q]);
                }
            }
            if (joined) {
                const unsigned from = grp[j], to = grp[i];
                unsigned m;

                for (m = 0; m < n; m++) {
                    if (grp[m] == from) {
                        grp[m] = to;
                    }
                }
            }
        }
    }
    x.o = out;
    x.t = t;
    x.n = n;
    base = n;
    for (i = 0; i < base && !out->fail; i++) {
        unsigned m = 0;

        if (grp[i] != i) {
            continue;
        }
        for (j = 0; j < base; j++) {
            if (grp[j] == i) {
                ix[m++] = j;
            }
        }
        bn_one(&x, ix, m, h, half, holed);
    }
done:
    free(t);
    free(grp);
}
