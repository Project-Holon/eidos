/*
 * engine/ui/pages/unova.h -- Black 2 and White 2's Unova Link: its menus,
 * the Keys, the Memory Link and the link with a Nintendo 3DS.  The C-Gear's
 * Pass Powers and a Funfest Mission are the same page with facts on it.
 */
#ifndef EIDOS_UI_PAGES_UNOVA_H
#define EIDOS_UI_PAGES_UNOVA_H

#define UI_UNOVA_ROWS 6         /* rows of a list in view                      */
#define UI_UNOVA_KEYS 7
#define UI_UNOVA_FACTS 10

typedef struct UiUnovaRow {
    const char *label;          /* "KEY SYSTEM"                                */
    const char *value;          /* at its right end: "x10"; NULL: nothing      */
    int locked;                 /* a Key is missing for it                     */
    int current;                /* the setting in use now                      */
    int fresh;                  /* a Memory that was not looked at yet         */
    UiSpot spot;                /* out                                         */
} UiUnovaRow;

/* "Time Left" and "4:58". */
typedef struct UiUnovaFact {
    const char *label, *value;
    int fresh;                  /* a record                                    */
} UiUnovaFact;

/* The program's parts, each with a colour of its own on the DS. */
enum { UI_UNOVA_MAIN, UI_UNOVA_KEY, UI_UNOVA_MEMORY, UI_UNOVA_3DS };

typedef struct UiUnovaPage {
    UiPageIn in;
    int part;                   /* UI_UNOVA_*                                  */
    UiPageTop top;              /* title: "UNOVA LINK"; right: the part's name, "Key System" */
    int n, first, total;        /* the rows in view, the first of them, all; n 0: nothing to choose */
    int cur;                    /* of the rows in view, or -1                  */
    u32 cur_age;
    int still;                  /* the rows are only what stands behind the words: they take nothing */
    UiUnovaRow row[UI_UNOVA_ROWS];
    const char *head;           /* the chosen row's words, or the part's name  */
    const char *info;           /* what it does; up to eight lines, its line breaks in it */
    const char *key_label;      /* "Keys Held", over the Keys; "": they are not shown */
    int n_key;
    const char *key[UI_UNOVA_KEYS];
    int n_fact;                 /* in the rows' place, or under the words when there are rows */
    UiUnovaFact fact[UI_UNOVA_FACTS];
    int busy;                   /* it waits for the other console              */
    UiSay say;
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiUnovaPage;

#endif
