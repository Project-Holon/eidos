/*
 * engine/world/remade/box/chair.c -- `close=2`: a thing built of boxes (a chair) that the
 * map draws from the field's side only, completed.
 */

#include "box.h"

/*
 * `close=2`: a thing built of boxes (a chair: its back, its seat, four legs) that the map draws from the field's side
 * only: each box has its faces toward the field camera and the light, the others are not there.  The boxes are read
 * from the faces: a face along an axis and a face across it that meets its edge give a box (the face, and the other
 * face's depth).  For each box, a pair of its opposite sides (west and east, north and south) of which one is drawn
 * and the other is not: the drawn side's faces, its slanted corners with them, turned over through the box's middle
 * (a chair is alike left and right; a leg front and back).  A side still open that is not inside another box (a
 * seat's front edge) is drawn over in the picture of the box's side next to it.
 */
#define CB_MAX 64

typedef struct { double lo[3], hi[3]; } CBox;

/* The chair being completed. */
typedef struct {
    const RmBatch *b;
    unsigned nb;
    RmOut *out;
    int sym;                            /* the axis the thing is alike across (0, 2), or -1 */
    CBox bx[CB_MAX];                    /* its boxes */
    unsigned nbx;
    double lo[3], hi[3];                /* its own box */
    unsigned *done, ndone;              /* what was turned over already: id, axis pairs */
    Plain plain;
    int log;                            /* RM_DEBUG */
} Chair;

/* How much of box x's side sg of axis ax the model's faces cover (0 to 1). */
static double cb_cover(const RmBatch *b, unsigned nb, const CBox *x, int ax, int sg)
{
    const int h = ax == 0 ? 2 : 0, o = ax == 1 ? 2 : 1;
    const double plane = sg > 0 ? x->hi[ax] : x->lo[ax], side = (x->hi[h] - x->lo[h]) * (x->hi[o] - x->lo[o]);
    double a = 0.0;
    unsigned bi, i;
    int k;

    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double e1[3], e2[3], n[3], ar;
            int in = 1;

            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
            }
            rm_cross(e1, e2, n);
            ar = rm_norm(n) / 2.0;
            if (ar < 1e-6 || n[ax] * sg < 0.98) {
                continue;
            }
            for (k = 0; k < 3 && in; k++) {
                in = fabs(t->p[k][ax] - plane) < 0.2 && t->p[k][h] >= x->lo[h] - 0.2 && t->p[k][h] <= x->hi[h] + 0.2 &&
                     t->p[k][o] >= x->lo[o] - 0.2 && t->p[k][o] <= x->hi[o] + 0.2;
            }
            a += in ? ar : 0.0;
        }
    }
    return side > 1e-6 ? a / side : 1.0;
}

/* Is there a face of the model at p looking along axis ax the way sg (its plane through p, p within its box)? */
static int pieces_has(const RmBatch *b, unsigned nb, const double p[3], int ax, int sg)
{
    unsigned bi, i;
    int k;

    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double e1[3], e2[3], n[3];
            int in = 1;

            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
            }
            rm_cross(e1, e2, n);
            if (rm_norm(n) < 1e-9 || n[ax] * sg < 0.98 || fabs(t->p[0][ax] - p[ax]) > 0.2) {
                continue;
            }
            for (k = 0; k < 3 && in; k++) {
                if (k != ax) {
                    in = p[k] >= fmin(fmin(t->p[0][k], t->p[1][k]), t->p[2][k]) - 0.05 &&
                         p[k] <= fmax(fmax(t->p[0][k], t->p[1][k]), t->p[2][k]) + 0.05;
                }
            }
            if (in) {
                return 1;
            }
        }
    }
    return 0;
}

/* close=2: the model's faces inside box x leaning to side sg of axis ax (on that side, or slanted out from it) turned
 * over through the box's middle along ax; `onside`: an axis face only on the box's side itself.  A face already turned
 * along ax is not turned again (`done`: id, axis pairs). */
