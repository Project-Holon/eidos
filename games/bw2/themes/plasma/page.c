/*
 * games/bw2/themes/plasma/page.c -- the sign with a page's name in its corner.
 */
#include <math.h>
#include <string.h>

#include "plasma.h"

/* The sign's outline: from the canvas's corner to a blunt point; `w` to the point's shoulder, `tall` its lower edge. */
static void sign(EidosUiCtx *c, float w, float point, float cut, float tall, u32 top, u32 low, int a)
{
    const FxPoint p[6] = { { -6.75f, -6.75f }, { w, -6.75f }, { w, 0.0f }, { w + point, 9.135f }, { w - cut, tall }, { -6.75f, tall } };

    if (top == low) {
        pl_fill(c, p, 6, top, a);
    } else {
        pl_shade(c, p, 6, top, low);
        pl_dots(c, p, 6, top == 0xF8F8F2u ? 0xDADAD0u : 0x43474Fu, 255, 3.0f, 0.75f);
    }
}

#define ICON_W 28.5f

float pl_page_head(EidosUiCtx *c, const UiPageIn *in, int entry, const char *title)
{
    return pl_page_head_in(c, in, entry, pl_entry_rgb(entry), title);
}

float pl_page_head_in(EidosUiCtx *c, const UiPageIn *in, int entry, u32 rgb, const char *title)
{
    const int light = pl_set(in->look)->light;
    /* the icon has two thirds of a dot for each of its own, and a whole one in a small window: the words make room */
    const float more = fmaxf((float)fx_px(c, 2) / (float)fx_sub(c) - 2.0f / 3.0f, 0.0f) * ICON_W;
    const float w = fx_text_w(c, title, UI_FONT_LARGE, 4) + 40.5f + more, left = (float)in->safe_l, h = 21.75f;
    const u32 dark = PL_INK;
    EidosUiRect saved;
    FxPart part;

    ui_push(c, in->safe_l, 0, &saved);
    if (pl_part(c, &part, "page sign", 0, pl_row_key(title, left, w, 0.0f, 0.0f, entry, 0, rgb), 0.0f, 0.0f, w + 15.0f, h + 3.0f)) {
        sign(c, w + 8.25f, 6.0f, 6.0f, h + 2.25f, 0u, 0u, 77);
        sign(c, w + 6.0f, 6.0f, 6.0f, h + 0.75f, dark, dark, 255);
        sign(c, w + 4.8f, 5.7f, 6.0f, h - 0.15f, rgb, rgb, 255);
        sign(c, w, 5.25f, 6.3f, h - 0.15f, dark, dark, 255);
        sign(c, w - 1.2f, 5.1f, 6.15f, h - 1.05f, light ? 0xF8F8F2u : 0x34373Eu, light ? 0xE4E4DCu : 0x24262Bu, 255);
        pl_entry_icon(c, entry, NULL, 10.5f, 10.5f, 2, NULL, 0);
        pl_text(c, 31.5f + more, 10.5f, title, pl_set(in->look)->ink, light ? -1 : (s32)PL_SHADOW, 4);
        fx_part_end(c, &part);
    }
    ui_pop(c, in->safe_l, 0, &saved);
    return left + w + 7.0f;
}
