/*
 * engine/world/remade/tower/walls.c -- a wall carried on round a back in its side's picture.
 */

#include "tower.h"

/* the texture place of the side at x = sx, at (z, y): from the side's own triangle there, among those over the heights
 * y0..y1 (a quad's two triangles may map the picture differently; one's mapping carried past its edge is wrong) */
static int side_uv(const Ft *f, unsigned nf, double sx, double z, double y, double y0, double y1, double uv[2])
{
    unsigned i;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double ylo = 1e30, yhi = -1e30, den, w0, w1, w2;
        int j, at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - sx) < 0.1;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        if (!at || ylo < y0 - 0.05 || yhi > y1 + 0.05) {
            continue;
        }
        den = ((double)t->p[1][1] - t->p[2][1]) * ((double)t->p[0][2] - t->p[2][2])
              + ((double)t->p[2][2] - t->p[1][2]) * ((double)t->p[0][1] - t->p[2][1]);
        if (fabs(den) < 1e-9) {
            continue;
        }
        w0 = (((double)t->p[1][1] - t->p[2][1]) * (z - t->p[2][2]) + ((double)t->p[2][2] - t->p[1][2]) * (y - t->p[2][1])) / den;
        w1 = (((double)t->p[2][1] - t->p[0][1]) * (z - t->p[2][2]) + ((double)t->p[0][2] - t->p[2][2]) * (y - t->p[2][1])) / den;
        w2 = 1.0 - w0 - w1;
        if (w0 >= -1e-3 && w1 >= -1e-3 && w2 >= -1e-3) {
            uv[0] = w0 * t->uv[0][0] + w1 * t->uv[1][0] + w2 * t->uv[2][0];
            uv[1] = w0 * t->uv[0][1] + w1 * t->uv[1][1] + w2 * t->uv[2][1];
            return 1;
        }
    }
    return 0;
}

/* the back wall over the heights y0..y1 in one side face's texture */
static void wall_strip(const Tower *tw, const Ft *sf, const double w[6], double zend,
                       double y0, double y1);

void tower_wall(const Tower *tw, const double w[6])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    double best = 1e30;
    unsigned i;

    /* how far back the side at x = SX reaches over the wall's heights (lower down it may reach further: a wing) */
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double ylo = 1e30, yhi = -1e30;
        int j, at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - w[0]) < 0.1;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        if (!at || yhi < w[4] + 0.5 || ylo > w[5] - 0.5) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            best = t->p[j][2] < best ? t->p[j][2] : best;
        }
    }
    /* each of its faces that reaches that far, band by band (a side made of bands, each in its own place of the
     * texture): the wall over that band's heights in that face's texture */
    for (i = 0; best < 1e29 && i < nf; i++) {
        const RmTri *t = f[i].t;
        double ylo = 1e30, yhi = -1e30, zlo = 1e30;
        int j, at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - w[0]) < 0.1;
            zlo = t->p[j][2] < zlo ? t->p[j][2] : zlo;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        ylo = ylo < w[4] ? w[4] : ylo;
        yhi = yhi > w[5] ? w[5] : yhi;
        if (!at || zlo > best + 0.2 || yhi - ylo < 0.05) {
            continue;
        }
        /* (the band's two triangles both reach back: one strip a band) */
        {
            unsigned q;
            int dup = 0;

            for (q = 0; q < i && !dup; q++) {
                double qlo = 1e30, qhi = -1e30, qz = 1e30;
                int at2 = 1;

                if (fabs(f[q].n[0]) < 0.9 || f[q].b->tex < 0) {
                    continue;
                }
                for (j = 0; j < 3; j++) {
                    at2 &= fabs(f[q].t->p[j][0] - w[0]) < 0.1;
                    qz = f[q].t->p[j][2] < qz ? f[q].t->p[j][2] : qz;
                    qlo = f[q].t->p[j][1] < qlo ? f[q].t->p[j][1] : qlo;
                    qhi = f[q].t->p[j][1] > qhi ? f[q].t->p[j][1] : qhi;
                }
                qlo = qlo < w[4] ? w[4] : qlo;
                qhi = qhi > w[5] ? w[5] : qhi;
                dup = at2 && qz <= best + 0.2 && fabs(qlo - ylo) < 0.05 && fabs(qhi - yhi) < 0.05;
            }
            if (!dup) {
                wall_strip(tw, &f[i], w, best, ylo, yhi);
            }
        }
    }
}

