/*
 * games/bw2/themes/helix/menu.c -- the X menu: the party in fields of its
 * types at the left edge, the entries at the right one, both leaning the
 * same way.
 */
#include <math.h>
#include <stdio.h>

#include "helix.h"
#include "theme.h"
#include "ui_lang.h"

#define CARDS 6
#define CARD_Y 33.0f            /* the party's first card, at 360 rows      */
#define CARD_H 34.5f
#define SIDE 0.10f              /* the column's own lean: a row stands this much further left per row down */
#define AWAY_LEFT 172.5f        /* how far a side is out before it comes in */
#define AWAY_RIGHT 195.0f

/* The colours of one that has fainted. */
static const PlType k_out = { 0x8A2038u, 0xA83450u, 0x4A0E1Eu };

/* A card's face: the type's field with its stripe, and the foot for the numbers. */
static void draw_field(EidosUiCtx *c, const PlSet *s, const PlType *type, int out, const FxPoint field[4], float y)
{
    const FxPoint stripe[4] = { { 22.5f, y - 1.5f }, { 55.5f, y - 1.5f }, { 43.5f, y + CARD_H + 1.5f }, { 10.5f, y + CARD_H + 1.5f } };
    const FxPoint foot[4] = { { -6.75f, y + 20.25f }, { 217.5f, y + 20.25f }, { 217.5f, y + CARD_H }, { -6.75f, y + CARD_H } };
    const u32 low = !s->light ? type->foot : out ? 0xF4D4DAu : 0xF8F8F2u;
    FxPoint p[PL_POINTS];
    int n;

    pl_fill(c, field, 4, type->field, 255);
    if (s->light) {
        pl_dots(c, field, 4, type->foot, 77, 5.25f, 1.35f);
    }
    n = pl_inside(stripe, 4, field, 4, p);
    pl_fill(c, p, n, type->stripe, 255);
    n = pl_inside(foot, 4, field, 4, p);
    pl_fill(c, p, n, low, 255);
    if (!s->light) {
        pl_dots(c, field, 4, type->foot, 77, 5.25f, 1.35f);
    }
}

