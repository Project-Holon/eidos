/*
 * games/bw2/themes/achroma/shop.c -- the shop: the world stays in sight,
 * what is said and what the player has stand on black tags at the left, the
 * goods or the sum on the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_X 262.0f          /* the paper's edge on row 360, at 640 dots */
#define SAY_H 80                /* the black strip at the left stands this high on the foot */
#define SAY_MORE 21             /* a taller canvas has a narrower strip: one line more */
#define ROW_FIRST 54.0f
#define ROWS 7
#define TOOTH 50.0f
#define KEY_BLUE 0xA8B8D8u
#define SHARD_FIRST 72          /* Red, Blue, Yellow and Green Shard */
#define SHARD_LAST 75

typedef struct Page {
    EidosUiCtx *c;
    UiShopPage *m;
    AcSheet s;
    u32   rgb;
    int   light;
    int   tight, tall;          /* the large bars leave the rows less room; a canvas taller than 16:9 */
    float right, step;          /* the paper's right end, from row to row */
} Page;

static void price_text(const UiShopPage *m, char *t, size_t n, int v)
{
    if (m->pay == UI_PAY_MONEY) {
        snprintf(t, n, "$%d", v);
    } else if (v == 0) {
        snprintf(t, n, "---");
    } else if (m->pay == UI_PAY_POINTS) {
        snprintf(t, n, ui_trf("%u BP"), (unsigned)v);
    } else if (m->with.id >= SHARD_FIRST && m->with.id <= SHARD_LAST) {
        snprintf(t, n, ui_trf("%d Shards"), v);
    } else {
        snprintf(t, n, "x %d", v);
    }
}

/* What is paid with, by its name. */
static const char *pay_name(const UiShopPage *m)
{
    return m->pay == UI_PAY_MONEY ? ui_tr("Money") : m->pay == UI_PAY_POINTS ? ui_tr("BP") : m->with.name;
}

static void purse_text(const UiShopPage *m, char *t, size_t n, int v)
{
    if (m->pay == UI_PAY_ITEM) {
        snprintf(t, n, "x %d", v);
    } else {
        price_text(m, t, n, v);
    }
}

/* ---- the left side ---- */

static void draw_tag(const Page *p, float y, const char *name, const char *value, float wide)
{
    EidosUiCtx *c = p->c;
    const float l = (float)p->m->in.safe_l, words = fx_text_w(c, name, UI_FONT_LARGE, 3), v = fx_text_w(c, value, UI_FONT_LARGE, 4);
    const float end = l + fmaxf(wide, words + v + 32.0f);
    const FxPoint shade[4] = { { -4.0f, y + 3.0f }, { end + 7.0f, y + 3.0f }, { end - 1.0f, y + 25.0f }, { -4.0f, y + 25.0f } };

    ac_shape(c, shade, 4, 0x101018u, 0x101018u, 89, 0);
    ac_tag(c, y, 22.0f, end, p->light);
    ac_text(c, l + 10.0f, y + 2.0f, name, 0xB0B8C0u, p->light, UI_FONT_LARGE, 3);
    ac_text(c, end - 12.0f - v, y + 9.0f - 6.0f * fx_dot(c, 4), value, AC_WHITE, p->light, UI_FONT_LARGE, 4);
}

static void draw_tags(const Page *p)
{
    const UiShopPage *m = p->m;
    const float y = p->tight ? 33.0f : 29.0f;
    char t[24];

    if (m->pay == UI_PAY_POINTS) {
        snprintf(t, sizeof t, "%d", m->purse);
    } else {
        purse_text(m, t, sizeof t, m->purse);
    }
    draw_tag(p, y, pay_name(m), t, m->pay == UI_PAY_POINTS ? 92.0f : 124.0f);
    if (m->step == UI_SHOP_LIST && m->shown.id != 0 && m->shown.count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%d", m->shown.count);
        draw_tag(p, y + 24.0f, ui_tr("In Bag"), t, 96.0f);
    }
}

