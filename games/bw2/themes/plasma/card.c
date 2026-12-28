/*
 * games/bw2/themes/plasma/card.c -- the Trainer Card, for both styles: the
 * player at the left on both its faces, beside the line the facts, what the
 * player says and the Badges, or the records and the paper for the signature
 * (card_parts.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "card_parts.h"

#include "ui_lang.h"

#define POINT_X 300.75f         /* the line's place, a page 640 dots wide  */
#define LANE_X 225.0f
#define FAR 150.0f
#define FLOOR 67.5f             /* the feet, up from the page's foot       */
#define TABS_X 225.0f
#define CARD_RGB 0xE8B000u      /* the ground behind the player            */
#define BADGES_H 84.0f
#define SMALL_BADGES_H 63.0f    /* Horos has less room for them             */
#define SAYS_H 42.0f
#define PAPER_H 112.5f
#define NOTE_WORDS 200

static const UiSpot k_nowhere;

/* A page's own order; a fact the game does not give leaves no gap. */
static const u8 k_order[UI_CARD_FACTS] = { UI_CARD_NAME, UI_CARD_NATURE, UI_CARD_ID, UI_CARD_MONEY, UI_CARD_DEX, UI_CARD_TIME };

/* ---- where things stand ---- */

static CardPage page_at(EidosUiCtx *c, int leans, UiCardPage *m)
{
    const int back = m->face == UI_CARD_BACK;
    CardPage p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.paper = p.foot - PAPER_H;
    p.line = pl_line(leans, leans ? p.foot / 2.0f : back ? p.paper : (PL_TOP + p.foot) / 2.0f);
    p.x = (leans ? LANE_X : POINT_X) - fmaxf(0.0f, 640.0f - p.w) + (float)m->in.safe_l;
    p.far_x = p.w + FAR;
    p.right = p.w - (float)m->in.safe_r - 18.0f;
    p.says[0] = '\0';
    if (!back) {
        snprintf(p.says, sizeof p.says, "%s", m->words);
    }
    p.badges = p.foot - (leans ? BADGES_H : SMALL_BADGES_H);
    p.row = (p.badges - PL_TOP - (p.says[0] != '\0' ? SAYS_H : 0.0f)) / (float)ui_max(m->n_fact, 1);
    return p;
}

/* A row's own end: Helix's rows end beside the page's right edge, one below the other. */
float card_end(const CardPage *p, float y)
{
    return p->line.leans ? fminf(p->right, p->right - 46.5f + pl_off(&p->line, y)) : p->right;
}

/* ---- the front ---- */

static int in_hand(const UiCardPage *m, int what)
{
    return m->change.cur == what && (m->change.can || m->change.on);
}

static void draw_fact(const CardPage *p, const UiCardFact *f, float y0, float y1, int chosen)
{
    const float y = (y0 + y1) / 2.0f, x = p->x + 21.0f + pl_off(&p->line, y), end = card_end(p, y);
    const u32 ink = pl_row_ink(p->s, chosen);
    const s32 shadow = pl_row_shadow(p->s, chosen);
    const int thirds = pl_text_fit(p->c, f->label, (end - x) * 0.6f, 4);

    pl_band_row(p->c, p->s, &p->line, p->x, p->far_x, y0, y1, chosen ? PL_CHOSEN : PL_REST, CARD_RGB);
    pl_text(p->c, x, y, f->label, ink, shadow, thirds);
    pl_text_right(p->c, end, y, f->value, ink, shadow, pl_text_fit(p->c, f->value, end - x - fx_text_w(p->c, f->label, UI_FONT_LARGE, thirds) - 9.0f, 4));
}

