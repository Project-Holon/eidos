/*
 * games/bw2/themes/plasma/habitat_parts.h -- what the Habitat List
 * (habitat.c) and its page of one place (habitat_place.c) share.
 */
#ifndef BW2_THEMES_PLASMA_HABITAT_PARTS_H
#define BW2_THEMES_PLASMA_HABITAT_PARTS_H

#include "plasma.h"

#define HB_RED 0xE82C3Cu        /* the Pokedex's colour                    */

typedef struct HbPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiHabitatPage *m;
    PlLine line;
    float x, end;               /* the line's place; where a row's ground ends */
    float w, foot;              /* the page's right end and foot           */
} HbPage;

/* The region left of the line at x, from row y0 to y1; `at` the column the place comes to where the map allows it. */
void hb_map(const HbPage *p, float x, float y0, float y1, float at);
/* The sign of a way to meet Pokemon, its middle at (x, y). */
void hb_pennant(EidosUiCtx *c, int leans, float x, float y, int way, float w, float h);
void hb_ball(EidosUiCtx *c, float x, float y);
/* From the line's copy at x to the page's right end. */
UiSpot hb_spot(const HbPage *p, float x, float y0, float y1);

/* One place: Horos', Helix's. */
void hb_place_open(const HbPage *p);
void hb_place_lanes(const HbPage *p);

#endif
