/*
 * engine/ui/name.h -- the name entry's own parts: recipe_input.c reads the
 * game and draws the plain arrangement, name_page.c fills a theme's page.
 */
#ifndef EIDOS_UI_NAME_H
#define EIDOS_UI_NAME_H

#include "ui.h"
#include "kit.h"

typedef struct NameState {
    void *w;
    void *args;             /* NameInArgs: the port's keyboard has its own */
    int kind, species, form, maxlen, len;
    int gender;             /* a Pokemon's: 0 male, 1 female, 2 none (the game shows no mark for 2) */
    int page, shift, gx, gy, busy;
    u16 text[12];
    const u8 *grid;         /* the current page's member (width, height, cells) */
} NameState;

int  namein_cell(const NameState *s, int x, int y);     /* a cell's letter */
void namein_size(const NameState *s, int *w, int *h);   /* the page's cells */
int  namein_done(const NameState *s);                   /* the name is taken: only its last message is left */
void namein_question(const NameState *s, char *out, int cap);   /* the words of its message box */
const char *namein_kind_question(int kind);
void namein_space(const NameState *s, int *tx, int *ty);   /* the tap of a cell that types a space */
void namein_typing(const NameState *s, const EidosUiFrame *in);         /* the PC keyboard's letters */
int  namein_ours(const NameState *s);                   /* it was opened for a text of the port's own */
/* Its way back: B on the empty field, and BACK left of the first button
 * (on_first: the game's cursor stands there).  Returns whether BACK has the focus. */
int  namein_back(const NameState *s, int on_first);
void namein_leave(const NameState *s);

/* The ready names a game may offer beside its keys (Black 2 and White 2, games/bw2/ui/sets/input/ready_names.c):
 * how many there are, 0 without them, and where the game's own button for one is on the lower screen. */
#define UI_NAME_READY_MAX 40
int  namein_ready(const NameState *s, char word[][UI_NAME_READY_MAX]) __attribute__((weak));
int  namein_ready_spot(const NameState *s, int i, int *x, int *y) __attribute__((weak));

/* Takes ready name `take`, or with -1 the next one when X is pressed. */
void namein_take_ready(const NameState *s, char word[][UI_NAME_READY_MAX], int n, int take);
int  namein_ready_taken(void);              /* the one taken a moment ago, to be lit; -1 none */

/* name_page.c */
void name_page(EidosUiCtx *c, const EidosUiFrame *in, const NameState *s);

#endif