static void draw_says(const CardPage *p)
{
    const float y0 = p->badges - SAYS_H, y = p->badges - SAYS_H / 2.0f, x = p->x + 21.0f, room = card_end(p, y) - x - pl_off(&p->line, y);
    const int chosen = in_hand(p->m, UI_CHANGE_WORDS);
    char line[2][PL_LINE];
    int thirds = 4, n = pl_lines(p->c, p->says, room, 4, 2, line), i;

    if (n > 1) {
        thirds = 3;
        n = pl_lines(p->c, p->says, room, 3, 2, line);
    }
    pl_band_row(p->c, p->s, &p->line, p->x, p->far_x, y0, p->badges, chosen ? PL_CHOSEN : PL_REST, CARD_RGB);
    for (i = 0; i < n; i++) {
        const float at = y + ((float)i - (float)(n - 1) / 2.0f) * 15.0f;

        pl_text(p->c, x + pl_off(&p->line, at), at, line[i], pl_row_ink(p->s, chosen), pl_row_shadow(p->s, chosen), thirds);
    }
}

/* Badge i's cell: the last one goes on to the page's end. */
static void cell(const CardPage *p, int i, float *l, float *r)
{
    const float w = (p->w - (float)p->m->in.safe_r - (p->line.leans ? -34.0f : 45.0f) - p->x) / (float)UI_CARD_BADGES;

    *l = p->x + (float)i * w;
    *r = i == UI_CARD_BADGES - 1 ? p->far_x : *l + w;
}

static void draw_badges(const CardPage *p)
{
    const UiCardPage *m = p->m;
    const float mid = (p->badges + p->foot) / 2.0f, d = fx_dot(p->c, p->line.leans ? 3 : 2) / 2.0f;
    float l, r, w;
    int i;

    cell(p, 0, &l, &w);
    w -= l;
    for (i = 0; i < UI_CARD_BADGES; i++) {
        const UiCardBadge *q = &m->badge[i];

        cell(p, i, &l, &r);
        pl_band_row(p->c, p->s, &p->line, l, r, p->badges, p->foot, i == m->badge_cur ? PL_CHOSEN : q->won ? PL_REST : PL_NONE, CARD_RGB);
        if (i > 0) {
            pl_band(p->c, &p->line, l - 0.675f, l + 0.675f, p->badges, p->foot, p->s->dim, 255);
        }
        if (q->badge != NULL) {
            fx_image(p->c, l + w / 2.0f + pl_off(&p->line, mid) - (float)q->badge->w * d, mid - (float)q->badge->h * d, q->badge, p->line.leans ? 3 : 2, 255,
                     pl_mix(p->s->none, 0u, p->s->light ? 0.16f : 0.45f), q->won ? 0 : 256);
        }
    }
    if (m->badge_cur >= 0 && m->badge_cur < UI_CARD_BADGES) {
        cell(p, m->badge_cur, &l, &r);
        pl_band_frame(p->c, &p->line, l + (m->badge_cur == 0 ? 3.75f : 1.5f), r - 1.5f, p->badges + 0.75f, p->foot - 0.75f, 2.775f, CARD_RGB);
    }
}

static void draw_front(const CardPage *p)
{
    const UiCardPage *m = p->m;
    int i, j, at = 0;

    for (i = 0; i < UI_CARD_FACTS; i++) {
        for (j = 0; j < m->n_fact; j++) {
            if (m->fact[j].kind == k_order[i]) {
                const float y = PL_TOP + p->row * (float)at++;

                draw_fact(p, &m->fact[j], y, y + p->row, m->fact[j].kind == UI_CARD_NATURE && in_hand(m, UI_CHANGE_NATURE));
            }
        }
    }
    if (p->says[0] != '\0') {
        draw_says(p);
    }
    for (i = 1; i < at + (p->says[0] != '\0'); i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->far_x, PL_TOP + p->row * (float)i);
    }
    draw_badges(p);
    pl_rule(p->c, p->s, &p->line, p->x, p->far_x, p->badges);
}