static void wall_strip(const Tower *tw, const Ft *sf, const double w[6], double zend,
                       double y0, double y1)
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double cw = tw->corner;
    Map m;

    if (tw_map_of(sf->t, &m) != 0) {
        return;
    }
    {
        const double outn[3] = { 0, 0, -1 };
        const double c = w[2] - w[1] > 3.0 * cw ? cw : (w[2] - w[1]) / 3.0;
        double p[4][3], t[4][2];
        int e;

        for (e = cw <= 0.0 ? 2 : 0; e < 3; e++) {
            /* (e 0, 1: the corner pieces at X1 and X0; e 2: the plain wall between) */
            const double xa = e == 0 ? w[2] : e == 1 ? w[1] : w[1] + c, xb = e == 0 ? w[2] - c : e == 1 ? w[1] + c : w[2] - c;
            unsigned q;

            p[0][0] = xa; p[0][1] = y0;
            p[1][0] = xb; p[1][1] = y0;
            p[2][0] = xb; p[2][1] = y1;
            p[3][0] = xa; p[3][1] = y1;
            for (q = 0; q < 4u; q++) {
                p[q][2] = w[3];
                /* (`corner=0`: the side's picture runs on along the wall, at its own scale: boards, their
                 * joints where the side has them) */
                const double zs = cw <= 0.0 ? zend + (p[q][0] - w[1]) : e < 2 ? zend + fabs(p[q][0] - xa) : zend + c - 0.3;
                const double ys = p[q][1] + (q < 2u ? 0.01 : -0.01);     /* (just inside the band) */

                if (!side_uv(f, nf, w[0], zs, ys, y0, y1, t[q])) {
                    map_at(&m, zs, p[q][1], t[q]);
                }
            }
            tw_quad(out, sf->t->id, tw->wall_lit ? sf->t->rgb : sf->b->rgb, p, t, outn);
            if (tw->wall_lit) {
                /* (its colour is the source face's as the map lit it: not lit again by the way the wall looks) */
                unsigned q2;

                for (q2 = out->ntri >= 2u ? out->ntri - 2u : 0u; q2 < out->ntri; q2++) {
                    out->tri[q2].lit = 0;
                }
            }
        }
    }
}

/* `panel=SX:SZ:SY:X0:X1:Z:Y0:Y1+..`: a back wall in one picture of the building: the face of the side at x = SX that
 * holds the point (SZ, SY) is the picture (its texture place, as wide as that face is long); the wall at z = Z from
 * X0 to X1 and Y0 to Y1 wears it again and again along, at the face's own width, the picture's full height over the
 * wall's (a storey's panel, stretched as the building stretches it per storey). */
