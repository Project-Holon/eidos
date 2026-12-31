/*
 * engine/world/place/level.c -- does every Pokemon of a battle stand on the ground the player stands on?  A bridge and
 * what lies under it are two grounds, so are the two sides of a cliff, and the water and its shore.
 */

#include "place.h"

#define NEAR_STEP 8.5f              /* half a tile up or down is the player's own ground (map units) */
#define FAR_STEP 16.5f              /* a whole one only where a slope or stairs lead there */
#define SLOPE_STEP 2.5f             /* the ground this much lower or higher under a foot: it hangs over it, its shadow beside it (map units) */
#define SLOPE_FOOT 8.0f             /* ... as far as a wide one's feet stand from its middle */
#define FOOT 1.5f                   /* what a Pokemon stands on: cells of its figure to each side of its middle */
#define WALK 24                     /* how far the slopes are followed from the player (tiles) */
#define SIDE (2 * WALK + 1)

static struct {
    const BmapScene *s;
    float k, x, y, z, off;
    int rule, water, flat;
    int tx, tz;                             /* the player's tile */
    unsigned char walk[SIDE * SIDE][2];     /* by tile and height (bmap_tile_planes): the player gets there on foot */
} g_level;

/* The tiles the player reaches without a step of more than half a tile, no more than FAR_STEP and a half up or down. */
static void walk_begin(void)
{
    static int todo[SIDE * SIDE * 2];
    static const int way[4][2] = { { 1, 0 }, { -1, 0 }, { 0, 1 }, { 0, -1 } };
    float y[2];
    int n = 0, i, j, p;

    memset(g_level.walk, 0, sizeof g_level.walk);
    p = bmap_tile_planes(g_level.s, g_level.x, g_level.z, y);
    for (i = 0; i < p; i++) {
        if (fabsf(y[i] - g_level.y) <= NEAR_STEP && n == 0) {
            g_level.walk[WALK * SIDE + WALK][i] = 1;
            todo[n++] = 2 * (WALK * SIDE + WALK) + i;
        }
    }
    for (i = 0; i < n; i++) {
        const int at = todo[i] / 2, cx = at % SIDE, cz = at / SIDE;
        const float mx = ((float)(g_level.tx + cx - WALK) + 0.5f) * 16.0f, mz = ((float)(g_level.tz + cz - WALK) + 0.5f) * 16.0f;
        float y0;

        (void)bmap_tile_planes(g_level.s, mx, mz, y);
        y0 = y[todo[i] & 1];
        for (j = 0; j < 4; j++) {
            const int nx = cx + way[j][0], nz = cz + way[j][1], to = nz * SIDE + nx;
            int q;

            if (nx < 0 || nz < 0 || nx >= SIDE || nz >= SIDE
                || bmap_tile(g_level.s, mx + 16.0f * (float)way[j][0], mz + 16.0f * (float)way[j][1]) == BMAP_TILE_BLOCKED) {
                continue;
            }
            p = bmap_tile_planes(g_level.s, mx + 16.0f * (float)way[j][0], mz + 16.0f * (float)way[j][1], y);
            for (q = 0; q < p; q++) {
                if (!g_level.walk[to][q] && fabsf(y[q] - y0) <= NEAR_STEP && fabsf(y[q] - g_level.y) <= FAR_STEP + NEAR_STEP) {
                    g_level.walk[to][q] = 1;
                    todo[n++] = 2 * to + q;
                }
            }
        }
    }
}

void bmap_level_begin(const BmapScene *s, const BmapPlaceSpec *sp, float k)
{
    g_level.s = s;
    g_level.k = k;
    g_level.x = sp->px;
    g_level.z = sp->pz;
    g_level.y = bmap_stand_y(s, sp->px, sp->pz);
    g_level.water = bmap_water_at(s, sp->px, sp->pz, g_level.y);
    g_level.rule = sp->doubles >= 0 && sp->doubles < 4 ? sp->doubles : 0;
    g_level.tx = (int)floorf(sp->px / 16.0f);
    g_level.tz = (int)floorf(sp->pz / 16.0f);
    g_level.flat = 0;
    walk_begin();
}

