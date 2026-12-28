/*
 * engine/ui/pages/bag_art.c -- the DS Bag's own pictures: its ground and the
 * five pockets (ITEMMENU_LoadBagGraphics, ITEMMENU_LoadTabGraphics).  The
 * boy and the girl have pictures of their own.
 */
#include <stdlib.h>

#include "bag_art.h"
#include "../assets.h"

#define GROUND_W 256
#define GROUND_H 168

static UiImage g_ground;
static int g_girl = -1;         /* whose picture g_ground is */
static u32 g_gen;

const UiImage *bag_art_ground(int girl)
{
    if (girl != g_girl || g_gen != eidos_ui_data_generation()) {
        free((void *)g_ground.rgba);
        g_girl = girl;
        g_gen = eidos_ui_data_generation();
        g_ground = girl ? ui_arc_screen(UI_ARC_BAG, 0, 2, 1, GROUND_W, GROUND_H)
                        : ui_arc_screen(UI_ARC_BAG, 3, 5, 4, GROUND_W, GROUND_H);
    }
    return g_ground.rgba != NULL ? &g_ground : NULL;
}

const UiImage *bag_art_pocket(int girl, int pocket, int open, int *ox, int *oy)
{
    static const UiSheet sheet[2] = { { "a/0/8/8", 15, 16, 14, 13 }, { "a/0/8/8", 11, 12, 10, 9 } };
    /* ITEMS, MEDICINE, TMs & HMs, BERRIES, KEY ITEMS */
    static const u8 closed[5] = { 4, 3, 1, 2, 0 }, opened[5] = { 9, 8, 6, 7, 5 };

    if (pocket < 0 || pocket >= 5) {
        return NULL;
    }
    return ui_cell_picture(&sheet[girl != 0], open ? opened[pocket] : closed[pocket], open ? 2 : 0, 4096, ox, oy);
}
