/*
 * engine/world/remade/tower/thick.c -- a thick wall's other side.
 */

#include "tower.h"

/* The face whose picture a copy of face t wears: t, unless t is painted black or is an upright face of a floor's draw
 * (more of its draw level than upright: the floor's edge; Relic Castle draws its maze walls' outer sides so, and its
 * light paints them black): then the room's wall nearest t (tw_near_wall), else t. */
static const Ft *copy_src(const Ft *f, unsigned nf, const Ft *t)
{
    const Ft *w;
    double mid[3];
    int k;

    if (t->t->rgb[0] + t->t->rgb[1] + t->t->rgb[2] >= 24 && !tw_draw_is_floor(f, nf, t->b)) {
        return t;
    }
    for (k = 0; k < 3; k++) {
        mid[k] = ((double)t->t->p[0][k] + t->t->p[1][k] + t->t->p[2][k]) / 3.0;
    }
    w = tw_near_wall(f, nf, mid, mid[1]);
    return w != NULL ? w : t;
}

static int same_point(const float *a, const float *b)
{
    return fabs(a[0] - b[0]) < 0.1 && fabs(a[1] - b[1]) < 0.1 && fabs(a[2] - b[2]) < 0.1;
}

/* How many corners two triangles share. */
static int corners_shared(const RmTri *a, const RmTri *b)
{
    int j, k, n = 0;

    for (j = 0; j < 3; j++) {
        for (k = 0; k < 3; k++) {
            n += same_point(a->p[j], b->p[k]);
        }
    }
    return n;
}

/* Is the edge pa..pb one of triangle t's? */
static int has_edge(const RmTri *t, const float *pa, const float *pb)
{
    int k, a = 0, b = 0;

    for (k = 0; k < 3; k++) {
        a |= same_point(t->p[k], pa);
        b |= same_point(t->p[k], pb);
    }
    return a && b;
}

/* A wall drawn from one side: its face, its top edge and the level band on its top. */
typedef struct {
    const Ft *face;
    const float *hi0, *hi1;             /* its top edge's ends */
    double e[3], len;                   /* along that edge */
    double back[3];                     /* level, away from the side that is drawn */
    double ybot, ytop;
    unsigned band[24], nband;           /* the band's faces */
} Thick;

/* 0: f is no upright face with a level top edge. */
static int thick_face(const Ft *f, Thick *w)
{
    const RmTri *t = f->t;
    double n[3];
    int order[3] = { 0, 1, 2 }, a, b;

    memcpy(n, f->n, sizeof n);
    if (rm_norm(n) < 1e-9 || fabs(n[1]) >= 0.2) {
        return 0;
    }
    for (a = 0; a < 3; a++) {
        for (b = a + 1; b < 3; b++) {
            if (t->p[order[b]][1] > t->p[order[a]][1]) {
                const int x = order[a];

                order[a] = order[b];
                order[b] = x;
            }
        }
    }
    w->face = f;
    w->hi0 = t->p[order[0]];
    w->hi1 = t->p[order[1]];
    w->ybot = t->p[order[2]][1];
    w->ytop = ((double)w->hi0[1] + w->hi1[1]) / 2.0;
    w->back[0] = -n[0];
    w->back[1] = 0.0;
    w->back[2] = -n[2];
    w->e[0] = (double)w->hi1[0] - w->hi0[0];
    w->e[1] = 0.0;
    w->e[2] = (double)w->hi1[2] - w->hi0[2];
    if (fabs(w->hi0[1] - w->hi1[1]) > 0.5 || rm_norm(w->back) < 1e-9) {
        return 0;
    }
    w->len = rm_norm(w->e);
    return w->len >= 1.0 && w->ytop - w->ybot >= 1.0;
}

/* How far p lies behind the drawn face, and along it. */
static double depth_behind(const Thick *w, const float *p)
{
    return ((double)p[0] - w->hi0[0]) * w->back[0] + ((double)p[2] - w->hi0[2]) * w->back[2];
}

static double along(const Thick *w, double x, double z)
{
    return (x - w->hi0[0]) * w->e[0] + (z - w->hi0[2]) * w->e[2];
}

/* Is the level face u at the wall's top, on it, at most tmax deep? */
static int on_top(const Thick *w, const RmTri *u, double tmax)
{
    int k;

    for (k = 0; k < 3; k++) {
        const double d = depth_behind(w, u->p[k]), s = along(w, u->p[k][0], u->p[k][2]);

        if (!(fabs(u->p[k][1] - w->ytop) < 0.3 && d > -0.3 && d < tmax + 0.5 && s > -tmax - 1.0 && s < w->len + tmax + 1.0)) {
            return 0;
        }
    }
    return 1;
}

/* The band: the level faces at the top on the edge, then those joined to them edge to edge, within the depth.  Returns
 * how deep it is. */
