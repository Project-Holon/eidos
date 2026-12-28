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

/* The page's own ground: from an edge with one large point to the right end, `tip` where that point is. */
typedef struct HoRegion {
    float tip, turn;            /* the point                                   */
    float right, low;
} HoRegion;
HoRegion ho_region_at(const UiPageIn *in, float tip);
void ho_region(EidosUiCtx *c, const PlSet *s, const HoRegion *r, u32 tint);
/* Its edge on row y, and where words begin there. */
float ho_edge(const HoRegion *r, float y);
float ho_words(const HoRegion *r, float y);
/* A name, its value at the right end, a line under both. */
void ho_fact(EidosUiCtx *c, const PlSet *s, const HoRegion *r, float y, const char *name, const char *value);

void ho_field_menu(EidosUiCtx *c, UiFieldMenu *m);
extern const PlTalkShape ho_talk_shape;
void ho_field_talk(EidosUiCtx *c, UiFieldTalk *m);
void ho_field_list(EidosUiCtx *c, UiFieldList *m);
void ho_party(EidosUiCtx *c, UiPartyPage *m);
void ho_summary(EidosUiCtx *c, UiSummaryPage *m);
void ho_save(EidosUiCtx *c, UiSavePage *m);

#endif
