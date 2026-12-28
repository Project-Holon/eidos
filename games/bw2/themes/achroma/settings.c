/*
 * games/bw2/themes/achroma/settings.c -- eidos' settings.  A setting is a
 * choice, so its choices lie open: every row of a section stands on the
 * paper, and what the chosen one can be is on the black strip in front, a
 * card each, with a picture where the choice can be seen.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "padglyph.h"
#include "pages/settings.h"
#include "ui_lang.h"

#define SHEET_X  (-52.0f)       /* the paper's edge on the canvas's foot row */
#define TABS_Y   49
#define ROWS_Y   56.0f
#define STRIP_Y  212.0f         /* the black strip, on a canvas of 360 rows */
#define LOWEST   16.6f          /* a row at its closest */
#define COLUMNS  4
#define MOST     9              /* tabs side by side, the arrows with them */
#define VALUE    0x0030F0u
#define CYAN     0x40F0F8u
#define PALE     0x909088u
#define RED      0xE02020u
#define TEPIG    498
#define SMALL    1              /* a line in the small letters, beside 3 and 4 thirds */

typedef struct Page {
    EidosUiCtx *c;
    UiSettingsPage *m;
    AcSheet s;
    int light, asking;
    float strip;                /* the black strip's upper edge */
    float foot;                 /* where the strip's own room ends */
    int columns, rows, n;       /* n: the rows in view */
    float step, gap;            /* from row to row; between two columns */
    float at[COLUMNS + 1];      /* where each column begins, from the edge; the last one's gap ends at [columns] */
    int size;                   /* the rows' letters */
    int first, last;            /* the tabs in view */
} Page;

/* ---- letters ---- */

static float wide_of(const EidosUiCtx *c, const char *s, int size)
{
    return fx_text_w(c, s, size == SMALL ? UI_FONT_SMALL : UI_FONT_LARGE, size == SMALL ? 3 : size);
}

/* A line of a row: white on its black, else in ink on the paper. */
static void line(const Page *p, float x, float y, const char *s, int size, u32 rgb, int black)
{
    const int font = size == SMALL ? UI_FONT_SMALL : UI_FONT_LARGE, thirds = size == SMALL ? 3 : size;

    x = thirds == 3 ? floorf(x) : ac_floor(p->c, x);
    y = thirds == 3 ? floorf(y) : ac_floor(p->c, y);
    fx_text(p->c, x, y, s, rgb, size == SMALL ? -1 : black ? (s32)AC_BLACK : (s32)ac_paper.ink_shadow, font, thirds);
}

/* A line on the strip. */
static void said(const Page *p, float x, float y, const char *s, int thirds, u32 rgb)
{
    ac_text(p->c, x, y, s, rgb, p->light, UI_FONT_LARGE, thirds);
}

static void said_mid(const Page *p, float x, float y, const char *s, int thirds, u32 rgb)
{
    said(p, x - fx_text_w(p->c, s, UI_FONT_LARGE, thirds) / 2.0f, y, s, thirds, rgb);
}

/* ---- shapes ---- */

