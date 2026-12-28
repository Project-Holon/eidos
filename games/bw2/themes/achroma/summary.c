/*
 * games/bw2/themes/achroma/summary.c -- the summary: the Pokemon stands on
 * the page over a black strip with who it is; stats, moves and ribbons are
 * folder tabs of the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_X 172.0f
#define SHEET_Y 49.0f
#define STRIP_Y 238.0f
#define FOOT 344.0f             /* the dark panels run on under the key hints */
#define KEY_BLUE 0xA8B8D8u
#define YELLOW 0xF8D840u
#define RIBBON_COLS 6
#define RIBBON_ROWS_SEEN 4

typedef struct Page {
    EidosUiCtx *c;
    UiSummaryPage *m;
    AcSheet s;
    int light;
    float right;                /* where its lines end */
    float dx;                   /* a wider canvas's dots, all left of the paper */
    float up;                   /* the left side stands this much higher: the large bars need the room */
    u32 rgb;
} Page;

static float edge(const Page *p, float y)
{
    return ac_edge(&p->s, y);
}

/* ---- the left side ---- */

/* The game's slanted light behind the Pokemon. */
static void slant_light(EidosUiCtx *c, const UiPageIn *in, float dx)
{
    int y;

    for (y = 0; y < in->h; y++) {
        const float x = (360.0f - (float)y) * AC_LEAN + dx / 2.0f;
        const int from[5] = { (int)floorf(x + 8.0f) + 1, (int)ceilf(x + 18.0f), (int)floorf(x + 118.0f) + 1, (int)ceilf(x + 128.0f), 0 };
        const int sub = fx_sub(c);
        int i, j;

        for (i = 0; i < 3; i++) {
            for (j = 0; j < sub; j++) {
                fx_run_px(c, from[i] * sub, from[i + 1] * sub, y * sub + j, AC_WHITE, i == 1 ? 31 : 15);
            }
        }
    }
}

static void draw_left_ground(const Page *p)
{
    AcSheet s = { 0 };

    ac_grid(p->c, &p->m->in);
    slant_light(p->c, &p->m->in, p->dx);
    s.x = -90.0f;
    s.y = STRIP_Y - p->up;
    s.foot = 360;
    s.light = p->light;
    s.edge = p->light ? AC_WHITE : 0x585858u;
    s.inner = p->light ? 0 : 0x303030u;
    ac_sheet(p->c, &s, &ac_paper);
}

/* The strip's right end, where the paper begins, `d` rows under its first line. */
static float strip_end(const Page *p, float y)
{
    return p->s.x - 10.0f + (FOOT - y) * AC_LEAN;
}

