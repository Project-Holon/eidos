/*
 * games/bw2/themes/helix/helix.h -- the Helix style: every piece leans.
 * Its colours, letters and bars are plasma.h's.
 */
#ifndef BW2_THEMES_HELIX_H
#define BW2_THEMES_HELIX_H

#include "../plasma/plasma.h"

#define HE_LEAN 0.30f           /* dots to the left on every row down */

enum { HE_REST, HE_CHOSEN, HE_EMPTY };

/* The page's own ground: a lane from a leaning edge to the right end, `mid` its edge half way between the top and the foot. */
typedef struct HeLane {
    float mid, half;
    float right, low;
} HeLane;
HeLane he_lane_at(const UiPageIn *in, float mid);
void he_lane(EidosUiCtx *c, const PlSet *s, const HeLane *l);
/* Its edge on row y, and where words begin there. */
float he_edge(const HeLane *l, float y);
float he_words(const HeLane *l, float y);
/* A row w x h whose upper left corner is (x, y); rgb: the bar along its left side. */
void he_row(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int state, u32 rgb);
/* A name, its value at the right end, a line under both. */
void he_fact(EidosUiCtx *c, const PlSet *s, const HeLane *l, float y, const char *name, const char *value);
/* A leaning thing's place for the pointer: x0 to x1 on its first row. */
UiSpot he_spot(float x0, float x1, float y, float h);

void he_field_menu(EidosUiCtx *c, UiFieldMenu *m);
extern const PlTalkShape he_talk_shape;
void he_field_talk(EidosUiCtx *c, UiFieldTalk *m);
void he_field_list(EidosUiCtx *c, UiFieldList *m);
void he_party(EidosUiCtx *c, UiPartyPage *m);
void he_summary(EidosUiCtx *c, UiSummaryPage *m);
void he_save(EidosUiCtx *c, UiSavePage *m);

#endif
