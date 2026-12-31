/*
 * games/bw2/themes/plasma/together.c -- the title's Multiplayer screen: the
 * player on a coloured field at the left with what the chosen thing does
 * under it, everything that can be chosen in rows at the right of the
 * page's line.  In an upright window the player stands over the rows.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"
#include "ui_lang.h"

#define RGB       0x18A8C8u
#define GREEN     0x38B860u
#define WRONG     0xF06060u
#define INSET     18.0f         /* the words, from the line */
#define NOTE_H    66.0f         /* the piece with the words under the player */
#define UP_FIELD  150.0f        /* the player's room in an upright window */

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    const UiPageIn *in;
    PlLine line;
    float x, wide;              /* the line's place; far beyond the canvas's right end */
    float top, foot;            /* the rows' room */
    float note;                 /* the words' piece begins here */
    float right;                /* where a row's words end */
    int upright;
} Page;

static const UiSpot k_nowhere;

static Page page_at(EidosUiCtx *c, int leans, const UiPageIn *in, float share)
{
    Page p;

    p.c = c;
    p.s = pl_set(in->look);
    p.in = in;
    p.upright = in->h > in->w;
    p.foot = (float)(in->h - pl_foot_h(in));
    p.note = p.foot - NOTE_H;
    p.wide = (float)in->w + 220.0f;
    p.right = (float)(in->w - in->safe_r) - 12.0f;
    if (p.upright) {
        p.top = PL_TOP + UP_FIELD;
        p.foot = p.note;
        p.line = pl_line(leans, (p.top + p.foot) / 2.0f);
        p.x = leans ? -110.0f : -12.0f;
    } else {
        p.top = PL_TOP;
        p.line = pl_line(leans, (p.top + p.foot) / 2.0f);
        p.x = (float)in->w * share - (leans ? 0.0f : 24.0f);
    }
    return p;
}

/* The x a row's words begin at. */
static float words_at(const Page *p, float y)
{
    return fmaxf(p->x + pl_off(&p->line, y) + INSET, (float)p->in->safe_l + 14.0f);
}

static void words(const Page *p, float x, float y, const char *t, int chosen, int off, float room, int thirds)
{
    pl_text(p->c, x, y, t, off ? p->s->dim : pl_row_ink(p->s, chosen), pl_row_shadow(p->s, chosen), pl_text_fit(p->c, t, room, thirds));
}

static void words_right(const Page *p, float right, float y, const char *t, u32 rgb, int chosen, float room, int thirds)
{
    pl_text_right(p->c, right, y, t, rgb, pl_row_shadow(p->s, chosen), pl_text_fit(p->c, t, room, thirds));
}

/* A row from the line on; x1 0: to the canvas's right end. */
static UiSpot row(const Page *p, float x0, float x1, float y0, float y1, int chosen, int off, u32 rgb)
{
    UiSpot s;

    if (x1 <= 0.0f) {
        s = pl_band_spot(&p->line, x0, (float)p->in->w - pl_off(&p->line, y0), y0, y1);
        s.lean_r = 0.0f;
        x1 = p->wide;
    } else {
        s = pl_band_spot(&p->line, x0, x1, y0, y1);
    }
    pl_band_row(p->c, p->s, &p->line, x0, x1, y0, y1, chosen ? PL_CHOSEN : off ? PL_NONE : PL_REST, rgb);
    pl_band(p->c, &p->line, x0, x1, y1 - 0.675f, y1 + 0.675f, p->s->dim, 150);
    if (chosen) {
        pl_band_frame(p->c, &p->line, x0 + 3.0f, x1 - 3.0f, y0 + 0.75f, y1 - 0.75f, 2.4f, rgb);
    }
    return s;
}

/* The word that names the rows under it. */
static float head(const Page *p, float y, const char *t)
{
    pl_band_row(p->c, p->s, &p->line, p->x, p->wide, y, y + 18.0f, PL_NONE, 0);
    pl_text(p->c, words_at(p, y + 9.0f), y + 9.0f, t, p->s->accent, pl_row_shadow(p->s, 0), pl_text_fit(p->c, t, p->right - words_at(p, y + 9.0f), 3));
    return y + 18.0f;
}

