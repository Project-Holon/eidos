/*
 * games/bw2/themes/horos/party.c -- the party: the line's point stands at
 * the Pokemon it is about.  Its row is open, the others lie closed above
 * and below it; what can be done with it takes their places.  The one it is
 * about stands on its field at the left.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "horos.h"

#include "ui_lang.h"

#define PLACES 6
#define LINE_X 300.75f          /* the line's place on a page 640 dots wide */
#define OPEN_H 84.0f            /* the open row                            */
#define HEAD_H 55.5f            /* the Pokemon's row over its menu         */
#define BUTTONS_H 39.0f
#define BUTTONS_X 163.5f        /* from the line to the second one         */
#define FAR 150.0f
#define MOVING 0x3088F0u
#define FAINTED 0xE03058u

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiPartyPage *m;
    PlLine line;
    float x, right;             /* the line's place; where a row's words end */
    float foot, list_foot;      /* the page's; the list's, over the buttons */
    float open, rest;           /* how high the open row is, the others    */
    int menu;                   /* rows that take the places' room, 0: none */
    u32 rgb;
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, UiPartyPage *m)
{
    Page p;
    float at, h;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.rgb = pl_entry_rgb(UI_ENTRY_POKEMON);
    p.x = LINE_X - fmaxf(0.0f, (float)(640 - m->in.w));
    p.right = (float)(m->in.w - m->in.safe_r) - 13.5f;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.list_foot = p.foot - (m->confirm.shown || m->cancel.shown ? BUTTONS_H : 0.0f);
    p.menu = m->act.n > 0 ? m->act.n : m->stats != 0 ? UI_PARTY_STATS : 0;
    if (p.menu > 0) {
        p.open = HEAD_H;
        p.rest = (p.list_foot - PL_TOP - p.open) / (float)(p.menu > PLACES ? p.menu : PLACES);
        at = m->act.n > 0 ? PL_TOP + p.open + p.rest * (float)(m->act.cur > 0 ? m->act.cur : 0) : PL_TOP;
        h = m->act.n > 0 ? p.rest : p.open;
    } else if (m->cur >= 0) {
        p.open = OPEN_H;
        p.rest = (p.list_foot - PL_TOP - p.open) / (float)(PLACES - 1);
        at = PL_TOP + p.rest * (float)m->cur;
        h = p.open;
    } else {
        p.open = p.rest = (p.list_foot - PL_TOP) / (float)PLACES;
        at = p.list_foot;
        h = p.foot - p.list_foot;
    }
    p.line = pl_line(0, at + h / 2.0f);
    return p;
}

/* A kept part for a row from y0 to y1. */
static int row_part(const Page *p, FxPart *part, const char *name, int i, u32 key, float y0, float y1)
{
    const float at[4] = { p->line.mid, p->x, y0, y1 };
    float least, most;

    pl_off_ends(&p->line, y0, y1, &least, &most);
    return pl_part(p->c, part, name, i, fx_key(key, at, sizeof at), p->x + least, y0 - 1.0f, (float)p->m->in.w, y1 + 1.0f);
}

/* A row's spot, from the copy of the line at x to the page's end. */
static UiSpot row_spot(const Page *p, float x, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, x, (float)p->m->in.w - pl_off(&p->line, y0), y0, y1);

    s.lean_r = 0.0f;
    return s;
}

