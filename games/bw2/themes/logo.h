/* games/bw2/themes/logo.h -- the game's logo on a theme's page, at any size of the window. */
#ifndef BW2_THEMES_LOGO_H
#define BW2_THEMES_LOGO_H

#include "fine.h"
#include "theme_pages.h"

/* `logo` with its own top left corner at (x, y) and `dot` wide a dot of it, `fine` in its place where the game has it
 * (pages/title.h).  Both may be NULL.  The scaled picture is kept from frame to frame. */
void bw2_logo_draw(EidosUiCtx *c, const UiImage *logo, const UiImage *fine, float x, float y, float dot);

#endif /* BW2_THEMES_LOGO_H */