void tower_panel(const Tower *tw, const double v[9])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double p[9] = { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], tw->got == 8 ? v[5] : v[8] };
    const RmTex *tex = tw->tex;
    const unsigned ntex = tw->ntex;
    const Ft *src = NULL;
    double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30, len = 0.0, x;
    unsigned i;
    int j;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double zlo = 1e30, zhi = -1e30, ylo = 1e30, yhi = -1e30;
        int at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - p[0]) < 1.5;
            zlo = t->p[j][2] < zlo ? t->p[j][2] : zlo;
            zhi = t->p[j][2] > zhi ? t->p[j][2] : zhi;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        if (at && p[1] >= zlo - 0.05 && p[1] <= zhi + 0.05 && p[2] >= ylo - 0.05 && p[2] <= yhi + 0.05) {
            src = &f[i];
            len = zhi - zlo;
        }
    }
    if (src == NULL || len < 0.5) {
        return;
    }
    for (j = 0; j < 3; j++) {
        u0 = src->t->uv[j][0] < u0 ? src->t->uv[j][0] : u0;
        u1 = src->t->uv[j][0] > u1 ? src->t->uv[j][0] : u1;
        v0 = src->t->uv[j][1] < v0 ? src->t->uv[j][1] : v0;
        v1 = src->t->uv[j][1] > v1 ? src->t->uv[j][1] : v1;
    }
    /* (a picture's see-through edge columns are not carried round: u0..u1 shrunk to the columns that are solid all
     * the way down) */
    if (src->b->tex >= 0 && (unsigned)src->b->tex < ntex && tex[src->b->tex].rgba != NULL) {
        const RmTex *tx = &tex[src->b->tex];
        const double fu0 = u0 - floor(u0);
        const int c0 = (int)floor(fu0 * tx->w), c1 = (int)ceil((fu0 + (u1 - u0)) * tx->w) - 1;
        const int r0 = (int)floor((v0 - floor(v0)) * tx->h), r1 = (int)ceil((v0 - floor(v0) + (v1 - v0)) * tx->h) - 1;
        int c, r, a = c0, z = c1;

        for (c = c0; c <= c1; c++) {
            int solid = 1;

            for (r = r0; r <= r1 && solid; r++) {
                solid = tx->rgba[(((size_t)(((r % tx->h) + tx->h) % tx->h)) * tx->w + (size_t)(((c % tx->w) + tx->w) % tx->w)) * 4u + 3u] > 127;
            }
            if (!solid && c == a) {
                a++;
            }
        }
        for (c = c1; c >= a; c--) {
            int solid = 1;

            for (r = r0; r <= r1 && solid; r++) {
                solid = tx->rgba[(((size_t)(((r % tx->h) + tx->h) % tx->h)) * tx->w + (size_t)(((c % tx->w) + tx->w) % tx->w)) * 4u + 3u] > 127;
            }
            if (solid) {
                break;
            }
            z--;
        }
        if (z >= a && (a > c0 || z < c1)) {
            u0 = floor(u0) + (double)a / tx->w + 0.5 / tx->w * 0.0;
            u1 = floor(u0) + (double)(z + 1) / tx->w;
        }
    }
    for (x = p[3]; x < p[4] - 0.05; x += len) {
        const double xe = x + len < p[4] ? x + len : p[4], ue = u0 + (u1 - u0) * (xe - x) / len;
        const double outn[3] = { 0, 0, -1 };
        double q[4][3], t[4][2];

        q[0][0] = x;  q[0][1] = p[6]; q[0][2] = p[5];
        q[1][0] = xe; q[1][1] = p[6]; q[1][2] = p[5];
        q[2][0] = xe; q[2][1] = p[7]; q[2][2] = p[8];   /* (p[8]: its top's depth, a wall that leans) */
        q[3][0] = x;  q[3][1] = p[7]; q[3][2] = p[8];
        /* (seen from behind, x runs right to left: the picture's start at the wall's high-x end of each piece) */
        t[0][0] = ue; t[0][1] = v1;
        t[1][0] = u0; t[1][1] = v1;
        t[2][0] = u0; t[2][1] = v0;
        t[3][0] = ue; t[3][1] = v0;
        tw_quad(out, src->t->id, tw->wall_lit ? src->t->rgb : src->b->rgb, q, t, outn);
        if (tw->wall_lit) {
            /* (the source face's colour as the map lit it: not lit again by the way the wall looks) */
            unsigned q2;

            for (q2 = out->ntri >= 2u ? out->ntri - 2u : 0u; q2 < out->ntri; q2++) {
                out->tri[q2].lit = 0;
            }
        }
    }
}

/* `panelx=SX:SZ:SY:X:Z0:Z1:Y0:Y1:DIR+..`: an end wall at x = X (looking along DIR: -1 west, 1 east) from Z0 to Z1 and
 * Y0 to Y1, in the picture of the face at x = SX (within 1.5: a leaning side) that holds (SZ, SY): a band's open end,
 * capped as its other end is. */
void tower_panelx(const Tower *tw, const double p[9])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *src = NULL;
    double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30;
    unsigned i;
    int j;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double zlo = 1e30, zhi = -1e30, ylo = 1e30, yhi = -1e30;
        int at = 1;

        if (fabs(f[i].n[0]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][0] - p[0]) < 1.5;
            zlo = t->p[j][2] < zlo ? t->p[j][2] : zlo;
            zhi = t->p[j][2] > zhi ? t->p[j][2] : zhi;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        if (at && p[1] >= zlo - 0.05 && p[1] <= zhi + 0.05 && p[2] >= ylo - 0.05 && p[2] <= yhi + 0.05) {
            src = &f[i];
        }
    }
    if (src == NULL) {
        return;
    }
    for (j = 0; j < 3; j++) {
        u0 = src->t->uv[j][0] < u0 ? src->t->uv[j][0] : u0;
        u1 = src->t->uv[j][0] > u1 ? src->t->uv[j][0] : u1;
        v0 = src->t->uv[j][1] < v0 ? src->t->uv[j][1] : v0;
        v1 = src->t->uv[j][1] > v1 ? src->t->uv[j][1] : v1;
    }
    {
        const double outn[3] = { p[8] < 0.0 ? -1.0 : 1.0, 0, 0 };
        const double um = u0 + (u1 - u0) * 0.5, uw = (u1 - u0) * 0.15;   /* (a narrow middle column: an end is short) */
        double q[4][3], t[4][2];

        q[0][0] = p[3]; q[0][1] = p[6]; q[0][2] = p[4];
        q[1][0] = p[3]; q[1][1] = p[6]; q[1][2] = p[5];
        q[2][0] = p[3]; q[2][1] = p[7]; q[2][2] = p[5];
        q[3][0] = p[3]; q[3][1] = p[7]; q[3][2] = p[4];
        t[0][0] = um - uw; t[0][1] = v1;
        t[1][0] = um + uw; t[1][1] = v1;
        t[2][0] = um + uw; t[2][1] = v0;
        t[3][0] = um - uw; t[3][1] = v0;
        tw_quad(out, src->t->id, src->b->rgb, q, t, outn);
    }
}