/* What can be changed, and the Badges. */
static void front_spots(const CardPage *p, const UiSpot *class_spot)
{
    UiCardPage *m = p->m;
    float l, r;
    int i, j, at = 0;

    for (i = 0; i < UI_CARD_FACTS; i++) {
        for (j = 0; j < m->n_fact; j++) {
            if (m->fact[j].kind == k_order[i]) {
                if (k_order[i] == UI_CARD_NATURE && m->change.can) {
                    m->change.spot[UI_CHANGE_NATURE] = pl_band_spot(&p->line, p->x, p->w + 40.0f, PL_TOP + p->row * (float)at, PL_TOP + p->row * (float)(at + 1));
                }
                at++;
            }
        }
    }
    if (m->change.can) {
        m->change.spot[UI_CHANGE_CLASS] = *class_spot;
        if (p->says[0] != '\0') {
            m->change.spot[UI_CHANGE_WORDS] = pl_band_spot(&p->line, p->x, p->w + 40.0f, p->badges - SAYS_H, p->badges);
        }
    }
    for (i = 0; i < UI_CARD_BADGES; i++) {
        cell(p, i, &l, &r);
        m->badge[i].spot = pl_band_spot(&p->line, l, fminf(r, p->w + 40.0f), p->badges, p->foot);
    }
}

/* The classes or the natures, over the facts. */
static void draw_list(const CardPage *p)
{
    UiAnswers *a = &p->m->change.ask;
    const float h = (p->foot - PL_TOP) / (float)ui_max(a->n, 1);
    int i;

    for (i = 0; i < a->n; i++) {
        const float y0 = PL_TOP + h * (float)i, y = y0 + h / 2.0f, x = p->x + 24.0f + pl_off(&p->line, y);
        const int on = i == a->cur;

        pl_band_row(p->c, p->s, &p->line, p->x, p->far_x, y0, y0 + h, on ? PL_CHOSEN : PL_REST, CARD_RGB);
        pl_text(p->c, x, y, a->label[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, a->label[i], card_end(p, y) - x, 4));
        a->spot[i] = pl_band_spot(&p->line, p->x, p->w + 40.0f, y0, y0 + h);
    }
    for (i = 1; i < a->n; i++) {
        pl_rule(p->c, p->s, &p->line, p->x, p->far_x, PL_TOP + h * (float)i);
    }
    a->panel = pl_band_spot(&p->line, p->x, p->w + 40.0f, PL_TOP, p->foot);
    a->up = a->down = k_nowhere;
    if (a->first > 0) {
        pl_arrow(p->c, p->right + 3.0f, PL_TOP + 9.0f, -1.0f, 3.75f, pl_row_ink(p->s, a->cur == 0));
        a->up.r = (EidosUiRect){ (int)p->right - 12, (int)PL_TOP, 30, 20 };
    }
    if (a->first + a->n < a->total) {
        const float x = p->line.leans ? card_end(p, p->foot - 9.0f) + 6.0f : p->right + 3.0f;

        pl_arrow(p->c, x, p->foot - 9.0f, 1.0f, 3.75f, pl_row_ink(p->s, a->cur == a->n - 1));
        a->down.r = (EidosUiRect){ (int)x - 15, (int)p->foot - 20, 30, 20 };
    }
}

/* ---- the player, at the left ---- */

/* The Badge picked, or how many there are: the piece is as high for every Badge. */
static PlNote note_at(const CardPage *p, char words[NOTE_WORDS])
{
    const UiCardPage *m = p->m;
    const float left = (float)m->in.safe_l;
    PlNote note, other;
    int i;

    words[0] = '\0';
    note = pl_note(p->c, &p->line, left, p->x, "", p->foot, 4);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        if (m->badge[i].won) {
            char t[NOTE_WORDS];

            snprintf(t, sizeof t, "%s\n%s", m->badge[i].name, m->badge[i].place);
            other = pl_note(p->c, &p->line, left, p->x, t, p->foot, 4);
            note.h = fmaxf(note.h, other.h);
            if (i == m->badge_cur) {
                memcpy(words, t, sizeof t);
                note.thirds = other.thirds;
            }
        }
    }
    if (words[0] == '\0') {
        snprintf(words, NOTE_WORDS, "%s", m->n_won_words);
        note = pl_note(p->c, &p->line, left, p->x, words, p->foot, 4);
    }
    note.text = words;
    return note;
}

