/*
 * games/bw2/themes/achroma/sheets.c -- what the pages share: a line of a
 * sheet, what is said, and the answers.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

float ac_line_card(EidosUiCtx *c, const AcSheet *s, const AcPaper *paper, const UiPageIn *in, float my, float h, float tab, int chosen,
                   u32 rgb, UiSpot *spot)
{
    AcCard k = { 0 };

    k.x0 = ac_edge(s, my) + 11.0f;
    k.x1 = (float)(in->w - 6);
    k.y = my - h / 2.0f;
    k.h = h;
    k.tab = tab;
    k.cap = 7.0f;
    k.cap_rgb = rgb;
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.upright1 = 1;
    k.light = in->look == AC_LOOK_WHITE2;
    ac_card(c, &k, paper);
    if (spot != NULL) {
        spot->r.x = (int)(k.x0 + h / 2.0f * AC_LEAN);
        spot->r.y = (int)k.y;
        spot->r.w = (int)(k.x1 - k.x0 - h / 2.0f * AC_LEAN);
        spot->r.h = (int)h;
        spot->lean_l = AC_LEAN;
        spot->lean_r = 0.0f;
        spot->turn = 0;
    }
    return k.x0;
}

void ac_arrow(EidosUiCtx *c, float x, float y, float r, int how, u32 rgb)
{
    const float a = how == 0 || how == 2 ? -r : r, b = -a * 0.6f, w = r * 1.3f;
    const FxPoint tall[2][3] = {
        { { x, y + a }, { x + w, y + b }, { x - w, y + b } },
        { { x - w, y + b }, { x + w, y + b }, { x, y + a } },
    };
    const FxPoint flat[2][3] = {
        { { x + a, y }, { x + b, y - w }, { x + b, y + w } },
        { { x + a, y }, { x + b, y + w }, { x + b, y - w } },
    };

    ac_shape(c, how < 2 ? tall[how] : flat[how - 2], 3, rgb, rgb, 255, 0);
}

/* ---- what is said ---- */

float ac_say_top(const UiPageIn *in, int lines)
{
    return (float)(in->h - AC_FOOT_H(in->large_bars) - 14 - AC_SAY_LINE * (lines > 2 ? lines : 2));
}

void ac_say_strip(EidosUiCtx *c, const UiPageIn *in, float top)
{
    const int rise = AC_FOOT_H(in->large_bars);
    AcSheet s = { 0 };

    /* (drawn as if it stood on the canvas's foot: its ground is the same in every size of the bar) */
    s.x = -90.0f;
    s.y = top + (float)rise;
    s.foot = in->h;
    s.light = in->look == AC_LOOK_WHITE2;
    s.edge = AC_WHITE;
    ui_push(c, 0, -rise, NULL);
    ac_sheet(c, &s, &ac_paper);
    ui_pop(c, 0, -rise, NULL);
}

/* ---- answers ---- */

#define ANSWER_STEP 22
#define ANSWER_CAP 6.0f

static void lean_box(EidosUiCtx *c, float x0, float x1, float y, float h, float from, float to, u32 top, u32 low, int alpha, int carbon)
{
    const FxPoint p[4] = {
        { x0 - from * AC_LEAN, y + from }, { x1 - from * AC_LEAN, y + from }, { x1 - (h - to) * AC_LEAN, y + h - to }, { x0 - (h - to) * AC_LEAN, y + h - to },
    };

    ac_shape(c, p, 4, top, low, alpha, carbon);
}

/* A row's black: a tooth in the sheet's edge at rest, all through the paper when it is chosen (`run` of 1).
 * Returns the column it ends at on the row's middle. */
static float answer_black(EidosUiCtx *c, float x0, float far, float y, float h, float run, u32 rgb, float flash)
{
    const float x = x0 - 7.0f * run, e = x0 + 12.0f + (far - x0 - 12.0f) * run;
    const u32 rim = ac_mix(0x808080u, AC_WHITE, run);

    if (run > 0.0f) {
        const FxPoint p[4] = {
            { x + 3.0f - 3.0f * AC_LEAN, y + 3.0f },
            { e + 3.0f - 3.0f * AC_LEAN, y + 3.0f },
            { e + 3.0f - (h + 3.0f) * AC_LEAN, y + h + 3.0f },
            { x + 3.0f - (h + 3.0f) * AC_LEAN, y + h + 3.0f },
        };

        ac_shape(c, p, 4, 0x101018u, 0x101018u, 89, 0);
    }
    lean_box(c, x, e, y, h, 0.0f, 0.0f, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x + 1.5f, e - 1.5f, y, h, 1.0f, 1.0f, rim, rim, 255, 0);
    lean_box(c, x + 1.5f, e - 3.0f, y, h, 2.0f, 2.0f, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x + 1.5f, e - 4.5f, y, h, 3.0f, 3.0f, ac_mix(0x303030u, rgb, flash), ac_mix(0x202020u, ac_mix(rgb, 0u, 0.3f), flash), 255,
             flash < 0.5f);
    lean_box(c, x + 1.5f, x0 + ANSWER_CAP, y, h, 1.0f, 1.0f, AC_CAP_TOP(rgb), AC_CAP_LOW(rgb), 255, 0);
    return e - h / 2.0f * AC_LEAN;
}