/* What is left of the rows' room. */
static void rest(const Page *p, float y)
{
    if (y < p->foot) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->wide, y, p->foot, PL_NONE, 0);
    }
}

static UiSpot rail(const Page *p, float y, float h, int first, int seen, int total)
{
    UiSpot s = { { (int)words_at(p, y), (int)y, p->in->w - (int)words_at(p, y), (int)h }, 0.0f, 0.0f, 0 };

    if (total > seen) {
        const float x = p->right + 4.0f, at = y + h * (float)first / (float)total;

        pl_box(p->c, x, y + 2.0f, x + 3.0f, y + h - 2.0f, p->s->edge, 120);
        pl_box(p->c, x, at + 2.0f, x + 3.0f, at + fmaxf(8.0f, h * (float)seen / (float)total) - 2.0f, p->s->accent, 255);
    }
    return s;
}

/* The player on the field, the name over it, and the words under it. */
static void left_side(const Page *p, const UiImage *figure, const UiImage *walker, const char *name, const char *said, int wrong)
{
    const PlType t = pl_field_type(RGB);
    const float left = (float)p->in->safe_l, floor_y = (p->upright ? p->top : p->note) - 14.0f;
    float least, most, end, mid;
    char line[4][PL_LINE];
    int n, i, thirds = 4;

    pl_off_ends(&p->line, p->top, p->foot, &least, &most);
    end = p->upright ? (float)p->in->w : p->x + pl_off(&p->line, floor_y - 40.0f);
    mid = left + (end - left) / 2.0f;
    pl_field(p->c, p->in, &t, floor_y, p->upright ? (float)p->in->w : p->x + most);
    pl_figure(p->c, figure, mid - (walker != NULL ? 12.0f : 0.0f), floor_y, floor_y - PL_TOP - 30.0f);
    if (walker != NULL) {
        fx_image(p->c, floorf(mid + 34.0f), floor_y - 32.0f * fx_dot(p->c, 5) + 6.0f, walker, 5, 255, 0, 0);
    }
    pl_text_lined(p->c, left + 12.0f, PL_TOP + 8.0f, name, PL_PAPER, pl_text_fit(p->c, name, end - left - 24.0f, 5));
    /* the words' piece: to the line, or all across an upright window */
    if (p->upright) {
        const FxPoint q[4] = { { 0.0f, p->note }, { (float)p->in->w, p->note }, { (float)p->in->w, p->note + NOTE_H }, { 0.0f, p->note + NOTE_H } };

        pl_shade(p->c, q, 4, p->s->row_top, p->s->row_low);
        pl_box(p->c, 0.0f, p->note - 0.6f, (float)p->in->w, p->note + 1.5f, p->s->edge, 255);
        end = (float)p->in->w - 14.0f;
    } else {
        pl_slab(p->c, p->s, &p->line, p->x, p->note, p->foot, 0, 0);
        end = p->x + (p->line.leans ? pl_off(&p->line, p->foot) : pl_off(&p->line, p->note)) - 10.0f;
    }
    do {
        n = pl_lines(p->c, said, end - left - 12.0f, thirds, 4, line);
    } while (n * (thirds == 4 ? 18 : 14) > (int)NOTE_H - 6 && --thirds >= 3);
    n = ui_min(n, 4);
    for (i = 0; i < n; i++) {
        const float step = thirds >= 4 ? 18.0f : 14.0f;

        pl_text(p->c, left + 12.0f, p->note + NOTE_H / 2.0f + ((float)i - (float)(n - 1) / 2.0f) * step, line[i], wrong ? WRONG : p->s->ink,
                pl_row_shadow(p->s, 0), ui_max(thirds, 3));
    }
}

