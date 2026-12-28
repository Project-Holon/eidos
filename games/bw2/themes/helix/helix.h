/*
 * games/bw2/themes/helix/helix.h -- the Helix style: every piece leans.
 * Its colours, letters and bars are plasma.h's.
 */
#ifndef BW2_THEMES_HELIX_H
#define BW2_THEMES_HELIX_H

#include "../plasma/plasma.h"

#define HE_LEAN 0.30f           /* dots to the left on every row down */

void he_field_menu(EidosUiCtx *c, UiFieldMenu *m);

#endif