static void pieces_turn(Chair *ch, const CBox *x, int ax, int sg, int onside)
{
    const RmBatch *b = ch->b;
    const unsigned nb = ch->nb;
    const Plain *plain = &ch->plain;
    unsigned *done = ch->done;
    const double mid = (x->lo[ax] + x->hi[ax]) / 2.0;
    unsigned bi, i, j, w;
    int k;

    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double e1[3], e2[3], n[3], p[3][3], uv[3][2];
            int in = 1, seen = 0;

            for (k = 0; k < 9 && in; k++) {
                in = t->p[k / 3][k % 3] >= x->lo[k % 3] - 0.2 && t->p[k / 3][k % 3] <= x->hi[k % 3] + 0.2;
            }
            if (!in) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
            }
            rm_cross(e1, e2, n);
            if (rm_norm(n) < 1e-9 || n[ax] * sg < 0.3) {
                continue;
            }
            if (onside && n[ax] * sg < 0.98 * rm_norm(n)) {
                continue;               /* (box by box: straight faces only; a slanted corner is the thing's own) */
            }
            if (onside && n[ax] * sg > 0.98 && fabs(t->p[0][ax] - (sg > 0 ? x->hi[ax] : x->lo[ax])) > 0.2) {
                continue;               /* (an axis face inside the box, not on its side) */
            }
            for (w = 0; w < ch->ndone && !seen; w++) {
                seen = done[2u * w] == t->id && done[2u * w + 1u] == (unsigned)ax;
            }
            if (seen) {
                continue;
            }
            {
                /* (only where the other side is not drawn) */
                double c[3];

                for (k = 0; k < 3; k++) {
                    c[k] = ((double)t->p[0][k] + t->p[1][k] + t->p[2][k]) / 3.0;
                }
                c[ax] = 2.0 * mid - c[ax];
                if (fabs(n[ax]) > 0.98 * rm_norm(n) && pieces_has(b, nb, c, ax, -sg)) {
                    continue;
                }
            }
            done[2u * ch->ndone] = t->id;
            done[2u * ch->ndone + 1u] = (unsigned)ax;
            ch->ndone++;
            {
                /* (a face made at the chair's back: its plain frame) */
                const int back = plain->on && ax == plain->ax && -sg == -plain->front;

                for (j = 0; j < 3u; j++) {
                    const unsigned s0 = j == 0 ? 0u : 3u - j;     /* (corners the other way round: it looks out) */

                    for (k = 0; k < 3; k++) {
                        p[j][k] = t->p[s0][k];
                    }
                    p[j][ax] = 2.0 * mid - t->p[s0][ax];
                    uv[j][0] = back ? plain->uv[0] : t->uv[s0][0];
                    uv[j][1] = back ? plain->uv[1] : t->uv[s0][1];
                }
                rm_tri(ch->out, t->id, -1, 1, back ? plain->rgb : t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
            }
        }
    }
}

/* close=2: is there a face not lying level (upright, or a slanted corner; the model's in b, or one made from `from` on in out) through point q, its plane
 * within 0.15 of q and q within its corners' box? */
static int pieces_wall_at(const RmBatch *b, unsigned nb, const RmOut *out, unsigned from, const double q[3])
{
    unsigned bi, i;
    int k;

    for (bi = 0; bi <= nb; bi++) {
        const unsigned n = bi < nb ? (b[bi].bb ? 0u : b[bi].n) : out->ntri - from;

        for (i = 0; i < n; i++) {
            const float (*pp)[3] = bi < nb ? b[bi].tri[i].p : (const float (*)[3])out->tri[from + i].p;
            double e1[3], e2[3], nn[3], d[3], len;
            int in = 1;

            for (k = 0; k < 3; k++) {
                e1[k] = (double)pp[1][k] - pp[0][k];
                e2[k] = (double)pp[2][k] - pp[0][k];
                d[k] = q[k] - pp[0][k];
            }
            rm_cross(e1, e2, nn);
            len = rm_norm(nn);
            if (len < 1e-9 || fabs(nn[1]) > 0.9 || fabs(rm_dot(d, nn)) > 0.15) {   /* (upright or slanted: not a top) */
                continue;
            }
            for (k = 0; k < 3 && in; k++) {
                in = q[k] >= fmin(fmin(pp[0][k], pp[1][k]), pp[2][k]) - 0.1 && q[k] <= fmax(fmax(pp[0][k], pp[1][k]), pp[2][k]) + 0.1;
            }
            if (in) {
                return 1;
            }
        }
    }
    return 0;
}

