/*
 * engine/world/remade/tower/room.c -- the walls of a room's open edges.
 */

#include "tower.h"

/* The mostly-level test of a draw: more of its area in faces that look up or down than upright (a floor's draw). */
int tw_draw_is_floor(const Ft *f, unsigned nf, const RmBatch *b)
{
    double lv = 0.0, up = 0.0;
    unsigned i;

    for (i = 0; i < nf; i++) {
        double e1[3], e2[3], cr[3], area;
        int k;

        if (f[i].b != b) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)f[i].t->p[1][k] - f[i].t->p[0][k];
            e2[k] = (double)f[i].t->p[2][k] - f[i].t->p[0][k];
        }
        rm_cross(e1, e2, cr);
        area = rm_norm(cr);
        if (fabs(f[i].n[1]) > 0.7) {
            lv += area;
        } else {
            up += area;
        }
    }
    return lv > up;
}

/* Is there a face that is not upright (a floor, a step, a slope) over the point (x, z), from y0 + 0.5 down to y0 - 12?
 * (deeper: a drop out of the room, a trench the field shows dark, walled at its rim) */
static int floor_under(const Ft *f, unsigned nf, double x, double z, double y0)
{
    unsigned j;

    for (j = 0; j < nf; j++) {
        const RmTri *v = f[j].t;
        double e1x, e1z, e2x, e2z, den, u, w, my;

        if (fabs(f[j].n[1]) < 0.2) {
            continue;
        }
        my = ((double)v->p[0][1] + v->p[1][1] + v->p[2][1]) / 3.0;
        if (my > y0 + 0.5 || my < y0 - 12.0) {
            continue;
        }
        e1x = (double)v->p[1][0] - v->p[0][0]; e1z = (double)v->p[1][2] - v->p[0][2];
        e2x = (double)v->p[2][0] - v->p[0][0]; e2z = (double)v->p[2][2] - v->p[0][2];
        den = e1x * e2z - e2x * e1z;
        if (fabs(den) < 1e-9) {
            continue;
        }
        u = ((x - v->p[0][0]) * e2z - e2x * (z - v->p[0][2])) / den;
        w = (e1x * (z - v->p[0][2]) - (x - v->p[0][0]) * e1z) / den;
        if (u >= -0.001 && w >= -0.001 && u + w <= 1.001) {
            return 1;
        }
    }
    return 0;
}

/* The floor again at its own height (a face that looks up within a unit of y0) 16 to 64 units out from mid against
 * `in`: the edge is a hole's rim (a stairwell), not the room's end. */
static int floor_far(const Ft *f, unsigned nf, const double mid[3], const double in[3], double y0)
{
    unsigned j;
    int step;

    for (step = 2; step <= 8; step++) {
        const double x = mid[0] - in[0] * 8.0 * step, z = mid[2] - in[2] * 8.0 * step;

        for (j = 0; j < nf; j++) {
            const RmTri *v = f[j].t;
            double e1x, e1z, e2x, e2z, den, u, w, my;

            if (f[j].n[1] < 0.9) {
                continue;
            }
            my = ((double)v->p[0][1] + v->p[1][1] + v->p[2][1]) / 3.0;
            if (fabs(my - y0) > 1.0) {
                continue;
            }
            e1x = (double)v->p[1][0] - v->p[0][0]; e1z = (double)v->p[1][2] - v->p[0][2];
            e2x = (double)v->p[2][0] - v->p[0][0]; e2z = (double)v->p[2][2] - v->p[0][2];
            den = e1x * e2z - e2x * e1z;
            if (fabs(den) < 1e-9) {
                continue;
            }
            u = ((x - v->p[0][0]) * e2z - e2x * (z - v->p[0][2])) / den;
            w = (e1x * (z - v->p[0][2]) - (x - v->p[0][0]) * e1z) / den;
            if (u >= -0.001 && w >= -0.001 && u + w <= 1.001) {
                return 1;
            }
        }
    }
    return 0;
}

/* The upright area of draw b (faces within 0.2 of level excluded). */
static double draw_upright(const Ft *f, unsigned nf, const RmBatch *b)
{
    double tot = 0.0;
    unsigned j;

    for (j = 0; j < nf; j++) {
        double e1[3], e2[3], cr[3];
        int k;

        if (f[j].b != b || fabs(f[j].n[1]) > 0.2) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)f[j].t->p[1][k] - f[j].t->p[0][k];
            e2[k] = (double)f[j].t->p[2][k] - f[j].t->p[0][k];
        }
        rm_cross(e1, e2, cr);
        tot += rm_norm(cr);
    }
    return tot;
}

