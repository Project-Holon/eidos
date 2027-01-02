/*
 * engine/world/remade/box/flat.c -- flat pictures given a thickness: things that lie on the
 * floor, and a slab.
 */

#include "box.h"

/* A card lying on the floor (a remote control): each pair of its triangles a picture seen from above.  The box is
 * the picture's opaque outline, `high` units tall, its foot `floor` under the card; its top the picture, each side
 * the outline's own edge pixels along that edge. */
void box_flat(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double high = rm_optf(opt, "high", 1.5), drop = rm_optf(opt, "floor", 0.0);
    int tw = 16, th = 32;
    unsigned q;

    if (bt->tex >= 0 && (unsigned)bt->tex < ntex) {
        tw = tex[bt->tex].w;
        th = tex[bt->tex].h;
    }
    for (q = 0; q + 1 < bt->n; q += 2) {
        const RmTri *t0 = &bt->tri[q], *t1 = &bt->tri[q + 1];
        double m[3][3], ua = 1e30, ub = -1e30, va = 1e30, vb = -1e30, y, c[3], uv[4][2], p[4][3], pc[4][2];
        double cen[3] = { 0, 0, 0 };
        int k, j;
        Bx x;

        if (rm_plane(t0, m) != 0) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            const RmTri *tt[2] = { t0, t1 };

            for (j = 0; j < 2; j++) {
                ua = tt[j]->uv[k][0] < ua ? tt[j]->uv[k][0] : ua;
                ub = tt[j]->uv[k][0] > ub ? tt[j]->uv[k][0] : ub;
                va = tt[j]->uv[k][1] < va ? tt[j]->uv[k][1] : va;
                vb = tt[j]->uv[k][1] > vb ? tt[j]->uv[k][1] : vb;
            }
        }
        /* the opaque outline inside the card's picture */
        if (bt->tex >= 0 && (unsigned)bt->tex < ntex && tex[bt->tex].rgba != NULL) {
            const unsigned char *px = tex[bt->tex].rgba;
            int c0 = (int)floor(ua * tw + 1e-6), c1 = (int)ceil(ub * tw - 1e-6) - 1, r0 = (int)floor(va * th + 1e-6), r1 = (int)ceil(vb * th - 1e-6) - 1;
            int oc0 = 1 << 20, oc1 = -1, or0 = 1 << 20, or1 = -1, cc, rr;

            for (rr = r0; rr <= r1; rr++) {
                for (cc = c0; cc <= c1; cc++) {
                    int x_ = ((cc % tw) + tw) % tw, y_ = ((rr % th) + th) % th;

                    if (px[(y_ * tw + x_) * 4 + 3] >= 128) {
                        oc0 = cc < oc0 ? cc : oc0;
                        oc1 = cc > oc1 ? cc : oc1;
                        or0 = rr < or0 ? rr : or0;
                        or1 = rr > or1 ? rr : or1;
                    }
                }
            }
            if (oc1 < oc0) {
                continue;
            }
            ua = (double)oc0 / tw;
            ub = (double)(oc1 + 1) / tw;
            va = (double)or0 / th;
            vb = (double)(or1 + 1) / th;
        }
        y = t0->p[0][1] - drop;
        pc[0][0] = ua; pc[0][1] = va;
        pc[1][0] = ub; pc[1][1] = va;
        pc[2][0] = ub; pc[2][1] = vb;
        pc[3][0] = ua; pc[3][1] = vb;
        for (j = 0; j < 4; j++) {
            rm_at(m, pc[j][0], pc[j][1], c);
            p[j][0] = c[0];
            p[j][1] = y + high;
            p[j][2] = c[2];
            uv[j][0] = pc[j][0];
            uv[j][1] = pc[j][1];
            for (k = 0; k < 3; k++) {
                cen[k] += p[j][k] / 4.0;
            }
        }
        x.o = out;
        x.src = t0->id;
        x.rgb[0] = bt->rgb[0]; x.rgb[1] = bt->rgb[1]; x.rgb[2] = bt->rgb[2];
        {
            const double nu[3] = { 0, 1, 0 };

            bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, nu, 1.0);
        }
        /* the sides: edge j from corner j to j+1, in the outline's pixels half a pixel in from that edge */
        for (j = 0; j < 4; j++) {
            const int j2 = (j + 1) % 4;
            double sq[4][3], suv[4][2], n[3], inu, inv_;

            /* (the inward step in the picture: toward the middle of the outline) */
            inu = ((ua + ub) * 0.5 - (pc[j][0] + pc[j2][0]) * 0.5);
            inv_ = ((va + vb) * 0.5 - (pc[j][1] + pc[j2][1]) * 0.5);
            inu = fabs(inu) > 1e-9 ? (inu > 0 ? 0.5 / tw : -0.5 / tw) : 0.0;
            inv_ = fabs(inv_) > 1e-9 ? (inv_ > 0 ? 0.5 / th : -0.5 / th) : 0.0;
            for (k = 0; k < 3; k++) {
                sq[0][k] = p[j][k];
                sq[1][k] = p[j2][k];
                sq[2][k] = p[j2][k];
                sq[3][k] = p[j][k];
            }
            sq[2][1] = y;
            sq[3][1] = y;
            suv[0][0] = pc[j][0] + inu;  suv[0][1] = pc[j][1] + inv_;
            suv[1][0] = pc[j2][0] + inu; suv[1][1] = pc[j2][1] + inv_;
            suv[2][0] = suv[1][0];       suv[2][1] = suv[1][1];
            suv[3][0] = suv[0][0];       suv[3][1] = suv[0][1];
            for (k = 0; k < 3; k++) {
                n[k] = (p[j][k] + p[j2][k]) * 0.5 - cen[k];
            }
            n[1] = 0.0;
            bx_quad(&x, (const double (*)[3])sq, (const double (*)[2])suv, n, 0.85);
        }
        rm_drop(out, t0->id);
        rm_drop(out, t1->id);
    }
}

