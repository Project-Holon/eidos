/*
 * games/bw2/themes/achroma/aside.c -- see aside.h.
 */
#include <math.h>
#include <string.h>

#include "aside.h"

#define BAND      150.0f        /* the player's room over the paper, in an upright window */
#define GAP       11.0f         /* a card begins this far from the paper's edge */

const UiSpot ac_aside_nowhere;

/* The ground; share: the black side's part of the width on the strip's edge. */
AcAside ac_aside_begin(EidosUiCtx *c, const UiPageIn *in, float share, const char *name)
{
    AcAside p;
    FxPart f;

    memset(&p, 0, sizeof p);
    p.c = c;
    p.in = in;
    p.light = in->look == AC_LOOK_WHITE2;
    p.upright = in->h > in->w;
    p.top = ac_say_top(in, 2);
    p.right = (float)(in->w - in->safe_r) - 6.0f;
    p.s.foot = in->h;
    p.s.paper = 1;
    p.s.light = p.light;
    p.s.edge = RGB;
    if (p.upright) {
        p.s.y = (float)AC_BAR_H(in->large_bars) + BAND;
        p.s.x = -(float)in->h * AC_LEAN;
        p.first = p.s.y + 14.0f;
    } else {
        p.s.y = -20.0f;
        p.s.x = (float)in->w * share - ((float)in->h - p.top) * AC_LEAN;
        p.first = (float)AC_BAR_H(in->large_bars) + 18.0f;      /* (the clock hangs under the bar) */
    }
    if (fx_part_begin(c, &f, name, fx_key(fx_key(0, &p.s, sizeof p.s), &p.top, sizeof p.top), 0, 0, in->w, in->h)) {
        ac_cross_ground(c, in);
        if (!p.upright) {
            ac_black_side(c, p.s.x + 40.0f, in->h, p.light);
        }
        ac_sheet(c, &p.s, &ac_paper);
        ac_say_strip(c, in, p.top);
        fx_part_end(c, &f);
    }
    return p;
}

/* Where the paper begins on a row. */
float ac_aside_left_of(const AcAside *p, float row)
{
    return p->upright ? (float)p->in->safe_l - 5.0f : ac_edge(&p->s, row);
}

void ac_aside_end(const AcAside *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel)
{
    ac_page_all(p->in, panel);
    ac_page_top(p->c, p->in, top, RGB, RGB);
    ac_hints(p->c, p->in, hints, RGB, p->light);
}

void ac_aside_told(const AcAside *p, const char *words, int wrong)
{
    const AcPara q = { NULL, (float)p->in->safe_l + 16.0f, p->top + 9.0f, p->right - 10.0f, (float)AC_SAY_LINE, 2, 4, 0,
                       wrong ? (p->light ? 0xC02020u : 0xF87070u) : AC_WHITE, p->light };

    if (words[0] != '\0') {
        (void)ac_para(p->c, &q, words);
    }
}

/* The player with the name on a tag, the field's figure walking in front. */
void ac_aside_person(const AcAside *p, const UiImage *figure, const UiImage *walker, const char *name)
{
    const float foot = p->upright ? p->s.y - 12.0f : p->top - 34.0f, tag = foot + 6.0f;
    const float left = (float)p->in->safe_l, end = p->upright ? (float)p->in->w : ac_edge(&p->s, foot - 40.0f), mid = left + (end - left) / 2.0f;
    const int thirds = p->upright ? 5 : ui_clamp((int)((end - left) / 27.0f), 4, 8);
    const int size = ac_size_for(p->c, name, end - left - 30.0f, 4);

    ac_stand(p->c, figure, mid - (walker != NULL ? 10.0f : 0.0f), foot, thirds, 0);
    if (walker != NULL) {
        fx_image(p->c, floorf(mid + (float)thirds * 5.0f), foot - 32.0f * fx_dot(p->c, 5) + 4.0f, walker, 5, 255, 0, 0);
    }
    if (p->upright) {
        ac_text(p->c, left + 14.0f, p->s.y - 26.0f, name, AC_WHITE, p->light, UI_FONT_LARGE, size);
        return;
    }
    ac_tag(p->c, tag, 22.0f, left + 24.0f + fx_text_w(p->c, name, UI_FONT_LARGE, size), p->light);
    ac_text(p->c, left + 12.0f, tag + 11.0f - (size == 4 ? 9.0f : 7.0f), name, AC_WHITE, p->light, UI_FONT_LARGE, size);
}

