/*
 * engine/world/remade/tower/bands.c -- a room's bands of wallpaper, its ledges, doorways and
 * decals.
 */

#include "tower.h"

/* `lid=SX:SZ:Y:X0:X1:Z0:Z1+..`: a level face at height Y looking up, from x X0 to X1 and z Z0 to Z1, in the picture
 * of the model's own level face at height Y that holds (SX, SZ): the top of a skirting or a ledge carried on where
 * a new wall sets one. */
void tower_lid(const Tower *tw, const double d[7])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *src = NULL;
    double m[2][3];
    unsigned i;
    int j, k;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double den, w0, w1;
        int at = 1;

        if (f[i].n[1] < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][1] - d[2]) < 0.1;
        }
        den = ((double)t->p[1][2] - t->p[2][2]) * ((double)t->p[0][0] - t->p[2][0])
              + ((double)t->p[2][0] - t->p[1][0]) * ((double)t->p[0][2] - t->p[2][2]);
        if (!at || fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][2] - t->p[2][2]) * (d[0] - t->p[2][0]) + ((double)t->p[2][0] - t->p[1][0]) * (d[1] - t->p[2][2])) / den;
        w1 = (((double)t->p[2][2] - t->p[0][2]) * (d[0] - t->p[2][0]) + ((double)t->p[0][0] - t->p[2][0]) * (d[1] - t->p[2][2])) / den;
        if (w0 >= -1e-3 && w1 >= -1e-3 && 1.0 - w0 - w1 >= -1e-3) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    {
        const RmTri *t = src->t;
        const double x0 = t->p[0][0], z0 = t->p[0][2];
        const double x1 = t->p[1][0] - x0, z1 = t->p[1][2] - z0, x2 = t->p[2][0] - x0, z2 = t->p[2][2] - z0;
        const double det = x1 * z2 - x2 * z1;

        if (fabs(det) < 1e-9) {
            return;
        }
        for (k = 0; k < 2; k++) {
            const double d1 = (double)t->uv[1][k] - t->uv[0][k], d2 = (double)t->uv[2][k] - t->uv[0][k];

            m[k][0] = (d1 * z2 - d2 * z1) / det;
            m[k][1] = (d2 * x1 - d1 * x2) / det;
            m[k][2] = t->uv[0][k] - m[k][0] * x0 - m[k][1] * z0;
        }
    }
    {
        double q[4][3], uv[4][2];
        const double xs[4] = { d[3], d[4], d[4], d[3] }, zs[4] = { d[5], d[5], d[6], d[6] };
        unsigned first = out->ntri, ti;

        for (j = 0; j < 4; j++) {
            q[j][0] = xs[j];
            q[j][1] = d[2];
            q[j][2] = zs[j];
            uv[j][0] = m[0][0] * xs[j] + m[0][1] * zs[j] + m[0][2];
            uv[j][1] = m[1][0] * xs[j] + m[1][1] * zs[j] + m[1][2];
        }
        /* (looking up: x then z round is clockwise seen from above) */
        rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
        rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
        for (ti = first; ti < out->ntri; ti++) {
            double e1[3], e2[3], n[3];

            for (k = 0; k < 3; k++) {
                e1[k] = out->tri[ti].p[1][k] - out->tri[ti].p[0][k];
                e2[k] = out->tri[ti].p[2][k] - out->tri[ti].p[0][k];
            }
            rm_cross(e1, e2, n);
            if (n[1] < 0.0) {           /* (wound the wrong way: turn it) */
                float tp[3], tu[2];

                memcpy(tp, out->tri[ti].p[1], sizeof tp);
                memcpy(out->tri[ti].p[1], out->tri[ti].p[2], sizeof tp);
                memcpy(out->tri[ti].p[2], tp, sizeof tp);
                memcpy(tu, out->tri[ti].uv[1], sizeof tu);
                memcpy(out->tri[ti].uv[1], out->tri[ti].uv[2], sizeof tu);
                memcpy(out->tri[ti].uv[2], tu, sizeof tu);
                out->tri[ti].n[0] = -out->tri[ti].n[0];
                out->tri[ti].n[1] = -out->tri[ti].n[1];
                out->tri[ti].n[2] = -out->tri[ti].n[2];
            }
            out->tri[ti].lit = 1;
        }
    }
}

/* `bandx=SX:SZ:SY:X:Z0:Z1:Y0:Y1:DIR[:XTOP[:YEND]]+..`: a band of a wall at x = X looking along DIR (-1 west, 1 east), from z Z0 to Z1
 * and y Y0 to Y1, in the picture of the model's own upright face at x = SX that holds (SZ, SY) carried on by (z, y): an
 * east or west wall the field never needed, in its opposite wall's bands.  `:XTOP` after: its top edge at x = XTOP
 * (a molding's slanted face).  `:YEND` after that: the top's height at Z1 (Y1 is its height at Z0): the side of a ramp,
 * a triangle when YEND is Y0.  `:SHADE` after that (0 to 1): the band's colour times SHADE, for a passage's side wall
 * that runs into the dark in steps, as the mat under it fades. */
