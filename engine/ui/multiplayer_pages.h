/*
 * engine/ui/multiplayer_pages.h -- between the Multiplayer screen's recipe
 * (recipe_multiplayer.c: the focus, the keys, what an act does) and its
 * pages in a theme (multiplayer_pages.c).
 */
#ifndef EIDOS_UI_MULTIPLAYER_PAGES_H
#define EIDOS_UI_MULTIPLAYER_PAGES_H

#include "avatar.h"
#include "theme_pages.h"

/* What a target does: EIDOS_SUI_MP_ACT_*, or one of these. */
/* A target that is a row of the model's list (the Mode view's options and
 * Start): act MP_ROW + the row, arg the row's kind (EIDOS_SUI_MP_ROW_*). */
#define MP_ROW  1000
/* The trainer panel: TR_OPEN opens it, TR_NAME the name's keyboard,
 * TR_BODY + part 0 (body), 1..4 (hair, outfit, trousers, skin). */
#define TR_OPEN 900
#define TR_NAME 901
#define TR_BODY 902
#define TR_VISOR 907            /* part 5: the visor and the shoes, in a game that has them */
#define TR_DONE 908
#define TR_LEAVE 909            /* BACK on a page: the B key                   */
#define TR_IS_PART(act) ((act) >= TR_BODY && (act) <= TR_VISOR)

/* The parts of a look in the order a page shows them: 1 to 5 as TR_BODY counts them; how many this game has. */
int  mp_look_parts(int part[5]);
/* A part's label, and its choice in the look (0: the body). */
const char *mp_look_label(int part);
u8  *mp_look_choice(AvatarLook *l, int part);
/* The name of the hero the body stands for. */
const char *mp_hero_name(int body);

#define MP_NONE (-9)

/* Notes a spot of the page as a target of this frame; a click on it does the act. */
void mp_spot(const UiSpot *s, int act, int arg, int on);
/* The same, for a part whose click the page has done itself. */
void mp_spot_still(const UiSpot *s, int act, int arg);
/* The focus stood on this act (arg -1: any arg) when the frame began. */
int  mp_at(int act, int arg);
/* The arg of the target of this act the focus is on or on its way to, or -1. */
int  mp_goes_to(int act);
/* The row (MP_ROW) the focus is on or on its way to, or -1. */
int  mp_goes_to_row(void);
void mp_act(int act, int arg);
/* The row d further on in the page's list of games (they may be out of sight): 0 when this act is not in one, or at its end. */
int  mp_list_next(int act, int arg, int d, int *next_act, int *next_arg);
/* How long the list of the player's games is: the arrows run through it. */
void mp_games_are(int n);

/* Draws the view as the theme's page: 0 when the theme has none for it.  view: EIDOS_SUI_MP_*. */
int  mp_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int in_game, int shown, int trainer);

#endif