/* The room's wall nearest the point mid: a lit, textured upright face of a draw that is not a floor's, covering the
 * height ym with a picture that changes with height (the wall's band, not its skirting), whose middle is nearest;
 * NULL: none. */
const Ft *tw_near_wall(const Ft *f, unsigned nf, const double mid[3], double ym)
{
    const Ft *best = NULL;
    const RmBatch *asked = NULL;        /* (the draw looked at last: its faces come one after another) */
    double bd = 1e30, most = 0.0;
    unsigned i;
    int mixed, of_walls = 0;

    /* (the largest upright draw that is not a floor's: the room's walls) */
    for (i = 0; i < nf; i++) {
        if (f[i].b == asked) {
            continue;
        }
        asked = f[i].b;
        if (f[i].b->tex >= 0 && !tw_draw_is_floor(f, nf, f[i].b)) {
            const double u = draw_upright(f, nf, f[i].b);

            most = u > most ? u : most;
        }
    }
    /* (first the walls of a wall draw; where none stands at that height, the walls of a draw that holds floors too:
     * a brick band drawn with the wall tops and a pool's bed) */
    asked = NULL;
    for (mixed = 0; mixed < 2 && best == NULL; mixed++)
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        const unsigned char *c = t->rgb;
        const double ylo = fmin(fmin(t->p[0][1], t->p[1][1]), t->p[2][1]), yhi = fmax(fmax(t->p[0][1], t->p[1][1]), t->p[2][1]);
        const double vlo = fmin(fmin(t->uv[0][1], t->uv[1][1]), t->uv[2][1]), vhi = fmax(fmax(t->uv[0][1], t->uv[1][1]), t->uv[2][1]);
        double d = 0.0;
        int k;

        if (c[0] + c[1] + c[2] < 24 || f[i].b->tex < 0 || fabs(f[i].n[1]) > 0.2) {
            continue;
        }
        if (ylo > ym || yhi < ym || vhi - vlo < 0.05) {
            continue;                   /* (not the wall's band at the new wall's middle height: a skirting strip) */
        }
        for (k = 0; k < 3; k++) {
            const double m = ((double)f[i].t->p[0][k] + f[i].t->p[1][k] + f[i].t->p[2][k]) / 3.0 - mid[k];

            d += k == 1 ? 0.25 * m * m : m * m;    /* (height counts less: the wall's band over it) */
        }
        if (d < bd && !mixed && f[i].b != asked) {
            asked = f[i].b;
            of_walls = !tw_draw_is_floor(f, nf, asked) && draw_upright(f, nf, asked) >= 0.25 * most;
        }
        if (d < bd && (mixed || of_walls)) {
            bd = d;
            best = &f[i];
        }
    }
    return best;
}

/* Is (x, z) in one of the kept boxes (X0:X1:Z0:Z1+..), each widened by `pad`? */
static int in_keep(const char *keep, double x, double z, double pad)
{
    const char *kp = keep;

    while (kp != NULL && *kp != '\0') {
        double kb[4];

        if (sscanf(kp, "%lf:%lf:%lf:%lf", &kb[0], &kb[1], &kb[2], &kb[3]) == 4 && x >= kb[0] - pad && x <= kb[1] + pad
            && z >= kb[2] - pad && z <= kb[3] + pad) {
            return 1;
        }
        kp = strchr(kp, '+');
        kp = kp != NULL ? kp + 1 : NULL;
    }
    return 0;
}

/* The brightest colour of an upright face of pic's draw (the room's walls lit their best way). */
const unsigned char *tw_wall_rgb(const Ft *f, unsigned nf, const Ft *pic)
{
    const unsigned char *best = pic->t->rgb;
    int bs = best[0] + best[1] + best[2];
    unsigned i;

    for (i = 0; i < nf; i++) {
        const unsigned char *c = f[i].t->rgb;

        if (f[i].b == pic->b && fabs(f[i].n[1]) < 0.2 && c[0] + c[1] + c[2] > bs) {
            bs = c[0] + c[1] + c[2];
            best = c;
        }
    }
    return best;
}

