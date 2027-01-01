/*
 * tests/test_bmap_views.c -- the measured views (engine/world/bmap_views.c).
 *
 * No game data: the table is built into the program.  The checks:
 *
 *   - every view belongs to a row of the spot table and holds sane numbers;
 *   - the start a view was found for gets that view, at its place, angle and
 *     distance, with no search, when it is on the list of starts that take
 *     one (battle_views_use.tsv), and keeps the search when it is not;
 *   - a player on another floor, too far away, or in a battle of a row placed
 *     by hand or checked gets none, and the placement stays untouched;
 *   - a view kept for one start serves no other tile.
 */

#include <math.h>
#include <string.h>

#include "bmap_views.h"
#include "port_test.h"

static BmapSpot *row_of(const char *id)
{
    int i;

    for (i = 0; i < bmap_spots_count(); i++) {
        if (strcmp(bmap_spots_get(i)->id, id) == 0) {
            return bmap_spots_get(i);
        }
    }
    return NULL;
}

static int west_is_water(const void *map, float x, float z, float y)
{
    (void)z;
    (void)y;
    return x < *(const float *)map;
}

int main(void)
{
    int i, served = 0, kept = 0, wrong = 0, floor_bad = 0, far_bad = 0, alone_bad = 0, orphan = 0, odd = 0, autos = 0;
    BmapPlaceSpec sp, was;

    bmap_spots_set_user_path(NULL);
    BW_CHECK_EQ("there are views", bmap_views_count() > 100, 1);
    BW_CHECK_EQ("past the end", bmap_views_at(bmap_views_count()) == NULL, 1);
    for (i = 0; i < bmap_views_count(); i++) {
        const BmapMeasured *v = bmap_views_at(i);
        BmapSpot *r = row_of(v->row);
        int m;

        if (r == NULL) {
            orphan++;
            continue;
        }
        odd += !(v->apart >= 8.0f && v->apart <= 17.0f && v->angle >= 0.0f && v->angle < 360.0f && v->cost >= 0.0f);
        if (r->mode != BMAP_SPOT_AUTO || r->ok) {
            continue;                   /* placed by hand since: the row's own placement holds */
        }
        autos++;
        if (v->from_x >= 0.0f) {
            unsigned f;

            for (f = 0u; f < 0x10000u; f += 0x4000u) {
                bmap_spots_spec(r, v->from_x, v->from_z, f, &sp);
                was = sp;
                m = bmap_views_apply(r, v->from_x, 1, v->y, v->from_z, f, NULL, NULL, &sp);
                if (!bmap_views_wanted(r->id, v->from_x, v->from_z, f)) {
                    kept++;
                    wrong += m >= 0 || memcmp(&was, &sp, sizeof sp) != 0;
                    continue;
                }
                served++;
                if (m < 0 || bmap_views_at(m)->from_x != v->from_x || bmap_views_at(m)->from_z != v->from_z ||
                    sp.px != bmap_views_at(m)->x || sp.pz != bmap_views_at(m)->z || sp.reach != -1 ||
                    fabsf(sp.foe_dz + 17.0f - bmap_views_at(m)->apart) > 0.01f) {
                    wrong++;
                }
            }
        }
        /* no view is used from another floor, or from far away */
        bmap_spots_spec(r, v->x, v->z, 0u, &sp);
        was = sp;
        m = bmap_views_find(r, v->x, 1, v->y + 4000.0f, v->z, 0u, NULL, NULL, &sp);
        floor_bad += m >= 0 || memcmp(&was, &sp, sizeof sp) != 0;
        m = bmap_views_find(r, v->x + 40000.0f, 1, v->y, v->z, 0u, NULL, NULL, &sp);
        far_bad += m >= 0 || memcmp(&was, &sp, sizeof sp) != 0;
        /* one kept for its own start */
        m = bmap_views_find(r, v->from_x + 16.0f, 1, v->y, v->from_z, 0u, NULL, NULL, &sp);
        alone_bad += v->alone && m == i;
    }
    BW_CHECK_EQ("views without a row", orphan, 0);
    BW_CHECK_EQ("views with odd numbers", odd, 0);
    BW_CHECK_EQ("views in use", autos > 100, 1);
    BW_CHECK_EQ("starts with their own view", served > 50, 1);
    BW_CHECK_EQ("starts that keep the search's place", kept > 50, 1);
    BW_CHECK_EQ("a row without tiles", bmap_views_wanted("A0.0", 8.0f, 8.0f, 0u), 0);
    BW_CHECK_EQ("starts given another", wrong, 0);
    BW_CHECK_EQ("used from another floor", floor_bad, 0);
    BW_CHECK_EQ("used from far away", far_bad, 0);
    BW_CHECK_EQ("a start's own view used by its neighbour", alone_bad, 0);

    for (i = 0; i < bmap_views_count(); i++) {
        const BmapMeasured *v = bmap_views_at(i);
        BmapSpot *r = row_of(v->row);

        if (r != NULL && r->mode == BMAP_SPOT_AUTO && !r->ok) {
            r->ok = 1;                  /* checked: as it is */
            BW_CHECK_EQ("a checked row", bmap_views_find(r, v->x, 1, v->y, v->z, 0u, NULL, NULL, &sp), -1);
            r->ok = 0;
            r->mode = BMAP_SPOT_FIXED;  /* the user's own placement wins */
            BW_CHECK_EQ("a row placed by hand", bmap_views_find(r, v->x, 1, v->y, v->z, 0u, NULL, NULL, &sp), -1);
            break;
        }
    }
    /* land and water: every place left of `line` is water */
    {
        int crossed = 0, taken = 0;

        for (i = 0; i < bmap_views_count(); i++) {
            const BmapMeasured *v = bmap_views_at(i);
            BmapSpot *r = row_of(v->row);
            float line = v->x + 8.0f;
            int m;

            if (r == NULL || r->mode != BMAP_SPOT_AUTO || r->ok) {
                continue;
            }
            m = bmap_views_find(r, v->x + 17.0f, 1, v->y, v->z, 0u, west_is_water, &line, &sp);
            if (m >= 0 && !(fabsf(bmap_views_at(m)->from_x - v->x - 17.0f) < 8.0f && fabsf(bmap_views_at(m)->from_z - v->z) < 8.0f)) {
                taken++;
                crossed += bmap_views_at(m)->x < line;
            }
        }
        BW_CHECK_EQ("starts beside water with a view", taken > 20, 1);
        BW_CHECK_EQ("a view on the other side of the waterline", crossed, 0);
    }
    BW_CHECK_EQ("no row", bmap_views_apply(NULL, 0.0f, 0, 0.0f, 0.0f, 0u, NULL, NULL, &sp), -1);
    BW_REPORT("test_bmap_views");
}