static void page_end(const Page *p, const UiPageTop *top, UiPageHints *hints, UiSpot *panel)
{
    if (p->upright) {
        pl_box(p->c, 0.0f, p->top - 1.5f, (float)p->in->w, p->top + 1.5f, p->s->accent, 255);
    } else {
        pl_seam(p->c, p->s, &p->line, p->x, p->top, p->foot, 1);
    }
    pl_top_bar(p->c, p->s, p->in);
    (void)pl_page_head(p->c, p->in, UI_ENTRY_CARD, top->title);
    pl_bar_count(p->c, p->s, p->in, top->right);
    pl_hints(p->c, p->in, hints, p->s->accent);
    *panel = k_nowhere;
    panel->r.w = p->in->w;
    panel->r.h = p->in->h;
}

static void middle_word(const Page *p, float x0, float x1, float y, const char *t, int chosen, int off)
{
    const int thirds = pl_text_fit(p->c, t, x1 - x0 - 8.0f, 4);

    words(p, x0 + (x1 - x0 - fx_text_w(p->c, t, UI_FONT_LARGE, thirds)) / 2.0f, y, t, chosen, off, x1 - x0, thirds);
}

/* ---- the ways to play, and the player's games ---- */

void pl_together(EidosUiCtx *c, int leans, UiTogetherPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.34f);
    const float game_h = 36.0f, way_h = 28.0f;
    float y, ways_y;
    char t[256];
    const char *said = m->notice;
    int i, ways = 0, k = 0;

    for (i = 0; i < m->n_act; i++) {
        m->act[i].spot = k_nowhere;
        ways += m->act[i].kind != UI_TOGETHER_BACK;     /* (B goes back) */
    }
    for (i = 0; i < UI_TOGETHER_GAMES; i++) {
        m->game[i].spot = k_nowhere;
    }
    m->code_spot = k_nowhere;
    if (said[0] == '\0' && m->cur_act >= 0 && m->cur_act < m->n_act) {
        const UiTogetherAct *a = &m->act[m->cur_act];

        snprintf(t, sizeof t, a->foot[0] != '\0' ? "%s %s." : "%s", a->line, a->foot);
        said = t;
    } else if (said[0] == '\0' && m->cur_game >= 0 && m->cur_game < m->n) {
        said = m->game[m->cur_game].line;
    }
    left_side(&p, m->figure, m->walker, m->me, said, 0);
    ways_y = p.foot - way_h * (float)((ways + 1) / 2);
    y = head(&p, p.top, m->games_label);
    m->seen = ui_clamp((int)((ways_y - y) / game_h), 1, UI_TOGETHER_GAMES);
    for (i = 0; i < m->seen; i++) {
        const float at = y + game_h * (float)i, a = at + 12.0f, b = at + game_h - 9.0f;
        const int chosen = i < m->n && i == m->cur_game;
        UiTogetherGame *g = &m->game[i];
        float badge;

        if (i >= m->n) {
            break;
        }
        badge = fx_text_w(c, g->badge, UI_FONT_LARGE, 3);
        g->spot = row(&p, p.x, 0.0f, at, at + game_h, chosen, !g->on, g->rgb);
        words(&p, words_at(&p, a), a, g->title, chosen, !g->on, p.right - badge - 10.0f - words_at(&p, a), 4);
        words_right(&p, p.right, a, g->badge, chosen ? pl_row_ink(p.s, 1) : g->rgb, chosen, badge + 2.0f, 3);
        words(&p, words_at(&p, b), b, g->line, chosen, !chosen, p.right - words_at(&p, b), 3);
    }
    rest(&p, y + game_h * (float)i);
    if (m->total == 0) {
        words(&p, words_at(&p, y + 18.0f), y + 18.0f, m->none, 0, 1, p.right - words_at(&p, y + 18.0f), 4);
    }
    m->list = rail(&p, y, game_h * (float)m->seen, m->first, m->seen, m->total);
    for (i = 0; i < m->n_act; i++) {
        UiTogetherAct *a = &m->act[i];
        const float at = ways_y + way_h * (float)(k / 2), mid = at + way_h / 2.0f, off = pl_off(&p.line, mid);
        const float from = fmaxf(p.x, p.upright ? -off : p.x), half = ((float)m->in.w - from - off) / 2.0f;
        const int chosen = i == m->cur_act, second = k % 2, alone = !second && k == ways - 1;

        if (a->kind == UI_TOGETHER_BACK) {
            continue;
        }
        a->spot = row(&p, second ? from + half : p.x, second || alone ? 0.0f : from + half, at, at + way_h, chosen, !a->on, GREEN);
        middle_word(&p, from + off + (second ? half : 0.0f) + 8.0f, alone ? p.right : from + off + half * (second ? 2.0f : 1.0f) - 6.0f, mid, a->label,
                    chosen, !a->on);
        k++;
    }
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the player's look ---- */