static void draw_who(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiSummaryPage *m = p->m;
    const UiPageMon *q = &m->mon;
    const float x = (float)m->in.safe_l + 14.0f, y = STRIP_Y - p->up + 7.0f, w = p->s.x - 10.0f - x;
    const int brief = m->page == UI_SUM_EGG || m->page == UI_SUM_RIBBONS || m->page == UI_SUM_FORGET;
    const int thirds = ac_size_for(c, q->name, strip_end(p, y + 14.0f) - x - 24.0f, 6);
    float at = floorf(strip_end(p, y + p->up + 40.0f)) - 32.0f;
    char t[32];

    ac_text(c, x, y + (thirds == 6 ? 0.0f : 4.0f), q->name, AC_WHITE, p->light, UI_FONT_LARGE, thirds);
    if (q->egg) {
        ac_text(c, x, y + 31.0f, m->met_place, AC_WHITE, p->light, UI_FONT_LARGE, ac_size_for(c, m->met_place, w, 4));
        return;
    }
    if (q->gender < 2) {
        const UiImage *im = ac_picture(q->gender == 0 ? "sex-male" : "sex-female");

        if (im != NULL) {
            fx_image(c, floorf(x + fx_text_w(c, q->name, UI_FONT_LARGE, thirds) + 6.0f), y + 4.0f, im, 3, 255, 0, 0);
        }
    }
    snprintf(t, sizeof t, ui_tr("Lv.%d"), q->level);
    if (m->page == UI_SUM_FORGET) {
        const AcPara say = { NULL, x, y + 27.0f, strip_end(p, y + 66.0f) + 2.0f, 19.0f, 3, 4, 0, AC_WHITE, p->light };

        ac_text_right(c, strip_end(p, y) - 4.0f, y + 4.0f, t, AC_WHITE, p->light, 4);
        ac_para(c, &say, ui_tr("Which move should be forgotten?"));
        return;
    }
    ac_text(c, x, y + 27.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    if (m->type2 != UI_NO_VALUE) {
        ac_type(c, at, y + 29.0f, m->type2);
        at -= 35.0f;
    }
    ac_type(c, at, y + 29.0f, m->type1);
    if (brief) {
        snprintf(t, sizeof t, m->n_ribbon == 1 ? ui_tr("%d Ribbon") : ui_tr("%d Ribbons"), m->n_ribbon);
        ac_text(c, x, y + 55.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
        return;
    }
    if (m->item.id != 0 && m->item.icon != NULL) {
        fx_image(c, x - 4.0f, y + 45.0f, m->item.icon, 3, 255, 0, 0);
    }
    ac_text(c, m->item.id != 0 ? x + 24.0f : x, y + 51.0f, m->item.id != 0 ? m->item.name : m->no_item, m->item.id != 0 ? AC_WHITE : 0x909090u,
            p->light, UI_FONT_LARGE, 3);
    ac_text(c, x, y + 69.0f, m->next_label, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
    ac_text_right(c, x + w, y + 69.0f, m->next, AC_WHITE, p->light, 3);
    fx_text(c, x, y + 86.0f, ui_tr("EXP"), 0x00B8F0u, 0x101010, UI_FONT_SMALL, 3);
    {
        const float a = x + 22.0f, n = w - 24.0f;

        ac_slab(c, a - 2.0f, y + 86.0f, n + 4.0f, 9.0f, AC_WHITE);
        ac_slab(c, a, y + 87.0f, n, 7.0f, AC_INK);
        if (m->exp_all > 0 && m->exp_now > 0) {
            ac_slab(c, a, y + 87.0f, n * (float)m->exp_now / (float)m->exp_all, 7.0f, 0x00B8F0u);
        }
    }
}

/* ---- STATUS ---- */

#define STAT_ROOM 322.0f        /* a row's width */
#define STAT_BAR 132.0f         /* its bar begins here */

static void stat_bar(EidosUiCtx *c, const UiSummaryPage *m, int i, int top, float x, float y, float w)
{
    const UiSummaryStat *s = &m->stat[i];

    ac_slab(c, x - 2.0f, y - 1.0f, w + 4.0f, 9.0f, AC_BLACK);
    ac_slab(c, x, y, w, 7.0f, 0xB8B8B0u);
    if (s->value <= 0) {
        return;
    }
    if (i == 0) {
        const int full = m->hp * 100 / s->value;
        const float n = fmaxf(2.0f, w * (float)m->hp / (float)s->value);

        if (m->hp > 0) {
            ac_slab(c, x, y, n, 7.0f, full > 50 ? 0x28D050u : full > 20 ? 0xF8B000u : 0xF83040u);
            ac_slab(c, x + 2.5f, y, n, 2.0f, full > 50 ? 0x90F8A8u : full > 20 ? 0xF8E078u : 0xF89098u);
        }
    } else {
        const float n = w * (float)s->value / (float)top, base = s->nature > 0 ? w * (float)s->base / (float)top : n;

        ac_slab(c, x, y, base, 7.0f, 0x3078D0u);
        ac_slab(c, x + 1.8f, y, base, 2.0f, 0x80B8F8u);
        if (s->nature > 0) {
            ac_slab(c, x + base, y, n - base, 7.0f, 0xE83828u);
        } else if (s->nature < 0) {
            ac_slab(c, x + n, y, w * (float)(s->base - s->value) / (float)top, 7.0f, 0x90A8D8u);
        }
    }
}

static void draw_stats(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiSummaryPage *m = p->m;
    const int more = m->stat[1].iv != UI_NO_VALUE;
    const float y0 = more ? 79.0f : 67.0f, dy = more ? 19.5f : 21.5f, room = STAT_ROOM;
    int i, top = 1;

    for (i = 1; i < 6; i++) {
        top = m->stat[i].value > top ? m->stat[i].value : top;
        top = m->stat[i].base > top ? m->stat[i].base : top;
    }
    if (more) {
        const float y = y0 - dy - 5.0f, x = edge(p, y + 6.0f) + 20.0f;

        ac_ink_in(c, x + room - 50.0f - (float)ui_text_w("IV", UI_FONT_LARGE), y, "IV", 0x606060u, 3);
        ac_ink_in(c, x + room - 8.0f - (float)ui_text_w("EV", UI_FONT_LARGE), y, "EV", 0x606060u, 3);
    }
    for (i = 0; i < 6; i++) {
        const UiSummaryStat *s = &m->stat[i];
        const float y = y0 + (float)i * dy, x = edge(p, y) + 20.0f, half = dy / 2.0f;
        const u32 rgb = s->nature > 0 ? 0xD02018u : s->nature < 0 ? 0x1850E0u : AC_INK;
        char t[32];

        if (i % 2 == 0) {
            const FxPoint q[4] = {
                { x - 6.0f + half * AC_LEAN, y - half },
                { x + room + 4.0f + half * AC_LEAN, y - half },
                { x + room + 4.0f - half * AC_LEAN, y + half },
                { x - 6.0f - half * AC_LEAN, y + half },
            };

            ac_shape(c, q, 4, 0, 0, 18, 0);
        }
        if (i == 0) {
            snprintf(t, sizeof t, "%d/%d", m->hp, s->value);
        } else {
            snprintf(t, sizeof t, "%d", s->value);
        }
        {
            const float num = fx_text_w(c, t, UI_FONT_LARGE, 4);
            const int thirds = ac_size_for(c, s->name, STAT_BAR - 16.0f - num, 4);

            ac_ink_in(c, x, y - (thirds == 4 ? 10.0f : 7.0f), s->name, rgb, thirds);
            ac_ink_in(c, x + STAT_BAR - 10.0f - num, y - 10.0f, t, AC_INK, 4);
        }
        stat_bar(c, m, i, top, x + STAT_BAR, y - 4.0f, room - STAT_BAR - (more ? 86.0f : 0.0f));
        if (more) {
            snprintf(t, sizeof t, "%d", s->iv);
            ac_ink_in(c, x + room - 48.0f - fx_text_w(c, t, UI_FONT_LARGE, 4), y - 10.0f, t, s->iv == 31 ? 0xB06000u : AC_INK, 4);
            snprintf(t, sizeof t, "%d", s->ev);
            ac_ink_in(c, x + room - 6.0f - fx_text_w(c, t, UI_FONT_LARGE, 4), y - 10.0f, t, s->ev >= 252 ? 0xB06000u : AC_INK, 4);
        }
    }
}

/* "Adamant nature.", the nature in blue; the words round it are the language's own. */
static void draw_nature(EidosUiCtx *c, float x, float y, const char *nature)
{
    const char *all = ui_tr("%s nature."), *at = strstr(all, "%s");
    char t[64];

    if (at == NULL) {
        ac_ink_in(c, x, y, nature, 0x0030F0u, 3);
        return;
    }
    snprintf(t, sizeof t, "%.*s", (int)(at - all), all);
    x = floorf(x);
    ac_ink_in(c, x, y, t, AC_INK, 3);
    x += (float)ui_text_w(t, UI_FONT_LARGE);
    ac_ink_in(c, x, y, nature, 0x0030F0u, 3);
    ac_ink_in(c, x + (float)ui_text_w(nature, UI_FONT_LARGE) + (at[2] == ' ' ? 4.0f : 0.0f), y, at[2] == ' ' ? at + 3 : at + 2, AC_INK, 3);
}

static void draw_memo(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiSummaryPage *m = p->m;
    const char *const name[4] = { m->dex_label, m->ot_label, m->id_label, m->exp_label };
    const char *const value[4] = { m->dex, m->ot, m->id, m->exp };
    int i;

    for (i = 0; i < 4; i++) {
        const float y = 249.0f + (float)(i * 21), x = edge(p, y + 7.0f) + 18.0f, d = p->dx + edge(p, y + 7.0f) - edge(p, 256.0f);

        if (i == 0) {
            draw_nature(c, x, y, m->nature);
        } else if (i == 2) {
            ac_ink_in(c, x, y, m->met_place, 0x0030F0u, 3);
            ac_ink_in(c, floorf(x) + (float)ui_text_w(m->met_place, UI_FONT_LARGE) + 10.0f, y, m->met_date, AC_INK, 3);
        } else {
            ac_ink_in(c, x, y, i == 1 ? m->trait : m->met_level, AC_INK, 3);
        }
        ac_ink_in(c, 440.0f + d, y, name[i], 0x606060u, 3);
        ac_ink_in(c, 606.0f + d - (float)ui_text_w(value[i], UI_FONT_LARGE), y, value[i], i != 1 ? AC_INK : m->ot_girl ? 0xD02018u : 0x0030F0u, 3);
    }
}

static void draw_status(const Page *p)
{
    const UiSummaryPage *m = p->m;
    const AcPara words = { &p->s, 17.64f, 216.0f, p->right - 6.0f, 21.0f, 1, 4, 1, 0, 0 };
    const float x = edge(p, 213.0f) + 19.0f;

    draw_stats(p);
    ac_panel(p->c, &p->s, &m->in, 193.0f, 213.0f, 7.0f);
    ac_text(p->c, x, 196.0f, m->ability_label, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
    ac_text(p->c, x + 12.0f + (float)ui_text_w(m->ability_label, UI_FONT_LARGE), 193.0f, m->ability, YELLOW, p->light, UI_FONT_LARGE, 4);
    ac_para(p->c, &words, m->ability_text);
    draw_memo(p);
}

/* ---- MOVES ---- */

static void draw_move(const Page *p, int i, float my, int newest)
{
    EidosUiCtx *c = p->c;
    UiSummaryPage *m = p->m;
    UiPageMove *v = &m->move[i];
    const int chosen = i == m->cur_move, held = i == m->held_move && m->page == UI_SUM_MOVES;
    const float e = edge(p, my), x = e + 100.0f, y = my - 7.0f, pp = p->right - 60.0f;
    float end;
    int thirds;
    char t[16];

    memset(&v->spot, 0, sizeof v->spot);
    if (!v->there) {
        return;
    }
    end = ac_list_row(c, &p->s, &m->in, my, 32.0f, 86.0f, chosen ? AC_RUN(m->cur_age) : held ? 1.0f : 0.0f, held ? YELLOW : ac_type_rgb(v->type),
                      &v->spot);
    ac_type(c, e + 14.0f, my - 8.0f, v->type);
    ac_kind(c, e + 48.0f, my - 8.0f, v->kind);
    thirds = ac_size_for(c, v->name, pp - 8.0f - (newest ? 48.0f : 0.0f) - x, 6);
    if (thirds == 6) {
        ac_row_text(c, &ac_paper, end, my, floorf(x), floorf(my - 14.0f), v->name, 6);
    } else {
        ac_row_text(c, &ac_paper, end, my, x, my - (thirds == 4 ? 10.0f : 7.0f), v->name, thirds);
    }
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    if (chosen || held) {
        ac_text(c, pp, y, ui_tr("PP"), 0xB0B0B0u, 0, UI_FONT_LARGE, 3);
        ac_text_right(c, p->right, y, t, AC_WHITE, 0, 3);
    } else {
        ac_ink(c, &ac_paper, pp, y, ui_tr("PP"), UI_FONT_LARGE, 3);
        ac_ink_right(c, p->right, y, t, 3);
    }
    if (newest) {
        const char *word = ui_tr("NEW");
        const float w = (float)ui_text_w(word, UI_FONT_LARGE) + 13.0f, a = pp - 46.0f, top = my - 8.0f;
        const FxPoint q[4] = { { a + 16.0f * AC_LEAN, top }, { a + w + 16.0f * AC_LEAN, top }, { a + w, top + 16.0f }, { a, top + 16.0f } };

        ac_shape(c, q, 4, 0xF8C028u, ac_mix(0xF8C028u, 0u, 0.25f), 255, 0);
        fx_text(c, floorf(a + 10.0f), floorf(top + 1.0f), word, AC_INK, -1, UI_FONT_LARGE, 3);
    }
}

/* The chosen move's power, accuracy and words on the dark panel. */
static void draw_move_facts(const Page *p, float y, float words_dy, float step, int max)
{
    EidosUiCtx *c = p->c;
    const UiSummaryPage *m = p->m;
    const UiPageMove *v = m->cur_move >= 0 && m->cur_move < 5 ? &m->move[m->cur_move] : NULL;
    const float bottom = m->in.h > 372 ? (float)m->in.h : FOOT, first = y == 216.0f ? 12.0f : 9.0f;
    const AcPara words = { &p->s, 16.35f, y + words_dy, p->right - 14.0f, step, max, 4, 0, AC_WHITE, p->light };
    float x = edge(p, y + first + 11.0f + (y == 216.0f ? 1.0f : 0.0f)) + 16.0f, at;
    char t[16];

    ac_panel(c, &p->s, &m->in, y, bottom, 7.0f);
    if (v == NULL || !v->there) {
        return;
    }
    ac_text(c, x, y + first, m->power_label, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
    at = x + fmaxf(42.0f, (float)ui_text_w(m->power_label, UI_FONT_LARGE) + 8.0f);
    ac_number(t, sizeof t, v->power);
    ac_text(c, at, y + first - 3.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    x = at + 60.0f;
    ac_text(c, x, y + first, m->accuracy_label, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
    at = x + fmaxf(58.0f, (float)ui_text_w(m->accuracy_label, UI_FONT_LARGE) + 8.0f);
    ac_number(t, sizeof t, v->accuracy);
    ac_text(c, at, y + first - 3.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    ac_para(c, &words, m->refusal[0] != '\0' ? m->refusal : v->text);
}

static void draw_moves(const Page *p)
{
    int i;

    for (i = 0; i < 4; i++) {
        draw_move(p, i, 77.0f + (float)i * 37.5f, 0);
    }
    draw_move_facts(p, 216.0f, 37.0f, 22.0f, p->up > 0.0f ? 3 : 4);
}

static void draw_forget(const Page *p)
{
    UiSummaryPage *m = p->m;
    const int asked = m->yes.shown && !m->yes.off;
    const FxPoint line[4] = { { edge(p, 173.0f) + 9.0f, 173.0f }, { p->right + 2.0f, 173.0f }, { p->right + 2.0f, 174.0f }, { edge(p, 174.0f) + 9.0f, 174.0f } };
    int i;

    for (i = 0; i < 5; i++) {
        draw_move(p, i, i < 4 ? 47.0f + (float)(i * 36) : 197.0f, i == 4);
    }
    ac_shape(p->c, line, 4, 0x909088u, 0x909088u, 255, 0);
    draw_move_facts(p, 218.0f, 30.0f, 20.0f, asked ? 2 : p->up > 0.0f ? 3 : 4);
    if (asked) {
        UiPageButton *const b[2] = { &m->yes, &m->no };
        const int lit = m->yes.lit;

        m->yes.lit = lit || !m->no.lit;         /* A presses it */
        ac_pair(p->c, &p->s, &m->in, ac_foot_row(&m->in, 317.0f), b, p->rgb);
        m->yes.lit = lit;
    }
}

/* ---- an Egg ---- */

static void draw_egg(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiSummaryPage *m = p->m;
    const char *const name[5] = { m->dex_label, m->ot_label, m->id_label, ui_tr("Received"), ui_tr("From") };
    const char *const value[5] = { m->dex, m->ot, m->id, m->met_date, m->met_place };
    const AcPara words = { &p->s, 16.0f, 242.0f, p->right - 6.0f, 22.0f, 4, 4, 1, 0, 0 };
    int i;

    for (i = 0; i < 5; i++) {
        const float y = 76.0f + (float)(i * 26), x = edge(p, y) + 20.0f, w = fx_text_w(c, name[i], UI_FONT_LARGE, 4);
        const int thirds = ac_size_for(c, value[i], p->right - 18.0f - x - w, 4);

        if (i % 2 == 0) {
            ac_shade(c, &p->s, &m->in, y - 13.0f, y + 13.0f);
        }
        ac_ink_in(c, x, y - 10.0f, name[i], 0x505050u, 4);
        ac_ink_in(c, p->right - 2.0f - fx_text_w(c, value[i], UI_FONT_LARGE, thirds), y - (thirds == 4 ? 10.0f : 7.0f), value[i],
                  i != 1 ? AC_INK : m->ot_girl ? 0xD02018u : 0x0030F0u, thirds);
    }
    ac_panel(c, &p->s, &m->in, 212.0f, 234.0f, 7.0f);
    ac_text(c, edge(p, 223.0f) + 18.0f, 213.0f, m->egg_title, 0xF8C028u, p->light, UI_FONT_LARGE, 4);
    ac_para(c, &words, m->egg_text);
}

/* ---- RIBBONS ---- */

static void draw_ribbons(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiSummaryPage *m = p->m;
    const AcPara words = { &p->s, 16.0f, 254.0f, p->right - 6.0f, 22.0f, 3, 4, 0, AC_WHITE, p->light };
    int i, first = m->ribbon_first / RIBBON_COLS, row = m->cur_ribbon / RIBBON_COLS;

    first = row < first ? row : row >= first + RIBBON_ROWS_SEEN ? row - RIBBON_ROWS_SEEN + 1 : first;
    m->ribbon_first = first * RIBBON_COLS;
    m->ribbon_cols = RIBBON_COLS;
    for (i = 0; i < m->n_ribbon; i++) {
        memset(&m->ribbon[i].spot, 0, sizeof m->ribbon[i].spot);
    }
    for (i = 0; i < RIBBON_ROWS_SEEN * RIBBON_COLS; i++) {
        const int at = m->ribbon_first + i;
        const float y = 76.0f + (float)(i / RIBBON_COLS * 36), x = edge(p, y + 12.0f) + 20.0f + (float)(i % RIBBON_COLS * 50);
        AcCard k = { 0 };

        k.x0 = x;
        k.x1 = x + 46.0f;
        k.y = y - 4.0f;
        k.h = 33.0f;
        k.paint = at >= m->n_ribbon ? AC_EMPTY : at == m->cur_ribbon ? AC_CHOSEN : AC_REST;
        k.light = p->light;
        ac_card(c, &k, &ac_paper);
        if (at < m->n_ribbon) {
            UiSpot *s = &m->ribbon[at].spot;

            if (m->ribbon[at].icon != NULL) {
                fx_image(c, x + 7.0f, y - 4.0f, m->ribbon[at].icon, 3, 255, 0, 0);
            }
            s->r.x = (int)(x + 16.5f * AC_LEAN);
            s->r.y = (int)k.y;
            s->r.w = 46;
            s->r.h = 33;
            s->lean_l = s->lean_r = AC_LEAN;
        }
    }
    if (first > 0) {
        ac_arrow(c, p->right - 6.0f, 60.0f, 4.0f, 0, 0x606060u);
    }
    if ((first + RIBBON_ROWS_SEEN) * RIBBON_COLS < m->n_ribbon) {
        ac_arrow(c, p->right - 6.0f, 217.0f, 4.0f, 1, 0x606060u);
    }
    ac_panel(c, &p->s, &m->in, 224.0f, m->in.h > 372 ? (float)m->in.h : FOOT, 7.0f);
    if (m->cur_ribbon < m->n_ribbon) {
        ac_text(c, edge(p, 240.0f) + 18.0f, 230.0f, m->ribbon[m->cur_ribbon].name, 0xF8C028u, p->light, UI_FONT_LARGE, 4);
        ac_para(c, &words, m->ribbon[m->cur_ribbon].text);
    }
}

/* ---- the page ---- */

void ac_summary(EidosUiCtx *c, UiSummaryPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, tabs = m->page != UI_SUM_FORGET && m->n_tab > 0;
    const u32 word = light ? 0xE02020u : 0x1090E0u;
    const u32 rgb = light ? 0xB81010u : 0x1090E0u;
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, rgb), light, (float)(m->in.w - m->in.safe_r - 8), (float)(m->in.w - 640), 0.0f, rgb };
    const char *name[UI_SUM_TABS];
    UiSpot spot[UI_SUM_TABS];
    const float feet = STRIP_Y - 7.0f, at = 104.0f;
    int i, open = 0;
    u32 key;
    FxPart f;

    p.up = m->in.large_bars && m->in.h < 372 ? 15.0f : 0.0f;
    key = fx_key(fx_key(0, &light, sizeof light), &m->in.large_bars, sizeof m->in.large_bars);
    if (fx_part_begin(c, &f, "summary ground", key, 0, 0, m->in.w, m->in.h)) {
        draw_left_ground(&p);
        fx_part_end(c, &f);
    }
    draw_who(&p);
    ac_mon_shadow(c, &m->mon, at + p.dx / 2.0f, feet - p.up, m->mon_age);
    for (i = 0; i < m->n_tab; i++) {
        name[i] = m->tab[i].label;
        open = m->tab[i].page == m->page ? i : open;
        key = fx_key_text(key, name[i]);
    }
    key = fx_key(key, &open, sizeof open);
    key = fx_key(key, &tabs, sizeof tabs);
    if (tabs) {
        const float first = m->n_tab > 2 ? 40.0f : 78.0f;

        p.s.y = SHEET_Y;
        ac_tab_spots(&p.s, &m->in, first, m->n_tab, name, spot);
        for (i = 0; i < m->n_tab; i++) {
            m->tab[i].spot = spot[i];
        }
        if (fx_part_begin(c, &f, "summary paper", key, 0, 0, m->in.w, m->in.h)) {
            ac_tabs(c, &p.s, &ac_paper, &m->in, first, m->n_tab, name, open);
            fx_part_end(c, &f);
        }
    } else {
        for (i = 0; i < m->n_tab; i++) {
            memset(&m->tab[i].spot, 0, sizeof m->tab[i].spot);
        }
        if (fx_part_begin(c, &f, "summary paper", key, 0, 0, m->in.w, m->in.h)) {
            ac_sheet(c, &p.s, &ac_paper);
            fx_part_end(c, &f);
        }
    }
    for (i = 0; i < 5; i++) {
        memset(&m->move[i].spot, 0, sizeof m->move[i].spot);
    }
    memset(&m->yes.spot, 0, sizeof m->yes.spot);
    memset(&m->no.spot, 0, sizeof m->no.spot);
    memset(&m->prev, 0, sizeof m->prev);
    memset(&m->next_mon, 0, sizeof m->next_mon);
    m->ribbon_cols = RIBBON_COLS;
    ac_page_all(&m->in, &m->panel);
    switch (m->page) {
    case UI_SUM_MOVES: draw_moves(&p); break;
    case UI_SUM_RIBBONS: draw_ribbons(&p); break;
    case UI_SUM_EGG: draw_egg(&p); break;
    case UI_SUM_FORGET: draw_forget(&p); break;
    default: draw_status(&p); break;
    }
    ac_mon(c, &m->mon, at + p.dx / 2.0f, feet - p.up, m->mon_age);
    ac_page_top(c, &m->in, &m->top, p.rgb, word);
    ac_hints(c, &m->in, &m->hints, p.rgb, light);
}
