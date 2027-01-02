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

/* A bar that shows the pictures a second itself (UiPageIn's fps) says so each time it does: the corner then shows no second
 * number.  Weak: the styles' own tests draw without the frame (engine/ui/core/frame.c). */
void ui_fps_seen(void) __attribute__((weak));
#define UI_FPS_SEEN() do { if (ui_fps_seen != NULL) { ui_fps_seen(); } } while (0)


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
    UiSpot spot;                /* out: a click or a tap on it is its key      */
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
    int stays;                  /* out: 1: it stands through talks and scenes too (its buttons rest then) */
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
    u32 away;                   /* bit i: row i can be chosen, but what it names is not there yet: its words are weaker */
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

#define UI_SAID_MAX 6
typedef struct UiFieldTalk {
    UiPageIn in;
    int bar;                    /* the rows the top bar takes now              */
    int n;                      /* windows with words in them, the newest last */
    UiSaid said[UI_SAID_MAX];
    const void *money;          /* the shop's window with the money (its picture), or NULL */
    int purse;                  /* the player's money while that window stands, else UI_NO_VALUE */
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
    UiFieldBar *bar;            /* the field's bar as it stands behind it, every button off; NULL: there is none */
    int n_mon;
    UiPageMon mon[6];           /* the party: only the pictures are asked for  */
    int n_fact;
    struct { const char *name, *value; } fact[3];       /* the badges, the Pokedex (not before there is one), the time */
    const char *last_saved;     /* "Last saved: ...", "": never                */
    UiAnswers ask;              /* n 0 while there is nothing to answer        */
    int done;                   /* how far the bar is, 0 to 1000               */
    UiPageHints hints;
    UiSpot panel;               /* out: a click beside it (and beside the bars) is "back" while it asks */
    const char *player;         /* the player's name                           */
    const UiImage *hero;        /* the player's picture, 80 x 80, as on the Trainer Card; NULL: none */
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

/* ---- a move ---- */

typedef struct UiPageMove {
    int there;
    const char *name;
    int type, kind;             /* kind: 0 physical, 1 special, 2 status       */
    int pp, maxpp;
    int power, accuracy;        /* UI_NO_VALUE: "---"                          */
    const char *text;           /* its description                             */
    UiSpot spot;                /* out                                         */
} UiPageMove;

/* A button of a page. */
typedef struct UiPageButton {
    const char *label;
    int shown, off, lit;
    UiSpot spot;                /* out                                         */
} UiPageButton;

/* An item, or a TM with its move (move.there). */
typedef struct UiPageItem {
    int id;                     /* 0: none                                     */
    const char *name;
    const UiImage *icon;
    int count;                  /* UI_NO_VALUE: the game shows none (key items, TMs) */
    const char *text;
    UiPageMove move;
} UiPageItem;

/* ---- the party ---- */

/* What stands in a place instead of its HP. */
enum { UI_NOTE_NONE, UI_NOTE_ABLE, UI_NOTE_UNABLE, UI_NOTE_LEARNED, UI_NOTE_ORDER, UI_NOTE_OUT, UI_NOTE_BANNED };

typedef struct UiPartyPlace {
    int there;                  /* a Pokemon stands in it                      */
    UiPageMon mon;
    int moving;                 /* it is the one that changes its place        */
    int note;                   /* UI_NOTE_*                                   */
    const char *note_text;      /* "ABLE!", "SECOND", "NOT ENTERED"            */
} UiPartyPlace;

/* What an entry of the Pokemon's menu is, for its colour. */
enum { UI_ACT_PLAIN, UI_ACT_FIELD_MOVE, UI_ACT_BACK };
#define UI_PARTY_STATS 6

/* How the six places stand, for the arrows. */
enum { UI_PARTY_GRID, UI_PARTY_DOWN, UI_PARTY_ACROSS };

typedef struct UiPartyPage {
    UiPageIn in;
    UiPageTop top;              /* right: "5/6"                                */
    UiPartyPlace place[6];      /* the DS's: column + 2 * row                  */
    int column;                 /* out: UI_PARTY_*: the DS's two columns, one under the other, side by side */
    int cur;                    /* the chosen place, or -1 (a button is)       */
    u32 cur_age;
    int from;                   /* the place a Pokemon moves from, or -1       */
    int detail;                 /* the place whose Pokemon the side shows, or -1 */
    const UiImage *front;       /* its picture, which moves: front_ox, front_oy is the point of it that stays in its place */
    int front_ox, front_oy;
    int type1, type2;           /* of that Pokemon; type2 UI_NO_VALUE: none    */
    const char *held;           /* what it holds, or the game's word for nothing */
    const UiImage *held_icon;   /* NULL: nothing                               */
    const char *next_label, *next;      /* the points to the next level; next "": an Egg, or nobody */
    int exp_now, exp_all;       /* the level's bar; exp_all 0: the last level  */
    UiPageMove move[4];
    UiPageItem item;            /* used, given or taught here; id 0: none      */
    int n_order, order[6];      /* entering: the places entered so far, and how many are needed */
    int order_max;              /* 0: nothing is entered here                  */
    const char *prompt;         /* the question at the foot, "" while the game speaks */
    UiSaid said;                /* the game's own words (text NULL: none)      */
    UiAnswers act;              /* the Pokemon's menu, or YES and NO           */
    int act_kind[UI_ANSWERS_MAX];           /* UI_ACT_*                        */
    UiPageButton confirm, cancel;           /* entering                        */
    UiPageButton leave;         /* straight back to the field                  */
    int stats;                  /* 0: none, 1: what a level brought, 2: the new values */
    struct { const char *name; int value; } stat[UI_PARTY_STATS];
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
} UiPartyPage;

/* ---- the summary ---- */

enum { UI_SUM_STATUS, UI_SUM_MOVES, UI_SUM_RIBBONS, UI_SUM_EGG, UI_SUM_FORGET,
       UI_SUM_SKILLS };         /* its own page only where the style says `apart` */
#define UI_SUM_TABS  4
#define UI_RIBBONS_MAX 81

typedef struct UiSummaryStat {
    const char *name;
    int value, base;            /* base: without what the nature does          */
    int nature;                 /* 1 raises it, -1 lowers it                   */
    int iv, ev;                 /* UI_NO_VALUE: not asked for (Options, EXTRAS) */
} UiSummaryStat;

typedef struct UiSummaryPage {
    UiPageIn in;
    UiPageTop top;              /* right: "1/5", "" with one alone             */
    int page;                   /* UI_SUM_*                                    */
    int n_tab;
    struct { const char *label; int page; UiSpot spot; } tab[UI_SUM_TABS];
    int apart;                  /* out: 1: INFO (UI_SUM_STATUS) and SKILLS are two tabs, 0: one STATUS page, -1: the
                                   moves stand on it too, so there is no tab for them (the page is UI_SUM_MOVES) */
    int moves_in_row;           /* out: left and right select moves            */
    int hot_tab;                /* the tab under the pointer, or -1            */
    UiPageMon mon;
    u32 mon_age;                /* frames since this Pokemon came              */
    const UiImage *front;
    int front_ox, front_oy;
    int type1, type2;           /* type2 UI_NO_VALUE: none                     */
    UiPageItem item;            /* what it holds                               */
    const char *no_item;        /* the word for nothing                        */
    int ball;                   /* the ball it was caught in (its item number) */
    int markings;               /* the six marks, a bit each                   */
    int pokerus;                /* 1 it has it, 2 it had it                    */
    /* the facts */
    const char *dex_label, *dex;        /* "---": not in this Pokedex          */
    const char *ot_label, *ot;
    int ot_girl;                /* 0, 1                                        */
    const char *id_label, *id;
    const char *exp_label, *exp, *next_label, *next;
    int exp_now, exp_all;       /* the level's bar                             */
    const char *nature;         /* "Adamant"                                   */
    const char *trait;          /* "Likes to run."                             */
    const char *met_date, *met_place;
    const char *met_level;      /* "Met at Lv. 5."                             */
    const char *egg_title, *egg_text;   /* "The Egg Watch"                     */
    /* the stats: HP, Attack, Defense, Sp. Atk, Sp. Def, Speed */
    int hp;
    UiSummaryStat stat[6];
    const char *ability_label, *ability, *ability_text;
    /* the moves; the fifth is the new one of UI_SUM_FORGET */
    UiPageMove move[5];
    int cur_move;               /* the chosen one, or -1                       */
    int held_move;              /* the one that is picked up (to move it, or to forget it), or -1 */
    u32 cur_age;
    const char *power_label, *accuracy_label;
    const char *refusal;        /* in place of the description: this move cannot go */
    UiPageButton yes, no;       /* UI_SUM_FORGET: "FORGET", "BACK" or "GIVE UP" */
    /* the ribbons */
    int n_ribbon, cur_ribbon;
    const char *no_ribbons;     /* the page's words with n_ribbon 0            */
    struct { const UiImage *icon; const char *name, *text; UiSpot spot; } ribbon[UI_RIBBONS_MAX];
    int ribbon_first;           /* out: the first one that is shown (a row begins with it) */
    int ribbon_cols;            /* out: how many stand in a row, for the arrows */
    UiSpot prev, next_mon;      /* out: the other Pokemon; w 0: only by the keys */
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's                        */
    const char *prompt;         /* UI_SUM_FORGET: what the game asks           */
} UiSummaryPage;

/* ---- the Bag ---- */

#define UI_BAG_POCKETS 6
#define UI_BAG_ROWS    13
enum { UI_BAG_LIST, UI_BAG_ACTIONS, UI_BAG_SAY, UI_BAG_ASK, UI_BAG_AMOUNT, UI_BAG_KINDS };

typedef struct UiBagRow {
    UiPageItem item;            /* id 0: an empty row                          */
    int can_register, registered;
    UiSpot spot, mark_spot;     /* out: the row, its Y mark                    */
} UiBagRow;

typedef struct UiBagPage {
    UiPageIn in;
    UiPageTop top;              /* right: the pocket's name                    */
    int step;                   /* UI_BAG_*                                    */
    int n_pocket, pocket;
    struct { const char *name; int n; UiSpot spot; } pockets[UI_BAG_POCKETS];
    int n;                      /* items in the pocket                         */
    int first, n_row;           /* the first row's place in it, the rows in view */
    UiBagRow row[UI_BAG_ROWS];
    int cur;                    /* the chosen row, or -1                       */
    u32 cur_age;
    int moving;                 /* the chosen item is being moved by hand      */
    int slide;                  /* a finger drags the list: 1/256 rows it stands higher */
    UiPageItem shown;           /* the chosen item, whole                      */
    const char *empty;          /* the words of an empty pocket                */
    const char *said;           /* what the game says or asks, "": nothing     */
    UiAnswers ask;              /* the actions, YES and NO, or the kinds to look for */
    int amount, amount_max;
    int price;                  /* of that amount, UI_NO_VALUE: it is not sold */
    int money;
    UiSpot less, more;          /* out: the amount's arrows, one at a time     */
    UiPageHints hints;
    UiSpot list;                /* out: the list, for the wheel and the finger */
    UiSpot panel;               /* out: as UiSavePage's                        */
    int seen;                   /* out: the rows it shows at once, 0: seven (12 at most) */
    UiSpot less10, more10;      /* out: the amount's arrows for ten            */
    int middle;                 /* out: 1: the chosen row always stands at seen / 2 and the list runs through it: `first`
                                   can be below 0, the rows outside the list have id 0 and no words */
    int girl;                   /* the player's Bag is the girl's, 0: the boy's */
    int sells;                  /* the shop buys here: the money belongs on the page */
    UiSpot before, after;       /* out: arrows to the pocket before and after  */
} UiBagPage;

/* ---- the shop ---- */

#define UI_SHOP_ROWS 13
enum { UI_SHOP_LIST, UI_SHOP_AMOUNT, UI_SHOP_ASK, UI_SHOP_SAY };
enum { UI_PAY_MONEY, UI_PAY_POINTS, UI_PAY_ITEM };          /* money, Battle Points, an item (`with`) */

typedef struct UiShopRow {
    UiPageItem item;            /* id 0: the way out, by its name; at a move tutor's `move` is there and icon NULL */
    int price;                  /* UI_NO_VALUE: none                           */
    UiSpot spot;                /* out                                         */
} UiShopRow;

typedef struct UiShopPage {
    UiPageIn in;                /* the world stands behind it, as it is        */
    UiPageTop top;              /* right: the place's name                     */
    int step;                   /* UI_SHOP_*                                   */
    int n;                      /* rows of the whole list, the way out is the last */
    int first, n_row;           /* as the Bag's                                */
    UiShopRow row[UI_SHOP_ROWS];
    int cur;                    /* the chosen row, or -1                       */
    u32 cur_age;
    int slide;                  /* as the Bag's                                */
    UiPageItem shown;           /* the chosen item, whole; count: how many the Bag has */
    int pay;                    /* UI_PAY_*                                    */
    UiPageItem with;            /* the item it takes                           */
    int purse;                  /* what the player has of it                   */
    const char *said;           /* what the shop says or asks, "": nothing     */
    int more;                   /* it waits for a key                          */
    UiAnswers ask;              /* OK and BACK, or YES and NO                  */
    int amount, amount_max, price;          /* price: of one                   */
    UiSpot less, more1, less10, more10;     /* out: the amount's arrows        */
    UiPageHints hints;
    UiSpot list, panel;         /* out: as the Bag's                           */
    int seen;                   /* out: the goods it shows at once, 0: seven (UI_SHOP_ROWS less one row of them at most).
                                   It may change with the step: the chosen one stays in sight */
    int across;                 /* out: how many stand side by side, 0: one.  They run along the rows, `first` begins
                                   one, and UP and DOWN still go one back and one on */
    int middle;                 /* out: as the Bag's; not with `across`        */
    int room_end;               /* out, for a page without a `panel`: where its own things begin at the right.  The
                                   world moves aside so that the room, which may end there, reaches it.  0: not moved */
    int room_ends;              /* the room itself ends there, black beside it: a Pokémon Center's */
    int room_foot;              /* out: the row where the page's words begin, over the whole width.  The world moves down so
                                   that a room that ends (room_ends) reaches it, never further than the top bar covers.
                                   0: not moved */
} UiShopPage;

/* ---- the battle ---- */

#include "theme_battle.h"

/* ---- pages with a header of their own ---- */

#include "pages/name.h"
#include "pages/townmap.h"
#include "pages/card.h"
#include "pages/title.h"
#include "pages/ask.h"
#include "pages/settings.h"
#include "pages/dex.h"
#include "pages/pc.h"
#include "pages/cgear.h"
#include "pages/habitat.h"
#include "pages/say.h"
#include "pages/moves.h"
#include "pages/badges.h"
#include "pages/medals.h"
#include "pages/note.h"
#include "pages/opening.h"
#include "pages/cgear2.h"
#include "pages/help.h"
#include "pages/cgear_apps.h"
#include "pages/diploma.h"
#include "pages/mail.h"
#include "pages/hall.h"
#include "pages/trade.h"
#include "pages/multiplayer.h"
#include "pages/gift.h"
#include "pages/manual.h"
#include "pages/cgear2.h"
#include "pages/unova.h"
#include "pages/words.h"

/* ---- the table ---- */

/* The pages a theme may draw on a canvas of 480 x 270 dots, a third larger
 * than the others' (UiThemePages.large). */
enum { UI_LARGE_CARD = 1, UI_LARGE_PC = 2, UI_LARGE_MAIL = 4, UI_LARGE_DIPLOMA = 8,
       UI_LARGE_CGEAR = 16 /* 480 is enough for it, at the usual scale (ui_page_want_narrow) */ };

/* A new page goes in at the end. */
struct UiThemePages {
    unsigned large;             /* UI_LARGE_*: this theme's pages of 480 x 270 dots */
    int cgear_fine;             /* 1: the C-Gear's menu draws at the window's own pixels (fine.h) */
    void (*hints)(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent);
    void (*field_bar)(EidosUiCtx *c, UiFieldBar *m);
    void (*field_menu)(EidosUiCtx *c, UiFieldMenu *m);
    void (*field_talk)(EidosUiCtx *c, UiFieldTalk *m);
    void (*field_list)(EidosUiCtx *c, UiFieldList *m);
    void (*save)(EidosUiCtx *c, UiSavePage *m);
    void (*options)(EidosUiCtx *c, UiOptionsPage *m);
    void (*party)(EidosUiCtx *c, UiPartyPage *m);
    void (*summary)(EidosUiCtx *c, UiSummaryPage *m);
    void (*bag)(EidosUiCtx *c, UiBagPage *m);
    void (*shop)(EidosUiCtx *c, UiShopPage *m);
    void (*battle)(EidosUiCtx *c, UiBattle *m);         /* every state but the two below */
    void (*battle_bag)(EidosUiCtx *c, UiBattle *m);     /* UI_BTL_POCKETS to UI_BTL_ITEM */
    void (*battle_party)(EidosUiCtx *c, UiBattle *m);   /* UI_BTL_PARTY, UI_BTL_PARTY_MENU */
    void (*name)(EidosUiCtx *c, UiNamePage *m);
    void (*townmap)(EidosUiCtx *c, UiTownMapPage *m);
    void (*card)(EidosUiCtx *c, UiCardPage *m);
    void (*title_menu)(EidosUiCtx *c, UiTitlePage *m);
    void (*settings)(EidosUiCtx *c, UiSettingsPage *m);
    void (*dex)(EidosUiCtx *c, UiDexPage *m);
    void (*pc)(EidosUiCtx *c, UiPcPage *m);
    void (*cgear)(EidosUiCtx *c, UiCgearMenu *m);
    void (*cgear_custom)(EidosUiCtx *c, UiCgearCustom *m);
    int exact_arrows;           /* 1: the hints name the arrows that do something ("Up Down"); 0: "Arrows" on every list */
    int empty_ribbons;          /* 1: the summary has its RIBBONS tab for a Pokemon without one too (UiSummaryPage.no_ribbons) */
    short title_dx, title_dy;   /* the scene behind the title menu stands this many dots aside, so that the rows leave it free */
    void (*habitat)(EidosUiCtx *c, UiHabitatPage *m);   /* the second games' Habitat List */
    void (*moves)(EidosUiCtx *c, UiMovesPage *m);       /* the Move Reminder, the move that goes in a battle */
    void (*badges)(EidosUiCtx *c, UiBadgesPage *m);
    void (*medals)(EidosUiCtx *c, UiMedalsPage *m);     /* the second games' Medal Box */
    void (*rally)(EidosUiCtx *c, UiRallyPage *m);
    void (*field_note)(EidosUiCtx *c, UiFieldNote *m);  /* what the player just got, over the field */
    void (*begin)(EidosUiCtx *c, UiBeginPage *m);       /* a new game's first questions */
    void (*first)(EidosUiCtx *c, UiFirstPage *m);       /* the first Pokemon */
    void (*dress)(EidosUiCtx *c, UiGear2Page *m);       /* the second games' C-Gear being changed */
    void (*help)(EidosUiCtx *c, UiHelpPage *m);
    void (*wireless)(EidosUiCtx *c, UiWirelessPage *m);
    void (*online)(EidosUiCtx *c, UiOnlinePage *m);
    void (*tag_log)(EidosUiCtx *c, UiTagLogPage *m);
    void (*diploma)(EidosUiCtx *c, UiDiplomaPage *m);
    void (*mail)(EidosUiCtx *c, UiMailPage *m);
    void (*hall)(EidosUiCtx *c, UiHallPage *m);         /* the PC's Hall of Fame record */
    void (*trade)(EidosUiCtx *c, UiTradePage *m);       /* a trade between two players */
    void (*together)(EidosUiCtx *c, UiTogetherPage *m); /* the title's Multiplayer screen */
    void (*look)(EidosUiCtx *c, UiLookPage *m);         /* the player's name and look there */
    void (*play_list)(EidosUiCtx *c, UiPlayListPage *m);    /* the co-op games to host or restore */
    void (*play_options)(EidosUiCtx *c, UiPlayOptionsPage *m);  /* a mod's options, a world's rules, a room */
    void (*joining)(EidosUiCtx *c, UiJoiningPage *m);
    void (*lobby)(EidosUiCtx *c, UiLobbyPage *m);
    void (*gift)(EidosUiCtx *c, UiGiftPage *m);         /* Mystery Gift */
    void (*album)(EidosUiCtx *c, UiAlbumPage *m);       /* its Card Album */
    int battle_lists;           /* 1: of a battle this theme draws only the Bag and the party's list and its menu, over the
                                   plates as they are (`battle` is NULL), with the keys of the plain arrangement: the
                                   game's own cursor goes over the two columns and BACK (UiBattle.back_hover), the menu
                                   has CANCEL as its fourth row, the items used last are entries (cur == n_row, last_cur) */
    void (*manual)(EidosUiCtx *c, UiManualPage *m);     /* the Help program of the Pokemon Center's PC */
    int keyboard;               /* 1: `name` also draws eidos' own keyboard (UiNamePage.n_bar, line) */
    int name_fine;              /* 1: the name entry draws at the window's own pixels (fine.h) */
    void (*saves)(EidosUiCtx *c, UiSavesPage *m);       /* the title menu's save files */
    void (*title_start)(EidosUiCtx *c, const UiTitleStart *m);  /* the title's PRESS START; NULL: the plate of theme.h */
    void (*ask)(EidosUiCtx *c, UiAsk *m);               /* a question of eidos' own; NULL: ui_dialog's window */
    void (*unova)(EidosUiCtx *c, UiUnovaPage *m);       /* the second games' Unova Link */
    void (*words)(EidosUiCtx *c, UiWordsPage *m);       /* the easy chat */
};
typedef struct UiThemePages UiThemePages;

/* The theme's page, when it draws it and the canvas has room for it (a fine
 * canvas of 640 x 360 dots at least); else 0, and the plain arrangement is
 * said in the log once a page.  `name` is the page's word for that line. */
const UiThemePages *ui_theme_pages(void);
/* The pages asked for from here on are drawn on a canvas of w x h dots of their own (a small picture of a page), not
 * on the window's; 0 x 0: on the window's again. */
void ui_theme_pages_canvas(int w, int h);
/* For the match of a page's recipe: takes the canvas of 480 x 270 dots for
 * this frame when the theme draws the page that large (UI_LARGE_*). */
void ui_page_want_large(unsigned page);
/* The same for a page that fits a canvas of 480 dots as it is (4:3): the scale stays. */
void ui_page_want_narrow(unsigned page);
int ui_theme_page_missing(const char *name);
/* The hint's key for a list that only UP and DOWN go through. */
const char *ui_page_list_arrows(void);
#define UI_THEME_PAGE(slot) \
    (ui_theme_pages() != NULL && (ui_theme_pages()->slot != NULL || ui_theme_page_missing(#slot)))

/* The pointer on a spot: EIDOS_UI_HOVER, EIDOS_UI_CLICK, as eidos_ui_hit,
 * against the leaning sides. */
int ui_spot_hit(const UiSpot *s);
/* The smallest box round a spot. */
EidosUiRect ui_spot_box(const UiSpot *s);
/* Fills the part every page is given; age and closing stay the recipe's. */
void ui_page_in(const EidosUiCtx *c, const struct EidosUiFrame *f, UiPageIn *in);
/* The game's clock (the PC's, before the game has read it): 0 when there is none. */
struct tm;
int ui_page_clock(struct tm *t);
/* The top bar's words; `clock` is the caller's room for the time. */
void ui_page_top(UiPageTop *t, const char *title, const char *right, char *clock, int n);
/* The field's bar for a page that keeps it in sight: every button is off; NULL outside the field. */
UiFieldBar *ui_page_field_bar(const EidosUiCtx *c, const struct EidosUiFrame *f);
/* The name of the place the player is in, as the field's bar says it. */
const char *ui_page_place(void);
/* A click beside the page's own ground (`panel`), and not on a key hint. */
int ui_page_beside(const UiPageIn *in, const UiSpot *panel, const UiPageHints *h);
/* One hint more. */
void ui_page_hint(UiPageHints *h, const char *key, const char *what);
/* The number of the hint tapped this frame, or -1; UI_HINT_RIGHT the button
 * at the bar's right end.  The controller's button does its work here. */
#define UI_HINT_RIGHT (-2)
int ui_page_hints_tapped(const UiPageHints *h);
/* Which key of a hint that names two ("L R") the tap means: -1 its left half, 1 its right half. */
int ui_page_hint_side(const UiPageHint *h);
/* The same, and the tapped hint does what its key does; "L R" is L on its left half and R on its right. */
int ui_page_hints_input(const UiPageHints *h);
/* The theme draws the way from page to page itself: the frame's crossfade is
 * not laid over this frame. */
void ui_page_own_motion(void);
/* The first canvas row the page covers over the whole width while the field
 * is seen above it: the world's picture stands higher by what the player
 * needs to be seen whole.  To be said every frame, with the row where the
 * ground is now (it may still be sliding). */
void ui_page_world_foot(int row);
/* The same for a page that covers the right side: its edge runs from x0 on
 * row y0 to x1 on row y1, and the world's picture stands further left by
 * what the player needs to be seen whole. */
void ui_page_world_right(float y0, float x0, float y1, float x1);
/* The title menu: the title's scene stands this far beside its place, in
 * dots of a window 360 high, instead of the style's title_dx and title_dy.
 * To be said every frame. */
void ui_page_title_scene(float dx, float dy);
/* What the page said last; 0: nothing in the last frames. */
int ui_page_title_scene_at(int *dx, int *dy);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_UI_THEME_PAGES_H */
