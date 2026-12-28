/*
 * engine/ui/pages/habitat.h -- the list of places and who lives there: all
 * places, and one of them.  Included by theme_pages.h, whose rules hold here
 * too.
 */
#ifndef EIDOS_UI_PAGES_HABITAT_H
#define EIDOS_UI_PAGES_HABITAT_H

enum { UI_HAB_OPENING, UI_HAB_PLACES, UI_HAB_PLACE };

/* The ways to meet a Pokemon: on foot, on the water, by fishing. */
#define UI_HAB_WAYS 3
#define UI_HAB_ROWS 13
#define UI_HAB_MONS 30

/* How far a way is known. */
enum { UI_HAB_NONE, UI_HAB_PARTLY, UI_HAB_ALL_SEEN, UI_HAB_ALL_CAUGHT };

typedef struct UiHabitatRow {
    const char *name;
    int way[UI_HAB_WAYS];                   /* UI_HAB_*, UI_HAB_NONE: nobody is met that way */
    UiSpot spot;                            /* out                            */
} UiHabitatRow;

typedef struct UiHabitatMon {
    int species, form, gender, caught;
    const UiImage *icon;
    UiSpot spot;                            /* out                            */
} UiHabitatMon;

typedef struct UiHabitatPage {
    UiPageIn in;
    UiPageTop top;
    int step;                               /* UI_HAB_*                       */
    const char *place;                      /* the chosen place               */
    const char *before, *after;             /* its neighbours in the list, "" when it is alone */
    const char *season;                     /* the season shown, "": it is the same all year */
    const UiImage *map;                     /* the region's map, or NULL      */
    int on_map, map_x, map_y;               /* the place on it                */
    UiSpot up, down;                        /* out: to the neighbours         */
    UiSpot season_less, season_more;        /* out                            */

    /* all places */
    int n, first, n_row;                    /* as the Bag's                   */
    UiHabitatRow row[UI_HAB_ROWS];
    int cur;                                /* the chosen row in view, or -1  */
    u32 cur_age;
    int slide;                              /* as the Bag's                   */
    int seen_rows;                          /* out: the rows it shows at once, 0: seven (12 at most) */
    UiSpot list;                            /* out                            */

    /* one place */
    struct { const char *label; int off; UiSpot spot; } tab[UI_HAB_WAYS];
    int cur_tab;
    int n_mon;                              /* those the player has seen      */
    UiHabitatMon mon[UI_HAB_MONS];
    int cur_mon;                            /* the cursor stands on it, or -1 */
    int mon_cols;                           /* out: how many stand in a row   */
    const char *seen_label, *owned_label;
    int seen, owned;
    const char *nobody;                     /* the words when nobody lives here, else "" */
    const char *whole;                      /* the words when everybody here is caught, else "" */
    const char *news;                       /* what the game has to say, else "" */

    UiPageHints hints;
    UiSpot panel;                           /* out: as UiSavePage's           */
} UiHabitatPage;

#endif /* EIDOS_UI_PAGES_HABITAT_H */