static const char *name_of(const UiCardPage *m)
{
    int i;

    for (i = 0; i < m->n_fact; i++) {
        if (m->fact[i].kind == UI_CARD_NAME) {
            return m->fact[i].value;
        }
    }
    return "";
}

static void draw_left(const CardPage *p, float floor_y, int whole, UiSpot *class_spot)
{
    const UiCardPage *m = p->m;
    const PlType t = pl_field_type(CARD_RGB);
    const float left = (float)m->in.safe_l, room = p->x + pl_off(&p->line, 46.5f) - left - 25.5f;
    const char *const name = name_of(m), *const under = m->top.right;
    const int hand = m->face == UI_CARD_FRONT && in_hand(m, UI_CHANGE_CLASS), thirds = pl_text_fit(p->c, under, room, 4);
    const float w = fx_text_w(p->c, under, UI_FONT_LARGE, thirds);
    float least, most, x = left + 132.0f;

    if (p->line.leans) {
        x = (left + p->x) / 2.0f + pl_off(&p->line, floor_y - 45.0f) / 2.0f;
    }
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    pl_field(p->c, &m->in, &t, floor_y, whole ? p->w : p->x + most);
    pl_figure(p->c, m->player, x, floor_y, floor_y - PL_TOP - 52.5f);
    pl_text(p->c, left + 13.5f, 46.5f, name, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(p->c, name, room, 6));
    if (hand) {
        pl_box(p->c, 0.0f, 58.5f, left + 13.5f + w + 13.5f, 79.5f, PL_INK, 255);
        pl_shade(p->c, (const FxPoint[4]){ { 0.0f, 60.0f }, { left + 25.5f + w, 60.0f }, { left + 25.5f + w, 78.0f }, { 0.0f, 78.0f } }, 4, p->s->on_top, p->s->on_low);
        pl_box(p->c, 0.0f, 60.0f, left + 4.5f, 78.0f, CARD_RGB, 255);
    }
    pl_text(p->c, left + 13.5f, 69.0f, under, hand ? p->s->on_ink : PL_PAPER, hand ? pl_row_shadow(p->s, 1) : (s32)PL_SHADOW, thirds);
    *class_spot = k_nowhere;
    if (under[0] != '\0') {
        class_spot->r = (EidosUiRect){ m->in.safe_l, 57, (int)w + 27, 24 };
    }
}

/* ---- the bar ---- */

/* The other face's word turns the card.  As many stars as the card has. */
static void draw_bar(const CardPage *p)
{
    UiCardPage *m = p->m;
    const char *const word[2] = { ui_tr("CARD"), m->records_title };
    const float end = p->w - (float)m->in.safe_r;
    UiSpot spot[2];
    float head;
    int i;

    pl_top_bar(p->c, p->s, &m->in);
    head = pl_page_head(p->c, &m->in, UI_ENTRY_CARD, m->top.title);
    pl_bar_words(p->c, p->s, p->line.leans, fmaxf(TABS_X, head + 9.0f), end - 90.0f, word, 2, m->face == UI_CARD_BACK, pl_entry_rgb(UI_ENTRY_CARD), spot);
    m->card = m->turn_age < UI_CARD_TURN ? k_nowhere : spot[m->face == UI_CARD_BACK ? 0 : 1];
    for (i = 0; i < m->stage && i < 5; i++) {
        const float x = end - 15.0f - 15.0f * (float)i, y = 11.625f;

        pl_star(p->c, x, y, 7.5f, PL_INK);
        pl_star(p->c, x, y, 5.4f, 0xF8C820u);
    }
}

