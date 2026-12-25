/*
 * engine/world/map/repair/rock_water.c -- a rock in water stands in the water.
 *
 * The map holds such a rock as a flat card a little over the water (3 units on
 * the open sea, 11 beside a beach): the field's steep camera does not show the
 * gap.  The body made from the card (../../remade/rock/) would hang as high.
 * It is set down with its foot, the row where it goes under, on the sea.
 */

#include "../map.h"

/* (our choice, not the game's) a surface further under the card is another floor: a fall's foot */
#define ROCK_DROP 24.0f

/* The height of triangle p over (x, z) into *y; 0: it does not lie there. */
static int height_at(const BmapVertex *p, float x, float z, float *y)
{
    const float d = (p[1].x - p[0].x) * (p[2].z - p[0].z) - (p[1].z - p[0].z) * (p[2].x - p[0].x);
    float w1, w2;

    if (fabsf(d) < 1e-4f) {
        return 0;
    }
    w1 = ((x - p[0].x) * (p[2].z - p[0].z) - (z - p[0].z) * (p[2].x - p[0].x)) / d;
    w2 = ((p[1].x - p[0].x) * (z - p[0].z) - (p[1].z - p[0].z) * (x - p[0].x)) / d;
    if (w1 < -1e-4f || w2 < -1e-4f || w1 + w2 > 1.0001f) {
        return 0;
    }
    *y = p[0].y + w1 * (p[1].y - p[0].y) + w2 * (p[2].y - p[0].y);
    return 1;
}

/* How far (squared) the square round triangle v lies from (x, z). */
static float far_from(const BmapVertex *v, float x, float z)
{
    const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
    const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
    const float dx = fmaxf(0.0f, fmaxf(x0 - x, x - x1)), dz = fmaxf(0.0f, fmaxf(z0 - z, z - z1));

    return dx * dx + dz * dz;
}

/* The level water of the ground nearest (x, z), at `y` or up to ROCK_DROP under it: the sea that the waves there come from.
 * sea[0..n): the triangles of the level water. */
static float sea_near(const Ctx *c, const size_t *sea, size_t n, const float *at, float y)
{
    float near = 1e30f, best = y;
    size_t i;

    for (i = 0; i < n; i++) {
        const BmapVertex *v = &c->v[sea[i] * 3u];
        float d;

        if (v[0].y > y + 0.01f || v[0].y < y - ROCK_DROP) {
            continue;
        }
        d = far_from(v, at[0], at[2]);
        if (d < near || (d == near && v[0].y > best)) {
            near = d;
            best = v[0].y;
        }
    }
    return best;
}

/* Rock r's triangles moved by dy; `dry`: it stands on the ground at `foot`, and nothing of it is under water. */
static void set_down(Ctx *c, const struct Wet *r, float dy, int dry, float foot)
{
    size_t t, k;

    for (t = r->tri; t < r->end; t++) {
        BmapVertex *v = &c->v[t * 3u];

        for (k = 0; k < 3u; k++) {
            v[k].y += dy;
        }
        if (c->tag[t].bb != 0) {
            c->tag[t].pivot[1] += dy;
        } else if (dry && v[0].y < foot && v[1].y < foot && v[2].y < foot) {
            v[1] = v[2] = v[0];
        }
    }
}

typedef struct { float x; size_t rock; } RockAt;

static int rock_at_cmp(const void *a, const void *b)
{
    const RockAt *p = (const RockAt *)a, *q = (const RockAt *)b;

    return p->x < q->x ? -1 : p->x > q->x;
}

/* The place in the n sorted rocks of the first one at x or past it. */
static size_t first_rock(const RockAt *r, size_t n, float x)
{
    size_t lo = 0, hi = n;

    while (lo < hi) {
        const size_t mid = lo + (hi - lo) / 2u;

        if (r[mid].x < x) {
            lo = mid + 1u;
        } else {
            hi = mid;
        }
    }
    return lo;
}

int bmap_rocks_to_water(Ctx *c)
{
    size_t i, k, t, nsea = 0;
    float (*top)[2];            /* by rock, under its middle: the highest surface, and the highest water (see-through) */
    RockAt *by_x;               /* (a triangle is held against the rocks between its ends only) */
    size_t *sea;                /* the triangles of the level water */

    if (c->nwet == 0u) {
        return 0;
    }
    top = (float (*)[2])malloc(c->nwet * sizeof *top);
    by_x = (RockAt *)malloc(c->nwet * sizeof *by_x);
    sea = (size_t *)malloc((c->ntag + 1u) * sizeof *sea);
    if (top == NULL || by_x == NULL || sea == NULL) {
        free(top);
        free(by_x);
        free(sea);
        return -1;
    }
    for (i = 0; i < c->nwet; i++) {
        top[i][0] = top[i][1] = -1e30f;
        by_x[i].x = c->wet[i].at[0];
        by_x[i].rock = i;
    }
    qsort(by_x, c->nwet, sizeof *by_x, rock_at_cmp);
    for (t = 0; t < c->ntag; t++) {
        const BmapVertex *v = &c->v[t * 3u];
        float x0, x1, z0, z1, y;

        if (c->tag[t].bb != 0 || v[0].obj != 0u) {
            continue;
        }
        x0 = fminf(v[0].x, fminf(v[1].x, v[2].x));
        x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        z0 = fminf(v[0].z, fminf(v[1].z, v[2].z));
        z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        if (c->tag[t].translucent && fabsf(v[0].y - v[1].y) <= 0.01f && fabsf(v[0].y - v[2].y) <= 0.01f) {
            sea[nsea++] = t;
        }
        for (k = first_rock(by_x, c->nwet, x0); k < c->nwet && by_x[k].x <= x1; k++) {
            const float *at;

            i = by_x[k].rock;
            at = c->wet[i].at;
            if (at[2] < z0 || at[2] > z1 || !height_at(v, at[0], at[2], &y) || y > at[1] + 0.5f) {
                continue;
            }
            top[i][0] = fmaxf(top[i][0], y);
            if (c->tag[t].translucent) {
                top[i][1] = fmaxf(top[i][1], y);
            }
        }
    }
    for (i = 0; i < c->nwet; i++) {
        float y = top[i][0];
        int dry = 0;

        if (top[i][1] < y - ROCK_DROP) {
            dry = 1;                                            /* (no water there) */
        } else {
            y = top[i][1] < y - 0.01f ? top[i][1] : sea_near(c, sea, nsea, c->wet[i].at, y);       /* (under the shallows' sheet, or under the waves) */
        }
        c->wet[i].obj = c->v[c->wet[i].tri * 3u].obj;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: rock in water at %.0f %.0f: card %.2f set down to %.2f%s\n", (double)c->wet[i].at[0], (double)c->wet[i].at[2],
                    (double)c->wet[i].at[1], (double)y, dry ? " (no water)" : "");
        }
        if (y >= c->wet[i].at[1] - ROCK_DROP) {
            set_down(c, &c->wet[i], y - c->wet[i].at[1], dry, y + 0.01f);
        }
    }
    free(top);
    free(by_x);
    free(sea);
    return 0;
}