/* Does a slope or do stairs lead from the player to the ground at x, z, which is y high? */
static int leads_to(float x, float z, float y)
{
    const int cx = (int)floorf(x / 16.0f) - g_level.tx + WALK, cz = (int)floorf(z / 16.0f) - g_level.tz + WALK;
    float h[2];
    int i, n;

    if (cx < 0 || cz < 0 || cx >= SIDE || cz >= SIDE) {
        return 0;
    }
    n = bmap_tile_planes(g_level.s, x, z, h);
    for (i = 0; i < n; i++) {
        if (g_level.walk[cz * SIDE + cx][i] && fabsf(h[i] - y) <= NEAR_STEP) {
            return 1;
        }
    }
    return 0;
}

/* (any: the first fault found is enough) */
static int faults(float x, float z, double a, float *most, int any)
{
    static const float ring[8][2] = { { 1.0f, 0.0f }, { -1.0f, 0.0f }, { 0.0f, 1.0f }, { 0.0f, -1.0f },
                                      { 0.7f, 0.7f }, { -0.7f, 0.7f }, { 0.7f, -0.7f }, { -0.7f, -0.7f } };
    const BmapScene *s = g_level.s;
    const float ca = (float)cos(a), sa = (float)sin(a);
    const int n = k_bmap_nslots[g_level.rule];
    int i, j, wrong = 0;

    for (i = 0; i < n && !(any && wrong); i++) {
        const int own = i < n / 2;
        const float at[3] = { k_bmap_slots[g_level.rule][i][0], GROUND_Y, k_bmap_slots[g_level.rule][i][1] };
        const float foot = FOOT * FIG_CELL * PIXEL * (own ? 2.0f : 1.0f) * bmap_mon_size(at) / g_level.k;
        const float bx = at[0] / g_level.k, bz = (at[2] - (own ? 0.0f : g_bmap_foe_dz) - PLACE_SZ) / g_level.k;
        const float mx = x + ca * bx + sa * bz, mz = z - sa * bx + ca * bz, y = bmap_stand_y(s, mx, mz), off = fabsf(y - g_level.y);

        if (most != NULL) {
            *most = place_maxf(i == 0 ? 0.0f : *most, off);
        }
        wrong |= off > NEAR_STEP && (off > FAR_STEP || !leads_to(mx, mz, y)) ? FEET_HEIGHT : 0;
        wrong |= bmap_water_at(s, mx, mz, y) != g_level.water ? FEET_WATER : 0;
        for (j = 0; j < 8 && !(wrong & (any ? ~0 : FEET_EDGE)); j++) {
            const float px = mx + foot * ring[j][0], pz = mz + foot * ring[j][1];
            int hit = 1;
            const float h = g_level.water ? bmap_stand_y(s, px, pz) : bmap_feet_floor(s, px, pz, y + NEAR_STEP, &hit);

            if (!hit || fabsf(h - y) > NEAR_STEP) {
                wrong |= FEET_EDGE;
            }
        }
        wrong |= g_level.flat && !g_level.water && off > g_level.off + 0.5f ? FEET_SLOPE : 0;
        for (j = 0; g_level.flat && !g_level.water && j < 8 && !(wrong & (any ? ~0 : FEET_SLOPE)); j++) {
            int hit = 0;
            const float h = bmap_feet_floor(s, mx + SLOPE_FOOT * ring[j][0], mz + SLOPE_FOOT * ring[j][1], y + NEAR_STEP, &hit);

            wrong |= hit && fabsf(h - y) > SLOPE_STEP ? FEET_SLOPE : 0;
        }
    }
    return wrong;
}

void bmap_level_flat(int on, float off)
{
    g_level.flat = on;
    g_level.off = place_maxf(off, SLOPE_STEP);
}

int bmap_level_wrong(float x, float z, double a, float *most)
{
    return faults(x, z, a, most, 0);
}

int bmap_level_bad(float x, float z, double a)
{
    return faults(x, z, a, NULL, 1) != 0;
}
