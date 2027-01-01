/* engine/ui/pages/bag_art.h -- the DS Bag's own pictures, for a page that shows it. */
#ifndef EIDOS_UI_PAGES_BAG_ART_H
#define EIDOS_UI_PAGES_BAG_ART_H

#include "../kit.h"

/* The ground of the DS's list, 256 x 168, the girl's or the boy's; NULL without the game's data. */
const UiImage *bag_art_ground(int girl);
/* Pocket `pocket` of the bag, open or closed; its corner lies at (*ox, *oy) from the place the game keeps for it. */
const UiImage *bag_art_pocket(int girl, int pocket, int open, int *ox, int *oy);

#endif /* EIDOS_UI_PAGES_BAG_ART_H */
