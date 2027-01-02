/*
 * engine/world/remade/tower/copies.c -- a part's south side copied to its north.
 */

#include "tower.h"

/* `halfturn=CX:CZ:R0:A0:A1`: a round wing whose back arc has no front arc to mirror (the front there is another part's
 * facade): its faces further than R0 from the upright through (CX, CZ) and between the angles A0..A1 (degrees, from
 * +x towards +z) are copied turned half round that upright, where the model has no face either way.  `:Y0:Y1[:X0:X1[:TEX]]`
 * after: only faces wholly within that height and x (a tower's shaft above a base with a door, without its sign), and
 * only faces in the picture TEX (a dome among other things; -1 any).  `:TOL` after: a copy is left out when it lies within
 * TOL of a face of the model's (default 0.1; a turned bevel can land on the model's own a little off its plane). */
void tower_halfturn(const Tower *tw, const double h[13])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double pi = 3.14159265358979;
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double p[3][3], c[3] = { 0, 0, 0 }, mn[3], back[3], uv[3][2];
        int j, k, in = 1, s, hit = 0;

        if (h[9] >= 0.0 && f[i].b->tex != (int)h[9]) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            const double dx = t->p[j][0] - h[0], dz = t->p[j][2] - h[1];
            double a = atan2(dz, dx) * 180.0 / pi;

            in &= sqrt(dx * dx + dz * dz) >= h[2] && a >= h[3] - 0.5 && a <= h[4] + 0.5;
            in &= t->p[j][1] >= h[5] - 0.01 && t->p[j][1] <= h[6] + 0.01;
            in &= t->p[j][0] >= h[7] - 0.01 && t->p[j][0] <= h[8] + 0.01;
        }
        if (!in) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            p[j][0] = 2.0 * h[0] - t->p[j][0];
            p[j][1] = t->p[j][1];
            p[j][2] = 2.0 * h[1] - t->p[j][2];
            uv[j][0] = t->uv[j][0];
            uv[j][1] = t->uv[j][1];
            for (k = 0; k < 3; k++) {
                c[k] += p[j][k] / 3.0;
            }
        }
        mn[0] = -f[i].n[0];
        mn[1] = f[i].n[1];
        mn[2] = -f[i].n[2];
        for (k = 0; k < 3; k++) {
            back[k] = -mn[k];
        }
        for (s = 0; s < 4 && !hit; s++) {
            double q[3];

            for (k = 0; k < 3; k++) {
                q[k] = s == 0 ? c[k] : c[k] + (p[s - 1][k] - c[k]) * 0.66;
            }
            hit = tw_on_face_tol(f, nf, q, mn, h[10]) || tw_on_face_tol(f, nf, q, back, h[10]);
        }
        if (!hit) {
            /* (`:CX0:CX1` after TOL: the copy cut to that x range) */
            tw_emit_clipx(out, t->id, f[i].b->cull, t->rgb, (const double (*)[3])p, (const double (*)[2])uv, h[11], h[12]);
        }
    }
}

void tower_mirror(const Tower *tw, const double bx[10])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double p[3][3], uv[3][2], c[3] = { 0, 0, 0 }, mn[3];
        int j, k, in = 1;

        /* (a face that looks south; or any face of a part that lies in the south half: a beam's top) */
        for (j = 0; j < 3; j++) {
            c[2] += t->p[j][2] / 3.0;
        }
        if (f[i].n[2] < 0.3 && c[2] <= bx[4] + 0.5) {
            continue;
        }
        c[2] = 0.0;
        for (j = 0; j < 3; j++) {
            in &= t->p[j][0] >= bx[0] - 0.05 && t->p[j][0] <= bx[1] + 0.05 && t->p[j][1] >= bx[2] - 0.05
                  && t->p[j][1] <= bx[3] + 0.05;
        }
        if (in && bx[7] > 0.0) {
            /* (`:W`: only faces at least W wide in x) */
            double xl = t->p[0][0], xh = t->p[0][0];

            for (j = 1; j < 3; j++) {
                xl = t->p[j][0] < xl ? t->p[j][0] : xl;
                xh = t->p[j][0] > xh ? t->p[j][0] : xh;
            }
            in = xh - xl >= bx[7];
        }
        if (in && bx[6] > bx[5]) {
            /* (`:Z0:Z1`: only faces whose middle lies between) */
            const double cz = ((double)t->p[0][2] + t->p[1][2] + t->p[2][2]) / 3.0;

            in = cz >= bx[5] && cz <= bx[6];
        }
        if (!in) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            const int s = j == 0 ? 0 : 3 - j;     /* (mirrored: corners the other way round) */

            p[j][0] = t->p[s][0];
            p[j][1] = t->p[s][1];
            p[j][2] = 2.0 * bx[4] - t->p[s][2];
            if (tw->lean && t->p[0][1] >= tw->leans[0] && t->p[0][1] <= tw->leans[1]
                && t->p[1][1] >= tw->leans[0] && t->p[1][1] <= tw->leans[1] && t->p[2][1] >= tw->leans[0]
                && t->p[2][1] <= tw->leans[1]) {
                p[j][2] += tw->leans[2] + tw->leans[3] * p[j][1];
            }
            uv[j][0] = t->uv[s][0];
            uv[j][1] = t->uv[s][1];
            for (k = 0; k < 3; k++) {
                c[k] += p[j][k] / 3.0;
            }
        }
        mn[0] = f[i].n[0];
        mn[1] = f[i].n[1];
        mn[2] = -f[i].n[2];
        {
            /* (the model has that face already, or part of it: its middle or a point two thirds of the way to a
             * corner on one of the model's faces; half on one, it would flicker with it) */
            int s, hit = 0;

            const double back[3] = { -mn[0], -mn[1], -mn[2] };

            /* (either way: a face the model has looking the other way in that plane is the wall's other side; the
             * copy would stand inside the wall) */
            for (s = 0; s < 4 && !hit; s++) {
                double q[3];

                for (k = 0; k < 3; k++) {
                    q[k] = s == 0 ? c[k] : c[k] + (p[s - 1][k] - c[k]) * 0.66;
                }
                hit = tw_on_face(f, nf, q, mn) || tw_on_face(f, nf, q, back);
            }
            if (hit) {
                continue;
            }
        }
        {
            /* (a face shown from both sides: its copy too) */
            int cull = f[i].b->cull;
            unsigned w;

            for (w = 0; w < out->ntwo; w++) {
                if (out->two[w] == t->id) {
                    cull = 0;
                    break;
                }
            }
            /* (`:CX0:CX1` after W: the copy cut to that x range) */
            {
                const unsigned first = out->ntri;

                tw_emit_clipx(out, t->id, cull, t->rgb, (const double (*)[3])p, (const double (*)[2])uv, bx[8], bx[9]);
                if (tw->mirror_lit) {
                    tw_lit_as(out, first, t);
                } else {
                    tw_corners_as(out, first, t, (const double (*)[3])p);
                }
            }
        }
    }
}

