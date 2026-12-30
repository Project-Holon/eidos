/*
 * games/bw2/themes/achroma/hall.c -- the PC's Hall of Fame record: a leaning
 * light for each Pokemon of the team; the one looked at has half the page.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "type_icons.h"
#include "ui_lang.h"

#define GOLD 0xF8B030u
#define SLICE 8                 /* rows; a field's cut line hides the steps */

typedef struct Lights {
    float x[UI_HALL_MONS + 1];  /* their left ends on row `foot` */
    float foot, slope;          /* ... and how far an edge goes from there up to the bar */
    int one;                    /* one of them is open */
} Lights;

/* A light's upper and lower half, by the Pokemon's type. */
static const u32 g_rgb[17][2] = {
    { 0xA8A078u, 0x605838u }, { 0xB06048u, 0x602C20u }, { 0x8890C0u, 0x484C78u }, { 0x9860A8u, 0x502C5Cu }, { 0xB89868u, 0x685030u },
    { 0xA09060u, 0x58502Cu }, { 0x90A040u, 0x4C5820u }, { 0x685898u, 0x342C54u }, { 0x8890A8u, 0x484E60u }, { 0xD07040u, 0x783018u },
    { 0x4878C8u, 0x203C78u }, { 0x60A850u, 0x2C5C2Cu }, { 0xD0A840u, 0x785C18u }, { 0xD070A8u, 0x783860u }, { 0x70B0C8u, 0x346478u },
    { 0x485898u, 0x202848u }, { 0x605078u, 0x302840u },
};

static void lay(const UiHallPage *m, Lights *l)
{
    const float wide = (float)m->in.w;
    const float open = l->one ? m->n > 1 ? wide * 0.5f : wide : wide / (float)m->n;
    const float rest = l->one && m->n > 1 ? (wide - open) / (float)(m->n - 1) : open;
    /* at the height where the Pokemon stand they share the page */
    const float off = l->one ? 20.0f : (l->foot - AC_FIELD_TOP) * AC_LEAN * 0.32f;
    float x = 0.0f;
    int i;

    for (i = 0; i < m->n; i++) {
        l->x[i] = i > 0 ? x - off : -l->slope - 20.0f;
        x += l->one && i == m->cur ? open : rest;
    }
    l->x[m->n] = wide + 20.0f;
}

/* The middle of what is in sight of a light, `part` of the way up. */
static float middle(const UiHallPage *m, const Lights *l, int i, float part)
{
    const float d = l->slope * part;

    return (fmaxf(0.0f, l->x[i] + d) + fminf((float)m->in.w, l->x[i + 1] + d)) / 2.0f;
}

/* Four or more: each in the middle of its light, its painted dots measured along the lean, and nothing of it beside the light. */
static void in_row(EidosUiCtx *c, const UiHallPage *m, const Lights *l, int i)
{
    const UiPageMon *q = &m->mon[i].mon;
    const float x = middle(m, l, i, 0.5f), y = (AC_FIELD_TOP + l->foot) / 2.0f + 14.0f;
    const float slot = (float)m->in.w / (float)m->n;
    const int thirds = slot > 170.0f ? 6 : slot > 100.0f ? 4 : 3;       /* one size for all of them */
    int dx, dy, w, h, ix, iy, y0 = 999, y1 = -1, row;
    const UiImage *im = ui_mon_front_form_stand((u16)q->species, (u8)q->form, q->gender, q->shiny, 0, &dx, &dy, &w, &h);
    float lo = 1e6f, hi = -1e6f, dot, left, top;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    for (iy = 0; iy < im->h; iy++) {
        for (ix = 0; ix < im->w; ix++) {
            if (im->rgba[(iy * im->w + ix) * 4 + 3] != 0) {
                lo = fminf(lo, (float)ix + (float)iy * AC_LEAN);
                hi = fmaxf(hi, (float)(ix + 1) + (float)(iy + 1) * AC_LEAN);
                y0 = iy < y0 ? iy : y0;
                y1 = iy;
            }
        }
    }
    if (y1 < 0) {
        return;
    }
    dot = fx_dot(c, thirds);
    top = y - (float)(y0 + y1 + 1) * dot / 2.0f;
    left = x + (y - top) * AC_LEAN - (lo + hi) / 2.0f * dot;
    top = floorf(top * 3.0f + 0.5f) / 3.0f;
    left = floorf(left * 3.0f + 0.5f) / 3.0f;
    for (row = (int)top - (int)top % SLICE; (float)row < top + (float)im->h * dot; row += SLICE) {
        const float d = (l->foot - (float)row - (float)SLICE / 2.0f) * AC_LEAN;
        const int a = (int)fmaxf(0.0f, l->x[i] + d), b = (int)fminf((float)m->in.w, l->x[i + 1] + d);
        EidosUiRect saved;

        if (b > a) {
            ui_push(c, 0, 0, &saved);
            ui_clip(c, a, row, b - a, SLICE);
            fx_image(c, left, top, im, thirds, 255, 0, 0);
            ui_pop(c, 0, 0, &saved);
        }
    }
}

