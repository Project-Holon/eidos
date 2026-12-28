/*
 * engine/ui/pages/pc.h -- the PC boxes as a page a theme draws
 * (theme_pages.h): the box open, the party, the Pokemon chosen, and every
 * menu of the PC.  The recipe (recipe_pc.c) has the rules and the keys.
 */
#ifndef EIDOS_UI_PAGES_PC_H
#define EIDOS_UI_PAGES_PC_H

#define UI_PC_PARTY   30        /* the first place of the party; 0 to 29 are the box's, six to a row */
#define UI_PC_PLACES  36
#define UI_PC_BOXES   24
#define UI_PC_ROWS    26
#define UI_PC_BUTTONS 4
#define UI_PC_ACTS    4         /* what the open box's own buttons do          */
#define UI_PC_MARKS   8         /* the six marks, OK, CANCEL                  */
#define UI_PC_CONDITIONS 7      /* the filter's                               */
#define UI_PC_CHOICES 36        /* what a page can show of a condition's choices at once */

/* What is open over the box: nothing, a menu, a question, the marks, the list of boxes, the wallpapers, the
 * filter, the choices of one of its conditions. */
enum { UI_PC_LOOK, UI_PC_MENU, UI_PC_ASK, UI_PC_MARK, UI_PC_BOXLIST, UI_PC_WALLPAPERS, UI_PC_FILTER, UI_PC_CHOICE };

/* The filter's conditions, in this order; its cursor also goes to ON and RESET. */
enum { UI_PC_BY_NAME, UI_PC_BY_TYPE, UI_PC_BY_NATURE, UI_PC_BY_ABILITY, UI_PC_BY_GENDER, UI_PC_BY_ITEM, UI_PC_BY_MARK,
       UI_PC_TURN = UI_PC_CONDITIONS, UI_PC_RESET };

/* What the cursor is on: a place (0 to 35), or one of these. */
enum { UI_PC_AT_PREV = 100, UI_PC_AT_NAME, UI_PC_AT_NEXT, UI_PC_AT_ACT, UI_PC_AT_BUTTON = 110, UI_PC_AT_BOX = 120 };

typedef struct UiPcPlace {
    const UiImage *icon;        /* NULL: empty, or its Pokemon is in the hand */
    int held;                   /* what it holds: 0 nothing, 1 an item, 2 a letter (ui_held_mark) */
    int hp, hp_max;             /* the party's; hp_max 0: not shown (an Egg)  */
    const char *name;           /* "" when it is empty                        */
    int level;                  /* 0: an Egg                                  */
    int gender;                 /* 0 male, 1 female, 2 none or an Egg          */
    int miss;                   /* the filter shows it grey                   */
    const UiImage *item;        /* the held item's picture, NULL without one  */
    UiSpot spot;                /* out                                        */
} UiPcPlace;

typedef struct UiPcBox {
    const char *name;
    int n;                      /* how many are in it                         */
    u32 taken;                  /* a bit a place                              */
    int miss;                   /* the filter finds nothing in it: its sign is dark */
    const UiImage *wall;        /* its wallpaper, 168 x 160: its picture is from (5, 11), 158 x 142; NULL while it loads */
    const char *wall_name;
    u32 hue;                    /* the wallpaper's middle colour              */
    UiSpot spot;                /* out: its sign on the page; none for the open box: its name is its sign */
    UiSpot file;                /* out: its place in the list of boxes        */
} UiPcBox;

typedef struct UiPcRow {
    const char *label;
    int off;
    int marked;                 /* the wallpaper the box has now              */
    const UiImage *wall;        /* UI_PC_WALLPAPERS                           */
    UiSpot spot;                /* out                                        */
} UiPcRow;

typedef struct UiPcButton {
    const char *label;
    int off;
    UiSpot spot;                /* out                                        */
} UiPcButton;

typedef struct UiPcCondition {
    const char *label, *value;  /* "Type", "PSYCHIC"; "-" while it is not set  */
    int set;
    int type;                   /* the type set, for its tag; else UI_NO_VALUE */
    UiSpot spot;                /* out                                        */
} UiPcCondition;

typedef struct UiPcChoice {
    const char *label;          /* "" after the last; "-" is the first: the condition is not used */
    int off;                    /* a letter the player has caught nothing for */
    int set;                    /* it is what is set now; of the marks more than one */
    int type;                   /* for its tag, or UI_NO_VALUE                */
    UiSpot spot;                /* out                                        */
} UiPcChoice;

