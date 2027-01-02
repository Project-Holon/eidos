/*
 * engine/world/remade/tower/faces.c -- the model's own faces left out, cut, moved or shown
 * from both sides.
 */

#include "tower.h"

/* `two=X0:X1:Y0:Y1+..`: the faces in that box are shown from both sides (a railing's picture of bars, a parasol's
 * cloth: thin things the map draws from the front only) */
void tower_two(const Tower *tw, const double bx[4])
{
    unsigned i;
    int j;

    for (i = 0; i < tw->nf; i++) {
        const RmTri *t = tw->f[i].t;
        int in = 1;

        for (j = 0; j < 3; j++) {
            in &= t->p[j][0] >= bx[0] - 0.05 && t->p[j][0] <= bx[1] + 0.05 && t->p[j][1] >= bx[2] - 0.05
                  && t->p[j][1] <= bx[3] + 0.05;
        }
        if (in) {
            rm_two(tw->out, t->id);
        }
    }
}

/* (`twofirst=1`: before halfturn and mirror, so their copies of two-sided faces are two-sided too) */
void tower_two_first(const Tower *tw, const double bx[4])
{
    if (tw->twofirst) {
        tower_two(tw, bx);
    }
}

void tower_two_later(const Tower *tw, const double bx[4])
{
    if (!tw->twofirst) {
        tower_two(tw, bx);
    }
}

/* `retex=X0:X1:Y0:Y1:ZMAX:SX:SY:DX+..`: the new faces made so far wholly in that box (x, y, and z <= ZMAX: the back)
 * keep their shape but take their picture from the model's own face that holds (SX, SY) seen from the front (looking
 * south, its x and y), read DX further along x: a stretch of a band over a door gets the plain band beside it. */
void tower_retex(const Tower *tw, const double r[9])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *src = NULL;
    double m[2][3];             /* u, v = a x + b y + c, from the source's corners */
    unsigned i;
    int j;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double den, w0, w1;

        if (f[i].n[2] < 0.3) {
            continue;
        }
        den = ((double)t->p[1][1] - t->p[2][1]) * ((double)t->p[0][0] - t->p[2][0])
              + ((double)t->p[2][0] - t->p[1][0]) * ((double)t->p[0][1] - t->p[2][1]);
        if (fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][1] - t->p[2][1]) * (r[5] - t->p[2][0]) + ((double)t->p[2][0] - t->p[1][0]) * (r[6] - t->p[2][1])) / den;
        w1 = (((double)t->p[2][1] - t->p[0][1]) * (r[5] - t->p[2][0]) + ((double)t->p[0][0] - t->p[2][0]) * (r[6] - t->p[2][1])) / den;
        if (w0 >= -1e-3 && w1 >= -1e-3 && 1.0 - w0 - w1 >= -1e-3) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    {
        /* (the affine map from (x, y) to (u, v) over the source triangle) */
        const RmTri *t = src->t;
        const double x0 = t->p[0][0], y0 = t->p[0][1];
        const double x1 = t->p[1][0] - x0, y1 = t->p[1][1] - y0, x2 = t->p[2][0] - x0, y2 = t->p[2][1] - y0;
        const double det = x1 * y2 - x2 * y1;
        int k;

        if (fabs(det) < 1e-9) {
            return;
        }
        for (k = 0; k < 2; k++) {
            const double d1 = (double)t->uv[1][k] - t->uv[0][k], d2 = (double)t->uv[2][k] - t->uv[0][k];

            m[k][0] = (d1 * y2 - d2 * y1) / det;
            m[k][1] = (d2 * x1 - d1 * x2) / det;
            m[k][2] = t->uv[0][k] - m[k][0] * x0 - m[k][1] * y0;
        }
    }
    for (i = 0; i < out->ntri; i++) {
        RmNew *n = &out->tri[i];
        int in = 1;

        for (j = 0; j < 3; j++) {
            in &= n->p[j][0] >= r[0] - 0.05 && n->p[j][0] <= r[1] + 0.05 && n->p[j][1] >= r[2] - 0.05
                  && n->p[j][1] <= r[3] + 0.05 && n->p[j][2] <= r[4];
        }
        if (!in) {
            continue;
        }
        /* (a copy keeps its x: the source read DX along from it) */
        for (j = 0; j < 3; j++) {
            const double x = r[8] > 0.0 ? r[5] + (n->p[j][0] - (r[0] + r[1]) / 2.0) * r[8] : n->p[j][0] + r[7];
            const double y = n->p[j][1];

            n->uv[j][0] = (float)(m[0][0] * x + m[0][1] * y + m[0][2]);
            n->uv[j][1] = (float)(m[1][0] * x + m[1][1] * y + m[1][2]);
        }
        n->src = src->t->id;
        n->tex = -1;
    }
}