static void light(EidosUiCtx *c, const UiHallPage *m, const Lights *l, int i)
{
    const UiHallMon *h = &m->mon[i];
    const int open = l->one && i == m->cur, type = h->type >= 0 && h->type < 17 ? h->type : 0;
    u32 top = g_rgb[type][0], low = g_rgb[type][1];

    if (h->type >= 17 && bw_type_ui_color((u32)h->type, &top)) {
        low = ac_mix(top, 0u, 0.35f);
    }
    if (m->in.look == AC_LOOK_WHITE2) {
        top = ac_mix(top, 0xFFFFFFu, 0.45f);
        low = ac_mix(low, 0xFFFFFFu, 0.35f);
    }
    if (l->one && !open) {
        top = ac_mix(top, 0x181818u, 0.55f);
        low = ac_mix(low, 0x101010u, 0.55f);
    }
    ac_band(c, l->x[i], l->x[i + 1] - l->x[i], l->foot, top, low, 255, 1);
    if (open || (!l->one && i == m->cur && m->n > 1)) {
        ac_lit(c, l->x[i], l->x[i + 1] - l->x[i], l->foot);
    }
    if (!l->one && m->n > 3) {
        in_row(c, m, l, i);
    } else if (!l->one) {
        const float x = middle(m, l, i, 0.5f), foot = l->foot - 26.0f;

        ac_mon_shadow_at(c, &h->mon, x, foot, 0, 6);
        (void)fx_mon(c, x, foot, (u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny, 0, 6, 0, 0, NULL);
    } else if (open) {
        const float x = middle(m, l, i, 0.32f), foot = l->foot - 8.0f;
        const int thirds = l->foot > 380.0f ? 12 : 9;

        ac_mon_shadow_at(c, &h->mon, x, foot, m->step_age, thirds);
        (void)fx_mon(c, x, foot, (u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny, m->step_age, thirds, 0, 0, NULL);
    } else {
        (void)fx_mon(c, middle(m, l, i, 0.32f), l->foot - 26.0f, (u16)h->mon.species, (u8)h->mon.form, h->mon.gender, h->mon.shiny, 0,
                     4, AC_BLACK, 256, NULL);
    }
}

/* Who it is and what it knew. */
static void one_words(EidosUiCtx *c, const UiHallPage *m, float x, float top)
{
    const int white = m->in.look == AC_LOOK_WHITE2;
    const UiHallMon *h = &m->mon[m->cur];
    const float right = (float)(m->in.w - m->in.safe_r) - 14.0f;
    float left = x + 114.0f, step = 110.0f;
    char t[64];
    int i;

    snprintf(t, sizeof t, "%s  %s%d", h->mon.name, ui_tr("Lv."), h->mon.level);
    left = fmaxf(left, x + 22.0f + fmaxf(fx_text_w(c, h->nick, UI_FONT_LARGE, 3), fmaxf(fx_text_w(c, h->trainer, UI_FONT_LARGE, 3), fx_text_w(c, t, UI_FONT_LARGE, 3))));
    ac_text(c, x, top + 8.0f, h->nick, AC_WHITE, white, UI_FONT_LARGE, 3);
    ac_text(c, x, top + 23.0f, h->trainer, AC_WHITE, white, UI_FONT_LARGE, 3);
    ac_text(c, x, top + 38.0f, t, 0x909090u, white, UI_FONT_LARGE, 3);
    for (i = 0; i < 4; i += 2) {
        step = fmaxf(step, fx_text_w(c, h->move[i], UI_FONT_LARGE, 4) + 16.0f);
    }
    for (i = 0; i < 4; i++) {
        const float at = left + (float)(i % 2) * step;

        ac_text(c, at, top + 11.0f + (float)(i / 2) * AC_SAY_LINE, h->move[i], AC_WHITE, white, UI_FONT_LARGE, ac_size_for(c, h->move[i], right - at, 4));
    }
}

/* Which record it is; the arrows go to another one. */
static void team_words(EidosUiCtx *c, UiHallPage *m, float x, float top)
{
    const int white = m->in.look == AC_LOOK_WHITE2;
    const float right = (float)(m->in.w - m->in.safe_r) - 18.0f, w = fx_text_w(c, m->number, UI_FONT_LARGE, 4);
    const u32 arrow = white ? AC_INK : AC_WHITE;
    float room = right - x;

    if (m->records > 1) {
        const float y = top + 27.0f;

        room -= w + 60.0f;
        ac_text(c, right - 14.0f - w, y - 10.0f, m->number, AC_WHITE, white, UI_FONT_LARGE, 4);
        ac_arrow(c, right - 28.0f - w, y, 5.0f, 2, arrow);
        ac_arrow(c, right, y, 5.0f, 3, arrow);
        m->prev.r = ui_rect((int)(right - 46.0f - w), (int)y - 14, (int)(w / 2.0f) + 36, 28);
        m->next.r = ui_rect((int)(right - 10.0f - w / 2.0f), (int)y - 14, (int)(w / 2.0f) + 26, 28);
    }
    ac_text(c, x, top + 11.0f, m->what, AC_WHITE, white, UI_FONT_LARGE, ac_size_for(c, m->what, room, 4));
    ac_text(c, x, top + 32.0f, m->date, 0x909090u, white, UI_FONT_LARGE, 3);
}

static void draw_lights(EidosUiCtx *c, const UiHallPage *m, const Lights *l)
{
    int i;

    for (i = 0; i < m->n; i++) {
        if (!l->one || i != m->cur) {
            light(c, m, l, i);
        }
    }
    if (l->one) {
        light(c, m, l, m->cur);         /* what stands beside it is cut by it */
    }
    for (i = 1; i < m->n; i++) {
        ac_cut(c, l->x[i], l->foot);
    }
}

void ac_hall(EidosUiCtx *c, UiHallPage *m)
{
    const float top = ac_say_top(&m->in, 2), x = (float)m->in.safe_l + 16.0f;
    UiPageTop bar = m->top;
    Lights l;
    char right[64];
    FxPart part;
    u32 key;
    int i;

    memset(&m->prev, 0, sizeof m->prev);
    m->next = m->prev;
    for (i = 0; i < UI_HALL_MONS; i++) {
        m->mon[i].spot = m->mon[i].row = m->prev;
    }
    if (m->n < 1) {
        return;
    }
    l.foot = top - 1.0f;
    l.slope = (l.foot - AC_FIELD_TOP) * AC_LEAN;
    l.one = m->step == UI_HALL_ONE;
    lay(m, &l);
    if (l.one) {
        draw_lights(c, m, &l);
    } else {
        key = fx_key(fx_key(fx_key(0, &m->in.look, sizeof m->in.look), &m->cur, sizeof m->cur), &l, sizeof l);
        for (i = 0; i < m->n; i++) {
            const UiPageMon *q = &m->mon[i].mon;
            const int id[5] = { q->species, q->form, q->gender, q->shiny, m->mon[i].type };

            key = fx_key(key, id, sizeof id);
        }
        if (fx_part_begin(c, &part, "hall", key, 0, 0, m->in.w, m->in.h)) {
            draw_lights(c, m, &l);
            fx_part_end(c, &part);
        }
    }
    ui_fill(c, 0, (int)top - 1, m->in.w, 1, 0, 255);
    ac_say_strip(c, &m->in, top);
    if (l.one) {
        one_words(c, m, x, top);
        snprintf(right, sizeof right, "%s  %s", m->number, m->date);
        bar.right = right;
    } else {
        team_words(c, m, x, top);
    }
    for (i = 0; i < m->n; i++) {
        ac_field_spot(&m->mon[i].spot, l.x[i], l.x[i + 1] - l.x[i], l.foot);
    }
    ac_page_all(&m->in, &m->panel);
    ac_page_top(c, &m->in, &bar, GOLD, GOLD);
    ac_hints(c, &m->in, &m->hints, GOLD, m->in.look == AC_LOOK_WHITE2);
}
