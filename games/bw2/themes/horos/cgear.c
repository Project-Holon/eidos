/*
 * games/bw2/themes/horos/cgear.c -- the C-Gear's menu on the ground with the
 * large point, its rows cut to one.
 */
#include "horos.h"

#define TIP 19.0f               /* the point, right of the window's middle: the player stands left of it */

static float edge(const UiPageIn *in, float y)
{
    const HoRegion r = ho_region_at(in, (float)in->w / 2.0f + TIP);

    return ho_edge(&r, y);
}

static void ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, u32 tint)
{
    const HoRegion r = ho_region_at(in, (float)in->w / 2.0f + TIP);

    ho_region(c, s, &r, tint);
}

static void plate(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int alone, int state, u32 rgb, UiSpot *spot)
{
    const int ends = alone ? HO_LEFT | HO_RIGHT : HO_LEFT;
    FxPoint body[6];

    *spot = ho_row_spot(x, y, w, h, ends);
    if (c != NULL) {
        ho_row(c, s, x, y, w, h, ends, state == PL_CHOSEN ? HO_CHOSEN : state == PL_NONE ? HO_EMPTY : HO_REST, rgb, body);
    }
}

const PlGearShape ho_gear_shape = {
    .edge = edge, .ground = ground, .plate = plate, .plate_x = 22.0f, .grow = 18.0f, .mark_x = 50.0f, .word_x = 67.5f, .head_x = 58.5f, .foot_x = 27.0f,
    .button_x = 0.0f, .say_x = 24.0f, .pointed = 1,
};
