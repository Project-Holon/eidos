/* games/bw2/themes/logo.h -- the game's logo on a theme's page, at any size of the window. */
#ifndef BW2_THEMES_LOGO_H
#define BW2_THEMES_LOGO_H

#include "fine.h"
#include "theme_pages.h"

/* `logo` with its own top left corner at (x, y) and `dot` wide a dot of it, `fine` in its place where the game has it
 * (pages/title.h).  Both may be NULL.  The scaled picture is kept from frame to frame. */
void bw2_logo_draw(EidosUiCtx *c, const UiImage *logo, const UiImage *fine, float x, float y, float dot);
/* The title menu's logo with its place on the page, or on its way there from the title (UiTitlePage.come). */
void bw2_logo_way(EidosUiCtx *c, const UiTitlePage *m, float x, float y, float dot);
/* A part of the page's way, from `from` to `to` of UiTitlePage.come: 1 it is away, 0 it stands.  It comes fast and
 * settles softly, and goes the same way back. */
float bw2_title_away(const UiTitlePage *m, float from, float to);
/* How far Kyurem's head reaches to the left of the title scene's own middle, in dots of a window 360 high: White 2's
 * looks to the left.  0: Black 2's, whose head is at the right (ui/sets/title/title.c). */
int bw2_title_head_left(void);

#endif /* BW2_THEMES_LOGO_H */
