/*
 * games/bw2/themes/achroma/together.c -- the title's Multiplayer screen: the
 * player stands on the black, what can be chosen lies on the paper, and what
 * the chosen thing does is said on the strip.  In an upright window the
 * player stands over the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define RGB       AC_ORANGE
#define BAND      150.0f        /* the player's room over the paper, in an upright window */
#define GAP       11.0f         /* a card begins this far from the paper's edge */
#define HERE_RGB  0x30C860u
#define WRONG_RGB 0xF86060u

typedef struct Page {
    EidosUiCtx *c;
    const UiPageIn *in;
    AcSheet s;
    int light, upright;
    float top;                  /* the strip's upper edge */
    float first;                /* where the paper's first row can begin */
    float right;                /* the cards' right end */
} Page;

static const UiSpot k_nowhere;

/* The ground; share: the black side's part of the width on the strip's edge. */
static Page page_begin(EidosUiCtx *c, const UiPageIn *in, float share, const char *name)
{
    Page p;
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
        p.first = (float)AC_BAR_H(in->large_bars) + 10.0f;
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
static float left_of(const Page *p, float row)
{
    return p->upright ? (float)p->in->safe_l - 5.0f : ac_edge(&p->s, row);
}

static void page_end(const Page *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel)
{
    ac_page_all(p->in, panel);
    ac_page_top(p->c, p->in, top, RGB, RGB);
    ac_hints(p->c, p->in, hints, RGB, p->light);
}

static void told(const Page *p, const char *words, int wrong)
{
    const AcPara q = { NULL, (float)p->in->safe_l + 16.0f, p->top + 9.0f, p->right - 10.0f, (float)AC_SAY_LINE, 2, 4, 0,
                       wrong ? (p->light ? 0xC02020u : 0xF87070u) : AC_WHITE, p->light };

    if (words[0] != '\0') {
        (void)ac_para(p->c, &q, words);
    }
}

/* The player with the name on a tag, the field's figure walking in front. */
static void person(const Page *p, const UiImage *figure, const UiImage *walker, const char *name)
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

typedef struct Card {
    float x0, x1, y, h;         /* its ends on its middle row */
    u32 rgb;
    int chosen, off, upright1;
} Card;

static UiSpot card(const Page *p, const Card *q)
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
    ac_card(p->c, &k, &ac_paper);
    s.r.x = (int)(q->x0 + half);
    s.r.y = (int)q->y;
    s.r.w = (int)(q->x1 - q->x0 - (q->upright1 ? half : 0.0f));
    s.r.h = (int)q->h;
    s.lean_l = AC_LEAN;
    s.lean_r = q->upright1 ? 0.0f : AC_LEAN;
    return s;
}

/* A line on a card, its middle on row `mid`, no wider than `room`. */
static float on_card(const Page *p, const Card *q, float x, float mid, const char *t, u32 rgb, float room, int thirds)
{
    thirds = ac_size_for(p->c, t, room, thirds);
    return ac_text(p->c, x, mid - (thirds == 4 ? 9.0f : 7.0f), t, q->off ? 0x909090u : rgb, p->light && !q->chosen, UI_FONT_LARGE, thirds);
}

/* A card over the paper from its edge to the right end. */
static Card row_card(const Page *p, float y, float h, float right, int chosen)
{
    const Card q = { left_of(p, y + h / 2.0f) + GAP, right, y, h, RGB, chosen, 0, 1 };

    return q;
}

static void middle_word(const Page *p, const Card *q, const char *t)
{
    const float room = q->x1 - q->x0 - 26.0f;
    const int thirds = ac_size_for(p->c, t, room, 4);

    (void)on_card(p, q, q->x0 + 4.0f + (q->x1 - q->x0 - fx_text_w(p->c, t, UI_FONT_LARGE, thirds)) / 2.0f, q->y + q->h / 2.0f, t, AC_WHITE, room, thirds);
}

static UiSpot rail(const Page *p, float y, float h, int first, int seen, int total)
{
    const float x = p->right - 3.0f;
    UiSpot s = { { 0, (int)y, p->in->w, (int)h }, 0.0f, 0.0f, 0 };

    if (total > seen) {
        ac_box(p->c, (int)x, (int)y, 4, (int)h, p->light ? 0xA0A098u : 0x808080u);
        ac_box(p->c, (int)x, (int)(y + h * (float)first / (float)total), 4, ui_max(8, (int)(h * (float)seen / (float)total)), RGB);
    }
    s.r.x = (int)left_of(p, y + h);
    s.r.w = p->in->w - s.r.x;
    return s;
}