void ac_answers(EidosUiCtx *c, const UiPageIn *in, UiAnswers *a, float foot)
{
    const u32 rgb = AC_ACCENT(in->look);
    const int more = a->total > a->n, icons = a->n > 0 && a->icon[0] != NULL;
    const float left = icons ? 45.0f : 21.0f;
    const float over = (float)(more ? 23 : 13);
    const int rise = AC_FOOT_H(in->large_bars);
    float step = (float)ANSWER_STEP, wide = 92.0f;
    AcSheet s = { 0 };
    int i;

    if (a->n <= 0) {
        return;
    }
    if ((float)a->n * step > foot - 40.0f - over) {
        step = floorf((foot - 40.0f - over) / (float)a->n);
    }
    /* the edge leans, so an upper row's words end further to the right */
    for (i = 0; i < a->n; i++) {
        const float w = fx_text_w(c, more ? a->longest : a->label[i], UI_FONT_LARGE, 4);

        wide = fmaxf(wide, floorf(w + left + (over + (float)(a->n - i) * step - (more ? 30.0f : 20.0f)) * AC_LEAN + 22.0f));
    }
    ui_push(c, 0, -rise, NULL);
    foot += (float)rise;
    s.x = (float)in->w - wide - ((float)in->h - foot) * AC_LEAN;
    s.y = foot - over - (float)a->n * step;
    s.foot = in->h;
    s.paper = 1;
    s.light = in->look == AC_LOOK_WHITE2;
    s.edge = rgb;
    ac_sheet(c, &s, &ac_paper);
    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur, thirds = step < 20.0f ? 3 : 4;
        const float my = s.y + (float)(more ? 30 : 20) + (float)i * step, h = step - (chosen ? -1.0f : 1.0f), y = my - h / 2.0f;
        const float run = !chosen ? 0.0f : a->cur_age < 1u ? 0.55f : a->cur_age < 2u ? 0.85f : 1.0f;
        const float x = ac_edge(&s, my) + left, ty = my - (thirds == 4 ? 10.0f : 7.0f);
        const float end = answer_black(c, ac_edge(&s, y), (float)in->w + 50.0f, y, h, run, rgb, chosen && a->press_age < 4u ? 1.0f : 0.0f);

        if (a->icon[i] != NULL) {
            fx_image(c, x - 26.0f, my - 12.0f, a->icon[i], 3, 255, 0, 0);
        }
        if (run < 1.0f) {
            fx_clip_left(c, end, my, 0.0f, 0.0f);
            ac_ink(c, &ac_paper, x, ty, a->label[i], UI_FONT_LARGE, thirds);
            fx_clip_open(c);
        }
        if (run > 0.0f) {
            fx_clip_right(c, end, my, 0.0f, 0.0f);
            ac_text(c, x, ty, a->label[i], AC_WHITE, 0, UI_FONT_LARGE, thirds);
            fx_clip_open(c);
        }
        a->spot[i].r.x = (int)ac_edge(&s, my - step / 2.0f);
        a->spot[i].r.y = (int)(my - step / 2.0f) - rise;
        a->spot[i].r.w = in->w - a->spot[i].r.x;
        a->spot[i].r.h = (int)step;
        a->spot[i].lean_l = AC_LEAN;
        a->spot[i].lean_r = 0.0f;
        a->spot[i].turn = 0;
    }
    memset(&a->up, 0, sizeof a->up);
    memset(&a->down, 0, sizeof a->down);
    if (more) {
        const int x = in->w - 22;

        ac_arrow(c, (float)x, s.y + 13.0f, 4.0f, 0, a->first > 0 ? 0x606060u : 0xC0C0B8u);
        ac_arrow(c, (float)x, foot - 6.0f, 4.0f, 1, a->first + a->n < a->total ? 0x606060u : 0xC0C0B8u);
        a->up.r.x = a->down.r.x = x - 20;
        a->up.r.w = a->down.r.w = 42;
        a->up.r.h = a->down.r.h = 14;
        a->up.r.y = (int)s.y + 5 - rise;
        a->down.r.y = (int)foot - 14 - rise;
    }
    a->panel.r.x = (int)ac_edge(&s, s.y);
    a->panel.r.y = (int)s.y - rise;
    a->panel.r.w = in->w - a->panel.r.x;
    a->panel.r.h = (int)(foot - s.y);
    a->panel.lean_l = AC_LEAN;
    a->panel.lean_r = 0.0f;
    a->panel.turn = 0;
    ui_pop(c, 0, -rise, NULL);
}