/* The chosen one's row, open. */
static void draw_open(const Page *p, const UiPartyPlace *q, float y, int second)
{
    const UiPageMon *m = &q->mon;
    const PlSet *s = p->s;
    const float mid = y + p->open / 2.0f, name = p->x + 93.0f + pl_off(&p->line, y + 24.0f), low = p->x + 88.5f + pl_off(&p->line, y + 63.0f);
    const s32 shadow = pl_row_shadow(s, 1);
    char t[24];
    int off;

    pl_mon_icon(p->c, m, p->x + 15.0f + pl_off(&p->line, mid), mid - 43.0f, second, 6);
    pl_text(p->c, name, y + 24.0f, m->name, s->on_ink, shadow, pl_text_fit(p->c, m->name, p->right - 36.0f - name, 6));
    if (m->egg) {
        return;
    }
    pl_state_or_level(p->c, m, p->right - 30.0f, y + 24.75f, s->on_ink, shadow, 4);
    if (q->note != UI_NOTE_NONE) {
        pl_text(p->c, low, y + 60.0f, q->note_text, pl_note_ink(s, q->note, 1, &off), shadow, 6);
        return;
    }
    pl_hp_bar(p->c, low, y + 43.5f, p->right - 1.5f - low, 6.75f, m->hp, m->maxhp);
    snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
    pl_text_right(p->c, p->right, y + 66.0f, t, s->on_ink, shadow, 6);
    pl_text(p->c, low + 1.5f, y + 66.0f, ui_tr("HP"), pl_mix(s->on_ink, 0x808890u, 0.5f), shadow, 4);
}

static void draw_closed(const Page *p, const UiPartyPlace *q, float y, float h)
{
    const UiPageMon *m = &q->mon;
    const float mid = y + h / 2.0f, x = p->x + 16.5f + pl_off(&p->line, mid), words = x + 42.0f;
    const s32 shadow = pl_row_shadow(p->s, 0);
    const int noted = q->note != UI_NOTE_NONE;
    float side = 0.0f;
    char t[24];
    int off;
    const u32 note = pl_note_ink(p->s, q->note, 0, &off);
    u32 ink = noted && off ? p->s->dim : p->s->ink;

    if (!m->egg && m->hp == 0) {
        ink = p->s->light ? 0xB01838u : 0xF0A0B0u;
    }
    pl_mon_icon(p->c, m, x - 4.5f, mid - 25.4f, 0, 4);
    if (noted) {
        side = fx_text_w(p->c, q->note_text, UI_FONT_LARGE, 4);
        pl_text_right(p->c, p->right, mid, q->note_text, note, shadow, 4);
    } else if (!m->egg) {
        snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
        side = fx_text_w(p->c, t, UI_FONT_LARGE, 4);
        pl_text_right(p->c, p->right, mid - 6.75f, t, ink, shadow, 4);
        pl_hp_bar(p->c, words + 33.0f, mid + 9.0f, p->right - 1.5f - words - 33.0f, 3.75f, m->hp, m->maxhp);
    }
    pl_text(p->c, words, m->egg ? mid : mid - 6.75f, m->name, ink, shadow, pl_text_fit(p->c, m->name, p->right - side - 8.0f - words, 4));
    if (!m->egg) {
        pl_state_or_level(p->c, m, words, mid + 10.5f, ink, shadow, 3);
    }
}

static void draw_place(const Page *p, int i, float y, float h, int open)
{
    const UiPartyPlace *q = &p->m->place[i];
    const int second = open && q->mon.hp > 0 && (p->m->cur_age / 8u) % 2u == 1u;    /* the chosen one hops */
    const int out = q->there && !q->mon.egg && q->mon.hp == 0;
    const float end = (float)p->m->in.w + FAR;
    FxPart part;

    if (row_part(p, &part, "horos party", i, pl_place_key(q, open + 2 * second), y, y + h)) {
        pl_band_row(p->c, p->s, &p->line, p->x, end, y, y + h, !q->there ? PL_NONE : open ? PL_CHOSEN : PL_REST, out ? FAINTED : p->rgb);
        if (q->there && open) {
            draw_open(p, q, y, second);
        } else if (q->there) {
            draw_closed(p, q, y, h);
        }
        fx_part_end(p->c, &part);
    }
    if (q->there && (i == p->m->from || q->moving)) {
        pl_band_frame(p->c, &p->line, p->x + 4.5f, end, y + 1.5f, y + h - 1.5f, 2.775f, MOVING);
    }
}

