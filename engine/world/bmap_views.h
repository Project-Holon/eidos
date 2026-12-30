/*
 * engine/world/bmap_views.h -- measured views for the places nobody placed by
 * hand (bmap_views.c, docs/battle-backdrop.md).
 */

#ifndef EIDOS_ENGINE_WORLD_BMAP_VIEWS_H
#define EIDOS_ENGINE_WORLD_BMAP_VIEWS_H

#include "bmap_spots.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BMAP_MEASURED_TILES 4.0f        /* a view this far from the player is still theirs */
#define BMAP_MEASURED_LEVEL 8.5f        /* ... and on the same floor (map units) */

/* A row on Auto that nobody checked, a single battle: the measured view for the player's place, over the placement
 * bmap_spots_spec gave.  py: the player's height, has_py 0 when it is not known.  water: whether the ground of `map` at a
 * place and height is water; the player on land then takes no view on the water, nor one who surfs a view on land (NULL:
 * not asked).  Only the start a view was found for takes it whatever it is.  Returns the view's number in the table, or
 * -1: none is near enough, or the start is not on the list (bmap_views_wanted); `out` is untouched
 * and the search looks for a place. */
typedef int (*BmapWaterAt)(const void *map, float x, float z, float y);
int bmap_views_apply(const BmapSpot *e, float px, int has_py, float py, float pz, unsigned facing, BmapWaterAt water,
                     const void *map, BmapPlaceSpec *out);

/* The same for any start, on the list or not. */
int bmap_views_find(const BmapSpot *e, float px, int has_py, float py, float pz, unsigned facing, BmapWaterAt water,
                     const void *map, BmapPlaceSpec *out);

/* The start's tile and facing are on the list of those that take a measured view: the search's own place has a fault. */
int bmap_views_wanted(const char *row, float px, float pz, unsigned facing);

/* The table: its size and one view (tests). */
typedef struct BmapMeasured {
    char row[16];
    float y;                            /* the height of the ground the view is for */
    float x, z, angle, apart;           /* the own Pokemon's place, the facing in degrees, the two Pokemon's distance */
    float cost;                         /* what is less than perfect in it (0: nothing), in the unit of ten tiles' way */
    float from_x, from_z;               /* the start it was measured for: that tile takes it before any other; -1: any */
    int alone;                          /* only for that start: too poor for its neighbours, or on the other side of
                                         * the waterline */
} BmapMeasured;
int bmap_views_count(void);
const BmapMeasured *bmap_views_at(int i);

#ifdef __cplusplus
}
#endif

#endif
