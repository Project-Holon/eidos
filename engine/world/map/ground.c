/*
 * engine/world/map/ground.c -- the ground under a point of a built scene: the
 * index behind bmap_ground_y and bmap_tile_height.
 */

#include "map.h"
#include "../sunk/sunk.h"

static float ground_at(const Priv *g, float x, float z, int *hit)
{
    int cx = (int)floorf(x / TILE) - g->gx0, cz = (int)floorf(z / TILE) - g->gz0;
    float lowest = 1e30f, found[64], wet[16], best;
    unsigned nf = 0, nw = 0, i, j;

    *hit = 0;
    if (cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh) {
        return 0.0f;
    }
    j = (unsigned)(cz * g->gw + cx);
    for (i = g->start[j]; i < g->start[j + 1u]; i++) {
        const GTri *t = &g->tri[g->idx[i]];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
        float w0, w1, w2;

        if (area == 0.0f || (t->placed && !g->has_ref)) {
            continue;                   /* a table top is no floor without a height to go by */
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 >= -1e-4f && w1 >= -1e-4f && w2 >= -1e-4f && nf < 64u) {
            float h = w0 * a[1] + w1 * b[1] + w2 * cc[1];

            if (t->water) {
                if (nw < 16u) {
                    wet[nw++] = h;
                }
                continue;
            }
            found[nf++] = h;
            if (h < lowest) {
                lowest = h;
            }
        }
    }
    best = -1e30f;
    if (g->has_ref) {
        /* the surface nearest the player's own height: a room's floor, not
         * the wall tops or a walkway above it */
        float bd = 1e30f;

        for (i = 0; i < nf; i++) {
            float dd = fabsf(found[i] - g->ref);

            if (dd < bd - 0.01f || (dd < bd + 0.01f && found[i] > best)) {
                bd = dd;
                best = found[i];
            }
        }
    } else {
        for (i = 0; i < nf; i++) {
            if (found[i] <= lowest + MAX_STEP && found[i] > best) {
                best = found[i];
            }
        }
    }
    if (nf == 0u && nw == 0u) {
        return 0.0f;
    }
    {
        /* the water over it, the highest within WATER_MAX (or the water
         * alone, nothing solid under it in the map) */
        float top = nf > 0u ? best : -1e30f;

        for (i = 0; i < nw; i++) {
            if (wet[i] > top && (nf == 0u || wet[i] - best <= WATER_MAX)) {
                top = wet[i];
            }
        }
        best = top;
    }
    *hit = 1;
    return best;
}

static void build_walk(Ctx *c, Priv *g)
{
    int x0 = 1 << 30, z0 = 1 << 30, x1 = -(1 << 30), z1 = -(1 << 30);
    size_t i;

    for (i = 0; i < c->nwalk; i++) {
        x0 = c->walk[i].cx < x0 ? c->walk[i].cx : x0;
        z0 = c->walk[i].cz < z0 ? c->walk[i].cz : z0;
        x1 = c->walk[i].cx > x1 ? c->walk[i].cx : x1;
        z1 = c->walk[i].cz > z1 ? c->walk[i].cz : z1;
    }
    if (c->nwalk == 0u) {
        return;
    }
    g->wx0 = x0 * 32;
    g->wz0 = z0 * 32;
    g->ww = (x1 - x0 + 1) * 32;
    g->wh = (z1 - z0 + 1) * 32;
    g->walk = (u8 *)calloc((size_t)g->ww * (size_t)g->wh, 1);    /* BMAP_TILE_NONE */
    if (g->walk == NULL) {
        return;
    }
    {
        int pl;
        size_t q;

        for (pl = 0; pl < 2; pl++) {
            g->wy[pl] = (float *)malloc((size_t)g->ww * (size_t)g->wh * sizeof(float));
            g->wenc[pl] = (u8 *)calloc((size_t)g->ww * (size_t)g->wh, 1);
            for (q = 0; g->wy[pl] != NULL && q < (size_t)g->ww * (size_t)g->wh; q++) {
                g->wy[pl][q] = TILE_NO_Y;
            }
        }
    }
    for (i = 0; i < c->nwalk; i++) {
        const WalkChunk *w = &c->walk[i];
        int r, pl;

        for (r = 0; r < 32; r++) {
            const size_t to = (size_t)((w->cz - z0) * 32 + r) * (size_t)g->ww + (size_t)((w->cx - x0) * 32);

            memcpy(&g->walk[to], &w->cls[r * 32], 32);
            for (pl = 0; pl < 2; pl++) {
                if (g->wy[pl] != NULL && g->wenc[pl] != NULL) {
                    memcpy(&g->wy[pl][to], &w->y[pl][r * 32], 32 * sizeof(float));
                    memcpy(&g->wenc[pl][to], &w->enc[pl][r * 32], 32);
                }
            }
        }
    }
    if (sunk_on()) {
        int (*at)[2] = (int (*)[2])malloc(c->nwalk * sizeof *at);

        for (i = 0; at != NULL && i < c->nwalk; i++) {
            at[i][0] = (c->walk[i].cx - x0) * 32;
            at[i][1] = (c->walk[i].cz - z0) * 32;
        }
        if (at != NULL) {
            sunk_tiles_done(c, g, (unsigned)c->nwalk, (const int (*)[2])at, g->ww, g->wh);
        }
        free(at);
    }
}

