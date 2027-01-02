/*
 * engine/world/remade/tower/geometry.c -- what the settings' functions share: a face's
 * normal, light and picture, a point on the model's faces.
 */

#include "tower.h"

void tw_normal_of(const RmTri *t, double n[3])
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = (double)t->p[1][k] - t->p[0][k];
        e2[k] = (double)t->p[2][k] - t->p[0][k];
    }
    rm_cross(e1, e2, n);
    if (rm_norm(n) <= 0.0) {
        n[0] = n[1] = n[2] = 0.0;
    }
}

/* The triangles from `first` on are lit as the model's face `src` is: lit, with its normal (a wall carried on in the
 * picture of another: the zone's light gives it the source's own colour, whichever way it looks). */
void tw_lit_as(RmOut *out, unsigned first, const RmTri *src)
{
    double n[3];
    unsigned ti;
    int k;

    tw_normal_of(src, n);
    for (ti = first; ti < out->ntri; ti++) {
        out->tri[ti].lit = 1;
        for (k = 0; k < 3; k++) {
            out->tri[ti].n[k] = (float)n[k];
        }
    }
}

/* Is the point on one of the model's faces that looks the same way (within `tol` of its plane)? */
int tw_on_face_tol(const Ft *f, unsigned nf, const double p[3], const double n[3], double tol)
{
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double d[3], e1[3], e2[3], w[3], c1[3], c2[3], c3[3], a0[3], a1[3], a2[3];
        int k;

        if (rm_dot(f[i].n, n) < 0.9) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            d[k] = p[k] - t->p[0][k];
        }
        if (fabs(rm_dot(d, f[i].n)) > tol) {
            continue;
        }
        /* (inside: the point is on the inner side of all three edges) */
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[1][k];
            w[k] = (double)t->p[0][k] - t->p[2][k];
            a0[k] = p[k] - t->p[0][k];
            a1[k] = p[k] - t->p[1][k];
            a2[k] = p[k] - t->p[2][k];
        }
        rm_cross(e1, a0, c1);
        rm_cross(e2, a1, c2);
        rm_cross(w, a2, c3);
        if (rm_dot(c1, f[i].n) >= -1e-3 && rm_dot(c2, f[i].n) >= -1e-3 && rm_dot(c3, f[i].n) >= -1e-3) {
            return 1;
        }
    }
    return 0;
}

/* within 0.1 of its plane */
int tw_on_face(const Ft *f, unsigned nf, const double p[3], const double n[3])
{
    return tw_on_face_tol(f, nf, p, n, 0.1);
}

int tw_map_of(const RmTri *t, Map *m)
{
    const double da1 = (double)t->p[1][2] - t->p[0][2], db1 = (double)t->p[1][1] - t->p[0][1];
    const double da2 = (double)t->p[2][2] - t->p[0][2], db2 = (double)t->p[2][1] - t->p[0][1];
    const double det = da1 * db2 - da2 * db1;
    const double du1 = (double)t->uv[1][0] - t->uv[0][0], du2 = (double)t->uv[2][0] - t->uv[0][0];
    const double dv1 = (double)t->uv[1][1] - t->uv[0][1], dv2 = (double)t->uv[2][1] - t->uv[0][1];

    if (fabs(det) < 1e-9) {
        return -1;
    }
    m->a0 = t->p[0][2];
    m->b0 = t->p[0][1];
    m->u0 = t->uv[0][0];
    m->v0 = t->uv[0][1];
    m->ua = (du1 * db2 - du2 * db1) / det;
    m->ub = (du2 * da1 - du1 * da2) / det;
    m->va = (dv1 * db2 - dv2 * db1) / det;
    m->vb = (dv2 * da1 - dv1 * da2) / det;
    return 0;
}