void tower_bandx(const Tower *tw, const double v[12])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double d[11] = { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], v[8], tw->got > 9 ? v[9] : v[3],
                           tw->got > 10 ? v[10] : v[7] };
    const double dark = v[11] < 0.0 || v[11] > 1.0 ? 1.0 : v[11];
    const Ft *src = NULL;
    double m[2][3];
    unsigned i;
    int j, k;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double den, w0, w1;
        int at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - d[0]) < 0.1;
        }
        den = ((double)t->p[1][1] - t->p[2][1]) * ((double)t->p[0][2] - t->p[2][2])
              + ((double)t->p[2][2] - t->p[1][2]) * ((double)t->p[0][1] - t->p[2][1]);
        if (!at || fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][1] - t->p[2][1]) * (d[1] - t->p[2][2]) + ((double)t->p[2][2] - t->p[1][2]) * (d[2] - t->p[2][1])) / den;
        w1 = (((double)t->p[2][1] - t->p[0][1]) * (d[1] - t->p[2][2]) + ((double)t->p[0][2] - t->p[2][2]) * (d[2] - t->p[2][1])) / den;
        if (w0 >= -1e-3 && w1 >= -1e-3 && 1.0 - w0 - w1 >= -1e-3) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    {
        const RmTri *t = src->t;
        const double z0 = t->p[0][2], y0 = t->p[0][1];
        const double z1 = t->p[1][2] - z0, y1 = t->p[1][1] - y0, z2 = t->p[2][2] - z0, y2 = t->p[2][1] - y0;
        const double det = z1 * y2 - z2 * y1;

        if (fabs(det) < 1e-9) {
            return;
        }
        for (k = 0; k < 2; k++) {
            const double d1 = (double)t->uv[1][k] - t->uv[0][k], d2 = (double)t->uv[2][k] - t->uv[0][k];

            m[k][0] = (d1 * y2 - d2 * y1) / det;
            m[k][1] = (d2 * z1 - d1 * z2) / det;
            m[k][2] = t->uv[0][k] - m[k][0] * z0 - m[k][1] * y0;
        }
    }
    {
        const double outn[3] = { d[8] < 0.0 ? -1.0 : 1.0, 0, 0 };
        double q[4][3], uv[4][2], e1[3], e2[3], n[3];
        const double zs[4] = { d[4], d[5], d[5], d[4] }, ys[4] = { d[6], d[6], d[10], d[7] };
        const unsigned first = out->ntri;

        for (j = 0; j < 4; j++) {
            q[j][0] = j >= 2 ? d[9] : d[3];             /* (XTOP: the top edge at another x, a leaning band) */
            q[j][1] = ys[j];
            q[j][2] = zs[j];
            uv[j][0] = m[0][0] * zs[j] + m[0][1] * ys[j] + m[0][2];
            uv[j][1] = m[1][0] * zs[j] + m[1][1] * ys[j] + m[1][2];
        }
        for (k = 0; k < 3; k++) {
            e1[k] = q[1][k] - q[0][k];
            e2[k] = q[3][k] - q[0][k];      /* (the upright at Z0: whole whatever the top does at Z1) */
        }
        rm_cross(e1, e2, n);
        if (rm_dot(n, outn) >= 0.0) {
            if (fabs(d[10] - d[6]) > 1e-6) {
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
            }
            rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
        } else {
            if (fabs(d[10] - d[6]) > 1e-6) {
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
            }
            rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
        }
        tw_lit_as(out, first, src->t);     /* (the source wall's own light) */
        if (dark < 1.0) {
            /* (`:SHADE` after YEND: the band that much darker, a passage's wall running into the dark) */
            unsigned ti;

            for (ti = first; ti < out->ntri; ti++) {
                for (k = 0; k < 3; k++) {
                    out->tri[ti].rgb[k] = (unsigned char)(out->tri[ti].rgb[k] * dark + 0.5);
                }
            }
        }
    }
}

/* A black face of four corners looking along `outn`, in a small black picture of the output's own (a model's own
 * picture cannot be trusted for it: a pixel of it may be see-through, and the face would not draw).  Black whatever
 * the light (not lit), and one-sided, as the walls beside it.  Nothing is made when the output has no room for one more picture or no face to take its
 * material from. */
