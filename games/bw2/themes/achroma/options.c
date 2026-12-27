/*
 * games/bw2/themes/achroma/options.c -- the options: what the chosen row
 * does on the black, the rows on the paper, a folder tab a page.
 */
#include <math.h>
#include <stdlib.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define BLACK_X 126.0f          /* the black side's edge on the foot row */
#define PAPER_X 200.0f          /* the paper's, at 640 dots */
#define SHEET_Y 49
#define FIRST_ROW 80.0f
#define ROWS_END 299.0f
#define ON 0x40F0F8u
#define OFF 0x909090u

/* The pages' ground: a cross every 32 dots. */
static void draw_ground(EidosUiCtx *c, const UiPageIn *in)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const u32 cross = light ? 0x88B8A0u : 0x285848u;
    int x, y;

    ac_box(c, 0, 0, in->w, in->h, light ? 0xD0D8D0u : 0x080808u);
    for (y = 16; y - 6 < in->h; y += 32) {
        for (x = 16; x - 6 < in->w; x += 32) {
            ac_box(c, x - 5, y, 11, 1, cross);
            ac_box(c, x, y - 5, 1, 11, cross);
        }
    }
}

typedef struct Rows {
    float step, h;              /* from row to row, and a card */
    float names;                /* the widest name, in dots */
    float room;                 /* what the values have on the first row */
    int thirds;                 /* the letters' size */
    int values;                 /* the values' size, all of a page alike */
} Rows;

static float name_w(const EidosUiCtx *c, const char *s, int thirds)
{
    return fx_text_w(c, s, UI_FONT_LARGE, thirds);
}

static float values_w(const EidosUiCtx *c, const UiOptionRow *r, int thirds)
{
    float w = 0.0f;
    int j;

    for (j = 0; j < r->n; j++) {
        w = fmaxf(w, name_w(c, r->value[j], thirds));
    }
    return (w + 12.0f) * (float)r->n;
}

static void measure(const EidosUiCtx *c, const UiOptionsPage *m, const AcSheet *s, Rows *q)
{
    int i;

    memset(q, 0, sizeof *q);
    q->step = m->n_row > 5 ? fminf(43.0f, (ROWS_END - FIRST_ROW + 19.0f) / (float)m->n_row) : 43.0f;
    q->h = fminf(38.0f, q->step - 4.0f);
    q->thirds = q->h < 22.0f ? 3 : 4;
    for (i = 0; i < m->n_row; i++) {
        q->names = fmaxf(q->names, name_w(c, m->row[i].label, q->thirds) + 4.0f);
    }
    q->names = fmaxf(q->names, 120.0f);
    q->room = (float)(m->in.w - 14) - (ac_edge(s, FIRST_ROW) + 33.0f + q->names);
    q->values = q->thirds;
    for (i = 0; i < m->n_row; i++) {
        if (m->row[i].n > 1 && values_w(c, &m->row[i], q->values) > q->room) {
            q->values = 3;
        }
    }
}

static void box_spot(UiSpot *s, float x, float y, float w, float h)
{
    memset(s, 0, sizeof *s);
    s->r.x = (int)x;
    s->r.y = (int)y;
    s->r.w = (int)w;
    s->r.h = (int)h;
}

/* A mark and its word a value; the one that is set is lit. */
static void draw_values(EidosUiCtx *c, UiOptionRow *r, const Rows *q, float x, float my, int light)
{
    const float y = my + 2.0f;
    float sum = 0.0f;
    int j;

    for (j = 0; j < r->n; j++) {
        sum += name_w(c, r->value[j], q->values) + 8.0f;
    }
    for (j = 0; j < r->n; j++) {
        const int on = j == r->cur;
        const float w = name_w(c, r->value[j], q->values) + 8.0f;
        const u32 rgb = on ? ON : j == r->hover ? AC_WHITE : OFF;

        if (on) {
            ac_box(c, (int)x, (int)y - 1, 5, 5, ON);
        } else {
            ac_box(c, (int)x + 1, (int)y, 3, 3, OFF);
        }
        ac_text(c, x + 8.0f, y - (q->values == 4 ? 10.0f : 7.0f), r->value[j], rgb, light, UI_FONT_LARGE, q->values);
        box_spot(&r->value_spot[j], x - 3.0f, my - q->h / 2.0f, w + 6.0f, q->h);
        /* two values stand in columns, more of them with equal gaps */
        x += r->n == 2 ? fmaxf(fminf(74.0f, q->room / 2.0f), w) : w + fminf(18.0f, (q->room - sum) / (float)(r->n - 1));
    }
}

