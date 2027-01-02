/*
 * engine/world/remade/tower/cliff.c -- cliffs and banks: the steps of one, and its inland side.
 */

#include "tower.h"

/* The face of the model holding (x, y, z) (within 1.5 of its plane, inside it), and its picture's u at that point and
 * per unit of z along the face's level line.  0 when there is none. */
static int face_at(const Ft *f, unsigned nf, double x, double y, double z, const Ft **out, double *u_at, double *u_per_z)
{
    unsigned i;
    int k;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double e1[3], e2[3], w[3], d11, d12, d22, dw1, dw2, den, a, b;

        if (f[i].b->tex < 0) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[0][k];
        }
        w[0] = x - t->p[0][0];
        w[1] = y - t->p[0][1];
        w[2] = z - t->p[0][2];
        if (fabs(rm_dot(w, f[i].n)) > 1.5) {
            continue;
        }
        d11 = rm_dot(e1, e1); d12 = rm_dot(e1, e2); d22 = rm_dot(e2, e2);
        dw1 = rm_dot(w, e1); dw2 = rm_dot(w, e2);
        den = d11 * d22 - d12 * d12;
        if (fabs(den) < 1e-12) {
            continue;
        }
        a = (dw1 * d22 - dw2 * d12) / den;
        b = (dw2 * d11 - dw1 * d12) / den;
        if (a < -0.02 || b < -0.02 || a + b > 1.02) {
            continue;
        }
        {
            const double du1 = (double)t->uv[1][0] - t->uv[0][0], du2 = (double)t->uv[2][0] - t->uv[0][0];
            const double a1 = (du1 * d22 - du2 * d12) / den, a2 = (du2 * d11 - du1 * d12) / den;
            double gu[3], hd[3] = { 0.0, 0.0, 1.0 };

            for (k = 0; k < 3; k++) {
                gu[k] = a1 * e1[k] + a2 * e2[k];
            }
            *out = &f[i];
            *u_at = t->uv[0][0] + rm_dot(gu, w);
            *u_per_z = rm_dot(gu, hd);
            return 1;
        }
    }
    return 0;
}

/* `stepsx=LSX:LSZ:LSY:BSX:BSZ:BSY:X:Y:DIR:Z0:Z1:N:LW:LH:BW:BH`: a cliff stepped down as the map builds its own (a
 * route's ledges: a short lip of ground, then a band of cliff, again and again): from the top edge at (X, Y), N times a
 * lip LW out along x (by DIR) and LH down, in the picture of the face holding (LSX, LSY, LSZ), then a band BW out and BH
 * down, in the picture of the face holding (BSX, BSY, BSZ); from Z0 to Z1.  Each piece shows its picture once from its
 * top (row 0) to its bottom (row 1), as the map's own lips and bands do; along z at its source face's own scale. */
/* A tiered end wall in the plane x = X looking along `en`: under the stepped outline (z, y) down to `foot`, in the
 * band picture's tiers of height `tier` (rows 0..rows of each), u along z at `uz` from `u0` at z = 0 offset `zs`. */