/* The thin line between two rows, whole. */
static void divide(const Page *p, float y)
{
    pl_band(p->c, &p->line, p->x, (float)p->m->in.w + FAR, y - 0.675f, y + 0.675f, p->s->dim, 255);
}

static void frame(const Page *p, float y, float h)
{
    pl_band_frame(p->c, &p->line, p->x + 3.75f, (float)p->m->in.w + FAR, y + 0.75f, y + h - 0.75f, 2.775f, p->rgb);
}

static void draw_places(const Page *p)
{
    UiPartyPage *m = p->m;
    float y = PL_TOP;
    int i;

    for (i = 0; i < PLACES; i++) {
        const int open = i == m->cur;
        const float h = open ? p->open : p->rest;

        draw_place(p, i, y, h, open);
        m->place[i].mon.spot = row_spot(p, p->x, y, y + h);
        y += h;
        if (i < PLACES - 1) {
            divide(p, y);
        }
    }
    if (m->cur >= 0) {
        frame(p, PL_TOP + p->rest * (float)m->cur, p->open);
    }
}

/* A row of the menu, or one of the new values. */
static void draw_choice(const Page *p, int i, float y)
{
    const UiPartyPage *m = p->m;
    const int asks = m->act.n > 0, there = i < p->menu, chosen = there && asks && i == m->act.cur;
    const char *word = !there ? "" : asks ? m->act.label[i] : m->stat[i].name;
    const int value = there && !asks ? m->stat[i].value : 0;
    const int v[4] = { there, chosen, value, m->stats };
    const float mid = y + p->rest / 2.0f, x = p->x + 19.5f + pl_off(&p->line, mid);
    const s32 shadow = pl_row_shadow(p->s, chosen);
    const u32 ink = pl_row_ink(p->s, chosen);
    FxPart part;

    if (!row_part(p, &part, "horos choice", i, fx_key(fx_key_text(0, word), v, sizeof v), y, y + p->rest)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, p->x, (float)m->in.w + FAR, y, y + p->rest, !there ? PL_NONE : chosen ? PL_CHOSEN : PL_REST, p->rgb);
    if (there) {
        pl_text(p->c, x, mid, word, ink, shadow, pl_text_fit(p->c, word, p->right - x, chosen && p->rest > 24.0f ? 6 : 4));
    }
    if (there && !asks) {
        char t[16];

        snprintf(t, sizeof t, m->stats == 1 ? "%+d" : "%d", value);
        pl_text_right(p->c, p->right, mid, t, ink, shadow, 4);
    }
    fx_part_end(p->c, &part);
}

static void draw_menu(const Page *p)
{
    UiPartyPage *m = p->m;
    const int rows = p->menu > PLACES ? p->menu : PLACES;
    int i;

    if (m->detail >= 0) {
        draw_place(p, m->detail, PL_TOP, p->open, 0);
    }
    for (i = 0; i < rows; i++) {
        const float y = PL_TOP + p->open + (float)i * p->rest;

        draw_choice(p, i, y);
        divide(p, y);
        if (i < m->act.n) {
            m->act.spot[i] = row_spot(p, p->x, y, y + p->rest);
        }
    }
    if (m->act.n > 0 && m->act.cur >= 0) {
        frame(p, PL_TOP + p->open + (float)m->act.cur * p->rest, p->rest);
    }
}