/* r: the card's right side at its foot. */
static void draw_card(EidosUiCtx *c, const PlSet *s, const UiPageMon *m, float y, float r)
{
    const float k = CARD_H * HE_LEAN, foot = y + CARD_H;
    const int out = m != NULL && !m->egg && m->hp == 0;
    const FxPoint field[4] = {
        { -6.75f, y + 0.975f }, { r + k - 4.05f, y + 0.975f }, { r - 4.05f, foot - 0.975f }, { -6.75f, foot - 0.975f },
    };
    const u32 edge = m != NULL ? s->edge : s->dim;
    const u32 ink = !s->light ? PL_PAPER : out ? 0x801028u : PL_INK;
    const s32 shadow = s->light ? -1 : (s32)PL_SHADOW;
    float at, wide, end = r - 6.75f;
    int size;
    char t[24];

    pl_lean(c, -6.75f, r + k + 2.25f, y + 2.25f, -6.75f, r + 2.25f, foot + 2.25f, 0x000000u, 77);
    pl_lean(c, -6.75f, r + k + 1.35f, y - 1.05f, -6.75f, r + 1.05f, foot + 1.05f, PL_INK, 255);
    pl_lean(c, -6.75f, r + k, y, -6.75f, r, foot, edge, 255);
    pl_lean(c, -6.75f, r + k - 3.0f, y, -6.75f, r - 3.0f, foot, PL_INK, 255);
    if (m == NULL) {
        pl_fill(c, field, 4, s->ground, 255);
        pl_dots(c, field, 4, s->ground_dot, 255, 3.75f, 1.05f);
        return;
    }
    draw_field(c, s, out ? &k_out : pl_mon_type(m), out, field, y);
    if (m->icon != NULL) {
        fx_image(c, -1.5f, y - 3.75f, m->icon, 3, 255, 0, 0);
    }
    if (m->held != 0) {
        EidosUiRect saved;

        ui_push(c, -1, (int)floorf(y - 3.75f + 0.5f), &saved);
        ui_held_mark_game(c, 0, 0, m->held);
        ui_pop(c, -1, (int)floorf(y - 3.75f + 0.5f), &saved);
    }
    size = pl_text_fit(c, m->name, r - 42.0f, 4);
    pl_text_lined(c, 37.5f, y + 7.125f - 7.5f * fx_dot(c, size), m->name, PL_PAPER, size);
    if (m->egg) {
        return;
    }
    pl_hp_bar(c, 37.5f, y + 16.5f, r - 49.5f, 3.75f, m->hp, m->maxhp);
    pl_picture(c, "lv-mark", 37.5f, y + 24.0f);
    snprintf(t, sizeof t, "%d", m->level);
    at = m->level < 100 ? 47.25f : 45.0f;
    pl_text(c, at, y + 27.0f, t, ink, shadow, 3);
    at = fmaxf(at + fx_text_w(c, t, UI_FONT_LARGE, 3) + 1.5f, 61.5f);
    if (m->gender < 2) {
        pl_picture(c, m->gender == 0 ? "sex-male" : "sex-female", at, y + 18.75f);
    }
    snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
    wide = fx_text_w(c, t, UI_FONT_LARGE, 3);
    /* the sign and the largest numbers share the line: both give way a little */
    if (pl_has_state(m) && end - wide < 95.0f) {
        at += 8.25f;
        end = fmaxf(end, at + 21.75f + wide);
    } else {
        at = fmaxf(at + 9.0f, 72.0f);
    }
    pl_text_right(c, end, y + 27.0f, t, ink, shadow, 3);
    pl_state(c, at, y + 24.0f, m, s->light);
}

static void draw_party(EidosUiCtx *c, UiFieldMenu *m, const PlSet *s)
{
    int i;

    for (i = 0; i < CARDS; i++) {
        UiPageMon *mon = i < m->n_mon ? &m->mon[i] : NULL;
        const float at = CARD_Y + (float)i * pl_card_step(&m->in, CARD_Y, CARD_H), y = at + (float)((m->in.h - 360) / 2);
        const float r = 159.0f + (CARD_Y - at) * SIDE, k = CARD_H * HE_LEAN;
        char name[16];
        FxPart part;

        snprintf(name, sizeof name, "helix mon %d", i);
        if (fx_part_begin(c, &part, name, mon != NULL ? pl_mon_key(mon, 0) : 1u, 0, (int)y - 5, (int)(r + k) + 5, (int)CARD_H + 10)) {
            draw_card(c, s, mon, y, r);
            fx_part_end(c, &part);
        }
        if (mon != NULL) {
            mon->spot = he_spot(0.0f, r + k, y, CARD_H);
            mon->spot.lean_l = 0.0f;
        }
    }
}

/* x: the row's left side at its foot. */
static void draw_entry(EidosUiCtx *c, const PlSet *s, const UiFieldMenuEntry *e, float x, float y, float w, float h, int chosen,
                       int pressed)
{
    const float k = h * HE_LEAN, bar = chosen ? 6.75f : 5.25f, foot = y + h, end = w + 6.75f;
    const float word = x + (chosen ? 55.5f : 45.0f);
    const u32 rgb = pl_entry_rgb(e->kind);
    const FxPoint body[4] = {
        { x + k + bar + 1.05f, y + 0.975f }, { end, y + 0.975f }, { end, foot - 0.975f }, { x + bar + 1.05f, foot - 0.975f },
    };

    pl_lean(c, x + k, end, y + 2.25f, x, end, foot + 2.25f, 0x000000u, 77);
    pl_lean(c, x + k - 1.05f, end, y - 1.05f, x - 1.35f, end, foot + 1.05f, PL_INK, 255);
    pl_lean(c, x + k, end, y, x, end, foot, rgb, 255);
    pl_lean(c, x + k + bar, end, y + 0.975f, x + bar, end, foot - 0.975f, PL_INK, 255);
    pl_shade(c, body, 4, chosen ? s->on_top : s->row_top, chosen ? s->on_low : s->row_low);
    if (!chosen) {
        pl_dots(c, body, 4, s->row_dot, 255, 3.0f, 0.75f);
    }
    if (pressed) {
        pl_fill(c, body, 4, rgb, 90);
    }
    pl_entry_icon(c, e->kind, e->icon, x + (chosen ? 16.5f : 15.0f), y + h / 2.0f, chosen ? 4 : 3, NULL, 0);
    pl_text(c, word, y + h / 2.0f, e->label, pl_row_ink(s, chosen), pl_row_shadow(s, chosen),
            pl_text_fit(c, e->label, w - 4.0f - word, chosen ? 6 : 4));
}