/* close=2: the top sheets' open edges closed down to their boxes' bottoms */
static void pieces_skirt(const Chair *ch, unsigned from)
{
    const RmBatch *b = ch->b;
    const CBox *bx = ch->bx;
    const unsigned nb = ch->nb, nbx = ch->nbx;
    const Plain *plain = &ch->plain;
    RmOut *out = ch->out;
    typedef struct { double a[3], c[3], mid[3]; unsigned src; unsigned char rgb[3]; int uses; } Edge;
    Edge *ed;
    unsigned ne = 0, cap = 0, bi, i, j, q;
    int k;

    for (bi = 0; bi < nb; bi++) {
        cap += b[bi].bb ? 0u : b[bi].n * 3u;
    }
    ed = (Edge *)calloc(cap + 1u, sizeof *ed);
    if (ed == NULL) {
        out->fail = 1;
        return;
    }
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double e1[3], e2[3], n[3], cen[3];

            for (k = 0; k < 3; k++) {
                e1[k] = (double)t->p[1][k] - t->p[0][k];
                e2[k] = (double)t->p[2][k] - t->p[0][k];
                cen[k] = ((double)t->p[0][k] + t->p[1][k] + t->p[2][k]) / 3.0;
            }
            rm_cross(e1, e2, n);
            if (rm_norm(n) < 1e-9 || n[1] < 0.98) {
                continue;
            }
            for (j = 0; j < 3u; j++) {
                const float *pa = t->p[j], *pc = t->p[(j + 1u) % 3u];
                unsigned w;
                int found = 0;

                for (w = 0; w < ne && !found; w++) {
                    if ((fabs(ed[w].a[0] - pc[0]) < 0.05 && fabs(ed[w].a[1] - pc[1]) < 0.05 && fabs(ed[w].a[2] - pc[2]) < 0.05 &&
                         fabs(ed[w].c[0] - pa[0]) < 0.05 && fabs(ed[w].c[1] - pa[1]) < 0.05 && fabs(ed[w].c[2] - pa[2]) < 0.05) ||
                        (fabs(ed[w].a[0] - pa[0]) < 0.05 && fabs(ed[w].a[1] - pa[1]) < 0.05 && fabs(ed[w].a[2] - pa[2]) < 0.05 &&
                         fabs(ed[w].c[0] - pc[0]) < 0.05 && fabs(ed[w].c[1] - pc[1]) < 0.05 && fabs(ed[w].c[2] - pc[2]) < 0.05)) {
                        ed[w].uses++;
                        found = 1;
                    }
                }
                if (!found && ne < cap) {
                    for (k = 0; k < 3; k++) {
                        ed[ne].a[k] = pa[k];
                        ed[ne].c[k] = pc[k];
                        ed[ne].mid[k] = cen[k];
                    }
                    ed[ne].src = t->id;
                    memcpy(ed[ne].rgb, t->rgb, 3u);
                    ed[ne].uses = 1;
                    ne++;
                }
            }
        }
    }
    for (i = 0; i < ne; i++) {
        double m[3], qd[3], out_n[3], bottom = 1e30, p4[4][3], uv[2];
        const Edge *e = &ed[i];

        if (e->uses != 1) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            m[k] = (e->a[k] + e->c[k]) / 2.0;
        }
        /* (looking out: across the edge, away from its triangle's middle) */
        out_n[0] = -(e->c[2] - e->a[2]);
        out_n[1] = 0.0;
        out_n[2] = e->c[0] - e->a[0];
        if (rm_norm(out_n) < 1e-6) {
            continue;
        }
        if ((m[0] - e->mid[0]) * out_n[0] + (m[2] - e->mid[2]) * out_n[2] < 0.0) {
            out_n[0] = -out_n[0];
            out_n[2] = -out_n[2];
        }
        qd[0] = m[0] - out_n[0] * 0.05;
        qd[1] = m[1] - 0.6;
        qd[2] = m[2] - out_n[2] * 0.05;
        if (pieces_wall_at(b, nb, out, from, qd)) {
            continue;
        }
        /* (down to the bottom of the box under the top here) */
        for (q = 0; q < nbx; q++) {
            if (fabs(bx[q].hi[1] - m[1]) < 0.3 && m[0] >= bx[q].lo[0] - 3.0 && m[0] <= bx[q].hi[0] + 3.0 &&
                m[2] >= bx[q].lo[2] - 3.0 && m[2] <= bx[q].hi[2] + 3.0) {
                bottom = fmin(bottom, bx[q].lo[1]);
            }
        }
        if (bottom > m[1] - 0.2 || bottom > 1e29) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            p4[0][k] = e->a[k];
            p4[1][k] = e->c[k];
            p4[2][k] = e->c[k];
            p4[3][k] = e->a[k];
        }
        p4[2][1] = bottom;
        p4[3][1] = bottom;
        uv[0] = plain->on ? plain->uv[0] : 0.0;
        uv[1] = plain->on ? plain->uv[1] : 0.0;
        {
            double f1[3], f2[3], fn[3];
            const unsigned char *rgb = plain->on ? plain->rgb : e->rgb;

            for (k = 0; k < 3; k++) {
                f1[k] = p4[1][k] - p4[0][k];
                f2[k] = p4[2][k] - p4[0][k];
            }
            rm_cross(f1, f2, fn);
            if (rm_dot(fn, out_n) >= 0.0) {
                rm_tri(out, e->src, -1, 1, rgb, p4[0], p4[1], p4[2], uv, uv, uv, 0, 0);
                rm_tri(out, e->src, -1, 1, rgb, p4[0], p4[2], p4[3], uv, uv, uv, 0, 0);
            } else {
                rm_tri(out, e->src, -1, 1, rgb, p4[0], p4[2], p4[1], uv, uv, uv, 0, 0);
                rm_tri(out, e->src, -1, 1, rgb, p4[0], p4[3], p4[2], uv, uv, uv, 0, 0);
            }
        }
    }
    free(ed);
}

