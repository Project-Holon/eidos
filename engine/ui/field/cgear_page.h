/* engine/ui/field/cgear_page.h -- the C-Gear's menu and its colours with one screen: what field.c and cgear.c ask of
 * cgear_page.c. */
#ifndef EIDOS_FIELD_CGEAR_PAGE_H
#define EIDOS_FIELD_CGEAR_PAGE_H

#include "field.h"
#include "spoken.h"

/* Which channels have somebody, and `on`: a bit an entry with a state (field_cgear_drop). */
typedef struct CgearLinks {
    int wireless, online, on;
} CgearLinks;

/* cgear_menu.c has the menu, the same in every game; these are the game's: */
enum { CGEAR_PRESS_CLOSE, CGEAR_PRESS_STAY, CGEAR_PRESS_PAGE };
typedef struct CgearMenuGame {
    int (*there)(void);         /* its C-Gear's work and code are there        */
    void (*fill)(UiCgearMenu *m, const EidosUiFrame *in, const CgearLinks *l);  /* the entries, the board, the words */
    int (*press)(int entry);    /* CGEAR_PRESS_*: the menu closes, stays, or its page opens */
    int first;                  /* the entry the cursor begins on              */
    int power;                  /* the one that is never off                   */
    int under;                  /* one that lies under a whole row of the others and is reached from all of them, or -1 */
} CgearMenuGame;
extern const CgearMenuGame g_cgear_menu_game;
int cgear_menu_going(void);     /* it is on its way back into the bar          */
void cgear_menu_reset(void);
int cgear_menu_now(CgearUiNow *out);    /* 1: the menu is up, and *out says so  */

/* 1: the menu with the player's board is shown; 0: the sheet as it was (EIDOS_UI_PAGES=0, no board, a small window). */
int cgear_page_on(void);
/* The menu open for one frame.  Returns 0, 1 to close it, 2 to open the page of the colours. */
int cgear_page_menu(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l);
/* The same, only shown (the C-Gear's first start).  Returns the first row under it. */
int cgear_page_show(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l);
/* The menu on its way back into the bar, after it was closed. */
void cgear_page_tail(EidosUiCtx *c, const EidosUiFrame *in);
/* The page of the colours for one frame.  Returns 1 when it is left. */
int cgear_page_custom(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in);
void cgear_page_reset(void);
/* From the field's match: the canvas the theme's menu needs, while it is there. */
void cgear_page_want(void);

/* cgear.c: the plain sheet draws this model (Kosmos) and says where each entry is; the entry's button pressed. */
void field_cgear_plain(EidosUiCtx *c, UiCgearMenu *m);
void field_cgear_press(int entry);

#endif
