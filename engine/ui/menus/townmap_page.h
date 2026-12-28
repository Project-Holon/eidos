/* engine/ui/menus/townmap_page.h -- the Town Map drawn whole by the theme (townmap_page.c). */
#ifndef EIDOS_UI_TOWNMAP_PAGE_H
#define EIDOS_UI_TOWNMAP_PAGE_H

#include "../ui.h"

/* The words of a place, which a game may take from elsewhere: its name, and the i-th thing that is there
 * (0 when there is none).  `text` is that thing's line in the map's own texts. */
void townmap_place_name(u32 zone, char *out, int max);
int  townmap_place_fact(u32 zone, int i, u32 text, char *out, int max);

const char *townmap_region(void);       /* the region's name for the title bar, "" for none */

void townmap_page(EidosUiCtx *c, const EidosUiFrame *in, const u8 *work);

#endif