/* A wall q0..q1 (level, at the floor y0) up to ytop looking along `out`, in the picture of the room wall nearest it. */
static void wall_quad(const Ft *f, unsigned nf, RmOut *out, const double p0[3], const double p1[3], double y0, double ytop,
                      const double outn[3])
{
    double mid[3], q[4][3], uv[4][2], m[2][3], pe[3], sa[3], ya[3], det, e1[3], e2[3], fn[3], ne[3];
    const Ft *pic;
    unsigned first, ti;
    int k, r;

    for (k = 0; k < 3; k++) {
        mid[k] = (p0[k] + p1[k]) / 2.0;
    }
    pic = tw_near_wall(f, nf, mid, (y0 + ytop) / 2.0);
    if (pic == NULL) {
        return;
    }
    pe[0] = -pic->n[2]; pe[1] = 0.0; pe[2] = pic->n[0];
    rm_norm(pe);
    for (k = 0; k < 3; k++) {
        sa[k] = (double)pic->t->p[k][0] * pe[0] + (double)pic->t->p[k][2] * pe[2];
        ya[k] = pic->t->p[k][1];
    }
    det = (sa[1] - sa[0]) * (ya[2] - ya[0]) - (sa[2] - sa[0]) * (ya[1] - ya[0]);
    if (fabs(det) < 1e-9) {
        return;
    }
    for (r = 0; r < 2; r++) {
        const double d1 = (double)pic->t->uv[1][r] - pic->t->uv[0][r], d2 = (double)pic->t->uv[2][r] - pic->t->uv[0][r];

        m[r][0] = (d1 * (ya[2] - ya[0]) - d2 * (ya[1] - ya[0])) / det;
        m[r][1] = (d2 * (sa[1] - sa[0]) - d1 * (sa[2] - sa[0])) / det;
        m[r][2] = pic->t->uv[0][r] - m[r][0] * sa[0] - m[r][1] * ya[0];
    }
    for (k = 0; k < 3; k++) {
        q[0][k] = p0[k];
        q[1][k] = p1[k];
        q[2][k] = p1[k];
        q[3][k] = p0[k];
    }
    q[0][1] = q[1][1] = y0;
    q[2][1] = q[3][1] = ytop;
    ne[0] = -outn[2]; ne[1] = 0.0; ne[2] = outn[0];
    for (k = 0; k < 4; k++) {
        const double sv = q[k][0] * ne[0] + q[k][2] * ne[2];

        uv[k][0] = m[0][0] * sv + m[0][1] * q[k][1] + m[0][2];
        uv[k][1] = m[1][0] * sv + m[1][1] * q[k][1] + m[1][2];
    }
    for (k = 0; k < 3; k++) {
        e1[k] = q[1][k] - q[0][k];
        e2[k] = q[2][k] - q[0][k];
    }
    rm_cross(e1, e2, fn);
    first = out->ntri;
    if (rm_dot(fn, outn) >= 0.0) {
        rm_tri(out, pic->t->id, -1, 1, tw_wall_rgb(f, nf, pic), q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
        rm_tri(out, pic->t->id, -1, 1, tw_wall_rgb(f, nf, pic), q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
    } else {
        rm_tri(out, pic->t->id, -1, 1, tw_wall_rgb(f, nf, pic), q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
        rm_tri(out, pic->t->id, -1, 1, tw_wall_rgb(f, nf, pic), q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
    }
    tw_lit_as(out, first, pic->t);
    for (ti = first; ti < out->ntri; ti++) {
        out->tri[ti].kind = 3;
    }
}

/* What is left of the edge p0..p1 (its direction `ed`, its length `len`) for a wall from y0 to y1 looking along `look`:
 * a floor drawn in layers (sand over stone, a mound's foot over the floor) has an edge for each layer in the same
 * line, and each had its own wall there, two pictures in one plane that flickered through one another.  The stretches
 * where a new wall already stands in that plane, looking the same way and as high, are left out.  Returns how many
 * stretches there are. */
int tw_edge_left(const RmOut *out, const double p0[3], const double ed[3], double len, const double look[3], double y0,
                 double y1, TwSpan *left)
{
    unsigned i;
    int n = 1;

    left[0].a = 0.0;
    left[0].b = len;
    for (i = 0; i < out->ntri && n > 0; i++) {
        const RmNew *t = &out->tri[i];
        double e1[3], e2[3], fn[3], lo = 1e30, hi = -1e30, ylo = 1e30, yhi = -1e30, d;
        int k, m;

        if (t->kind != 3) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[0][k];
        }
        rm_cross(e1, e2, fn);
        d = ((double)t->p[0][0] - p0[0]) * look[0] + ((double)t->p[0][2] - p0[2]) * look[2];
        if (rm_norm(fn) < 1e-9 || rm_dot(fn, look) < 0.999 || fabs(d) > 0.3) {
            continue;
        }
        for (k = 0; k < 3; k++) {       /* (a triangle of a level wall is as wide and as high as the wall) */
            const double s = ((double)t->p[k][0] - p0[0]) * ed[0] + ((double)t->p[k][2] - p0[2]) * ed[2];

            lo = fmin(lo, s);
            hi = fmax(hi, s);
            ylo = fmin(ylo, t->p[k][1]);
            yhi = fmax(yhi, t->p[k][1]);
        }
        if (ylo > y0 + 0.6 || yhi < y1 - 0.6) {
            continue;
        }
        for (m = 0; m < n;) {
            const TwSpan s = left[m];

            if (hi <= s.a + 0.05 || lo >= s.b - 0.05) {
                m++;
                continue;
            }
            left[m] = left[--n];
            if (lo > s.a + 0.5 && n < TW_SPANS) {
                left[n].a = s.a;
                left[n++].b = lo;
            }
            if (hi < s.b - 0.5 && n < TW_SPANS) {
                left[n].a = hi;
                left[n++].b = s.b;
            }
        }
    }
    return n;
}

/* The point `s` along the edge from p0. */
static void along(const double p0[3], const double p1[3], double len, double s, double q[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        q[k] = p0[k] + (p1[k] - p0[k]) * s / len;
    }
}

/* The raised blocks' open sides over the floor y0 (see `edgewalls`). */
void tower_blockwalls(const Tower *tw, double y0)
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const char *keep = tw->keep;
    unsigned i, j;
    int a, k;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double ty;

        if (f[i].n[1] < 0.9) {
            continue;
        }
        ty = ((double)t->p[0][1] + t->p[1][1] + t->p[2][1]) / 3.0;
        if (ty < y0 + 4.0) {
            continue;
        }
        for (a = 0; a < 3; a++) {
            const float *p0 = t->p[a], *p1 = t->p[(a + 1) % 3];
            double mid[3], ed[3], outn[3], c[3], pa[3], pb[3], len;
            int shared = 0, stands = 0;

            for (j = 0; j < nf && !shared; j++) {
                int m, s0 = 0, s1 = 0;

                if (j == i || f[j].n[1] < 0.9) {
                    continue;
                }
                for (m = 0; m < 3; m++) {
                    s0 |= fabs(f[j].t->p[m][0] - p0[0]) < 0.05 && fabs(f[j].t->p[m][1] - p0[1]) < 0.05 && fabs(f[j].t->p[m][2] - p0[2]) < 0.05;
                    s1 |= fabs(f[j].t->p[m][0] - p1[0]) < 0.05 && fabs(f[j].t->p[m][1] - p1[1]) < 0.05 && fabs(f[j].t->p[m][2] - p1[2]) < 0.05;
                }
                shared = s0 && s1;
            }
            if (shared) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                mid[k] = ((double)p0[k] + p1[k]) / 2.0;
                ed[k] = (double)p1[k] - p0[k];
                c[k] = ((double)t->p[0][k] + t->p[1][k] + t->p[2][k]) / 3.0;
                pa[k] = p0[k];
                pb[k] = p1[k];
            }
            ed[1] = 0.0;
            len = rm_norm(ed);
            if (len < 0.5 || fabs(p0[1] - p1[1]) > 0.5) {
                continue;
            }
            outn[0] = -ed[2];
            outn[1] = 0.0;
            outn[2] = ed[0];
            if ((c[0] - mid[0]) * outn[0] + (c[2] - mid[2]) * outn[2] > 0.0) {
                outn[0] = -outn[0];
                outn[2] = -outn[2];
            }
            /* the floor under the outer side, near (the room) */
            if (!floor_under(f, nf, mid[0] + outn[0] * 4.0, mid[2] + outn[2] * 4.0, y0)
                || in_keep(keep, mid[0], mid[2], 0.0)) {
                continue;
            }
            /* an upright face of the model in the edge's line, between the floor and the top: the side is there */
            for (j = 0; j < nf && !stands; j++) {
                const RmTri *v = f[j].t;
                double d0, lo[3], hi[3];

                if (fabs(f[j].n[1]) > 0.3 || fabs(rm_dot(f[j].n, outn)) < 0.9) {
                    continue;
                }
                d0 = ((double)v->p[0][0] - mid[0]) * f[j].n[0] + ((double)v->p[0][2] - mid[2]) * f[j].n[2];
                if (fabs(d0) > 0.6) {
                    continue;
                }
                for (k = 0; k < 3; k++) {
                    lo[k] = fmin(fmin(v->p[0][k], v->p[1][k]), v->p[2][k]) - 0.6;
                    hi[k] = fmax(fmax(v->p[0][k], v->p[1][k]), v->p[2][k]) + 0.6;
                }
                stands = mid[0] >= lo[0] && mid[0] <= hi[0] && mid[2] >= lo[2] && mid[2] <= hi[2] && lo[1] <= y0 + 2.0
                         && hi[1] >= ty - 2.0;
            }
            if (stands) {
                continue;
            }
            {
                /* a thin wall's top band: its far side 3 to 24 units behind the edge, looking away: `thick`'s */
                int thin = 0;

                for (j = 0; j < nf && !thin; j++) {
                    const RmTri *v = f[j].t;
                    double d0, lo[3], hi[3], back[3] = { -outn[0], 0.0, -outn[2] };

                    if (fabs(f[j].n[1]) > 0.3 || rm_dot(f[j].n, back) < 0.9) {
                        continue;
                    }
                    d0 = ((double)v->p[0][0] - mid[0]) * back[0] + ((double)v->p[0][2] - mid[2]) * back[2];
                    if (d0 < 2.5 || d0 > 24.5) {
                        continue;
                    }
                    for (k = 0; k < 3; k++) {
                        lo[k] = fmin(fmin(v->p[0][k], v->p[1][k]), v->p[2][k]);
                        hi[k] = fmax(fmax(v->p[0][k], v->p[1][k]), v->p[2][k]);
                    }
                    /* (up to the top, and beside the edge's middle along the wall) */
                    thin = hi[1] >= ty - 1.0 && lo[1] < ty - 1.0
                           && (fabs(back[0]) > 0.5 ? mid[2] >= lo[2] - 1.0 && mid[2] <= hi[2] + 1.0
                                                   : mid[0] >= lo[0] - 1.0 && mid[0] <= hi[0] + 1.0);
                }
                if (thin) {
                    continue;
                }
            }
            {
                TwSpan left[TW_SPANS];
                int s;

                for (s = tw_edge_left(out, pa, ed, len, outn, y0, ty, left) - 1; s >= 0; s--) {
                    double qa[3], qb[3];

                    along(pa, pb, len, left[s].a, qa);
                    along(pa, pb, len, left[s].b, qb);
                    wall_quad(f, nf, out, qa, qb, y0, ty, outn);
                }
            }
        }
    }
}