void bmap_build_ground(Ctx *c, BmapScene *s, float px, float pz)
{
    Priv *g = (Priv *)calloc(1, sizeof *g);
    float mnx = 1e30f, mnz = 1e30f, mxx = -1e30f, mxz = -1e30f;
    unsigned i, k, cells;
    unsigned *fill;
    int hit;

    if (g == NULL) {
        return;
    }
    s->priv = g;
    {
        /* (a builder's faces were surfaces for the placed models only: the battle's ground is the map's own, as it
         * was before they were kept) */
        size_t w = 0, r;

        for (r = 0; r < c->ngt; r++) {
            if (!c->gt[r].made) {
                c->gt[w++] = c->gt[r];
            }
        }
        c->ngt = w;
    }
    if (c->ngt > 0u) {
        GTri *t = (GTri *)realloc(c->gt, c->ngt * sizeof *t);     /* (the room it has left is given back) */

        c->gt = t != NULL ? t : c->gt;
    }
    g->tri = c->gt;                      /* ownership moves to the scene */
    g->ntri = (unsigned)c->ngt;
    c->gt = NULL;
    for (i = 0; i < g->ntri; i++) {
        for (k = 0; k < 3u; k++) {
            const float *p = g->tri[i].p[k];

            mnx = p[0] < mnx ? p[0] : mnx;
            mxx = p[0] > mxx ? p[0] : mxx;
            mnz = p[2] < mnz ? p[2] : mnz;
            mxz = p[2] > mxz ? p[2] : mxz;
        }
    }
    if (g->ntri == 0u) {
        return;
    }
    g->gx0 = (int)floorf(mnx / TILE);
    g->gz0 = (int)floorf(mnz / TILE);
    g->gw = (int)floorf(mxx / TILE) - g->gx0 + 1;
    g->gh = (int)floorf(mxz / TILE) - g->gz0 + 1;
    cells = (unsigned)(g->gw * g->gh);
    g->start = (unsigned *)calloc(cells + 1u, sizeof(unsigned));
    fill = (unsigned *)calloc(cells + 1u, sizeof(unsigned));
    if (g->start == NULL || fill == NULL) {
        free(fill);
        free(g->start);
        g->start = NULL;
        g->ntri = 0;
        return;
    }
    for (k = 0; k < 2u; k++) {
        unsigned total = 0;

        if (k == 1u) {
            unsigned acc = 0;

            for (i = 0; i < cells; i++) {
                unsigned n = g->start[i];

                g->start[i] = acc;
                acc += n;
            }
            g->start[cells] = acc;
            g->idx = (unsigned *)malloc((acc ? acc : 1u) * sizeof(unsigned));
            if (g->idx == NULL) {
                free(fill);
                free(g->start);
                g->start = NULL;
                g->ntri = 0;
                return;
            }
        }
        for (i = 0; i < g->ntri; i++) {
            const GTri *t = &g->tri[i];
            float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
            int x0, x1, z0, z1, x, z;

            for (total = 0; total < 3u; total++) {
                lx = t->p[total][0] < lx ? t->p[total][0] : lx;
                hx = t->p[total][0] > hx ? t->p[total][0] : hx;
                lz = t->p[total][2] < lz ? t->p[total][2] : lz;
                hz = t->p[total][2] > hz ? t->p[total][2] : hz;
            }
            x0 = (int)floorf(lx / TILE) - g->gx0;
            x1 = (int)floorf(hx / TILE) - g->gx0;
            z0 = (int)floorf(lz / TILE) - g->gz0;
            z1 = (int)floorf(hz / TILE) - g->gz0;
            for (z = z0; z <= z1; z++) {
                for (x = x0; x <= x1; x++) {
                    unsigned j = (unsigned)(z * g->gw + x);

                    if (k == 0u) {
                        g->start[j]++;
                    } else {
                        g->idx[g->start[j] + fill[j]++] = i;
                    }
                }
            }
        }
    }
    free(fill);
    g->fallback = ground_at(g, px, pz, &hit);
    build_walk(c, g);
}

