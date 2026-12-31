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

void bmap_ground_shoal(BmapScene *s, float (*tri)[9], unsigned n)
{
    Priv *g = (Priv *)s->priv;

    if (g == NULL) {
        free(tri);
        return;
    }
    free(g->shoal);
    g->shoal = tri;
    g->nshoal = n;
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

    for (i = 0; g != NULL && i < g->nshoal; i++) {
        const float *a = g->shoal[i], *b = a + 3, *c = a + 6;
        const float area = (b[0] - a[0]) * (c[2] - a[2]) - (b[2] - a[2]) * (c[0] - a[0]);
        float w0, w1, w2;

        if (area == 0.0f) {
            continue;
        }
        w0 = ((b[0] - x) * (c[2] - z) - (b[2] - z) * (c[0] - x)) / area;
        w1 = ((c[0] - x) * (a[2] - z) - (c[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 >= -1e-4f && w1 >= -1e-4f && w2 >= -1e-4f) {
            const float h = w0 * a[1] + w1 * b[1] + w2 * c[1];

            best = h > best && fabsf(h - y) <= MAX_STEP ? h : best;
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