static void dark_quad(const Ft *f, unsigned nf, RmOut *out, const double q[4][3], const double outn[3])
{
    static const unsigned char white[3] = { 255, 255, 255 };
    static const double uv[2] = { 0.5, 0.5 };
    const unsigned first = out->ntri;
    double e1[3], e2[3], n[3];
    unsigned char *px;
    unsigned i;
    int k, tex;

    if (nf == 0 || out->ntex >= 8 || (px = (unsigned char *)malloc(4u * 4u * 4u)) == NULL) {
        return;
    }
    for (k = 0; k < 16; k++) {
        px[k * 4] = px[k * 4 + 1] = px[k * 4 + 2] = 0;
        px[k * 4 + 3] = 255;
    }
    tex = out->ntex;
    out->tex[tex].w = 4;
    out->tex[tex].h = 4;
    out->tex[tex].rgba = px;
    out->ntex++;
    for (k = 0; k < 3; k++) {
        e1[k] = q[1][k] - q[0][k];
        e2[k] = q[2][k] - q[0][k];
    }
    rm_cross(e1, e2, n);
    if (rm_dot(n, outn) >= 0.0) {
        rm_tri(out, f[0].t->id, tex, 1, white, q[0], q[1], q[2], uv, uv, uv, 0, 0);
        rm_tri(out, f[0].t->id, tex, 1, white, q[0], q[2], q[3], uv, uv, uv, 0, 0);
    } else {
        rm_tri(out, f[0].t->id, tex, 1, white, q[0], q[2], q[1], uv, uv, uv, 0, 0);
        rm_tri(out, f[0].t->id, tex, 1, white, q[0], q[3], q[2], uv, uv, uv, 0, 0);
    }
    for (i = first; i < out->ntri; i++) {
        out->tri[i].lit = 0;
    }
}

/* `darkz=X0:X1:Y0:Y1:Z+..`: a doorway in a room's new south wall, at z = Z from X0 to X1 and Y0 to Y1, closed by a
 * black panel looking north: the way out the field shows as a mat fading to black under no wall at all.  One-sided
 * as the walls beside it. */
void tower_darkz(const Tower *tw, const double d[5])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double outn[3] = { 0, 0, -1 };
    double q[4][3];
    int j;

    for (j = 0; j < 4; j++) {
        q[j][0] = j == 0 || j == 3 ? d[0] : d[1];
        q[j][1] = j < 2 ? d[2] : d[3];
        q[j][2] = d[4];
    }
    dark_quad(f, nf, out, (const double (*)[3])q, outn);
}

/* `darky=X0:X1:Z0:Z1:Y+..`: the ceiling of a doorway's passage, a black level face at height Y looking down, from X0
 * to X1 and Z0 to Z1 (with darkz at the passage's far end: the way out runs into the dark). */
void tower_darky(const Tower *tw, const double d[5])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double outn[3] = { 0, -1, 0 };
    double q[4][3];
    int j;

    for (j = 0; j < 4; j++) {
        q[j][0] = j == 0 || j == 3 ? d[0] : d[1];
        q[j][1] = d[4];
        q[j][2] = j < 2 ? d[2] : d[3];
    }
    dark_quad(f, nf, out, (const double (*)[3])q, outn);
}

/* `band=SX:SY:SZ:X0:X1:Z:YB0:YT0:YB1:YT1[:DY]+..`: a band of a wall at z = Z looking north (a room's inner side of its
 * south wall), from x = X0 to X1, its foot rising from YB0 to YB1 and its top from YT0 to YT1 along x (a band under a
 * sloped roof), in the picture of the model's own upright face at z = SZ that holds (SX, SY): each corner takes the
 * picture's place of the point (x, y) on that face, so a band of wallpaper, skirting or trim carries on at the heights
 * the room's corners set.  `bandw` (axis 0): the same in the picture of the model's own upright face at x = SX that holds
 * (SZ, SY), carried on along x as along that face's z: a band only the room's east and west walls have.  `:DY`: the
 * point (x, y) takes the picture's place of (x, y - DY) on that face (a row of windows set higher than the source's:
 * a glass wall the room's own window band repeated up it). */