float bmap_ground_y(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int hit;
    float h;

    if (g == NULL || g->start == NULL) {
        return 0.0f;
    }
    h = ground_at(g, x, z, &hit);
    return hit ? h : g->fallback;
}

void bmap_ground_shoal_free(Priv *g)
{
    free(g->shoal);
    free(g->sstart);
    free(g->sidx);
    g->shoal = NULL;
    g->sstart = g->sidx = NULL;
    g->nshoal = g->nswide = 0;
}

/* The search for a battle's place asks for the ground many hundred thousand times, and a coast has thousands of these
 * triangles.  So each tile has the list of those over it.  The answer is the one that asking all of them gives, to the
 * last bit: shoal_over takes a point a little outside a triangle too (its shares down to -1e-4, and what the sums round
 * off), so a triangle is listed SHOAL_EDGE further than it reaches, and one so thin that rounding could let in a point
 * further away than that is asked for every point (shoal_far). */
#define SHOAL_EDGE  1.0f        /* map units */
#define SHOAL_REACH 2048.0f     /* a point further than this from all of them asks each one, as without the lists */
#define SHOAL_CELLS (1 << 22)

/* Can shoal_over take a point that is SHOAL_EDGE to `far` map units outside the triangle's box?  A point d outside the
 * box (sides up to e) has a share of -d / 2e or less.  Rounding moves a computed share by less than 32 u (d + e)^2 / area
 * (u: half a unit in a float's last place), and the area's own rounding, kept under a half, at most halves the share.
 * The bound is a line against a parabola in d: where both ends hold, all between them do. */
static int shoal_far(const float *t, float far)
{
    const double ux = (double)t[3] - t[0], uz = (double)t[5] - t[2], vx = (double)t[6] - t[0], vz = (double)t[8] - t[2];
    const double area = fabs(ux * vz - uz * vx), u = 1.0 / 16777216.0;
    const double ex = fmax(fmax(fabs(ux), fabs(vx)), fabs(ux - vx)), ez = fmax(fmax(fabs(uz), fabs(vz)), fabs(uz - vz));
    const double e = fmax(ex, ez), at[2] = { SHOAL_EDGE, far };
    int i;

    if (!(area > 16.0 * u * e * e)) {
        return 1;
    }
    for (i = 0; i < 2; i++) {
        if (!(at[i] / (4.0 * e) > 1e-4 + 32.0 * u * (at[i] + e) * (at[i] + e) / area)) {
            return 1;
        }
    }
    return 0;
}

