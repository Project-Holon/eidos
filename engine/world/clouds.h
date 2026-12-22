/*
 * engine/world/clouds.h -- the clouds' pattern: the battles' sky (engine/world/map/clouds.c) and the field's, past a
 * map's edge (sdk/field_clouds.c), are the same clouds.
 */

#ifndef EIDOS_WORLD_CLOUDS_H
#define EIDOS_WORLD_CLOUDS_H

#define CLOUD_TEX 64            /* cells a side of the cloud picture, repeating               */
#define CLOUD_CELL 24.0f        /* map units a cell                                          */
#define CLOUD_COVER 0.50f       /* the noise over which a cell is cloud: about two fifths of the sky */
#define CLOUD_DRIFT 120.0f      /* seconds for the clouds to drift one picture's width         */

static inline unsigned cloud_hash(unsigned x, unsigned y)
{
    unsigned h = x * 374761393u + y * 668265263u;

    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Smooth noise on a 64-cell ring (tiles), 0..1, from a lattice `step` cells apart; `seed` picks the pattern. */
static inline float cloud_noise(int x, int y, int step, unsigned seed)
{
    const int n = CLOUD_TEX / step;
    const int gx = x / step, gy = y / step;
    const float fx = (float)(x % step) / (float)step, fy = (float)(y % step) / (float)step;
    float v[4];
    int k;

    for (k = 0; k < 4; k++) {
        const unsigned cx = (unsigned)((gx + (k & 1)) % n), cy = (unsigned)((gy + (k >> 1)) % n);

        v[k] = (float)(cloud_hash(cx + 17u * (unsigned)step + 7919u * seed, cy + 104729u * seed) & 0xFFFFu) / 65535.0f;
    }
    {
        const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
        const float a = v[0] + (v[1] - v[0]) * sx, b = v[2] + (v[3] - v[2]) * sx;

        return a + (b - a) * sy;
    }
}

/* A cell's noise in the zone's own pattern: two octaves, big banks of cloud with ragged edges. */
static inline float cloud_at(int x, int y, unsigned zone)
{
    return 0.7f * cloud_noise(x, y, 16, zone + 1u) + 0.3f * cloud_noise(x, y, 4, zone + 1u);
}

#endif
