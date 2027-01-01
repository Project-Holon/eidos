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

void ac_corners(EidosUiCtx *c, float x, float y, float wide, float high)
{
    int i;

    for (i = 0; i < 4; i++) {
        const float d = i & 1 ? -1.0f : 1.0f, e = i & 2 ? -1.0f : 1.0f, end = x - d * wide, y0 = y - e * high;
        const float y1 = y0 + e * 2.0f, y2 = y0 + e * 14.0f;
        const float l = fminf(end, end + d * 20.0f), r = fmaxf(end, end + d * 20.0f);
        const float n = fminf(end, end + d * 2.4f), q = fmaxf(end, end + d * 2.4f);
        const float a = fminf(y0, y1), b = fmaxf(y0, y1), g = fminf(y0, y2), h = fmaxf(y0, y2);
        const FxPoint across[4] = {
            { l + (y - a) * AC_LEAN, a }, { r + (y - a) * AC_LEAN, a }, { r + (y - b) * AC_LEAN, b }, { l + (y - b) * AC_LEAN, b },
        };
        const FxPoint down[4] = {
            { n + (y - g) * AC_LEAN, g }, { q + (y - g) * AC_LEAN, g }, { q + (y - h) * AC_LEAN, h }, { n + (y - h) * AC_LEAN, h },
        };

        ac_shape(c, across, 4, AC_WHITE, AC_WHITE, 255, 0);
        ac_shape(c, down, 4, AC_WHITE, AC_WHITE, 255, 0);
    }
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

void ac_answers(EidosUiCtx *c, const UiPageIn *in, UiAnswers *a, float foot, u32 rgb)
{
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
        const int chosen = i == a->cur, away = (int)(a->away >> i & 1u), thirds = step < 20.0f ? 3 : 4;
        const float my = s.y + (float)(more ? 30 : 20) + (float)i * step, h = step - (chosen ? -1.0f : 1.0f), y = my - h / 2.0f;
        const float run = chosen ? AC_RUN(a->cur_age) : 0.0f;
        const float x = ac_edge(&s, my) + left, ty = my - (thirds == 4 ? 10.0f : 7.0f);
        const AcRow row = { ac_edge(&s, y), y, h, 12.0f, ANSWER_CAP, (float)(in->w + 50), run, chosen && a->press_age < 4u ? 1.0f : 0.0f, rgb };
        const float end = ac_row(c, &row);

        if (a->icon[i] != NULL) {
            fx_image(c, x - 26.0f, my - 12.0f, a->icon[i], 3, 255, 0, 0);
        }
        if (run < 1.0f) {
            fx_clip_left(c, end, my, 0.0f, 0.0f);
            if (away) {
                fx_text(c, x, ty, a->label[i], ac_mix(ac_paper.ink, ac_paper.cell[0], 0.55f), (s32)ac_paper.ink_shadow, UI_FONT_LARGE, thirds);
            } else {
                ac_ink(c, &ac_paper, x, ty, a->label[i], UI_FONT_LARGE, thirds);
            }
            fx_clip_open(c);
        }
        if (run > 0.0f) {
            fx_clip_right(c, end, my, 0.0f, 0.0f);
            ac_text(c, x, ty, a->label[i], away ? 0x909090u : AC_WHITE, 0, UI_FONT_LARGE, thirds);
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

void ac_stand(EidosUiCtx *c, const UiImage *im, float x, float foot, int thirds, int dark)
{
    const float dot = fx_dot(c, thirds);
    int x0 = 999, x1 = -1, y1 = -1, i, j;
    float w, a, b;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (im->rgba[(j * im->w + i) * 4 + 3] != 0) {
                x0 = i < x0 ? i : x0;
                x1 = i > x1 ? i : x1;
                y1 = j;
            }
        }
    }
    if (x1 < 0) {
        return;
    }
    w = (float)(x1 + 1 - x0) * dot;
    if (!dark) {
        const float s = w * 0.4f, r = 3.0f * AC_LEAN;
        const FxPoint p[4] = { { x + 3.0f - s + r, foot - 6.0f }, { x + 3.0f + s + r, foot - 6.0f }, { x + 3.0f + s - r, foot }, { x + 3.0f - s - r, foot } };

        ac_shape(c, p, 4, 0, 0, 71, 0);
    }
    a = x - (float)(x0 + x1 + 1) * dot / 2.0f;
    b = foot - (float)(y1 + 1) * dot;
    fx_image(c, floorf(a * 3.0f + 0.5f) / 3.0f, floorf(b * 3.0f + 0.5f) / 3.0f, im, thirds, 255, 0x101010u, dark ? 256 : 0);
}

/* ---- leaning fields side by side ---- */

void ac_band(EidosUiCtx *c, float x, float w, float foot, u32 top, u32 low, int alpha, int mesh)
{
    const float d = (foot - AC_FIELD_TOP) * AC_LEAN;
    const FxPoint p[4] = { { x + d, AC_FIELD_TOP }, { x + w + d, AC_FIELD_TOP }, { x + w, foot }, { x, foot } };

    ac_shape(c, p, 4, top, low, alpha, mesh);
}

void ac_lit(EidosUiCtx *c, float x, float w, float foot)
{
    ac_band(c, x + w * 0.14f, 14.0f, foot, AC_WHITE, AC_WHITE, 26, 0);
    ac_band(c, x + w * 0.22f, 44.0f, foot, AC_WHITE, AC_WHITE, 36, 0);
    ac_band(c, x + w * 0.70f, 20.0f, foot, AC_WHITE, AC_WHITE, 26, 0);
}

void ac_cut(EidosUiCtx *c, float x, float foot)
{
    ac_band(c, x - 3.5f, 7.0f, foot, AC_BLACK, AC_BLACK, 255, 0);
    ac_band(c, x - 2.0f, 4.0f, foot, AC_WHITE, AC_WHITE, 255, 0);
}

void ac_field_spot(UiSpot *s, float x, float w, float foot)
{
    memset(s, 0, sizeof *s);
    s->r.x = (int)(x + (foot - AC_FIELD_TOP) * AC_LEAN);
    s->r.y = (int)AC_FIELD_TOP;
    s->r.w = (int)w;
    s->r.h = (int)(foot - AC_FIELD_TOP);
    s->lean_l = s->lean_r = AC_LEAN;
}