static double thick_band(const Tower *tw, Thick *w, double tmax)
{
    const unsigned most = sizeof w->band / sizeof w->band[0];
    const Ft *f = tw->f;
    double deep = 0.0;
    unsigned i, q;
    int k, grown = 1;

    w->nband = 0;
    for (i = 0; i < tw->nf && w->nband < most; i++) {
        if (f[i].n[1] >= 0.95 && has_edge(f[i].t, w->hi0, w->hi1)) {
            w->band[w->nband++] = i;
        }
    }
    while (grown && w->nband > 0 && w->nband < most) {
        grown = 0;
        for (i = 0; i < tw->nf && w->nband < most; i++) {
            int in = f[i].n[1] >= 0.95 && on_top(w, f[i].t, tmax), joined = 0;

            for (q = 0; q < w->nband && in; q++) {
                in = w->band[q] != i;
                joined |= corners_shared(f[i].t, f[w->band[q]].t) >= 2;
            }
            if (in && joined) {
                w->band[w->nband++] = i;
                grown = 1;
            }
        }
    }
    for (i = 0; i < w->nband; i++) {
        for (k = 0; k < 3; k++) {
            deep = fmax(deep, depth_behind(w, f[w->band[i]].t->p[k]));
        }
    }
    return deep;
}

/* Is the edge pa..pb of the band's face `at` a far edge of it: in no other of its faces, both ends away from the drawn
 * face, parallel to the drawn face's top edge within about 8 degrees (the wall's other side is)? */
static int far_edge(const Tower *tw, const Thick *w, unsigned at, const float *pa, const float *pb)
{
    double ev[3] = { (double)pb[0] - pa[0], 0.0, (double)pb[2] - pa[2] };
    unsigned i;

    if (depth_behind(w, pa) < 1.5 || depth_behind(w, pb) < 1.5 || rm_norm(ev) < 1e-9 || fabs(ev[0] * w->e[0] + ev[2] * w->e[2]) < 0.99) {
        return 0;
    }
    for (i = 0; i < w->nband; i++) {
        if (i != at && has_edge(tw->f[w->band[i]].t, pa, pb)) {
            return 0;
        }
    }
    return 1;
}

/* Does the model draw a face that looks along n through c? */
static int drawn_at(const Tower *tw, const double c[3], const double n[3])
{
    unsigned i;
    int k;

    for (i = 0; i < tw->nf; i++) {
        const RmTri *v = tw->f[i].t;
        double dv[3];
        int in = rm_dot(tw->f[i].n, n) >= 0.9;

        for (k = 0; k < 3 && in; k++) {
            in = c[k] >= fmin(fmin(v->p[0][k], v->p[1][k]), v->p[2][k]) - 0.3
                 && c[k] <= fmax(fmax(v->p[0][k], v->p[1][k]), v->p[2][k]) + 0.3;
            dv[k] = c[k] - v->p[0][k];
        }
        if (in && fabs(rm_dot(dv, tw->f[i].n)) < 0.3) {
            return 1;
        }
    }
    return 0;
}

/* m: face pic's picture as a function of (along it, up): u, v = m[][0] s + m[][1] y + m[][2].  Along it: for the wall's
 * own face from its top edge's end; for another, from the origin.  0: it has no size. */
static int picture_of(const Thick *w, const Ft *pic, double m[2][3])
{
    const RmTri *t = pic->t;
    double sa[3], ya[3], det, pe[3] = { w->e[0], 0.0, w->e[2] }, po[2] = { w->hi0[0], w->hi0[2] };
    int k, r;

    if (pic != w->face) {
        pe[0] = -pic->n[2];
        pe[2] = pic->n[0];
        rm_norm(pe);
        po[0] = po[1] = 0.0;
    }
    for (k = 0; k < 3; k++) {
        sa[k] = ((double)t->p[k][0] - po[0]) * pe[0] + ((double)t->p[k][2] - po[1]) * pe[2];
        ya[k] = t->p[k][1];
    }
    det = (sa[1] - sa[0]) * (ya[2] - ya[0]) - (sa[2] - sa[0]) * (ya[1] - ya[0]);
    if (fabs(det) < 1e-9) {
        return 0;
    }
    for (r = 0; r < 2; r++) {
        const double d1 = (double)t->uv[1][r] - t->uv[0][r], d2 = (double)t->uv[2][r] - t->uv[0][r];

        m[r][0] = (d1 * (ya[2] - ya[0]) - d2 * (ya[1] - ya[0])) / det;
        m[r][1] = (d2 * (sa[1] - sa[0]) - d1 * (sa[2] - sa[0])) / det;
        m[r][2] = t->uv[0][r] - m[r][0] * sa[0] - m[r][1] * ya[0];
    }
    return 1;
}