static void shoal_index(Priv *g)
{
    float x0 = 1e30f, z0 = 1e30f, x1 = -1e30f, z1 = -1e30f, far;
    unsigned i, k, cells, sum = 0;
    u8 *wide;

    for (i = 0; i < g->nshoal * 3u; i++) {
        const float *p = &g->shoal[i / 3u][i % 3u * 3u];

        x0 = p[0] < x0 ? p[0] : x0;
        x1 = p[0] > x1 ? p[0] : x1;
        z0 = p[2] < z0 ? p[2] : z0;
        z1 = p[2] > z1 ? p[2] : z1;
    }
    if (g->nshoal == 0u || !(x1 - x0 < 65536.0f && z1 - z0 < 65536.0f)) {
        return;
    }
    g->sx0 = (int)floorf((x0 - SHOAL_EDGE) / TILE);
    g->sz0 = (int)floorf((z0 - SHOAL_EDGE) / TILE);
    g->sw = (int)floorf((x1 + SHOAL_EDGE) / TILE) - g->sx0 + 1;
    g->sh = (int)floorf((z1 + SHOAL_EDGE) / TILE) - g->sz0 + 1;
    if (g->sw > SHOAL_CELLS / g->sh) {
        return;
    }
    far = SHOAL_REACH + TILE * (float)(g->sw > g->sh ? g->sw : g->sh);
    cells = (unsigned)g->sw * (unsigned)g->sh;
    g->sstart = (unsigned *)calloc(cells + 2u, sizeof(unsigned));
    wide = (u8 *)malloc(g->nshoal);
    for (i = 0; wide != NULL && i < g->nshoal; i++) {
        wide[i] = (u8)shoal_far(g->shoal[i], far);
    }
    /* first how many a tile has (one place further on: the second pass moves each start up to the next one's) */
    for (k = 0; g->sstart != NULL && wide != NULL && k < 2u; k++) {
        if (k == 1u) {
            for (i = 0; i <= cells + 1u; i++) {
                const unsigned n = g->sstart[i];

                g->sstart[i] = sum;
                sum += n;
            }
            g->sidx = (unsigned *)malloc((sum ? sum : 1u) * sizeof(unsigned));
            if (g->sidx == NULL) {
                break;
            }
        }
        for (i = 0; i < g->nshoal; i++) {
            const float *t = g->shoal[i];
            int cx0 = 0, cx1 = 0, cz0 = 0, cz1 = 0, x, z;

            if (!wide[i]) {
                cx0 = (int)floorf((fminf(fminf(t[0], t[3]), t[6]) - SHOAL_EDGE) / TILE) - g->sx0;
                cx1 = (int)floorf((fmaxf(fmaxf(t[0], t[3]), t[6]) + SHOAL_EDGE) / TILE) - g->sx0;
                cz0 = (int)floorf((fminf(fminf(t[2], t[5]), t[8]) - SHOAL_EDGE) / TILE) - g->sz0;
                cz1 = (int)floorf((fmaxf(fmaxf(t[2], t[5]), t[8]) + SHOAL_EDGE) / TILE) - g->sz0;
            }
            for (z = cz0; z <= cz1; z++) {
                for (x = cx0; x <= cx1; x++) {
                    const unsigned c = wide[i] ? cells : (unsigned)(z * g->sw + x);

                    if (k == 0u) {
                        g->sstart[c]++;
                    } else {
                        g->sidx[g->sstart[c]++] = i;
                    }
                }
            }
        }
    }
    free(wide);
    if (g->sidx == NULL) {
        free(g->sstart);
        g->sstart = NULL;
        return;
    }
    memmove(g->sstart + 1, g->sstart, (cells + 1u) * sizeof(unsigned));     /* (each start is the end now) */
    g->sstart[0] = 0;
    g->nswide = g->sstart[cells + 1u] - g->sstart[cells];
}

void bmap_ground_shoal(BmapScene *s, float (*tri)[9], unsigned n)
{
    Priv *g = (Priv *)s->priv;

    if (g == NULL) {
        free(tri);
        return;
    }
    bmap_ground_shoal_free(g);
    g->shoal = tri;
    g->nshoal = tri != NULL ? n : 0u;
    shoal_index(g);
}

