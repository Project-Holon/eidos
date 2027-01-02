/*
 * engine/ui/pages/ask.h -- a window of eidos' own that asks or tells
 * something: which game, whether a mod goes, that an update is out
 * (theme_pages.h).  It stands over whatever is behind it.
 */
#ifndef EIDOS_UI_PAGES_ASK_H
#define EIDOS_UI_PAGES_ASK_H

typedef struct UiAsk {
    UiPageIn in;                /* any canvas: this page has no least size, it is asked on a phone held upright too */
    const char *words;
    UiAnswers ask;              /* n 0: it only tells.  `away` for a game that is not there yet */
    int done, of;               /* how far the work is, of 0: there is none    */
    UiPageHints hints;
} UiAsk;

/* The caller's side: what ui_dialog is given, and the key hints under it (as ui_hints: key, word). */
typedef struct UiAskIn {
    const char *words;
    const char *const *choice;
    int n, cur;
    int *follow;                /* the caller's own choice: it goes to a choice the pointer comes on.  NULL: it stays */
    u32 away;                   /* bit i: as UiAnswers.away                    */
    int first, total;           /* of a longer list: the first row given, and how many there are; total 0: these are all */
    int done, of;
    const char *const *hint;
    int n_hint;
} UiAskIn;

#define UI_ASK_UP   (-2)        /* *clicked: the arrow over the rows of a longer list, and the one under them */
#define UI_ASK_DOWN (-3)

/* Draws it in the style's own way and says in *clicked which choice was pressed (-1: none).  0: the style has no such
 * page, nothing was drawn and *clicked is not touched. */
int ui_ask(EidosUiCtx *c, const UiAskIn *q, int *clicked);
/* 1: the style has it. */
int ui_ask_styled(void);
/* The styles that have it set the choices one over the other: UP and DOWN do there what LEFT and RIGHT do.  Returns the
 * pressed keys with that said. */
u32 ui_ask_keys(u32 pressed);

#endif