/* `lie=H`: a card leaning back over a bed or a seat (a pillow: the field's camera sees its top as a slanted picture)
 * made the low body it shows.  The body lies on the card's foot height over the card's footprint, H units tall, its
 * top edge bevelled in by `bevel` (one bevel, no rounding); the top is the card's picture laid flat (the card's foot
 * edge at the body's front, its top edge at the back: seen from the field's camera it reads as the card did); the
 * front band, the sides and the back carry the picture's own edge pixels (a row, a column in from each edge). */
void box_lie(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double high = rm_optf(opt, "lie", 4.0), bev = rm_optf(opt, "bevel", 1.0);
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, m[3][3], a00, a01, a11, det;
    double fz, bz, y0, ytop, x0, x1, inv_;
    int th = 16, k, j;
    unsigned q;
    Bx x;

    if (bt->n == 0 || rm_plane(&bt->tri[0], m) != 0) {
        return;
    }
    if (bt->tex >= 0 && (unsigned)bt->tex < ntex) {
        th = tex[bt->tex].h;
    }
    for (q = 0; q < bt->n; q++) {
        for (k = 0; k < 3; k++) {
            for (j = 0; j < 3; j++) {
                lo[j] = bt->tri[q].p[k][j] < lo[j] ? bt->tri[q].p[k][j] : lo[j];
                hi[j] = bt->tri[q].p[k][j] > hi[j] ? bt->tri[q].p[k][j] : hi[j];
            }
        }
    }
    /* the foot edge: the card's low corners; which z end is it */
    {
        double zl = 0.0;
        int nl = 0;

        for (q = 0; q < bt->n; q++) {
            for (k = 0; k < 3; k++) {
                if (bt->tri[q].p[k][1] <= lo[1] + 0.05) {
                    zl += bt->tri[q].p[k][2];
                    nl++;
                }
            }
        }
        zl = nl ? zl / nl : hi[2];
        fz = fabs(zl - hi[2]) < fabs(zl - lo[2]) ? hi[2] : lo[2];
        bz = fz == hi[2] ? lo[2] : hi[2];
    }
    a00 = rm_dot(m[0], m[0]);
    a01 = rm_dot(m[0], m[1]);
    a11 = rm_dot(m[1], m[1]);
    det = a00 * a11 - a01 * a01;
    if (fabs(det) < 1e-12) {
        return;
    }
    x0 = lo[0];
    x1 = hi[0];
    y0 = lo[1];
    ytop = y0 + high;

    inv_ = 1.0 / th;
    x.o = out;
    x.src = bt->tri[0].id;
    x.rgb[0] = bt->rgb[0]; x.rgb[1] = bt->rgb[1]; x.rgb[2] = bt->rgb[2];
    {
        /* the picture's uv at a point of the card over (x, z): the card's point at that x on the line from its foot
         * edge (z = fz, y lo) to its top edge (z = bz, y hi), the share of the way t from the foot */
#define CARD_UV(xx, t, uv) do { \
            double p_[3], d_[3]; \
            p_[0] = (xx); p_[1] = lo[1] + (t) * (hi[1] - lo[1]); p_[2] = fz + (t) * (bz - fz); \
            for (k = 0; k < 3; k++) d_[k] = p_[k] - m[2][k]; \
            (uv)[0] = (rm_dot(d_, m[0]) * a11 - rm_dot(d_, m[1]) * a01) / det; \
            (uv)[1] = (rm_dot(d_, m[1]) * a00 - rm_dot(d_, m[0]) * a01) / det; \
        } while (0)
        const double s = bz < fz ? -1.0 : 1.0;          /* toward the back along z */
        const double nf[3] = { 0, 0, -s }, nbk[3] = { 0, 0, s }, nl[3] = { -1, 0, 0 }, nr[3] = { 1, 0, 0 }, nu[3] = { 0, 1, 0 };
        const double yb = ytop - bev * 0.8;             /* the bevel's foot */
        const double ix0 = x0 + bev, ix1 = x1 - bev, ifz = fz + s * bev, ibz = bz - s * bev;
        double p[4][3], uv[4][2], u0[2], u1[2], w0[2], w1[2];

        /* top: the picture over the inner square */
        CARD_UV(ix0, bev / fabs(bz - fz), u0);
        CARD_UV(ix1, bev / fabs(bz - fz), u1);
        CARD_UV(ix1, 1.0 - bev / fabs(bz - fz), w1);
        CARD_UV(ix0, 1.0 - bev / fabs(bz - fz), w0);
        p[0][0] = ix0; p[0][1] = ytop; p[0][2] = ifz; uv[0][0] = u0[0]; uv[0][1] = u0[1];
        p[1][0] = ix1; p[1][1] = ytop; p[1][2] = ifz; uv[1][0] = u1[0]; uv[1][1] = u1[1];
        p[2][0] = ix1; p[2][1] = ytop; p[2][2] = ibz; uv[2][0] = w1[0]; uv[2][1] = w1[1];
        p[3][0] = ix0; p[3][1] = ytop; p[3][2] = ibz; uv[3][0] = w0[0]; uv[3][1] = w0[1];
        bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, nu, 1.0);
        /* bevel, front: from the outline at yb to the top's front edge, the picture's rows near the foot */
        CARD_UV(x0, 0.0, u0);
        CARD_UV(x1, 0.0, u1);
        p[0][0] = x0; p[0][1] = yb; p[0][2] = fz; uv[0][0] = u0[0]; uv[0][1] = u0[1];
        p[1][0] = x1; p[1][1] = yb; p[1][2] = fz; uv[1][0] = u1[0]; uv[1][1] = u1[1];
        CARD_UV(ix1, bev / fabs(bz - fz), w1);
        CARD_UV(ix0, bev / fabs(bz - fz), w0);
        p[2][0] = ix1; p[2][1] = ytop; p[2][2] = ifz; uv[2][0] = w1[0]; uv[2][1] = w1[1];
        p[3][0] = ix0; p[3][1] = ytop; p[3][2] = ifz; uv[3][0] = w0[0]; uv[3][1] = w0[1];
        {
            const double n[3] = { 0, 0.7, -s * 0.7 };

            bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, n, 1.0);
        }
        /* bevel, back */
        CARD_UV(x0, 1.0, u0);
        CARD_UV(x1, 1.0, u1);
        p[0][0] = x0; p[0][1] = yb; p[0][2] = bz; uv[0][0] = u0[0]; uv[0][1] = u0[1];
        p[1][0] = x1; p[1][1] = yb; p[1][2] = bz; uv[1][0] = u1[0]; uv[1][1] = u1[1];
        CARD_UV(ix1, 1.0 - bev / fabs(bz - fz), w1);
        CARD_UV(ix0, 1.0 - bev / fabs(bz - fz), w0);
        p[2][0] = ix1; p[2][1] = ytop; p[2][2] = ibz; uv[2][0] = w1[0]; uv[2][1] = w1[1];
        p[3][0] = ix0; p[3][1] = ytop; p[3][2] = ibz; uv[3][0] = w0[0]; uv[3][1] = w0[1];
        {
            const double n[3] = { 0, 0.7, s * 0.7 };

            bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, n, 0.9);
        }
        /* bevels, sides */
        for (j = 0; j < 2; j++) {
            const double xs = j == 0 ? x0 : x1, ixs = j == 0 ? ix0 : ix1;
            const double n[3] = { j == 0 ? -0.7 : 0.7, 0.7, 0 };

            CARD_UV(xs, 0.0, u0);
            CARD_UV(xs, 1.0, u1);
            CARD_UV(ixs, 1.0 - bev / fabs(bz - fz), w1);
            CARD_UV(ixs, bev / fabs(bz - fz), w0);
            p[0][0] = xs;  p[0][1] = yb;   p[0][2] = fz;  uv[0][0] = u0[0]; uv[0][1] = u0[1];
            p[1][0] = xs;  p[1][1] = yb;   p[1][2] = bz;  uv[1][0] = u1[0]; uv[1][1] = u1[1];
            p[2][0] = ixs; p[2][1] = ytop; p[2][2] = ibz; uv[2][0] = w1[0]; uv[2][1] = w1[1];
            p[3][0] = ixs; p[3][1] = ytop; p[3][2] = ifz; uv[3][0] = w0[0]; uv[3][1] = w0[1];
            bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, n, 0.95);
        }
        /* the straight sides, foot to yb: each the picture's edge pixels along that edge, a pixel in */
        {
            const double ys[2] = { y0, yb };
            const double ex[4][2] = { { x0, x1 }, { x1, x1 }, { x1, x0 }, { x0, x0 } };
            const double ez[4][2] = { { fz, fz }, { fz, bz }, { bz, bz }, { bz, fz } };
            const double et[4][2] = { { 0.0, 0.0 }, { 0.0, 1.0 }, { 1.0, 1.0 }, { 1.0, 0.0 } };
            const double *nn[4] = { nf, nr, nbk, nl };
            int e;

            for (e = 0; e < 4; e++) {
                double ua[2], ub[2];
                const double ti = e == 0 ? inv_ * 1.5 / fabs(hi[1] - lo[1] + 1e-9) : e == 2 ? -inv_ * 1.5 : 0.0;

                CARD_UV(ex[e][0] + (e == 1 ? -0.3 : e == 3 ? 0.3 : 0.0), et[e][0] + ti, ua);
                CARD_UV(ex[e][1] + (e == 1 ? -0.3 : e == 3 ? 0.3 : 0.0), et[e][1] + ti, ub);
                p[0][0] = ex[e][0]; p[0][1] = ys[0]; p[0][2] = ez[e][0]; uv[0][0] = ua[0]; uv[0][1] = ua[1];
                p[1][0] = ex[e][1]; p[1][1] = ys[0]; p[1][2] = ez[e][1]; uv[1][0] = ub[0]; uv[1][1] = ub[1];
                p[2][0] = ex[e][1]; p[2][1] = ys[1]; p[2][2] = ez[e][1]; uv[2][0] = ub[0]; uv[2][1] = ub[1];
                p[3][0] = ex[e][0]; p[3][1] = ys[1]; p[3][2] = ez[e][0]; uv[3][0] = ua[0]; uv[3][1] = ua[1];
                bx_quad(&x, (const double (*)[3])p, (const double (*)[2])uv, nn[e], e == 0 ? 0.9 : 0.8);
            }
        }
