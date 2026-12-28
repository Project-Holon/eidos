/*
 * games/bw2/themes/horos/talk.c -- the bar of the words and the rows of the
 * answers: both end in a point.
 */
#include "horos.h"

static void draw_bar(EidosUiCtx *c, const PlSet *s, float w, float y, float h, u32 rgb)
{
    FxPoint body[6];

    ho_row(c, s, -15.0f, y, w + 15.0f, h, HO_RIGHT, HO_REST, rgb, body);
}

#define WORDS 24.0f             /* from the row's point to its words */

static float place_row(float x, float foot, float y, float h, float right, UiSpot *spot)
{
    (void)foot;
    *spot = ho_row_spot(x, y, right - x, h, HO_LEFT);
    return x + WORDS;
}

static void draw_row(EidosUiCtx *c, const PlSet *s, float words, float y, float h, float right, int chosen, int pressed, u32 rgb)
{
    const float x = words - WORDS;
    FxPoint body[6];

    ho_row(c, s, x, y, right + 18.0f - x, h, HO_LEFT, chosen ? HO_CHOSEN : HO_REST, rgb, body);
    if (pressed) {
        pl_fill(c, body, 6, rgb, 90);
    }
}

const PlTalkShape ho_talk_shape = { "horos said", draw_bar, place_row, draw_row, 22.5f };

void ho_field_talk(EidosUiCtx *c, UiFieldTalk *m)
{
    pl_field_talk(c, &ho_talk_shape, m);
}

void ho_field_list(EidosUiCtx *c, UiFieldList *m)
{
    pl_field_list(c, &ho_talk_shape, m);
}