/* The highest of the heights over (x, z) that is within MAX_STEP of y: `best`, or triangle t's where that is higher. */
static inline float shoal_over(const float *t, float x, float z, float y, float best)
{
    const float *a = t, *b = a + 3, *c = a + 6;
    const float area = (b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]);
    float w0, w1, w2;

    if (area == 0.0f) {
        return best;
    }
    w0 = ((b[0] - x) * (c[2] - z) - (b[2] - z) * (c[0] - x)) / area;
    w1 = ((c[0] - x) * (a[2] - z) - (c[2] - z) * (a[0] - x)) / area;
    w2 = 1.0f - w0 - w1;
    if (w0 >= -1e-4f && w1 >= -1e-4f && w2 >= -1e-4f) {
        const float h = w0 * a[1] + w1 * b[1] + w2 * c[1];

        return h > best && fabsf(h - y) <= MAX_STEP ? h : best;
    }
    return best;
}

/* The index has the sea there, and not the sheet over it (a cut-out picture is no floor) nor its slope up to the sand; the
 * waves it has where the map does. */
float bmap_stand_y(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    const float y = bmap_ground_y(s, x, z);
    float best = -1e30f, solid;
    unsigned i;
    int hit;

    if (g != NULL && g->sidx != NULL && x > (float)g->sx0 * TILE - SHOAL_REACH && x < (float)(g->sx0 + g->sw) * TILE + SHOAL_REACH
        && z > (float)g->sz0 * TILE - SHOAL_REACH && z < (float)(g->sz0 + g->sh) * TILE + SHOAL_REACH) {
        const int cx = (int)floorf(x / TILE) - g->sx0, cz = (int)floorf(z / TILE) - g->sz0;
        const unsigned cells = (unsigned)g->sw * (unsigned)g->sh;

        if (cx >= 0 && cz >= 0 && cx < g->sw && cz < g->sh) {
            const unsigned c = (unsigned)(cz * g->sw + cx);

            for (i = g->sstart[c]; i < g->sstart[c + 1u]; i++) {
                best = shoal_over(g->shoal[g->sidx[i]], x, z, y, best);
            }
        }
        for (i = 0; i < g->nswide; i++) {
            best = shoal_over(g->shoal[g->sidx[g->sstart[cells] + i]], x, z, y, best);
        }
    } else {
        for (i = 0; g != NULL && i < g->nshoal; i++) {
            best = shoal_over(g->shoal[i], x, z, y, best);
        }
    }
    if (best < -1e29f) {
        return y;
    }
    solid = bmap_ground_below(s, x, z, y, &hit);
    return hit && solid > best ? solid : best;
}

void bmap_set_ref(BmapScene *s, float y)
{
    Priv *g = (Priv *)s->priv;

    if (g != NULL) {
        g->has_ref = 1;
        g->ref = y;
    }
}

/* Is a see-through sheet at the height h over (x, z) a floor, not water?  The mirrored glass of the Black Tower's rooms
 * lies over a room drawn upside down.  The map's own tile there says so: one walks on it, at that height, and it is no
 * water. */
#define GLASS_NEAR 1.0f

static int glass_floor(const BmapScene *s, float x, float z, float h)
{
    float level[2];
    int n = bmap_tile(s, x, z) != BMAP_TILE_OPEN || bmap_water_at(s, x, z, h) ? 0 : bmap_tile_planes(s, x, z, level);

    while (n > 0) {
        if (fabsf(level[--n] - h) <= GLASS_NEAR) {
            return 1;
        }
    }
    return 0;
}

