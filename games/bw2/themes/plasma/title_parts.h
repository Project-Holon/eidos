/* games/bw2/themes/plasma/title_parts.h -- what the title menu's two arrangements share (title.c, title_before.c). */
#ifndef BW2_THEMES_PLASMA_TITLE_PARTS_H
#define BW2_THEMES_PLASMA_TITLE_PARTS_H

#include "plasma.h"

/* The game's logo, `dot` wide a dot of it. */
void tl_logo(EidosUiCtx *c, const UiImage *im, float x, float y, float dot);
/* The page's own ground, without the title's scene. */
void tl_ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, float foot);
/* eidos' buttons as words of the bar, from x on. */
void tl_chips(EidosUiCtx *c, const PlSet *s, int leans, UiTitlePage *m, u32 rgb, float x);
/* The arrangement of before, with the scene behind all of it. */
void pl_title_before(EidosUiCtx *c, int leans, UiTitlePage *m);

#endif /* BW2_THEMES_PLASMA_TITLE_PARTS_H */
