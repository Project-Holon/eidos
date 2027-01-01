/*
 * games/bw2/themes/achroma/dex.c -- the Pokedex: who it is on the black side,
 * the picture in its field on the red ground, and on the paper the list, an
 * entry's four pages, the search or the new entry.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define BLACK_X 134.0f          /* the two edges on row 360, at 640 dots */
#define PAPER_X 272.0f
#define FIELD_Y 180.0f          /* the picture's field: its middle, half its width and height */
#define FIELD_W 56.0f
#define FIELD_H 70.0f
#define YELLOW 0xF8D840u
#define CYAN 0x40F0F8u
#define GREY 0x909090u
#define TOOTH 50.0f
#define ROWS 7
#define FOOT_ROW 317.0f

typedef struct Page {
    EidosUiCtx *c;
    UiDexPage *m;
    AcSheet s;
    int   light;
    float left, right;          /* where words begin and end */
    float mid;                  /* the field's middle */
    float foot;                 /* the key bar's top */
} Page;

static float middle(EidosUiCtx *c, float x, const char *t, int thirds)
{
    return x - fx_text_w(c, t, UI_FONT_LARGE, thirds) / 2.0f;
}

/* ---- the ground ---- */

static void draw_ground(EidosUiCtx *c, const UiPageIn *in)
{
    int i;

    ac_box(c, 0, 0, in->w, in->h, 0xB82010u);
    for (i = 0; i < in->w; i += 8) {
        ac_box(c, i, 0, 1, in->h, 0x801808u);
    }
    for (i = 0; i < in->h; i += 8) {
        ac_box(c, 0, i, in->w, 1, 0x801808u);
    }
}

/* A corner's bar: the dots x0 to x1 of the slope through the field's middle, the rows y0 to y1. */
static void corner_bar(EidosUiCtx *c, float x0, float x1, float y0, float y1)
{
    const float a = fminf(x0, x1), b = fmaxf(x0, x1), t = fminf(y0, y1), f = fmaxf(y0, y1);
    const float up = (FIELD_Y - t) * AC_LEAN, low = (FIELD_Y - f) * AC_LEAN;
    const FxPoint p[4] = { { a + up, t }, { b + up, t }, { b + low, f }, { a + low, f } };

    ac_shape(c, p, 4, YELLOW, YELLOW, 255, 0);
}

static void draw_field(EidosUiCtx *c, float mid)
{
    const float up = FIELD_H * AC_LEAN;
    const FxPoint p[4] = {
        { mid - FIELD_W + up, FIELD_Y - FIELD_H },
        { mid + FIELD_W + up, FIELD_Y - FIELD_H },
        { mid + FIELD_W - up, FIELD_Y + FIELD_H },
        { mid - FIELD_W - up, FIELD_Y + FIELD_H },
    };
    int i;

    ac_shape(c, p, 4, 0x202020u, 0x303030u, 255, 1);
    for (i = 0; i < 4; i++) {
        const float d = (i & 1) != 0 ? -1.0f : 1.0f, e = (i & 2) != 0 ? -1.0f : 1.0f;
        const float x = mid - d * (FIELD_W + 6.0f), y = FIELD_Y - e * (FIELD_H + 6.0f);

        corner_bar(c, x, x + d * 20.0f, y, y + e * 2.0f);
        corner_bar(c, x, x + d * 2.4f, y, y + e * 14.0f);
    }
}

/* ---- the picture ---- */

/*
 * One size for all, so that a small Pokemon looks small beside a big one.
 * Its standing picture's own pixels are centred in the field along the
 * slope, once; its feet stay there while it moves.
 */
static int place_of(const Page *p, float *x, float *foot)
{
    static struct { int species, form, gender, shiny; float x, foot; } was;
    const UiDexMon *q = &p->m->shown;
    const int gender = q->gender | (p->m->back ? UI_MON_BACK : 0);
    const float d = fx_dot(p->c, 4);
    int dx, dy, w, h, i, j, y0 = -1, y1 = -1;
    float lo = 1e9f, hi = -1e9f;
    const UiImage *im;

    if (was.species != q->species || was.form != q->form || was.gender != gender || was.shiny != q->shiny) {
        im = ui_mon_front_form_stand((u16)q->species, (u8)q->form, gender, q->shiny, 0, &dx, &dy, &w, &h);
        if (im == NULL || im->rgba == NULL) {
            return 0;
        }
        for (j = 0; j < im->h; j++) {
            for (i = 0; i < im->w; i++) {
                if (im->rgba[(j * im->w + i) * 4 + 3] != 0) {
                    y0 = y0 < 0 ? j : y0;
                    y1 = j;
                    lo = fminf(lo, (float)i + (float)j * AC_LEAN);
                    hi = fmaxf(hi, (float)(i + 1) + (float)(j + 1) * AC_LEAN);
                }
            }
        }
        if (y1 < 0) {
            return 0;
        }
        was.species = q->species;
        was.form = q->form;
        was.gender = gender;
        was.shiny = q->shiny;
        /* in the picture's dots, from the field's middle */
        was.foot = -((float)dy + (float)(y0 + y1 + 1) / 2.0f);
        was.x = -((float)dx + (lo + hi) / 2.0f) - (was.foot + (float)dy) * AC_LEAN;
    }
    *x = p->mid + was.x * d;
    *foot = FIELD_Y + was.foot * d;
    return 1;
}

static void draw_mon(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiDexMon *q = &p->m->shown;
    EidosUiRect saved;
    float x, foot;

    if (q->species == 0 || q->state == 0) {
        if (p->m->step != UI_DEX_OPENING) {
            fx_text(c, middle(c, p->mid, "?", 18), 130.0f, "?", 0xB8B8B8u, 0x101010, UI_FONT_LARGE, 18);
        }
        return;
    }
    if (!place_of(p, &x, &foot)) {
        return;
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, (int)(FIELD_Y - FIELD_H), p->m->in.w, (int)(2.0f * FIELD_H));
    fx_clip_left(c, p->mid - FIELD_W + FIELD_H * AC_LEAN, FIELD_Y - FIELD_H, AC_LEAN, 0.0f);
    fx_clip_right(c, p->mid + FIELD_W + FIELD_H * AC_LEAN, FIELD_Y - FIELD_H, AC_LEAN, 0.0f);
    (void)fx_mon(c, x, foot, (u16)q->species, (u8)q->form, q->gender | (p->m->back ? UI_MON_BACK : 0), q->shiny, p->m->move, 4, 0, 0, NULL);
    fx_clip_open(c);
    ui_pop(c, 0, 0, &saved);
}

