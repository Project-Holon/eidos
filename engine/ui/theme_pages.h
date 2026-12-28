/*
 * engine/ui/theme_pages.h -- pages a theme draws whole.
 *
 * A page is a model and a drawing.  The recipe of the page reads the game
 * and fills the model; it keeps the keys, the pointer and everything that
 * happens.  The theme draws the page from the model alone, the ground and
 * the key hints too, and writes back where things are (UiSpot): the recipe
 * tests the pointer against that.  A theme reads no game memory and no
 * settings.
 *
 * Fields marked "out" are the theme's answer.  Words are UTF-8, translated,
 * never NULL ("" when there is none); a picture may be NULL (not there, or
 * not loaded yet).  A page whose function is NULL is drawn in the plain
 * arrangement with the theme's pieces (theme.h) and is logged once.
 */
#ifndef EIDOS_UI_THEME_PAGES_H
#define EIDOS_UI_THEME_PAGES_H

#include "kit.h"

#ifdef __cplusplus
extern "C" {
#endif

/* Where a thing is: a box whose left and right side may lean.  The box's x
 * and w are those of its top row; a side goes lean dots to the left on
 * every row down.  With `turn` both sides change their direction that many
 * dots below the top (a row that ends in a point); 0: they do not.  w 0: it
 * is not there. */
typedef struct UiSpot {
    EidosUiRect r;
    float lean_l, lean_r;
    int turn;
} UiSpot;

/* What the player holds (the key pictures follow it). */
enum { UI_DEV_KEYS, UI_DEV_PAD, UI_DEV_TOUCH };

/* "Not": a thing that has not happened (an age), a value the game does not show. */
#define UI_NEVER 0xFFFFFFFFu
#define UI_NO_VALUE (-1)

/* What every page is given. */
typedef struct UiPageIn {
    int w, h;                   /* the canvas, in dots                         */
    int safe_l, safe_t, safe_r, safe_b; /* what the system covers: grounds run on under it, words and buttons keep clear */
    int look;                   /* the theme's version look (UiThemeOps.looks): 0, 1 */
    int device, pad_family;     /* UI_DEV_*, padglyph.h                        */
    int large_bars;             /* the touch bars' larger size                 */
    int pad_button;             /* touch: the button for the controller on the screen: 0 none, 1 it is off, 2 on */
    int fps;                    /* to show, UI_NO_VALUE: not asked for         */
    u32 frame;                  /* the interface's frames, for what moves by itself */
    u32 age;                    /* frames since the page opened                */
    u32 closing;                /* frames since it began to close, or UI_NEVER */
} UiPageIn;

/* One key hint.  key: the DS's word for it ("A", "START", "Arrows", "L R",
 * "Up Down", "Left Right"); ui_key_label and ui_pad_glyph give what to
 * show.  A hint whose words are "" is one key more of the hint after it. */
#define UI_PAGE_HINTS 10
typedef struct UiPageHint {
    const char *key, *what;
    int off;                    /* it does nothing now                         */
    UiSpot spot;                /* out: touch, the hint is a button            */
} UiPageHint;

/* The bar of key hints at the foot, on every page that takes a key.  The
 * page's drawing calls the theme's `hints` (or draws it itself). */
typedef struct UiPageHints {
    int n;
    UiPageHint hint[UI_PAGE_HINTS];
    const char *right;          /* what stands at its right end ("1/6")        */
    int right_button;           /* it is a button (the X menu's "Title screen") */
    UiSpot right_spot;          /* out                                         */
    UiSpot pad_spot;            /* out: UiPageIn.pad_button's                  */
} UiPageHints;

/* ---- the field's top bar ---- */

/* Its buttons, from the left. */
enum { UI_BAR_GEAR, UI_BAR_ITEM, UI_BAR_MENU, UI_BAR_TRACKER, UI_BAR_BUTTONS };
/* Its lamps. */
enum { UI_LAMP_INFRARED, UI_LAMP_ONLINE, UI_LAMP_WIRELESS, UI_BAR_LAMPS };

typedef struct UiFieldBarButton {
    const char *label, *key;    /* key "": none                                */
    int shown, off, lit;        /* lit: under the pointer, or its sheet is open */
    UiSpot spot;                /* out                                         */
} UiFieldBarButton;

typedef struct UiFieldBar {
    UiPageIn in;
    int away;                   /* 0: it stands; to 256: it has slid out at the top */
    int bare;                   /* a preview's bar: no buttons                 */
    const char *place, *place_before;   /* the place's name, and the one it comes from */
    int place_mix;              /* 0 to 256: how far the name has changed (256: it is `place`) */
    const char *clock;          /* "20:45"                                     */
    int colon;                  /* its colon shows in this second (it blinks)  */
    UiFieldBarButton button[UI_BAR_BUTTONS];
    struct { const char *name; int on; } lamp[UI_BAR_LAMPS];
    int battery;                /* 0 to 3 of its cells                         */
    int height;                 /* out: the rows it takes (what hangs from it begins there) */
} UiFieldBar;

/* ---- a Pokemon in a list ---- */

typedef struct UiPageMon {
    const char *name;
    int species, form, gender, shiny;   /* gender 0 male, 1 female, 2 none     */
    int egg;                    /* no level, HP, gender then                   */
    int level, hp, maxhp;
    int status;                 /* 0 poisoned, 1 paralysed, 2 burned, 3 asleep, 4 frozen, 5 fainted, UI_NO_VALUE: none */
    int held;                   /* 0 nothing, 1 an item, 2 a letter            */
    const UiImage *icon;        /* two pictures, the first at rest             */
    const UiImage *icon2;
    UiSpot spot;                /* out                                         */
    int hover;
} UiPageMon;

/* ---- the X menu ---- */

/* What an entry opens. */
enum { UI_ENTRY_POKEMON, UI_ENTRY_DEX, UI_ENTRY_BAG, UI_ENTRY_CARD, UI_ENTRY_SAVE, UI_ENTRY_OPTIONS, UI_ENTRY_LEAVE,
       UI_ENTRY_KINDS };
#define UI_FIELD_MENU_MAX 6

typedef struct UiFieldMenuEntry {
    int kind;                   /* UI_ENTRY_*                                  */
    int place;                  /* the DS's place: column + 2 * row (0 to 5)   */
    const char *label;
    const UiImage *icon;        /* the game's own, or NULL                     */
    UiSpot spot;                /* out                                         */
} UiFieldMenuEntry;

typedef struct UiFieldMenu {
    UiPageIn in;
    int n;                      /* entries, 1 to 6, in the order of their places */
    UiFieldMenuEntry entry[UI_FIELD_MENU_MAX];
    int cur;                    /* the chosen one of entry[], or -1            */
    u32 cur_age;                /* frames since the choice changed             */
    u32 press_age;              /* frames since it was pressed, or UI_NEVER    */
    int n_mon;                  /* the party, 0 to 6                           */
    UiPageMon mon[6];
    int asking;                 /* the title screen's question is up: hints.right asks it */
    UiPageHints hints;
    int by_place;               /* out: 1 when the entries stand as on the DS (two columns, three rows):
                                   the arrows are the game's own then.  0: the arrows go to the nearest entry */
    UiSpot panel;               /* out: the page's own ground: a click there closes nothing, one beside it closes
                                   the menu.  w 0: only the things on it are kept from that */
} UiFieldMenu;

/* ---- the top bar of a page ---- */

typedef struct UiPageTop {
    const char *title;          /* "SAVE"                                      */
    const char *clock;
    int colon;                  /* as UiFieldBar's                             */
    const char *right;          /* what stands at its right end                */
} UiPageTop;

/* ---- answers to choose from ---- */

#define UI_ANSWERS_MAX 12
typedef struct UiAnswers {
    int n;                      /* rows in view, 0: there are none             */
    int first, total;           /* the first of them in the whole list, and how long that is */
    int cur;                    /* the chosen one of the rows in view, or -1   */
    u32 cur_age, press_age;     /* as UiFieldMenu's                            */
    const char *label[UI_ANSWERS_MAX];
    const UiImage *icon[UI_ANSWERS_MAX];    /* the registered items'; else NULL */
    const char *longest;        /* the longest words of the whole list: the sheet keeps its width while it scrolls */
    UiSpot spot[UI_ANSWERS_MAX];            /* out */
    UiSpot up, down;            /* out: the arrows of a longer list            */
    UiSpot panel;               /* out: the sheet                              */
} UiAnswers;

/* ---- what is said in the field ---- */

enum { UI_SAID_PERSON, UI_SAID_PLAIN, UI_SAID_SYSTEM };     /* who: a person, a sign or the story, the machine or eidos */

typedef struct UiSaid {
    const void *text;           /* the game's window as it prints it now: fx_letters draws it */
    int lines;                  /* the window's lines of 16 rows               */
    int kind;                   /* UI_SAID_*                                   */
    int more;                   /* it waits for a key                          */
    int who_x, who_y;           /* where the speaker stands, in dots; who_x UI_NO_VALUE: nobody in sight */
} UiSaid;

#define UI_SAID_MAX 4
typedef struct UiFieldTalk {
    UiPageIn in;
    int bar;                    /* the rows the top bar takes now              */
    int n;                      /* windows with words in them, the newest last */
    UiSaid said[UI_SAID_MAX];
    const void *money;          /* the shop's window with the money (its picture), or NULL */
    UiAnswers ask;
    UiPageHints hints;
    int top;                    /* out: the first row it covers at the foot    */
} UiFieldTalk;

/* The registered items: a list under the top bar's button. */
typedef struct UiFieldList {
    UiPageIn in;
    const char *title;          /* "REGISTERED"                                */
    UiSpot from;                /* the button it hangs from                    */
    int bar;                    /* as UiFieldTalk's                            */
    UiAnswers list;
    UiPageHints hints;
} UiFieldList;

/* ---- save ---- */

enum { UI_SAVE_ASK, UI_SAVE_BUSY, UI_SAVE_DONE, UI_SAVE_FAILED };

typedef struct UiSavePage {
    UiPageIn in;
    UiPageTop top;
    int step;                   /* UI_SAVE_*                                   */
    const char *message;        /* the question, "Saving...", what came of it: one or more lines ('\n' between) */
    const char *place, *date;
    int n_mon;
    UiPageMon mon[6];           /* the party: only the pictures are asked for  */
    int n_fact;
    struct { const char *name, *value; } fact[3];       /* the badges, the Pokedex (not before there is one), the time */
    const char *last_saved;     /* "Last saved: ...", "": never                */
    UiAnswers ask;              /* n 0 while there is nothing to answer        */
    int done;                   /* how far the bar is, 0 to 1000               */
    UiPageHints hints;
    UiSpot panel;               /* out: a click beside it (and beside the bars) is "back" while it asks */
} UiSavePage;

/* ---- options ---- */

#define UI_OPTION_ROWS   12
#define UI_OPTION_VALUES 12
#define UI_OPTION_TABS   8

typedef struct UiOptionRow {
    const char *label;
    int n;                      /* its values, side by side; 1: a stepper, the one value it has now */
    const char *value[UI_OPTION_VALUES];
    int cur;                    /* the value that is set                       */
    int hover;                  /* the value under the pointer, or -1          */
    UiSpot spot;                /* out: the row                                */
    UiSpot value_spot[UI_OPTION_VALUES];    /* out                             */
    UiSpot less, more;          /* out: a stepper's arrows                     */
} UiOptionRow;

typedef struct UiOptionsPage {
    UiPageIn in;
    UiPageTop top;
    int n_tab, tab;             /* the tabs, the one that is open              */
    const char *tab_label[UI_OPTION_TABS];
    UiSpot tab_spot[UI_OPTION_TABS];        /* out                             */
    int n_row;
    int cur;                    /* the chosen row; n_row: "Confirm", n_row + 1: "Quit" */
    u32 cur_age;
    UiOptionRow row[UI_OPTION_ROWS];
    const char *help_title, *help;          /* of the chosen row               */
    const char *confirm, *quit;
    UiSpot confirm_spot, quit_spot;         /* out                             */
    const char *question;       /* "": none.  Else it lies over the page, with */
    UiAnswers ask;              /* ... its answers (n 0: a message, a key ends it) */
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
} UiOptionsPage;

/* ---- the battle ---- */

#include "theme_battle.h"

/* ---- the table ---- */

/* A new page goes in at the end. */
struct UiThemePages {
    void (*hints)(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent);
    void (*field_bar)(EidosUiCtx *c, UiFieldBar *m);
    void (*field_menu)(EidosUiCtx *c, UiFieldMenu *m);
    void (*field_talk)(EidosUiCtx *c, UiFieldTalk *m);
    void (*field_list)(EidosUiCtx *c, UiFieldList *m);
    void (*save)(EidosUiCtx *c, UiSavePage *m);
    void (*options)(EidosUiCtx *c, UiOptionsPage *m);
    void (*battle)(EidosUiCtx *c, UiBattle *m);         /* every state but the two below */
    void (*battle_bag)(EidosUiCtx *c, UiBattle *m);     /* UI_BTL_POCKETS to UI_BTL_ITEM */
    void (*battle_party)(EidosUiCtx *c, UiBattle *m);   /* UI_BTL_PARTY, UI_BTL_PARTY_MENU */
};
typedef struct UiThemePages UiThemePages;

/* The theme's page, when it draws it and the canvas has room for it (a fine
 * canvas of 640 x 360 dots at least); else 0, and the plain arrangement is
 * said in the log once a page.  `name` is the page's word for that line. */
const UiThemePages *ui_theme_pages(void);
int ui_theme_page_missing(const char *name);
#define UI_THEME_PAGE(slot) \
    (ui_theme_pages() != NULL && (ui_theme_pages()->slot != NULL || ui_theme_page_missing(#slot)))

/* The pointer on a spot: EIDOS_UI_HOVER, EIDOS_UI_CLICK, as eidos_ui_hit,
 * against the leaning sides. */
int ui_spot_hit(const UiSpot *s);
/* The smallest box round a spot. */
EidosUiRect ui_spot_box(const UiSpot *s);
/* Fills the part every page is given; age and closing stay the recipe's. */
void ui_page_in(const EidosUiCtx *c, const struct EidosUiFrame *f, UiPageIn *in);
/* The number of the hint tapped this frame, or -1; UI_HINT_RIGHT the button
 * at the bar's right end.  The controller's button does its work here. */
#define UI_HINT_RIGHT (-2)
int ui_page_hints_tapped(const UiPageHints *h);
/* The same, and the tapped hint does what its key does. */
int ui_page_hints_input(const UiPageHints *h);
/* The theme draws the way from page to page itself: the frame's crossfade is
 * not laid over this frame. */
void ui_page_own_motion(void);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_THEME_PAGES_H */