/* The strip: the chosen item's words in the list, else what the shop says. */
static void draw_strip(const Page *p, float top)
{
    EidosUiCtx *c = p->c;
    const UiShopPage *m = p->m;
    const float l = (float)m->in.safe_l, end = ac_edge(&p->s, top + 64.0f) - 10.0f;
    AcSheet s = { 0 };

    s.x = -90.0f;
    s.y = top;
    s.foot = 360;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, &ac_paper);
    if (m->step == UI_SHOP_LIST) {
        const AcPara words = { NULL, l + 52.0f, top + 8.0f, end, p->tight ? 13.0f : 14.0f, p->tall ? 5 : 4, 3, 0, AC_WHITE, p->light };

        if (m->shown.id == 0) {
            return;
        }
        if (m->shown.icon != NULL) {
            fx_image(c, l + 12.0f, top + 16.0f, m->shown.icon, 3, 255, 0, 0);
        } else if (m->shown.move.there) {
            ac_type(c, l + 12.0f, top + 17.0f, m->shown.move.type);
        }
        ac_para(c, &words, m->shown.move.there ? m->shown.move.text : m->shown.text);
    } else {
        const AcPara words = { NULL, l + 14.0f, top + 10.0f, end - 1.0f, 21.0f, p->tall ? 3 : 2, 4, 0, AC_WHITE, p->light };

        ac_para(c, &words, m->said);
        if (m->more) {
            const u32 v = p->light ? AC_INK : AC_WHITE;
            const float x = end - 12.0f, y = top + (p->tight ? 40.0f : p->tall ? 73.0f : 52.0f);
            const FxPoint q[3] = { { x, y }, { x + 12.0f, y }, { x + 6.0f, y + 7.0f } };

            ac_shape(c, q, 3, v, v, 255, 0);
        }
    }
}

/* ---- the goods ---- */