/* A triangle's normal, its length 1; its box.  Returns twice its area. */
static double face_of(const RmTri *t, double n[3], double lo[3], double hi[3])
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = (double)t->p[1][k] - t->p[0][k];
        e2[k] = (double)t->p[2][k] - t->p[0][k];
        lo[k] = fmin(fmin(t->p[0][k], t->p[1][k]), t->p[2][k]);
        hi[k] = fmax(fmax(t->p[0][k], t->p[1][k]), t->p[2][k]);
    }
    rm_cross(e1, e2, n);
    return rm_norm(n);
}

/* The axis a face looks along, or -1. */
static int axis_of(const RmTri *t, double lo[3], double hi[3])
{
    double n[3];
    int k, a = -1;

    if (face_of(t, n, lo, hi) < 1e-9) {
        return -1;
    }
    for (k = 0; k < 3; k++) {
        a = fabs(n[k]) > 0.98 ? k : a;
    }
    return a;
}

static int same_box(const CBox *a, const CBox *b)
{
    int k, same = 1;

    for (k = 0; k < 3; k++) {
        same &= fabs(a->lo[k] - b->lo[k]) < 0.3 && fabs(a->hi[k] - b->hi[k]) < 0.3;
    }
    return same;
}

/* The box of two faces that meet: one along axis a (lo..hi), and one along axis c (ulo..uhi) whose plane is an edge of the
 * first and whose span along a starts at the first one's plane.  0: they do not meet so. */
static int box_of(int a, const double lo[3], const double hi[3], int c, const double ulo[3], const double uhi[3], CBox *x)
{
    const int other = 3 - a - c;
    double far;

    if ((fabs(ulo[c] - lo[c]) >= 0.2 && fabs(ulo[c] - hi[c]) >= 0.2) || uhi[other] < lo[other] + 0.2 || ulo[other] > hi[other] - 0.2) {
        return 0;
    }
    if (fabs(ulo[a] - lo[a]) < 0.2 && uhi[a] > lo[a] + 0.5) {
        far = uhi[a];
    } else if (fabs(uhi[a] - lo[a]) < 0.2 && ulo[a] < lo[a] - 0.5) {
        far = ulo[a];
    } else {
        return 0;
    }
    x->lo[a] = fmin(lo[a], far);
    x->hi[a] = fmax(lo[a], far);
    x->lo[c] = fmin(lo[c], ulo[c]);
    x->hi[c] = fmax(hi[c], uhi[c]);
    /* (the first is one triangle of its face: the box takes the face's whole span along the third axis from the second,
     * which runs along it) */
    x->lo[other] = fmin(lo[other], ulo[other]);
    x->hi[other] = fmax(hi[other], uhi[other]);
    return 1;
}

