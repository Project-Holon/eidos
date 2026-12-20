/*
 * engine/world/remade/tower/closes.c -- a part closed: its lining's outside, its glass, its
 * undrawn back and underside.
 */

#include "tower.h"

/* `shell=X0:X1:Y0:Y1:Z0:Z1:D:U+..`: a wall the map has only as its inner lining (faces whose middle lies in that box):
 * an outer skin, each face copied looking the other way, D behind it, in the texture column u = U that the model's
 * own outer faces wear, its v at each corner the one those faces have at the same height (a cloth whose shade goes
 * by height only). */
void tower_shell(const Tower *tw, const double s[8])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    double ys[512], vs[512];
    unsigned char rgb[3] = { 255, 255, 255 };
    unsigned i, np = 0;
    int j, k, got = 0;

    /* (the height -> v pairs of the outer faces in the column, and their colour) */
    for (i = 0; i < nf && np < 500u; i++) {
        const RmTri *t = f[i].t;
        int col = 1;

        for (j = 0; j < 3; j++) {
            col &= fabs(t->uv[j][0] - s[7]) < 0.02;
        }
        if (col && !got) {
            memcpy(rgb, t->rgb, 3);
            got = 1;
        }
        for (j = 0; col && j < 3 && np < 500u; j++) {
            ys[np] = t->p[j][1];
            vs[np] = t->uv[j][1];
            np++;
        }
    }
    if (np < 2u) {
        return;
    }
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double c[3] = { 0, 0, 0 }, p[3][3], uv[3][2];

        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++) {
                c[k] += t->p[j][k] / 3.0;
            }
        }
        if (c[0] < s[0] || c[0] > s[1] || c[1] < s[2] || c[1] > s[3] || c[2] < s[4] || c[2] > s[5]) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            const int q = j == 0 ? 0 : 3 - j;       /* (corners the other way round: it looks the other way) */
            double best = 1e30, v = 0.0;
            unsigned a, b;

            for (k = 0; k < 3; k++) {
                p[j][k] = t->p[q][k] - f[i].n[k] * s[6];
            }
            /* (v at this height: between the two nearest heights of the column, one under, one over) */
            {
                double ylo = -1e30, yhi = 1e30, vlo = vs[0], vhi = vs[0];

                for (a = 0; a < np; a++) {
                    if (ys[a] <= p[j][1] && ys[a] > ylo) {
                        ylo = ys[a];
                        vlo = vs[a];
                    }
                    if (ys[a] >= p[j][1] && ys[a] < yhi) {
                        yhi = ys[a];
                        vhi = vs[a];
                    }
                }
                if (ylo < -1e29) {
                    v = vhi;
                } else if (yhi > 1e29) {
                    v = vlo;
                } else {
                    v = yhi - ylo > 1e-6 ? vlo + (vhi - vlo) * (p[j][1] - ylo) / (yhi - ylo) : vlo;
                }
            }
            (void)best;
            (void)b;
            uv[j][0] = s[7];
            uv[j][1] = v;
        }
        rm_tri(out, t->id, -1, 1, rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        out->tri[out->ntri - 1].lit = 1;
    }
}

