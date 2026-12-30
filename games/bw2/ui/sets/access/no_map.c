/*
 * games/bw2/ui/sets/access/no_map.c -- the spoken map is not bound to this game
 * yet: Black's field.c, nav.c, nav_path.c, nav_route.c and world*.c stay out of
 * pages.txt.  What the other pages ask of them answers "nothing known".
 * This file goes when those are bound.
 */
#include "nav_int.h"
#include "ui_lang.h"

const AccGroup acc_group_field = { "field", NULL, NULL, NULL, NULL, NULL, NULL };

const AccPlayer *nav_player(void)
{
    return NULL;
}

int nav_route_dowses(void)
{
    return 0;
}

const char *acc_world_hint(int zone)
{
    (void)zone;
    return "";
}

/* The word of the Dowsing Machine's level (world_dowse.c); -1, the one now, is the map's. */
const char *acc_world_rods_word(int level)
{
    static const char *const word[8] = {
        "up", "down", "left", "right", "up and left", "down and left", "up and right", "down and right"
    };

    return level >= 0 && level < 8 ? ui_tr(word[level]) : "";
}