/* `cutx=X0:X1:Z0:Z1`: the model's faces lying wholly between Z0 and Z1 in z are cut to X0..X1 in x (left out when
 * wholly outside): a shelf behind a doorway that runs on behind the thin wall beside it */
void tower_cutx(const Tower *tw, const double c[4])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double a[8][5], b[8][5];
        int j, k, na = 3, nb, s, inz = 1, out_ = 0;

        for (j = 0; j < 3; j++) {
            inz &= t->p[j][2] >= c[2] - 0.05 && t->p[j][2] <= c[3] + 0.05;
            out_ += t->p[j][0] < c[0] - 0.01 || t->p[j][0] > c[1] + 0.01;
            for (k = 0; k < 3; k++) {
                a[j][k] = t->p[j][k];
            }
            a[j][3] = t->uv[j][0];
            a[j][4] = t->uv[j][1];
        }
        if (!inz || out_ == 0) {
            continue;
        }
        rm_drop(out, t->id);
        for (s = 0; s < 2; s++) {
            const double lim = s == 0 ? c[0] : c[1], sg = s == 0 ? 1.0 : -1.0;

            nb = 0;
            for (j = 0; j < na; j++) {
                const double *p = a[j], *q = a[(j + 1) % na];
                const int pin = sg * (p[0] - lim) >= -1e-6, qin = sg * (q[0] - lim) >= -1e-6;

                if (pin && nb < 8) {
                    memcpy(b[nb++], p, sizeof b[0]);
                }
                if (pin != qin && nb < 8) {
                    const double u = (lim - p[0]) / (q[0] - p[0]);

                    for (k = 0; k < 5; k++) {
                        b[nb][k] = p[k] + (q[k] - p[k]) * u;
                    }
                    nb++;
                }
            }
            memcpy(a, b, sizeof a);
            na = nb;
        }
        for (j = 1; j + 1 < na; j++) {
            double pa[3], pb[3], pc[3], ua[2], ub[2], uc[2];

            for (k = 0; k < 3; k++) {
                pa[k] = a[0][k];
                pb[k] = a[j][k];
                pc[k] = a[j + 1][k];
            }
            ua[0] = a[0][3]; ua[1] = a[0][4];
            ub[0] = a[j][3]; ub[1] = a[j][4];
            uc[0] = a[j + 1][3]; uc[1] = a[j + 1][4];
            rm_tri(out, t->id, -1, f[i].b->cull, t->rgb, pa, pb, pc, ua, ub, uc, 0, 0);
        }
    }
}

/* `clipz=Z[:X0:X1]`: the model's own faces that reach behind the back line z = Z (a flat picture inside a wall that
 * runs on past the house's back: the field never saw its end) are cut there; wholly behind, left out.  With X0:X1
 * only faces wholly between (the house, not a balcony that stands out past its back on purpose). */
void tower_clip(const Tower *tw, const double v[3])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double zc = v[0], x0 = v[1], x1 = v[2];
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double poly[6][5], pz[4][5];
        int j, k, n = 0, behind = 0, in = 1;

        for (j = 0; j < 3; j++) {
            in &= t->p[j][0] >= x0 - 0.05 && t->p[j][0] <= x1 + 0.05;
        }
        if (!in) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            behind += t->p[j][2] < zc - 0.01;
            pz[j][0] = t->p[j][0];
            pz[j][1] = t->p[j][1];
            pz[j][2] = t->p[j][2];
            pz[j][3] = t->uv[j][0];
            pz[j][4] = t->uv[j][1];
        }
        if (behind == 0) {
            continue;
        }
        rm_drop(out, t->id);
        if (behind == 3) {
            continue;
        }
        /* (Sutherland-Hodgman against z >= zc) */
        for (j = 0; j < 3; j++) {
            const double *a = pz[j], *b = pz[(j + 1) % 3];
            const int ain = a[2] >= zc - 0.01, bin = b[2] >= zc - 0.01;

            if (ain) {
                memcpy(poly[n++], a, sizeof poly[0]);
            }
            if (ain != bin) {
                const double s = (zc - a[2]) / (b[2] - a[2]);

                for (k = 0; k < 5; k++) {
                    poly[n][k] = a[k] + (b[k] - a[k]) * s;
                }
                n++;
            }
        }
        for (j = 1; j + 1 < n; j++) {
            double pa[3], pb[3], pc[3], ua[2], ub[2], uc[2];

            for (k = 0; k < 3; k++) {
                pa[k] = poly[0][k];
                pb[k] = poly[j][k];
                pc[k] = poly[j + 1][k];
            }
            ua[0] = poly[0][3]; ua[1] = poly[0][4];
            ub[0] = poly[j][3]; ub[1] = poly[j][4];
            uc[0] = poly[j + 1][3]; uc[1] = poly[j + 1][4];
            rm_tri(out, t->id, -1, f[i].b->cull, t->rgb, pa, pb, pc, ua, ub, uc, 0, 0);
        }
    }
}