/* `reside=FROM:TO:Y0:Y1`: a side wall the map painted plain while the other side wears the building's bands: the faces
 * of the side at x = TO between Y0 and Y1 give way to those of the side at x = FROM, mirrored across and cut to Y0..Y1,
 * in the light of the side they replace (one building, one pattern all round). */
void tower_reside(const Tower *tw, const double r[4])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double xm = (r[0] + r[1]) / 2.0;
    unsigned char rgb[3] = { 255, 255, 255 };
    double zlo = 1e30, zhi = -1e30;       /* (the side it replaces: as long as that, no longer) */
    unsigned i;
    int got = 0, j, k;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        int at = 1, in = 1;

        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - r[1]) < 0.1;
            in &= t->p[j][1] >= r[2] - 0.05 && t->p[j][1] <= r[3] + 0.05;
        }
        if (at && in && fabs(f[i].n[0]) > 0.9) {
            if (!got) {
                memcpy(rgb, t->rgb, 3);
                got = 1;
            }
            for (j = 0; j < 3; j++) {
                zlo = t->p[j][2] < zlo ? t->p[j][2] : zlo;
                zhi = t->p[j][2] > zhi ? t->p[j][2] : zhi;
            }
            rm_drop(out, t->id);
        }
    }
    if (!got) {
        return;
    }
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double a[8][5], b[8][5];
        int at = 1, na = 3, nb, s;

        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - r[0]) < 0.1;
        }
        if (!at || fabs(f[i].n[0]) < 0.9) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            for (k = 0; k < 3; k++) {
                a[j][k] = t->p[j][k];
            }
            a[j][3] = t->uv[j][0];
            a[j][4] = t->uv[j][1];
        }
        /* (cut to Y0..Y1 and to the replaced side's length: y >= Y0, y <= Y1, z >= its start, z <= its end) */
        for (s = 0; s < 4; s++) {
            const int ax = s < 2 ? 1 : 2;
            const double lim = s == 0 ? r[2] : s == 1 ? r[3] : s == 2 ? zlo : zhi, sg = s % 2 == 0 ? 1.0 : -1.0;

            nb = 0;
            for (j = 0; j < na; j++) {
                const double *p = a[j], *q = a[(j + 1) % na];
                const int pin = sg * (p[ax] - lim) >= -1e-6, qin = sg * (q[ax] - lim) >= -1e-6;

                if (pin && nb < 8) {
                    memcpy(b[nb++], p, sizeof b[0]);
                }
                if (pin != qin && nb < 8) {
                    const double u = (lim - p[ax]) / (q[ax] - p[ax]);

                    for (k = 0; k < 5; k++) {
                        b[nb][k] = p[k] + (q[k] - p[k]) * u;
                    }
                    nb++;
                }
            }
            memcpy(a, b, sizeof a);
            na = nb;
        }
        /* (mirrored across: corners the other way round) */
        for (j = 1; j + 1 < na; j++) {
            double pa[3], pb[3], pc[3], ua[2], ub[2], uc[2];

            for (k = 0; k < 3; k++) {
                pa[k] = a[0][k];
                pb[k] = a[j + 1][k];
                pc[k] = a[j][k];
            }
            pa[0] = 2.0 * xm - pa[0];
            pb[0] = 2.0 * xm - pb[0];
            pc[0] = 2.0 * xm - pc[0];
            ua[0] = a[0][3]; ua[1] = a[0][4];
            ub[0] = a[j + 1][3]; ub[1] = a[j + 1][4];
            uc[0] = a[j][3]; uc[1] = a[j][4];
            rm_tri(out, t->id, -1, f[i].b->cull, rgb, pa, pb, pc, ua, ub, uc, 0, 0);
        }
    }
}