/* ---- the ways to play, and the player's games ---- */

static const char *way_words(const UiTogetherPage *m, char *t, size_t n)
{
    if (m->notice[0] != '\0') {
        return m->notice;
    }
    if (m->cur_act >= 0 && m->cur_act < m->n_act) {
        const UiTogetherAct *a = &m->act[m->cur_act];

        snprintf(t, n, a->foot[0] != '\0' ? "%s %s." : "%s", a->line, a->foot);
        return t;
    }
    return m->cur_game >= 0 && m->cur_game < m->n ? m->game[m->cur_game].line : "";
}

static void draw_game(const Page *p, UiTogetherGame *g, float y, float h, float right, int chosen)
{
    Card q = row_card(p, y, h, right, chosen);
    const float badge = fx_text_w(p->c, g->badge, UI_FONT_LARGE, 3), room = q.x1 - q.x0 - 34.0f - badge;

    q.rgb = g->rgb;
    q.off = !g->on;
    g->spot = card(p, &q);
    (void)on_card(p, &q, q.x0 + 18.0f, y + 11.0f, g->title, AC_WHITE, room, 4);
    (void)on_card(p, &q, q.x0 + 14.0f, y + h - 8.0f, g->line, chosen ? 0xE0E8F0u : 0xB0B8C0u, q.x1 - q.x0 - 26.0f, 3);
    (void)on_card(p, &q, q.x1 - 10.0f - badge, y + 11.0f, g->badge, g->rgb, badge + 2.0f, 3);
}