/* CONFIRM and CANCEL beside each other under the list. */
static void draw_button(const Page *p, int i, UiPageButton *b, float l, float r, int last)
{
    const float y = p->list_foot, mid = (y + p->foot) / 2.0f;
    FxPart part;

    if (!b->shown) {
        return;
    }
    b->spot = last ? row_spot(p, l, y, p->foot) : pl_band_spot(&p->line, l, r, y, p->foot);
    if (!row_part(p, &part, "horos button", i, fx_key(fx_key_text(0, b->label), &b->lit, sizeof b->lit), y, p->foot)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, l, r, y, p->foot, b->lit ? PL_CHOSEN : PL_REST, p->rgb);
    pl_text(p->c, l + 16.5f + pl_off(&p->line, mid), mid, b->label, pl_row_ink(p->s, b->lit), pl_row_shadow(p->s, b->lit), 4);
    if (b->lit) {
        pl_band_frame(p->c, &p->line, l + 3.75f, last ? r : r - 2.25f, y + 0.75f, p->foot - 0.75f, 2.775f, p->rgb);
    }
    fx_part_end(p->c, &part);
}

static void draw_buttons(const Page *p)
{
    UiPageButton *const no = &p->m->cancel;
    const float y = p->list_foot, end = (float)p->m->in.w + FAR, second = p->x + BUTTONS_X;

    draw_button(p, 0, &p->m->confirm, p->x, no->shown ? second : end, !no->shown);
    draw_button(p, 1, no, second, end, 1);
    pl_band(p->c, &p->line, p->x, end, y - 1.05f, y + 1.05f, p->s->edge, 255);
    if (no->shown) {
        pl_band(p->c, &p->line, second - 0.675f, second + 0.675f, y, p->foot, p->s->dim, 255);
    }
}

/* Its name, level, types and what it holds. */
static void draw_facts(const Page *p, const UiPageMon *q, float left)
{
    const UiPartyPage *m = p->m;
    const float x = left + 15.0f, w = fx_text_w(p->c, q->name, UI_FONT_LARGE, 6);
    const s32 shadow = (s32)PL_SHADOW;
    float at = left + 12.0f;
    char t[24];

    pl_text(p->c, x, 42.75f, q->name, PL_PAPER, shadow, 6);
    if (q->egg) {
        return;
    }
    pl_sex(p->c, x + 6.0f + w, 42.75f, q->gender, 4);
    snprintf(t, sizeof t, ui_tr("Lv. %d"), q->level);
    pl_text(p->c, x, 64.5f, t, PL_PAPER, shadow, 4);
    if (m->type1 != UI_NO_VALUE) {
        pl_type(p->c, at, 78.0f, m->type1);
        at += 36.0f;
    }
    if (m->type2 != UI_NO_VALUE) {
        pl_type(p->c, at, 78.0f, m->type2);
        at += 36.0f;
    }
    pl_state(p->c, at + 3.0f, 81.75f, q, 0);
    if (q->held != 0) {
        if (m->held_icon != NULL) {
            fx_image(p->c, left + 13.5f, 94.5f, m->held_icon, 3, 255, 0, 0);
        }
        pl_text(p->c, left + (m->held_icon != NULL ? 40.5f : 15.0f), 103.5f, m->held, PL_PAPER, shadow, 3);
    }
}

/* The way to its next level, over the words. */
static void draw_exp(const Page *p, const UiPageMon *q, float left)
{
    const UiPartyPage *m = p->m;
    const float y = p->foot - 61.5f, x = left + 150.0f;
    char t[48];

    if (q->egg || m->next == NULL || m->next[0] == '\0') {
        return;
    }
    pl_exp_mark(p->c, left + 15.0f, y);
    pl_exp_bar(p->c, left + 45.0f, y + 0.75f, 97.5f, 4.5f, m->exp_now, m->exp_all, 10);
    if (m->exp_all > 0) {
        snprintf(t, sizeof t, "%s  %s", m->next_label, m->next);
        pl_text(p->c, x, y + 3.0f, t, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(p->c, t, p->x + pl_off(&p->line, y) - 6.0f - x, 3));
    }
}

