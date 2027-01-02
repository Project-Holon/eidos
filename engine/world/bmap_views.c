/*
 * engine/world/bmap_views.c -- measured views for the places nobody placed by
 * hand (docs/battle-backdrop.md, "Measured views").
 *
 * battle_views.tsv holds views for the rows of the spot table that are on
 * Auto.  Each was measured beforehand by the battle's own drawing rules:
 * both Pokemon in sight, their ground level, no edge of the map.  A view is
 * the same picture wherever the player stands, so the tiles round the start
 * it was found for share it, as long as it is near and on their floor.
 *
 * battle_views_use.tsv lists the starts that take one: those where the
 * search's own place was measured and hides a Pokemon, shows the map's edge,
 * stands on another level or goes far away.  Every other start keeps the
 * search.
 */

#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "bmap_views.h"

static const BmapMeasured k_view[] = {
#include "battle_views_tsv.inc"
};
#define VIEWS ((int)(sizeof k_view / sizeof k_view[0]))

/* A run of tiles of one row, west to east: a hex digit a tile, a bit a facing (1 north, 2 west, 4 south, 8 east). */
typedef struct UseRun {
    char row[16];
    short x, z;
    const char *facings;
} UseRun;
static const UseRun k_use[] = {
#include "battle_views_use.inc"
};
#define USES ((int)(sizeof k_use / sizeof k_use[0]))

#define GAME_APART 17.0f                /* the two Pokemon's slots in the game's own battle (engine/world/place/place.h) */

int bmap_views_count(void)
{
    return VIEWS;
}

const BmapMeasured *bmap_views_at(int i)
{
    return i >= 0 && i < VIEWS ? &k_view[i] : NULL;
}

int bmap_views_wanted(const char *row, float px, float pz, unsigned facing)
{
    const int x = (int)floorf(px / 16.0f), z = (int)floorf(pz / 16.0f);
    const unsigned bit = 1u << (((facing & 0xFFFFu) + 0x2000u) / 0x4000u & 3u);
    int i;

    for (i = 0; i < USES; i++) {
        const UseRun *k = &k_use[i];

        if (k->z == z && x >= k->x && x < k->x + (int)strlen(k->facings) && strcmp(k->row, row) == 0) {
            const char c = k->facings[x - k->x];

            return (((unsigned)(c <= '9' ? c - '0' : c - 'a' + 10)) & bit) != 0u;
        }
    }
    return 0;
}

/* What it costs to take the view from (px, pz): the way to it, and how far the battle turns from where the player looks. */
static float view_cost(const BmapMeasured *v, float px, float pz, float face)
{
    const float d = sqrtf((v->x - px) * (v->x - px) + (v->z - pz) * (v->z - pz)) / 16.0f;
    const float turn = fabsf(fmodf(v->angle - face + 540.0f, 360.0f) - 180.0f);

    if (d > BMAP_MEASURED_TILES) {
        return -1.0f;
    }
    return 0.15f * d + 0.003f * turn + v->cost;
}

int bmap_views_find(const BmapSpot *e, float px, int has_py, float py, float pz, unsigned facing, BmapWaterAt water,
                     const void *map, BmapPlaceSpec *out)
{
    const float face = (float)(facing & 0xFFFFu) * 360.0f / 65536.0f;
    float low = 0.0f;
    int i, best = -1, surf;

    if (e == NULL || e->mode != BMAP_SPOT_AUTO || e->ok) {
        return -1;
    }
    surf = water != NULL && has_py ? water(map, px, pz, py) != 0 : -1;
    for (i = 0; i < VIEWS; i++) {
        const BmapMeasured *v = &k_view[i];
        float c;

        if (strcmp(v->row, e->id) != 0 || (has_py && fabsf(v->y - py) > BMAP_MEASURED_LEVEL)) {
            continue;
        }
        if (fabsf(v->from_x - px) < 8.0f && fabsf(v->from_z - pz) < 8.0f) {
            best = i;
            break;
        }
        if (v->alone) {
            continue;
        }
        c = view_cost(v, px, pz, face);
        if (c >= 0.0f && (best < 0 || c < low) && (surf < 0 || (water(map, v->x, v->z, v->y) != 0) == surf)) {
            best = i;
            low = c;
        }
    }
    if (best < 0) {
        return -1;
    }
    out->px = k_view[best].x;
    out->pz = k_view[best].z;
    out->facing = (unsigned)(k_view[best].angle * 65536.0f / 360.0f + 0.5f) & 0xFFFFu;
    out->foe_dz = k_view[best].apart - GAME_APART;
    out->reach = -1;                    /* right there, no search */
    out->turn = out->no_back = out->has_rect = out->has_area = out->by_player = out->sight = 0;
    out->spot_floor = 1;
    return best;
}

int bmap_views_apply(const BmapSpot *e, float px, int has_py, float py, float pz, unsigned facing, BmapWaterAt water,
                     const void *map, BmapPlaceSpec *out)
{
    return e != NULL && bmap_views_wanted(e->id, px, pz, facing)
               ? bmap_views_find(e, px, has_py, py, pz, facing, water, map, out) : -1;
}
