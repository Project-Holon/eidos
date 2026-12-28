/*
 * games/bw2/themes/achroma/save.c -- the save page: the X menu's band again,
 * taller.  The world stays above it.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define SHEET_H 166             /* from the sheets' top to the canvas's foot */
#define CUT 270.0f              /* where the paper begins on the foot row, at 640 dots */
#define BLOCKS 10

/* How far the sheets are still below their place. */
static int sheets_down(const UiPageIn *in)
{
    if (in->closing != UI_NEVER) {
        const float t = ((float)in->closing + 1.0f) / 7.0f;

        return t < 1.0f ? (int)(t * t * 178.0f) : in->h;
    }
    if (in->age < 7u) {
        const float t = 1.0f - ((float)in->age + 1.0f) / 8.0f;

        return (int)(t * t * t * 19.0f);
    }
    return 0;
}

/* The question or what came of it: one line where it has room, however the game breaks it, else two smaller ones. */
static void draw_message(EidosUiCtx *c, const char *s, float y, float room, int light)
{
    char one[256], *p;

    snprintf(one, sizeof one, "%s", s);
    for (p = one; *p != '\0'; p++) {
        *p = *p == '\n' ? ' ' : *p;
    }
    if (fx_text_w(c, one, UI_FONT_LARGE, 4) <= room) {
        ac_text(c, 14.0f, y + 9.0f, one, AC_WHITE, light, UI_FONT_LARGE, 4);
    } else {
        ac_text_wrapped(c, 14.0f, y + 6.0f, room, 12, 2, s, AC_WHITE, light, 3);
    }
}

static void draw_party(EidosUiCtx *c, const UiSavePage *m, float y, float end, int light)
{
    const float h = 38.0f;
    const FxPoint p[4] = { { -4.0f, y }, { end, y }, { end - h * AC_LEAN, y + h }, { -4.0f, y + h } };
    int i;

    ac_shape(c, p, 4, light ? 0x383838u : 0xF8F8F8u, light ? 0x202020u : 0xE0E0D8u, 255, 0);
    for (i = 0; i < m->n_mon; i++) {
        if (m->mon[i].icon != NULL) {
            fx_image(c, 16.0f + (float)(i * 50), y + 3.0f, m->mon[i].icon, 3, 255, 0, 0);
        }
    }
}

static void draw_blocks(EidosUiCtx *c, float x, float my, int done)
{
    int i;

    for (i = 0; i < BLOCKS; i++, x += 16.0f) {
        const int on = i * 1000 < done * BLOCKS;
        const FxPoint p[4] = {
            { x + 6.0f * AC_LEAN, my - 6.0f },
            { x + 9.0f + 6.0f * AC_LEAN, my - 6.0f },
            { x + 9.0f - 6.0f * AC_LEAN, my + 6.0f },
            { x - 6.0f * AC_LEAN, my + 6.0f },
        };

        ac_shape(c, p, 4, on ? AC_VIOLET : 0x808088u, on ? ac_mix(AC_VIOLET, 0u, 0.3f) : 0x686870u, 255, 0);
    }
}

