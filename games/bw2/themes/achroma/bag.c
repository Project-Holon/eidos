/*
 * games/bw2/themes/achroma/bag.c -- the Bag: the chosen item and the pockets
 * on the black, its picture between the two sides, the pocket's items or
 * what is done with one on the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define BLACK_X 140.0f          /* the black side's edge on row 360 */
#define PAPER_X 272.0f          /* the paper's, at 640 dots */
#define ROW_FIRST 48.0f
#define ROW_STEP 44.0f
#define ROWS 7
#define TOOTH 50.0f
#define YELLOW 0xF8C028u

typedef struct Page {
    EidosUiCtx *c;
    UiBagPage *m;
    AcSheet s;
    int light;
    float right;
} Page;

/* ---- the ground ---- */

/* The blue of the game's Bag, darker to the top and the foot, with its dots. */
static void draw_ground(EidosUiCtx *c, const UiPageIn *in)
{
    const u32 dot = 0x2068D0u;
    int x, y;

    for (y = 0; y < in->h; y++) {
        const int e = y < 180 ? 180 - y : y - 180, q = y % 8;

        ac_box(c, 0, y, in->w, 1, e < 70 ? 0x0850B0u : e < 130 ? 0x0048A0u : 0x003888u);
        if (q >= 3 && q <= 5) {
            const int wide = q == 4 && e > 140;

            for (x = 0; (q == 4 || e > 140) && x < in->w; x += 8) {
                ac_box(c, x + (wide ? 3 : 4), y, wide ? 3 : 1, 1, dot);
            }
        } else if (q == 0 && e > 100) {
            for (x = 0; x < in->w; x += 8) {
                ac_box(c, x, y, 1, 1, dot);
            }
        }
    }
}

/* The light plate the item's picture stands on, `d` dots larger all round. */
static void plate(EidosUiCtx *c, float x, float d, u32 top, u32 low)
{
    const float hw = 46.0f + d, hh = 62.0f;
    const FxPoint p[4] = {
        { x - hw + hh * AC_LEAN, 180.0f - hh - d }, { x + hw + hh * AC_LEAN, 180.0f - hh - d },
        { x + hw - hh * AC_LEAN, 180.0f + hh + d }, { x - hw - hh * AC_LEAN, 180.0f + hh + d },
    };

    ac_shape(c, p, 4, top, low, 255, 0);
}

/* ---- the left side ---- */

static void draw_left(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiBagPage *m = p->m;
    const float x = (float)m->in.safe_l + 18.0f, base = m->in.large_bars && m->in.h < 372 ? 211.0f : 219.0f;
    const AcPara words = { NULL, x, 74.0f, x + 172.0f, 17.0f, 7, 3, 0, AC_WHITE, p->light };
    int i;

    if (m->shown.id != 0) {
        const int thirds = ac_size_for(c, m->shown.name, BLACK_X + 310.0f * AC_LEAN - x - 16.0f, 6);

        ac_text(c, x, thirds == 6 ? 38.0f : 43.0f, m->shown.name, AC_WHITE, p->light, UI_FONT_LARGE, thirds);
        ac_para(c, &words, m->shown.text);
    }
    for (i = 0; i < m->n_pocket; i++) {
        const float y = base + (float)(i * 20), end = BLACK_X + (347.0f - y) * AC_LEAN - 12.0f;

        if (i == m->pocket) {
            const FxPoint q[4] = { { -10.0f, y }, { end, y }, { end - 18.0f * AC_LEAN, y + 18.0f }, { -10.0f, y + 18.0f } };

            ac_shape(c, q, 4, p->light ? 0x383838u : 0xF8F8F8u, p->light ? 0x202020u : 0xE0E0D8u, 255, 0);
            fx_text(c, x, y + 2.0f, m->pockets[i].name, p->light ? AC_WHITE : AC_INK, p->light ? 0x101010 : 0xB8B8B0, UI_FONT_LARGE, 3);
        } else {
            ac_text(c, x, y + 2.0f, m->pockets[i].name, 0x909090u, p->light, UI_FONT_LARGE, 3);
        }
        memset(&m->pockets[i].spot, 0, sizeof m->pockets[i].spot);
        m->pockets[i].spot.r.y = (int)y - 1;
        m->pockets[i].spot.r.w = (int)end;
        m->pockets[i].spot.r.h = 20;
        m->pockets[i].spot.lean_r = AC_LEAN;
    }
}