void pl_look(EidosUiCtx *c, int leans, UiLookPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.36f);
    const float h = (p.foot - p.top) / (float)(m->n_row + 1);
    float names = 0.0f, y = p.top + h * (float)m->n_row;
    char t[200];
    int i, j;

    snprintf(t, sizeof t, "%s", m->notice[0] != '\0' ? m->notice : m->others);
    if (m->notice[0] == '\0' && m->cur >= UI_LOOK_COLOURS && m->cur < m->n_row) {
        snprintf(t, sizeof t, "%s\n%s", m->row[m->cur].label, m->row[m->cur].value);
    }
    left_side(&p, m->figure, m->walker, m->me, t, 0);
    for (i = 0; i < m->n_row; i++) {
        names = fmaxf(names, fx_text_w(c, m->row[i].label, UI_FONT_LARGE, 4));
    }
    names = fminf(names, (p.right - words_at(&p, p.top)) * 0.32f);
    for (i = 0; i < m->n_row; i++) {
        UiLookRow *r = &m->row[i];
        const float at = p.top + h * (float)i, mid = at + h / 2.0f, x = words_at(&p, mid);
        const int chosen = i == m->cur;
        /* the colours stand in columns: from the place the row that is furthest right needs */
        const float from = x + names + 10.0f, dx = fminf(15.0f, (p.right - from) / (float)ui_max(r->n, 1));

        memset(r->shades, 0, sizeof r->shades);
        r->spot = row(&p, p.x, 0.0f, at, at + h, chosen, 0, RGB);
        words(&p, x, mid, r->label, chosen, 0, names + 2.0f, 4);
        if (r->n == 0) {
            words_right(&p, p.right, mid, r->value, pl_row_ink(p.s, chosen), chosen, p.right - from, 4);
        }
        for (j = 0; j < r->n && j < UI_LOOK_SHADES; j++) {
            const int on = j == r->chosen;
            const float bar = fminf(on ? h - 8.0f : h - 16.0f, 26.0f), a = from + dx * (float)j;
            const float k = leans ? bar * 0.15f : 0.0f, y0 = mid - bar / 2.0f, y1 = mid + bar / 2.0f;

            pl_lean(c, a + k - 0.9f, a + dx - 1.5f + k + 0.9f, y0 - 0.9f, a - k - 0.9f, a + dx - 1.5f - k + 0.9f, y1 + 0.9f,
                    on ? pl_row_ink(p.s, chosen) : PL_INK, 255);
            pl_lean(c, a + k + (on ? 0.9f : 0.0f), a + dx - 1.5f + k - (on ? 0.9f : 0.0f), y0 + (on ? 0.9f : 0.0f), a - k + (on ? 0.9f : 0.0f),
                    a + dx - 1.5f - k - (on ? 0.9f : 0.0f), y1 - (on ? 0.9f : 0.0f), r->shade[j], 255);
            r->shades[j].r = (EidosUiRect){ (int)a, (int)at, (int)ceilf(dx), (int)h };
        }
    }
    m->done_spot = row(&p, p.x, 0.0f, y, p.foot, m->cur == UI_LOOK_DONE, 0, GREEN);
    middle_word(&p, words_at(&p, y + h / 2.0f), p.right, y + h / 2.0f, m->done, m->cur == UI_LOOK_DONE, 0);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lists before a game ---- */

