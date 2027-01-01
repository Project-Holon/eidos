/*
 * games/bw2/world/battle_views.c -- no measured views of the battle places yet
 * (engine/world/bmap_views.h): the table in engine/world/ is Black's and
 * White's, by their rows and places.  The search picks every view here.
 */
#include "bmap_views.h"

int bmap_views_count(void)
{
    return 0;
}

int bmap_views_apply(const BmapSpot *e, float px, int has_py, float py, float pz, unsigned facing, BmapWaterAt water,
                     const void *map, BmapPlaceSpec *out)
{
    (void)e;
    (void)px;
    (void)has_py;
    (void)py;
    (void)pz;
    (void)facing;
    (void)water;
    (void)map;
    (void)out;
    return -1;
}