/* ---- the list ---- */

static void draw_mark(const Page *p, UiBagRow *r, float my, int chosen)
{
    const float x = p->right - 10.0f;
    AcCard k = { 0 };

    if (!r->registered && !(chosen && r->can_register)) {
        return;
    }
    k.x0 = x - 30.0f;
    k.x1 = x + 4.0f;
    k.y = my - 9.0f;
    k.h = 18.0f;
    k.cap = 4.0f;
    k.cap_rgb = r->registered ? YELLOW : 0x808080u;
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    ac_card(p->c, &k, &ac_paper);
    ac_text(p->c, x - 14.0f - (float)ui_text_w("Y", UI_FONT_LARGE) / 2.0f, my - 7.0f, "Y", r->registered ? AC_WHITE : 0x909090u,
            p->light && !chosen, UI_FONT_LARGE, 3);
    r->mark_spot.r.x = (int)k.x0;
    r->mark_spot.r.y = (int)k.y - 4;
    r->mark_spot.r.w = 40;
    r->mark_spot.r.h = 26;
}

static void count_text(char *t, size_t n, const UiPageItem *q)
{
    t[0] = '\0';
    if (q->count != UI_NO_VALUE) {
        snprintf(t, n, "x%d", q->count);
    }
}

static void draw_list(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiBagPage *m = p->m;
    const float over = (float)m->slide * ROW_STEP / 256.0f;
    int i, thirds = 6;
    char t[16];

    m->list.r.x = (int)ac_edge(&p->s, 22.0f);
    m->list.r.y = 22;
    m->list.r.w = m->in.w - m->list.r.x;
    m->list.r.h = 318;
    m->list.lean_l = AC_LEAN;
    if (m->n <= 0) {
        ac_ink_in(c, ac_edge(&p->s, 186.0f) + 90.0f, 174.0f, m->empty, 0x909088u, 4);
        return;
    }
    /* one name too long: the whole list in smaller letters */
    for (i = 0; i < m->n_row; i++) {
        const UiPageItem *q = &m->row[i].item;
        const float x = ac_edge(&p->s, ROW_FIRST + (float)i * ROW_STEP) + TOOTH + 8.0f;

        if (q->id != 0) {
            count_text(t, sizeof t, q);
            thirds = ac_size_for(c, q->name, p->right - 10.0f - (float)ui_text_w(t, UI_FONT_LARGE) - (m->row[i].registered ? 34.0f : 0.0f) - x, thirds);
        }
    }
    for (i = 0; i < m->n_row; i++) {
        UiBagRow *r = &m->row[i];
        const int chosen = i == m->cur;
        const float my = ROW_FIRST + (float)i * ROW_STEP - over, e = ac_edge(&p->s, my), x = e + TOOTH + 8.0f;
        const float y = my - (thirds == 6 ? 14.0f : thirds == 4 ? 11.0f : 7.0f);
        float end;

        if (r->item.id == 0 || (over == 0.0f && i >= ROWS && m->in.h < 372)) {
            continue;
        }
        end = ac_list_row(c, &p->s, &m->in, my, 36.0f, TOOTH, chosen ? AC_RUN(m->cur_age) : 0.0f, chosen && m->moving ? YELLOW : AC_BLUE, &r->spot);
        if (thirds == 6) {
            ac_row_text(c, &ac_paper, end, my, floorf(x), floorf(y), r->item.name, 6);
        } else {
            ac_row_text(c, &ac_paper, end, my, x, y, r->item.name, thirds);
        }
        count_text(t, sizeof t, &r->item);
        if (chosen) {
            ac_text_right(c, p->right - 2.0f, my - 6.0f, t, AC_WHITE, 0, 3);
        } else {
            ac_ink_right(c, p->right - 2.0f, my - 6.0f, t, 3);
        }
        ac_fit(c, e, my, my, TOOTH, 8.0f, r->item.icon);
        draw_mark(p, r, my, chosen);
        if (chosen && m->moving) {
            ac_arrow(c, p->right - 50.0f, my - 6.0f, 4.0f, 0, YELLOW);
            ac_arrow(c, p->right - 50.0f, my + 7.0f, 4.0f, 1, YELLOW);
        }
    }
    if (m->first > 0) {
        ac_arrow(c, p->right - 28.0f, 26.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + ROWS < m->n) {
        ac_arrow(c, p->right - 28.0f, m->in.large_bars && m->in.h < 372 ? 327.0f : 335.0f, 4.0f, 1, 0x606060u);
    }
}

/* ---- what is done with an item ---- */

static void draw_head(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiPageItem *q = &p->m->shown;
    const float x = ac_folder(c, &p->s, &p->m->in, 47.0f, 41.0f, 48.0f, 0, AC_BLUE, q->icon, NULL) + 52.0f;
    char t[16];
    int thirds;
    const int sold = p->m->price != UI_NO_VALUE && p->m->amount > 0, end = sold ? 4 : 3;

    if (sold) {
        snprintf(t, sizeof t, "$%d", p->m->price / p->m->amount);
    } else {
        count_text(t, sizeof t, q);
    }
    thirds = ac_size_for(c, q->name, p->right - 12.0f - fx_text_w(c, t, UI_FONT_LARGE, end) - x, 6);
    ac_text(c, floorf(x), thirds == 6 ? 36.0f : 40.0f, q->name, AC_WHITE, p->light, UI_FONT_LARGE, thirds);
    ac_text_right(c, p->right - 4.0f, sold ? 40.0f : 43.0f, t, AC_WHITE, p->light, end);
}

/* The entries as folder cards, the last one (back) in blue. */
static void draw_entries(const Page *p, float first)
{
    UiAnswers *a = &p->m->ask;
    const float last = ac_foot_row(&p->m->in, 312.0f);
    const float step = a->n > 1 ? fminf(45.0f, (last - first) / (float)(a->n - 1)) : 45.0f, h = fminf(41.0f, step - 4.0f);
    int i, thirds = h < 26.0f ? 3 : h < 34.0f ? 4 : 6;

    for (i = 0; i < a->n; i++) {
        thirds = ac_size_for(p->c, a->label[i], p->right - ac_edge(&p->s, first + (float)i * step) - 50.0f, thirds);
    }
    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float my = first + (float)i * step;
        const float x = ac_folder(p->c, &p->s, &p->m->in, my, h, 48.0f, chosen, i == a->n - 1 ? 0x28A0F8u : AC_BLUE, NULL, &a->spot[i]) + 30.0f;

        ac_text(p->c, thirds == 6 ? floorf(x) : x, thirds == 6 ? floorf(my - 11.0f) : my - (thirds == 4 ? 7.0f : 5.0f), a->label[i], AC_WHITE,
                p->light && !chosen, UI_FONT_LARGE, thirds);
    }
}