/* `panelz=SZ:SX:SY:X0:X1:Z:Y0:Y1+..`: as `panel`, the picture taken from a face of the front (looking along z, at
 * z = SZ, holding (SX, SY)): a back in the front's own wall at the front's own scale, without its door, piece by piece
 * as wide as the front's pieces. */
void tower_panelz(const Tower *tw, const double v[11])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const double p[11] = { v[0], v[1], v[2], v[3], v[4], v[5], v[6], v[7], tw->got == 8 ? v[5] : v[8], v[9], v[10] };
    const Ft *src = NULL;
    double u0 = 1e30, u1 = -1e30, v0 = 1e30, v1 = -1e30, len = 0.0, x;
    unsigned i;
    int j;

    for (i = 0; i < nf && src == NULL; i++) {
        const RmTri *t = f[i].t;
        double xlo = 1e30, xhi = -1e30, ylo = 1e30, yhi = -1e30;
        int at = 1;

        if (fabs(f[i].n[2]) < 0.9 || f[i].b->tex < 0) {
            continue;
        }
        for (j = 0; j < 3; j++) {
            at &= fabs(t->p[j][2] - p[0]) < 2.1;   /* (a front panel may lean back a little) */
            xlo = t->p[j][0] < xlo ? t->p[j][0] : xlo;
            xhi = t->p[j][0] > xhi ? t->p[j][0] : xhi;
            ylo = t->p[j][1] < ylo ? t->p[j][1] : ylo;
            yhi = t->p[j][1] > yhi ? t->p[j][1] : yhi;
        }
        if (at && p[1] >= xlo - 0.05 && p[1] <= xhi + 0.05 && p[2] >= ylo - 0.05 && p[2] <= yhi + 0.05) {
            src = &f[i];
            len = xhi - xlo;
        }
    }
    if (src == NULL || len < 0.5) {
        return;
    }
    for (j = 0; j < 3; j++) {
        u0 = src->t->uv[j][0] < u0 ? src->t->uv[j][0] : u0;
        u1 = src->t->uv[j][0] > u1 ? src->t->uv[j][0] : u1;
        v0 = src->t->uv[j][1] < v0 ? src->t->uv[j][1] : v0;
        v1 = src->t->uv[j][1] > v1 ? src->t->uv[j][1] : v1;
    }
    /* (p[9]..p[10]: only that part of the picture across, as a fraction: a plain stretch of a panel) */
    if (p[10] > p[9]) {
        const double a0 = u0 + (u1 - u0) * p[9], a1 = u0 + (u1 - u0) * p[10];

        len *= p[10] - p[9];
        u0 = a0;
        u1 = a1;
    }
    for (x = p[3]; x < p[4] - 0.05; x += len) {
        const double xe = x + len < p[4] ? x + len : p[4], ue = u0 + (u1 - u0) * (xe - x) / len;
        const double outn[3] = { 0, 0, -1 };
        double q[4][3], t[4][2];

        q[0][0] = x;  q[0][1] = p[6]; q[0][2] = p[5];
        q[1][0] = xe; q[1][1] = p[6]; q[1][2] = p[5];
        q[2][0] = xe; q[2][1] = p[7]; q[2][2] = p[8];   /* (p[8]: its top's depth, a wall that leans) */
        q[3][0] = x;  q[3][1] = p[7]; q[3][2] = p[8];
        t[0][0] = ue; t[0][1] = v1;
        t[1][0] = u0; t[1][1] = v1;
        t[2][0] = u0; t[2][1] = v0;
        t[3][0] = ue; t[3][1] = v0;
        tw_quad(out, src->t->id, src->b->rgb, q, t, outn);
    }
}
