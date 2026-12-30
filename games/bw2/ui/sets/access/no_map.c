/*
 * games/bw2/ui/sets/access/no_map.c -- the spoken map is not bound to this game
 * yet: Black's field.c, nav.c, nav_path.c, nav_route.c and world*.c stay out of
 * pages.txt.  What the other pages ask of them answers "nothing known".
 * This file goes when those are bound.
 */
#include "nav_int.h"
#include "types.h"
#include "world_map.h"
#include "ui_lang.h"

extern void *GAME_DATA_GetEventWork(void *gameData) __attribute__((weak));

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

/* The other players on the map (world_others.c). */
void wo_tick(void)
{
}

void wo_forget(void)
{
}

/* The save's event work (world_zone.c). */
void *wz_event_work(void)
{
    void *gd = acc_game_data();

    return gd != NULL && GAME_DATA_GetEventWork != NULL ? GAME_DATA_GetEventWork(gd) : NULL;
}