static void draw_yes_no(const Page *p, float my)
{
    UiAnswers *a = &p->m->ask;
    UiPageButton b[2];
    UiPageButton *const q[2] = { &b[0], a->n > 1 ? &b[1] : NULL };
    int i;

    memset(b, 0, sizeof b);
    for (i = 0; i < a->n && i < 2; i++) {
        b[i].label = a->label[i];
        b[i].shown = 1;
        b[i].lit = i == a->cur;
    }
    ac_pair(p->c, &p->s, &p->m->in, my, q, AC_BLUE);
    for (i = 0; i < a->n && i < 2; i++) {
        a->spot[i] = b[i].spot;
    }
}

/* A line of the sum under the number: its name, what it was, what it will be. */
static void sum_line(const Page *p, float y, const char *name, const char *before, const char *now, int large)
{
    EidosUiCtx *c = p->c;
    const float x = ac_edge(&p->s, y) + 22.0f, end = p->right - 6.0f;

    ac_ink_in(c, x, y - 10.0f, name, 0x505050u, 4);
    ac_ink_right(c, end, y - (large ? 14.0f : 10.0f), now, large ? 6 : 4);
    if (before != NULL) {
        const int thirds = before[0] == '$' ? 3 : 4;
        const float at = fminf(end - 66.0f, end - fx_text_w(c, now, UI_FONT_LARGE, 4) - (thirds == 3 ? 46.0f : 32.0f));

        ac_arrow(c, at + (thirds == 3 ? 11.0f : 16.0f), y, 4.0f, 3, 0x505050u);
        ac_ink_right(c, at, y - (thirds == 3 ? 7.0f : 10.0f), before, thirds);
    }
}

