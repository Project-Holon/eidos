/*
 * engine/world/remade/tower/foot.c -- the foot of a wall that ends over the
 * floor.
 */

#include "tower.h"

/*
 * `foot=MAX`: a room whose walls end a little over its floor (Black 2's Plasma Frigate: walls down to 0, the floor at
 * -6, going on 8 to 16 behind them).  The field's steep camera sees the floor right up to the wall's foot; a battle's
 * low camera looks in under the wall, over the floor's far end, at nothing: a line of sky along every wall.
 *
 * Each level lower edge of an upright face of the model, and of a new one a setting before this one made, goes on down
 * to the floor in front of it, at most MAX lower: the picture over the edge folded down, in the wall's own
 * light.  The outer edges of a level face get the same (a doorstep: the floor of a doorway, as high as the walls'
 * foot), but not those of a sheet laid over the floor (the
 * floor's shade: its picture is see-through; a mat: the floor goes on under all of its corners).  An edge is left alone where an upright face goes on under it, where the floor comes up to it, and where the face
 * is black (the dark round the room is no wall).
 */
#define FOOT_FRONT 1.0              /* the floor is looked for this far in front of the wall */
#define FOOT_SAME 0.5               /* a floor this near the edge's height comes up to it */

typedef struct {
    const float (*p)[3];
    const float (*uv)[2];
    double n[3];
    unsigned src;
    int tex, cull;
    unsigned char rgb[3];
    const RmTri *lit;               /* the face its light is taken from; NULL: a new one, lit as `of` */
    const RmNew *of;
} Wall;

/* The height of the triangle p over (x, z), into *h.  0: it does not lie there, or is not level. */
static int height_at(const float p[3][3], double x, double z, double *h)
{
    const double ax = (double)p[1][0] - p[0][0], ay = (double)p[1][1] - p[0][1], az = (double)p[1][2] - p[0][2];
    const double bx = (double)p[2][0] - p[0][0], by = (double)p[2][1] - p[0][1], bz = (double)p[2][2] - p[0][2];
    const double den = ax * bz - bx * az;
    double n[3] = { ay * bz - az * by, az * bx - ax * bz, ax * by - ay * bx }, u, w;

    if (rm_norm(n) < 1e-9 || fabs(n[1]) < 0.9) {
        return 0;
    }
    u = ((x - p[0][0]) * bz - bx * (z - p[0][2])) / den;
    w = (ax * (z - p[0][2]) - (x - p[0][0]) * az) / den;
    *h = p[0][1] + u * ay + w * by;
    return u >= -0.001 && w >= -0.001 && u + w <= 1.001;
}

/* The deepest lit floor under (x, z) between y - max and y + FOOT_SAME, the model's own or a new one (`lid`).  (The
 * deepest: a room's floor has its shade laid over it as a sheet of its own.)  0: none, or, with `same`, one as high
 * as y. */
static int floor_at(const Tower *tw, double x, double z, double y, double max, int same, double *at)
{
    double low = y, h;
    unsigned i;

    for (i = 0; i < tw->nf + tw->out->ntri; i++) {
        const RmNew *o = i < tw->nf ? NULL : &tw->out->tri[i - tw->nf];
        const unsigned char *c = o != NULL ? o->rgb : tw->f[i].t->rgb;

        if ((o == NULL && tw->f[i].n[1] < 0.9) || (c[0] | c[1] | c[2]) == 0
            || !height_at(o != NULL ? o->p : tw->f[i].t->p, x, z, &h)) {
            continue;
        }
        if (same && fabs(h - y) <= FOOT_SAME) {
            return 0;
        }
        if (h < low && h >= y - max) {
            low = h;
        }
    }
    *at = low;
    return low < y - FOOT_SAME;
}

/* Does an upright face go on under the middle of the edge, in its plane? */
static int goes_on(const Tower *tw, const double mid[3], const double n[3])
{
    unsigned i;
    int k;

    for (i = 0; i < tw->nf; i++) {
        const RmTri *t = tw->f[i].t;
        double lo[3], hi[3], d;

        if (fabs(tw->f[i].n[1]) > 0.3 || fabs(rm_dot(tw->f[i].n, n)) < 0.9) {
            continue;
        }
        d = ((double)t->p[0][0] - mid[0]) * n[0] + ((double)t->p[0][2] - mid[2]) * n[2];
        if (fabs(d) > 0.6) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            lo[k] = fmin(fmin(t->p[0][k], t->p[1][k]), t->p[2][k]);
            hi[k] = fmax(fmax(t->p[0][k], t->p[1][k]), t->p[2][k]);
        }
        if (lo[1] < mid[1] - FOOT_SAME && hi[1] >= mid[1] - 0.1 && mid[0] >= lo[0] - 0.6 && mid[0] <= hi[0] + 0.6
            && mid[2] >= lo[2] - 0.6 && mid[2] <= hi[2] + 0.6) {
            return 1;
        }
    }
    return 0;
}

/* Is the picture see-through anywhere (or not known)? */
static int see_through(const Tower *tw, int tex)
{
    const RmTex *t = tex >= 0 && (unsigned)tex < tw->ntex ? &tw->tex[tex] : NULL;
    int i;

    if (t == NULL || t->rgba == NULL) {
        return 1;
    }
    for (i = 0; i < t->w * t->h; i++) {
        if (t->rgba[i * 4 + 3] != 255) {
            return 1;
        }
    }
    return 0;
}

/* Does the level face p lie over the floor with each of its corners (tried a little inside)? */
static int laid_over(const Tower *tw, const float p[3][3], double max)
{
    double at;
    int j, on = 1;

    for (j = 0; j < 3 && on; j++) {
        const double x = 0.98 * p[j][0] + 0.01 * ((double)p[(j + 1) % 3][0] + p[(j + 2) % 3][0]);
        const double z = 0.98 * p[j][2] + 0.01 * ((double)p[(j + 1) % 3][2] + p[(j + 2) % 3][2]);

        on = floor_at(tw, x, z, p[j][1], max, 0, &at);
    }
    return on;
}