static void lean_bar(EidosUiCtx *c, float x, float y, float w, float h, u32 rgb)
{
    const FxPoint p[4] = { { x + h * AC_LEAN, y }, { x + w + h * AC_LEAN, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, rgb, rgb, 255, 0);
}

/* One value between two arrows; a number of 100 has its bar beside it. */
static void draw_stepper(EidosUiCtx *c, UiOptionRow *r, const Rows *q, float x, float my, int chosen, int light)
{
    const char *s = r->value[r->n > 1 ? r->cur : 0];
    const size_t len = strlen(s);
    const int share = len > 1 && s[len - 1] == '%' ? atoi(s) : -1;
    const int bar = share >= 0 && share <= 100;
    const float w = fmaxf(bar ? 44.0f : 74.0f, name_w(c, s, q->thirds) + 8.0f), y = my + 1.0f;
    const u32 v = chosen ? AC_WHITE : OFF;
    const FxPoint less[3] = { { x + 6.0f, y - 5.0f }, { x + 6.0f, y + 5.0f }, { x, y } };
    const FxPoint more[3] = { { x + w + 12.0f, y - 5.0f }, { x + w + 18.0f, y }, { x + w + 12.0f, y + 5.0f } };

    ac_shape(c, less, 3, v, v, 255, 0);
    ac_shape(c, more, 3, v, v, 255, 0);
    ac_text(c, x + 9.0f + w / 2.0f - name_w(c, s, q->thirds) / 2.0f, my - (q->thirds == 4 ? 8.0f : 5.0f), s, ON, light, UI_FONT_LARGE, q->thirds);
    if (bar) {
        lean_bar(c, x + 74.0f, my - 3.0f, 84.0f, 10.0f, AC_BLACK);
        lean_bar(c, x + 76.0f, my - 2.0f, 80.0f, 8.0f, 0x505050u);
        lean_bar(c, x + 76.0f, my - 2.0f, 80.0f * (float)share / 100.0f, 8.0f, ON);
    }
    box_spot(&r->less, x - 8.0f, my - q->h / 2.0f, 22.0f, q->h);
    box_spot(&r->more, x + w + 4.0f, my - q->h / 2.0f, 22.0f, q->h);
}

static void draw_row(EidosUiCtx *c, UiOptionsPage *m, int i, const AcSheet *s, const Rows *q)
{
    UiOptionRow *r = &m->row[i];
    const int chosen = i == m->cur, light = s->light && !chosen;
    const float my = FIRST_ROW - (38.0f - q->h) / 2.0f + (float)i * q->step;
    const float e = ac_line_card(c, s, &ac_paper, &m->in, my, q->h, q->names + 18.0f, chosen, AC_GREEN, &r->spot), x = e + 22.0f + q->names;
    int j;

    memset(&r->less, 0, sizeof r->less);
    memset(&r->more, 0, sizeof r->more);
    for (j = 0; j < UI_OPTION_VALUES; j++) {
        memset(&r->value_spot[j], 0, sizeof r->value_spot[j]);
    }
    ac_text(c, e + 18.0f, my - (q->thirds == 4 ? 8.0f : 6.0f), r->label, chosen ? AC_WHITE : 0x80D8D0u, light, UI_FONT_LARGE, q->thirds);
    if (r->n > 1 && values_w(c, r, q->values) <= q->room + 12.0f * (float)r->n) {
        draw_values(c, r, q, x, my, light);
    } else {
        draw_stepper(c, r, q, x, my, chosen, light);
    }
}

/* "Confirm" and "Quit" side by side under the rows. */
static void draw_ends(EidosUiCtx *c, UiOptionsPage *m, const AcSheet *s)
{
    const float my = 317.0f + s->y - (float)SHEET_Y, first = ac_edge(s, my) + 14.0f, half = ((float)(m->in.w - 6) - first - 6.0f) / 2.0f;
    int i;

    for (i = 0; i < 2; i++) {
        const int chosen = m->cur == m->n_row + i;
        UiSpot *spot = i == 0 ? &m->confirm_spot : &m->quit_spot;
        AcCard k = { 0 };

        k.x0 = m->in.w == 640 ? first + (float)(i * 182) : first + (float)i * (half + 6.0f);
        k.x1 = i != 0 ? (float)(m->in.w - 6) : m->in.w == 640 ? k.x0 + 176.0f : k.x0 + half;
        k.y = my - 18.0f;
        k.h = 36.0f;
        k.tab = 54.0f;
        k.cap = 7.0f;
        k.cap_rgb = i == 0 ? AC_GREEN : 0x28A0F8u;
        k.paint = chosen ? AC_CHOSEN : AC_REST;
        k.upright1 = i;
        k.light = s->light;
        ac_card(c, &k, &ac_paper);
        ac_text(c, k.x0 + 44.0f, my - 7.0f, i == 0 ? m->confirm : m->quit, AC_WHITE, s->light && !chosen, UI_FONT_LARGE, 4);
        box_spot(spot, k.x0 + 18.0f * AC_LEAN, k.y, k.x1 - k.x0, k.h);
        spot->lean_l = AC_LEAN;
        spot->lean_r = i == 0 ? AC_LEAN : 0.0f;
    }
}

void ac_options(EidosUiCtx *c, UiOptionsPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    AcSheet s = { 0 };
    Rows q;
    FxPart p;
    u32 key;
    int i;

    s.x = PAPER_X + (float)(m->in.w - 640);
    s.y = (float)SHEET_Y;
    s.foot = m->in.h;
    s.paper = 1;
    s.light = light;
    s.edge = AC_GREEN;
    /* the grounds and the tabs stand still */
    key = fx_key(0, &m->tab, sizeof m->tab);
    key = fx_key(key, &m->in.look, sizeof m->in.look);
    for (i = 0; i < m->n_tab; i++) {
        key = fx_key_text(key, m->tab_label[i]);
    }
    ac_tab_spots(&s, &m->in, m->n_tab, m->tab_label, m->tab_spot);
    if (fx_part_begin(c, &p, "options", key, 0, 0, m->in.w, m->in.h)) {
        draw_ground(c, &m->in);
        ac_black_side(c, BLACK_X, m->in.h, light);
        ac_tabs(c, &s, &ac_paper, &m->in, m->n_tab, m->tab_label, m->tab);
        fx_part_end(c, &p);
    }
    ac_text(c, (float)(m->in.safe_l + 18), 40.0f, m->help_title, AC_WHITE, light, UI_FONT_LARGE, 4);
    ac_text_wrapped(c, (float)(m->in.safe_l + 18), 66.0f, 168.0f, 17, 6, m->help, AC_WHITE, light, 3);
    measure(c, m, &s, &q);
    for (i = 0; i < m->n_row; i++) {
        draw_row(c, m, i, &s, &q);
    }
    draw_ends(c, m, &s);
    ac_page_top(c, &m->in, &m->top, AC_GREEN, AC_GREEN);
    if (m->question[0] != '\0') {
        const float top = ac_say_top(&m->in, 2);

        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 110);
        ac_answers(c, &m->in, &m->ask, top);
        ac_say_strip(c, &m->in, top);
        ac_text_wrapped(c, (float)(m->in.safe_l + 16), top + 9.0f, (float)(m->in.w - m->in.safe_l - m->in.safe_r - 40), AC_SAY_LINE, 2, m->question,
                        AC_WHITE, light, 4);
    }
    ac_hints(c, &m->in, &m->hints, AC_GREEN, light);
    m->panel.r.x = 0;
    m->panel.r.y = 0;
    m->panel.r.w = m->in.w;
    m->panel.r.h = m->in.h;
}
