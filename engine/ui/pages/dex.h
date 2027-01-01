/*
 * engine/ui/pages/dex.h -- the Pokedex as a theme's page: the list, an
 * entry's four pages, the search, and the new entry after a catch.
 * Included by theme_pages.h, whose rules hold here too.
 */
#ifndef EIDOS_UI_PAGES_DEX_H
#define EIDOS_UI_PAGES_DEX_H

enum {
    UI_DEX_OPENING,             /* nothing to read yet: the page's ground      */
    UI_DEX_LIST,                /* `results`: what a search found              */
    UI_DEX_INFO, UI_DEX_AREA, UI_DEX_CRY, UI_DEX_FORMS,
    UI_DEX_SEARCH,              /* the search's five rows                      */
    UI_DEX_CHOICES,             /* what one of them can be                     */
    UI_DEX_ANSWER,              /* it searches, or says what came of it        */
    UI_DEX_NEW                  /* the new entry; `ask`: the nickname question */
};

#define UI_DEX_ROWS    13
#define UI_DEX_TABS    4
#define UI_DEX_PLACES  90
#define UI_DEX_FORMS_N 64
#define UI_DEX_FIELDS  5
#define UI_DEX_PICKS   50

/* A species as the Pokedex knows it.  What is not known (it was only seen, or
 * the new entry has not come to it yet) is "", a type UI_NO_VALUE. */
typedef struct UiDexMon {
    int species, form, gender, shiny;       /* species 0: none                */
    int number;                             /* the one of the list it is in   */
    int state;                              /* 0 not seen, 1 seen, 2 caught   */
    const char *name, *kind, *height, *weight, *text;
    const char *form_name;                  /* "": it has one form            */
    int type1, type2;                       /* type2 UI_NO_VALUE: none        */
} UiDexMon;

typedef struct UiDexRow {
    int species, form, gender, number, state;
    const char *name;                       /* "": not seen                   */
    const UiImage *icon;                    /* NULL: not seen                 */
    UiSpot spot;                            /* out                            */
} UiDexRow;

typedef struct UiDexPick {
    const char *text;
    const UiImage *shape;                   /* a body shape stands for itself */
    int type;                               /* a type's number, else UI_NO_VALUE */
    int marked;                             /* it is chosen                   */
    UiSpot spot;                            /* out                            */
} UiDexPick;

typedef struct UiDexPage {
    UiPageIn in;
    UiPageTop top;                          /* right: the list's name ("UNOVA") */
    int step;                               /* UI_DEX_*                       */
    UiDexMon shown;                         /* the chosen one, or the entry's; the first one found */
    u32 shown_age;                          /* frames since it was chosen     */
    u32 move;                               /* its picture's movement, 0: it stands still */
    int back;                               /* it is seen from behind         */
    const char *seen_label, *owned_label;
    int seen, owned;                        /* UI_NO_VALUE: not shown         */

    /* the list */
    int n, first, n_row;                    /* as the Bag's                   */
    UiDexRow row[UI_DEX_ROWS];
    int cur;                                /* the chosen row in view, or -1  */
    u32 cur_age;
    int slide;                              /* as the Bag's                   */
    int results;
    int seen_rows;                          /* out: the rows it shows at once, 0: seven (12 at most) */
    UiSpot list;                            /* out                            */

    /* an entry's pages */
    struct { const char *label; int off; UiSpot spot; } tab[UI_DEX_TABS];
    int cur_tab;

    /* AREA: places are the map's own dots */
    const UiImage *map;                     /* 256 x 168, with the player on it; NULL: not there yet */
    int n_place;
    struct { int x, y; const char *name; } place[UI_DEX_PLACES];
    const char *season;                     /* the season it shows, "": it is the same all year */
    const char *unknown;                    /* the words when nothing is known, else "" */
    int looking;                            /* the cursor is on the map       */
    int look_x, look_y;
    const char *look_name;                  /* the place under it, or ""      */
    int look_kinds;                         /* where it lives there: 1 the first, 2 the second, 4 the third of the game's marks */
    UiSpot map_spot;                        /* out: the whole map             */
    UiSpot season_less, season_more;        /* out                            */

    /* CRY */
    int cry_ms, cry_at, cry_on;             /* its length, where it is, it plays */
    int n_wave;                             /* columns of the wave, 0: it was not played yet */
    const s8 *wave_lo, *wave_hi;            /* each column's ends, -55 to 55  */
    UiPageButton play, stop;

    /* FORMS */
    int n_form;
    struct { int form, gender, shiny; const char *name; UiSpot spot; } form[UI_DEX_FORMS_N];
    int cur_form;
    int other_form;                         /* the one it is held against, -1: none */
    int form_first, form_cols;              /* out: the first one in view, how many stand in a row */

    /* the search */
    const char *heading;                    /* "SEARCH", or the row's name    */
    const char *said;                       /* what the game asks or says     */
    struct {
        const char *label, *value;
        const UiImage *shape;
        int type[2];                        /* the types chosen, else UI_NO_VALUE */
        int colour;                         /* the colour chosen, 0 to 9 in the game's order (red, blue, yellow, green, black, brown, purple, gray, white, pink), else UI_NO_VALUE */
        UiSpot spot;
    } field[UI_DEX_FIELDS];
    int cur_field;                          /* 5 START, 6 RESET, -1: none is lit */
    UiPageButton start, reset, done;        /* done: closes the choices       */
    int n_pick, cur_pick;
    UiDexPick pick[UI_DEX_PICKS];
    int pick_cols;                          /* out: how many stand in a row   */
    const char *picked[2];                  /* the chosen ones by their names; "" */
    const char *picked_label[2];            /* "": there is no second         */
    int searching;                          /* 0 to 1000 while it searches, UI_NO_VALUE: it is done */
    int found;                              /* UI_NO_VALUE: not yet           */

    /* the new entry */
    const char *news;                       /* "Pokedex registration completed.", or "" */
    int question;                           /* the question about the nickname has begun */
    const void *asks;                       /* its words: the game's window, or NULL between two messages */
    UiAnswers ask;                          /* YES and NO                     */

    UiPageHints hints;
    UiSpot panel;                           /* out: as UiSavePage's           */
} UiDexPage;

#endif /* EIDOS_UI_PAGES_DEX_H */
