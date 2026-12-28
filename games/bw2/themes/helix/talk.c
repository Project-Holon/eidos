/*
 * games/bw2/themes/helix/talk.c -- the bar of the words and the rows of the
 * answers: all lean, and the rows stand on one leaning line.
 */
#include "helix.h"

static void draw_bar(EidosUiCtx *c, const PlSet *s, float w, float y, float h, u32 rgb)
{
    const float k = h * HE_LEAN / 2.0f, foot = y + h;
    const FxPoint body[4] = {
        { -6.75f, y + 1.05f }, { w + k - 3.0f, y + 1.05f }, { w - k - 2.7f, foot - 1.05f }, { -6.75f, foot - 1.05f },
    };

    pl_lean(c, -6.75f, w + k + 2.25f, y + 2.25f, -6.75f, w - k + 2.25f, foot + 2.25f, 0x000000u, 77);
    pl_lean(c, -6.75f, w + k + 1.35f, y - 1.05f, -6.75f, w - k + 1.05f, foot + 1.05f, PL_INK, 255);
    pl_lean(c, -6.75f, w + k, y, -6.75f, w - k, foot, rgb, 255);
    pl_shade(c, body, 4, s->row_top, s->row_low);
    pl_dots(c, body, 4, s->row_dot, 255, 3.0f, 0.75f);
}

#define WORDS 18.0f             /* from the row's left side, half way down, to its words */

static float place_row(float x, float foot, float y, float h, float right, UiSpot *spot)
{
    const float mid = x + (foot - y - h / 2.0f) * HE_LEAN - 22.5f;

    *spot = he_spot(mid + h * HE_LEAN / 2.0f, right + h * HE_LEAN, y, h);
    return mid + WORDS;
}

static void draw_row(EidosUiCtx *c, const PlSet *s, float words, float y, float h, float right, int chosen, int pressed, u32 rgb)
{
    const float k = h * HE_LEAN / 2.0f, mid = words - WORDS;

    he_row(c, s, mid + k, y, right + 30.0f - mid, h, chosen ? HE_CHOSEN : HE_REST, rgb);
    if (pressed) {
        pl_lean(c, mid + k + 7.05f, right + 12.0f, y + 0.975f, mid - k + 7.05f, right + 12.0f, y + h - 0.975f, rgb, 90);
    }
}

const PlTalkShape he_talk_shape = { "helix said", draw_bar, place_row, draw_row, 18.0f };

void he_field_talk(EidosUiCtx *c, UiFieldTalk *m)
{
    pl_field_talk(c, &he_talk_shape, m);
}

void he_field_list(EidosUiCtx *c, UiFieldList *m)
{
    pl_field_list(c, &he_talk_shape, m);
}