/* ---- the black side ---- */

static void draw_band(const Page *p, float y, const char *name, const char *value)
{
    EidosUiCtx *c = p->c;
    const float e = BLACK_X + (360.0f - y) * AC_LEAN - 10.0f;
    const FxPoint q[4] = { { -10.0f, y }, { e, y }, { e - 20.0f * AC_LEAN, y + 20.0f }, { -10.0f, y + 20.0f } };
    const int light = !p->light;        /* the other way round than the side it lies on */

    ac_shape(c, q, 4, light ? 0xF8F8F8u : 0x383838u, light ? 0xE0E0D8u : 0x202020u, 255, 0);
    ac_text(c, p->left, y + 3.0f, name, AC_WHITE, light, UI_FONT_LARGE, 3);
    ac_text_right(c, e - 13.0f, y + 3.0f, value, AC_WHITE, light, 3);
}

static void draw_counts(const Page *p)
{
    const UiDexPage *m = p->m;
    char t[16];

    if (m->seen != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%d", m->seen);
        draw_band(p, 270.0f, m->seen_label, t);
        snprintf(t, sizeof t, "%d", m->owned);
        draw_band(p, 296.0f, m->owned_label, t);
    }
}

static void draw_who(const Page *p, int facts)
{
    float value;
    EidosUiCtx *c = p->c;
    const UiDexMon *q = &p->m->shown;
    const char *const name = q->name[0] != '\0' ? q->name : "-----";
    const float room = BLACK_X + 290.0f * AC_LEAN - 10.0f - p->left;
    const int size = ac_size_for(c, name, room, 6);
    char t[24];

    if (q->species == 0) {
        return;
    }
    snprintf(t, sizeof t, ui_trf("No.%03d"), q->number);
    ac_text(c, p->left, 36.0f, t, YELLOW, p->light, UI_FONT_LARGE, 3);
    ac_text(c, p->left, size == 6 ? 48.0f : 52.0f, name, AC_WHITE, p->light, UI_FONT_LARGE, size);
    if (!facts || q->state == 0) {
        return;
    }
    ac_text(c, p->left, 82.0f, q->kind, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    ac_type(c, p->left, 104.0f, q->type1);
    ac_type(c, p->left + 36.0f, 104.0f, q->type2);
    /* the numbers stand behind the longer of the two words ("GR\xC3\x96SSE") */
    value = fx_text_w(c, ui_tr("HT"), UI_FONT_LARGE, 3);
    value = p->left + fmaxf(28.0f, fmaxf(value, fx_text_w(c, ui_tr("WT"), UI_FONT_LARGE, 3)) + 6.0f);
    ac_text(c, p->left, 128.0f, ui_tr("HT"), GREY, p->light, UI_FONT_LARGE, 3);
    ac_text(c, value, 128.0f, q->height[0] != '\0' ? q->height : "?", AC_WHITE, p->light, UI_FONT_LARGE, 3);
    ac_text(c, p->left, 146.0f, ui_tr("WT"), GREY, p->light, UI_FONT_LARGE, 3);
    ac_text(c, value, 146.0f, q->weight[0] != '\0' ? q->weight : "?", AC_WHITE, p->light, UI_FONT_LARGE, 3);
}

/* What the page asks or says, in the search. */
static void draw_heading(const Page *p)
{
    EidosUiCtx *c = p->c;
    const AcPara words = { NULL, p->left, 74.0f, p->left + 158.0f, 17.0f, 4, 3, 0, AC_WHITE, p->light };

    ac_text(c, p->left, 38.0f, p->m->heading, AC_WHITE, p->light, UI_FONT_LARGE, ac_size_for(c, p->m->heading, 200.0f, 6));
    ac_para(c, &words, p->m->said);
}

/* ---- the list ---- */

static void draw_list(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const int tight = m->in.large_bars && m->in.h < 372;
    const float first = tight ? 52.0f : 48.0f, step = tight ? 41.0f : 44.0f, over = (float)m->slide * step / 256.0f;
    const int rows = m->in.h > 372 ? (int)((p->foot - first + step / 2.0f) / step) : ROWS;
    EidosUiRect saved;
    int i, thirds = 6;
    char t[16];

    m->seen_rows = rows > 12 ? 12 : rows;
    m->list.r.x = (int)ac_edge(&p->s, first - 18.0f);
    m->list.r.y = (int)(first - step / 2.0f);
    m->list.r.w = m->in.w - m->list.r.x;
    m->list.r.h = (int)step * m->seen_rows;
    m->list.lean_l = AC_LEAN;
    for (i = 0; i < m->n_row; i++) {
        thirds = ac_size_for(c, m->row[i].name, p->right - 28.0f - ac_edge(&p->s, first + (float)i * step) - TOOTH - 34.0f, thirds);
    }
    if (m->slide != 0) {
        ui_push(c, 0, 0, &saved);
        ui_clip(c, 0, AC_BAR_H(m->in.large_bars), m->in.w, (int)p->foot - AC_BAR_H(m->in.large_bars));
    }
    for (i = 0; i < m->n_row; i++) {
        UiDexRow *r = &m->row[i];
        const int chosen = i == m->cur;
        const float my = first + (float)i * step - over, e = ac_edge(&p->s, my), x = e + TOOTH + 8.0f;
        const float end = ac_list_row(c, &p->s, &m->in, my, 36.0f, TOOTH, chosen ? AC_RUN(m->cur_age) : 0.0f, AC_RED, &r->spot);
        const UiImage *const ball = r->state == 2 ? ac_picture("ball-0") : NULL;

        snprintf(t, sizeof t, "%03d", r->number);
        if (chosen) {
            ac_text(c, x, my - 6.0f, t, YELLOW, 0, UI_FONT_LARGE, 3);
        } else {
            ac_ink(c, &ac_paper, x, my - 6.0f, t, UI_FONT_LARGE, 3);
        }
        ac_row_text(c, &ac_paper, end, my, floorf(x + 26.0f), my - (thirds == 6 ? 14.0f : thirds == 4 ? 11.0f : 7.0f),
                    r->name[0] != '\0' ? r->name : "-----", thirds);
        ac_fit(c, e, my, my, TOOTH, 8.0f, r->icon);
        if (ball != NULL) {
            fx_image(c, p->right - 12.0f - (float)ball->w / 2.0f, my - (float)ball->h / 2.0f, ball, 3, 255, 0, 0);
        }
    }
    if (m->slide != 0) {
        ui_pop(c, 0, 0, &saved);
    }
    if (m->first > 0) {
        ac_arrow(c, p->right - 28.0f, first - 21.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + m->seen_rows < m->n) {
        ac_arrow(c, p->right - 28.0f, first + (float)m->seen_rows * step - step + 21.5f, 4.0f, 1, 0x606060u);
    }
    if (m->results && m->n < m->seen_rows) {
        const float y = first + (float)m->n * step + 14.0f;
        char said[96];

        snprintf(said, sizeof said, "%d %s", m->n, m->said);
        ac_ink_in(c, ac_edge(&p->s, y) + 18.0f, y - 10.0f, said, 0x606060u, 4);
    }
}

/* ---- an entry's pages ---- */

/* The tabs along the paper's head. */
static void draw_tabs(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const float y = m->in.large_bars ? 30.0f : 28.0f, first = ac_edge(&p->s, y + 12.5f) + 10.0f, end = p->right + 2.0f;
    const float wide = (end - first - 3.0f * (UI_DEX_TABS - 1)) / UI_DEX_TABS;
    int i, thirds = 4;

    for (i = 0; i < UI_DEX_TABS; i++) {
        thirds = ac_size_for(c, m->tab[i].label, wide - 16.0f, thirds);
    }
    for (i = 0; i < UI_DEX_TABS; i++) {
        const int chosen = i == m->cur_tab, light = p->light && !chosen;
        const u32 rgb = m->tab[i].off ? GREY : chosen ? AC_WHITE : 0xE8E8E8u;
        AcCard k = { 0 };

        k.x0 = first + (float)i * (wide + 3.0f);
        k.x1 = k.x0 + wide;
        k.y = y;
        k.h = 25.0f;
        k.paint = chosen ? AC_CHOSEN : AC_REST;
        k.upright1 = i == UI_DEX_TABS - 1;
        k.light = p->light;
        ac_card(c, &k, &ac_paper);
        ac_text(c, middle(c, (k.x0 + k.x1) / 2.0f, m->tab[i].label, thirds), y + (thirds == 4 ? 4.0f : 7.0f), m->tab[i].label, rgb, light,
                UI_FONT_LARGE, thirds);
        m->tab[i].spot.r.x = (int)(k.x0 + 12.5f * AC_LEAN);
        m->tab[i].spot.r.y = (int)y;
        m->tab[i].spot.r.w = (int)wide;
        m->tab[i].spot.r.h = 25;
        m->tab[i].spot.lean_l = AC_LEAN;
        m->tab[i].spot.lean_r = k.upright1 ? 0.0f : AC_LEAN;
    }
}

/* The white card with a cut corner. */
static void paper_card(const Page *p, float y0, float y1)
{
    EidosUiCtx *c = p->c;
    const float a = ac_edge(&p->s, y0) + 14.0f, b = ac_edge(&p->s, y1) + 14.0f, r = p->right;
    const FxPoint rim[5] = { { a, y0 }, { r - 22.0f, y0 }, { r, y0 + 22.0f }, { r, y1 }, { b, y1 } };
    const FxPoint face[5] = {
        { a + 1.5f, y0 + 2.0f }, { r - 23.0f, y0 + 2.0f }, { r - 2.0f, y0 + 23.0f }, { r - 2.0f, y1 - 2.0f }, { b + 2.5f, y1 - 2.0f },
    };

    ac_shape(c, rim, 5, AC_INK, AC_INK, 255, 0);
    ac_shape(c, face, 5, 0xF8F8F8u, 0xE8E8E8u, 255, 0);
}

static void draw_facts(const Page *p, float x, float y, int icon_size)
{
    EidosUiCtx *c = p->c;
    const UiDexMon *q = &p->m->shown;
    const UiImage *const im = ui_mon_icon((u16)q->species, (u8)q->form, q->gender, 0);
    const int size = ac_size_for(c, q->name, p->right - 8.0f - x, 6);
    char t[16];

    if (im != NULL && q->state != 0) {
        fx_image(c, x - (icon_size == 4 ? 46.0f : 34.0f), y - (icon_size == 4 ? 8.0f : 10.0f), im, icon_size, 255, 0, 0);
    }
    snprintf(t, sizeof t, "%03d", q->number);
    ac_ink_in(c, x, y, t, 0x787878u, icon_size);
    ac_ink(c, &ac_paper, x, y + 12.0f + (size == 6 ? 0.0f : 4.0f), q->name[0] != '\0' ? q->name : "-----", UI_FONT_LARGE, size);
}

static void draw_types(const Page *p, float right, float y)
{
    const UiDexMon *q = &p->m->shown;

    if (q->type2 != UI_NO_VALUE) {
        ac_type(p->c, right - 68.0f, y, q->type1);
        ac_type(p->c, right - 32.0f, y, q->type2);
    } else {
        ac_type(p->c, right - 32.0f, y, q->type1);
    }
}

static void draw_info(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiDexMon *q = &p->m->shown;
    const float a = ac_edge(&p->s, 140.0f) + 18.0f, foot = p->foot < 345.0f ? 322.0f : 316.0f;
    const AcPara words = { NULL, ac_edge(&p->s, 286.0f) + 26.0f, 236.0f, p->right - 2.0f, 25.0f, 3, 4, 0, AC_WHITE, p->light };

    paper_card(p, 70.0f, 208.0f);
    draw_facts(p, a + 62.0f, 80.0f, 3);
    ac_ink(c, &ac_paper, a + 20.0f, 128.0f, q->kind, UI_FONT_LARGE, 3);
    draw_types(p, p->right - 12.0f, 128.0f);
    if (q->state != 0) {
        ac_ink_in(c, a + 10.0f, 154.0f, ui_tr("HT"), 0x787878u, 3);
        ac_ink_right(c, p->right - 12.0f, 154.0f, q->height[0] != '\0' ? q->height : "?", 3);
        ac_ink_in(c, a + 4.0f, 178.0f, ui_tr("WT"), 0x787878u, 3);
        ac_ink_right(c, p->right - 12.0f, 178.0f, q->weight[0] != '\0' ? q->weight : "?", 3);
    }
    ac_panel(c, &p->s, &p->m->in, 226.0f, foot, 8.0f);
    ac_para(c, &words, q->text);
}

/* ---- AREA ---- */

#define MAP_Y 82.0f
#define MAP_W 254               /* what shows of the map's 256 dots */
#define MAP_H 168

static void draw_pin(EidosUiCtx *c, float x, float y)
{
    const FxPoint rim[3] = { { x - 7.0f, y - 13.0f }, { x + 7.0f, y - 13.0f }, { x, y + 1.0f } };
    const FxPoint face[3] = { { x - 5.0f, y - 12.0f }, { x + 5.0f, y - 12.0f }, { x, y - 2.0f } };

    fx_poly(c, rim, 3, AC_BLACK, AC_BLACK, 255, FX_SOFT);
    fx_poly(c, face, 3, AC_CAP_TOP(AC_RED), AC_RED, 255, FX_SOFT);
}

/* The cursor on the map: four corners round a place. */
static void draw_look(EidosUiCtx *c, float x, float y)
{
    int i;

    for (i = 0; i < 4; i++) {
        const float d = (i & 1) != 0 ? -1.0f : 1.0f, e = (i & 2) != 0 ? -1.0f : 1.0f;
        const float a = x - d * 10.0f, b = y - e * 10.0f;
        const float l = fminf(a, a + d * 7.0f), t = fminf(b, b + e * 7.0f), n = fminf(a, a + d * 2.0f), u = fminf(b, b + e * 2.0f);
        const FxPoint flat[4] = { { l, u }, { l + 7.0f, u }, { l + 7.0f, u + 2.0f }, { l, u + 2.0f } };
        const FxPoint tall[4] = { { n, t }, { n + 2.0f, t }, { n + 2.0f, t + 7.0f }, { n, t + 7.0f } };

        ac_shape(c, flat, 4, YELLOW, YELLOW, 255, 0);
        ac_shape(c, tall, 4, YELLOW, YELLOW, 255, 0);
    }
}

static void draw_season(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const float x = ac_edge(&p->s, 68.0f) + 18.0f;
    char t[48];

    if (m->season[0] != '\0') {
        const float end = x + 14.0f + fx_text_w(c, m->season, UI_FONT_LARGE, 4);

        ac_arrow(c, x + 4.0f, 69.0f, 4.0f, 2, AC_RED);
        ac_ink(c, &ac_paper, x + 14.0f, 59.0f, m->season, UI_FONT_LARGE, 4);
        ac_arrow(c, end + 10.0f, 69.0f, 4.0f, 3, AC_RED);
        m->season_less.r.x = (int)x - 6;
        m->season_less.r.w = (int)((end - x) / 2.0f) + 6;
        m->season_more.r.x = m->season_less.r.x + m->season_less.r.w;
        m->season_more.r.w = (int)end + 20 - m->season_more.r.x;
        m->season_less.r.y = m->season_more.r.y = 58;
        m->season_less.r.h = m->season_more.r.h = 21;
    }
    if (m->unknown[0] == '\0' && m->n_place > 0) {
        snprintf(t, sizeof t, m->n_place == 1 ? ui_trf("%d place") : ui_trf("%d places"), m->n_place);
        ac_ink_in(c, p->right - 6.0f - fx_text_w(c, t, UI_FONT_LARGE, 4), 59.0f, t, 0x606060u, 4);
    }
}

/* The names of the places: two columns, more of them in smaller letters, and page after page. */
static void draw_places(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiDexPage *m = p->m;
    const int few = m->n_place <= 6, cols = few ? 2 : 3, rows = few ? 3 : 4, thirds = few ? 4 : 3, page = cols * rows;
    const int pages = (m->n_place + page - 1) / page, from = pages > 0 ? (int)(m->shown_age / 150u) % pages * page : 0;
    const float step = few ? 25.0f : 18.0f, top = 262.0f + (few ? 8.0f : 5.0f);
    int i;

    for (i = from; i < m->n_place && i < from + page; i++) {
        const int col = (i - from) % cols, row = (i - from) / cols;
        const float y = top + (float)row * step, x = ac_edge(&p->s, y + 10.0f) + 16.0f;
        const float wide = (p->right - 6.0f - ac_edge(&p->s, 285.0f) - 16.0f) / (float)cols;
        const int size = ac_size_for(c, m->place[i].name, wide - 6.0f, thirds);

        ac_text(c, x + (float)col * wide, y + (size < thirds ? 3.0f : 0.0f), m->place[i].name, AC_WHITE, p->light, UI_FONT_LARGE, size);
    }
}

/* The place under the cursor, and how the Pokemon is met there. */
static void draw_looked(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiDexPage *m = p->m;
    static const char *const how[3] = { " in grass or caves", " on water", " by fishing" };
    const float x = ac_edge(&p->s, 285.0f) + 16.0f;
    float at = ac_edge(&p->s, 305.0f) + 16.0f;
    int i;

    ac_text(c, x, 270.0f, m->look_name, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    for (i = 0; i < 3; i++) {
        const char *t = ui_tr(how[i]);

        if ((m->look_kinds & (1 << i)) != 0) {
            t += *t == ' ';
            ac_text(c, at, 298.0f, t, YELLOW, p->light, UI_FONT_LARGE, 3);
            at += fx_text_w(c, t, UI_FONT_LARGE, 3) + 16.0f;
        }
    }
}

static void draw_area(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const float x = p->right - (float)MAP_W;
    EidosUiRect saved;
    int i;

    draw_season(p);
    ac_box(c, (int)x - 2, (int)MAP_Y - 2, MAP_W + 4, MAP_H + 4, AC_INK);
    ui_push(c, 0, 0, &saved);
    ui_clip(c, (int)x, (int)MAP_Y, MAP_W, MAP_H);
    if (m->map != NULL) {
        fx_image(c, x, MAP_Y, m->map, 3, 255, 0, 0);
    }
    for (i = 0; i < m->n_place; i++) {
        draw_pin(c, x + (float)m->place[i].x, MAP_Y + (float)m->place[i].y);
    }
    if (m->looking && m->look_x != UI_NO_VALUE) {
        draw_look(c, x + (float)m->look_x, MAP_Y + (float)m->look_y);
    }
    ui_pop(c, 0, 0, &saved);
    m->map_spot.r.x = (int)x;
    m->map_spot.r.y = (int)MAP_Y;
    m->map_spot.r.w = 256;
    m->map_spot.r.h = MAP_H;
    if (m->unknown[0] != '\0') {
        const float mid = x + (float)MAP_W / 2.0f;
        const FxPoint veil[4] = { { x, MAP_Y }, { x + (float)MAP_W, MAP_Y }, { x + (float)MAP_W, MAP_Y + (float)MAP_H }, { x, MAP_Y + (float)MAP_H } };
        const FxPoint bar[4] = { { mid - 95.0f, 150.0f }, { mid + 107.0f, 150.0f }, { mid + 97.0f, 182.0f }, { mid - 105.0f, 182.0f } };

        ac_shape(c, veil, 4, 0x080810u, 0x080810u, 120, 0);
        ac_shape(c, bar, 4, p->light ? 0xD0D0C8u : 0x383838u, p->light ? 0xC0C0B8u : 0x282828u, 255, !p->light);
        ac_text(c, middle(c, mid + 1.0f, m->unknown, 4), 156.0f, m->unknown, AC_WHITE, p->light, UI_FONT_LARGE, 4);
        return;
    }
    ac_panel(c, &p->s, &m->in, 262.0f, p->foot + 5.0f, 8.0f);
    if (m->looking) {
        draw_looked(p);
    } else {
        draw_places(p);
    }
}

/* ---- CRY ---- */

#define BOX_TOP 70.0f
#define BOX_FOOT 212.0f
#define WAVE_Y 141.0f

static void draw_wave(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiDexPage *m = p->m;
    const float l = ac_edge(&p->s, BOX_TOP) + 14.0f, l2 = ac_edge(&p->s, BOX_FOOT) + 14.0f, r = p->right;
    const FxPoint rim[4] = { { l, BOX_TOP }, { r, BOX_TOP }, { r, BOX_FOOT }, { l2, BOX_FOOT } };
    const FxPoint face[4] = { { l + 2.0f, BOX_TOP + 2.0f }, { r - 2.0f, BOX_TOP + 2.0f }, { r - 2.0f, BOX_FOOT - 2.0f }, { l2 + 3.0f, BOX_FOOT - 2.0f } };
    const int x0 = (int)l + 8, x1 = (int)r - 4, n = m->n_wave;
    const int played = m->cry_on && m->cry_ms > 0 ? x0 + (int)((float)(x1 - x0) * fminf(1.0f, (float)m->cry_at / (float)m->cry_ms)) : x0;
    int x, y;

    ac_shape(c, rim, 4, AC_INK, AC_INK, 255, 0);
    ac_shape(c, face, 4, 0x101820u, 0x182838u, 255, 0);
    for (y = 80; y < 210; y += 8) {
        const int from = (int)(ac_edge(&p->s, (float)y) + 18.0f);

        ac_box(c, from, y, (int)r - 6 - from, 1, 0x284058u);
    }
    for (x = x0; x < x1; x += 3) {
        int k, k1, lo = 0, hi = 0;

        /* the columns this bar stands for */
        k = n > 0 ? (x - x0) * n / (x1 - x0) : 0;
        k1 = n > 0 ? (x + 3 - x0) * n / (x1 - x0) : 0;
        for (; k <= k1 && k < n; k++) {
            lo = m->wave_lo[k] < lo ? m->wave_lo[k] : lo;
            hi = m->wave_hi[k] > hi ? m->wave_hi[k] : hi;
        }
        hi = hi < 1 ? 1 : hi;
        lo = lo > -1 ? -1 : lo;
        ac_box(c, x, (int)WAVE_Y - hi, 2, hi - lo, x < played ? CYAN : 0x3868A0u);
    }
    if (m->cry_on) {
        ac_box(c, played, (int)BOX_TOP + 6, 1, (int)(BOX_FOOT - BOX_TOP) - 10, YELLOW);
    }
}

static void draw_cry(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    UiPageButton *const b[2] = { &m->play, &m->stop };
    const float y = 240.0f;
    char t[24];

    draw_wave(p);
    if (m->cry_ms > 0) {
        snprintf(t, sizeof t, "%d.%d s", m->cry_ms / 1000, m->cry_ms % 1000 / 100);
    } else {
        snprintf(t, sizeof t, "---");
    }
    ac_shade(c, &p->s, &m->in, y - 12.0f, y + 12.0f);
    ac_ink_in(c, ac_edge(&p->s, y) + 20.0f, y - 10.0f, ui_tr("LENGTH"), 0x505050u, 4);
    ac_ink_right(c, p->right - 6.0f, y - 10.0f, t, 4);
    ac_pair(c, &p->s, &m->in, ac_foot_row(&m->in, FOOT_ROW), b, AC_RED);
}

/* ---- FORMS ---- */

typedef struct FormCard {
    int   i;
    float x0, x1, y, h;
    int   upright, chosen, small;
    int   size;                 /* the picture's, where it has room */
} FormCard;

static void draw_form(const Page *p, const FormCard *k)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const int species = m->shown.species, form = m->form[k->i].form, gender = m->form[k->i].gender, shiny = m->form[k->i].shiny;
    const int light = p->light && !k->chosen;
    const float mid = (k->x0 + k->x1) / 2.0f, low = k->y + k->h, word = low - (k->h > 100.0f ? 24.0f : 20.0f);
    int thirds = k->h > 100.0f ? 4 : 3;
    AcCard q = { 0 };
    UiSpot *s = &m->form[k->i].spot;

    q.x0 = k->x0;
    q.x1 = k->x1;
    q.y = k->y;
    q.h = k->h;
    q.paint = k->chosen ? AC_CHOSEN : AC_REST;
    q.upright1 = k->upright;
    q.light = p->light;
    ac_card(c, &q, &ac_paper);
    if (k->small) {
        const UiImage *const im = ui_mon_icon((u16)species, (u8)form, gender, 0);

        if (im != NULL) {
            fx_image(c, mid - 16.0f, k->y + k->h / 2.0f - 18.0f, im, 3, 255, 0, 0);
        }
    } else {
        FxBox box;
        const float foot = word - 2.0f, room = foot - k->y - 3.0f;
        int size = k->size;

        if (fx_mon(NULL, mid, foot, (u16)species, (u8)form, gender, shiny, 0, 3, 0, 0, &box)) {
            EidosUiRect saved;

            /* the picture's own pixels stand on the words, in the middle of the card's slope */
            while (size > (k->h > 100.0f ? 3 : 2) && (box.h * fx_dot(c, size) > room || box.w * fx_dot(c, size) > k->x1 - k->x0 - 24.0f)) {
                size--;
            }
            ui_push(c, 0, 0, &saved);
            ui_clip(c, 0, (int)k->y + 3, m->in.w, (int)k->h - 6);
            (void)fx_mon(c, mid + (mid - box.x - box.w / 2.0f) * fx_dot(c, size) + (k->h / 2.0f - (foot - box.h / 2.0f - k->y)) * AC_LEAN,
                         foot - (box.y + box.h - foot) * fx_dot(c, size), (u16)species, (u8)form, gender, shiny, 0, size, 0, 0, NULL);
            ui_pop(c, 0, 0, &saved);
        }
        while (thirds > 3 && fx_text_w(c, m->form[k->i].name, UI_FONT_LARGE, thirds) > k->x1 - k->x0 - 16.0f) {
            thirds--;
        }
        ac_text(c, middle(c, mid - (k->h / 2.0f - 12.0f) * AC_LEAN, m->form[k->i].name, thirds), word, m->form[k->i].name, AC_WHITE, light,
                UI_FONT_LARGE, thirds);
    }
    s->r.x = (int)(k->x0 + k->h / 2.0f * AC_LEAN);
    s->r.y = (int)k->y;
    s->r.w = (int)(k->x1 - k->x0 - (k->upright ? k->h / 2.0f * AC_LEAN : 0.0f));
    s->r.h = (int)k->h;
    s->lean_l = AC_LEAN;
    s->lean_r = k->upright ? 0.0f : AC_LEAN;
}

/* Rows of cards from the paper's edge to its end. */
static void form_row(const Page *p, const int *who, int n, int cols, float y, float h, int small)
{
    const UiDexPage *m = p->m;
    const float first = ac_edge(&p->s, y + h / 2.0f) + 16.0f, wide = (p->right - 2.0f - first - 6.0f * (float)(cols - 1)) / (float)cols;
    int i;

    for (i = 0; i < n; i++) {
        FormCard k;

        k.i = who[i];
        k.x0 = first + (float)i * (wide + 6.0f);
        k.x1 = k.x0 + wide;
        k.y = y;
        k.h = h;
        k.upright = i == cols - 1;
        k.chosen = who[i] == m->cur_form;
        k.small = small;
        k.size = cols == 1 ? 6 : 4;
        draw_form(p, &k);
    }
}

#define SMALL_COLS 5
#define SMALL_ROWS 4

static void draw_forms(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const UiDexMon *q = &m->shown;
    const float x = ac_edge(&p->s, 285.0f) + 16.0f;
    int who[SMALL_COLS], i, k;
    char t[96];

    m->form_first = 0;
    m->form_cols = 2;
    if (m->n_form <= 0) {
        return;
    }
    if (m->other_form >= 0) {
        who[0] = m->cur_form;
        who[1] = m->other_form;
        form_row(p, who, 2, 2, 66.0f, 182.0f, 0);
    } else if (m->n_form <= 4) {
        const int rows = (m->n_form + 1) / 2, cols = m->n_form < 2 ? 1 : 2;

        m->form_cols = cols;
        for (i = 0; i < rows; i++) {
            who[0] = i * 2;
            who[1] = i * 2 + 1;
            form_row(p, who, m->n_form - i * 2 < 2 ? 1 : cols, cols, 66.0f + (float)i * 96.0f, rows == 1 ? 182.0f : 92.0f, 0);
        }
    } else {
        const int rows = (m->n_form + SMALL_COLS - 1) / SMALL_COLS, at = m->cur_form / SMALL_COLS;
        const int top = rows > SMALL_ROWS ? at < 1 ? 0 : at > rows - SMALL_ROWS + 1 ? rows - SMALL_ROWS : at - 1 : 0;

        m->form_cols = SMALL_COLS;
        m->form_first = top * SMALL_COLS;
        for (i = 0; i < SMALL_ROWS; i++) {
            for (k = 0; k < SMALL_COLS && (top + i) * SMALL_COLS + k < m->n_form; k++) {
                who[k] = (top + i) * SMALL_COLS + k;
            }
            if (k > 0) {
                form_row(p, who, k, SMALL_COLS, 64.0f + (float)i * 47.0f, 43.0f, 1);
            }
        }
        if (top > 0) {
            ac_arrow(c, p->right - 28.0f, 60.0f, 4.0f, 0, 0x606060u);
        }
        if (top + SMALL_ROWS < rows) {
            ac_arrow(c, p->right - 28.0f, 256.0f, 4.0f, 1, 0x606060u);
        }
    }
    ac_panel(c, &p->s, &m->in, 266.0f, p->foot + 5.0f, 8.0f);
    ac_text(c, x, 275.0f, q->kind[0] != '\0' ? q->kind : q->name, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    if (m->other_form >= 0) {
        snprintf(t, sizeof t, "%s / %s", m->form[m->cur_form].name, m->form[m->other_form].name);
    } else {
        snprintf(t, sizeof t, "%s", m->form[m->cur_form].name);
    }
    if (strcmp(t, q->name) != 0) {
        ac_text(c, ac_edge(&p->s, 305.0f) + 16.0f, 299.0f, t, YELLOW, p->light, UI_FONT_LARGE, 3);
    }
    snprintf(t, sizeof t, "%d/%d", m->cur_form + 1, m->n_form);
    ac_text_right(c, p->right - 6.0f, 278.0f, t, AC_WHITE, p->light, 3);
}

/* ---- the search ---- */

static void draw_search(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    UiPageButton *const b[2] = { &m->start, &m->reset };
    const float step = m->in.large_bars && m->in.h < 372 ? 44.0f : 46.0f;
    int i;

    for (i = 0; i < UI_DEX_FIELDS; i++) {
        const int chosen = i == m->cur_field, light = p->light && !chosen;
        const float my = 52.0f + (float)i * step;
        const float x = ac_folder(c, &p->s, &m->in, my, 40.0f, 54.0f, chosen, AC_RED, NULL, &m->field[i].spot) + 28.0f;
        const char *const value = m->field[i].value[0] != '\0' ? m->field[i].value : "--";
        const float name = fx_text_w(c, m->field[i].label, UI_FONT_LARGE, 4);
        const int thirds = ac_size_for(c, value, p->right - 36.0f - x - name - 12.0f, 4);

        ac_text(c, x, my - 8.0f, m->field[i].label, AC_WHITE, light, UI_FONT_LARGE, 4);
        if (m->field[i].shape != NULL) {
            const UiImage *const im = m->field[i].shape;

            fx_image(c, p->right - 36.0f - (float)im->w, my - (float)im->h / 2.0f, im, 3, 255, 0, 0);
        } else {
            ac_text_right(c, p->right - 36.0f, my - (thirds == 4 ? 8.0f : 5.0f), value, light ? 0x1060A0u : CYAN, light, thirds);
        }
        ac_arrow(c, p->right - 18.0f, my + 2.0f, 4.0f, 3, light ? AC_INK : AC_WHITE);
    }
    ac_pair(c, &p->s, &m->in, ac_foot_row(&m->in, FOOT_ROW), b, AC_RED);
}

static void draw_picks(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    UiPageButton *const b[2] = { &m->done, NULL };
    const int n = m->n_pick, shapes = n > 0 && m->pick[0].shape != NULL;
    const int cols = shapes ? 5 : n <= 6 ? 1 : n <= 12 ? 2 : n <= 18 ? 3 : 6, rows = (n + cols - 1) / cols;
    const float all = ac_foot_row(&m->in, FOOT_ROW) - 24.0f - 30.0f, step = rows > 0 ? fminf(shapes ? 64.0f : 44.0f, floorf(all / (float)rows)) : 44.0f;
    const float h = step - (step < 40.0f ? 5.0f : 8.0f);
    int i, thirds = 4;

    m->pick_cols = cols;
    for (i = 0; i < n && !shapes; i++) {       /* one word too long: all of them smaller */
        thirds = ac_size_for(c, m->pick[i].text, (p->right - ac_edge(&p->s, 30.0f) - 14.0f) / (float)cols - 11.0f, thirds);
    }
    for (i = 0; i < n; i++) {
        UiDexPick *q = &m->pick[i];
        const int col = i % cols, chosen = i == m->cur_pick, light = p->light && !chosen;
        const float y = 30.0f + (float)(i / cols) * step, my = y + h / 2.0f, first = ac_edge(&p->s, my) + 14.0f;
        const float wide = (p->right - first - 5.0f * (float)(cols - 1)) / (float)cols;
        AcCard k = { 0 };

        k.x0 = first + (float)col * (wide + 5.0f);
        k.x1 = k.x0 + wide;
        k.y = y;
        k.h = h;
        k.cap = 7.0f;
        k.cap_rgb = q->type != UI_NO_VALUE ? ac_type_rgb(q->type) : q->marked ? YELLOW : AC_RED;
        k.paint = chosen ? AC_CHOSEN : AC_REST;
        k.upright1 = col == cols - 1;
        k.light = p->light;
        ac_card(c, &k, &ac_paper);
        if (q->shape != NULL) {
            fx_image(c, (k.x0 + k.x1) / 2.0f + 4.0f - (float)q->shape->w / 2.0f, my - (float)q->shape->h / 2.0f, q->shape, 3, 255, 0, 0);
        } else {
            ac_text(c, middle(c, (k.x0 + k.x1) / 2.0f + 4.0f, q->text, thirds), my - (thirds == 4 ? 9.0f : 6.0f), q->text, q->marked ? YELLOW : AC_WHITE, light, UI_FONT_LARGE, thirds);
        }
        if (q->marked) {
            ac_box(c, (int)(k.x1 - (k.upright1 ? 9.0f : 11.0f)), (int)(y + h) - 9, 5, 5, AC_BLACK);
            ac_box(c, (int)(k.x1 - (k.upright1 ? 9.0f : 11.0f)) + 1, (int)(y + h) - 8, 3, 3, YELLOW);
        }
        q->spot.r.x = (int)(k.x0 + h / 2.0f * AC_LEAN);
        q->spot.r.y = (int)y;
        q->spot.r.w = (int)(wide - (k.upright1 ? h / 2.0f * AC_LEAN : 0.0f));
        q->spot.r.h = (int)h;
        q->spot.lean_l = AC_LEAN;
        q->spot.lean_r = k.upright1 ? 0.0f : AC_LEAN;
    }
    ac_pair(c, &p->s, &m->in, ac_foot_row(&m->in, FOOT_ROW), b, AC_RED);
}

static void draw_picked(const Page *p)
{
    const UiDexPage *m = p->m;
    const int two = m->picked_label[1][0] != '\0';
    int i;

    for (i = 0; i < 2; i++) {
        if (m->picked_label[i][0] != '\0') {
            draw_band(p, two && i == 0 ? 270.0f : 296.0f, m->picked_label[i], m->picked[i][0] != '\0' ? m->picked[i] : "--");
        }
    }
}

static void draw_answer(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    UiPageButton *const b[2] = { &m->done, NULL };
    const float y = 170.0f, x = ac_edge(&p->s, y) + 70.0f;
    char t[96];

    if (m->searching != UI_NO_VALUE) {
        const float end = p->right - 40.0f;

        ac_ink_in(c, x, y - 24.0f, m->said, 0x505050u, 4);
        ac_strip(c, x - 6.0f, end, y, 12.0f, 0.0f, AC_INK, AC_INK);
        ac_strip(c, x - 6.0f, x - 6.0f + (end - x + 6.0f) * (float)m->searching / 1000.0f, y, 12.0f, 2.0f, AC_CAP_TOP(AC_RED), AC_CAP_LOW(AC_RED));
        return;
    }
    if (m->found > 0) {
        snprintf(t, sizeof t, "%d %s", m->found, m->said);
    } else {
        snprintf(t, sizeof t, "%s", m->said);
    }
    ac_ink_in(c, x, y - 10.0f, t, 0x505050u, 4);
    if (m->done.shown) {
        ac_pair(c, &p->s, &m->in, ac_foot_row(&m->in, FOOT_ROW), b, AC_RED);
    }
}

/* ---- the new entry ---- */

static void draw_yes_no(const Page *p)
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
    ac_pair(p->c, &p->s, &p->m->in, ac_foot_row(&p->m->in, FOOT_ROW), q, AC_RED);
    for (i = 0; i < a->n && i < 2; i++) {
        a->spot[i] = b[i].spot;
    }
}

static void draw_new(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiDexPage *m = p->m;
    const UiDexMon *q = &m->shown;
    const float a = ac_edge(&p->s, 84.0f) - 6.0f;
    const AcPara words = { &p->s, 18.0f, 226.0f, p->right - 4.0f, 25.0f, 4, 4, 0, AC_WHITE, p->light };
    const u32 ink = p->light ? AC_INK : AC_WHITE, accent = p->light ? AC_RED : YELLOW;
    const s32 shadow = p->light ? 0xB8B8B0 : (s32)AC_BLACK;
    int i;

    if (m->news[0] != '\0') {
        ac_panel(c, &p->s, &m->in, 40.0f, 70.0f, 8.0f);
        ac_text(c, ac_edge(&p->s, 55.0f) + 18.0f, 45.0f, m->news, YELLOW, p->light, UI_FONT_LARGE,
                ac_size_for(c, m->news, p->right - ac_edge(&p->s, 55.0f) - 18.0f, 4));
    }
    paper_card(p, 84.0f, 196.0f);
    draw_facts(p, a + 70.0f, 96.0f, 4);
    ac_ink(c, &ac_paper, a + 20.0f, 146.0f, q->kind, UI_FONT_LARGE, 4);
    draw_types(p, p->right - 16.0f, 150.0f);
    if (q->height[0] != '\0') {
        ac_ink_in(c, a + 8.0f, 170.0f, ui_tr("HT"), 0x787878u, 4);
        ac_ink(c, &ac_paper, a + fmaxf(36.0f, 14.0f + fx_text_w(c, ui_tr("HT"), UI_FONT_LARGE, 4)), 170.0f, q->height, UI_FONT_LARGE, 4);
    }
    if (q->weight[0] != '\0') {
        ac_ink_in(c, a + 116.0f, 170.0f, ui_tr("WT"), 0x787878u, 4);
        ac_ink_right(c, p->right - 12.0f, 170.0f, q->weight, 4);
    }
    ac_panel(c, &p->s, &m->in, 214.0f, p->foot + 5.0f, 8.0f);
    if (!m->question) {
        ac_para(c, &words, q->text);
        return;
    }
    for (i = 0; m->asks != NULL && i < 2; i++) {
        const float y = 232.0f + (float)i * 25.0f;

        (void)fx_said(c, m->asks, i, ac_edge(&p->s, y + 18.0f) + 18.0f, y, ink, accent, (u32)shadow, 4, NULL);
    }
    draw_yes_no(p);
}

/* ---- the page ---- */

static void no_spots(UiDexPage *m)
{
    static const UiSpot none;
    int i;

    m->list = m->map_spot = m->season_less = m->season_more = none;
    m->play.spot = m->stop.spot = m->start.spot = m->reset.spot = m->done.spot = none;
    m->ask.up = m->ask.down = none;
    for (i = 0; i < UI_ANSWERS_MAX; i++) {
        m->ask.spot[i] = none;
    }
    for (i = 0; i < UI_DEX_ROWS; i++) {
        m->row[i].spot = none;
    }
    for (i = 0; i < UI_DEX_TABS; i++) {
        m->tab[i].spot = none;
    }
    for (i = 0; i < UI_DEX_FORMS_N; i++) {
        m->form[i].spot = none;
    }
    for (i = 0; i < UI_DEX_FIELDS; i++) {
        m->field[i].spot = none;
    }
    for (i = 0; i < UI_DEX_PICKS; i++) {
        m->pick[i].spot = none;
    }
}

static void draw_step(const Page *p)
{
    char t[16];

    switch (p->m->step) {
    case UI_DEX_OPENING:
        break;
    case UI_DEX_LIST:
        draw_who(p, 1);
        draw_counts(p);
        draw_list(p);
        break;
    case UI_DEX_INFO: case UI_DEX_AREA: case UI_DEX_CRY: case UI_DEX_FORMS:
        draw_who(p, 0);
        draw_counts(p);
        draw_tabs(p);
        if (p->m->step == UI_DEX_INFO) {
            draw_info(p);
        } else if (p->m->step == UI_DEX_AREA) {
            draw_area(p);
        } else if (p->m->step == UI_DEX_CRY) {
            draw_cry(p);
        } else {
            draw_forms(p);
        }
        break;
    case UI_DEX_NEW:
        draw_who(p, 1);
        draw_counts(p);
        draw_new(p);
        break;
    default:
        draw_heading(p);
        if (p->m->step == UI_DEX_SEARCH) {
            draw_search(p);
        } else if (p->m->step == UI_DEX_CHOICES) {
            draw_picked(p);
            draw_picks(p);
        } else {
            if (p->m->found != UI_NO_VALUE) {
                snprintf(t, sizeof t, "%d", p->m->found);
                draw_band(p, 296.0f, ui_tr("FOUND"), t);
            }
            draw_answer(p);
        }
        break;
    }
}

void ac_dex(EidosUiCtx *c, UiDexPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float mid = floorf((BLACK_X + PAPER_X) / 2.0f + FIELD_Y * AC_LEAN) + (float)((m->in.w - 640) / 2);
    const Page p = {
        c, m, ac_page_sheet(&m->in, PAPER_X, AC_RED), light, (float)(m->in.safe_l + 18), (float)(m->in.w - m->in.safe_r - 8), mid,
        (float)(m->in.h - AC_FOOT_H(m->in.large_bars)),
    };
    FxPart f;

    ac_page_all(&m->in, &m->panel);
    m->ask.panel = m->panel;
    no_spots(m);
    if (fx_part_begin(c, &f, "dex ground", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        draw_ground(c, &m->in);
        draw_field(c, mid);
        ac_black_side(c, BLACK_X, 360, light);
        ac_sheet(c, &p.s, &ac_paper);
        fx_part_end(c, &f);
    }
    draw_mon(&p);
    draw_step(&p);
    ac_page_top(c, &m->in, &m->top, AC_RED, AC_RED);
    ac_hints(c, &m->in, &m->hints, AC_RED, light);
}
