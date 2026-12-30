/*
 * games/bw2/themes/horos/menu.c -- the X menu: the party runs in from the
 * left edge, the entries from the right one, the game stays free between them.
 */
#include <math.h>
#include <stdio.h>

#include "horos.h"
#include "theme.h"
#include "ui_lang.h"

#define CARDS 6
#define CARD_Y 33.0f            /* the party's first card, at 360 rows      */
#define CARD_H 34.5f
#define AWAY_LEFT 172.5f        /* how far a side is out before it comes in */
#define AWAY_RIGHT 195.0f

static float card_y(const UiPageIn *in, int i)
{
    return CARD_Y + (float)i * pl_card_step(in, CARD_Y, CARD_H) + (float)((in->h - 360) / 2);
}

static float card_w(int i)
{
    return 162.0f - fabsf((float)i - 2.5f) * 5.25f;
}

/* The two letters and numbers of a card's lower line stand here. */
static void draw_card(EidosUiCtx *c, const PlSet *s, const UiPageMon *m, float y, float w)
{
    const float foot = y + CARD_H - 0.975f, top = y + 0.975f;
    const int out = m != NULL && !m->egg && m->hp == 0;
    const PlType *type = m != NULL ? pl_mon_type(m) : NULL;
    const u32 rgb = type == NULL ? 0u : out ? 0xE03058u : type->field;
    const u32 ink = out ? (s->light ? 0xB01838u : 0xF0B0BCu) : s->ink;
    const s32 shadow = pl_row_shadow(s, 0);
    const FxPoint field[4] = { { -10.5f, top }, { 36.0f, top }, { 27.0f, foot }, { -10.5f, foot } };
    FxPoint body[6];
    float at, wide, end = w - 24.0f;
    char t[24];

    ho_row(c, s, -10.5f, y, w + 10.5f, CARD_H, HO_RIGHT, m != NULL ? HO_REST : HO_EMPTY, rgb, body);
    if (m == NULL) {
        return;
    }
    pl_fill(c, field, 4, rgb, 255);
    pl_dots(c, field, 4, type->foot, 115, 3.75f, 1.05f);
    pl_lean(c, 36.0f, 37.05f, top, 27.0f, 28.05f, foot, PL_INK, 255);
    if (m->icon != NULL) {
        fx_image(c, -2.25f, y - 3.75f, m->icon, 3, 255, 0, 0);
    }
    if (m->held != 0) {
        EidosUiRect saved;

        ui_push(c, -2, (int)floorf(y - 3.75f + 0.5f), &saved);
        ui_held_mark_game(c, 0, 0, m->held);
        ui_pop(c, -2, (int)floorf(y - 3.75f + 0.5f), &saved);
    }
    pl_text(c, 40.5f, y + (m->egg ? CARD_H / 2.0f : 7.125f), m->name, ink, shadow, pl_text_fit(c, m->name, w - 58.0f, 4));
    if (m->egg) {
        return;
    }
    pl_hp_bar(c, 39.0f, y + 16.5f, w - 63.0f, 3.75f, m->hp, m->maxhp);
    pl_picture(c, "lv-mark", 36.0f, y + 24.0f);
    snprintf(t, sizeof t, "%d", m->level);
    at = m->level < 100 ? 45.75f : 43.5f;
    pl_text(c, at, y + 27.0f, t, ink, shadow, 3);
    at = fmaxf(at + fx_text_w(c, t, UI_FONT_LARGE, 3) + 1.5f, 60.0f);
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
    pl_state(c, at, y + 24.0f, m, 1);
    pl_text_right(c, end, y + 27.0f, t, ink, shadow, 3);
}