/* Does another face that looks up share the edge p0..p1 of face i (an edge inside the floor)? */
static int edge_shared(const Ft *f, unsigned nf, unsigned i, const float *p0, const float *p1)
{
    unsigned j;
    int m;

    for (j = 0; j < nf; j++) {
        int s0 = 0, s1 = 0;

        if (j == i || f[j].n[1] < 0.5) {
            continue;
        }
        for (m = 0; m < 3; m++) {
            const float *o = f[j].t->p[m];

            s0 |= fabs(o[0] - p0[0]) < 0.05 && fabs(o[1] - p0[1]) < 0.05 && fabs(o[2] - p0[2]) < 0.05;
            s1 |= fabs(o[0] - p1[0]) < 0.05 && fabs(o[1] - p1[1]) < 0.05 && fabs(o[2] - p1[2]) < 0.05;
        }
        if (s0 && s1) {
            return 1;
        }
    }
    return 0;
}

/* in[]: from the edge (its middle `mid`, its direction `ed`) into the room, the side with floor.  0: floor on both
 * sides (an inner seam) or on neither, no edge of the room. */
static int into_room(const Ft *f, unsigned nf, const double mid[3], const double ed[3], double y0, double in[3])
{
    int sa = 0, sb = 0, step;

    in[0] = -ed[2];
    in[1] = 0.0;
    in[2] = ed[0];
    for (step = 1; step <= 4; step++) {
        sa |= floor_under(f, nf, mid[0] + in[0] * 3.0 * step, mid[2] + in[2] * 3.0 * step, y0);
        sb |= floor_under(f, nf, mid[0] - in[0] * 3.0 * step, mid[2] - in[2] * 3.0 * step, y0);
    }
    if (sb) {
        in[0] = -in[0];
        in[2] = -in[2];
    }
    return sa != sb;
}

