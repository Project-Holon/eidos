/*
 * engine/ui/menus/relearn.h -- the Move Reminder: the screen (relearn.c) and
 * its page in a theme (relearn_page.c).
 */
#ifndef EIDOS_UI_MENUS_RELEARN_H
#define EIDOS_UI_MENUS_RELEARN_H

/* Walks the game's cursor to a move of the whole list with its own keys;
 * `take`: and chooses it. */
void relearn_go(int row, int take);
/* `w` the game's PokeSummaryWork, `sel` the chosen move's place in the list. */
void relearn_page(EidosUiCtx *c, const EidosUiFrame *in, u8 *w, const u16 *moves, int count, int sel);

#endif