/* (placed: placed models count too; glass: see-through floors too) */
static float surface_below(const BmapScene *s, float x, float z, float y, int placed, int glass, int *hit)
{
    const Priv *g = (const Priv *)s->priv;
    float best = -1e30f;
    int cx, cz;
    unsigned i, j;

    *hit = 0;
    if (g == NULL || g->start == NULL) {
        return 0.0f;
    }
    cx = (int)floorf(x / TILE) - g->gx0;
    cz = (int)floorf(z / TILE) - g->gz0;
    if (cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh) {
        return 0.0f;
    }
    j = (unsigned)(cz * g->gw + cx);
    for (i = g->start[j]; i < g->start[j + 1u]; i++) {
        const GTri *t = &g->tri[g->idx[i]];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
        float w0, w1, w2, h;

        if (area == 0.0f || (t->water && !glass) || (t->placed && !placed)) {
            continue;
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
            continue;
        }
        h = w0 * a[1] + w1 * b[1] + w2 * cc[1];
        if (h <= y + 0.5f && h > best && (!t->water || glass_floor(s, x, z, h))) {
            best = h;
        }
    }
    if (best < -1e29f) {
        return 0.0f;
    }
    *hit = 1;
    return best;
}

float bmap_ground_below(const BmapScene *s, float x, float z, float y, int *hit)
{
    return surface_below(s, x, z, y, 0, 0, hit);
}

float bmap_floor_below(const BmapScene *s, float x, float z, float y, int *hit)
{
    return surface_below(s, x, z, y, 1, 0, hit);
}

float bmap_feet_floor(const BmapScene *s, float x, float z, float y, int *hit)
{
    return surface_below(s, x, z, y, 1, 1, hit);
}

void bmap_clear_ref(BmapScene *s)
{
    Priv *g = (Priv *)s->priv;

    if (g != NULL) {
        g->has_ref = 0;
    }
}

int bmap_tile(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int tx, tz;

    if (g == NULL || g->walk == NULL) {
        return BMAP_TILE_NONE;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return BMAP_TILE_NONE;
    }
    return g->walk[(size_t)tz * (size_t)g->ww + (size_t)tx] & 3;
}

int bmap_tile_height(const BmapScene *s, float x, float z, float *y)
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, pick = -1;
    size_t at;

    if (g == NULL || g->walk == NULL || g->wy[0] == NULL || g->wy[1] == NULL || g->wenc[0] == NULL || g->wenc[1] == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f && (pick < 0 || ((g->wenc[pl][at] & LEVEL_WILD) && !(g->wenc[pick][at] & LEVEL_WILD)))) {
            pick = pl;
        }
    }
    if (pick < 0) {
        return 0;
    }
    *y = g->wy[pick][at];
    return 1;
}

int bmap_tile_planes(const BmapScene *s, float x, float z, float y[2])
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, n = 0;
    size_t at;

    if (g == NULL || g->walk == NULL || g->wy[0] == NULL || g->wy[1] == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f) {
            y[n++] = g->wy[pl][at];
        }
    }
    return n;
}

int bmap_tile_encounter(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int tx, tz;

    if (g == NULL || g->walk == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    return (g->walk[(size_t)tz * (size_t)g->ww + (size_t)tx] & BMAP_TILE_ENCOUNTER) != 0;
}

int bmap_water_at(const BmapScene *s, float x, float z, float y)
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, pick = -1;
    size_t at;

    if (g == NULL || g->walk == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2 && g->wy[0] != NULL && g->wy[1] != NULL && g->wenc[0] != NULL && g->wenc[1] != NULL; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f && (pick < 0 || fabsf(g->wy[pl][at] - y) < fabsf(g->wy[pick][at] - y))) {
            pick = pl;
        }
    }
    return pick < 0 ? (g->walk[at] & 3) == BMAP_TILE_WATER : (g->wenc[pick][at] & LEVEL_WATER) != 0;
}

/* The terrain id of the tile at (x, z), of the plane whose height is nearest `y`; -1: not known (sunk/sunk.c). */
int bmap_terrain_at(const BmapScene *s, float x, float z, float y)
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, pick = -1;
    size_t at;

    if (g == NULL || g->walk == NULL || g->wy[0] == NULL || g->wy[1] == NULL) {
        return -1;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return -1;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f && (pick < 0 || fabsf(g->wy[pl][at] - y) < fabsf(g->wy[pick][at] - y))) {
            pick = pl;
        }
    }
    return pick < 0 ? -1 : sunk_terrain(g, pick, (int)at);
}