/* x: its left end on the row under it. */
static void quad(EidosUiCtx *c, float x, float y, float w, float h, u32 top, u32 low, int a)
{
    const float d = h * AC_LEAN;
    const FxPoint q[4] = { { x + d, y }, { x + w + d, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, q, 4, top, low, a, 0);
}

static void spot_set(UiSpot *s, float x, float y, float w, float h)
{
    s->r.x = (int)(x + h * AC_LEAN);
    s->r.y = (int)y;
    s->r.w = (int)w;
    s->r.h = (int)h;
    s->lean_l = s->lean_r = AC_LEAN;
    s->turn = 0;
}

/* A choice's card without a picture. */
static void card(const Page *p, float x, float w, float y, float h, const char *word, int chosen, UiSpot *spot)
{
    AcCard k = { 0 };

    k.x0 = x;
    k.x1 = x + w;
    k.y = y;
    k.h = h;
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    ac_card(p->c, &k, &ac_paper);
    if (word[0] != '\0') {
        const int thirds = fx_text_w(p->c, word, UI_FONT_LARGE, 4) < w - 10.0f ? 4 : 3;

        ac_text(p->c, x + w / 2.0f - fx_text_w(p->c, word, UI_FONT_LARGE, thirds) / 2.0f, y + h / 2.0f - 7.0f, word, AC_WHITE,
                p->light && !chosen, UI_FONT_LARGE, thirds);
    }
    if (spot != NULL) {
        spot_set(spot, x - h / 2.0f * AC_LEAN, y, w, h);
    }
}

/* ---- the tabs ---- */

static float tab_w(const char *s)
{
    return (float)ui_text_w(s, UI_FONT_LARGE) + 26.0f;
}

/* The last tab that stands beside `first`; an arrow stands on each side where the row goes on. */
static int tabs_to(const Page *p, int first)
{
    const UiSettingsPage *m = p->m;
    const float room = (float)m->in.w - 2.0f - ac_edge(&p->s, (float)TABS_Y);
    float sum = first > 0 ? tab_w("<") : 0.0f;
    int i, most = MOST - (first > 0);

    for (i = first; i < m->n_tab && most > 0; i++, most--) {
        const float w = tab_w(m->tab_label[i]), more = i + 1 < m->n_tab ? tab_w(">") : 0.0f;

        if (i > first && (sum + w + more > room || (more > 0.0f && most < 2))) {
            break;
        }
        sum += w;
    }
    return i - 1;
}

static void tabs_choose(Page *p)
{
    static int open = -1;
    UiSettingsPage *m = p->m;
    int first = m->tab_first < 0 || m->tab_first >= m->n_tab ? 0 : m->tab_first;

    /* a tab that was just opened comes into view; else the arrows move the row freely */
    if (open != m->tab || m->in.age == 0) {
        open = m->tab;
        first = first > m->tab ? m->tab : first;
        while (tabs_to(p, first) < m->tab) {
            first++;
        }
    }
    while (first > 0 && tabs_to(p, first - 1) == m->n_tab - 1) {
        first--;
    }
    m->tab_first = p->first = first;
    p->last = tabs_to(p, first);
}

static void draw_tabs(const Page *p, int draw)
{
    UiSettingsPage *m = p->m;
    const char *name[MOST];
    UiSpot spot[MOST];
    const int before = p->first > 0, after = p->last < m->n_tab - 1;
    int n = 0, i, cur = -1;

    if (before) {
        name[n++] = "<";
    }
    for (i = p->first; i <= p->last; i++) {
        if (i == m->tab) {
            cur = n;
        }
        name[n++] = m->tab_label[i];
    }
    if (after) {
        name[n++] = ">";
    }
    if (draw) {
        ac_tabs(p->c, &p->s, &ac_paper, &m->in, 0.0f, n, name, cur);
        return;
    }
    ac_tab_spots(&p->s, &m->in, 0.0f, n, name, spot);
    memset(m->tab_spot, 0, sizeof m->tab_spot);
    memset(&m->tab_before, 0, sizeof m->tab_before);
    memset(&m->tab_after, 0, sizeof m->tab_after);
    if (before) {
        m->tab_before = spot[0];
    }
    for (i = p->first; i <= p->last; i++) {
        m->tab_spot[i] = spot[i - p->first + before];
    }
    if (after) {
        m->tab_after = spot[n - 1];
    }
}

/* ---- the rows ---- */

static int has_arrows(const UiSettingsRow *r)
{
    return !r->off && (r->kind == UI_SETTING_CHOICE || r->kind == UI_SETTING_NUMBER || r->kind == UI_SETTING_BAR);
}

/* What stands at a row's right end, in dots; `most`: the room a value is held to. */
static float value_w(const Page *p, const UiSettingsRow *r, float most)
{
    if (r->kind == UI_SETTING_HEADING || r->kind == UI_SETTING_ACTION) {
        return 0.0f;
    }
    if (r->kind == UI_SETTING_KEY && !r->busy && (r->key[0] != '\0' || r->pad >= 0)) {
        return (r->key[0] != '\0' ? wide_of(p->c, r->key, 3) : 0.0f) + (r->pad >= 0 ? 27.0f : 0.0f);
    }
    return fminf(wide_of(p->c, r->text, 3), most) + (has_arrows(r) ? 26.0f : 0.0f);
}

/* What a row takes with its letters `size` large, a value being held to `most`. */
static float row_w(const Page *p, const UiSettingsRow *r, int size, float most)
{
    return wide_of(p->c, r->label, size) + 25.0f + (float)r->sub * 16.0f + value_w(p, r, most) + (p->columns < 3 ? 10.0f : 4.0f);
}

/* Whether every row in view has room in its column. */
static int all_fit(const Page *p, int size)
{
    int i;

    for (i = 0; i < p->n; i++) {
        const UiSettingsRow *r = &p->m->row[p->m->first + i];
        const float room = p->at[i / p->rows + 1] - p->at[i / p->rows] - p->gap;

        if (r->kind != UI_SETTING_HEADING && !(size == 4 && r->sub) && row_w(p, r, size, room * 0.5f) > room) {
            return 0;
        }
    }
    return 1;
}

/* So many columns of one width, over a strip that begins at p->strip; returns the width with the gap. */
static float columns_set(Page *p, int columns)
{
    const float all = (float)(p->m->in.w - 6) - ac_edge(&p->s, (ROWS_Y + p->strip) / 2.0f) - 11.0f;
    int i;

    p->columns = columns;
    p->gap = columns == 2 ? 26.0f : 20.0f;
    for (i = 0; i <= columns; i++) {
        p->at[i] = (all + p->gap) * (float)i / (float)columns;
    }
    return (all + p->gap) / (float)columns;
}

/* The whole list in three columns or more, `rows` high.  A column with long rows takes room from the others; 0: there is not enough. */
static int columns_uneven(Page *p, int columns, int rows)
{
    const UiSettingsPage *m = p->m;
    float need[COLUMNS] = { 0 }, high = columns_set(p, columns), low = 0.0f, sum;
    const float all = p->at[columns], most = (high - p->gap) * 0.5f;
    int i, j;

    for (i = 0; i < m->n_row; i++) {
        if (m->row[i].kind != UI_SETTING_HEADING) {
            /* (the last column ends upright, so its upper rows are shorter) */
            const float up = ((p->strip - ROWS_Y) / 2.0f - ((float)(i % rows) + 0.5f) * fminf(32.0f, (p->strip - ROWS_Y - 6.0f) / (float)rows)) * AC_LEAN;

            need[i / rows] = fmaxf(need[i / rows], row_w(p, &m->row[i], 3, most) + p->gap + 1.0f + (i / rows == columns - 1 ? up : 0.0f));
        }
    }
    for (j = 0; j < 24; j++) {
        const float mid = (low + high) / 2.0f;

        for (i = 0, sum = 0.0f; i < columns; i++) {
            sum += fmaxf(mid, need[i]);
        }
        if (sum <= all) {
            low = mid;
        } else {
            high = mid;
        }
    }
    if (low < 60.0f) {
        return 0;
    }
    for (i = 0; i < columns; i++) {
        p->at[i + 1] = p->at[i] + fmaxf(low, need[i]);
    }
    return 1;
}

/* How the rows stand: two columns, one for a row or two, three or more for a long list whose rows are short. */
static void place_rows(Page *p)
{
    UiSettingsPage *m = p->m;
    const int large = m->in.large_bars ? 10 : 0;
    int fit, i, subs = 0, columns;

    p->strip = STRIP_Y + (float)(m->in.h - 360 - large);
    fit = (int)((p->strip - ROWS_Y - 6.0f) / LOWEST);
    for (i = 0; i < m->n_row; i++) {
        subs |= m->row[i].sub;
    }
    columns_set(p, m->n_row < 3 ? 1 : 2);
    if (m->n_row > 2 * (fit - 1) - 1 && !subs) {
        for (columns = 3; columns <= COLUMNS; columns++) {
            if (m->n_row <= columns * (fit - 1) && columns_uneven(p, columns, (m->n_row + columns - 1) / columns)) {
                break;
            }
        }
        if (columns > COLUMNS) {
            columns_set(p, 2);
        }
    }
    if (m->n_row > p->columns * fit) {
        /* (a list that goes on has a little more room between its rows) */
        p->rows = fit - 1;
    } else {
        p->rows = (m->n_row + p->columns - 1) / p->columns;
        p->rows = p->rows < 1 ? 1 : p->rows;
        if (p->rows <= 2) {
            p->strip = ROWS_Y + (float)p->rows * 32.0f + 30.0f;
            columns_set(p, p->columns);
        }
    }
    ui_settings_window(m, p->columns * p->rows, p->rows);
    p->n = ui_min(m->n_row - m->first, m->show);
    p->step = fminf(32.0f, (p->strip - ROWS_Y - 6.0f) / (float)p->rows);
    p->foot = (float)(m->in.h - 29 - large);
    p->size = p->columns < 3 && all_fit(p, 4) ? 4 : 3;
}

/* The words from their end, where they are too long: an address that is typed shows what was typed last. */
static const char *tail(const Page *p, const char *s, float room)
{
    while (*s != '\0' && wide_of(p->c, s, 3) > room) {
        do {
            s++;
        } while (((unsigned char)*s & 0xC0u) == 0x80u);
    }
    return s;
}

/* The key's name and the controller's button; returns where they begin. */
static float draw_binding(const Page *p, const UiSettingsRow *r, float right, float my, u32 rgb, int black)
{
    if (r->pad >= 0) {
        ui_pad_glyph(p->c, (int)(right - 15.0f), (int)(my - 7.0f), p->m->in.pad_family, r->pad);
        right -= 22.0f;
    }
    if (r->key[0] != '\0') {
        line(p, right - wide_of(p->c, r->key, 3), my - 7.0f, r->key, 3, rgb, black);
    }
    return right;
}

/* draw 0: only where it is. */
static void draw_row(const Page *p, int i, int draw)
{
    static const float up[5] = { 0.0f, 6.0f, 0.0f, 7.0f, 10.0f };
    EidosUiCtx *c = p->c;
    UiSettingsPage *m = p->m;
    UiSettingsRow *r = &m->row[i];
    const int column = (i - m->first) / p->rows, chosen = i == m->cur;
    const float y = ROWS_Y + (float)((i - m->first) % p->rows) * p->step, my = y + p->step / 2.0f, d = p->step / 2.0f * AC_LEAN;
    const float a = ac_edge(&p->s, my) + 11.0f + p->at[column];
    const float b = column < p->columns - 1 ? a + p->at[column + 1] - p->at[column] - p->gap : (float)(m->in.w - 6);
    const float x = a + 16.0f + (float)r->sub * 16.0f, z = b - 9.0f;
    float w = value_w(p, r, (b - a) * 0.5f);
    const u32 ink = r->off ? PALE : chosen ? AC_WHITE : ac_paper.ink;
    int size;

    if (!draw) {
        memset(&r->less, 0, sizeof r->less);
        memset(&r->more, 0, sizeof r->more);
        spot_set(&r->spot, a - d, y, r->kind == UI_SETTING_HEADING ? 0.0f : b - a, p->step);
        if (chosen && has_arrows(r)) {
            spot_set(&r->more, z - 13.0f - d, y, 22.0f + d, p->step);
            spot_set(&r->less, z - w - 6.0f - d, y, 20.0f, p->step);
        }
        return;
    }
    if (r->kind == UI_SETTING_HEADING) {
        w = wide_of(c, r->label, 3);
        line(p, a + 4.0f, my - 6.0f, r->label, 3, 0x207838u, 0);
        ac_box(c, (int)(a + 10.0f + w), (int)(my + 1.0f), (int)(b - a - 24.0f - w), 1, 0xA0A098u);
        return;
    }
    if (chosen) {
        const FxPoint under[4] = { { a + d + 2.0f, y + 2.0f }, { b + d + 1.0f, y + 2.0f }, { b - d + 1.0f, y + p->step + 1.0f }, { a - d + 2.0f, y + p->step + 1.0f } };
        const FxPoint rim[4] = { { a + d, y }, { b + d - 3.0f, y }, { b - d - 3.0f, y + p->step - 1.0f }, { a - d, y + p->step - 1.0f } };
        const FxPoint face[4] = { { a + d + 0.4f, y + 1.5f }, { b + d - 4.5f, y + 1.5f }, { b - d - 3.6f, y + p->step - 2.5f }, { a - d + 1.4f, y + p->step - 2.5f } };
        const FxPoint end[4] = { { a + d + 0.4f, y + 1.5f }, { a + d + 9.0f, y + 1.5f }, { a - d + 10.0f, y + p->step - 2.5f }, { a - d + 1.4f, y + p->step - 2.5f } };

        ac_shape(c, under, 4, 0x101018u, 0x101018u, 77, 0);
        ac_shape(c, rim, 4, AC_BLACK, AC_BLACK, 255, 0);
        ac_shape(c, face, 4, 0x383838u, 0x202020u, 255, 0);
        ac_shape(c, end, 4, ac_mix(AC_GREEN, 0xFFFFFFu, 0.2f), ac_mix(AC_GREEN, 0u, 0.25f), 255, 0);
    } else {
        ac_box(c, (int)(a - d + 8.0f), (int)(y + p->step - 1.0f), (int)(b - a - 14.0f), 1, 0xC8C8C0u);
    }
    if (chosen && r->off) {
        w = 0.0f;
    } else if (r->kind == UI_SETTING_KEY && !r->busy && (r->key[0] != '\0' || r->pad >= 0)) {
        draw_binding(p, r, z, my, ink, chosen);
    } else if (r->text[0] != '\0' && r->kind != UI_SETTING_ACTION) {
        const int arrows = chosen && has_arrows(r);
        const char *s = tail(p, r->text, (b - a) * 0.5f);
        const int thirds = chosen && r->busy && wide_of(c, s, 3) >= 90.0f && p->columns > 2 ? SMALL : 3;
        const u32 none = r->kind == UI_SETTING_KEY && !r->busy ? PALE : VALUE;

        w = wide_of(c, s, thirds) + (arrows ? 26.0f : 0.0f);
        if (arrows) {
            ac_arrow(c, z - 4.0f, my, 4.0f, 3, CYAN);
            ac_arrow(c, z - w + 4.0f, my, 4.0f, 2, CYAN);
        }
        line(p, z - (arrows ? 13.0f : 0.0f) - wide_of(c, s, thirds), my - 7.0f, s, thirds, r->off ? PALE : chosen ? CYAN : none, chosen);
    }
    size = r->sub ? 3 : p->size;
    w = z - x - w - (p->columns < 3 ? 10.0f : 4.0f);
    if (size == 4 && wide_of(c, r->label, 4) > w) {
        size = 3;
    }
    if (size == 3 && wide_of(c, r->label, 3) > w && wide_of(c, r->label, SMALL) < wide_of(c, r->label, 3)) {
        size = SMALL;
    }
    line(p, x, my - up[size], r->label, size, ink, chosen);
}

static void draw_rows(const Page *p)
{
    UiSettingsPage *m = p->m;
    int i;

    for (i = 1; i < p->columns; i++) {
        const float x = 11.0f + p->at[i] - p->gap / 2.0f + 3.0f, y0 = ROWS_Y + 4.0f, y1 = p->strip - 7.0f;
        const FxPoint q[4] = { { ac_edge(&p->s, y0) + x, y0 }, { ac_edge(&p->s, y0) + x + 1.4f, y0 }, { ac_edge(&p->s, y1) + x + 1.4f, y1 }, { ac_edge(&p->s, y1) + x, y1 } };

        ac_shape(p->c, q, 4, 0xA8A8A0u, 0xA8A8A0u, 255, 0);
    }
    for (i = m->first; i < m->first + p->n; i++) {
        draw_row(p, i, 1);
    }
    if (m->first > 0) {
        ac_arrow(p->c, 30.0f, 50.0f, 5.0f, 0, p->light ? RED : CYAN);
    }
    if (m->first + p->n < m->n_row) {
        ac_arrow(p->c, 30.0f, 64.0f, 5.0f, 1, p->light ? RED : CYAN);
    }
}

static void spot_rows(const Page *p)
{
    UiSettingsPage *m = p->m;
    int i;

    for (i = 0; i < m->n_row; i++) {
        memset(&m->row[i].bar, 0, sizeof m->row[i].bar);
        if (i >= m->first && i < m->first + p->n) {
            draw_row(p, i, 0);
        } else {
            memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
            memset(&m->row[i].less, 0, sizeof m->row[i].less);
            memset(&m->row[i].more, 0, sizeof m->row[i].more);
        }
    }
}

/* All the rows' look depends on. */
static u32 rows_key(const Page *p)
{
    const UiSettingsPage *m = p->m;
    u32 key = fx_key(0, &m->cur, sizeof m->cur);
    int i;

    key = fx_key(key, &m->first, sizeof m->first);
    key = fx_key(key, &m->n_row, sizeof m->n_row);
    key = fx_key(key, &p->strip, sizeof p->strip);
    key = fx_key(key, p->at, sizeof p->at);
    key = fx_key(key, &m->in.pad_family, sizeof m->in.pad_family);
    key = fx_key(key, &m->in.look, sizeof m->in.look);
    for (i = m->first; i < m->first + p->n; i++) {
        const UiSettingsRow *r = &m->row[i];
        const int v[5] = { r->kind, r->sub, r->off, r->busy, r->pad };

        key = fx_key_text(fx_key_text(fx_key_text(fx_key(key, v, sizeof v), r->label), r->text), r->key);
    }
    return key;
}

/* ---- what a choice looks like ---- */

typedef struct Field {
    EidosUiCtx *c;
    float x, y, w, h;           /* the leaning field; x: its left end on the row under it */
    float cx, cy, s;            /* its middle, and what a unit of the little pictures is */
} Field;

static void in_field(const Field *f, float x, float y, float w, float h, u32 rgb)
{
    const int l = (int)(f->cx + x * f->s), t = (int)(f->cy + y * f->s);

    ac_box(f->c, l, t, (int)(f->cx + (x + w) * f->s) - l, (int)(f->cy + (y + h) * f->s) - t, rgb);
}

/* A screen in its frame: the game's, or the lower one. */
static void screen(const Field *f, float x, float y, float w, float h, int lower, u32 edge)
{
    const u32 top = lower ? 0xE8E8E0u : 0x3878C0u, low = lower ? 0xC8C8C0u : 0x285890u;

    const int l = (int)(f->cx + x * f->s), t = (int)(f->cy + y * f->s);

    ac_box(f->c, l - 1, t - 1, (int)(f->cx + (x + w) * f->s) - l + 2, (int)(f->cy + (y + h) * f->s) - t + 2, edge);
    in_field(f, x, y, w, h, top);
    in_field(f, x, y + h * 0.6f, w, h * 0.4f, low);
}

/* A window with an edge | the picture alone on the display | the same, and another window can stand over it. */
static void show_window(const Field *f, int i)
{
    in_field(f, -36.0f, -24.0f, 72.0f, 48.0f, AC_BLACK);
    in_field(f, -34.0f, -22.0f, 68.0f, 44.0f, 0x30404Cu);
    if (i == 0) {
        in_field(f, -34.0f, 17.0f, 68.0f, 5.0f, 0x18242Cu);
        screen(f, -22.0f, -15.0f, 44.0f, 27.0f, 0, AC_WHITE);
        in_field(f, -22.0f, -15.0f, 44.0f, 5.0f, AC_WHITE);
        return;
    }
    in_field(f, -34.0f, -22.0f, 68.0f, 44.0f, 0x3878C0u);
    in_field(f, -34.0f, 4.0f, 68.0f, 18.0f, 0x285890u);
    if (i == 2) {
        in_field(f, -3.0f, -9.0f, 32.0f, 26.0f, AC_BLACK);
        in_field(f, -2.0f, -8.0f, 30.0f, 24.0f, 0xE8E8E0u);
        in_field(f, -2.0f, -8.0f, 30.0f, 5.0f, AC_WHITE);
        ac_box(f->c, (int)(f->cx - 2.0f * f->s), (int)(f->cy - 3.0f * f->s), (int)(30.0f * f->s), 1, 0x909088u);
    }
}

static void show_layout(const Field *f, int i)
{
    if (i == 0) {
        screen(f, -14.0f, -23.0f, 28.0f, 21.0f, 0, AC_WHITE);
        screen(f, -14.0f, 2.0f, 28.0f, 21.0f, 1, AC_WHITE);
    } else if (i == 1) {
        screen(f, -32.0f, -12.0f, 30.0f, 23.0f, 0, AC_WHITE);
        screen(f, 2.0f, -12.0f, 30.0f, 23.0f, 1, AC_WHITE);
    } else {
        screen(f, -34.0f, -20.0f, 68.0f, 39.0f, 0, AC_WHITE);
        in_field(f, 10.0f, -16.0f, 20.0f, 3.0f, AC_WHITE);
        in_field(f, 10.0f, -10.0f, 20.0f, 3.0f, AC_WHITE);
    }
}

static void show_bars(const Field *f, int i)
{
    const float n = i ? 9.0f : 5.0f;
    int j;

    screen(f, -34.0f, -20.0f, 68.0f, 40.0f, 0, AC_WHITE);
    in_field(f, -34.0f, -20.0f, 68.0f, n, 0x202020u);
    in_field(f, -34.0f, 20.0f - n, 68.0f, n, 0x202020u);
    for (j = 0; j < 3; j++) {
        in_field(f, -30.0f + 12.0f * (float)j, 20.0f - n + n * 0.25f, 8.0f, n * 0.5f, AC_WHITE);
    }
}

/* The first choice is "Auto": the controller in use. */
static void show_buttons(const Field *f, int i, int in_use)
{
    static const signed char at[4][3] = { { UI_PAD_NORTH, 0, -12 }, { UI_PAD_WEST, -12, 0 }, { UI_PAD_EAST, 12, 0 }, { UI_PAD_SOUTH, 0, 12 } };
    const int family = i > 0 ? i - 1 : in_use;
    int j;

    for (j = 0; j < 4; j++) {
        ui_pad_glyph(f->c, (int)(f->cx - 7.0f + (float)at[j][1]), (int)(f->cy - 7.0f + (float)at[j][2]), family, at[j][0]);
    }
}

/* Words of one line, each in its colour, their middle at x. */
static void words(const Page *p, float x, float y, int n, const char *const *s, const u32 *rgb)
{
    float sum = 0.0f;
    int i;

    for (i = 0; i < n; i++) {
        sum += wide_of(p->c, s[i], 3);
    }
    x -= sum / 2.0f;
    for (i = 0; i < n; i++) {
        line(p, x, y, s[i], 3, rgb[i], 1);
        x += wide_of(p->c, s[i], 3);
    }
}

/* The summary's numbers alone, or with the two columns beside them. */
static void show_ev_iv(const Page *p, const Field *f, int with)
{
    static const char *const part[3][4] = { { "HP", "46", "31", "84" }, { "Attack", "21", "28", "252" }, { "Speed", "18", "31", "0" } };
    int i;

    for (i = 0; i < 3 + with; i++) {
        const float y = f->cy - (with ? 31.0f : 23.0f) + (float)i * 16.0f - (with && i == 0 ? 0.0f : with ? 1.0f : 0.0f);
        const float x = f->cx - f->w / 2.0f + 16.0f - (y - f->cy) * AC_LEAN;

        if (with && i == 0) {
            line(p, x + 84.0f - wide_of(p->c, "IV", 3), y, "IV", 3, 0x909090u, 1);
            line(p, x + 112.0f - wide_of(p->c, "EV", 3), y, "EV", 3, 0x909090u, 1);
        } else {
            const char *const *q = part[i - with];
            const char *name = i - with == 0 ? q[0] : ui_tr(q[0]);
            const int size = wide_of(p->c, name, 3) <= 40.0f ? 3 : SMALL;

            line(p, x, y, name, size, with && i - with == 1 ? 0xF86850u : AC_WHITE, 1);
            line(p, x + 58.0f - wide_of(p->c, q[1], 3), y, q[1], 3, AC_WHITE, 1);
            if (with) {
                line(p, x + 84.0f - wide_of(p->c, q[2], 3), y, q[2], 3, CYAN, 1);
                line(p, x + 112.0f - wide_of(p->c, q[3], 3), y, q[3], 3, 0xF8D840u, 1);
            }
        }
    }
}

/* A picture of the game, its middle in the middle, a dot of it `thirds` large; 0: it fills the field. */
static void show_picture(const Field *f, const UiImage *im, int thirds)
{
    const float w = f->w + f->h * AC_LEAN, mid = f->y + f->h / 2.0f;
    EidosUiRect saved;
    const int fill = thirds == 0;
    float dot;

    thirds = fill ? 1 : thirds;
    while (fill && thirds < 24 && (fx_dot(f->c, thirds) * (float)im->w < w || fx_dot(f->c, thirds) * (float)im->h < f->h)) {
        thirds++;
    }
    dot = fx_dot(f->c, thirds);
    ui_push(f->c, 0, 0, &saved);
    ui_clip(f->c, 0, (int)f->y, (int)(f->x + w + 1.0f), (int)f->h);
    fx_clip_left(f->c, f->x + f->h / 2.0f * AC_LEAN, mid, AC_LEAN, 0.0f);
    fx_clip_right(f->c, f->x + f->w + f->h / 2.0f * AC_LEAN, mid, AC_LEAN, 0.0f);
    fx_image(f->c, f->cx - (float)im->w * dot / 2.0f, f->cy - (float)im->h * dot / 2.0f, im, thirds, 255, 0, 0);
    fx_clip_open(f->c);
    ui_pop(f->c, 0, 0, &saved);
}

/* A picture so many of the window's pixels a dot; the first choice fits the window. */
static void show_scale(const Field *f, int i)
{
    const UiImage *im = ui_mon_icon(TEPIG, 0, 0, 0);
    const UiImage one = { im != NULL ? im->w : 0, im != NULL ? im->w : 0, im != NULL ? im->rgba : NULL };
    const int sub = fx_sub(f->c), k = i > 0 ? i : sub;

    if (one.rgba != NULL) {
        show_picture(f, &one, ui_max((k * 3 + sub / 2) / sub, 1));
    }
}

/* Whether the choices of a row are drawn. */
static int is_shown(const UiSettingsRow *r)
{
    int i;

    switch (r->set) {
    case UI_SET_WINDOW_MODE: case UI_SET_LAYOUT: case UI_SET_SWAP: case UI_SET_GAP: case UI_SET_TOUCH_BARS: case UI_SET_BUTTON_ICONS:
    case UI_SET_MOVE_COLOURS: case UI_SET_EFFECT_COLOURS: case UI_SET_EV_IV: case UI_SET_PIXEL_SCALE:
        return 1;
    default:
        for (i = 0; i < r->n && r->value[i].picture != NULL && r->value[i].picture->rgba != NULL; i++) {
        }
        return r->n > 0 && i == r->n;
    }
}

static void show(const Page *p, const UiSettingsRow *r, int i, float x, float y, float w, float h)
{
    Field f = { p->c, x, y, w, h, x + w / 2.0f + h * AC_LEAN / 2.0f, y + h / 2.0f, 1.0f };
    const int text = r->set == UI_SET_MOVE_COLOURS || r->set == UI_SET_EFFECT_COLOURS || r->set == UI_SET_EV_IV;

    f.s = fminf(h / 60.0f, w / 78.0f);
    if (r->set == UI_SET_PIXEL_SCALE) {
        quad(p->c, x, y, w, h, 0x485868u, 0x485868u, 255);
    } else {
        quad(p->c, x, y, w, h, text ? 0x303030u : 0x586878u, text ? 0x202020u : 0x384450u, 255);
    }
    if (r->value[i].picture != NULL && r->value[i].picture->rgba != NULL) {
        show_picture(&f, r->value[i].picture, 0);
        return;
    }
    switch (r->set) {
    case UI_SET_WINDOW_MODE:
        show_window(&f, i);
        break;
    case UI_SET_PIXEL_SCALE:
        show_scale(&f, i);
        break;
    case UI_SET_LAYOUT:
        show_layout(&f, i);
        break;
    case UI_SET_SWAP:
    case UI_SET_GAP:
        screen(&f, -14.0f, -23.0f, 28.0f, 21.0f, r->set == UI_SET_SWAP && i > 0, AC_WHITE);
        screen(&f, -14.0f, 2.0f, 28.0f, 21.0f, r->set == UI_SET_GAP || i == 0, AC_WHITE);
        break;
    case UI_SET_TOUCH_BARS:
        show_bars(&f, i);
        break;
    case UI_SET_BUTTON_ICONS:
        show_buttons(&f, i, p->m->in.pad_family);
        break;
    case UI_SET_MOVE_COLOURS: {
        static const char *const s[3] = { "Tepig used ", "Ember", "!" };
        const u32 rgb[3] = { AC_WHITE, i > 0 ? 0xF88850u : AC_WHITE, AC_WHITE };

        words(p, f.cx, f.cy - 8.0f, 3, s, rgb);
        break;
    }
    case UI_SET_EFFECT_COLOURS: {
        static const char *const s[2] = { "It's super", "effective!" };
        const u32 rgb = i > 0 ? 0xF87060u : AC_WHITE;

        words(p, f.cx, f.cy - 15.0f, 1, &s[0], &rgb);
        words(p, f.cx, f.cy, 1, &s[1], &rgb);
        break;
    }
    case UI_SET_EV_IV:
        show_ev_iv(p, &f, i > 0);
        break;
    default:
        break;
    }
}

/* ---- the choices ---- */

/* The card with a picture over its word. */
static void picture_card(const Page *p, UiSettingsRow *r, int i, float x, float y, float w, float h)
{
    const int on = i == r->at, light = p->light;
    const float full = h + 19.0f, sx = 19.0f * AC_LEAN;
    const u32 edge = on ? (light ? RED : 0x60A0F8u) : light ? 0x303030u : AC_WHITE;
    const u32 strip = on ? (light ? 0x282828u : AC_WHITE) : light ? 0xF0F0E8u : 0x282828u;
    const int size = wide_of(p->c, r->value[i].label, 3) < w ? 3 : SMALL, ink = on != light;
    EidosUiCtx *c = p->c;

    quad(c, x + 1.0f, y + 3.0f, w, full, 0x101018u, 0x101018u, 89);
    quad(c, x - 2.4f, y - 2.0f, w + 4.6f, full + 4.0f, on ? edge : AC_BLACK, on ? edge : AC_BLACK, 255);
    quad(c, x - 1.0f, y - 1.0f, w + 2.0f, full + 2.0f, on ? AC_BLACK : edge, on ? AC_BLACK : edge, 255);
    show(p, r, i, x + sx, y, w, h);
    quad(c, x, y + h, w, 19.0f, strip, strip, 255);
    {
        const float tx = x + w / 2.0f + 9.0f * AC_LEAN - wide_of(c, r->value[i].label, size) / 2.0f;

        line(p, tx, y + h + (size == 3 ? 2.0f : 4.0f), r->value[i].label, size, ink ? AC_BLACK : AC_WHITE, !ink);
    }
    spot_set(&r->value[i].spot, x, y, w, full);
}

/* The widths of a row's cards.  One whose word is longer than an equal share: the others give way. */
static void card_widths(const Page *p, const UiSettingsRow *r, float room, float gap, float w, int pictures, float *out)
{
    float need[UI_SETTINGS_VALUES], sum = 0.0f, widest = 0.0f, low = 0.0f, high = w;
    int i, j;

    for (i = 0; i < r->n; i++) {
        need[i] = wide_of(p->c, r->value[i].label, 3);
        widest = fmaxf(widest, need[i]);
        sum += need[i];
        out[i] = w;
    }
    room -= (float)(r->n - 1) * gap;
    if (widest <= w - (pictures ? 3.0f : 22.0f)) {
        return;
    }
    if (!pictures) {
        for (i = 0; i < r->n; i++) {
            out[i] = need[i] + (room - sum) / (float)r->n;
        }
        return;
    }
    for (j = 0; j < 30; j++) {
        const float mid = (low + high) / 2.0f;

        for (i = 0, sum = 0.0f; i < r->n; i++) {
            sum += fmaxf(mid, need[i] + 4.0f);
        }
        if (sum < room) {
            low = mid;
        } else {
            high = mid;
        }
    }
    for (i = 0; i < r->n; i++) {
        out[i] = fmaxf(low, need[i] + 4.0f);
    }
}

static void draw_choices(const Page *p, UiSettingsRow *r, float x0, float x1, float y0, float y1)
{
    const int n = r->n, pictures = is_shown(r);
    const float tall = y1 - y0, gap = n < 8 ? 9.0f : n < 11 ? 5.0f : 3.0f, ph = fminf(tall - 20.0f, 86.0f);
    const float full = pictures ? ph + 19.0f : n < 4 ? (tall > 150.0f ? 80.0f : 50.0f) : 34.0f, room = x1 - x0 - full * AC_LEAN;
    const float most = pictures ? (n < 3 ? 150.0f : n == 3 ? 138.0f : 130.0f) : n == 1 ? 150.0f : n == 2 ? 200.0f : n == 3 ? 138.0f : 100.0f;
    const float y = y0 + (tall - full) / 2.0f;
    float w[UI_SETTINGS_VALUES], x = x0, sum = 0.0f;
    int i;

    if (r->set == UI_SET_STYLE && pictures && (room - (float)(n - 1) * gap) / (float)n < 130.0f) {
        /* too many for whole pictures: the one that is set shows the most of itself */
        for (i = 0; i < n; i++) {
            w[i] = i == r->at ? 130.0f : (room - (float)(n - 1) * gap - 130.0f) / (float)(n - 1);
        }
    } else {
        card_widths(p, r, room, gap, fminf((room - (float)(n - 1) * gap) / (float)n, most), pictures, w);
    }
    for (i = 0; i < n; i++) {
        sum += w[i] + (i > 0 ? gap : 0.0f);
    }
    x += fminf((float)(p->m->in.w - 640) / 2.0f, fmaxf(room - sum, 0.0f));
    for (i = 0; i < n; i++) {
        if (pictures) {
            picture_card(p, r, i, x, y, w[i], ph);
        } else {
            card(p, x + full * AC_LEAN / 2.0f, w[i], y, full, r->value[i].label, i == r->at, &r->value[i].spot);
        }
        x += w[i] + gap;
    }
}

/* A step of a twentieth each, rising. */
static void draw_bar(const Page *p, UiSettingsRow *r, float x0, float x1, float y0, float y1)
{
    const int all = r->max > r->min ? r->max - r->min : 100, now = r->now - r->min;
    const float tall = y1 - y0, w = (x1 - x0 - 60.0f - tall * AC_LEAN) / 20.0f, top = tall - 14.0f;
    int i;

    for (i = 0; i < 20; i++) {
        const float h = top * (0.28f + 0.72f * (float)i / 19.0f);
        const int on = (i + 1) * all <= now * 20;
        const u32 rgb = on ? (p->light ? RED : 0x60A0F8u) : p->light ? 0xB0B0A8u : 0x505050u;

        quad(p->c, x0 + (float)i * w, y1 - 6.0f - h, w - 5.0f, h, rgb, rgb, 255);
    }
    said(p, (float)(p->m->in.safe_l + 16), p->strip + 44.0f, r->text, 9, AC_WHITE);
    r->bar.r.x = (int)(x0 + top / 2.0f * AC_LEAN);
    r->bar.r.y = (int)(y1 - 6.0f - top);
    r->bar.r.w = (int)(20.0f * w);
    r->bar.r.h = (int)top;
    r->bar.lean_l = r->bar.lean_r = 0.0f;
}

/* The keyboard's key and the controller's button, a card each. */
static void draw_keys(const Page *p, const UiSettingsRow *r, float x0, float y0, float y1)
{
    const char *const of[2] = { ui_tr("Keyboard"), ui_tr("Controller") };
    const float w = 170.0f, d = 70.0f * AC_LEAN, y = y0 + (y1 - y0 - 70.0f) / 2.0f;
    EidosUiCtx *c = p->c;
    int i;

    x0 += (float)(p->m->in.w - 640) / 2.0f;
    for (i = 0; i < 2; i++) {
        const float x = x0 + (float)i * (w + 14.0f) + d / 2.0f, mid = x + w / 2.0f + 6.0f;

        card(p, x, w, y, 70.0f, "", 0, NULL);
        said_mid(p, x + w / 2.0f, y + 46.0f, of[i], 3, 0xB8C0C8u);
        if (i == 0 ? r->key[0] == '\0' : r->pad < 0) {
            said_mid(p, mid, y + 16.0f, ui_tr("None"), 4, AC_WHITE);
        } else if (i == 0) {
            const float kw = fmaxf(fx_text_w(c, r->key, UI_FONT_LARGE, 4) + 14.0f, 24.0f);
            const u32 face = p->light ? 0x303030u : 0xF0F0F0u, low = p->light ? AC_BLACK : 0xA0A0A0u;

            ac_box(c, (int)(mid - kw / 2.0f + 1.0f), (int)(y + 12.0f), (int)(kw - 2.0f), 24, face);
            ac_box(c, (int)(mid - kw / 2.0f), (int)(y + 13.0f), (int)kw, 22, face);
            ac_box(c, (int)(mid - kw / 2.0f + 1.0f), (int)(y + 34.0f), (int)(kw - 2.0f), 2, low);
            fx_text(c, ac_floor(c, mid - (kw - 14.0f) / 2.0f), ac_floor(c, y + 17.0f), r->key, p->light ? AC_WHITE : AC_INK, -1, UI_FONT_LARGE, 4);
        } else {
            ui_pad_glyph(c, (int)(mid - 8.0f), (int)(y + 17.0f), p->m->in.pad_family, r->pad);
        }
    }
}

/* Words that can only be read, or are typed in their place. */
static void draw_words(const Page *p, const UiSettingsRow *r, float x0, float x1, float y0, float y1)
{
    const u32 rgb = p->light ? RED : CYAN;
    float y = y0 + (y1 - y0) / 2.0f - 8.0f;

    if (r->kind == UI_SETTING_INFO || (r->kind == UI_SETTING_KEY && r->busy)) {
        const int large = r->kind == UI_SETTING_KEY && fx_text_w(p->c, r->text, UI_FONT_LARGE, 6) < x1 - x0 - 120.0f;
        const int thirds = large ? 6 : 4;

        if (fx_text_w(p->c, r->text, UI_FONT_LARGE, thirds) > x1 - x0) {
            const AcPara q = { NULL, x0, y0 + 20.0f, x1, 15.0f, 6, 3, 0, rgb, p->light };

            (void)ac_para(p->c, &q, r->text);
            return;
        }
        y = r->kind == UI_SETTING_KEY ? y0 + (y1 - y0 - 70.0f) / 2.0f + 22.0f : y;
        said_mid(p, (x0 + x1) / 2.0f, y, r->text, thirds, rgb);
        return;
    }
    {
        const float d = 40.0f * AC_LEAN, x = x0 + d + 4.0f, room = x1 - d - 18.0f - x;
        const int thirds = fx_text_w(p->c, r->text, UI_FONT_LARGE, 4) <= room ? 4 : 3;
        const char *s = thirds == 4 ? r->text : tail(p, r->text, room);

        y = y0 + (y1 - y0 - 40.0f) / 2.0f;
        card(p, x0 + d / 2.0f, x1 - x0 - d - 8.0f, y, 40.0f, "", r->busy, NULL);
        ac_text(p->c, x, y + (thirds == 4 ? 12.0f : 14.0f), s, AC_WHITE, p->light && !r->busy, UI_FONT_LARGE, thirds);
        if (r->busy) {
            ac_box(p->c, (int)(x + 2.0f + fx_text_w(p->c, s, UI_FONT_LARGE, thirds)), (int)(y + 11.0f), 2, 17, rgb);
        }
    }
}

static void count_line(void *user, const char *s, int len)
{
    (void)s;
    (void)len;
    ++*(int *)user;
}

static int lines_of(const char *s, float wide)
{
    int n = 0;

    if (s[0] != '\0') {
        (void)ui_wrap(s, (int)wide, UI_FONT_LARGE, count_line, &n);
    }
    return n;
}

/* The menu's question takes the choices' place. */
static void draw_question(const Page *p, float x0, float x1, float y0, float y1)
{
    UiAnswers *a = &p->m->ask;
    const float y = y0 + (y1 - y0 - 46.0f) / 2.0f;
    float w = 140.0f, x;
    int i;

    for (i = 0; i < a->n; i++) {
        w = fmaxf(w, fx_text_w(p->c, a->label[i], UI_FONT_LARGE, 4) + 40.0f);
    }
    w = fminf(w, (x1 - x0 - 40.0f) / (float)a->n - 10.0f);
    x = x0 + 20.0f + (float)(p->m->in.w - 640) / 2.0f;
    for (i = 0; i < a->n; i++, x += w + 10.0f) {
        card(p, x, w, y, 46.0f, a->label[i], i == a->cur, &a->spot[i]);
    }
}

/* What the chosen row does, and what it can be. */
static void draw_front(const Page *p)
{
    UiSettingsPage *m = p->m;
    UiSettingsRow *r = &m->row[m->cur];
    const float x = (float)(m->in.safe_l + 16), y0 = p->strip + 15.0f, y1 = p->foot, x1 = (float)(m->in.w - 8);
    const char *title = p->asking ? m->question : m->help_title, *help = p->asking ? "" : m->help;
    const int long_row = r->kind == UI_SETTING_CHOICE && r->n > 8, most = (int)((y1 - p->strip - 34.0f) / 15.0f);
    float wide = long_row ? 122.0f : 150.0f, x0;
    AcPara q = { NULL, x, p->strip + 34.0f, 0.0f, 15.0f, 0, 3, 0, AC_WHITE, p->light };
    int i, lines;

    /* a long help (other languages, a mod's) takes more of the width */
    while (lines_of(help, wide) > most && wide < 260.0f) {
        wide += 20.0f;
    }
    x0 = x + wide + 18.0f;
    q.right = x + wide;
    q.max = most;
    lines = lines_of(help, wide);
    for (i = 0; i < m->n_row; i++) {    /* only the chosen row's choices lie on the page */
        int k;

        for (k = 0; k < UI_SETTINGS_VALUES; k++) {
            memset(&m->row[i].value[k].spot, 0, sizeof m->row[i].value[k].spot);
        }
    }
    if (fx_text_w(p->c, title, UI_FONT_LARGE, 3) <= wide + 4.0f || !p->asking) {
        const int thirds = fx_text_w(p->c, title, UI_FONT_LARGE, 4) <= wide + 4.0f ? 4 : 3;

        said(p, x, p->strip + 12.0f, title, thirds, AC_WHITE);
    } else {
        AcPara t = q;

        t.y = p->strip + 12.0f;
        t.max = most + 1;
        (void)ac_para(p->c, &t, title);
    }
    if (p->asking) {
        draw_question(p, x0, x1, y0, y1);
        return;
    }
    if (help[0] != '\0') {
        (void)ac_para(p->c, &q, help);
    }
    if (r->icon != NULL && r->icon->rgba != NULL) {
        const float y = p->strip + 36.0f + (lines > 0 ? 15.0f * (float)(lines + 1) : 0.0f);

        if (y + 40.0f <= y1 + 5.0f) {
            fx_image(p->c, x, y, r->icon, 5, 255, 0, 0);
        }
    }
    switch (r->kind) {
    case UI_SETTING_CHOICE:
        if (r->off) {
            said_mid(p, (x0 + x1) / 2.0f, y0 + (y1 - y0) / 2.0f - 8.0f, r->text, 4, p->light ? RED : CYAN);
        } else {
            draw_choices(p, r, x0, x1, y0, y1);
        }
        break;
    case UI_SETTING_BAR:
        draw_bar(p, r, x0, x1, y0, y1);
        break;
    case UI_SETTING_KEY:
        if (r->busy) {
            draw_words(p, r, x0, x1, y0, y1);
        } else {
            draw_keys(p, r, x0, y0, y1);
        }
        break;
    case UI_SETTING_ACTION: {
        const float w = fmaxf(200.0f, fx_text_w(p->c, r->label, UI_FONT_LARGE, 4) + 50.0f);

        card(p, x0 + 9.0f + (float)(m->in.w - 640) / 2.0f, w, y0 + (y1 - y0 - 50.0f) / 2.0f, 50.0f, r->label, 1, NULL);
        break;
    }
    default:
        draw_words(p, r, x0, x1, y0, y1);
        break;
    }
}

/* ---- all of it ---- */

static void draw_ground(const Page *p)
{
    AcSheet s = { 0 };
    const float w = (float)p->m->in.w, h = (float)p->m->in.h;
    const FxPoint q[4] = { { -20.0f, -60.0f }, { w + 340.0f, -60.0f }, { w + 340.0f, h + 60.0f }, { -20.0f, h + 60.0f } };

    ac_shape(p->c, q, 4, p->light ? 0xD0D0C8u : 0x383838u, p->light ? 0xC0C0B8u : 0x282828u, 255, !p->light);
    draw_tabs(p, 1);
    s.x = fminf(-90.0f, -14.0f - (h - p->strip) * AC_LEAN);    /* its edge stays out of sight, however high it begins */
    s.y = p->strip;
    s.foot = p->m->in.h;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(p->c, &s, &ac_paper);
}

void ac_settings(EidosUiCtx *c, UiSettingsPage *m)
{
    Page p = { 0 };
    UiPageTop top = m->top;
    char count[24];
    FxPart part;
    u32 key;
    int i;

    p.c = c;
    p.m = m;
    p.light = m->in.look == AC_LOOK_WHITE2;
    p.asking = m->question[0] != '\0';
    p.s.x = SHEET_X;
    p.s.y = (float)TABS_Y;
    p.s.foot = m->in.h;
    p.s.paper = 1;
    p.s.light = p.light;
    p.s.edge = AC_GREEN;
    p.s.name_up = 2;
    tabs_choose(&p);
    place_rows(&p);
    draw_tabs(&p, 0);
    key = fx_key(0, &m->tab, sizeof m->tab);
    key = fx_key(key, &m->in.look, sizeof m->in.look);
    key = fx_key(key, &m->in.large_bars, sizeof m->in.large_bars);
    key = fx_key(key, &p.strip, sizeof p.strip);
    for (i = p.first; i <= p.last; i++) {
        key = fx_key_text(key, m->tab_label[i]);
    }
    if (fx_part_begin(c, &part, "settings", key, 0, 0, m->in.w, m->in.h)) {
        draw_ground(&p);
        fx_part_end(c, &part);
    }
    spot_rows(&p);
    if (fx_part_begin(c, &part, "settings rows", rows_key(&p), 0, (int)ROWS_Y - 14, m->in.w, (int)p.strip - (int)ROWS_Y + 14)) {
        draw_rows(&p);
        fx_part_end(c, &part);
    }
    if (m->cur >= 0 && m->cur < m->n_row) {
        draw_front(&p);
    }
    snprintf(count, sizeof count, "%d/%d", m->number, m->numbers);
    top.right = m->tab < UI_SETTINGS_TABS && m->tab_owner[m->tab] != NULL ? m->tab_owner[m->tab] : count;
    ac_page_top(c, &m->in, &top, AC_GREEN, AC_GREEN);
    m->hints.right = "";                       /* (the count stands in the top bar) */
    ac_hints(c, &m->in, &m->hints, AC_GREEN, p.light);
    ac_page_all(&m->in, &m->panel);
}
