/*
 * games/bw2/themes/horos/horos.h -- the Horos style: rows that end in a
 * point.  Its colours, letters and bars are plasma.h's.
 */
#ifndef BW2_THEMES_HOROS_H
#define BW2_THEMES_HOROS_H

#include "../plasma/plasma.h"

enum { HO_LEFT = 1, HO_RIGHT = 2 };     /* the ends of a row that have a point */
enum { HO_REST, HO_CHOSEN, HO_EMPTY };

/* A row w x h with its corner at (x, y); rgb: the bar along its pointed end.  `body` gets the shape things may stand on. */
void ho_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int ends, int state, u32 rgb, FxPoint body[6]);
/* Its place for the pointer. */
UiSpot ho_row_spot(float x, float y, float w, float h, int ends);

void ho_field_menu(EidosUiCtx *c, UiFieldMenu *m);

#endif
