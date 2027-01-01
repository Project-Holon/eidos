/*
 * engine/ui/pages/manual.h -- the Help program behind the Pokemon Center's
 * PC as a page a theme draws (theme_pages.h): two ways in, the categories,
 * their topics, and the chosen topic with its picture and words.  What a
 * line opens can stand beside it.
 */
#ifndef EIDOS_UI_PAGES_MANUAL_H
#define EIDOS_UI_PAGES_MANUAL_H

#define UI_MANUAL_ROWS 16

enum { UI_MANUAL_START, UI_MANUAL_CATEGORIES, UI_MANUAL_TOPICS, UI_MANUAL_READ };

typedef struct UiManualRow {
    const char *label;
    int unread;                 /* a topic never opened: "NEW!"                */
    UiSpot spot;                /* out                                         */
} UiManualRow;

typedef struct UiManualPage {
    UiPageIn in;
    UiPageTop top;              /* title: "HELP"; right: where it is, "MAIN MENU", "SHOW ALL", or "" */
    int step;                   /* UI_MANUAL_*; READ: the chosen topic is open, the arrows turn its pages */
    u32 step_age;
    /* the lines to choose from.  UP and DOWN go through them all and round, LEFT and RIGHT six at a time */
    int n, first, total;        /* lines here, the first of them, all; the recipe moves `first` so that `cur` is in view */
    int seen;                   /* out: lines the page has room for, 6 to UI_MANUAL_ROWS */
    int cur;                    /* of row[]                                    */
    u32 cur_age;
    UiManualRow row[UI_MANUAL_ROWS];
    UiSpot list;                /* out: the wheel                              */
    /* START and CATEGORIES: what the chosen line opens */
    const char *open_title;
    int n_open, open_total;     /* lines here, all; the page may show fewer    */
    const char *open[UI_MANUAL_ROWS];
    /* TOPICS: the first page of the chosen topic; READ: the open page */
    const char *title;          /* "CONTINUE"                                  */
    const char *words;          /* the page's text, with the DS's line ends    */
    const char *flat;           /* the same without them: only paragraphs end a line */
    const UiImage *picture;     /* the game's, 256 x 192, or NULL: this page has none */
    int page, pages;            /* 0 to pages - 1                              */
    UiSpot prev, next;          /* out; w 0: not there                         */
    const char *say;            /* "Please select a category.", or ""          */
    const char *back;           /* "BACK"                                      */
    int back_down;              /* it is being pressed                         */
    UiSpot back_spot;           /* out; a page may leave it out                */
    UiPageHints hints;
    UiSpot panel;
} UiManualPage;

#endif