typedef struct UiPcPage {
    UiPageIn in;
    UiPageTop top;              /* title: what the PC was opened for ("MOVE POKEMON") */
    int open;                   /* UI_PC_LOOK ...                             */
    int open_was;               /* the page file's                            */
    u32 open_age;               /* frames since that opened, or since it closed */
    int at;                     /* the cursor                                 */
    int at_lit;                 /* it shows: the keys were used last          */
    int chosen;                 /* the place the buttons are about; UI_NO_VALUE while something is carried */
    UiPcPlace place[UI_PC_PLACES];
    int box, n_box;             /* the box open, how many there are           */
    UiPcBox boxes[UI_PC_BOXES];
    const UiImage *wall;        /* the open box's wallpaper; in UI_PC_WALLPAPERS the one the cursor is on */
    struct {
        int on;
        const UiImage *icon;    /* the Pokemon, or the item                   */
        int item;               /* it is an item                              */
        const char *name;       /* of the Pokemon, or of the item             */
        const char *text;       /* the item's description, "" for a Pokemon   */
        int from;               /* its place, UI_NO_VALUE when that is in another box */
        int over;               /* the place it would go to, or UI_NO_VALUE   */
        int bad;                /* it cannot                                  */
        int follows, x, y;      /* the pointer has it, there                  */
    } hand;
    struct {                    /* the Pokemon shown                          */
        int there, egg;
        const char *name, *number, *level;      /* "Mewtwo", "No.150", "Lv.70"; "" for an Egg */
        int gender;             /* 0 male, 1 female, 2 none                   */
        int type[2];            /* the same twice: one type                   */
        const UiImage *picture; /* from the front                             */
        const UiImage *icon;
        const char *nature, *ability, *item;
        const UiImage *item_picture;    /* NULL without one                    */
        const char *item_text;  /* its description, "" without one            */
        const char *met;        /* where it was met, "" when that is not shown */
        const char *move[4];    /* "" for none                                */
        int marks;              /* a bit a mark                               */
    } who;
    struct { const char *nature, *ability, *item, *moves, *met; } label;
    UiPcButton button[UI_PC_BUTTONS];
    int n_act;                  /* the box's own: the list of boxes, the wallpapers, its name; the cursor is UI_PC_AT_ACT + i.
                                 * A page without them draws none: the box's name opens the same as a menu */
    UiPcButton act[UI_PC_ACTS];
    int n_tool, tool_cur;       /* the ways to pick up (one, a group, the items), where the game's PC has them; n_tool 0: none */
    UiPcButton tool[3];
    int n_group;                /* what is picked together, 0: nothing        */
    struct { int place; const UiImage *icon; const char *name; } group[UI_PC_PARTY];
    const char *words;          /* what the open menu asks, what the hand would do, what has happened; "" when nothing */
    int words_bad;              /* it is a refusal                            */
    int n_row, row_cur;         /* the menu, the question, the wallpapers     */
    UiPcRow row[UI_PC_ROWS];
    int row_first;              /* a long list shows a part: its first row    */
    int rows_seen;              /* out: how many rows the page shows of a long list, 0: all */
    UiSpot row_back, row_on;    /* out: another page's arrows, where a long list stands page by page */
    int marks, mark_cur;        /* UI_PC_MARK                                 */
    UiPcButton close;           /* closes the list of boxes; the label is there always */
    UiPcButton mark[UI_PC_MARKS];   /* the marks have their names             */
    int box_cur;                /* UI_PC_BOXLIST                              */
    const UiImage *peek[UI_PC_PARTY];       /* what is in that box; in UI_PC_LOOK in the box whose sign the cursor is on */
    /* out: how many stand side by side.  They run along the rows, and the arrows walk them as they stand; 0 or 1: one
     * column.  A menu of up to eight in a row still has UP one back and DOWN one on. */
    int across_rows, across_boxes;
    struct {
        int here;               /* it can be opened: a page may show its sign always */
        int on;                 /* it is on: its sign shows (a tap on it opens the filter) */
        int shows;              /* `miss` is told: it is on, or its pages are open */
        UiPcButton sign;
        int cur;                /* UI_PC_BY_NAME ... UI_PC_RESET              */
        UiPcCondition row[UI_PC_CONDITIONS];    /* the arrows go to the nearest one that way */
        UiPcButton turn, reset; /* ON, or OFF while it is on                  */
        const char *found, *found_brief;        /* "93 Pokemon in your Boxes match.", "93 found in all Boxes"; "" without a condition */
    } filter;
    struct {                    /* UI_PC_CHOICE                               */
        int of;                 /* UI_PC_BY_NAME ...                          */
        int letters;            /* first letters; the names under one come after it */
        int n, cur;             /* all of them, the cursor                    */
        int first;              /* row[0] is this one                         */
        UiPcChoice row[UI_PC_CHOICES];
        const char *ask;        /* "Choose a type."                           */
        const char *note;       /* what the one under the cursor does, or ""  */
        const char *what;       /* what is listed, or ""                      */
        const char *letter;     /* the first letter taken, "" without one     */
        int seen;               /* out: how many the page shows, UI_PC_CHOICES at most */
        int across;             /* out: how many side by side, along the rows */
        int paged;              /* out: page by page; 0: the list slides      */
        UiSpot back, on;        /* out: another page's arrows                 */
    } choice;
    const UiImage *pointer;     /* the PC's red arrow, 15 x 15, its tip at the lower left */
    UiSpot prev, next, name;    /* out: the box's arrows and its name         */
    UiSpot grid;                /* out: the whole box (the wheel turns it)    */
    UiSpot panel;               /* out: the open menu's ground; a tap beside it closes the menu */
    UiPageHints hints;
} UiPcPage;

#endif /* EIDOS_UI_PAGES_PC_H */
