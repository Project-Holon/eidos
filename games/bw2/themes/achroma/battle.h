/*
 * games/bw2/themes/achroma/battle.h -- what the battle's two files share.
 */
#ifndef BW2_THEME_ACHROMA_BATTLE_H
#define BW2_THEME_ACHROMA_BATTLE_H

#include "achroma.h"

#define BTL_YELLOW 0xF8C028u
#define BTL_GREEN  0x68C830u

/* A type's colour, as the game's labels have it. */
u32 btl_type_rgb(int type);

/* ---- battle_plates.c ---- */

/* Every plate, the marks beside them, the party's balls and the Abilities.  low: the row the page's foot part is
 * counted from; own_plate 0: a single battle's own plate is behind something. */
void btl_plates(EidosUiCtx *c, UiBattle *m, int low);
void btl_balls(EidosUiCtx *c, const UiBattle *m, int low);
void btl_abilities(EidosUiCtx *c, const UiBattle *m, int low);
/* The four marks round a Pokemon that is aimed at. */
void btl_corners(EidosUiCtx *c, const EidosUiRect *r);
/* A small triangle, its middle at (x, y): to = 0 down, 1 up, 2 left, 3 right. */
void btl_tri(EidosUiCtx *c, float x, float y, int to, float r, u32 rgb);
/* The HP bar, n dots inside its line. */
void btl_hp_bar(EidosUiCtx *c, int x, int y, int n, int hp, int max, int look);
void btl_exp_bar(EidosUiCtx *c, int x, int y, int n, int fill, int look);
void btl_picture(EidosUiCtx *c, const char *name, int x, int y);

#endif /* BW2_THEME_ACHROMA_BATTLE_H */
