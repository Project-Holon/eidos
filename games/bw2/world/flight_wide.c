/*
 * games/bw2/world/flight_wide.c -- the flight over Aspertia City at the start
 * of the game, for wide pictures.
 *
 * The flight is a 3D demo (demo 5, overlay 293) with models of its own in
 * a/1/5/8: the town, the land north of it, and the sky with the haze.  They
 * end just past the DS picture's edge, so a wide picture showed where the
 * mountains, the cliff and the haze stop.  Here the three models of the
 * season get more of the same pieces on both sides, the way the field's map
 * edges do (sdk/map_blocks.c): the ground, trees and cliffs come from the
 * game's map blocks, the mountains and the haze go on in their own pattern.
 * The camera, the light and all that the DS picture shows stay the same.
 *
 * The recipes are made by tools/map_edge_recipes_bw2.py --flight.  The new
 * models are put before the game's in memory (bw_vfs_mem_set), a season's
 * three together, when the demo is about to read the first
 * (ov/patch_ov293_demo3d_data.c).  With two screens nothing changes.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vfs.h"

extern int eidos_ui_enabled(void);
extern int eidos_map_blocks_build(const char *recipe, u8 **out, u32 *out_size);     /* sdk/map_blocks.c */

#define DEMO_FLIGHT 5u
#define DEMO_ARC "a/1/5/8"

static const struct {
    u16 member[4];                      /* by season, from spring; one for all of them: only the first */
    int members;
    const char *recipe;
} k_flight[] = {
#include "flight_wide.inc"
};

void bw2_flight_wide(unsigned demo, unsigned season);

void bw2_flight_wide(unsigned demo, unsigned season)
{
    static u8 made[4];
    unsigned i;

    if (demo != DEMO_FLIGHT || season >= 4u || made[season] || !eidos_ui_enabled()) {
        return;
    }
    made[season] = 1;
    for (i = 0; i < sizeof k_flight / sizeof k_flight[0]; i++) {
        unsigned member = k_flight[i].member[k_flight[i].members > 1 ? season : 0u];
        size_t len = strlen(k_flight[i].recipe) + 32u;
        char *text = (char *)malloc(len);
        u8 *b = NULL;
        u32 size = 0;

        if (text == NULL) {
            break;
        }
        snprintf(text, len, "P %s %u;%s", DEMO_ARC, member, k_flight[i].recipe);
        if (eidos_map_blocks_build(text, &b, &size) != 0 || bw_vfs_mem_set("", DEMO_ARC, member, b, size) != 0) {
            fprintf(stderr, "flight: model %u stays the game's\n", member);
        }
        free(b);
        free(text);
    }
    bw_vfs_flush_path(DEMO_ARC);
}