/* The number.  `still`: the question about it is asked, no arrows. */
static void draw_amount(const Page *p, int still)
{
    EidosUiCtx *c = p->c;
    UiBagPage *m = p->m;
    const int sold = m->price != UI_NO_VALUE;
    const float my = sold ? 149.0f : 152.0f, a = ac_edge(&p->s, my) + 60.0f, z = p->right - 42.0f, mid = (a + z) / 2.0f;
    AcCard k = { 0 };
    char t[24], u[24];

    k.x0 = a;
    k.x1 = z;
    k.y = my - 23.0f;
    k.h = 46.0f;
    k.paint = still ? AC_REST : AC_CHOSEN;
    k.light = p->light;
    ac_card(c, &k, &ac_paper);
    snprintf(t, sizeof t, "x %d", m->amount);
    ac_text(c, floorf(mid - fx_text_w(c, t, UI_FONT_LARGE, 9) / 2.0f), my - 24.0f, t, AC_WHITE, still && p->light, UI_FONT_LARGE, 9);
    if (!still) {
        ac_arrow(c, a + 22.0f, my, 7.0f, 2, AC_WHITE);
        ac_arrow(c, z - 22.0f, my, 7.0f, 3, AC_WHITE);
        ac_arrow(c, mid, my - 28.0f, 5.0f, 0, 0x404040u);
        ac_arrow(c, mid, my + 29.0f, 5.0f, 1, 0x404040u);
        ac_ink(c, &ac_paper, a - 22.0f, my - 7.0f, "-10", UI_FONT_LARGE, 3);
        ac_ink(c, &ac_paper, z + 14.0f, my - 7.0f, "+10", UI_FONT_LARGE, 3);
        m->less.r.x = (int)a + 6;
        m->more.r.x = (int)z - 40;
        m->less.r.y = m->more.r.y = (int)my - 22;
        m->less.r.w = m->more.r.w = 34;
        m->less.r.h = m->more.r.h = 44;
    }
    if (m->shown.count != UI_NO_VALUE) {
        const float y = sold ? 203.0f : 226.0f;

        snprintf(t, sizeof t, "%d", m->shown.count);
        snprintf(u, sizeof u, "%d", m->shown.count - m->amount);
        ac_shade(c, &p->s, &m->in, y - 15.0f, y + 15.0f);
        sum_line(p, y, ui_tr("In Bag"), sold ? NULL : t, sold ? t : u, 0);
    }
    if (sold) {
        snprintf(t, sizeof t, "$%d", m->price);
        sum_line(p, 237.0f, ui_tr("Total"), NULL, t, 1);
        snprintf(t, sizeof t, "$%d", m->money);
        snprintf(u, sizeof u, "$%d", m->money + m->price);
        ac_shade(c, &p->s, &m->in, 256.0f, 286.0f);
        sum_line(p, 271.0f, ui_tr("Money"), t, u, 0);
    }
}

static void draw_said(const Page *p, float y)
{
    const AcPara words = { &p->s, 16.0f, y, p->right - 6.0f, p->m->price != UI_NO_VALUE ? 20.0f : 21.0f, 3, 4, 1, 0, 0 };

    ac_para(p->c, &words, p->m->said);
}