/* ---- cards ---- */

UiSpot ac_aside_card(const AcAside *p, const AcAsideCard *q)
{
    AcCard k = { 0 };
    UiSpot s = { { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    const float half = q->h / 2.0f * AC_LEAN;

    k.x0 = q->x0;
    k.x1 = q->x1;
    k.y = q->y;
    k.h = q->h;
    k.cap = 7.0f;
    k.cap_rgb = q->off ? 0x808080u : q->rgb;
    k.paint = q->chosen ? AC_CHOSEN : AC_REST;
    k.upright1 = q->upright1;
    k.light = p->light;
    {
        const int x = (int)(fminf(k.x0, k.x1) - k.h) - 3, y = (int)k.y - 3;
        FxPart part;

        if (fx_part_begin(p->c, &part, "aside card", fx_key(0, &k, sizeof k), x, y, (int)(k.x1 + k.h) + 4 - x, (int)(k.y + k.h) + 6 - y)) {
            ac_card(p->c, &k, &ac_paper);
            fx_part_end(p->c, &part);
        }
    }
    s.r.x = (int)(q->x0 + half);
    s.r.y = (int)q->y;
    s.r.w = (int)(q->x1 - q->x0 - (q->upright1 ? half : 0.0f));
    s.r.h = (int)q->h;
    s.lean_l = AC_LEAN;
    s.lean_r = q->upright1 ? 0.0f : AC_LEAN;
    return s;
}

/* A line on a card, its middle on row `mid`, no wider than `room`. */
float ac_aside_on_card(const AcAside *p, const AcAsideCard *q, float x, float mid, const char *t, u32 rgb, float room, int thirds)
{
    thirds = ac_size_for(p->c, t, room, thirds);
    return ac_text(p->c, x, mid - (thirds == 4 ? 9.0f : 7.0f), t, q->off ? 0x909090u : rgb, p->light && !q->chosen, UI_FONT_LARGE, thirds);
}

/* A card over the paper from its edge to the right end. */
AcAsideCard ac_aside_row_card(const AcAside *p, float y, float h, float right, int chosen)
{
    const AcAsideCard q = { ac_aside_left_of(p, y + h / 2.0f) + GAP, right, y, h, RGB, chosen, 0, 1 };

    return q;
}

void ac_aside_middle_word(const AcAside *p, const AcAsideCard *q, const char *t)
{
    const float room = q->x1 - q->x0 - 26.0f;
    const int thirds = ac_size_for(p->c, t, room, 4);

    (void)ac_aside_on_card(p, q, q->x0 + 4.0f + (q->x1 - q->x0 - fx_text_w(p->c, t, UI_FONT_LARGE, thirds)) / 2.0f, q->y + q->h / 2.0f, t, AC_WHITE, room, thirds);
}

UiSpot ac_aside_rail(const AcAside *p, float y, float h, int first, int seen, int total)
{
    const float x = p->right - 3.0f;
    UiSpot s = { { 0, (int)y, p->in->w, (int)h }, 0.0f, 0.0f, 0 };

    if (total > seen) {
        ac_box(p->c, (int)x, (int)y, 4, (int)h, p->light ? 0xA0A098u : 0x808080u);
        ac_box(p->c, (int)x, (int)(y + h * (float)first / (float)total), 4, ui_max(8, (int)(h * (float)seen / (float)total)), RGB);
    }
    s.r.x = (int)ac_aside_left_of(p, y + h);
    s.r.w = p->in->w - s.r.x;
    return s;
}
