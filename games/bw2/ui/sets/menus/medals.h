/*
 * games/bw2/ui/sets/menus/medals.h -- what the Medal Box and the Medal Rally share.
 */
#ifndef BW2_UI_MEDALS_H
#define BW2_UI_MEDALS_H

#include "kit.h"
#include "theme_pages.h"

/* Picture `no` of a/2/3/8 as 32 x 32, and the palette it has. */
const UiImage *medal_picture(int no, int *tone);

/* The Medal Box's page as it was drawn last, NULL while it is not up (the speech reads it). */
const UiMedalsPage *medals_page_now(void);

#endif