/* YES and NO as two large cards. */
static void draw_answers(EidosUiCtx *c, UiSavePage *m, const AcSheet *s, const AcPaper *paper)
{
    UiAnswers *a = &m->ask;
    const float step = a->n > 2 ? 118.0f / (float)a->n : 59.0f, h = step - 5.0f;
    const int light = s->light;
    int i;

    for (i = 0; i < a->n; i++) {
        const float y = s->y + 30.0f + (float)i * step, my = y + h / 2.0f;
        const int thirds = h < 36.0f ? 4 : 6;
        AcCard k = { 0 };

        k.x0 = ac_edge(s, my) + 12.0f;
        k.x1 = (float)(m->in.w - 6);
        k.y = y;
        k.h = h;
        k.tab = 92.0f;
        k.cap = 8.0f;
        k.cap_rgb = i == 0 ? AC_VIOLET : 0x28A0F8u;
        k.paint = i == a->cur ? AC_CHOSEN : AC_REST;
        k.upright1 = 1;
        k.light = light;
        k.flash = i == a->cur && a->press_age < 4u ? 255 : 0;
        ac_card(c, &k, paper);
        ac_text(c, floorf(k.x0 + 60.0f), floorf(my - (thirds == 6 ? 11.0f : 7.0f)), a->label[i], AC_WHITE, light && i != a->cur, UI_FONT_LARGE,
                thirds);
        a->spot[i].r.x = (int)(k.x0 + h / 2.0f * AC_LEAN);
        a->spot[i].r.y = (int)y;
        a->spot[i].r.w = (int)(k.x1 - k.x0 - h / 2.0f * AC_LEAN);
        a->spot[i].r.h = (int)h;
        a->spot[i].lean_l = AC_LEAN;
        a->spot[i].lean_r = 0.0f;
        a->spot[i].turn = 0;
    }
    memset(&a->up, 0, sizeof a->up);
    memset(&a->down, 0, sizeof a->down);
    a->panel = m->panel;
}

void ac_save(EidosUiCtx *c, UiSavePage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, down = sheets_down(&m->in);
    const AcPaper *paper = &ac_paper_save[m->in.look];
    const float dx = (float)(m->in.w - 640), top = (float)(m->in.h - SHEET_H), left = (float)m->in.safe_l;
    AcSheet s = { 0 };
    float end;
    int i;

    m->panel.r.x = 0;
    m->panel.r.y = (int)top;
    m->panel.r.w = m->in.w;
    m->panel.r.h = SHEET_H;
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);      /* the X menu's dark stays */
    }
    ui_push(c, 0, down, NULL);
    s.x = -90.0f;
    s.y = top;
    s.foot = m->in.h;
    s.light = light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, paper);
    s.x = CUT + dx;
    ui_push(c, (int)left, 0, NULL);
    end = s.x + (129.0f * AC_LEAN) - left;
    draw_message(c, m->message, top, end - 10.0f, light);
    end = s.x + 135.0f * AC_LEAN - 10.0f - left;
    ac_text(c, 14.0f, top + 31.0f, m->place, 0xF8D840u, light, UI_FONT_LARGE, 4);
    ac_text(c, end - 18.0f - (float)ui_text_w(m->date, UI_FONT_LARGE), top + 34.0f, m->date, AC_WHITE, light, UI_FONT_LARGE, 3);
    ui_pop(c, (int)left, 0, NULL);
    draw_party(c, m, top + 55.0f, s.x + 111.0f * AC_LEAN - 12.0f, light);
    for (i = 0; i < m->n_fact; i++) {
        const float x = left + 14.0f + (float)(i * 96);

        ac_text(c, x, top + 95.0f, m->fact[i].name, 0xB0B0B0u, light, UI_FONT_LARGE, 3);
        ac_text(c, x, top + 108.0f, m->fact[i].value, AC_WHITE, light, UI_FONT_LARGE, 6);
    }
    s.tab = 92.0f;
    s.paper = 1;
    s.edge = AC_VIOLET;
    ac_sheet(c, &s, paper);
    ac_ink(c, paper, ac_edge(&s, top + 18.0f) + 18.0f, top + 10.0f, m->last_saved, UI_FONT_LARGE, 3);
    if (m->ask.n > 0) {
        draw_answers(c, m, &s, paper);
    } else if (m->step != UI_SAVE_FAILED) {
        draw_blocks(c, 446.0f + dx, top + 88.0f, m->step == UI_SAVE_DONE ? 1000 : m->done);
    }
    ui_pop(c, 0, down, NULL);
    ac_page_top(c, &m->in, &m->top, AC_VIOLET, AC_VIOLET);
    ac_hints(c, &m->in, &m->hints, AC_VIOLET, light);
}