static void steps_end(RmOut *out, const Ft *bs, double xw, const double (*ol)[2], int no, double foot, double ytop,
                      double tier, double rows, double u0, double uz, double zs, const double en[3])
{
    int m, nt = (int)ceil((ytop - foot) / tier), seg, k;

    for (m = 0; m < nt; m++) {
        const double hi = ytop - tier * m, lo = fmax(hi - tier, foot);

        for (seg = 0; seg + 1 < no; seg++) {
            double poly[8][2], clip[8][2];
            int np = 4, nc, e, cs;

            poly[0][0] = ol[seg][0];     poly[0][1] = foot;
            poly[1][0] = ol[seg + 1][0]; poly[1][1] = foot;
            poly[2][0] = ol[seg + 1][0]; poly[2][1] = ol[seg + 1][1];
            poly[3][0] = ol[seg][0];     poly[3][1] = ol[seg][1];
            for (cs = 0; cs < 2; cs++) {
                const double lim = cs == 0 ? lo : hi;

                nc = 0;
                for (e = 0; e < np; e++) {
                    const double *c0 = poly[e], *c1 = poly[(e + 1) % np];
                    const int in0 = cs == 0 ? c0[1] >= lim - 1e-9 : c0[1] <= lim + 1e-9;
                    const int in1 = cs == 0 ? c1[1] >= lim - 1e-9 : c1[1] <= lim + 1e-9;

                    if (in0 && nc < 8) {
                        clip[nc][0] = c0[0]; clip[nc][1] = c0[1]; nc++;
                    }
                    if (in0 != in1 && fabs(c1[1] - c0[1]) > 1e-12 && nc < 8) {
                        const double s2 = (lim - c0[1]) / (c1[1] - c0[1]);

                        clip[nc][0] = c0[0] + (c1[0] - c0[0]) * s2;
                        clip[nc][1] = lim;
                        nc++;
                    }
                }
                memcpy(poly, clip, sizeof clip);
                np = nc;
            }
            if (np < 3) {
                continue;
            }
            {
                double qp[8][3], tt[8][2];
                unsigned first = out->ntri, ti;

                for (e = 0; e < np; e++) {
                    qp[e][0] = xw; qp[e][1] = poly[e][1]; qp[e][2] = poly[e][0];
                    tt[e][0] = u0 + uz * (poly[e][0] - zs);
                    tt[e][1] = (hi - poly[e][1]) / tier * rows;
                }
                for (e = 1; e + 1 < np; e++) {
                    double e1[3], e2[3], n3[3];

                    for (k = 0; k < 3; k++) {
                        e1[k] = qp[e][k] - qp[0][k];
                        e2[k] = qp[e + 1][k] - qp[0][k];
                    }
                    rm_cross(e1, e2, n3);
                    if (rm_dot(n3, en) >= 0.0) {
                        rm_tri(out, bs->t->id, -1, 0, bs->b->rgb, qp[0], qp[e], qp[e + 1], tt[0], tt[e], tt[e + 1], 0, 0);
                    } else {
                        rm_tri(out, bs->t->id, -1, 0, bs->b->rgb, qp[0], qp[e + 1], qp[e], tt[0], tt[e + 1], tt[e], 0, 0);
                    }
                }
                for (ti = first; ti < out->ntri; ti++) {
                    out->tri[ti].lit = 1;
                }
            }
        }
    }
}