/* Whether a face's picture has a see-through pixel under it (sampled on a grid of the face). */
static int face_has_hole(const RmTri *t, const RmTex *tx)
{
    int a, b;

    if (tx == NULL || tx->rgba == NULL || tx->w <= 0 || tx->h <= 0) {
        return 0;
    }
    for (a = 0; a <= 12; a++) {
        for (b = 0; a + b <= 12; b++) {
            const double w1 = a / 12.0, w2 = b / 12.0, w0 = 1.0 - w1 - w2;
            const double u = w0 * t->uv[0][0] + w1 * t->uv[1][0] + w2 * t->uv[2][0];
            const double v = w0 * t->uv[0][1] + w1 * t->uv[1][1] + w2 * t->uv[2][1];
            int x = (int)floor(u * tx->w) % tx->w, y = (int)floor(v * tx->h) % tx->h;

            x += x < 0 ? tx->w : 0;
            y += y < 0 ? tx->h : 0;
            if (tx->rgba[((size_t)y * (size_t)tx->w + (size_t)x) * 4u + 3u] == 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* `pane=GTEX:D` (see the list at the top). */
void tower_pane(const Tower *tw, const double v[2])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const RmTex *tex = tw->tex;
    const unsigned ntex = tw->ntex;
    const int gtex = (int)v[0];
    const double d = v[1];
    unsigned i, j;
    int k, q;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t, *g = NULL;
        double best = -2.0, p[3][3], uv[3][2], e1[3], e2[3], gn[3], m[2][2], det;

        if (f[i].b->tex == gtex || f[i].b->tex < 0 || (unsigned)f[i].b->tex >= ntex || !face_has_hole(t, &tex[f[i].b->tex])) {
            continue;
        }
        /* the glass face on the same side: the one facing most nearly the same way, nearest of those */
        for (j = 0; j < nf; j++) {
            double dot, dist = 0.0;

            if (f[j].b->tex != gtex) {
                continue;
            }
            dot = f[j].n[0] * f[i].n[0] + f[j].n[1] * f[i].n[1] + f[j].n[2] * f[i].n[2];
            for (k = 0; k < 3; k++) {
                const double c = (t->p[0][k] + t->p[1][k] + t->p[2][k] - f[j].t->p[0][k] - f[j].t->p[1][k] - f[j].t->p[2][k]) / 3.0;

                dist += c * c;
            }
            dot -= sqrt(dist) * 1e-3;           /* (of two facing alike, the nearer) */
            if (dot > best) {
                best = dot;
                g = f[j].t;
            }
        }
        if (g == NULL || best < 0.5) {
            continue;
        }
        /* the glass's picture carried on over its plane: u, v of a point from its two edges from corner 0 */
        for (k = 0; k < 3; k++) {
            e1[k] = g->p[1][k] - g->p[0][k];
            e2[k] = g->p[2][k] - g->p[0][k];
        }
        gn[0] = e1[1] * e2[2] - e1[2] * e2[1];
        gn[1] = e1[2] * e2[0] - e1[0] * e2[2];
        gn[2] = e1[0] * e2[1] - e1[1] * e2[0];
        m[0][0] = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
        m[0][1] = m[1][0] = e1[0] * e2[0] + e1[1] * e2[1] + e1[2] * e2[2];
        m[1][1] = e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2];
        det = m[0][0] * m[1][1] - m[0][1] * m[1][0];
        if (fabs(det) < 1e-9 || gn[0] * gn[0] + gn[1] * gn[1] + gn[2] * gn[2] < 1e-12) {
            continue;
        }
        for (q = 0; q < 3; q++) {
            double r[3], a1, a2, s, w;

            for (k = 0; k < 3; k++) {
                p[q][k] = t->p[q][k] - f[i].n[k] * d;
                r[k] = p[q][k] - g->p[0][k];
            }
            a1 = r[0] * e1[0] + r[1] * e1[1] + r[2] * e1[2];
            a2 = r[0] * e2[0] + r[1] * e2[1] + r[2] * e2[2];
            s = (a1 * m[1][1] - a2 * m[0][1]) / det;
            w = (a2 * m[0][0] - a1 * m[1][0]) / det;
            uv[q][0] = g->uv[0][0] + s * (g->uv[1][0] - g->uv[0][0]) + w * (g->uv[2][0] - g->uv[0][0]);
            uv[q][1] = g->uv[0][1] + s * (g->uv[1][1] - g->uv[0][1]) + w * (g->uv[2][1] - g->uv[0][1]);
        }
        rm_tri(out, g->id, -1, 1, g->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        out->tri[out->ntri - 1].lit = 1;
    }
}

/* `backz=X0:X1:Y0:Y1:Z+..`: a body whose back is flat at z = Z and not drawn (a tapered pedestal: its sides and
 * its leaning front end there): the outline of the corners in the box that lie at z = Z, closed, looking north, in
 * the colour of a face that ends there. */
void tower_backz(const Tower *tw, const double b[5])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    double pt[128][2], hull[130][2], uv[2] = { 0, 0 };
    unsigned np = 0, nh = 0, i, src = 0;
    const RmBatch *sb = NULL;
    int j, k;

    for (i = 0; i < nf && np < 120u; i++) {
        const RmTri *t = f[i].t;

        for (j = 0; j < 3 && np < 120u; j++) {
            if (fabs(t->p[j][2] - b[4]) < 0.05 && t->p[j][0] >= b[0] - 0.05 && t->p[j][0] <= b[1] + 0.05
                && t->p[j][1] >= b[2] - 0.05 && t->p[j][1] <= b[3] + 0.05) {
                pt[np][0] = t->p[j][0];
                pt[np][1] = t->p[j][1];
                np++;
                if (sb == NULL && fabs(f[i].n[1]) < 0.9) {
                    sb = f[i].b;
                    src = t->id;
                    uv[0] = t->uv[j][0];
                    uv[1] = t->uv[j][1];
                }
            }
        }
    }
    if (np < 3u || sb == NULL) {
        return;
    }
    for (i = 1; i < np; i++) {
        double a0 = pt[i][0], a1 = pt[i][1];

        for (j = (int)i - 1; j >= 0 && (pt[j][0] > a0 || (pt[j][0] == a0 && pt[j][1] > a1)); j--) {
            pt[j + 1][0] = pt[j][0];
            pt[j + 1][1] = pt[j][1];
        }
        pt[j + 1][0] = a0;
        pt[j + 1][1] = a1;
    }
    for (k = 0; k < 2; k++) {
        const unsigned base = nh;

        for (i = 0; i < np; i++) {
            const unsigned q = k == 0 ? i : np - 1 - i;

            while (nh >= base + 2u) {
                const double cr = (hull[nh - 1][0] - hull[nh - 2][0]) * (pt[q][1] - hull[nh - 2][1])
                                  - (hull[nh - 1][1] - hull[nh - 2][1]) * (pt[q][0] - hull[nh - 2][0]);

                if (cr > 1e-6) {
                    break;
                }
                nh--;
            }
            hull[nh][0] = pt[q][0];
            hull[nh][1] = pt[q][1];
            nh++;
        }
        nh--;
    }
    {
        const double outn[3] = { 0, 0, -1 };
        unsigned first = out->ntri;

        for (i = 1; i + 1 < nh; i++) {
            const double a[3] = { hull[0][0], hull[0][1], b[4] }, bb[3] = { hull[i][0], hull[i][1], b[4] };
            const double c[3] = { hull[i + 1][0], hull[i + 1][1], b[4] };
            double e1[3], e2[3], n[3];

            for (k = 0; k < 3; k++) {
                e1[k] = bb[k] - a[k];
                e2[k] = c[k] - a[k];
            }
            rm_cross(e1, e2, n);
            if (rm_dot(n, outn) >= 0.0) {
                rm_tri(out, src, -1, 1, sb->rgb, a, bb, c, uv, uv, uv, 0, 0);
            } else {
                rm_tri(out, src, -1, 1, sb->rgb, a, c, bb, uv, uv, uv, 0, 0);
            }
        }
        for (i = first; i < out->ntri; i++) {
            out->tri[i].lit = 1;
        }
    }
}

void tower_under(const Tower *tw, const double v[5])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double y = v[0], *box = tw->got == 5 ? v + 1 : NULL;
    double pt[256][2], hull[257][2], uv[2] = { 0, 0 };
    unsigned np = 0, nh = 0, i, src = 0;
    const RmBatch *sb = NULL;
    int j, k;

    /* the corners at height y of the upright faces that end there (their feet) */
    for (i = 0; i < nf && np < 250u; i++) {
        const RmTri *t = f[i].t;

        if (fabs(f[i].n[1]) > 0.3) {
            continue;
        }
        for (j = 0; j < 3 && np < 250u; j++) {
            int low = 1;

            for (k = 0; k < 3; k++) {
                low &= t->p[k][1] >= t->p[j][1] - 0.05;
            }
            if (low && fabs(t->p[j][1] - y) < 0.05
                && (box == NULL || (t->p[j][0] >= box[0] - 0.05 && t->p[j][0] <= box[1] + 0.05
                                    && t->p[j][2] >= box[2] - 0.05 && t->p[j][2] <= box[3] + 0.05))) {
                pt[np][0] = t->p[j][0];
                pt[np][1] = t->p[j][2];
                np++;
                if (sb == NULL) {
                    sb = f[i].b;
                    src = t->id;
                    uv[0] = t->uv[j][0];
                    uv[1] = t->uv[j][1];
                }
            }
        }
    }
    if (box != NULL && np > 0u) {
        /* a box: the underside is the box itself (a walkway's: the model has one side of it only, so the
         * feet lie on one line), in the colour of a face that ends there */
        pt[0][0] = box[0]; pt[0][1] = box[2];
        pt[1][0] = box[1]; pt[1][1] = box[2];
        pt[2][0] = box[1]; pt[2][1] = box[3];
        pt[3][0] = box[0]; pt[3][1] = box[3];
        np = 4u;
    }
    if (np < 3u || sb == NULL) {
        return;
    }
    /* their outline: the convex hull (monotone chain) */
    for (i = 1; i < np; i++) {
        double a0 = pt[i][0], a1 = pt[i][1];

        for (j = (int)i - 1; j >= 0 && (pt[j][0] > a0 || (pt[j][0] == a0 && pt[j][1] > a1)); j--) {
            pt[j + 1][0] = pt[j][0];
            pt[j + 1][1] = pt[j][1];
        }
        pt[j + 1][0] = a0;
        pt[j + 1][1] = a1;
    }
    for (k = 0; k < 2; k++) {
        const unsigned base = nh;

        for (i = 0; i < np; i++) {
            const unsigned q = k == 0 ? i : np - 1 - i;

            while (nh >= base + 2u) {
                const double cr = (hull[nh - 1][0] - hull[nh - 2][0]) * (pt[q][1] - hull[nh - 2][1])
                                  - (hull[nh - 1][1] - hull[nh - 2][1]) * (pt[q][0] - hull[nh - 2][0]);

                if (cr > 1e-6) {
                    break;
                }
                nh--;
            }
            hull[nh][0] = pt[q][0];
            hull[nh][1] = pt[q][1];
            nh++;
        }
        nh--;
    }
    {
        const double outn[3] = { 0, -1, 0 };
        unsigned first = out->ntri;

        for (i = 1; i + 1 < nh; i++) {
            const double a[3] = { hull[0][0], y, hull[0][1] }, b[3] = { hull[i][0], y, hull[i][1] };
            const double c[3] = { hull[i + 1][0], y, hull[i + 1][1] };
            double e1[3], e2[3], n[3];

            for (k = 0; k < 3; k++) {
                e1[k] = b[k] - a[k];
                e2[k] = c[k] - a[k];
            }
            rm_cross(e1, e2, n);
            if (rm_dot(n, outn) >= 0.0) {
                rm_tri(out, src, -1, 0, sb->rgb, a, b, c, uv, uv, uv, 0, 0);
            } else {
                rm_tri(out, src, -1, 0, sb->rgb, a, c, b, uv, uv, uv, 0, 0);
            }
        }
        for (i = first; i < out->ntri; i++) {
            out->tri[i].lit = 1;
        }
    }
}