/* a new triangle cut to xlo <= x <= xhi (a copy that keeps one half of the back), as a fan; wholly outside, nothing */
void tw_emit_clipx(RmOut *out, unsigned id, int cull, const unsigned char rgb[3], const double p[3][3],
                       const double uv[3][2], double xlo, double xhi)
{
    double a[9][5], b[9][5];
    int n = 3, m, j, k, side;

    for (j = 0; j < 3; j++) {
        a[j][0] = p[j][0];
        a[j][1] = p[j][1];
        a[j][2] = p[j][2];
        a[j][3] = uv[j][0];
        a[j][4] = uv[j][1];
    }
    /* (Sutherland-Hodgman: x >= xlo, then x <= xhi) */
    for (side = 0; side < 2; side++) {
        const double lim = side == 0 ? xlo : xhi, sg = side == 0 ? 1.0 : -1.0;

        m = 0;
        for (j = 0; j < n; j++) {
            const double *u = a[j], *v = a[(j + 1) % n];
            const int uin = sg * (u[0] - lim) >= -1e-6, vin = sg * (v[0] - lim) >= -1e-6;

            if (uin) {
                memcpy(b[m++], u, sizeof b[0]);
            }
            if (uin != vin) {
                const double t = (lim - u[0]) / (v[0] - u[0]);

                for (k = 0; k < 5; k++) {
                    b[m][k] = u[k] + (v[k] - u[k]) * t;
                }
                m++;
            }
        }
        memcpy(a, b, sizeof a[0] * (size_t)m);
        n = m;
        if (n < 3) {
            return;
        }
    }
    for (j = 1; j + 1 < n; j++) {
        double pa[3], pb[3], pc[3], ua[2], ub[2], uc[2];

        for (k = 0; k < 3; k++) {
            pa[k] = a[0][k];
            pb[k] = a[j][k];
            pc[k] = a[j + 1][k];
        }
        ua[0] = a[0][3]; ua[1] = a[0][4];
        ub[0] = a[j][3]; ub[1] = a[j][4];
        uc[0] = a[j + 1][3]; uc[1] = a[j + 1][4];
        rm_tri(out, id, -1, cull, rgb, pa, pb, pc, ua, ub, uc, 0, 0);
    }
}

/* a four-cornered face drawn from both sides, lit by the game, its corners turned to look along `outn` */
void tw_quad(RmOut *o, unsigned src, const unsigned char rgb[3], const double p[4][3], const double t[4][2],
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

/* The triangles from `first` on are pieces of one copy of the model's face `src`, whose three corners the copy has at
 * `p` in the order (0, 2, 1) of the source's (mirrored: the other way round).  Each of their corners takes the
 * source's colour at its own place on the copy, between the source's three corner colours: the wall's shade runs
 * from corner to corner on the map's own face, and the copy's two triangles with one mean colour each showed the
 * quad's diagonal. */
void tw_corners_as(RmOut *out, unsigned first, const RmTri *src, const double p[3][3])
{
    const int from[3] = { 0, 2, 1 };        /* (the copy's corner j is the source's corner from[j]) */
    double v0[3], v1[3], d00, d01, d11, den;
    unsigned ti;
    int j, k;

    for (k = 0; k < 3; k++) {
        v0[k] = p[1][k] - p[0][k];
        v1[k] = p[2][k] - p[0][k];
    }
    d00 = rm_dot(v0, v0);
    d01 = rm_dot(v0, v1);
    d11 = rm_dot(v1, v1);
    den = d00 * d11 - d01 * d01;
    if (fabs(den) < 1e-12) {
        return;
    }
    for (ti = first; ti < out->ntri; ti++) {
        RmNew *t = &out->tri[ti];

        for (j = 0; j < 3; j++) {
            double v2[3], d20, d21, w[3];

            for (k = 0; k < 3; k++) {
                v2[k] = (double)t->p[j][k] - p[0][k];
            }
            d20 = rm_dot(v2, v0);
            d21 = rm_dot(v2, v1);
            w[1] = (d11 * d20 - d01 * d21) / den;
            w[2] = (d00 * d21 - d01 * d20) / den;
            w[0] = 1.0 - w[1] - w[2];
            for (k = 0; k < 3; k++) {
                double c = w[0] * src->crgb[from[0]][k] + w[1] * src->crgb[from[1]][k] + w[2] * src->crgb[from[2]][k];

                t->crgb[j][k] = (unsigned char)(c < 0.0 ? 0.0 : c > 255.0 ? 255.0 : c + 0.5);
            }
        }
        t->corners = 1;
    }
}