#undef CARD_UV
    }
    for (q = 0; q < bt->n; q++) {
        rm_drop(out, bt->tri[q].id);
    }
}

/* `slab=T`: a card leaning back over a bed (a pillow against the headboard) kept as it leans and given its thickness:
 * the card is the front, a back face T units behind it along its own normal (the pillow's back, its picture again),
 * and the four edges closed in the picture's own edge pixels.  The card stays as the map has it.
 * `outline=1` with it: a cut-out picture (a crest, a plaque): the rim follows the picture's own outline instead, a
 * strip from front to back along each edge of an opaque pixel that has a see-through pixel (or the picture's end)
 * beside it, in that pixel's colour. */
void box_slab(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out)
{
    const double thick = rm_optf(opt, "slab", 3.0);
    double lo[3] = { 1e30, 1e30, 1e30 }, hi[3] = { -1e30, -1e30, -1e30 }, m[3][3], a00, a01, a11, det, fz = 0, bz = 0;
    double c[4][3], uv[4][2], n[3], e1[3], e2[3], l;
    int k, j, th = 16;
    unsigned q;
    Bx x;

    if (bt->n == 0 || rm_plane(&bt->tri[0], m) != 0) {
        return;
    }
    if (bt->tex >= 0 && (unsigned)bt->tex < ntex) {
        th = tex[bt->tex].h;
    }
    for (q = 0; q < bt->n; q++) {
        for (k = 0; k < 3; k++) {
            for (j = 0; j < 3; j++) {
                lo[j] = bt->tri[q].p[k][j] < lo[j] ? bt->tri[q].p[k][j] : lo[j];
                hi[j] = bt->tri[q].p[k][j] > hi[j] ? bt->tri[q].p[k][j] : hi[j];
            }
        }
    }
    for (q = 0; q < bt->n; q++) {
        for (k = 0; k < 3; k++) {
            if (bt->tri[q].p[k][1] <= lo[1] + 0.05) {
                fz = bt->tri[q].p[k][2];
            } else if (bt->tri[q].p[k][1] >= hi[1] - 0.05) {
                bz = bt->tri[q].p[k][2];
            }
        }
    }
    a00 = rm_dot(m[0], m[0]);
    a01 = rm_dot(m[0], m[1]);
    a11 = rm_dot(m[1], m[1]);
    det = a00 * a11 - a01 * a01;
    if (fabs(det) < 1e-12) {
        return;
    }
    /* the card's corners: foot left, foot right, top right, top left */
    c[0][0] = lo[0]; c[0][1] = lo[1]; c[0][2] = fz;
    c[1][0] = hi[0]; c[1][1] = lo[1]; c[1][2] = fz;
    c[2][0] = hi[0]; c[2][1] = hi[1]; c[2][2] = bz;
    c[3][0] = lo[0]; c[3][1] = hi[1]; c[3][2] = bz;
    for (j = 0; j < 4; j++) {
        double d[3];

        for (k = 0; k < 3; k++) {
            d[k] = c[j][k] - m[2][k];
        }
        uv[j][0] = (rm_dot(d, m[0]) * a11 - rm_dot(d, m[1]) * a01) / det;
        uv[j][1] = (rm_dot(d, m[1]) * a00 - rm_dot(d, m[0]) * a01) / det;
    }
    for (k = 0; k < 3; k++) {
        e1[k] = c[1][k] - c[0][k];
        e2[k] = c[3][k] - c[0][k];
    }
    rm_cross(e1, e2, n);
    l = sqrt(rm_dot(n, n));
    if (l < 1e-9) {
        return;
    }
    for (k = 0; k < 3; k++) {
        n[k] /= l;
    }
    if (n[1] < 0.0) {
        for (k = 0; k < 3; k++) {
            n[k] = -n[k];
        }
    }
    x.o = out;
    x.src = bt->tri[0].id;
    x.rgb[0] = bt->rgb[0]; x.rgb[1] = bt->rgb[1]; x.rgb[2] = bt->rgb[2];
    {
        double b[4][3], p[4][3], u[4][2], nb[3];
        const double dv = (uv[3][1] > uv[0][1] ? 1.0 : -1.0) * 1.5 / th;   /* (a pixel and a half in, foot to top) */

        for (j = 0; j < 4; j++) {
            for (k = 0; k < 3; k++) {
                b[j][k] = c[j][k] - n[k] * thick;
            }
        }
        /* the back: the picture again, seen from behind */
        for (k = 0; k < 3; k++) {
            nb[k] = -n[k];
        }
        bx_quad(&x, (const double (*)[3])b, (const double (*)[2])uv, nb, 0.85);
        if (rm_optf(opt, "outline", 0.0) > 0.0 && bt->tex >= 0 && (unsigned)bt->tex < ntex && tex[bt->tex].rgba != NULL
            && fabs(uv[1][0] - uv[0][0]) > 1e-9 && fabs(uv[3][1] - uv[0][1]) > 1e-9 && fabs(uv[1][1] - uv[0][1]) < 1e-6
            && fabs(uv[3][0] - uv[0][0]) < 1e-6) {
            /* the rim along the picture's outline (the card's foot runs along the picture's u, its side along v) */
            const RmTex *tx = &tex[bt->tex];
            const double u0 = uv[0][0], du = uv[1][0] - uv[0][0], v0 = uv[0][1], dv2 = uv[3][1] - uv[0][1];
            const int ix0 = (int)floor((du > 0.0 ? u0 : u0 + du) * tx->w + 0.5), ix1 = (int)floor((du > 0.0 ? u0 + du : u0) * tx->w + 0.5);
            const int iy0 = (int)floor((dv2 > 0.0 ? v0 : v0 + dv2) * tx->h + 0.5), iy1 = (int)floor((dv2 > 0.0 ? v0 + dv2 : v0) * tx->h + 0.5);
            static const int side[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
            int ix, iy, sd;

#define SLAB_OPAQUE(X, Y) ((X) >= ix0 && (X) < ix1 && (Y) >= iy0 && (Y) < iy1 \
    && tx->rgba[((size_t)((((Y) % tx->h) + tx->h) % tx->h) * (size_t)tx->w + (size_t)((((X) % tx->w) + tx->w) % tx->w)) * 4u + 3u] >= 128)
#define SLAB_AT(U, V, OUT) for (k = 0; k < 3; k++) { \
        (OUT)[k] = c[0][k] + (c[1][k] - c[0][k]) * (((U) - u0) / du) + (c[3][k] - c[0][k]) * (((V) - v0) / dv2); }
            for (iy = iy0; iy < iy1; iy++) {
                for (ix = ix0; ix < ix1; ix++) {
                    if (!SLAB_OPAQUE(ix, iy)) {
                        continue;
                    }
                    for (sd = 0; sd < 4; sd++) {
                        const int dx = side[sd][0], dy = side[sd][1];
                        double ua, va, ub, vb, mid0[3], mid1[3], en[3];

                        if (SLAB_OPAQUE(ix + dx, iy + dy)) {
                            continue;
                        }
                        /* (the pixel's edge on that side, in the picture's own measure) */
                        ua = ((double)ix + (dx > 0 ? 1.0 : 0.0)) / tx->w;
                        ub = ((double)ix + (dx < 0 ? 0.0 : 1.0)) / tx->w;
                        va = ((double)iy + (dy > 0 ? 1.0 : 0.0)) / tx->h;
                        vb = ((double)iy + (dy < 0 ? 0.0 : 1.0)) / tx->h;
                        SLAB_AT(ua, va, p[0]);
                        SLAB_AT(ub, vb, p[1]);
                        for (k = 0; k < 3; k++) {
                            p[2][k] = p[1][k] - n[k] * thick;
                            p[3][k] = p[0][k] - n[k] * thick;
                        }
                        SLAB_AT(((double)ix + 0.5) / tx->w, ((double)iy + 0.5) / tx->h, mid0);
                        SLAB_AT(((double)ix + 0.5 + dx) / tx->w, ((double)iy + 0.5 + dy) / tx->h, mid1);
                        for (k = 0; k < 3; k++) {
                            en[k] = mid1[k] - mid0[k];
                        }
                        for (j = 0; j < 4; j++) {
                            u[j][0] = ((double)ix + 0.5) / tx->w;
                            u[j][1] = ((double)iy + 0.5) / tx->h;
                        }
                        bx_quad(&x, (const double (*)[3])p, (const double (*)[2])u, en, 0.9);
                    }
                }
            }
#undef SLAB_OPAQUE
#undef SLAB_AT
            (void)dv;
            return;
        }
        /* the four edges, each in the picture's pixels just inside that edge */
        for (j = 0; j < 4; j++) {
            const int j2 = (j + 1) % 4;
            double en[3], mid[3], cen[3] = { 0, 0, 0 };
            int s_;

            for (s_ = 0; s_ < 4; s_++) {
                for (k = 0; k < 3; k++) {
                    cen[k] += c[s_][k] / 4.0;
                }
            }
            for (k = 0; k < 3; k++) {
                p[0][k] = c[j][k];
                p[1][k] = c[j2][k];
                p[2][k] = b[j2][k];
                p[3][k] = b[j][k];
                mid[k] = (c[j][k] + c[j2][k]) * 0.5;
                en[k] = mid[k] - cen[k];
            }
            for (s_ = 0; s_ < 2; s_++) {
                const int cj = s_ == 0 ? j : j2;
                /* (toward the middle of the picture by a pixel and a half) */
                u[s_][0] = uv[cj][0] + ((uv[0][0] + uv[2][0]) * 0.5 - uv[cj][0]) * 0.12;
                u[s_][1] = uv[cj][1] + ((uv[0][1] + uv[2][1]) * 0.5 - uv[cj][1]) * 0.12;
            }
            (void)dv;
            u[2][0] = u[1][0]; u[2][1] = u[1][1];
            u[3][0] = u[0][0]; u[3][1] = u[0][1];
            bx_quad(&x, (const double (*)[3])p, (const double (*)[2])u, en, 0.9);
        }
    }
}