static void draw_step(const Page *p)
{
    UiBagPage *m = p->m;

    switch (m->step) {
    case UI_BAG_ACTIONS:
        draw_head(p);
        ac_ink(p->c, &ac_paper, ac_edge(&p->s, 88.0f) + 14.0f, 78.0f, m->said, UI_FONT_LARGE,
               ac_size_for(p->c, m->said, p->right - ac_edge(&p->s, 88.0f) - 14.0f, 4));
        draw_entries(p, 126.0f);
        break;
    case UI_BAG_KINDS:
        ac_ink(p->c, &ac_paper, ac_edge(&p->s, 54.0f) + 16.0f, 44.0f, m->said, UI_FONT_LARGE,
               ac_size_for(p->c, m->said, p->right - ac_edge(&p->s, 54.0f) - 16.0f, 4));
        draw_entries(p, 98.0f);
        break;
    case UI_BAG_AMOUNT:
        draw_head(p);
        draw_said(p, 84.0f);
        draw_amount(p, 0);
        if (m->ask.n > 0) {
            draw_yes_no(p, ac_foot_row(&m->in, 317.0f));
        }
        break;
    case UI_BAG_ASK:
        draw_head(p);
        draw_said(p, 84.0f);
        if (m->ask.n > 2) {
            draw_entries(p, 160.0f);
        } else if (m->ask.n > 0 && m->price != UI_NO_VALUE && m->amount > 0) {
            draw_amount(p, 1);
            draw_yes_no(p, ac_foot_row(&m->in, 317.0f));
        } else if (m->ask.n > 0) {
            draw_yes_no(p, 170.0f);
        }
        break;
    case UI_BAG_SAY:
        draw_head(p);
        draw_said(p, 84.0f);
        break;
    default:
        draw_list(p);
        break;
    }
}

/* ---- the page ---- */

void ac_bag(EidosUiCtx *c, UiBagPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2, item = m->shown.id != 0;
    const float mid = floorf((BLACK_X + PAPER_X) / 2.0f + 184.0f * AC_LEAN) + (float)((m->in.w - 640) / 2);
    const Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, AC_BLUE), light, (float)(m->in.w - m->in.safe_r - 8) };
    FxPart f;
    int i;

    ac_page_all(&m->in, &m->panel);
    memset(&m->list, 0, sizeof m->list);
    memset(&m->less, 0, sizeof m->less);
    memset(&m->more, 0, sizeof m->more);
    memset(&m->ask.up, 0, sizeof m->ask.up);
    memset(&m->ask.down, 0, sizeof m->ask.down);
    m->ask.panel = m->panel;
    for (i = 0; i < UI_ANSWERS_MAX; i++) {
        memset(&m->ask.spot[i], 0, sizeof m->ask.spot[i]);
    }
    for (i = 0; i < UI_BAG_ROWS; i++) {
        memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
        memset(&m->row[i].mark_spot, 0, sizeof m->row[i].mark_spot);
    }
    if (fx_part_begin(c, &f, "bag ground", fx_key(fx_key(0, &light, sizeof light), &item, sizeof item), 0, 0, m->in.w, m->in.h)) {
        draw_ground(c, &m->in);
        if (item) {
            plate(c, mid, 1.0f, AC_WHITE, AC_WHITE);
            plate(c, mid, 0.0f, 0xD8F0F8u, 0xA8D8F0u);
        }
        ac_black_side(c, BLACK_X, 360, light);
        ac_sheet(c, &p.s, &ac_paper);
        fx_part_end(c, &f);
    }
    if (item && m->shown.icon != NULL) {
        fx_image(c, mid - (float)m->shown.icon->w * 1.5f, 180.0f - (float)m->shown.icon->h * 1.5f, m->shown.icon, 9, 255, 0, 0);
    }
    draw_left(&p);
    draw_step(&p);
    ac_page_top(c, &m->in, &m->top, AC_BLUE, AC_BLUE);
    ac_hints(c, &m->in, &m->hints, AC_BLUE, light);
}