void tower_stepsx(const Tower *tw, const double p[16])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *ls, *bs;
    double lu, luz, bu, buz, o = 0.0, y = p[7];
    const double dir = p[8] < 0.0 ? -1.0 : 1.0, X = p[6];
    const double zlo = fmin(p[9], p[10]), zhi = fmax(p[9], p[10]);
    const double lw = p[12], lh = p[13], bw = p[14], bh = p[15];
    const int n = (int)p[11];
    double olo[64][2], ohi[64][2];      /* the arms' outlines (z, y) at x = X: the -z arm and the +z arm */
    int no = 0, i, piece;

    if (!face_at(f, nf, p[0], p[2], p[1], &ls, &lu, &luz) || !face_at(f, nf, p[3], p[5], p[4], &bs, &bu, &buz)) {
        return;
    }
    olo[no][0] = zlo; olo[no][1] = y;
    ohi[no][0] = zhi; ohi[no][1] = y;
    no++;
    for (i = 0; i <= n; i++) {
        for (piece = 0; piece < 2; piece++) {
            const Ft *src = piece == 0 ? ls : bs;
            const double w = piece == 0 ? lw : bw, h = piece == 0 ? lh : bh;
            const double u0 = piece == 0 ? lu : bu, uzs = piece == 0 ? luz : buz, sz = piece == 0 ? p[1] : p[4];
            int copy;

            if (i == n && piece == 1) {
                break;                  /* (the foot: a last lip, no band under it) */
            }
            /* a lip twice: its own place, and once more back under the band above it (where the band's ragged bottom
             * rows show it) */
            for (copy = 0; copy < (piece == 0 ? 2 : 1); copy++) {
                const double back = copy == 0 ? 0.0 : w;
                const double oa = o - back, ob = o + w - back, ya = y + h * back / w, yb = y - h + h * back / w;
                int side, k;

                if (oa < -1e-9) {
                    continue;           /* (the first lip's copy would reach back into the ledge) */
                }
                /* three sides: 0 east (x = X + dir o), 1 the -z arm (z = zlo - o), 2 the +z arm (z = zhi + o);
                 * the corners mitred: each side's ends move out with o */
                for (side = 0; side < 3; side++) {
                    double q[4][3], t[4][2], outn[3];

                    if (side == 0) {
                        q[0][0] = X + dir * oa; q[0][1] = ya; q[0][2] = zlo - oa;
                        q[1][0] = X + dir * oa; q[1][1] = ya; q[1][2] = zhi + oa;
                        q[2][0] = X + dir * ob; q[2][1] = yb; q[2][2] = zhi + ob;
                        q[3][0] = X + dir * ob; q[3][1] = yb; q[3][2] = zlo - ob;
                        outn[0] = dir; outn[1] = 1.0; outn[2] = 0.0;
                    } else {
                        const double zs = side == 1 ? -1.0 : 1.0, z0 = side == 1 ? zlo : zhi;

                        q[0][0] = X;            q[0][1] = ya; q[0][2] = z0 + zs * oa;
                        q[1][0] = X + dir * oa; q[1][1] = ya; q[1][2] = z0 + zs * oa;
                        q[2][0] = X + dir * ob; q[2][1] = yb; q[2][2] = z0 + zs * ob;
                        q[3][0] = X;            q[3][1] = yb; q[3][2] = z0 + zs * ob;
                        outn[0] = 0.0; outn[1] = 1.0; outn[2] = zs;
                    }
                    for (k = 0; k < 4; k++) {
                        t[k][0] = side == 0 ? u0 + uzs * (q[k][2] - sz) : u0 + fabs(uzs) * dir * (q[k][0] - X);
                        t[k][1] = (k == 0 || k == 1) ? 0.0 : 1.0;
                    }
                    if (side != 0 && fabs(q[1][0] - q[0][0]) < 1e-6 && fabs(q[2][0] - q[3][0]) < 1e-6) {
                        continue;       /* (no arm yet at the first piece's top) */
                    }
                    tw_quad(out, src->t->id, src->b->rgb, q, t, outn);
                }
            }
            o += w;
            y -= h;
            if (no < 62) {
                olo[no][0] = zlo - o; olo[no][1] = y;
                ohi[no][0] = zhi + o; ohi[no][1] = y;
                no++;
            }
        }
    }
    {
        /* the arms' ends at x = X, looking back toward -dir (they meet the ledge there) */
        const double en[3] = { -dir, 0.0, 0.0 };

        steps_end(out, bs, X, (const double (*)[2])olo, no, y, p[7], bh, 0.8125, bu, buz, p[4], en);
        steps_end(out, bs, X, (const double (*)[2])ohi, no, y, p[7], bh, 0.8125, bu, buz, p[4], en);
    }
}

