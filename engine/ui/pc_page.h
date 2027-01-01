/* engine/ui/pc_page.h -- the PC boxes as a page a theme draws (pages/pc.h): what recipe_pc.c asks of pc_page.c. */
#ifndef EIDOS_PC_PAGE_H
#define EIDOS_PC_PAGE_H

#include "theme_pages.h"

/* The page of this frame: its spots are still those of the last drawing. */
UiPcPage *pc_page_begin(const EidosUiCtx *c, const EidosUiFrame *in);
/* A wallpaper (168 x 160) and its middle colour, read one a frame: NULL and
 * a grey until then. */
const UiImage *pc_page_wall(int n);
u32 pc_page_wall_hue(int n);
const UiImage *pc_page_pointer(void);           /* the PC's red arrow */
void pc_page_free(void);
/* Where an arrow (BW_KEY_UP ...) goes from `at`: along the box's places by
 * their number, else to the nearest thing that way; `at` when there is none. */
int pc_page_step(const UiPcPage *m, int at, u32 key);
int pc_page_filter_step(const UiPcPage *m, int at, u32 key);    /* the same on the filter's page */
int pc_page_has(const UiSpot *s, int x, int y); /* the spot is there and has the point */
void pc_page_clear(UiPcPage *m);                /* no spot is there */
void pc_page_draw(EidosUiCtx *c, UiPcPage *m);  /* the drawing, then the key hints' taps */

#endif