/* Does a face of the model stand in the edge's line over the floor (a wall, a step up), looking either way?  A face
 * under it only (the floor slab's edge over a drop the field shows dark) stands for nothing. */
static int wall_stands(const Ft *f, unsigned nf, const double mid[3], const double in[3], double y0, double h)
{
    unsigned j;
    int k;

    for (j = 0; j < nf; j++) {
        const RmTri *v = f[j].t;
        double d0, lo[3], hi[3];

        if (fabs(f[j].n[1]) > 0.3 || fabs(rm_dot(f[j].n, in)) < 0.9) {
            continue;
        }
        d0 = ((double)v->p[0][0] - mid[0]) * f[j].n[0] + ((double)v->p[0][2] - mid[2]) * f[j].n[2];
        if (fabs(d0) > 0.6) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            lo[k] = fmin(fmin(v->p[0][k], v->p[1][k]), v->p[2][k]) - 0.6;
            hi[k] = fmax(fmax(v->p[0][k], v->p[1][k]), v->p[2][k]) + 0.6;
        }
        if (mid[0] >= lo[0] && mid[0] <= hi[0] && mid[2] >= lo[2] && mid[2] <= hi[2] && lo[1] <= y0 + h && hi[1] >= y0 + 2.0) {
            return 1;
        }
    }
    return 0;
}