/* The wall's other side under the band's far edge pa..pb, an edge of its face u.  Two layers of one wall have the same
 * far edge: where the other side stands already, none is built (tw_edge_left). */
static void thick_side(const Tower *tw, const Thick *w, const RmTri *u, const float *pa, const float *pb)
{
    double c[3], m[2][3], out_n[3], p0[3], ed[3], len;
    const unsigned first = tw->out->ntri;
    const unsigned char *rgb;
    TwSpan left[TW_SPANS];
    const Ft *pic;
    unsigned ti;
    int j, k, n;

    for (k = 0; k < 3; k++) {
        p0[k] = pa[k];
        ed[k] = (double)pb[k] - pa[k];
        c[k] = ((double)u->p[0][k] + u->p[1][k] + u->p[2][k]) / 3.0;
    }
    ed[1] = 0.0;
    len = rm_norm(ed);
    if (len < 1e-9) {
        return;
    }
    /* (looking out of the band: across the edge, away from the face's middle) */
    out_n[0] = -ed[2];
    out_n[1] = 0.0;
    out_n[2] = ed[0];
    if ((p0[0] - c[0]) * out_n[0] + (p0[2] - c[2]) * out_n[2] < 0.0) {
        out_n[0] = -out_n[0];
        out_n[2] = -out_n[2];
    }
    c[0] = ((double)pa[0] + pb[0]) / 2.0;
    c[1] = (w->ytop + w->ybot) / 2.0;
    c[2] = ((double)pa[2] + pb[2]) / 2.0;
    if (drawn_at(tw, c, out_n)) {
        return;
    }
    /* (a black face: the room's own wall's picture, along that wall: copy_src) */
    pic = copy_src(tw->f, tw->nf, w->face);
    if (!picture_of(w, pic, m)) {
        return;
    }
    rgb = pic != w->face ? tw_wall_rgb(tw->f, tw->nf, pic) : pic->t->rgb;
    for (n = tw_edge_left(tw->out, p0, ed, len, out_n, w->ybot, w->ytop, left) - 1; n >= 0; n--) {
        double q[4][3], uv[4][2], e1[3], e2[3], fn[3];

        for (j = 0; j < 4; j++) {
            const double s = j == 0 || j == 3 ? left[n].a : left[n].b;
            double at;

            q[j][0] = p0[0] + ed[0] * s;
            q[j][1] = j < 2 ? w->ytop : w->ybot;
            q[j][2] = p0[2] + ed[2] * s;
            at = along(w, q[j][0], q[j][2]);
            uv[j][0] = m[0][0] * at + m[0][1] * q[j][1] + m[0][2];
            uv[j][1] = m[1][0] * at + m[1][1] * q[j][1] + m[1][2];
        }
        for (k = 0; k < 3; k++) {
            e1[k] = q[1][k] - q[0][k];
            e2[k] = q[2][k] - q[0][k];
        }
        rm_cross(e1, e2, fn);
        if (rm_dot(fn, out_n) >= 0.0) {
            rm_tri(tw->out, pic->t->id, -1, 1, rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
            rm_tri(tw->out, pic->t->id, -1, 1, rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
        } else {
            rm_tri(tw->out, pic->t->id, -1, 1, rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
            rm_tri(tw->out, pic->t->id, -1, 1, rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
        }
    }
    tw_lit_as(tw->out, first, pic->t);     /* (the picture's wall's own light) */
    for (ti = first; ti < tw->out->ntri; ti++) {
        tw->out->tri[ti].kind = 3;          /* (as run_passes does after the pass: tw_edge_left looks for it) */
    }
}

/* `thick=TMIN:TMAX`: a thick wall the model draws from one side: an upright face whose top edge is an edge of a level
 * band (the wall's top), the band TMIN..TMAX deep behind it; where the wall has no face looking the other way over the
 * band's far edge, one is built there: as long as that far edge (a wall's mitred end at a corner of the honeycomb
 * runs on to its neighbour's), from the band down to the face's foot, in the face's own picture carried on along
 * the wall, in its light. */
void tower_thick(const Tower *tw, const double v[2])
{
    const double tmin = v[0], tmax = v[1];
    unsigned i, j;
    int k;

    for (i = 0; i < tw->nf; i++) {
        Thick w;
        double deep;

        if (!thick_face(&tw->f[i], &w)) {
            continue;
        }
        deep = thick_band(tw, &w, tmax);
        if (w.nband == 0 || deep < tmin || deep > tmax) {
            continue;
        }
        for (j = 0; j < w.nband; j++) {
            const RmTri *u = tw->f[w.band[j]].t;

            for (k = 0; k < 3; k++) {
                if (far_edge(tw, &w, j, u->p[k], u->p[(k + 1) % 3])) {
                    thick_side(tw, &w, u, u->p[k], u->p[(k + 1) % 3]);
                }
            }
        }
    }
}