/* `uclamp=X0:X1:Y0:Y1:ZMAX:UMIN:UMAX+..`: new faces in that box keep their picture, their corners' u held within
 * UMIN..UMAX: a picture's edge column (a door frame's corner) left out; v untouched, trims stay lined up. */
void tower_uclamp(const Tower *tw, const double uc[7])
{
    unsigned i;
    int j;

    for (i = 0; i < tw->out->ntri; i++) {
        RmNew *nw = &tw->out->tri[i];
        int in = 1;

        for (j = 0; j < 3; j++) {
            in &= nw->p[j][0] >= uc[0] - 0.05 && nw->p[j][0] <= uc[1] + 0.05 && nw->p[j][1] >= uc[2] - 0.05
                  && nw->p[j][1] <= uc[3] + 0.05 && nw->p[j][2] <= uc[4];
        }
        for (j = 0; in && j < 3; j++) {
            nw->uv[j][0] = nw->uv[j][0] < uc[5] ? (float)uc[5] : nw->uv[j][0] > uc[6] ? (float)uc[6] : nw->uv[j][0];
        }
    }
}

/* `picin=Y:S+..`: the level faces that look up at height Y read their picture S times as wide about its middle: a round
 * picture's see-through edge that shows as a slit along the face's own edge is left out. */
void tower_picin(const Tower *tw, const double v[2])
{
    unsigned i;
    int j, k;

    for (i = 0; i < tw->nf; i++) {
        const RmTri *t = tw->f[i].t;
        double p[3][3], uv[3][2];
        int in = tw->f[i].n[1] > 0.95;

        for (j = 0; j < 3; j++) {
            in &= fabs(t->p[j][1] - v[0]) < 0.1;
            for (k = 0; k < 3; k++) {
                p[j][k] = t->p[j][k];
            }
            uv[j][0] = 0.5 + (t->uv[j][0] - 0.5) * v[1];
            uv[j][1] = 0.5 + (t->uv[j][1] - 0.5) * v[1];
        }
        if (in) {
            rm_drop(tw->out, t->id);
            rm_tri(tw->out, t->id, -1, tw->f[i].b->cull, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
            tw->out->tri[tw->out->ntri - 1].lit = 1;
        }
    }
}

/* `hide=X0:X1:Y0:Y1:Z0:Z1:TEX+..`: the model's faces of texture TEX (-1: any) whose middle lies in the box are left
 * out. */
void tower_hide(const Tower *tw, const double h[7])
{
    unsigned i;
    int k;

    for (i = 0; i < tw->nf; i++) {
        const RmTri *t = tw->f[i].t;
        int in = h[6] < 0.0 || tw->f[i].b->tex == (int)h[6];

        for (k = 0; k < 3; k++) {
            const double mid = ((double)t->p[0][k] + t->p[1][k] + t->p[2][k]) / 3.0;

            in &= mid >= h[k * 2] && mid <= h[k * 2 + 1];
        }
        if (in) {
            rm_drop(tw->out, t->id);
        }
    }
}

/* `twoback=Z`: a back wall the map has only from inside (an upright face behind Z that looks south, at the field's
 * camera over the lower roofs): shown from both sides, its outside is the back. */
void tower_twoback(const Tower *tw, const double z[1])
{
    unsigned i;

    for (i = 0; i < tw->nf; i++) {
        const Ft *f = &tw->f[i];

        if (f->t->p[0][2] < z[0] && f->t->p[1][2] < z[0] && f->t->p[2][2] < z[0] && fabs(f->n[1]) < 0.3 && f->n[2] > 0.7) {
            rm_two(tw->out, f->t->id);
        }
    }
}