/* 1. The boxes: an axis face, and a face across it meeting one of its edges.  A box inside a bigger one is a piece of it:
 * one triangle's pairing. */
static void find_boxes(Chair *ch)
{
    const RmBatch *b = ch->b;
    unsigned bi, i, bj, j, q;
    int k;

    for (bi = 0; bi < ch->nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            double lo[3], hi[3], ulo[3], uhi[3];
            const int a = axis_of(&b[bi].tri[i], lo, hi);

            for (bj = 0; a >= 0 && bj < ch->nb; bj++) {
                for (j = 0; !b[bj].bb && j < b[bj].n; j++) {
                    const int c = axis_of(&b[bj].tri[j], ulo, uhi);
                    CBox x;

                    if (c < 0 || c == a || !box_of(a, lo, hi, c, ulo, uhi, &x)) {
                        continue;
                    }
                    for (q = 0; q < ch->nbx && !same_box(&ch->bx[q], &x); q++) {
                    }
                    if (q == ch->nbx && q < CB_MAX) {
                        ch->bx[ch->nbx++] = x;
                    }
                }
            }
        }
    }
    for (q = 0; q < ch->nbx; q++) {
        for (i = 0; i < ch->nbx; i++) {
            int inside = i != q;

            for (k = 0; k < 3 && inside; k++) {
                inside = ch->bx[q].lo[k] >= ch->bx[i].lo[k] - 0.3 && ch->bx[q].hi[k] <= ch->bx[i].hi[k] + 0.3;
            }
            if (inside && !same_box(&ch->bx[q], &ch->bx[i])) {
                ch->bx[q] = ch->bx[--ch->nbx];
                q--;
                break;
            }
        }
    }
    for (q = 0; ch->log && q < ch->nbx; q++) {
        const CBox *x = &ch->bx[q];

        fprintf(stderr, "box: %.1f..%.1f %.1f..%.1f %.1f..%.1f\n", x->lo[0], x->hi[0], x->lo[1], x->hi[1], x->lo[2], x->hi[2]);
    }
}

/* The chair's front (from its back rest, the highest box, toward the rest) and its plain frame (a pixel of the biggest
 * face on its left or right side). */
static void find_plain(Chair *ch)
{
    const RmBatch *b = ch->b;
    const int oth = 2 - ch->sym;
    double best = 0.0, top = -1e30, rest = 0.0;
    unsigned bi, i, q;

    for (q = 0; q < ch->nbx; q++) {
        if (ch->bx[q].hi[1] > top + 0.3) {
            top = ch->bx[q].hi[1];
            rest = (ch->bx[q].lo[oth] + ch->bx[q].hi[oth]) / 2.0;
        }
    }
    ch->plain.ax = oth;
    ch->plain.front = (ch->lo[oth] + ch->hi[oth]) / 2.0 >= rest ? 1 : -1;
    for (bi = 0; bi < ch->nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            const RmTri *t = &b[bi].tri[i];
            double n[3], lo[3], hi[3];
            const double area = face_of(t, n, lo, hi);

            if (area > best && fabs(n[ch->sym]) > 0.98) {
                best = area;
                ch->plain.on = 1;
                ch->plain.uv[0] = ((double)t->uv[0][0] + t->uv[1][0] + t->uv[2][0]) / 3.0;
                ch->plain.uv[1] = ((double)t->uv[0][1] + t->uv[1][1] + t->uv[2][1]) / 3.0;
                memcpy(ch->plain.rgb, t->rgb, 3u);
            }
        }
    }
}