/* The wall on the edge p0..p1, h high, looking along `in`, in the picture of face `pic` carried on along it. */
static void edge_wall(const Tower *tw, const Ft *pic, const double p0[3], const double p1[3], const double in[3], double y0, double h)
{
    const unsigned char *rgb = tw_wall_rgb(tw->f, tw->nf, pic);
    const RmTri *t = pic->t;
    const unsigned first = tw->out->ntri;
    /* (the new wall's own across, as the picture's: its normal turned as the picture's is) */
    const double ne[3] = { -in[2], 0.0, in[0] };
    double q[4][3], uv[4][2], m[2][3], pe[3], sa[3], ya[3], det, e1[3], e2[3], fn[3];
    unsigned ti;
    int k, r;

    pe[0] = -pic->n[2];
    pe[1] = 0.0;
    pe[2] = pic->n[0];
    rm_norm(pe);
    for (k = 0; k < 3; k++) {
        sa[k] = (double)t->p[k][0] * pe[0] + (double)t->p[k][2] * pe[2];
        ya[k] = t->p[k][1];
    }
    det = (sa[1] - sa[0]) * (ya[2] - ya[0]) - (sa[2] - sa[0]) * (ya[1] - ya[0]);
    if (fabs(det) < 1e-9) {
        return;
    }
    for (r = 0; r < 2; r++) {
        const double d1 = (double)t->uv[1][r] - t->uv[0][r], d2 = (double)t->uv[2][r] - t->uv[0][r];

        m[r][0] = (d1 * (ya[2] - ya[0]) - d2 * (ya[1] - ya[0])) / det;
        m[r][1] = (d2 * (sa[1] - sa[0]) - d1 * (sa[2] - sa[0])) / det;
        m[r][2] = t->uv[0][r] - m[r][0] * sa[0] - m[r][1] * ya[0];
    }
    for (k = 0; k < 3; k++) {
        q[0][k] = q[3][k] = p0[k];
        q[1][k] = q[2][k] = p1[k];
    }
    q[0][1] = q[1][1] = y0;
    q[2][1] = q[3][1] = y0 + h;
    for (k = 0; k < 4; k++) {
        const double sv = q[k][0] * ne[0] + q[k][2] * ne[2];

        uv[k][0] = m[0][0] * sv + m[0][1] * q[k][1] + m[0][2];
        uv[k][1] = m[1][0] * sv + m[1][1] * q[k][1] + m[1][2];
    }
    for (k = 0; k < 3; k++) {
        e1[k] = q[1][k] - q[0][k];
        e2[k] = q[2][k] - q[0][k];
    }
    rm_cross(e1, e2, fn);
    if (rm_dot(fn, in) >= 0.0) {
        rm_tri(tw->out, t->id, -1, 1, rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
        rm_tri(tw->out, t->id, -1, 1, rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
    } else {
        rm_tri(tw->out, t->id, -1, 1, rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
        rm_tri(tw->out, t->id, -1, 1, rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
    }
    tw_lit_as(tw->out, first, t);
    for (ti = first; ti < tw->out->ntri; ti++) {
        tw->out->tri[ti].kind = 3;      /* (one-sided, as the band walls: the seal leaves it) */
    }
}

typedef struct {
    double p0[3], p1[3], ed[3], in[3], len;
    unsigned at;                /* its place in the model */
} Edge;

/* The longest first (its picture then runs along the whole wall), then as the model has them. */
static int longer(const void *a, const void *b)
{
    const Edge *x = (const Edge *)a, *y = (const Edge *)b;

    if (fabs(x->len - y->len) > 0.01) {
        return x->len > y->len ? -1 : 1;
    }
    return x->at < y->at ? -1 : x->at > y->at;
}

/* `edgewalls=Y:H`, `edgekeep=X0:X1:Z0:Z1+..`: see the settings above. */
void tower_edgewalls(const Tower *tw, const double v[2])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    const double y0 = v[0], h = v[1];
    Edge *edge = (Edge *)malloc((size_t)(nf > 0 ? nf : 1u) * 3u * sizeof *edge);
    unsigned i, n = 0;
    int a, k;

    if (edge == NULL) {
        tw->out->fail = 1;
        return;
    }
    for (i = 0; i < nf; i++) {
        for (a = 0; f[i].n[1] >= 0.5 && a < 3; a++) {       /* (the faces that look up: the floor and its mounds) */
            const float *p0 = f[i].t->p[a], *p1 = f[i].t->p[(a + 1) % 3];
            double mid[3], ed[3], in[3], len;

            if (fabs(p0[1] - y0) > 0.6 || fabs(p1[1] - y0) > 0.6 || edge_shared(f, nf, i, p0, p1)) {
                continue;               /* (an edge of the floor at Y, and an outer one) */
            }
            for (k = 0; k < 3; k++) {
                mid[k] = ((double)p0[k] + p1[k]) / 2.0;
                ed[k] = (double)p1[k] - p0[k];
            }
            ed[1] = 0.0;
            len = rm_norm(ed);
            if (len < 0.5 || !into_room(f, nf, mid, ed, y0, in)) {
                continue;
            }
            if (floor_far(f, nf, mid, in, y0) && in_keep(tw->keep, mid[0], mid[2], 32.0)) {
                continue;               /* (a stairwell's rim: a hole with its door by it) */
            }
            if (wall_stands(f, nf, mid, in, y0, h) || in_keep(tw->keep, mid[0], mid[2], 0.0)) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                edge[n].p0[k] = p0[k];
                edge[n].p1[k] = p1[k];
                edge[n].ed[k] = ed[k];
                edge[n].in[k] = in[k];
            }
            edge[n].len = len;
            edge[n].at = n;
            n++;
        }
    }
    qsort(edge, n, sizeof *edge, longer);
    for (i = 0; i < n; i++) {
        const Edge *e = &edge[i];
        TwSpan left[TW_SPANS];
        int s;

        for (s = tw_edge_left(tw->out, e->p0, e->ed, e->len, e->in, y0, y0 + h, left) - 1; s >= 0; s--) {
            double qa[3], qb[3], mid[3];
            const Ft *pic;

            along(e->p0, e->p1, e->len, left[s].a, qa);
            along(e->p0, e->p1, e->len, left[s].b, qb);
            for (k = 0; k < 3; k++) {
                mid[k] = (e->p0[k] + e->p1[k]) / 2.0;       /* (the whole edge's picture) */
            }
            pic = tw_near_wall(f, nf, mid, y0 + h * 0.5);
            if (pic != NULL) {
                edge_wall(tw, pic, qa, qb, e->in, y0, h);
            }
        }
    }
    free(edge);
}

/* `rimwalls=Y0:X0:X1:Z0:Z1`: a hole in a level floor (a pool in a roof) whose walls the map has only where the field's
 * camera looks into it: under each open edge of a level face in that box, a wall down to Y0, looking into the hole,
 * in the place of the texture the hole's own biggest wall uses (top row at the top, bottom row at the foot). */
void tower_rimwalls(const Tower *tw, const double r[5])
{
    const Ft *f = tw->f;
    const unsigned nf = tw->nf;
    RmOut *out = tw->out;
    const Ft *ref = NULL;
    double best = 0.0, uvt[2] = { 0, 0 }, uvb[2] = { 0, 0 };
    unsigned i, j;
    int k;

    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double e1[3], e2[3], n[3], a;
        int in = 1;

        if (fabs(f[i].n[1]) > 0.1) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            in &= t->p[j][0] >= r[1] - 0.05 && t->p[j][0] <= r[2] + 0.05 && t->p[j][2] >= r[3] - 0.05 && t->p[j][2] <= r[4] + 0.05;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t->p[1][k] - t->p[0][k];
            e2[k] = (double)t->p[2][k] - t->p[0][k];
        }
        rm_cross(e1, e2, n);
        a = rm_norm(n);
        if (in && a > best) {
            best = a;
            ref = &f[i];
        }
    }
    if (ref == NULL) {
        return;
    }
    {
        /* (its column: the corners' u, its top and its foot's v) */
        double ytop = -1e30, ybot = 1e30;
        int nt = 0, nb = 0;

        for (j = 0; j < 3u; j++) {
            ytop = ref->t->p[j][1] > ytop ? ref->t->p[j][1] : ytop;
            ybot = ref->t->p[j][1] < ybot ? ref->t->p[j][1] : ybot;
        }
        for (j = 0; j < 3u; j++) {
            if (fabs(ref->t->p[j][1] - ytop) < 0.05) {
                uvt[0] += ref->t->uv[j][0];
                uvt[1] += ref->t->uv[j][1];
                nt++;
            } else if (fabs(ref->t->p[j][1] - ybot) < 0.05) {
                uvb[0] += ref->t->uv[j][0];
                uvb[1] += ref->t->uv[j][1];
                nb++;
            }
        }
        if (nt == 0 || nb == 0) {
            return;
        }
        uvt[0] /= nt; uvt[1] /= nt;
        uvb[0] /= nb; uvb[1] /= nb;
        uvb[0] = uvt[0];
    }
    for (i = 0; i < nf; i++) {
        const RmTri *t = f[i].t;
        double c[3] = { 0, 0, 0 };

        if (f[i].n[1] < 0.9) {
            continue;
        }
        for (j = 0; j < 3u; j++) {
            for (k = 0; k < 3; k++) {
                c[k] += t->p[j][k] / 3.0;
            }
        }
        for (j = 0; j < 3u; j++) {
            const float *a = t->p[j], *b = t->p[(j + 1) % 3u];
            double mid[3], nn[3], p[4][3], uv[4][2];
            unsigned o;
            int shared = 0, in;

            in = a[0] >= r[1] - 0.05 && a[0] <= r[2] + 0.05 && a[2] >= r[3] - 0.05 && a[2] <= r[4] + 0.05
                 && b[0] >= r[1] - 0.05 && b[0] <= r[2] + 0.05 && b[2] >= r[3] - 0.05 && b[2] <= r[4] + 0.05
                 && a[1] > r[0] + 0.5 && fabs(a[1] - b[1]) < 0.05;
            if (!in) {
                continue;
            }
            /* (open: no other face has this edge; a wall already under it shares it) */
            for (o = 0; o < nf && !shared; o++) {
                unsigned q;
                int ha = 0, hb = 0;

                if (o == i) {
                    continue;
                }
                for (q = 0; q < 3u; q++) {
                    ha |= fabs(f[o].t->p[q][0] - a[0]) < 0.05 && fabs(f[o].t->p[q][1] - a[1]) < 0.05 && fabs(f[o].t->p[q][2] - a[2]) < 0.05;
                    hb |= fabs(f[o].t->p[q][0] - b[0]) < 0.05 && fabs(f[o].t->p[q][1] - b[1]) < 0.05 && fabs(f[o].t->p[q][2] - b[2]) < 0.05;
                }
                shared = ha && hb;
            }
            if (shared) {
                continue;
            }
            for (k = 0; k < 3; k++) {
                mid[k] = (a[k] + b[k]) / 2.0;
            }
            /* (looking into the hole: away from the floor face) */
            nn[0] = -(b[2] - a[2]);
            nn[1] = 0.0;
            nn[2] = b[0] - a[0];
            if (nn[0] * (c[0] - mid[0]) + nn[2] * (c[2] - mid[2]) > 0.0) {
                nn[0] = -nn[0];
                nn[2] = -nn[2];
            }
            p[0][0] = a[0]; p[0][1] = a[1]; p[0][2] = a[2];
            p[1][0] = b[0]; p[1][1] = b[1]; p[1][2] = b[2];
            p[2][0] = b[0]; p[2][1] = r[0]; p[2][2] = b[2];
            p[3][0] = a[0]; p[3][1] = r[0]; p[3][2] = a[2];
            uv[0][0] = uvt[0]; uv[0][1] = uvt[1];
            uv[1][0] = uvt[0]; uv[1][1] = uvt[1];
            uv[2][0] = uvb[0]; uv[2][1] = uvb[1];
            uv[3][0] = uvb[0]; uv[3][1] = uvb[1];
            rm_norm(nn);
            tw_quad(out, ref->t->id, ref->t->rgb, p, uv, nn);
        }
    }
}