void pl_play_list(EidosUiCtx *c, int leans, UiPlayListPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.38f);
    const float h = 42.0f;
    float y = p.top;
    int i;

    for (i = 0; i < UI_PLAY_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    left_side(&p, m->figure, m->walker, "", m->notice[0] != '\0' ? m->notice : m->error[0] != '\0' ? m->error : m->how, m->error[0] != '\0');
    if (m->label[0] != '\0') {
        y = head(&p, y, m->label);
    }
    m->seen = ui_clamp((int)((p.foot - y) / h), 1, UI_PLAY_ROWS);
    for (i = 0; i < m->n && i < m->seen; i++) {
        UiPlayRow *r = &m->row[i];
        const float at = y + h * (float)i, a = r->line[0] != '\0' ? at + 14.0f : at + h / 2.0f, b = at + h - 11.0f;
        const int chosen = i == m->cur;

        r->spot = row(&p, p.x, 0.0f, at, at + h, chosen, 0, r->strong ? GREEN : RGB);
        words(&p, words_at(&p, a), a, r->title, chosen, 0, p.right - words_at(&p, a), 4);
        words(&p, words_at(&p, b), b, r->line, chosen, !chosen, p.right - words_at(&p, b), 3);
    }
    rest(&p, y + h * (float)i);
    m->list = rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- a mod's options, a world to join, a room ---- */

void pl_play_options(EidosUiCtx *c, int leans, UiPlayOptionsPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.36f);
    const float h = 30.0f, go_y = p.foot - (m->go.label[0] != '\0' ? 34.0f : 0.0f);
    const float y = head(&p, p.top, m->label);
    int i;

    for (i = 0; i < UI_PLAY_OPTIONS; i++) {
        m->row[i].spot = m->row[i].less = m->row[i].more = k_nowhere;
    }
    left_side(&p, NULL, NULL, "", m->notice[0] != '\0' ? m->notice : m->go_cur && m->go.value[0] != '\0' ? m->go.value
              : m->help[0] != '\0' ? m->help : m->how, 0);
    m->seen = ui_clamp((int)((go_y - y) / h), 2, UI_PLAY_OPTIONS);
    for (i = 0; i < m->n && i < m->seen; i++) {
        UiPlayOption *o = &m->row[i];
        const float at = y + h * (float)i, mid = at + h / 2.0f, x = words_at(&p, mid);
        const int chosen = i == m->cur, steps = o->kind == UI_PLAY_OPTION_VALUE;
        const int thirds = pl_text_fit(c, o->value, (p.right - x) / 2.0f, 4);
        const float w = fx_text_w(c, o->value, UI_FONT_LARGE, thirds), end = p.right - (steps ? 14.0f : 0.0f);

        o->spot = row(&p, p.x, 0.0f, at, at + h, chosen, o->kind == UI_PLAY_OPTION_INFO, RGB);
        words(&p, x, mid, o->label, chosen, 0, end - w - x - (steps ? 26.0f : 10.0f), 4);
        words_right(&p, end, mid, o->value, pl_row_ink(p.s, chosen), chosen, w + 2.0f, thirds);
        if (steps) {
            const FxPoint less[3] = { { end - w - 14.0f, mid }, { end - w - 8.0f, mid - 4.5f }, { end - w - 8.0f, mid + 4.5f } };
            const FxPoint more[3] = { { end + 14.0f, mid }, { end + 8.0f, mid + 4.5f }, { end + 8.0f, mid - 4.5f } };

            pl_fill(c, less, 3, chosen ? RGB : p.s->dim, 255);
            pl_fill(c, more, 3, chosen ? RGB : p.s->dim, 255);
            o->less.r = (EidosUiRect){ (int)(end - w - 22.0f), (int)at, 20, (int)h };
            o->more.r = (EidosUiRect){ (int)(end + 2.0f), (int)at, 20, (int)h };
        }
    }
    if (y + h * (float)i < go_y) {
        pl_band_row(c, p.s, &p.line, p.x, p.wide, y + h * (float)i, go_y, PL_NONE, 0);
    }
    if (m->empty[0] != '\0') {
        words(&p, words_at(&p, y + 18.0f), y + 18.0f, m->empty, 0, 1, p.right - words_at(&p, y + 18.0f), 4);
    }
    m->list = rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    m->go.spot = k_nowhere;
    if (m->go.label[0] != '\0') {
        const float mid = (go_y + p.foot) / 2.0f;

        m->go.spot = row(&p, p.x, 0.0f, go_y, p.foot, m->go_cur, !m->go.on, GREEN);
        middle_word(&p, words_at(&p, mid), p.right, mid, m->go.label, m->go_cur, !m->go.on);
    }
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the code is being joined ---- */

void pl_joining(EidosUiCtx *c, int leans, UiJoiningPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.42f);
    const float y = (p.top + p.foot) / 2.0f, x = words_at(&p, y) + 6.0f;

    left_side(&p, m->figure, m->walker, "", m->notice, 0);
    rest(&p, p.top);
    words(&p, x, y, m->words, 0, 0, p.right - x, 6);
    page_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lobby ---- */

static void draw_players(const Page *p, const UiLobbyPage *m)
{
    const float x0 = (float)p->in->safe_l + 6.0f, y0 = PL_TOP + 6.0f, y1 = (p->upright ? p->top : p->note) - 6.0f;
    float least, most, wide, w, h;
    int all = ui_max(m->n, 4), cols, rows, thirds, i;

    pl_off_ends(&p->line, y0, y1, &least, &most);
    wide = (p->upright ? (float)p->in->w - 6.0f : p->x + least - 8.0f) - x0;
    cols = ui_clamp((int)(wide / 72.0f), 2, all);
    rows = (all + cols - 1) / cols;
    w = wide / (float)cols;
    h = fminf((y1 - y0) / (float)rows, 84.0f);
    thirds = h > 66.0f ? 5 : h > 46.0f ? 3 : 2;
    for (i = 0; i < all; i++) {
        const float y = y0 + h * (float)(i / cols), x = x0 + w * (float)(i % cols), dot = fx_dot(p->c, thirds);
        const UiLobbyPlayer *q = i < m->n ? &m->player[i] : NULL;
        const int wrong = q != NULL && q->state != UI_PLAYER_HERE, two = wrong && h > 60.0f;
        const char *name = q != NULL ? q->name : m->open;
        const int size = pl_text_fit(p->c, name, w - 4.0f, 3);
        const float foot = y + h - (two ? 28.0f : 16.0f);

        if (q != NULL && q->figure != NULL) {
            fx_image(p->c, floorf(x + (w - 32.0f * dot) / 2.0f), floorf(foot - 32.0f * dot), q->figure, thirds, wrong ? 120 : 255, 0, 0);
        } else {
            pl_lean(p->c, x + w / 2.0f - 11.0f, x + w / 2.0f + 14.0f, foot - 7.0f, x + w / 2.0f - 14.0f, x + w / 2.0f + 11.0f, foot - 1.0f, PL_INK, 90);
        }
        pl_text_lined(p->c, x + (w - fx_text_w(p->c, name, UI_FONT_LARGE, size)) / 2.0f, foot + 1.0f, name, q != NULL ? PL_PAPER : PL_STEEL, size);
        if (two) {
            const int s = pl_text_fit(p->c, q->state_word, w - 4.0f, 3);

            pl_text_lined(p->c, x + (w - fx_text_w(p->c, q->state_word, UI_FONT_LARGE, s)) / 2.0f, foot + 14.0f, q->state_word, 0xFFB0A8u, s);
        }
    }
}

void pl_lobby(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiLobbyPage *m)
{
    const Page p = page_at(c, leans, &m->in, 0.46f);
    const float code_h = 38.0f, h = 25.0f, start_y = p.foot - (m->start.shown ? 34.0f : 0.0f), mid = p.top + code_h / 2.0f;
    const float copy = m->copy.shown ? fx_text_w(c, m->copy.label, UI_FONT_LARGE, 4) + 26.0f : 0.0f, end = p.right - (copy > 0.0f ? copy + 8.0f : 0.0f);
    float y = p.top + code_h, x = words_at(&p, mid);
    int i;

    for (i = 0; i < UI_LOBBY_RULES; i++) {
        m->rule[i].spot = k_nowhere;
    }
    left_side(&p, NULL, NULL, "", m->notice[0] != '\0' ? m->notice : m->words, m->notice[0] == '\0' && m->words_wrong);
    draw_players(&p, m);
    /* the code, and COPY in the same row */
    (void)row(&p, p.x, 0.0f, p.top, p.top + code_h, 0, 0, RGB);
    words(&p, x, mid, m->code_label, 0, 1, (end - x) * 0.45f, 3);
    words_right(&p, end, mid, m->code, p.s->ink, 0, (end - x) * 0.55f, 6);
    m->copy.spot = k_nowhere;
    if (copy > 0.0f) {
        const float x0 = p.right - copy - pl_off(&p.line, mid);

        m->copy.spot = row(&p, x0, 0.0f, p.top, p.top + code_h, m->copy.lit, m->copy.off, RGB);
        middle_word(&p, p.right - copy + 8.0f, p.right + 2.0f, mid, m->copy.label, m->copy.lit, m->copy.off);
    }
    if (m->host) {
        const float from = y;

        for (i = 0; i < UI_LOBBY_CHECKS; i++) {
            y += m->check[i].what != NULL && m->check[i].what[0] != '\0' ? 15.0f : 0.0f;
        }
        y += y > from ? 6.0f : 0.0f;
        pl_band_row(c, p.s, &p.line, p.x, p.wide, from, y, PL_NONE, 0);
        x = from + 10.5f;
        for (i = 0; i < UI_LOBBY_CHECKS; i++) {
            const float at = words_at(&p, x);

            if (m->check[i].what == NULL || m->check[i].what[0] == '\0') {
                continue;
            }
            if (m->check[i].ok) {
                pl_tick(c, at + 5.0f, x, GREEN);
            } else {
                pl_ring(c, at + 5.0f, x, 4.5f, 1.8f, WRONG);
            }
            words(&p, at + 16.0f, x, m->check[i].what, 0, 0, p.right - at - 16.0f, 3);
            x += 15.0f;
        }
    }
    y = head(&p, y, m->rules_label);
    m->seen = ui_clamp((int)((start_y - y) / h), 1, UI_LOBBY_RULES);
    for (i = 0; i < m->n_rule && i < m->seen; i++) {
        UiLobbyRule *r = &m->rule[i];
        const float at = y + h * (float)i, row_mid = at + h / 2.0f, w = fx_text_w(c, r->value, UI_FONT_LARGE, 3), from = words_at(&p, row_mid);

        r->spot = row(&p, p.x, 0.0f, at, at + h, r->cur, 0, RGB);
        words(&p, from, row_mid, r->label, r->cur, 0, p.right - w - 10.0f - from, 3);
        words_right(&p, p.right, row_mid, r->value, pl_row_ink(p.s, r->cur), r->cur, w + 2.0f, 3);
    }
    if (y + h * (float)i < start_y) {
        pl_band_row(c, p.s, &p.line, p.x, p.wide, y + h * (float)i, start_y, PL_NONE, 0);
    }
    if (m->total == 0) {
        char line[4][PL_LINE];
        const float room = p.right - fmaxf(words_at(&p, y + 12.0f), words_at(&p, start_y - 6.0f));
        const int n = pl_lines(c, m->no_rules, room, 3, 4, line);

        for (i = 0; i < n && y + 11.0f + 14.0f * (float)i < start_y - 4.0f; i++) {
            const float at = y + 11.0f + 14.0f * (float)i;

            pl_text(c, words_at(&p, at), at, line[i], p.s->dim, pl_row_shadow(p.s, 0), 3);
        }
    }
    m->list = rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    m->start.spot = k_nowhere;
    if (m->start.shown) {
        const float at = (start_y + p.foot) / 2.0f;

        m->start.spot = row(&p, p.x, 0.0f, start_y, p.foot, m->start.lit, m->start.off, GREEN);
        middle_word(&p, words_at(&p, at), p.right, at, m->start.label, m->start.lit, m->start.off);
    }
    page_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.words[0] != '\0') {
        pl_say_over(c, shape, &m->in, &m->say, 0.0f, RGB);
        pl_hints(c, &m->in, &m->hints, p.s->accent);
    }
}