void ac_together(EidosUiCtx *c, UiTogetherPage *m)
{
    Page p = page_begin(c, &m->in, 0.30f, "together");
    const float row = 34.0f, step = 29.0f;
    float y, ways_y, right;
    char t[256];
    int i, ways = 0, k = 0;

    for (i = 0; i < m->n_act; i++) {
        m->act[i].spot = k_nowhere;
        ways += m->act[i].kind != UI_TOGETHER_BACK;     /* (B goes back) */
    }
    for (i = 0; i < UI_TOGETHER_GAMES; i++) {
        m->game[i].spot = k_nowhere;
    }
    m->code_spot = k_nowhere;
    person(&p, m->figure, m->walker, m->me);
    ways_y = p.top - 8.0f - step * (float)((ways + 1) / 2);
    y = p.first;
    ac_ink_in(c, left_of(&p, y) + 16.0f, y - 6.0f, m->games_label, ac_on_light(RGB), 4);
    y += 13.0f;
    m->seen = ui_clamp((int)((ways_y - 5.0f - y) / row), 1, UI_TOGETHER_GAMES);
    right = p.right - (m->total > m->seen ? 8.0f : 0.0f);
    for (i = 0; i < m->seen && i < m->n; i++) {
        draw_game(&p, &m->game[i], y + row * (float)i, row - 3.0f, right, i == m->cur_game);
    }
    if (m->total == 0) {
        ac_ink_in(c, left_of(&p, y + 14.0f) + 24.0f, y + 6.0f, m->none, 0x707068u, 4);
    }
    m->list = rail(&p, y, row * (float)m->seen - 3.0f, m->first, m->seen, m->total);
    for (i = 0; i < m->n_act; i++) {
        UiTogetherAct *a = &m->act[i];
        const float at = ways_y + step * (float)(k / 2), left = left_of(&p, at + 13.0f) + GAP, half = (p.right - left - 5.0f) / 2.0f;
        const int second = k % 2;
        Card q = { left + (float)second * (half + 5.0f), second ? p.right : left + half, at, step - 4.0f, RGB, i == m->cur_act, !a->on, second };

        if (a->kind == UI_TOGETHER_BACK) {
            continue;
        }
        if (!second && k == ways - 1) {
            q.x1 = p.right;             /* the last one alone in its row */
            q.upright1 = 1;
        }
        a->spot = card(&p, &q);
        middle_word(&p, &q, a->label);
        k++;
    }
    told(&p, way_words(m, t, sizeof t), 0);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the player's look ---- */

static void draw_look_row(const Page *p, UiLookRow *r, float y, float h, float names, int chosen)
{
    const Card q = row_card(p, y, h, p->right, chosen);
    const float mid = y + h / 2.0f, x = q.x0 + names, room = q.x1 - 8.0f - x, dx = fminf(16.0f, room / (float)ui_max(r->n, 1));
    int j;

    memset(r->shades, 0, sizeof r->shades);
    r->spot = card(p, &q);
    (void)on_card(p, &q, q.x0 + 16.0f, mid, r->label, 0x80D8D0u, names - 22.0f, 4);
    if (r->n == 0) {
        const int thirds = ac_size_for(p->c, r->value, room, 4);

        (void)on_card(p, &q, q.x1 - 10.0f - fx_text_w(p->c, r->value, UI_FONT_LARGE, thirds), mid, r->value, AC_WHITE, room, thirds);
        return;
    }
    for (j = 0; j < r->n && j < UI_LOOK_SHADES; j++) {
        const int on = j == r->chosen;
        const float bar = on ? h - 8.0f : h - 14.0f, at = x + dx * (float)j;

        ac_slab(p->c, at - 1.0f, mid - bar / 2.0f - 1.0f, dx - 1.0f, bar + 2.0f, on ? AC_WHITE : AC_BLACK);
        ac_slab(p->c, at + 0.4f, mid - bar / 2.0f + (on ? 0.6f : 0.0f), dx - 3.6f, on ? bar - 1.2f : bar, r->shade[j]);
        r->shades[j].r = (EidosUiRect){ (int)(at + bar / 2.0f * AC_LEAN), (int)y, (int)ceilf(dx), (int)h };
        r->shades[j].lean_l = r->shades[j].lean_r = AC_LEAN;
    }
}

void ac_look(EidosUiCtx *c, UiLookPage *m)
{
    Page p = page_begin(c, &m->in, 0.33f, "look");
    const float step = fminf(38.0f, (p.top - 6.0f - p.first) / (float)(m->n_row + 1));
    float names = 0.0f;
    char t[200];
    Card q;
    int i;

    for (i = 0; i < m->n_row; i++) {
        names = fmaxf(names, fx_text_w(c, m->row[i].label, UI_FONT_LARGE, 4));
    }
    names = fminf(names, (p.right - left_of(&p, p.first)) * 0.30f) + 26.0f;
    person(&p, m->figure, m->walker, m->me);
    for (i = 0; i < m->n_row; i++) {
        draw_look_row(&p, &m->row[i], p.first + step * (float)i, step - 4.0f, names, i == m->cur);
    }
    q = row_card(&p, p.first + step * (float)m->n_row, step - 4.0f, p.right, m->cur == UI_LOOK_DONE);
    m->done_spot = card(&p, &q);
    middle_word(&p, &q, m->done);
    if (m->notice[0] != '\0') {
        told(&p, m->notice, 0);
    } else if (m->cur >= UI_LOOK_COLOURS && m->cur < m->n_row) {
        snprintf(t, sizeof t, "%s: %s", m->row[m->cur].label, m->row[m->cur].value);
        told(&p, t, 0);
    } else {
        told(&p, m->others, 0);
    }
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lists before a game ---- */

void ac_play_list(EidosUiCtx *c, UiPlayListPage *m)
{
    Page p = page_begin(c, &m->in, 0.30f, "play list");
    const float row = 40.0f;
    float y = p.first, right;
    int i;

    for (i = 0; i < UI_PLAY_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    person(&p, m->figure, m->walker, "");
    if (m->label[0] != '\0') {
        ac_ink_in(c, left_of(&p, y) + 16.0f, y - 6.0f, m->label, ac_on_light(RGB), ac_size_for(c, m->label, p.right - left_of(&p, y) - 20.0f, 4));
        y += 13.0f;
    }
    m->seen = ui_clamp((int)((p.top - 6.0f - y) / row), 1, UI_PLAY_ROWS);
    right = p.right - (m->total > m->seen ? 8.0f : 0.0f);
    for (i = 0; i < m->n && i < m->seen; i++) {
        UiPlayRow *r = &m->row[i];
        Card q = row_card(&p, y + row * (float)i, row - 4.0f, right, i == m->cur);

        q.rgb = r->strong ? AC_GREEN : RGB;
        r->spot = card(&p, &q);
        if (r->line[0] == '\0') {
            (void)on_card(&p, &q, q.x0 + 18.0f, q.y + q.h / 2.0f, r->title, AC_WHITE, q.x1 - q.x0 - 28.0f, 4);
        } else {
            (void)on_card(&p, &q, q.x0 + 19.0f, q.y + 12.0f, r->title, AC_WHITE, q.x1 - q.x0 - 30.0f, 4);
            (void)on_card(&p, &q, q.x0 + 14.0f, q.y + q.h - 9.0f, r->line, q.chosen ? 0xE0E8F0u : 0xB0B8C0u, q.x1 - q.x0 - 26.0f, 3);
        }
    }
    m->list = rail(&p, y, row * (float)m->seen - 4.0f, m->first, m->seen, m->total);
    told(&p, m->notice[0] != '\0' ? m->notice : m->error[0] != '\0' ? m->error : m->how, m->error[0] != '\0');
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- a mod's options, a world to join, a room ---- */

static void draw_option(const Page *p, UiPlayOption *o, float y, float h, float right, int chosen)
{
    Card q = row_card(p, y, h, right, chosen);
    const float mid = y + h / 2.0f, room = (q.x1 - q.x0 - 60.0f) / 2.0f;
    const int steps = o->kind == UI_PLAY_OPTION_VALUE, thirds = ac_size_for(p->c, o->value, room, 4);
    const float w = fx_text_w(p->c, o->value, UI_FONT_LARGE, thirds), end = q.x1 - (steps ? 24.0f : 10.0f);

    q.off = o->kind == UI_PLAY_OPTION_INFO;
    o->spot = card(p, &q);
    o->less = o->more = k_nowhere;
    (void)on_card(p, &q, q.x0 + 16.0f, mid, o->label, 0x80D8D0u, q.x1 - q.x0 - 60.0f - w, 4);
    (void)on_card(p, &q, end - w, mid, o->value, AC_WHITE, room, thirds);
    if (steps) {
        const u32 v = chosen ? AC_WHITE : 0x909090u;

        ac_arrow(p->c, end - w - 11.0f, mid, 4.0f, 2, v);
        ac_arrow(p->c, end + 11.0f, mid, 4.0f, 3, v);
        o->less.r = (EidosUiRect){ (int)(end - w - 22.0f), (int)y, 20, (int)h };
        o->more.r = (EidosUiRect){ (int)(end + 2.0f), (int)y, 20, (int)h };
    }
}

void ac_play_options(EidosUiCtx *c, UiPlayOptionsPage *m)
{
    Page p = page_begin(c, &m->in, 0.20f, "play options");
    const float row = 30.0f, go_y = p.top - 40.0f;
    float y = p.first + 13.0f, right;
    int i;

    for (i = 0; i < UI_PLAY_OPTIONS; i++) {
        m->row[i].spot = m->row[i].less = m->row[i].more = k_nowhere;
    }
    ac_ink_in(c, left_of(&p, p.first) + 16.0f, p.first - 6.0f, m->label, ac_on_light(RGB), 4);
    m->seen = ui_clamp((int)((go_y - 4.0f - y) / row), 2, UI_PLAY_OPTIONS);
    right = p.right - (m->total > m->seen ? 8.0f : 0.0f);
    for (i = 0; i < m->n && i < m->seen; i++) {
        draw_option(&p, &m->row[i], y + row * (float)i, row - 3.0f, right, i == m->cur);
    }
    if (m->empty[0] != '\0') {
        ac_ink_in(c, left_of(&p, y + 14.0f) + 24.0f, y + 6.0f, m->empty, 0x707068u, 4);
    }
    m->list = rail(&p, y, row * (float)m->seen - 3.0f, m->first, m->seen, m->total);
    m->go.spot = k_nowhere;
    if (m->go.label[0] != '\0') {
        Card q = row_card(&p, go_y, 32.0f, p.right, m->go_cur);

        q.rgb = AC_GREEN;
        q.off = !m->go.on;
        m->go.spot = card(&p, &q);
        middle_word(&p, &q, m->go.label);
    }
    told(&p, m->notice[0] != '\0' ? m->notice : m->go_cur && m->go.value[0] != '\0' ? m->go.value : m->help[0] != '\0' ? m->help : m->how, 0);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the code is being joined ---- */

void ac_joining(EidosUiCtx *c, UiJoiningPage *m)
{
    Page p = page_begin(c, &m->in, 0.36f, "joining");
    const float y = p.upright ? p.first + 40.0f : p.top * 0.45f, x = left_of(&p, y) + 22.0f;

    person(&p, m->figure, m->walker, "");
    ac_ink(c, &ac_paper, x, y, m->words, UI_FONT_LARGE, ac_size_for(c, m->words, p.right - x, 6));
    told(&p, m->notice, 0);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lobby ---- */

static void draw_players(const Page *p, const UiLobbyPage *m)
{
    const float x0 = (float)p->in->safe_l + 8.0f, y0 = (float)AC_BAR_H(p->in->large_bars) + 8.0f;
    const float y1 = p->upright ? p->s.y - 8.0f : p->top - 6.0f, wide = (p->upright ? p->right : ac_edge(&p->s, y1 - 40.0f)) - x0 - 4.0f;
    const int all = ui_max(m->n, 4), cols = ui_clamp((int)(wide / 74.0f), 2, all), rows = (all + cols - 1) / cols;
    const float w = wide / (float)cols, h = fminf((y1 - y0) / (float)rows, 84.0f);
    const int thirds = h > 66.0f ? 5 : h > 46.0f ? 3 : 2;
    int i;

    for (i = 0; i < all; i++) {
        /* a row further up begins further right, as the paper's edge does */
        const float y = y0 + h * (float)(i / cols), x = x0 + w * (float)(i % cols), dot = fx_dot(p->c, thirds);
        const UiLobbyPlayer *q = i < m->n ? &m->player[i] : NULL;
        const char *name = q != NULL ? q->name : m->open;
        const int wrong = q != NULL && q->state != UI_PLAYER_HERE;
        const int size = ac_size_for(p->c, name, w - 4.0f, 3);
        const float at = x + (w - fx_text_w(p->c, name, UI_FONT_LARGE, size)) / 2.0f, foot = y + h - (wrong && h > 60.0f ? 26.0f : 14.0f);

        if (q != NULL && q->figure != NULL) {
            fx_image(p->c, floorf(x + (w - 32.0f * dot) / 2.0f), floorf(foot - 32.0f * dot), q->figure, thirds, wrong ? 120 : 255, 0, 0);
        } else {
            ac_slab(p->c, x + w / 2.0f - 13.0f, foot - 7.0f, 22.0f, 5.0f, p->light ? 0xA0A8A0u : 0x404848u);
        }
        ac_text(p->c, at, foot, name, q == NULL ? 0x909890u : AC_WHITE, p->light, UI_FONT_LARGE, size);
        if (wrong && h > 60.0f) {
            const int s = ac_size_for(p->c, q->state_word, w - 4.0f, 3);

            ac_text(p->c, x + (w - fx_text_w(p->c, q->state_word, UI_FONT_LARGE, s)) / 2.0f, foot + 12.0f, q->state_word, WRONG_RGB, 0, UI_FONT_LARGE, s);
        }
    }
}

/* The code large on a card, COPY beside it. */
static float draw_code(const Page *p, UiLobbyPage *m, float y)
{
    const float h = 36.0f, copy = m->copy.shown ? fmaxf(56.0f, fx_text_w(p->c, m->copy.label, UI_FONT_LARGE, 3) + 28.0f) : 0.0f;
    Card q = row_card(p, y, h, p->right - (copy > 0.0f ? copy + 5.0f : 0.0f), 0);
    const float label = fx_text_w(p->c, m->code_label, UI_FONT_LARGE, 3);

    q.upright1 = copy <= 0.0f;
    (void)card(p, &q);
    (void)on_card(p, &q, q.x0 + 16.0f, y + h / 2.0f, m->code_label, 0x80D8D0u, label + 2.0f, 3);
    {
        const int thirds = ac_size_for(p->c, m->code, q.x1 - q.x0 - label - 36.0f, 6);

        ac_text(p->c, q.x1 - 12.0f - fx_text_w(p->c, m->code, UI_FONT_LARGE, thirds), y + h / 2.0f - 2.2f * (float)thirds, m->code, AC_WHITE, p->light,
                UI_FONT_LARGE, thirds);
    }
    m->copy.spot = k_nowhere;
    if (copy > 0.0f) {
        const Card b = { q.x1 + 5.0f, p->right, y, h, RGB, m->copy.lit, m->copy.off, 1 };

        m->copy.spot = card(p, &b);
        middle_word(p, &b, m->copy.label);
    }
    return y + h + 5.0f;
}

void ac_lobby(EidosUiCtx *c, UiLobbyPage *m)
{
    Page p = page_begin(c, &m->in, 0.44f, "lobby");
    const float row = 24.0f, start_y = m->start.shown ? p.top - 40.0f : p.top - 4.0f;
    float y = p.first - 4.0f, right;
    int i;

    for (i = 0; i < UI_LOBBY_RULES; i++) {
        m->rule[i].spot = k_nowhere;
    }
    draw_players(&p, m);
    y = draw_code(&p, m, y);
    for (i = 0; i < UI_LOBBY_CHECKS && m->host; i++) {
        const float x = left_of(&p, y + 8.0f) + 18.0f;

        if (m->check[i].what == NULL || m->check[i].what[0] == '\0') {
            continue;
        }
        ac_slab(c, x, y + 3.0f, 9.0f, 9.0f, AC_BLACK);
        ac_slab(c, x + 1.4f, y + 4.2f, 6.4f, 6.6f, m->check[i].ok ? HERE_RGB : 0xD04040u);
        ac_ink_in(c, x + 18.0f, y, m->check[i].what, m->check[i].ok ? 0x303030u : 0xA02020u, ac_size_for(c, m->check[i].what, p.right - x - 22.0f, 3));
        y += 14.0f;
    }
    y += 6.0f;
    ac_ink_in(c, left_of(&p, y + 6.0f) + 16.0f, y, m->rules_label, ac_on_light(RGB), 3);
    y += 14.0f;
    m->seen = ui_clamp((int)((start_y - 4.0f - y) / row), 1, UI_LOBBY_RULES);
    right = p.right - (m->total > m->seen ? 8.0f : 0.0f);
    for (i = 0; i < m->n_rule && i < m->seen; i++) {
        UiLobbyRule *r = &m->rule[i];
        const Card q = row_card(&p, y + row * (float)i, row - 3.0f, right, r->cur);
        const float w = fx_text_w(c, r->value, UI_FONT_LARGE, 3);

        r->spot = card(&p, &q);
        (void)on_card(&p, &q, q.x0 + 15.0f, q.y + q.h / 2.0f, r->label, r->value[0] != '\0' ? 0x80D8D0u : AC_WHITE, q.x1 - q.x0 - 36.0f - w, 3);
        (void)on_card(&p, &q, q.x1 - 10.0f - w, q.y + q.h / 2.0f, r->value, AC_WHITE, w + 2.0f, 3);
    }
    if (m->total == 0) {
        const AcPara q = { &p.s, 20.0f, y, p.right, 13.0f, 3, 3, 1, 0x606058u, 0 };
        const AcPara flat = { NULL, left_of(&p, y) + 20.0f, y, p.right, 13.0f, 3, 3, 1, 0x606058u, 0 };

        (void)ac_para(c, p.upright ? &flat : &q, m->no_rules);
    }
    m->list = rail(&p, y, row * (float)m->seen - 3.0f, m->first, m->seen, m->total);
    m->start.spot = k_nowhere;
    if (m->start.shown) {
        Card q = row_card(&p, start_y, 32.0f, p.right, m->start.lit);

        q.rgb = AC_GREEN;
        q.off = m->start.off;
        m->start.spot = card(&p, &q);
        middle_word(&p, &q, m->start.label);
    }
    if (m->say.words[0] == '\0') {
        told(&p, m->notice[0] != '\0' ? m->notice : m->words, m->notice[0] == '\0' && m->words_wrong);
    }
    page_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.words[0] != '\0') {
        ac_say(c, &m->in, &m->say, RGB);
        ac_hints(c, &m->in, &m->hints, RGB, p.light);
    }
}