static void draw_list(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiShopPage *m = p->m;
    const float over = (float)m->slide * p->step / 256.0f;
    EidosUiRect saved;
    int i, thirds = 6;
    char t[24];

    m->list.r.x = (int)ac_edge(&p->s, ROW_FIRST - 18.0f);
    m->list.r.y = (int)(ROW_FIRST - p->step / 2.0f);
    m->list.r.w = m->in.w - m->list.r.x;
    m->list.r.h = (int)p->step * ROWS;
    m->list.lean_l = AC_LEAN;
    /* one name too long: the whole list in smaller letters */
    for (i = 0; i < m->n_row; i++) {
        const UiShopRow *r = &m->row[i];
        float w = 0.0f;

        if (r->price != UI_NO_VALUE) {
            price_text(m, t, sizeof t, r->price);
            w = fx_text_w(c, t, UI_FONT_LARGE, 4);
        }
        thirds = ac_size_for(c, r->item.name, p->right - 16.0f - w - ac_edge(&p->s, ROW_FIRST + (float)i * p->step) - TOOTH - 8.0f, thirds);
    }
    if (m->slide != 0) {
        ui_push(c, 0, 0, &saved);           /* the rows pass under the sheet's upper line */
        ui_clip(c, 0, (int)p->s.y + 4, m->in.w, m->in.h);
    }
    for (i = 0; i < m->n_row; i++) {
        UiShopRow *r = &m->row[i];
        const int chosen = i == m->cur;
        const float my = ROW_FIRST + (float)i * p->step - over, e = ac_edge(&p->s, my), x = e + TOOTH + 8.0f;
        const float y = my - (thirds == 6 ? 14.0f : thirds == 4 ? 11.0f : 7.0f);
        const float end = ac_list_row(c, &p->s, &m->in, my, 36.0f, TOOTH, chosen ? AC_RUN(m->cur_age) : 0.0f, p->rgb, &r->spot);

        if (thirds == 6) {
            ac_row_text(c, &ac_paper, end, my, floorf(x), floorf(y), r->item.name, 6);
        } else {
            ac_row_text(c, &ac_paper, end, my, x, y, r->item.name, thirds);
        }
        if (r->price != UI_NO_VALUE) {
            price_text(m, t, sizeof t, r->price);
            if (chosen) {
                ac_text_right(c, p->right - 2.0f, my - 9.0f, t, AC_WHITE, 0, 4);
            } else {
                ac_ink_right(c, p->right - 2.0f, my - 9.0f, t, 4);
            }
        }
        if (r->item.move.there && r->item.icon == NULL) {
            ac_type(c, e + 13.0f, my - 8.0f, r->item.move.type);
        } else {
            ac_fit(c, e, my, my, TOOTH, 8.0f, r->item.icon);
        }
    }
    if (m->slide != 0) {
        ui_pop(c, 0, 0, &saved);
    }
    if (m->first > 0) {
        ac_arrow(c, p->right - 28.0f, 33.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + ROWS < m->n) {
        ac_arrow(c, p->right - 28.0f, p->tight ? 325.0f : 337.0f, 4.0f, 1, 0x606060u);
    }
}

/* ---- the sum ---- */

/* A line under the number: its name, what it was, what it will be.  before_end: the older value ends here at the furthest. */
static void sum_line(const Page *p, float y, const char *name, const char *before, float before_end, const char *now, int thirds)
{
    EidosUiCtx *c = p->c;
    const float end = p->right - 6.0f;

    ac_ink_in(c, ac_edge(&p->s, y) + 22.0f, y - 10.0f, name, 0x505050u, 4);
    ac_ink_right(c, end, y - (thirds == 6 ? 14.0f : 10.0f), now, thirds);
    if (before != NULL) {
        const float at = fminf(before_end, end - fx_text_w(c, now, UI_FONT_LARGE, thirds) - 24.0f);

        ac_ink_right(c, at, y - 7.0f, before, 3);
        ac_arrow(c, at + 10.0f, y, 4.0f, 3, 0x505050u);
    }
}

static void draw_number(const Page *p, int still)
{
    UiShopPage *m = p->m;
    const float my = 115.0f, bag = my + 54.0f, sum = my + 88.0f, purse = my + 122.0f;
    const float mid = (ac_edge(&p->s, my) + 60.0f + p->right - 42.0f) / 2.0f;
    char t[24], u[24];

    ac_amount_card(p->c, &p->s, &m->in, my, m->amount, still);
    if (!still) {
        ac_amount_spots(&p->s, &m->in, my, &m->less10, &m->more10);
        m->more1.r.x = m->less.r.x = (int)mid - 24;
        m->more1.r.w = m->less.r.w = 48;
        m->more1.r.y = (int)my - 40;
        m->less.r.y = (int)my + 23;
        m->more1.r.h = m->less.r.h = 17;
    }
    snprintf(t, sizeof t, "%d", m->shown.count);
    ac_shade(p->c, &p->s, &m->in, bag - 15.0f, bag + 15.0f);
    sum_line(p, bag, ui_tr("In Bag"), NULL, 0.0f, t, 4);
    price_text(m, t, sizeof t, m->price * m->amount);
    sum_line(p, sum, ui_tr("Total"), NULL, 0.0f, t, 6);
    purse_text(m, t, sizeof t, m->purse);
    purse_text(m, u, sizeof u, m->purse - m->price * m->amount);
    ac_shade(p->c, &p->s, &m->in, purse - 15.0f, purse + 15.0f);
    sum_line(p, purse, pay_name(m), t, p->right - 92.0f, u, 4);
}

/* A move, or the machine with it, is bought one at a time: what is left, and what the move does. */
static void draw_move(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiShopPage *m = p->m;
    const UiPageMove *v = &m->shown.move;
    const float y = 158.0f, bottom = m->in.h > 372 ? (float)m->in.h : 347.0f;
    const AcPara words = { &p->s, 16.0f, v->there ? y + 30.0f : y + 12.0f, p->right - 6.0f, 20.0f, 4, 4, 0, AC_WHITE, p->light };
    char t[24], u[24];

    purse_text(m, t, sizeof t, m->purse);
    purse_text(m, u, sizeof u, m->purse - m->price);
    ac_shade(c, &p->s, &m->in, 101.0f, 131.0f);
    sum_line(p, 116.0f, pay_name(m), t, p->right, u, 4);
    ac_panel(c, &p->s, &m->in, y, bottom, 7.0f);
    if (v->there) {
        const char *const power = ui_tr("Power"), *const hits = ui_tr("Accuracy");
        float x = ac_edge(&p->s, y + 20.0f) + 16.0f, at = x + fmaxf(42.0f, (float)ui_text_w(power, UI_FONT_LARGE) + 8.0f);

        ac_text(c, x, y + 9.0f, power, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
        ac_number(t, sizeof t, v->power);
        ac_text(c, at, y + 6.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
        x = at + 60.0f;
        at = x + fmaxf(58.0f, (float)ui_text_w(hits, UI_FONT_LARGE) + 8.0f);
        ac_text(c, x, y + 9.0f, hits, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
        ac_number(t, sizeof t, v->accuracy);
        ac_text(c, at, y + 6.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    }
    ac_para(c, &words, v->there ? v->text : m->shown.text);
}

static void draw_answers(const Page *p)
{
    UiAnswers *a = &p->m->ask;
    UiPageButton b[2];
    UiPageButton *const q[2] = { &b[0], a->n > 1 ? &b[1] : NULL };
    int i;

    if (a->n <= 0) {
        return;
    }
    memset(b, 0, sizeof b);
    for (i = 0; i < a->n && i < 2; i++) {
        b[i].label = a->label[i];
        b[i].shown = 1;
        b[i].lit = i == a->cur;
    }
    ac_pair(p->c, &p->s, &p->m->in, ac_foot_row(&p->m->in, 317.0f), q, p->rgb);
    for (i = 0; i < a->n && i < 2; i++) {
        a->spot[i] = b[i].spot;
    }
}

static void draw_deal(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiShopPage *m = p->m;
    const UiPageMove *v = &m->shown.move;
    const float e = ac_folder(c, &p->s, &m->in, 56.0f, 41.0f, 48.0f, 0, p->rgb, m->shown.icon, NULL), x = e + 52.0f;
    char t[24];
    int thirds;

    price_text(m, t, sizeof t, m->price);
    thirds = ac_size_for(c, m->shown.name, p->right - 14.0f - fx_text_w(c, t, UI_FONT_LARGE, 4) - x, 6);
    ac_text(c, floorf(x), thirds == 6 ? 45.0f : 49.0f, m->shown.name, AC_WHITE, p->light, UI_FONT_LARGE, thirds);
    ac_text_right(c, p->right - 6.0f, 50.0f, t, AC_WHITE, p->light, 4);
    if (v->there && m->shown.icon == NULL) {
        ac_type(c, e + 10.0f, 48.0f, v->type);
    }
    if (m->shown.count != UI_NO_VALUE) {
        draw_number(p, m->step != UI_SHOP_AMOUNT);
    } else {
        draw_move(p);
    }
    draw_answers(p);
}

/* ---- the page ---- */

static void no_spots(UiShopPage *m)
{
    int i;

    memset(&m->list, 0, sizeof m->list);
    memset(&m->panel, 0, sizeof m->panel);
    memset(&m->less, 0, sizeof m->less);
    memset(&m->more1, 0, sizeof m->more1);
    memset(&m->less10, 0, sizeof m->less10);
    memset(&m->more10, 0, sizeof m->more10);
    memset(&m->ask.up, 0, sizeof m->ask.up);
    memset(&m->ask.down, 0, sizeof m->ask.down);
    for (i = 0; i < UI_ANSWERS_MAX; i++) {
        memset(&m->ask.spot[i], 0, sizeof m->ask.spot[i]);
    }
    for (i = 0; i < UI_SHOP_ROWS; i++) {
        memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
    }
}

void ac_shop(EidosUiCtx *c, UiShopPage *m)
{
    const u32 rgb = AC_SHOP(m->in.look);
    const int tight = m->in.large_bars && m->in.h < 372;
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, rgb), rgb, m->in.look == AC_LOOK_WHITE2, tight, m->in.h > 372, (float)(m->in.w - m->in.safe_r - 8),
               tight ? 41.0f : 43.0f };

    no_spots(m);
    p.s.y = tight ? 32.0f : 28.0f;
    draw_strip(&p, (float)(m->in.h - SAY_H - (tight ? 10 : p.tall ? SAY_MORE : 0)));
    ac_sheet(c, &p.s, &ac_paper);
    draw_tags(&p);
    if (m->step == UI_SHOP_AMOUNT || m->step == UI_SHOP_ASK) {
        draw_deal(&p);
    } else {
        draw_list(&p);
    }
    m->panel.r.x = (int)ac_edge(&p.s, p.s.y);
    m->panel.r.y = (int)p.s.y;
    m->panel.r.w = m->in.w - m->panel.r.x;
    m->panel.r.h = m->in.h - m->panel.r.y;
    m->panel.lean_l = AC_LEAN;
    m->ask.panel = m->panel;
    ac_page_top(c, &m->in, &m->top, rgb, rgb);
    ac_hints(c, &m->in, &m->hints, rgb, p.light);
}
