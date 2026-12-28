/*
 * engine/ui/pages/townmap.h -- the Town Map and Fly as a page a theme draws
 * (theme_pages.h).
 *
 * Places on the map are in the map picture's own pixels.  What the game
 * shows now is a view of UI_TOWNMAP_W x UI_TOWNMAP_H view pixels, one map
 * pixel wide when the whole map shows and two when it is zoomed, with every
 * step between while it zooms.  The theme says where the view lies on the
 * page and how many dots a view pixel takes (`map`), and may show more of
 * the picture round it.
 */
#ifndef EIDOS_UI_PAGES_TOWNMAP_H
#define EIDOS_UI_PAGES_TOWNMAP_H

#define UI_TOWNMAP_W 256
#define UI_TOWNMAP_H 168
#define UI_TOWNMAP_MARKS 80
#define UI_TOWNMAP_LINES 4
#define UI_TOWNMAP_FACTS 6

/* A picture on the map: (x, y) is the place it belongs to, (ox, oy) its
 * corner from there. */
typedef struct UiTownMapMark {
    const UiImage *im;
    int x, y, ox, oy;
    int grows;                  /* it grows with the zoom (a place's own mark) */
} UiTownMapMark;

typedef struct UiTownMapPage {
    UiPageIn in;
    UiPageTop top;              /* title: "TOWN MAP", or "FLY"; right: "Unova" */
    int pick;                   /* a place is chosen to fly to                 */
    const char *prompt;         /* "Fly to where?", "" when it only shows      */
    const UiImage *picture;     /* the map, or NULL                            */
    int zoom;                   /* view pixels a map pixel takes, in 256ths: 256 to 512 */
    int zoomed;                 /* it is zoomed in (or on its way there)       */
    int view_x, view_y;         /* the map pixel at the view's corner, in 256ths */
    int n_mark;                 /* the places' marks and the player's, the farthest back first */
    UiTownMapMark mark[UI_TOWNMAP_MARKS];
    int there;                  /* a place is under the cursor                 */
    int place_x, place_y;       /* its middle on the map                       */
    const char *name;           /* its name, "" when there is none             */
    int n_line;                 /* its description                             */
    const char *line[UI_TOWNMAP_LINES];
    int n_fact;                 /* what is there ("Pokemon Center")            */
    const char *fact[UI_TOWNMAP_FACTS];
    int fact_center[UI_TOWNMAP_FACTS];  /* it is the Pokemon Center            */
    int can_fly;                /* with `pick`: the place can be flown to      */
    int cursor_on;              /* 0: the stylus was used last, the game hides it */
    int cursor_x, cursor_y;     /* in view pixels, 0 to 248 and 8 to 168       */
    const UiImage *cursor;      /* the game's own arrow                        */
    int cursor_ox, cursor_oy;
    UiPageButton fly, zoom_button, back;    /* fly.shown: `pick`               */
    UiPageHints hints;
    struct {
        int x, y;               /* out: where the view's corner lies, in dots  */
        int dots;               /* out: dots a view pixel takes                */
        UiSpot spot;            /* out: the part of the page the map takes     */
    } map;
} UiTownMapPage;

/* The map's picture and the marks on it as the view shows them, with the
 * view's corner at (x, y) and `dots` a view pixel, inside the box (what the
 * picture does not reach stays as it is). */
void ui_townmap_draw(EidosUiCtx *c, const UiTownMapPage *m, int x, int y, int dots, EidosUiRect box);
/* Where a map place stands on the page, in dots (its pixel's middle). */
void ui_townmap_at(const UiTownMapPage *m, int x, int y, int dots, int map_x, int map_y, int *px, int *py);

#endif /* EIDOS_UI_PAGES_TOWNMAP_H */