/* ---- the page ---- */

static u32 front_key(const CardPage *p)
{
    const UiCardPage *m = p->m;
    const int v[2] = { m->change.can || m->change.on ? m->change.cur : -1, m->badge_cur };
    u32 key = fx_key_text(fx_key(0, v, sizeof v), p->says);
    int i;

    for (i = 0; i < m->n_fact; i++) {
        key = fx_key_text(fx_key_text(fx_key(key, &m->fact[i].kind, sizeof m->fact[i].kind), m->fact[i].label), m->fact[i].value);
    }
    for (i = 0; i < UI_CARD_BADGES; i++) {
        key = fx_key(fx_key(key, &m->badge[i].won, sizeof m->badge[i].won), &m->badge[i].badge, sizeof m->badge[i].badge);
    }
    return key;
}

/* How far to the right the piece beside the line is while the card turns: away in the middle of it. */
static int turned(const CardPage *p, float least)
{
    const float t = ((float)p->m->turn_age + 1.0f) * 2.0f / (float)(UI_CARD_TURN + 1), k = t < 1.0f ? t * t : (2.0f - t) * (2.0f - t);

    return p->m->turn_age < UI_CARD_TURN ? (int)(k * (p->w - p->x - least)) : 0;
}

static void clear_spots(UiCardPage *m)
{
    int i;

    m->card = m->records.list = m->sign.paper = k_nowhere;
    m->records.seen = 0;
    m->picks_badge = 1;
    for (i = 0; i < UI_CARD_BADGES; i++) {
        m->badge[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_CHANGE_KINDS; i++) {
        m->change.spot[i] = k_nowhere;
    }
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        m->sign.button[i].spot = k_nowhere;
    }
}

void pl_card(EidosUiCtx *c, int leans, UiCardPage *m)
{
    const CardPage p = page_at(c, leans, m);
    const int back = m->face == UI_CARD_BACK, asks = !back && m->change.ask.n > 0;
    char words[NOTE_WORDS];
    const PlNote note = note_at(&p, words);
    const float v[4] = { p.x, p.w, p.foot, p.line.mid };
    const u32 key = fx_key(fx_key(back ? card_back_key(m) : front_key(&p), v, sizeof v), &p.s->light, sizeof p.s->light);
    float least, most;
    int dx;
    EidosUiRect saved;
    UiSpot class_spot;
    FxPart part;

    clear_spots(m);
    pl_off_ends(&p.line, PL_TOP, p.foot, &least, &most);
    dx = turned(&p, least);
    draw_left(&p, p.foot - fmaxf(FLOOR, note.h + 10.5f), dx > 0, &class_spot);
    if (!back && dx == 0) {
        pl_note_draw(c, p.s, &p.line, (float)m->in.safe_l, p.x, &note, p.foot);
    }
    if (asks) {
        draw_list(&p);
        pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    } else {
        if (pl_part(c, &part, back ? "card back" : "card front", leans, key, p.x + least - 4.0f + (float)dx, PL_TOP, p.w + (float)dx, p.foot)) {
            ui_push(c, dx, 0, &saved);
            if (back) {
                card_draw_back(&p);
            } else {
                draw_front(&p);
            }
            pl_seam_here(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
            ui_pop(c, dx, 0, &saved);
            fx_part_end(c, &part);
        }
    }
    if (back && m->turn_age < UI_CARD_TURN) {
        ui_push(c, dx, 0, &saved);
        card_draw_ink(&p);
        ui_pop(c, dx, 0, &saved);
    }
    if (m->turn_age >= UI_CARD_TURN) {
        if (back) {
            card_draw_sign(&p);
        } else if (!asks) {
            front_spots(&p, &class_spot);
        } else {
            m->change.spot[UI_CHANGE_CLASS] = class_spot;       /* (the list belongs to the page only while this place is there) */
        }
    }
    draw_bar(&p);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