/* The one it is about, on its field at the left. */
static void draw_detail(const Page *p)
{
    const UiPartyPage *m = p->m;
    const UiPageMon *q = m->detail >= 0 ? &m->place[m->detail].mon : NULL;
    const float left = (float)m->in.safe_l, floor_y = p->foot - 72.0f, x = left + 132.0f, room = floor_y - PL_TOP - 4.5f;
    const PlType none = { p->rgb, pl_mix(p->rgb, 0xFFFFFFu, 0.2f), pl_mix(p->rgb, 0u, 0.4f) };
    const int v[8] = { m->in.w, m->in.h, m->in.safe_l, m->type1, m->type2, pl_foot_h(&m->in), m->exp_now, m->exp_all };
    const float far_x = p->x + fmaxf(pl_off(&p->line, PL_TOP), pl_off(&p->line, p->foot));
    FxPart part;

    pl_field(p->c, &m->in, q != NULL ? pl_mon_type(q) : &none, floor_y, far_x);
    if (q == NULL) {
        return;
    }
    if (fx_part_begin(p->c, &part, "horos party shadow", pl_mon_key(q, 0), (int)left, (int)PL_TOP, (int)(p->x - left), (int)floor_y + 6 - (int)PL_TOP)) {
        pl_mon_shadow(p->c, q, x, floor_y, room);
        fx_part_end(p->c, &part);
    }
    /* the words last: a wide Pokemon reaches behind them, never over them */
    pl_mon(p->c, q, x, floor_y, room, m->cur_age);
    if (fx_part_begin(p->c, &part, "horos party facts", fx_key_text(fx_key_text(fx_key(pl_mon_key(q, 0), v, sizeof v), m->held), m->next), 0, 0, (int)far_x + 4, m->in.h)) {
        draw_facts(p, q, left);
        draw_exp(p, q, left);
        fx_part_end(p->c, &part);
    }
}

static void draw_words(const Page *p)
{
    const UiPartyPage *m = p->m;
    const float left = (float)m->in.safe_l + 13.5f;
    PlWords words;
    float y;

    pl_words(p->c, &m->said, m->prompt, p->x + pl_off(&p->line, p->foot - 24.0f) - 12.0f - left, &words);
    if (words.n == 0) {
        return;
    }
    y = p->foot - pl_words_h(&words);
    pl_slab(p->c, p->s, &p->line, p->x, y, p->foot, 0, 0);
    pl_words_draw(p->c, p->s, &words, left, y);
    if (words.said != NULL && words.said->more) {
        pl_arrow(p->c, p->x + pl_off(&p->line, p->foot - 9.0f) - 15.0f, p->foot - 9.0f, 1.0f, 3.75f, p->s->accent);
    }
}

static void draw_page(EidosUiCtx *c, UiPartyPage *m)
{
    const Page p = page_at(c, m);
    int i;

    m->column = UI_PARTY_DOWN;
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->act.panel = m->panel;
    m->act.up = m->act.down = m->confirm.spot = m->cancel.spot = k_nowhere;
    for (i = 0; i < PLACES; i++) {
        m->place[i].mon.spot = k_nowhere;
    }
    memset(m->act.spot, 0, sizeof m->act.spot);
    draw_detail(&p);
    if (p.menu > 0) {
        draw_menu(&p);
    } else {
        draw_places(&p);
    }
    if (m->confirm.shown || m->cancel.shown) {
        draw_buttons(&p);
    }
    draw_words(&p);
    pl_seam(c, p.s, &p.line, p.x, PL_TOP, p.foot, 1);
    pl_top_bar(c, p.s, &m->in);
    if (m->item.id != 0 || m->item.move.there) {
        pl_bar_thing(c, p.s, &m->in, m->item.name[0] != '\0' ? m->item.name : m->item.move.name, m->item.icon);
    }
    (void)pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    pl_hints_button(c, &m->in, &m->hints, &m->leave);
}

void ho_party(EidosUiCtx *c, UiPartyPage *m)
{
    draw_page(c, m);
    pl_party_ahead(c, m, draw_page);
}
