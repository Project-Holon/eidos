/*
 * engine/ui/pages/help.h -- a page of help: its topics, and the chosen one's
 * words.  The C-Gear's help in every game.
 */
#ifndef EIDOS_UI_PAGES_HELP_H
#define EIDOS_UI_PAGES_HELP_H

#define UI_HELP_TOPICS 12
#define UI_HELP_LINES 8

typedef struct UiHelpPage {
    UiPageIn in;
    UiPageTop top;              /* title: "HELP", right: "C-Gear"              */
    int n;                      /* 0: one run of pages without topics          */
    struct {
        const char *label;
        int pages;              /* how many it has                             */
        UiSpot spot;            /* out                                         */
    } topic[UI_HELP_TOPICS];
    int cur;
    u32 cur_age;
    const char *title, *words;  /* the page that is open                       */
    int page;                   /* 0 to topic[cur].pages - 1, or to n_page - 1 */
    UiSpot prev, next;          /* out; w 0: there is only one                 */
    UiPageHints hints;
    int n_page;                 /* the pages of a help without topics          */
    const UiImage *mark;        /* the game's picture of the page, or NULL     */
    int n_line;                 /* `words` again as the game breaks them, 0: not given */
    const char *line[UI_HELP_LINES];
    UiSpot panel;               /* out: as UiSavePage's                        */
} UiHelpPage;

#endif
