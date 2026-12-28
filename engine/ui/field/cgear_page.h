/* engine/ui/field/cgear_page.h -- the C-Gear's menu and its colours with one screen: what field.c and cgear.c ask of
 * cgear_page.c. */
#ifndef EIDOS_FIELD_CGEAR_PAGE_H
#define EIDOS_FIELD_CGEAR_PAGE_H

#include "field.h"

/* Which channels have somebody, and `on`: a bit an entry with a state (field_cgear_drop). */
typedef struct CgearLinks {
    int wireless, online, on;
} CgearLinks;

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