static void wall_down(const Tower *tw, const Wall *w, double max)
{
    const int level = w->n[1] > 0.9;
    int a, j, k;

    if ((fabs(w->n[1]) > 0.2 && !level) || (w->rgb[0] | w->rgb[1] | w->rgb[2]) == 0) {
        return;
    }
    for (a = 0; a < 3; a++) {
        const int b = (a + 1) % 3, c = (a + 2) % 3;
        const double y = w->p[a][1];
        const double ex = (double)w->p[b][0] - w->p[a][0], ez = (double)w->p[b][2] - w->p[a][2], len2 = ex * ex + ez * ez;
        const unsigned first = tw->out->ntri;
        double out[3] = { w->n[0], w->n[1], w->n[2] }, up = w->p[c][1] - y, mid[3], floor, along, q[4][3], uv[4][2], e1[3], e2[3], fn[3], d;

        if (level && len2 >= 0.25) {
            /* (looking out, away from the third corner; the picture is folded from the face's edge strip) */
            const double len = sqrt(len2);

            up = (((double)w->p[c][0] - w->p[a][0]) * -ez + ((double)w->p[c][2] - w->p[a][2]) * ex) / len;
            out[0] = up > 0.0 ? ez / len : -ez / len;
            out[1] = 0.0;
            out[2] = up > 0.0 ? -ex / len : ex / len;
            up = fabs(up);
        }
        if (fabs(w->p[b][1] - y) > 0.05 || up < 1.0 || len2 < 0.25) {
            continue;
        }
        mid[0] = ((double)w->p[a][0] + w->p[b][0]) / 2.0;
        mid[1] = y;
        mid[2] = ((double)w->p[a][2] + w->p[b][2]) / 2.0;
        if (!floor_at(tw, mid[0] + out[0] * FOOT_FRONT, mid[2] + out[2] * FOOT_FRONT, y, max, 1, &floor)
            || goes_on(tw, mid, out)) {
            continue;
        }
        d = y - floor;
        /* the picture's step for one unit up: the third corner's, without its share along the edge */
        along = (((double)w->p[c][0] - w->p[a][0]) * ex + ((double)w->p[c][2] - w->p[a][2]) * ez) / len2;
        for (k = 0; k < 3; k++) {
            q[0][k] = q[3][k] = w->p[a][k];
            q[1][k] = q[2][k] = w->p[b][k];
        }
        q[2][1] = q[3][1] = floor;
        for (k = 0; k < 2; k++) {
            const double per = (w->uv[c][k] - (w->uv[a][k] + along * ((double)w->uv[b][k] - w->uv[a][k]))) / up;

            uv[0][k] = w->uv[a][k];
            uv[1][k] = w->uv[b][k];
            uv[2][k] = uv[1][k] + per * d;
            uv[3][k] = uv[0][k] + per * d;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = q[1][k] - q[0][k];
            e2[k] = q[2][k] - q[0][k];
        }
        rm_cross(e1, e2, fn);
        if (rm_dot(fn, out) >= 0.0) {
            rm_tri(tw->out, w->src, w->tex, w->cull, w->rgb, q[0], q[1], q[2], uv[0], uv[1], uv[2], 0, 0);
            rm_tri(tw->out, w->src, w->tex, w->cull, w->rgb, q[0], q[2], q[3], uv[0], uv[2], uv[3], 0, 0);
        } else {
            rm_tri(tw->out, w->src, w->tex, w->cull, w->rgb, q[0], q[2], q[1], uv[0], uv[2], uv[1], 0, 0);
            rm_tri(tw->out, w->src, w->tex, w->cull, w->rgb, q[0], q[3], q[2], uv[0], uv[3], uv[2], 0, 0);
        }
        if (w->lit != NULL) {
            tw_lit_as(tw->out, first, w->lit);
        } else {
            for (j = (int)first; j < (int)tw->out->ntri; j++) {
                tw->out->tri[j].lit = 1;
                memcpy(tw->out->tri[j].n, w->of->n, sizeof w->of->n);
            }
        }
    }
}

void tower_foot(const Tower *tw, const double v[1])
{
    const unsigned made = tw->out->ntri;
    unsigned i;
    int k;

    for (i = 0; i < tw->nf; i++) {
        const Ft *f = &tw->f[i];
        Wall w = { f->t->p, f->t->uv, { f->n[0], f->n[1], f->n[2] }, f->t->id, -1, 1, { 0, 0, 0 }, f->t, NULL };

        if (f->n[1] > 0.9 && (see_through(tw, f->b->tex) || laid_over(tw, f->t->p, v[0]))) {
            continue;
        }
        memcpy(w.rgb, f->t->rgb, sizeof w.rgb);
        wall_down(tw, &w, v[0]);
    }
    for (i = 0; i < made; i++) {
        const RmNew t = tw->out->tri[i];        /* (a copy: the list moves as it grows) */
        double e1[3], e2[3];
        Wall w = { t.p, t.uv, { 0, 0, 0 }, t.src, t.tex, t.cull, { t.rgb[0], t.rgb[1], t.rgb[2] }, NULL, &t };

        if (t.alpha != 0) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            e1[k] = (double)t.p[1][k] - t.p[0][k];
            e2[k] = (double)t.p[2][k] - t.p[0][k];
        }
        rm_cross(e1, e2, w.n);
        if (rm_norm(w.n) > 1e-9 && fabs(w.n[1]) < 0.9) {
            wall_down(tw, &w, v[0]);
        }
    }
}
