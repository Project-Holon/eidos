/*
 * engine/ui/pages/cgear.h -- the C-Gear with one screen, as pages a theme
 * draws (theme_pages.h): its menu under the top bar (both games), and
 * Black and White's page where the player gives the board its colours.
 */
#ifndef EIDOS_UI_PAGES_CGEAR_H
#define EIDOS_UI_PAGES_CGEAR_H

/* ---- the board of Black and White's C-Gear ---- */

/* What a frame of the board is. */
enum { UI_CGEAR_DARK, UI_CGEAR_IR, UI_CGEAR_WIRELESS, UI_CGEAR_ONLINE, UI_CGEAR_PLAIN, UI_CGEAR_KINDS };
#define UI_CGEAR_COLS 9
#define UI_CGEAR_ROWS 4
#define UI_CGEAR_SHAPES 5
#define UI_CGEAR_CELL 32        /* a frame's picture, in dots                  */
#define UI_CGEAR_LIT 4          /* the brightest of a kind's five steps        */

typedef struct UiCgearCell {
    int kind;                   /* UI_CGEAR_*                                  */
    int step;                   /* how bright, 0 to UI_CGEAR_LIT: the game's, darker to the sides */
    int mark;                   /* it carries its kind's mark and name         */
} UiCgearCell;

/* The even columns have three frames, which stand half a frame lower than
 * the odd columns' four.  A column is as wide as a frame. */
typedef struct UiCgearBoard {
    int on;                     /* 0: the C-Gear is off, every frame is dark   */
    int girl;                   /* the board's own colours: 0 green, 1 purple  */
    int shape;                  /* of all the frames, 0 to 4                   */
    const UiImage *cells;       /* the frames of that shape: 32 x 32 each, a step beside the other, a kind under the
                                   other; NULL: not there */
    int rows[UI_CGEAR_COLS];
    UiCgearCell cell[UI_CGEAR_COLS][UI_CGEAR_ROWS];
    u32 rgb[UI_CGEAR_KINDS];    /* a kind's colour                             */
} UiCgearBoard;

/* ---- the menu ---- */

/* Black and White's entries, in the order they are gone through. */
enum { UI_GEAR_IR, UI_GEAR_ONLINE, UI_GEAR_WIRELESS, UI_GEAR_POWER, UI_GEAR_RADAR, UI_GEAR_LOG, UI_GEAR_HELP,
       UI_GEAR_CUSTOMIZE };
#define UI_CGEAR_ENTRIES 8

typedef struct UiCgearEntry {
    const char *label;
    const char *state;          /* "On", "Off", "Not available"; "": it has none */
    int on;                     /* what `state` says: 0, 1; UI_NO_VALUE: it has none */
    int lit;                    /* somebody is there now                       */
    int off;                    /* it cannot be chosen                         */
    int placed;                 /* it stands on the panel (always 1 with Black 2's) */
    int kind;                   /* its frames on the board, UI_NO_VALUE: none  */
    u32 rgb;                    /* its colour, 0: none                         */
    const UiImage *picture;     /* or NULL                                     */
    UiSpot spot;                /* out                                         */
} UiCgearEntry;

/* How the C-Gear is set (Black 2): its colours and the shape of its buttons. */
typedef struct UiCgearSet {
    int there;                  /* 0: the game's C-Gear has no such thing, or it was not seen yet */
    u32 ring[5], edge;          /* 0xRRGGBB                                    */
    const UiImage *shape;       /* a button's, or NULL                         */
} UiCgearSet;

typedef struct UiCgearMenu {
    UiPageIn in;                /* closing counts while it goes back into the bar (`way`) */
    UiSpot from;                /* the bar's button it hangs from              */
    int bar;                    /* the rows the top bar takes                  */
    int shows;                  /* 1: it only shows itself, as the game starts the C-Gear: no cursor, no hints */
    int gear_on;
    const UiCgearBoard *board;  /* NULL: the game has none (Black 2)           */
    UiCgearSet set;
    int n;
    UiCgearEntry entry[UI_CGEAR_ENTRIES];
    int cur;                    /* the chosen entry, or -1                     */
    int at_lit;                 /* the keys' cursor or the pointer is on it    */
    u32 cur_age;
    const char *words;          /* what the chosen entry does, "": nothing     */
    const char *question, *warning;     /* turning it on or off, "": Black and White ask on a card of their own */
    UiAnswers ask;
    UiPageHints hints;
    int way;                    /* out: frames it takes to come and to go, 0: it is simply there */
    int foot;                   /* out: the first row under it                 */
} UiCgearMenu;

/* ---- Black and White's CUSTOMIZATION: only their C-Gear has this board ---- */

typedef struct UiCgearCustom {
    UiPageIn in;
    UiPageTop top;              /* title: "CUSTOMIZATION"                      */
    const UiCgearBoard *board;
    const UiImage *mark[UI_CGEAR_KINDS];        /* a kind's mark with its name, NULL for dark and plain */
    int mark_x[UI_CGEAR_KINDS], mark_y[UI_CGEAR_KINDS];     /* its corner from the frame's */
    UiSpot cell_spot[UI_CGEAR_COLS][UI_CGEAR_ROWS];         /* out: a tap gives the frame its next colour */
    int cur_col, cur_row;
    int at_lit;                 /* 0: the pointer is used and is on no frame   */
    const char *shape_label;    /* "Shape"                                     */
    const UiImage *shape[UI_CGEAR_SHAPES];      /* as the board's `cells`      */
    UiSpot shape_spot[UI_CGEAR_SHAPES], prev, next;         /* out             */
    const char *color_label;    /* "Color"                                     */
    struct {
        const char *label;      /* "ONLINE"; "" for dark and plain             */
        int off;                /* the chosen frame cannot take it             */
        UiSpot spot;            /* out                                         */
    } color[UI_CGEAR_KINDS];
    const char *words;          /* a line of help, or why the frame keeps its colour */
    int refused;                /* it is the second                            */
    UiPageHints hints;
} UiCgearCustom;

/* For the themes' drawing: frame (step, kind) of `cells` with its corner at
 * (x, y), a dot of it `k` dots large. */
void ui_cgear_cell(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, int k, int a);
/* The same half as large: of each 2 x 2 dots the brightest.  tint: its
 * bright dots in that colour (a dark frame), 0: as it is. */
void ui_cgear_cell_half(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, u32 tint, int a);
/* The whole board half as large, 144 x 64, its marks white dots; a dark frame in `dark`. */
void ui_cgear_board_half(EidosUiCtx *c, const UiCgearBoard *b, int x, int y, u32 dark);
/* The page's board: a frame twice as large, its corner at (x, y), 576 x 256.
 * The chosen one with a rim in `rim`; no mark goes past column `right`.
 * Fills cell_spot. */
void ui_cgear_board_large(EidosUiCtx *c, UiCgearCustom *m, int x, int y, u32 rim, int right);

#endif /* EIDOS_UI_PAGES_CGEAR_H */
