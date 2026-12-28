/*
 * games/bw2/themes/helix/cgear.c -- the C-Gear's menu in a lane at the
 * right, its rows leaning with it.
 */
#include "helix.h"

#define MID 34.5f               /* the lane's edge, right of the window's middle: the player stands left of it */

static float edge(const UiPageIn *in, float y)
{
    const HeLane l = he_lane_at(in, (float)in->w / 2.0f + MID);

    return he_edge(&l, y);
}

static void ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, u32 tint)
{
    const HeLane l = he_lane_at(in, (float)in->w / 2.0f + MID);

    (void)tint;
    he_lane(c, s, &l);
}

/* x: its left side at half its height. */
static void plate(EidosUiCtx *c, const PlSet *s, float x, float y, float w, float h, int alone, int state, u32 rgb, UiSpot *spot)
{
    const float top = x + h * HE_LEAN / 2.0f;

    (void)alone;
    *spot = he_spot(top, top + w, y, h);
    if (c != NULL) {
        he_row(c, s, top, y, w, h, state == PL_CHOSEN ? HE_CHOSEN : state == PL_NONE ? HE_EMPTY : HE_REST, rgb);
    }
}

const PlGearShape he_gear_shape = {
    .edge = edge, .ground = ground, .plate = plate, .plate_x = 18.0f, .grow = 6.0f, .mark_x = 41.0f, .word_x = 58.5f, .head_x = 52.5f, .foot_x = 18.0f,
    .button_x = 3.0f, .say_x = 18.0f,
};
