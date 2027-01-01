/*
 * engine/ui/pages/medals.h -- Black 2 and White 2's Medal Box, and the Medal
 * Rally of a player who was passed by.
 */
#ifndef EIDOS_UI_PAGES_MEDALS_H
#define EIDOS_UI_PAGES_MEDALS_H

#define UI_MEDALS_VIEW 80
#define UI_MEDAL_SHOWS 8
#define UI_MEDAL_MANUAL 4
enum { UI_MEDALS_COLUMNS, UI_MEDALS_NAMES };    /* pictures side by side, or a list with names */

typedef struct UiMedal {
    int id;
    int hint;                   /* a Hint Medal: its picture and its name are the question mark's */
    int is_new;                 /* not looked at yet                           */
    const UiImage *icon;        /* 32 x 32                                     */
    int tone;                   /* the palette of its picture, 0 to 4; 5: a hint's */
    const char *name;
    UiSpot spot;                /* out                                         */
    UiSpot box;                 /* out, UI_MEDALS_NAMES: the box that makes it the Favorite Medal */
} UiMedal;

typedef struct UiMedalsPage {
    UiPageIn in;
    UiPageTop top;              /* title: "MEDAL BOX"; right: "Medals Collected 30/42" */
    int view;                   /* UI_MEDALS_*                                 */
    int total;                  /* 0 to 255 with the display that is chosen    */
    int first, n;               /* medal[0]'s place among them, and how many are given here */
    UiMedal medal[UI_MEDALS_VIEW];
    int cur;                    /* its place among `total`, or -1              */
    u32 cur_age;
    int cols, rows;             /* out: how many stand in a row, how many rows show whole: the recipe scrolls by rows and
                                   gives that many the next frame (cols * rows up to UI_MEDALS_VIEW) */
    int across;                 /* out: 1: they fill row after row; 0: column after column, as on the DS */
    UiSpot up, down, list;      /* out                                         */
    int favorite;               /* its id, or UI_NO_VALUE                      */
    const char *favorite_label; /* "Favorite Medal"                            */
    /* the chosen one, "" and NULL when there is none */
    const char *date_label, *date;      /* "Date Obtained", or a hint's "Date Received" */
    const char *text;           /* what it is for, or the hint; as long as the game's (six lines) */
    int turning;                /* its picture shines as the game does it: frames since then, UI_NO_VALUE: no */
    const char *empty;          /* the page's words with total 0               */
    /* how the Medals are shown */
    const char *question;       /* "How should the Medals be displayed?"       */
    UiAnswers show;             /* the display menu, n 0: it is closed         */
    int show_now;               /* the answer that is in use now, or -1        */
    /* the manual, a page in the box's place: n_manual 0 when it is closed */
    int n_manual;
    const char *manual_title;   /* "MEDAL BOX FEATURES"                        */
    const char *manual_note;    /* "A manual is wedged inside the Medal Box."  */
    struct {
        const char *key;        /* "A", "START"; "": none                      */
        const char *text;
    } manual[UI_MEDAL_MANUAL];
    UiSay say;
    UiPageHints hints;
} UiMedalsPage;

/* The Medal Rally of another player. */
typedef struct UiRallyPage {
    UiPageIn in;
    UiPageTop top;              /* title: "MEDAL RALLY"; right: the player's name, or "3/12" */
    const char *title;          /* "Rosa's Medal Rally"                        */
    const UiImage *player;      /* the figure of the game, or NULL             */
    int girl;
    const char *count_label, *count;    /* "Medals received", "64"             */
    int rank;                   /* the game's, 0 and up; UI_NO_VALUE: not shown */
    const char *favorite_label;
    const UiImage *icon;        /* the Favorite Medal; NULL: there is none     */
    const char *name, *text;    /* `name` without one: "None"                  */
    const char *date_label, *date;      /* the day they met, "": not shown     */
    int prev, next;             /* there is another player before, after       */
    UiSpot prev_spot, next_spot;        /* out                                 */
    u32 page_age;               /* frames since this player came               */
    UiPageHints hints;
} UiRallyPage;

#endif
