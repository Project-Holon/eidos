/*
 * engine/ui/pages/cgear_apps.h -- what the C-Gear's entries open, as pages
 * a theme draws (theme_pages.h): WIRELESS, ONLINE, the help and the Tag Log.
 */
#ifndef EIDOS_UI_PAGES_CGEAR_APPS_H
#define EIDOS_UI_PAGES_CGEAR_APPS_H

/* One of an app's large buttons. */
typedef struct UiGearButton {
    const char *label;          /* "ENTRALINK"                                 */
    const char *words;          /* what it does, or how things are there now; may have several lines */
    int off;                    /* there is nothing behind it                  */
    int lit;                    /* the keys or the pointer are on it           */
    int calls;                  /* somebody is there: `words` says who         */
    UiSpot spot;                /* out                                         */
} UiGearButton;

/* ---- WIRELESS ---- */

#define UI_WIRELESS_BUTTONS 2
#define UI_WIRELESS_FACTS 3

typedef struct UiWirelessPage {
    UiPageIn in;
    UiPageTop top;              /* title: "WIRELESS"                           */
    int n_button, n_fact;
    UiGearButton button[UI_WIRELESS_BUTTONS];
    struct { const char *name, *value; } fact[UI_WIRELESS_FACTS];
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiWirelessPage;

/* ---- ONLINE ---- */

typedef struct UiOnlinePage {
    UiPageIn in;
    UiPageTop top;              /* title: "ONLINE"                             */
    UiGearButton button;        /* GAME SYNC                                   */
    const void *said;           /* the game's window as it prints it now (ui_letters), or NULL: the button
                                   can be chosen */
    int busy;                   /* it is saving: nothing can be pressed        */
    UiAnswers ask;              /* YES and NO, while the game asks             */
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiOnlinePage;

/* ---- the help ---- */

#define UI_GEAR_HELP_LINES 8
#define UI_GEAR_HELP_PAGES 16

typedef struct UiGearHelpPage {
    UiPageIn in;
    UiPageTop top;              /* title: "HELP"                               */
    int page, pages;            /* from 0                                      */
    const char *title;          /* what this page is about                     */
    int n_line;
    const char *line[UI_GEAR_HELP_LINES];       /* as the game breaks them     */
    const char *text;           /* the same in one piece                       */
    const UiImage *mark;        /* the game's picture of the page, or NULL     */
    UiPageHints hints;
    UiSpot panel;               /* out                                         */
} UiGearHelpPage;

/* ---- the Tag Log ---- */

#define UI_TAG_ROWS 12

typedef struct UiTagRow {
    const char *name, *greeting;
    u32 rgb;                    /* the passer-by's own colour                  */
    const UiImage *face;        /* their small picture, or NULL                */
    int rank;                   /* the research rank, 0 to 5                   */
    int hover;
    UiSpot spot;                /* out                                         */
} UiTagRow;

enum { UI_TAG_NAME, UI_TAG_WORK, UI_TAG_HOBBY, UI_TAG_TIME, UI_TAG_FROM, UI_TAG_FACTS };

typedef struct UiTagLogPage {
    UiPageIn in;
    UiPageTop top;              /* title: "TAG LOG"                            */
    const char *people, *total; /* the game's "N Ppl." and "Total: N"          */
    const char *news;           /* the game's message while it shows one, else "" */
    int n, first, count;        /* the rows given, the first of them in the log, and the log's length */
    int cur;                    /* the chosen one of row[], or -1              */
    UiTagRow row[UI_TAG_ROWS];
    int shown;                  /* out: the rows there is room for, 1 to UI_TAG_ROWS */

    /* the chosen passer-by; has_profile 0: nobody, or a record without one */
    int has_profile;
    const char *profile_title;  /* "PASSER-BY"                                 */
    struct { const char *label, *value; } fact[UI_TAG_FACTS];   /* UI_TAG_NAME ... */
    const char *sentence;       /* what they say                               */
    struct { const char *label, *value; } count_of[2];  /* times thanked, people passed by */
    const char *came, *doing;   /* when they passed, and what they were doing (may have two lines) */
    const UiImage *picture;     /* them, whole                                 */
    const UiImage *rank_mark;
    const UiImage *map;         /* the region's map                            */
    int map_x, map_y;           /* where they passed, in the map's dots; map_x UI_NO_VALUE: it is not on it */
    const UiImage *doing_mark;  /* stands beside them on the map, or NULL      */

    /* the player's own */
    const char *own_title, *own_greeting, *own_count[2];

    /* The theme shows the profile apart from the list (sheet, out: 1): A
     * brings it, B takes it away, and `slide` is how far it is there, 0 to
     * 256.  0: both are in sight, and A thanks at once. */
    int sheet;
    int slide;
    UiPageHints hints;
} UiTagLogPage;

#endif /* EIDOS_UI_PAGES_CGEAR_APPS_H */
