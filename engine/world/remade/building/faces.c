/*
 * engine/world/remade/building/faces.c -- a building's triangles: what a ray meets, what covers a
 * point, the picture at a place of one.
 */

#include <math.h>
#include <string.h>

#include "building.h"

void bld_tri_normal(Tr *t)
{
    double e1[3], e2[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = t->p[1][k] - t->p[0][k];
        e2[k] = t->p[2][k] - t->p[0][k];
    }
    rm_cross(e1, e2, t->n);
    rm_norm(t->n);
}

/* Where the ray from o along d (a unit vector) meets the triangle: the distance, or -1. */
double bld_ray_hit(const Tr *t, const double o[3], const double d[3])
{
    double e1[3], e2[3], h[3], s[3], q[3], a, f, u, v, dist;
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = t->p[1][k] - t->p[0][k];
        e2[k] = t->p[2][k] - t->p[0][k];
        s[k] = o[k] - t->p[0][k];
    }
    rm_cross(d, e2, h);
    a = rm_dot(e1, h);
    if (fabs(a) < 1e-9) {
        return -1.0;
    }
    f = 1.0 / a;
    u = f * rm_dot(s, h);
    if (u < -1e-6 || u > 1.0 + 1e-6) {
        return -1.0;
    }
    rm_cross(s, e1, q);
    v = f * rm_dot(d, q);
    if (v < -1e-6 || u + v > 1.0 + 1e-6) {
        return -1.0;
    }
    dist = f * rm_dot(e2, q);
    return dist > 1e-6 ? dist : -1.0;
}

/* Does a triangle that looks the way of `n` cover the point c (lying in its plane, to a quarter unit)? */
int bld_covered(const Tr *tr, unsigned nt, const double c[3], const double n[3])
{
    unsigned j;
    int x;

    for (j = 0; j < nt; j++) {
        double f1[3], f2[3], d[3], den, w1, w2;

        if (rm_dot(n, tr[j].n) <= 0.9) {
            continue;
        }
        for (x = 0; x < 3; x++) {
            f1[x] = tr[j].p[1][x] - tr[j].p[0][x];
            f2[x] = tr[j].p[2][x] - tr[j].p[0][x];
            d[x] = c[x] - tr[j].p[0][x];
        }
        if (fabs(rm_dot(d, tr[j].n)) >= 0.6) {
            continue;
        }
        den = rm_dot(f1, f1) * rm_dot(f2, f2) - rm_dot(f1, f2) * rm_dot(f1, f2);
        if (fabs(den) <= 1e-9) {
            continue;
        }
        w1 = (rm_dot(d, f1) * rm_dot(f2, f2) - rm_dot(d, f2) * rm_dot(f1, f2)) / den;
        w2 = (rm_dot(d, f2) * rm_dot(f1, f1) - rm_dot(d, f1) * rm_dot(f1, f2)) / den;
        if (1.0 - w1 - w2 >= -0.02 && w1 >= -0.02 && w2 >= -0.02) {
            return 1;
        }
    }
    return 0;
}

/* A wall's pixel at the point (x, y, z) on triangle t: its texture's pixel there (by the corners' weights) in
 * the triangle's own colour, or the colour alone without a texture.  0 at a hole of a cut-out picture. */
int bld_wall_px(const Tr *t, const RmTex *tex, unsigned ntex, double x, double y, double z, unsigned char *out4)
{
    const RmTex *st = t->bt->tex >= 0 && (unsigned)t->bt->tex < ntex && tex[t->bt->tex].rgba != NULL ? &tex[t->bt->tex] : NULL;
    double f1[3], f2[3], dd[3], hp[3] = { x, y, z }, den, w1, w2, su, sv;
    const unsigned char *sp;
    int sx, sy, k;

    if (st == NULL) {
        if (out4 != NULL) {
            out4[0] = t->rgb[0]; out4[1] = t->rgb[1]; out4[2] = t->rgb[2]; out4[3] = 255;
        }
        return 1;
    }
    for (k = 0; k < 3; k++) {
        f1[k] = t->p[1][k] - t->p[0][k];
        f2[k] = t->p[2][k] - t->p[0][k];
        dd[k] = hp[k] - t->p[0][k];
    }
    den = rm_dot(f1, f1) * rm_dot(f2, f2) - rm_dot(f1, f2) * rm_dot(f1, f2);
    if (fabs(den) < 1e-12) {
        return 0;
    }
    w1 = (rm_dot(dd, f1) * rm_dot(f2, f2) - rm_dot(dd, f2) * rm_dot(f1, f2)) / den;
    w2 = (rm_dot(dd, f2) * rm_dot(f1, f1) - rm_dot(dd, f1) * rm_dot(f1, f2)) / den;
    su = t->uv[0][0] + w1 * ((double)t->uv[1][0] - t->uv[0][0]) + w2 * ((double)t->uv[2][0] - t->uv[0][0]);
    sv = t->uv[0][1] + w1 * ((double)t->uv[1][1] - t->uv[0][1]) + w2 * ((double)t->uv[2][1] - t->uv[0][1]);
    sx = (int)floor(su * st->w);
    sy = (int)floor(sv * st->h);
    sx = ((sx % st->w) + st->w) % st->w;
    sy = ((sy % st->h) + st->h) % st->h;
    sp = st->rgba + ((size_t)sy * st->w + (size_t)sx) * 4u;
    if (sp[3] < 128) {
        return 0;
    }
    if (out4 != NULL) {
        for (k = 0; k < 3; k++) {
            out4[k] = (unsigned char)((unsigned)sp[k] * t->rgb[k] / 255u);
        }
        out4[3] = 255;
    }
    return 1;
}

/* The nearest roof (a slope) along the ray from o along d, a unit vector, past a twentieth of a unit: the
 * distance, or -1.  Triangle `skip` is not looked at. */
double bld_roof_hit(const Tr *tr, unsigned n, unsigned skip, const double o[3], const double d[3], double far)
{
    double best = -1.0;
    unsigned i;

    for (i = 0; i < n; i++) {
        double hd;

        if (i == skip || !(tr[i].n[1] > 0.25 && tr[i].n[1] < 0.98)) {
            continue;
        }
        hd = bld_ray_hit(&tr[i], o, d);
        if (hd > 0.05 && hd < far && (best < 0.0 || hd < best)) {
            best = hd;
        }
    }
    return best;
}