void tower_band(const Tower *tw, const double d[11], int axis)
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const int h = axis == 2 ? 0 : 2;                        /* (the source face's own across) */
    const double sp = axis == 2 ? d[2] : d[0], sa = axis == 2 ? d[0] : d[2];
    const Ft *src = NULL;
    double m[2][3];
    unsigned i;
    int j, k;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double den, w0, w1;
        int at = 1;

        if (fabs(f[i].n[axis]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][axis] - sp) < 0.1;
        }
        den = ((double)t->p[1][1] - t->p[2][1]) * ((double)t->p[0][h] - t->p[2][h])
              + ((double)t->p[2][h] - t->p[1][h]) * ((double)t->p[0][1] - t->p[2][1]);
        if (!at || fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][1] - t->p[2][1]) * (sa - t->p[2][h]) + ((double)t->p[2][h] - t->p[1][h]) * (d[1] - t->p[2][1])) / den;
        w1 = (((double)t->p[2][1] - t->p[0][1]) * (sa - t->p[2][h]) + ((double)t->p[0][h] - t->p[2][h]) * (d[1] - t->p[2][1])) / den;
        if (w0 >= -1e-3 && w1 >= -1e-3 && 1.0 - w0 - w1 >= -1e-3) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    {
        /* the picture's place as a function of (x, y) on the source face */
        const RmTri *t = src->t;
        const double x0 = t->p[0][h], y0 = t->p[0][1];
        const double x1 = t->p[1][h] - x0, y1 = t->p[1][1] - y0, x2 = t->p[2][h] - x0, y2 = t->p[2][1] - y0;
        const double det = x1 * y2 - x2 * y1;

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
    {
        const double outn[3] = { 0, 0, -1 };
        double q[4][3], uv[4][2];
        const double xs[4] = { d[3], d[4], d[4], d[3] };
        const double ys[4] = { d[6], d[8], d[9], d[7] };

        for (j = 0; j < 4; j++) {
            q[j][0] = xs[j];
            q[j][1] = ys[j];
            q[j][2] = d[5];
            uv[j][0] = m[0][0] * xs[j] + m[0][1] * (ys[j] - d[10]) + m[0][2];
            uv[j][1] = m[1][0] * xs[j] + m[1][1] * (ys[j] - d[10]) + m[1][2];
        }
        {
            /* (one-sided: a camera behind the wall, outside the room, sees through it as through the field's) */
            double e1[3], e2[3], n[3];
            const unsigned first = out->ntri;

            for (k = 0; k < 3; k++) {
                e1[k] = q[1][k] - q[0][k];
                e2[k] = q[2][k] - q[0][k];
            }
            rm_cross(e1, e2, n);
            if (rm_dot(n, outn) >= 0.0) {
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
            } else {
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
                rm_tri(out, src->t->id, -1, 1, src->t->rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
            }
            /* (the source wall's own light: a wall that looks away from the light keeps the room's brightness) */
            tw_lit_as(out, first, src->t);
        }
    }
}

/* `decal=SZ:SX:SY:X0:X1:Y0:Y1:TX:TY:Z+..`: a rectangle X0..X1, Y0..Y1 of the picture of the model's face that looks
 * south at z = SZ and holds (SX, SY), laid on the back at z = Z looking north, its middle at (TX, TY), the right way
 * round seen from behind: one of the house's own windows in a plain back wall. */
void tower_decal(const Tower *tw, const double d[10])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *src = NULL;
    double m[2][3];
    unsigned i;
    int j, k;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double den, w0, w1;
        int at = 1;

        if (f[i].n[2] < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][2] - d[0]) < 0.1;
        }
        den = ((double)t->p[1][1] - t->p[2][1]) * ((double)t->p[0][0] - t->p[2][0])
              + ((double)t->p[2][0] - t->p[1][0]) * ((double)t->p[0][1] - t->p[2][1]);
        if (!at || fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][1] - t->p[2][1]) * (d[1] - t->p[2][0]) + ((double)t->p[2][0] - t->p[1][0]) * (d[2] - t->p[2][1])) / den;
        w1 = (((double)t->p[2][1] - t->p[0][1]) * (d[1] - t->p[2][0]) + ((double)t->p[0][0] - t->p[2][0]) * (d[2] - t->p[2][1])) / den;
        if (w0 >= -1e-3 && w1 >= -1e-3 && 1.0 - w0 - w1 >= -1e-3) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    {
        const RmTri *t = src->t;
        const double x0 = t->p[0][0], y0 = t->p[0][1];
        const double x1 = t->p[1][0] - x0, y1 = t->p[1][1] - y0, x2 = t->p[2][0] - x0, y2 = t->p[2][1] - y0;
        const double det = x1 * y2 - x2 * y1;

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
    {
        const double outn[3] = { 0, 0, -1 };
        const double cx = (d[3] + d[4]) / 2.0, cy = (d[5] + d[6]) / 2.0;
        double q[4][3], uv[4][2];
        const double sx[4] = { d[3], d[4], d[4], d[3] }, sy[4] = { d[5], d[5], d[6], d[6] };

        for (j = 0; j < 4; j++) {
            /* (seen from behind x runs the other way: the picture's left at the back's high x) */
            q[j][0] = d[7] - (sx[j] - cx);
            q[j][1] = d[8] + (sy[j] - cy);
            q[j][2] = d[9];
            uv[j][0] = m[0][0] * sx[j] + m[0][1] * sy[j] + m[0][2];
            uv[j][1] = m[1][0] * sx[j] + m[1][1] * sy[j] + m[1][2];
        }
        tw_quad(out, src->t->id, src->t->rgb, q, uv, outn);
    }
}