/* 2a. Across its symmetry: the whole thing is one box, its drawn side turned over through its middle.  Every face leaning
 * to the side drawn the more, wherever it is: a left leg's outer and inner sides make the right leg's. */
static void turn_whole(Chair *ch)
{
    const RmBatch *b = ch->b;
    unsigned bi, i, more = 0, less = 0;
    CBox whole;
    int sg;

    memcpy(whole.lo, ch->lo, sizeof whole.lo);
    memcpy(whole.hi, ch->hi, sizeof whole.hi);
    for (bi = 0; bi < ch->nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++) {
            double n[3], lo[3], hi[3];

            (void)face_of(&b[bi].tri[i], n, lo, hi);
            more += n[ch->sym] > 0.98;
            less += n[ch->sym] < -0.98;
        }
    }
    sg = more >= less ? 1 : -1;
    pieces_turn(ch, &whole, ch->sym, sg, 0);
    pieces_turn(ch, &whole, ch->sym, -sg, 0);
}

/* mg: the boxes, those that touch and span the same stretch of axis ax made one.  How many. */
static unsigned merged_boxes(const Chair *ch, int ax, CBox mg[CB_MAX])
{
    unsigned n = ch->nbx, q, r, changed = 1;
    int k;

    memcpy(mg, ch->bx, n * sizeof *mg);
    while (changed) {
        changed = 0;
        for (q = 0; q < n && !changed; q++) {
            for (r = q + 1; r < n && !changed; r++) {
                int join = fabs(mg[q].lo[ax] - mg[r].lo[ax]) < 0.3 && fabs(mg[q].hi[ax] - mg[r].hi[ax]) < 0.3;

                for (k = 0; k < 3 && join; k++) {
                    join = k == ax || (mg[q].lo[k] <= mg[r].hi[k] + 0.3 && mg[r].lo[k] <= mg[q].hi[k] + 0.3);
                }
                if (join) {
                    for (k = 0; k < 3; k++) {
                        mg[q].lo[k] = fmin(mg[q].lo[k], mg[r].lo[k]);
                        mg[q].hi[k] = fmax(mg[q].hi[k], mg[r].hi[k]);
                    }
                    mg[r] = mg[--n];
                    changed = 1;
                }
            }
        }
    }
    return n;
}

/* 2b. Along axis ax, box by box: a side drawn and its opposite not, the drawn side's faces (and the slanted ones leaning
 * that way) turned over through the box's middle. */
static void turn_boxes(Chair *ch, int ax)
{
    CBox mg[CB_MAX];
    const unsigned n = merged_boxes(ch, ax, mg);
    unsigned q;

    for (q = 0; q < n; q++) {
        const double cp = cb_cover(ch->b, ch->nb, &mg[q], ax, 1), cn = cb_cover(ch->b, ch->nb, &mg[q], ax, -1);
        const int sg = cp > 0.2 && cp > 2.0 * cn ? 1 : cn > 0.2 && cn > 2.0 * cp ? -1 : 0;

        if (ch->log) {
            fprintf(stderr, "box: axis %d: %.1f..%.1f %.1f..%.1f %.1f..%.1f cover %.2f %.2f\n", ax, mg[q].lo[0], mg[q].hi[0],
                    mg[q].lo[1], mg[q].hi[1], mg[q].lo[2], mg[q].hi[2], cp, cn);
        }
        if (sg != 0) {
            pieces_turn(ch, &mg[q], ax, sg, 1);
        }
    }
}

/* Side s of box x closed as box_close does a whole model's, from the faces within the box alone.  0: no memory. */
static int close_one(const Chair *ch, const CBox *x, int s)
{
    const RmBatch *b = ch->b;
    const unsigned most = 4096u;
    RmTri *own = (RmTri *)malloc(most * sizeof *own);
    RmBatch one = b[0];
    unsigned bi, i, n = 0;
    int k;

    if (own == NULL) {
        return 0;
    }
    for (bi = 0; bi < ch->nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n && n < most; i++) {
            const RmTri *t = &b[bi].tri[i];
            int in = 1;

            for (k = 0; k < 9 && in; k++) {
                in = t->p[k / 3][k % 3] >= x->lo[k % 3] - 0.2 && t->p[k / 3][k % 3] <= x->hi[k % 3] + 0.2;
            }
            if (in) {
                own[n++] = *t;
                one.tex = b[bi].tex;
            }
        }
    }
    one.tri = own;
    one.n = n;
    one.bb = 0;
    box_close_side(&one, 1, x->lo, x->hi, s, BOX_COVER, &ch->plain, ch->out);
    free(own);
    return 1;
}

