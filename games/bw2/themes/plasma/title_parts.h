/* games/bw2/themes/plasma/title_parts.h -- what the title menu and the page of its save files share (title.c, title_saves.c). */
#ifndef BW2_THEMES_PLASMA_TITLE_PARTS_H
#define BW2_THEMES_PLASMA_TITLE_PARTS_H

#include "../logo.h"
#include "plasma.h"

#define TL_LOGO 0.9f            /* a dot of the game's logo                */

/* The list's two sides.  1: beside it the title's scene has a place of its own, 0: the list goes on to the window's end. */
int tl_sides(const UiPageIn *in, int leans, float *x, float *xr);
/* The page's own ground, without the title's scene. */
void tl_ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, float foot);
/* The scene's middle goes so far to the right that the head stands in its own place (`open`, see tl_sides). */
void tl_scene(const UiPageIn *in, int open);
/* The save with its player and party on a colour of its own, up to the line at x. */
void tl_save(EidosUiCtx *c, const UiPageIn *in, const UiTitleCard *d, const UiImage *logo, const UiImage *fine, const PlLine *line, float x, float foot);
/* Which of the saves it is, between two arrows, and where they are pressed. */
void tl_which(EidosUiCtx *c, const UiTitleCard *d, float right, float y, u32 ink, s32 shadow, u32 arrow);
void tl_which_spots(UiTitleCard *d, float right, float y);

#endif /* BW2_THEMES_PLASMA_TITLE_PARTS_H */