static void draw_party(EidosUiCtx *c, UiFieldMenu *m, const PlSet *s)
{
    int i;

    for (i = 0; i < CARDS; i++) {
        UiPageMon *mon = i < m->n_mon ? &m->mon[i] : NULL;
        const float y = card_y(&m->in, i), w = card_w(i);
        char name[16];
        FxPart part;

        snprintf(name, sizeof name, "horos mon %d", i);
        if (fx_part_begin(c, &part, name, mon != NULL ? pl_mon_key(mon, 0) : 1u, 0, (int)y - 5, (int)w + 3, (int)CARD_H + 9)) {
            draw_card(c, s, mon, y, w);
            fx_part_end(c, &part);
        }
        if (mon != NULL) {
            mon->spot = ho_row_spot(0.0f, y, w, CARD_H, HO_RIGHT);
        }
    }
}

static void draw_entry(EidosUiCtx *c, const PlSet *s, const UiFieldMenuEntry *e, float x, float y, float w, float h, int chosen,
                       int pressed)
{
    const float word = x + (chosen ? 54.0f : 42.0f);
    const u32 rgb = pl_entry_rgb(e->kind);
    FxPoint body[6];

    ho_row(c, s, x, y, w + 18.0f - x, h, HO_LEFT, chosen ? HO_CHOSEN : HO_REST, rgb, body);
    if (pressed) {
        pl_fill(c, body, 6, rgb, 90);
    }
    pl_entry_icon(c, e->kind, e->icon, x, y + h / 2.0f, chosen ? 4 : 3, body, 6);
    pl_text(c, word, y + h / 2.0f, e->label, pl_row_ink(s, chosen), pl_row_shadow(s, chosen),
            pl_text_fit(c, e->label, w - 4.0f - word, chosen ? 6 : 4));
}

void ho_field_menu(EidosUiCtx *c, UiFieldMenu *m)
{
    static PlChoice choice;
    const PlSet *s = pl_set(m->in.look);
    const float there = pl_open(&m->in), w = (float)(m->in.w - m->in.safe_r) - pl_entry_room(c, m, 63.0f, 102.0f);
    const int out_l = -(int)((1.0f - there) * AWAY_LEFT + 0.5f), out_r = (int)((1.0f - there) * AWAY_RIGHT + 0.5f);
    const float top = (float)PL_BAR_H(m->in.large_bars) + 5.5f, foot = (float)(m->in.h - pl_foot_h(&m->in)) - 3.0f;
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
    pl_rows(&choice, m->cur_age, m->n, 33.0f, 43.5f, 15.75f, top, foot, y, h);
    ui_push(c, out_r, 0, &saved);
    for (i = 0; i < m->n; i++) {
        UiFieldMenuEntry *e = &m->entry[i];
        const int far = m->cur < 0 ? 0 : i > m->cur ? i - m->cur : m->cur - i, chosen = i == m->cur;
        const float back = far > 1 ? (float)(far - 1) * 3.75f : 0.0f;      /* the further from the chosen one, the further back */
        const float x = w - 120.0f + back - 36.0f * pl_share(&choice, i, m->cur_age);
        const float v[4] = { x, y[i], h[i], w };
        u32 key = fx_key(fx_key_text(0, e->label), v, sizeof v);
        char name[20];
        FxPart part;

        key = fx_key(key, &chosen, sizeof chosen);
        key = fx_key(key, &e->kind, sizeof e->kind);
        key = fx_key(key, &e->icon, sizeof e->icon) + (chosen && pressed);
        snprintf(name, sizeof name, "horos entry %d", i);
        if (fx_part_begin(c, &part, name, key, (int)x - 3, (int)y[i] - 3, m->in.w - (int)x + 3, (int)h[i] + 8)) {
            draw_entry(c, s, e, x, y[i], (float)m->in.w, h[i], chosen, chosen && pressed);
            fx_part_end(c, &part);
        }
        e->spot = ho_row_spot(x, y[i], (float)m->in.w - x, h[i], HO_LEFT);
    }
    ui_pop(c, out_r, 0, &saved);
    if (m->in.closing == UI_NEVER) {
        pl_hints(c, &m->in, &m->hints, 0);
    }
}