/* 3. Box q's sides still open and not against another box: drawn over in their neighbour's picture (a chair's: its plain
 * frame).  0: no memory. */
static int close_open_sides(const Chair *ch, unsigned q)
{
    static const int sax[4] = { 0, 0, 2, 2 }, ssg[4] = { -1, 1, -1, 1 };
    const int sym = ch->sym;
    CBox x = ch->bx[q];
    unsigned r;
    int s;

    if (sym == 0 || sym == 2) {
        const double mid = (ch->lo[sym] + ch->hi[sym]) / 2.0, l = x.lo[sym], h = x.hi[sym];

        x.lo[sym] = fmin(l, 2.0 * mid - h);
        x.hi[sym] = fmax(h, 2.0 * mid - l);
    }
    for (s = 0; s < 4; s++) {
        const int a = sax[s], h = a == 0 ? 2 : 0;
        double c[3];
        int covered = 0;

        if (a == sym || cb_cover(ch->b, ch->nb, &x, a, ssg[s]) >= 0.1 || cb_cover(ch->b, ch->nb, &x, a, -ssg[s]) >= 0.1) {
            continue;                   /* (drawn, or its opposite drawn: turned over in step 2) */
        }
        c[a] = ssg[s] > 0 ? x.hi[a] + 0.3 : x.lo[a] - 0.3;
        c[h] = (x.lo[h] + x.hi[h]) / 2.0;
        c[1] = (x.lo[1] + x.hi[1]) / 2.0;
        for (r = 0; r < ch->nbx && !covered; r++) {
            const CBox *o = &ch->bx[r];

            covered = r != q && c[0] >= o->lo[0] && c[0] <= o->hi[0] && c[1] >= o->lo[1] && c[1] <= o->hi[1] && c[2] >= o->lo[2]
                      && c[2] <= o->hi[2];
        }
        if (!covered && !close_one(ch, &x, s)) {
            return 0;
        }
    }
    return 1;
}

void box_pieces(const RmBatch *b, unsigned nb, int sym, RmOut *out)
{
    const unsigned made0 = out->ntri;
    unsigned bi, i, total = 0;
    Chair ch;
    int k, ax, ok = 1;

    memset(&ch, 0, sizeof ch);
    ch.b = b;
    ch.nb = nb;
    ch.out = out;
    ch.sym = sym;
    ch.log = getenv("RM_DEBUG") != NULL;
    for (k = 0; k < 3; k++) {
        ch.lo[k] = 1e30;
        ch.hi[k] = -1e30;
    }
    for (bi = 0; bi < nb; bi++) {
        for (i = 0; !b[bi].bb && i < b[bi].n; i++, total++) {
            for (k = 0; k < 9; k++) {
                ch.lo[k % 3] = fmin(ch.lo[k % 3], b[bi].tri[i].p[k / 3][k % 3]);
                ch.hi[k % 3] = fmax(ch.hi[k % 3], b[bi].tri[i].p[k / 3][k % 3]);
            }
        }
    }
    ch.done = (unsigned *)malloc((total + 1u) * 2u * sizeof *ch.done);
    if (ch.done == NULL) {
        out->fail = 1;
        return;
    }
    find_boxes(&ch);
    if (sym == 0 || sym == 2) {
        if (ch.nbx > 0) {
            find_plain(&ch);
        }
        turn_whole(&ch);
    }
    for (ax = 0; ax < 3; ax += 2) {
        if (ax != sym) {
            turn_boxes(&ch, ax);
        }
    }
    for (i = 0; i < ch.nbx && ok; i++) {
        ok = close_open_sides(&ch, i);
    }
    if (ok) {
        pieces_skirt(&ch, made0);
    } else {
        out->fail = 1;
    }
    free(ch.done);
}
