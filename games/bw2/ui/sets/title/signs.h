/*
 * games/bw2/ui/sets/title/signs.h -- the signs of this game's styles
 * (UiStyleSign.draw): a square `size` dots wide with its corner at (x, y).
 */
#ifndef BW2_TITLE_SIGNS_H
#define BW2_TITLE_SIGNS_H

struct EidosUiCtx;

void bw2_sign_achroma(struct EidosUiCtx *c, float x, float y, float size, int lit);
void bw2_sign_horos(struct EidosUiCtx *c, float x, float y, float size, int lit);
void bw2_sign_helix(struct EidosUiCtx *c, float x, float y, float size, int lit);

#endif /* BW2_TITLE_SIGNS_H */