/* A face's picture carried on over its plane: the u, v at a point (its place in the plane through the face). */
static int plane_uv(const RmTri *g, const double pt[3], double uv[2])
{
    double e1[3], e2[3], r[3], m00, m01, m11, det, a1, a2, s, w;
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = g->p[1][k] - g->p[0][k];
        e2[k] = g->p[2][k] - g->p[0][k];
        r[k] = pt[k] - g->p[0][k];
    }
    m00 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
    m01 = e1[0] * e2[0] + e1[1] * e2[1] + e1[2] * e2[2];
    m11 = e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2];
    det = m00 * m11 - m01 * m01;
    if (fabs(det) < 1e-9) {
        return 0;
    }
    a1 = r[0] * e1[0] + r[1] * e1[1] + r[2] * e1[2];
    a2 = r[0] * e2[0] + r[1] * e2[1] + r[2] * e2[2];
    s = (a1 * m11 - a2 * m01) / det;
    w = (a2 * m00 - a1 * m01) / det;
    uv[0] = g->uv[0][0] + s * (g->uv[1][0] - g->uv[0][0]) + w * (g->uv[2][0] - g->uv[0][0]);
    uv[1] = g->uv[0][1] + s * (g->uv[1][1] - g->uv[0][1]) + w * (g->uv[2][1] - g->uv[0][1]);
    return 1;
}

/* `bankdown=BX:BY:BZ:CX:CY:CZ` (see the list at the top). */
void tower_bankdown(const Tower *tw, const double v[6])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *bank = NULL, *cliff = NULL;
    double ua, up;
    unsigned i, j;
    int k, q, a, b;

    if (!face_at(f, nf, v[0], v[1], v[2], &bank, &ua, &up) || !face_at(f, nf, v[3], v[4], v[5], &cliff, &ua, &up)
        || bank->b->tex == cliff->b->tex) {
        return;
    }
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t, *g = NULL;
        double best = 1e30, p[3][3], uv[3][2];

        if (f[i].b->tex != cliff->b->tex) {
            continue;
        }
        /* the bank face touching it (a corner in common), the nearest of those */
        for (j = 0; j < nf; j++) {
            int touch = 0;
            double dist = 0.0;

            if (f[j].b->tex != bank->b->tex) {
                continue;
            }
            for (a = 0; a < 3 && !touch; a++) {
                for (b = 0; b < 3 && !touch; b++) {
                    touch = fabs(t->p[a][0] - f[j].t->p[b][0]) < 0.05 && fabs(t->p[a][1] - f[j].t->p[b][1]) < 0.05
                            && fabs(t->p[a][2] - f[j].t->p[b][2]) < 0.05;
                }
            }
            if (!touch) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                const double c = (t->p[0][k] + t->p[1][k] + t->p[2][k] - f[j].t->p[0][k] - f[j].t->p[1][k] - f[j].t->p[2][k]) / 3.0;

                dist += c * c;
            }
            if (dist < best) {
                best = dist;
                g = f[j].t;
            }
        }
        if (g == NULL) {
            continue;
        }
        for (q = 0; q < 3; q++) {
            const int s = q == 0 ? 0 : 3 - q;       /* (corners the other way round: it looks inland) */

            for (k = 0; k < 3; k++) {
                p[q][k] = t->p[s][k];
            }
            if (!plane_uv(g, p[q], uv[q])) {
                break;
            }
        }
        if (q < 3) {
            continue;
        }
        rm_tri(out, g->id, -1, 1, g->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        out->tri[out->ntri - 1].lit = 1;
    }
}

/* `backof=X:Y:Z` (see the list at the top). */
void tower_backof(const Tower *tw, const double v[3])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *pick = NULL;
    double ua, up;
    unsigned i;
    int q, k;

    if (!face_at(f, nf, v[0], v[1], v[2], &pick, &ua, &up)) {
        return;
    }
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double p[3][3], uv[3][2];

        if (f[i].b->tex != pick->b->tex) {
            continue;
        }
        for (q = 0; q < 3; q++) {
            const int s = q == 0 ? 0 : 3 - q;       /* (corners the other way round: its other side) */

            for (k = 0; k < 3; k++) {
                p[q][k] = t->p[s][k];
            }
            uv[q][0] = t->uv[s][0];
            uv[q][1] = t->uv[s][1];
        }
        rm_tri(out, t->id, -1, 1, t->rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 0, 0);
        out->tri[out->ntri - 1].lit = 1;
    }
}