void he_field_menu(EidosUiCtx *c, UiFieldMenu *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float there = pl_open(&m->in), w = (float)(m->in.w - m->in.safe_r) - pl_entry_room(c, m, 72.0f, 95.0f);
    const float foot = (float)(m->in.h - pl_foot_h(&m->in));
    const int out_l = -(int)((1.0f - there) * AWAY_LEFT + 0.5f), out_r = (int)((1.0f - there) * AWAY_RIGHT + 0.5f);
    const int pressed = m->press_age < 4u;
    float y[UI_FIELD_MENU_MAX], h[UI_FIELD_MENU_MAX];
    EidosUiRect saved;
    int i;

    m->by_place = 0;
    m->panel = (UiSpot){ { 0, 0, 0, 0 }, 0.0f, 0.0f, 0 };
    pl_choice(&choice, &m->in, m->cur, m->cur_age);
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);      /* the game darkens the world by a third */
    }
    ui_push(c, out_l + m->in.safe_l, 0, &saved);
    draw_party(c, m, s);
    ui_pop(c, out_l + m->in.safe_l, 0, &saved);
    for (i = 0; i < m->n_mon; i++) {
        m->mon[i].spot.r.x += m->in.safe_l;
    }
    pl_rows(&choice, m->cur_age, m->n, 33.0f, 43.5f, 15.75f, (float)PL_BAR_H(m->in.large_bars) + 5.5f, foot - 3.0f, y, h);
    ui_push(c, out_r, 0, &saved);
    for (i = 0; i < m->n; i++) {
        UiFieldMenuEntry *e = &m->entry[i];
        const int chosen = i == m->cur;
        const float x = w - 129.0f + (foot / 2.0f - y[i] - h[i]) * SIDE
                        - 28.5f * pl_share(&choice, i, m->cur_age);
        const float v[4] = { x, y[i], h[i], (float)m->in.w };
        u32 key = fx_key(fx_key_text(0, e->label), v, sizeof v);
        char name[20];
        FxPart part;

        key = fx_key(key, &chosen, sizeof chosen);
        key = fx_key(key, &e->kind, sizeof e->kind);
        key = fx_key(key, &e->icon, sizeof e->icon) + (chosen && pressed);
        snprintf(name, sizeof name, "helix entry %d", i);
        if (fx_part_begin(c, &part, name, key, (int)x - 3, (int)y[i] - 3, m->in.w - (int)x + 3, (int)h[i] + 8)) {
            draw_entry(c, s, e, x, y[i], (float)m->in.w, h[i], chosen, chosen && pressed);
            fx_part_end(c, &part);
        }
        e->spot = he_spot(x + h[i] * HE_LEAN, (float)m->in.w + h[i] * HE_LEAN, y[i], h[i]);
    }
    ui_pop(c, out_r, 0, &saved);
    if (m->in.closing == UI_NEVER) {
        pl_hints(c, &m->in, &m->hints, 0);
    }
}
