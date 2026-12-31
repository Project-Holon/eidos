/*
 * games/bw2/themes/plasma/together.c -- the title's Multiplayer screen: the
 * player on a coloured field at the left with what the chosen thing does
 * under it, everything that can be chosen in rows at the right of the
 * page's line.  In an upright window the player stands over the rows.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "aside.h"
#include "ui_lang.h"

/* ---- the ways to play, and the player's games ---- */

void pl_together(EidosUiCtx *c, int leans, UiTogetherPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.34f);
    const float game_h = 36.0f, way_h = 28.0f;
    float y, ways_y;
    char t[256];
    const char *said = m->notice;
    int i, ways = 0, k = 0;

    for (i = 0; i < m->n_act; i++) {
        m->act[i].spot = pl_aside_nowhere;
        ways += m->act[i].kind != UI_TOGETHER_BACK;     /* (B goes back) */
    }
    for (i = 0; i < UI_TOGETHER_GAMES; i++) {
        m->game[i].spot = pl_aside_nowhere;
    }
    m->code_spot = pl_aside_nowhere;
    if (said[0] == '\0' && m->cur_act >= 0 && m->cur_act < m->n_act) {
        const UiTogetherAct *a = &m->act[m->cur_act];

        snprintf(t, sizeof t, a->foot[0] != '\0' ? "%s %s." : "%s", a->line, a->foot);
        said = t;
    } else if (said[0] == '\0' && m->cur_game >= 0 && m->cur_game < m->n) {
        said = m->game[m->cur_game].line;
    }
    pl_aside_left_side(&p, m->figure, m->walker, m->me, said, 0);
    ways_y = p.foot - way_h * (float)((ways + 1) / 2);
    y = pl_aside_head(&p, p.top, m->games_label);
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
        g->spot = pl_aside_row(&p, p.x, 0.0f, at, at + game_h, chosen, !g->on, g->rgb);
        pl_aside_words(&p, pl_aside_words_at(&p, a), a, g->title, chosen, !g->on, p.right - badge - 10.0f - pl_aside_words_at(&p, a), 4);
        pl_aside_words_right(&p, p.right, a, g->badge, chosen ? pl_row_ink(p.s, 1) : g->rgb, chosen, badge + 2.0f, 3);
        pl_aside_words(&p, pl_aside_words_at(&p, b), b, g->line, chosen, !chosen, p.right - pl_aside_words_at(&p, b), 3);
    }
    pl_aside_rest(&p, y + game_h * (float)i);
    if (m->total == 0) {
        pl_aside_words(&p, pl_aside_words_at(&p, y + 18.0f), y + 18.0f, m->none, 0, 1, p.right - pl_aside_words_at(&p, y + 18.0f), 4);
    }
    m->list = pl_aside_rail(&p, y, game_h * (float)m->seen, m->first, m->seen, m->total);
    for (i = 0; i < m->n_act; i++) {
        UiTogetherAct *a = &m->act[i];
        const float at = ways_y + way_h * (float)(k / 2), mid = at + way_h / 2.0f, off = pl_off(&p.line, mid);
        const float from = fmaxf(p.x, p.upright ? -off : p.x), half = ((float)m->in.w - from - off) / 2.0f;
        const int chosen = i == m->cur_act, second = k % 2, alone = !second && k == ways - 1;

        if (a->kind == UI_TOGETHER_BACK) {
            continue;
        }
        a->spot = pl_aside_row(&p, second ? from + half : p.x, second || alone ? 0.0f : from + half, at, at + way_h, chosen, !a->on, GREEN);
        pl_aside_middle_word(&p, from + off + (second ? half : 0.0f) + 8.0f, alone ? p.right : from + off + half * (second ? 2.0f : 1.0f) - 6.0f, mid, a->label,
                    chosen, !a->on);
        k++;
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the player's look ---- */

void pl_look(EidosUiCtx *c, int leans, UiLookPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.36f);
    const float h = (p.foot - p.top) / (float)(m->n_row + 1);
    float names = 0.0f, y = p.top + h * (float)m->n_row;
    char t[200];
    int i, j;

    snprintf(t, sizeof t, "%s", m->notice[0] != '\0' ? m->notice : m->others);
    if (m->notice[0] == '\0' && m->cur >= UI_LOOK_COLOURS && m->cur < m->n_row) {
        snprintf(t, sizeof t, "%s\n%s", m->row[m->cur].label, m->row[m->cur].value);
    }
    pl_aside_left_side(&p, m->figure, m->walker, m->me, t, 0);
    for (i = 0; i < m->n_row; i++) {
        names = fmaxf(names, fx_text_w(c, m->row[i].label, UI_FONT_LARGE, 4));
    }
    names = fminf(names, (p.right - pl_aside_words_at(&p, p.top)) * 0.42f);
    for (i = 0; i < m->n_row; i++) {
        UiLookRow *r = &m->row[i];
        const float at = p.top + h * (float)i, mid = at + h / 2.0f, x = pl_aside_words_at(&p, mid);
        const int chosen = i == m->cur;
        /* the colours stand in columns: from the place the row that is furthest right needs */
        const float from = x + names + 10.0f, dx = fminf(15.0f, (p.right - from) / (float)ui_max(r->n, 1));

        memset(r->shades, 0, sizeof r->shades);
        r->spot = pl_aside_row(&p, p.x, 0.0f, at, at + h, chosen, 0, RGB);
        pl_aside_words(&p, x, mid, r->label, chosen, 0, names + 2.0f, 4);
        if (r->n == 0) {
            pl_aside_words_right(&p, p.right, mid, r->value, pl_row_ink(p.s, chosen), chosen, p.right - from, 4);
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
    m->done_spot = pl_aside_row(&p, p.x, 0.0f, y, p.foot, m->cur == UI_LOOK_DONE, 0, GREEN);
    pl_aside_middle_word(&p, pl_aside_words_at(&p, y + h / 2.0f), p.right, y + h / 2.0f, m->done, m->cur == UI_LOOK_DONE, 0);
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lists before a game ---- */

void pl_play_list(EidosUiCtx *c, int leans, UiPlayListPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.38f);
    const float h = 42.0f;
    float y = p.top;
    int i;

    for (i = 0; i < UI_PLAY_ROWS; i++) {
        m->row[i].spot = pl_aside_nowhere;
    }
    pl_aside_left_side(&p, m->figure, m->walker, "", m->notice[0] != '\0' ? m->notice : m->error[0] != '\0' ? m->error : m->how, m->error[0] != '\0');
    if (m->label[0] != '\0') {
        y = pl_aside_head(&p, y, m->label);
    }
    m->seen = ui_clamp((int)((p.foot - y) / h), 1, UI_PLAY_ROWS);
    for (i = 0; i < m->n && i < m->seen; i++) {
        UiPlayRow *r = &m->row[i];
        const float at = y + h * (float)i, a = r->line[0] != '\0' ? at + 14.0f : at + h / 2.0f, b = at + h - 11.0f;
        const int chosen = i == m->cur;

        r->spot = pl_aside_row(&p, p.x, 0.0f, at, at + h, chosen, 0, r->strong ? GREEN : RGB);
        pl_aside_words(&p, pl_aside_words_at(&p, a), a, r->title, chosen, 0, p.right - pl_aside_words_at(&p, a), 4);
        pl_aside_words(&p, pl_aside_words_at(&p, b), b, r->line, chosen, !chosen, p.right - pl_aside_words_at(&p, b), 3);
    }
    pl_aside_rest(&p, y + h * (float)i);
    m->list = pl_aside_rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- a mod's options, a world to join, a room ---- */

void pl_play_options(EidosUiCtx *c, int leans, UiPlayOptionsPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.36f);
    const float h = 30.0f, go_y = p.foot - (m->go.label[0] != '\0' ? 34.0f : 0.0f);
    const float y = pl_aside_head(&p, p.top, m->label);
    int i;

    for (i = 0; i < UI_PLAY_OPTIONS; i++) {
        m->row[i].spot = m->row[i].less = m->row[i].more = pl_aside_nowhere;
    }
    pl_aside_left_side(&p, NULL, NULL, "", m->notice[0] != '\0' ? m->notice : m->go_cur && m->go.value[0] != '\0' ? m->go.value
              : m->help[0] != '\0' ? m->help : m->how, 0);
    m->seen = ui_clamp((int)((go_y - y) / h), 2, UI_PLAY_OPTIONS);
    for (i = 0; i < m->n && i < m->seen; i++) {
        UiPlayOption *o = &m->row[i];
        const float at = y + h * (float)i, mid = at + h / 2.0f, x = pl_aside_words_at(&p, mid);
        const int chosen = i == m->cur, steps = o->kind == UI_PLAY_OPTION_VALUE;
        const int thirds = pl_text_fit(c, o->value, (p.right - x) / 2.0f, 4);
        const float w = fx_text_w(c, o->value, UI_FONT_LARGE, thirds), end = p.right - (steps ? 14.0f : 0.0f);

        o->spot = pl_aside_row(&p, p.x, 0.0f, at, at + h, chosen, o->kind == UI_PLAY_OPTION_INFO, RGB);
        pl_aside_words(&p, x, mid, o->label, chosen, 0, end - w - x - (steps ? 26.0f : 10.0f), 4);
        pl_aside_words_right(&p, end, mid, o->value, pl_row_ink(p.s, chosen), chosen, w + 2.0f, thirds);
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
        pl_aside_words(&p, pl_aside_words_at(&p, y + 18.0f), y + 18.0f, m->empty, 0, 1, p.right - pl_aside_words_at(&p, y + 18.0f), 4);
    }
    m->list = pl_aside_rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    m->go.spot = pl_aside_nowhere;
    if (m->go.label[0] != '\0') {
        const float mid = (go_y + p.foot) / 2.0f;

        m->go.spot = pl_aside_row(&p, p.x, 0.0f, go_y, p.foot, m->go_cur, !m->go.on, GREEN);
        pl_aside_middle_word(&p, pl_aside_words_at(&p, mid), p.right, mid, m->go.label, m->go_cur, !m->go.on);
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the code is being joined ---- */

void pl_joining(EidosUiCtx *c, int leans, UiJoiningPage *m)
{
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.42f);
    const float y = (p.top + p.foot) / 2.0f, x = pl_aside_words_at(&p, y) + 6.0f;

    pl_aside_left_side(&p, m->figure, m->walker, "", m->notice, 0);
    pl_aside_rest(&p, p.top);
    pl_aside_words(&p, x, y, m->words, 0, 0, p.right - x, 6);
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
}

/* ---- the lobby ---- */

static void draw_players(const PlAside *p, const UiLobbyPage *m)
{
    const float x0 = (float)p->in->safe_l + 6.0f, y0 = PL_TOP + 6.0f, y1 = (p->upright ? p->top : p->note) - 6.0f;
    float least, most, wide, w, h;
    int all = ui_max(m->n, 4), cols, rows, thirds, i;

    pl_off_ends(&p->line, y0, y1, &least, &most);
    wide = (p->upright ? (float)p->in->w - 6.0f : p->x + least - 8.0f) - x0;
    cols = ui_clamp((int)(wide / 72.0f), 2, all);
    cols = all <= 4 && cols < 4 ? 2 : cols;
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
    const PlAside p = pl_aside_at(c, leans, &m->in, 0.46f);
    const float code_h = 38.0f, h = 25.0f, start_y = p.foot - 34.0f, mid = p.top + code_h / 2.0f;
    const float copy = m->copy.shown ? fx_text_w(c, m->copy.label, UI_FONT_LARGE, 4) + 26.0f : 0.0f, end = p.right - (copy > 0.0f ? copy + 8.0f : 0.0f);
    float y = p.top + code_h, x = pl_aside_words_at(&p, mid);
    int i;

    for (i = 0; i < UI_LOBBY_RULES; i++) {
        m->rule[i].spot = pl_aside_nowhere;
    }
    pl_aside_left_side(&p, NULL, NULL, "", m->notice[0] != '\0' ? m->notice : m->words, m->notice[0] == '\0' && m->words_wrong);
    draw_players(&p, m);
    /* the code, and COPY in the same row */
    (void)pl_aside_row(&p, p.x, 0.0f, p.top, p.top + code_h, 0, 0, RGB);
    pl_aside_words(&p, x, mid, m->code_label, 0, 1, (end - x) * 0.45f, 3);
    pl_aside_words_right(&p, end, mid, m->code, p.s->ink, 0, (end - x) * 0.55f, 6);
    m->copy.spot = pl_aside_nowhere;
    if (copy > 0.0f) {
        const float x0 = p.right - copy - pl_off(&p.line, mid);

        m->copy.spot = pl_aside_row(&p, x0, 0.0f, p.top, p.top + code_h, m->copy.lit, m->copy.off, RGB);
        pl_aside_middle_word(&p, p.right - copy + 8.0f, p.right + 2.0f, mid, m->copy.label, m->copy.lit, m->copy.off);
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
            const float at = pl_aside_words_at(&p, x);

            if (m->check[i].what == NULL || m->check[i].what[0] == '\0') {
                continue;
            }
            if (m->check[i].ok) {
                pl_tick(c, at + 5.0f, x, GREEN);
            } else {
                pl_ring(c, at + 5.0f, x, 4.5f, 1.8f, WRONG);
            }
            pl_aside_words(&p, at + 16.0f, x, m->check[i].what, 0, 0, p.right - at - 16.0f, 3);
            x += 15.0f;
        }
    }
    y = pl_aside_head(&p, y, m->rules_label);
    m->seen = ui_clamp((int)((start_y - y) / h), 1, UI_LOBBY_RULES);
    for (i = 0; i < m->n_rule && i < m->seen; i++) {
        UiLobbyRule *r = &m->rule[i];
        const float at = y + h * (float)i, row_mid = at + h / 2.0f, w = fx_text_w(c, r->value, UI_FONT_LARGE, 3), from = pl_aside_words_at(&p, row_mid);

        r->spot = pl_aside_row(&p, p.x, 0.0f, at, at + h, r->cur, 0, RGB);
        pl_aside_words(&p, from, row_mid, r->label, r->cur, 0, p.right - w - 10.0f - from, 3);
        pl_aside_words_right(&p, p.right, row_mid, r->value, pl_row_ink(p.s, r->cur), r->cur, w + 2.0f, 3);
    }
    if (y + h * (float)i < start_y) {
        pl_band_row(c, p.s, &p.line, p.x, p.wide, y + h * (float)i, start_y, PL_NONE, 0);
    }
    if (m->total == 0) {
        char line[4][PL_LINE];
        const float room = p.right - fmaxf(pl_aside_words_at(&p, y + 12.0f), pl_aside_words_at(&p, start_y - 6.0f));
        const int n = pl_lines(c, m->no_rules, room, 3, 4, line);

        for (i = 0; i < n && y + 11.0f + 14.0f * (float)i < start_y - 4.0f; i++) {
            const float at = y + 11.0f + 14.0f * (float)i;

            pl_text(c, pl_aside_words_at(&p, at), at, line[i], p.s->dim, pl_row_shadow(p.s, 0), 3);
        }
    }
    m->list = pl_aside_rail(&p, y, h * (float)m->seen, m->first, m->seen, m->total);
    m->start.spot = pl_aside_nowhere;
    {
        const float at = (start_y + p.foot) / 2.0f, off = pl_off(&p.line, at);
        float from = p.x, side = pl_aside_words_at(&p, at);

        if (m->start.shown) {
            const float cut = side + (p.right - side) * 0.62f;

            m->start.spot = pl_aside_row(&p, p.x, cut - off, start_y, p.foot, m->start.lit, m->start.off, GREEN);
            pl_aside_middle_word(&p, side, cut - 8.0f, at, m->start.label, m->start.lit, m->start.off);
            from = cut - off;
            side = cut + 8.0f;
        }
        m->leave.spot = pl_aside_row(&p, from, 0.0f, start_y, p.foot, m->leave.lit, 0, WRONG);
        pl_aside_middle_word(&p, side, p.right, at, m->leave.label, m->leave.lit, 0);
    }
    pl_aside_end(&p, &m->top, &m->hints, &m->panel);
    if (m->say.words[0] != '\0') {
        pl_say_over(c, shape, &m->in, &m->say, 0.0f, RGB);
        pl_hints(c, &m->in, &m->hints, p.s->accent);
    }
}
