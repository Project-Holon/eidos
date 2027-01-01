/*
 * engine/ui/spoken.h -- what a few of the interface's screens keep to
 * themselves, read for speech: each struct is filled by one function at the
 * end of the screen's own file, and called only by engine/access.
 */
#ifndef EIDOS_UI_SPOKEN_H
#define EIDOS_UI_SPOKEN_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The PC boxes (engine/ui/recipe_pc.c). */
enum { PC_UI_BOX_PREV = 100, PC_UI_BOX_NAME, PC_UI_BOX_NEXT, PC_UI_BUTTON0 = 110, PC_UI_STRIP0 = 120 };
enum { PC_UI_OPEN_NONE, PC_UI_OPEN_BOXES, PC_UI_OPEN_LIST, PC_UI_OPEN_MARKS, PC_UI_OPEN_FILTER, PC_UI_OPEN_CHOICE };
typedef struct PcUiNow {
    int mode;               /* PCB_MODE_*                                   */
    int box, boxes;
    int focus;              /* a slot (pc_box.h) or a PC_UI_*                */
    int sel;                /* the slot the buttons are about                */
    int hand, hand_box;     /* the place carried from, -1 nothing            */
    int hand_item;          /* its item is carried, not the Pokemon          */
    const char *hand_name, *hand_item_name;
    int open, cur;          /* PC_UI_OPEN_*, the entry its cursor is on      */
    int boxes_place;        /* the box list places what is carried           */
    const char *list_title, *list_label;
    const char *list_value; /* the filter's: what a condition is set to, what a choice does */
    int list_marks;         /* ... or the marks it is about, a bit each     */
    int list_n, list_enabled, list_marked;      /* marked: the wallpaper in use */
    int list_slot, list_box;
    const char *button;     /* the label of the button in focus              */
    int button_on;
    u32 messages;           /* grows with every message                      */
    const char *message;
    const char *carry;      /* what the hand would do here, "" with none     */
    int carry_bad;          /* and the game refuses it                       */
    int filter;             /* the filter is on: what it does not find is told */
    int found;              /* what it finds in all boxes, -1 without a condition */
} PcUiNow;
int pc_ui_box_found(int box);                   /* and in one box            */
int pc_ui_missed(int slot, int box);            /* the filter shows it grey  */
int pc_ui_now(PcUiNow *out);

/* The Pokedex (engine/ui/recipe_dex.c). */
enum { DEX_UI_NONE, DEX_UI_SPLASH, DEX_UI_LIST, DEX_UI_ENTRY, DEX_UI_LOADING, DEX_UI_SEARCH };
typedef struct DexUiNow {
    int kind;
    int species, number, state;     /* 0 not seen, 1 seen, 2 caught; list: the row's */
    int form, shiny;
    int idle;                       /* the list takes keys (its cursor stands) */
    int sel, count, results, national;
    int page;                       /* 1 info, 2 area, 3 cry, 4 forms       */
    int device;                     /* the style shows every page at once    */
    int forms, view;                /* device: the forms seen, the one shown */
    const u8 *area, *search;        /* the game's own records                */
    void *save;
} DexUiNow;
int dex_ui_now(DexUiNow *out);
int dex_ui_counts(int *seen, int *own);     /* the list's counts */

/* The Trainer Card (engine/ui/menus/card.c). */
int card_ui_now(const void **profile, int *back);       /* one card from its opening to its end */
int card_ui_record(int i, const char **label, char *value, int cap);    /* the back's row i */

/* Current focus of the themed card's subpages. */
enum { CARD_UI_BADGES = 1, CARD_UI_LEADER, CARD_UI_CHANGE, CARD_UI_CLASS, CARD_UI_NATURE };
typedef struct CardUiFocus {
    int page, row, count;
    const char *title, *label, *value, *detail;
} CardUiFocus;
int card_badges_focus(CardUiFocus *out);
int card_change_focus(CardUiFocus *out);

/* The Musical's dress-up (engine/ui/recipe_musical.c). */
enum { DRESS_UI_PROPS, DRESS_UI_PLACES, DRESS_UI_ASK, DRESS_UI_LEAVE };
typedef struct DressUiNow {
    int mode;               /* DRESS_UI_*                                   */
    int page;               /* 0 every prop, else a body part               */
    char part[48];          /* the page's part, "" for every prop           */
    int cur, count;
    int prop;               /* its id, -1 none                              */
    const char *name;       /* the prop in focus, in the game's words       */
    const char *looks;      /* the part it looks nice on                    */
    int worn, isnew, wearable;
    int place, places;      /* the place in focus of those to choose from   */
    const char *place_name;
    int place_taken;
    const char *question;
    int answer;             /* 0 yes, 1 no                                  */
} DressUiNow;
int dress_ui_now(DressUiNow *out);

/* The C-Gear's tiles (engine/ui/field/cgear.c): the top bar's sheet, which
 * only a pointer opens.  state: 0 off, 1 on, -1 none, -2 not available. */
int cgear_ui_tile(int i, const char **name, int *state);
int cgear_ui_press(int i);
/* What a player goes through with the arrows (engine/ui/field/cgear_page.c):
 * the menu with the player's board, or the page of its colours. */
enum { CGEAR_UI_NONE, CGEAR_UI_MENU, CGEAR_UI_COLORS,
       CGEAR_UI_ROWS };        /* Black 2 and White 2: row `cur` of `n`, its choice `col` of `row` (0: none to say) */
typedef struct CgearUiNow {
    int kind;               /* CGEAR_UI_*                                   */
    int cur, n;             /* the menu's entry                             */
    const char *name, *state;       /* it, and what it says ("": nothing)    */
    int col, row;           /* the colours' frame, from 0                   */
    int color;              /* UI_CGEAR_*                                   */
    int shape;              /* 0 to 4                                       */
    int refused;            /* the frame keeps its colour: why, in `words`  */
    const char *words;
} CgearUiNow;
void cgear_ui_now(CgearUiNow *out);

/* The PC's Hall of Fame record as its page has it now (pages/hall.h), NULL
 * while there is none (engine/ui/menus/hall.c). */
const struct UiHallPage *hall_ui_now(void);

/* The Union Room's trade (engine/ui/menus/link_trade.c). */
enum { TRADE_UI_SCENE, TRADE_UI_BROWSE, TRADE_UI_SUMMARY, TRADE_UI_CHOOSE };
typedef struct TradeUiNow {
    int phase;              /* TRADE_UI_*                                   */
    int list;               /* one of the game's lists is open over it      */
    char who[32];           /* the partner                                  */
    char page[48];          /* browse: "PARTY" or the box's name            */
    int place, places;      /* the slot the keys are on, of its page        */
    void *mon;              /* its box record, NULL an empty place; summary, choose: the one shown */
    int feeling;            /* browse: the keys are on this one of the four feelings (a theme's page), or -1 */
    int side;               /* choose: 0 the player's offer, 1 the partner's */
    void *offer[2][3];      /* 0 the player's, 1 the partner's              */
} TradeUiNow;
int trade_ui_now(TradeUiNow *out);

/* The Union Room's card (engine/ui/field/lower_cards.c): the chat's newest
 * line, whether the card is out and has the keys, the button in focus. */
typedef struct UnionUiNow {
    int shown, keys, focus;
    const char *button;
    int newest;                 /* its number, -1 none                      */
    char name[24], text[160];   /* text "": the game still puts it together */
} UnionUiNow;
int union_ui_now(UnionUiNow *out);

#ifdef __cplusplus
}
#endif
#endif
