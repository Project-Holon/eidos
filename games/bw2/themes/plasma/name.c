/*
 * games/bw2/themes/plasma/name.c -- the name entry.  Horos writes the name
 * at the height of the line's point, a piece of the row a letter, with the
 * keys under it; in Helix every letter falls into a lane of its own and the
 * same lanes carry the keys.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define HO_X 196.5f             /* the line's place on a page 640 dots wide */
#define HE_X 201.0f
#define HO_CELLS 52.5f          /* Horos: the letters stand under the question */
#define COLUMNS 13
#define CELL_MOST 39.0f
#define LANE_MOST 36.0f         /* Helix: so wide a large letter stands clear of the slant */
#define FAR 150.0f
#define RIVAL 145               /* the rival's Trainer class */
#define HO_UP 46.5f             /* the feet, up from the page's foot       */
#define HE_UP 60.0f

typedef struct NmPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiNamePage *m;
    PlLine line;
    float x, xr;                /* the line, and where the keys end        */
    float w, end, foot;         /* the page's right end, how far the ground goes, the page's foot */
    float cw;                   /* a key's width                           */
    float low, step;            /* where the keys begin, and a row's height */
    u32 rgb;
} NmPage;

static NmPage page_at(EidosUiCtx *c, int leans, UiNamePage *m)
{
    const float right = (float)(m->in.w - m->in.safe_r), narrow = fmaxf(0.0f, 640.0f - (float)m->in.w);
    NmPage p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(leans, leans ? (PL_TOP + p.foot) / 2.0f : 73.5f);
    p.x = (float)m->in.safe_l + (leans ? HE_X - narrow * 0.21f : HO_X - narrow * 0.26f);
    p.low = leans ? 96.0f : 94.5f;
    p.step = (p.foot - p.low) / (float)(ui_clamp(m->rows, 1, 8) + 1 + (m->n_ready > 0));
    if (leans) {
        p.xr = right - pl_off(&p.line, PL_TOP) - 0.5f;
        p.cw = (p.xr - p.x) / (float)COLUMNS;
        p.end = p.xr;
    } else {
        p.cw = fminf(38.0f, (right - 4.5f - p.x - pl_off(&p.line, p.foot - p.step * 1.5f)) / (float)COLUMNS);
        p.xr = p.x + p.cw * (float)COLUMNS;
        p.end = p.w + FAR;
    }
    p.rgb = pl_entry_rgb(UI_ENTRY_CARD);
    return p;
}

static UiSpot spot_of(const NmPage *p, float l, float r, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, l, fminf(r, p->line.leans ? r : p->w), y0, y1);

    if (!p->line.leans && r > p->w) {
        s.r.w = p->m->in.w - s.r.x;
        s.lean_r = 0.0f;
    }
    return s;
}

static void centred(const NmPage *p, float mid, float y, const char *t, u32 ink, s32 shadow, int thirds)
{
    pl_text(p->c, mid + pl_off(&p->line, y) - fx_text_w(p->c, t, UI_FONT_LARGE, thirds) / 2.0f, y, t, ink, shadow, thirds);
}

/* ---- who gets the name ---- */

static void draw_who(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const int mon = m->mon.species != 0;
    const PlType *const girl = pl_type_colours(13);
    const PlType t = mon ? *pl_mon_type(&m->mon) : pl_field_type(m->girl && m->kind != UI_NAME_BOX ? girl->field : pl_entry_rgb(UI_ENTRY_BAG));
    const float floor_y = p->foot - (p->line.leans ? HE_UP : HO_UP), room = floor_y - (p->line.leans ? 90.0f : PL_TOP) - 4.5f, left = (float)m->in.safe_l;
    float least, most, h, w, at = left + 120.0f;
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    pl_field(p->c, &m->in, &t, floor_y, p->x + most);
    if (!mon) {
        const UiImage *const who = m->kind == UI_NAME_RIVAL ? ui_trainer_front(RIVAL) : m->player;

        if (who != NULL) {
            pl_figure(p->c, who, p->line.leans ? (left + p->x + pl_off(&p->line, floor_y - 45.0f)) / 2.0f : at, floor_y, room);
        }
        return;
    }
    w = pl_mon_width(p->c, &m->mon, room, &h);
    if (p->line.leans) {
        at = fminf((left + p->x) / 2.0f + pl_off(&p->line, floor_y - 45.0f) / 2.0f, p->x + pl_off(&p->line, floor_y) - 9.0f - w / 2.0f);
    }
    if (pl_part(p->c, &part, "name shadow", p->line.leans, pl_mon_key(&m->mon, m->in.w), 0.0f, PL_TOP, p->x + most, p->foot)) {
        pl_mon_shadow(p->c, &m->mon, at, floor_y, room);
        fx_part_end(p->c, &part);
    }
    pl_mon(p->c, &m->mon, at, floor_y, room, m->in.age);
}

/* ---- the question and the name ---- */

#define Q_LINES 4               /* the longest question of any language, in Helix (Italian, the message) */

/* The question in one line when it has room for it, with its own two otherwise; once the name is taken the game's
 * last words stand on the page, and here only whose name it is. */
static int question_lines(const NmPage *p, float room, int most, char line[][PL_LINE], int *thirds)
{
    const UiNamePage *m = p->m;
    char t[PL_LINE];
    int i, n;

    snprintf(t, sizeof t, "%s", m->done ? m->mon.name != NULL ? m->mon.name : "" : m->question);
    for (i = 0; t[i] != '\0'; i++) {
        t[i] = t[i] == '\n' ? ' ' : t[i];
    }
    *thirds = 4;
    n = pl_lines(p->c, t, room, 4, Q_LINES, line);
    if (n > most && (most == 1 || pl_lines(p->c, t, room, 3, Q_LINES, line) < n)) {
        *thirds = 3;
    }
    return pl_lines(p->c, t, room, *thirds, Q_LINES, line);
}

static u32 head_key(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const float at[5] = { p->x, p->line.mid, p->cw, p->foot, p->xr };
    const int v[7] = { m->n, m->max, m->at, m->done, m->mon.species != 0 ? m->mon.gender : 2, m->in.safe_r, m->in.safe_l };
    u32 key = fx_key_text(fx_key(fx_key(0, at, sizeof at), v, sizeof v), m->question);
    int i;

    for (i = 0; i < m->n && m->line == NULL; i++) {
        key = fx_key_text(key, m->letter[i]);
    }
    key = m->line != NULL ? fx_key_text(fx_key(key, &m->line_at, sizeof m->line_at), m->line) : key;
    return fx_key_text(key, m->mon.name != NULL ? m->mon.name : "");
}

/* The question's row at the top, higher when it takes two lines; returns where it ends. */
static float horos_question(const NmPage *p, int draw)
{
    const UiNamePage *m = p->m;
    const float x = p->x + 10.5f + pl_off(&p->line, 39.0f), right = p->w - (float)m->in.safe_r - 9.0f;
    char line[Q_LINES][PL_LINE], count[24];
    int n, thirds, i;
    float wide = 0.0f, end, y;

    snprintf(count, sizeof count, "%d / %d", m->n, m->max);
    n = question_lines(p, right - fx_text_w(p->c, count, UI_FONT_LARGE, 4) - x - 30.0f, 1, line, &thirds);
    end = n > 1 ? HO_CELLS + 10.5f : HO_CELLS;
    if (!draw) {
        return end;
    }
    y = (PL_TOP + end) / 2.0f;
    pl_text_right(p->c, right, y, count, p->s->dim, pl_row_shadow(p->s, 0), 4);
    for (i = 0; i < n && i < 2; i++) {
        pl_text(p->c, x, y + (n > 1 ? 16.5f * (float)i - 7.5f : 0.0f), line[i], p->s->ink, pl_row_shadow(p->s, 0), thirds);
        wide = fmaxf(wide, fx_text_w(p->c, line[i], UI_FONT_LARGE, thirds));
    }
    if (m->mon.species != 0) {
        pl_sex(p->c, x + wide + 7.5f, y, m->mon.gender, 4);
    }
    return end;
}

static void helix_question(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const float x = (float)m->in.safe_l + 15.0f;
    char line[Q_LINES][PL_LINE], count[24];
    int n, thirds, i;
    float y = 39.75f;

    n = question_lines(p, p->x + pl_off(&p->line, 60.0f) - x - 12.0f, 2, line, &thirds);
    for (i = 0; i < n; i++) {
        pl_text(p->c, x, y, line[i], PL_PAPER, (s32)PL_SHADOW, thirds);
        y += thirds == 4 ? 16.5f : 13.5f;
    }
    snprintf(count, sizeof count, "%d / %d", m->n, m->max);
    y += 3.75f;
    pl_text(p->c, x, y, count, 0xE4E8F0u, (s32)PL_SHADOW, 4);
    if (m->mon.species != 0) {
        pl_sex(p->c, x + 7.5f + fx_text_w(p->c, count, UI_FONT_LARGE, 4), y, m->mon.gender, 4);
    }
}

/* One line of text at row y from x on, `room` wide, with its caret: a longer one is shown from where the caret is in
 * sight. */
static void draw_line(const NmPage *p, float x, float y, float room)
{
    const char *s = p->m->line, *const caret = p->m->line + p->m->line_at;
    const float up = 10.5f;
    char t[200];
    float at;
    size_t n;

    for (;;) {
        snprintf(t, sizeof t, "%.*s", (int)(caret - s), s);
        at = fx_text_w(p->c, t, UI_FONT_LARGE, 6);
        if (at <= room - 6.0f || s >= caret) {
            break;
        }
        do {
            s++;
        } while (((u8)*s & 0xC0u) == 0x80u);
    }
    snprintf(t, sizeof t, "%s", s);
    for (n = strlen(t); n > 0 && fx_text_w(p->c, t, UI_FONT_LARGE, 6) > room; n = strlen(t)) {
        do {
            n--;
        } while (n > 0 && ((u8)t[n] & 0xC0u) == 0x80u);
        t[n] = '\0';
    }
    pl_text(p->c, x, y, t, p->s->ink, pl_row_shadow(p->s, 0), 6);
    pl_box(p->c, x + at + 0.5f, y - up, x + at + 2.3f, y + up, p->s->accent, 255);
}

static void horos_name(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const PlLine *l = &p->line;
    const float from = p->x + 10.5f, wide = fminf(CELL_MOST, (p->w - (float)m->in.safe_r - 9.0f - from) / (float)(m->max > 0 ? m->max : 1));
    const float cells = horos_question(p, 0);
    int i;

    pl_band_row(p->c, p->s, l, p->x, p->end, PL_TOP, cells, PL_REST, 0);
    pl_band_row(p->c, p->s, l, p->x, p->end, cells, p->low, m->line != NULL ? PL_REST : PL_NONE, 0);
    if (m->line != NULL) {
        const float y = (cells + p->low) / 2.0f, x = from + 4.5f + pl_off(l, y);

        draw_line(p, x, y, p->w - (float)m->in.safe_r - 15.0f - x);
    }
    for (i = 0; i < m->max && m->line == NULL; i++) {
        const float x0 = i == 0 ? p->x : from + (float)i * wide, x1 = from + (float)(i + 1) * wide;

        pl_band_row(p->c, p->s, l, x0, x1, cells, p->low, i == m->at && !m->done ? PL_CHOSEN : PL_REST, p->rgb);
        if (i < m->n) {
            centred(p, from + ((float)i + 0.5f) * wide + 4.5f, (cells + p->low) / 2.0f, m->letter[i], pl_row_ink(p->s, i == m->at && !m->done),
                    pl_row_shadow(p->s, i == m->at && !m->done), cells > HO_CELLS ? 8 : 9);
        }
        pl_band(p->c, l, x1 - 0.675f, x1 + 0.675f, cells, p->low, p->s->dim, 255);
    }
    pl_band(p->c, l, p->x, p->end, cells - 0.675f, cells + 0.675f, p->s->dim, 255);
    (void)horos_question(p, 1);
}

static void helix_name(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const PlLine *l = &p->line;
    const float wide = fmaxf(p->cw, fminf(LANE_MOST, (p->xr - p->x) / (float)(m->max > 0 ? m->max : 1)));
    int i;

    pl_band_row(p->c, p->s, l, p->x, p->xr, PL_TOP, p->low, m->line != NULL ? PL_REST : PL_NONE, 0);
    if (m->line != NULL) {
        draw_line(p, p->x + 12.0f + pl_off(l, 61.5f), 61.5f, p->xr - p->x - 24.0f);
        helix_question(p);
        return;
    }
    for (i = 0; i < m->max && i < COLUMNS; i++) {
        const float x0 = p->x + (float)i * wide, x1 = x0 + wide;
        const int on = i == m->at && !m->done;

        pl_band_row(p->c, p->s, l, x0, x1, PL_TOP, p->low, on ? PL_CHOSEN : PL_REST, p->rgb);
        if (i < m->n) {
            centred(p, (x0 + x1) / 2.0f + 0.8f, 61.5f, m->letter[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 9);
        }
        if (!on) {
            pl_band(p->c, l, x0 + 6.0f, x1 - 6.0f, p->low - 6.75f, p->low - 3.75f, i < m->n ? p->rgb : p->s->dim, 255);
        }
    }
    for (i = 1; i <= m->max && i < COLUMNS; i++) {
        const float x0 = p->x + (float)i * wide;

        pl_band(p->c, l, x0 - 0.675f, x0 + 0.675f, PL_TOP, p->low, p->s->dim, 255);
    }
    helix_question(p);
}

static void draw_name(const NmPage *p)
{
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->low, &least, &most);
    if (pl_part(p->c, &part, "name head", p->line.leans, head_key(p), p->line.leans ? 0.0f : p->x, PL_TOP, fminf(p->end + most, p->w), p->low)) {
        if (p->line.leans) {
            helix_name(p);
        } else {
            horos_name(p);
        }
        fx_part_end(p->c, &part);
    }
}

/* ---- the keys ---- */

/* (the game's own letters for them are U+246D and U+246E) */
static int sign_of(const char *word)
{
    if (strcmp(word, "\xE2\x99\x82") == 0 || strcmp(word, "\xE2\x91\xAD") == 0) {
        return 0;
    }
    return strcmp(word, "\xE2\x99\x80") == 0 || strcmp(word, "\xE2\x91\xAE") == 0 ? 1 : -1;
}

typedef struct Cell {
    float l, r, y0, y1, mid;
} Cell;

/* The place at a column and row; the last column goes on to the page's end. */
static Cell cell_at(const NmPage *p, int col, int row)
{
    Cell a;

    a.l = p->x + (float)col * p->cw / 2.0f;
    a.mid = a.l + p->cw / 2.0f;
    a.r = a.l + p->cw;
    if (col + 3 > 2 * COLUMNS) {
        a.r = p->end;
    }
    a.y0 = p->low + (float)row * p->step;
    a.y1 = a.y0 + p->step;
    return a;
}

static void key_word(const NmPage *p, const Cell *a, const char *word, int on)
{
    const float y = (a->y0 + a->y1) / 2.0f;
    const int sign = sign_of(word), thirds = on ? 7 : 5;

    if (sign >= 0) {
        pl_sex(p->c, a->mid + pl_off(&p->line, y) - 4.0f * fx_dot(p->c, 5), y, sign, 5);
    } else {
        centred(p, a->mid, y, word, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), thirds);
    }
}

/* The row of buttons: how many are shown, in their order, and where each begins and ends. */
static int buttons_at(const NmPage *p, UiPageButton *which[UI_NAME_BAR], Cell a[UI_NAME_BAR])
{
    static const int row[UI_NAME_BUTTONS] = { UI_NAME_DELETE, UI_NAME_SPACE, UI_NAME_SHIFT, UI_NAME_BACK, UI_NAME_OK };
    static const float share[UI_NAME_BUTTONS] = { 4.0f, 3.5f, 2.5f, 2.5f, 3.5f };
    const float y0 = p->foot - p->step, last = p->line.leans ? p->xr : p->w - (float)p->m->in.safe_r - pl_off(&p->line, (y0 + p->foot) / 2.0f);
    float all = 0.0f, x = p->x;
    int i, n = 0;

    for (i = 0; i < p->m->n_bar; i++) {
        const float wide = (last - p->x) / (float)p->m->n_bar;

        a[i].l = p->x + (float)i * wide;
        a[i].r = a[i].l + wide;
        a[i].mid = a[i].l + wide / 2.0f;
        a[i].y0 = y0;
        a[i].y1 = p->foot;
        which[n++] = &p->m->bar[i];
    }
    for (i = 0; i < UI_NAME_BUTTONS && p->m->n_bar == 0; i++) {
        if (p->m->button[row[i]].shown) {
            all += share[i];
        }
    }
    for (i = 0; i < UI_NAME_BUTTONS && p->m->n_bar == 0; i++) {
        if (p->m->button[row[i]].shown) {
            a[n].l = x;
            x += (last - p->x) * share[i] / all;
            a[n].r = x;
            a[n].mid = (a[n].l + x) / 2.0f;
            a[n].y0 = y0;
            a[n].y1 = p->foot;
            which[n++] = &p->m->button[row[i]];
        }
    }
    if (n > 0) {
        a[n - 1].r = p->end;
    }
    return n;
}

/* The ready names stand side by side in the row over the buttons. */
static Cell ready_at(const NmPage *p, int i)
{
    const float y0 = p->foot - 2.0f * p->step, last = p->line.leans ? p->xr : p->w - (float)p->m->in.safe_r - pl_off(&p->line, y0 + p->step / 2.0f);
    const float wide = (last - p->x) / (float)p->m->n_ready;
    Cell a;

    a.l = p->x + (float)i * wide;
    a.r = i == p->m->n_ready - 1 ? p->end : a.l + wide;
    a.mid = a.l + wide / 2.0f;
    a.y0 = y0;
    a.y1 = y0 + p->step;
    return a;
}

static void button_word(const NmPage *p, const Cell *a, const UiPageButton *b, int on)
{
    const float y = (a->y0 + a->y1) / 2.0f;

    if (b->label != NULL) {
        centred(p, a->mid, y, b->label, b->off ? p->s->dim : pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, b->label, 2.0f * (a->mid - a->l) - 9.0f, 4));
    }
}

static u32 keys_key(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const float at[6] = { p->x, p->line.mid, p->cw, p->foot, p->xr, p->step };
    const int v[5] = { m->rows, m->cols, m->n_key, m->shift, m->in.safe_r };
    u32 key = fx_key(fx_key(0, at, sizeof at), v, sizeof v);
    int i;

    for (i = 0; i < m->n_key; i++) {
        const int place[2] = { m->key[i].col, m->key[i].row };

        key = fx_key_text(fx_key(key, place, sizeof place), m->key[i].word);
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        key = fx_key_text(fx_key(key, &m->button[i].off, sizeof m->button[i].off), m->button[i].shown && m->button[i].label != NULL ? m->button[i].label : "");
    }
    for (i = 0; i < m->n_ready; i++) {
        key = fx_key_text(key, m->ready[i].label);
    }
    for (i = 0; i < m->n_bar; i++) {
        key = fx_key_text(key, m->bar[i].label);
    }
    return key;
}

static void keys_ground(const NmPage *p, int n, UiPageButton *const *which, const Cell *b)
{
    const UiNamePage *m = p->m;
    const PlLine *l = &p->line;
    int i, k;

    pl_band_row(p->c, p->s, l, p->x, p->end, p->low, p->foot, PL_NONE, 0);
    for (i = 0; i < m->n_key; i++) {
        const Cell a = cell_at(p, m->key[i].col, m->key[i].row);

        pl_band_row(p->c, p->s, l, a.l, a.r, a.y0, a.y1, PL_REST, 0);
    }
    for (i = 0; i < m->n_key && m->n_bar > 0; i++) {        /* (eidos' own rows begin where they like: a line on each side of a key) */
        const Cell a = cell_at(p, m->key[i].col, m->key[i].row);

        if (m->key[i].col > 0) {
            pl_band(p->c, l, a.l - 0.525f, a.l + 0.525f, a.y0, a.y1, p->s->dim, 204);
        }
        if (m->key[i].col + 2 < 2 * COLUMNS) {
            pl_band(p->c, l, a.l + p->cw - 0.525f, a.l + p->cw + 0.525f, a.y0, a.y1, p->s->dim, 204);
        }
    }
    for (k = 0; k < m->rows && m->n_bar == 0; k++) {
        const float y = p->low + (float)k * p->step;
        const int first = m->cols == 2 * COLUMNS ? 2 : k > 0 ? k : 2;

        for (i = first; i < 2 * COLUMNS && i <= m->cols + k; i += 2) {
            const float x = p->x + (float)i * p->cw / 2.0f;

            pl_band(p->c, l, x - 0.525f, x + 0.525f, y, y + p->step, p->s->dim, 204);
        }
    }
    for (i = 0; i < m->n_key; i++) {
        const Cell a = cell_at(p, m->key[i].col, m->key[i].row);

        key_word(p, &a, m->key[i].word, 0);
    }
    for (i = 0; i < n; i++) {
        pl_band_row(p->c, p->s, l, b[i].l, b[i].r, b[i].y0, b[i].y1, PL_REST, 0);
        button_word(p, &b[i], which[i], 0);
        if (m->shift && which[i] == (m->n_bar == 0 ? &m->button[UI_NAME_SHIFT] : m->bar_shift >= 0 ? &m->bar[m->bar_shift] : NULL)) {
            pl_band(p->c, l, b[i].l + 6.0f, b[i].r - 6.0f, b[i].y1 - 6.75f, b[i].y1 - 3.75f, p->rgb, 255);
        }
        if (i > 0) {
            pl_band(p->c, l, b[i].l - 0.675f, b[i].l + 0.675f, b[i].y0, b[i].y1, p->s->dim, 255);
        }
    }
    for (i = 0; i < m->n_ready; i++) {
        const Cell a = ready_at(p, i);

        pl_band_row(p->c, p->s, l, a.l, a.r, a.y0, a.y1, PL_REST, 0);
        button_word(p, &a, &m->ready[i], 0);
        if (i > 0) {
            pl_band(p->c, l, a.l - 0.675f, a.l + 0.675f, a.y0, a.y1, p->s->dim, 255);
        }
    }
    for (k = 1; k <= m->rows + (m->n_ready > 0); k++) {
        const float y = p->low + (float)k * p->step;

        pl_band(p->c, l, p->x, p->end, y - 0.675f, y + 0.675f, p->s->dim, 255);
    }
}

static u32 cell_key(const NmPage *p, const Cell *a, const char *word, int framed)
{
    const float at[7] = { a->l, a->r, a->y0, a->y1, a->mid, p->line.mid, p->w };

    return fx_key_text(fx_key(fx_key(0, at, sizeof at), &framed, sizeof framed), word);
}

/* The one the cursor is on (`framed`) or the pointer: button NULL for a key. */
static void draw_chosen(const NmPage *p, const Cell *a, const char *word, const UiPageButton *b, int framed)
{
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, a->y0, a->y1, &least, &most);
    if (!pl_part(p->c, &part, "name chosen", framed, cell_key(p, a, word, framed), a->l + least, a->y0, fminf(a->r + most, p->w), a->y1)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, a->l, a->r, a->y0, a->y1, PL_CHOSEN, p->rgb);
    if (b != NULL) {
        button_word(p, a, b, 1);
    } else {
        key_word(p, a, word, 1);
    }
    if (framed) {
        pl_band_frame(p->c, &p->line, a->l + 1.05f, a->r - 1.05f, a->y0 + 0.75f, a->y1 - 0.75f, 2.775f, p->rgb);
    }
    fx_part_end(p->c, &part);
}

static void draw_keys(const NmPage *p)
{
    UiNamePage *m = p->m;
    UiPageButton *which[UI_NAME_BAR] = { NULL };
    int i;
    Cell b[UI_NAME_BAR];
    const int n = buttons_at(p, which, b);
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, p->low, p->foot, &least, &most);
    if (pl_part(p->c, &part, "name keys", p->line.leans, keys_key(p), p->x + least, p->low, fminf(p->end + most, p->w), p->foot)) {
        keys_ground(p, n, which, b);
        fx_part_end(p->c, &part);
    }
    for (i = 0; i < m->n_key; i++) {
        const Cell a = cell_at(p, m->key[i].col, m->key[i].row);

        m->key[i].spot = spot_of(p, a.l, a.r, a.y0, a.y1);
        if (i == m->hot && i != m->cur) {
            draw_chosen(p, &a, m->key[i].word, NULL, 0);
        }
    }
    for (i = 0; i < n; i++) {
        which[i]->spot = spot_of(p, b[i].l, b[i].r, b[i].y0, b[i].y1);
        if (which[i]->lit) {
            draw_chosen(p, &b[i], which[i]->label, which[i], 1);
        }
    }
    for (i = 0; i < m->n_ready; i++) {
        const Cell a = ready_at(p, i);

        m->ready[i].spot = spot_of(p, a.l, a.r, a.y0, a.y1);
        if (m->ready[i].lit && !m->ready[i].off) {
            draw_chosen(p, &a, m->ready[i].label, &m->ready[i], 0);
        }
    }
    if (m->cur >= 0 || (m->cur_col >= 0 && m->cur_row < m->rows)) {
        const Cell a = m->cur >= 0 ? cell_at(p, m->key[m->cur].col, m->key[m->cur].row) : cell_at(p, m->cur_col, m->cur_row);

        draw_chosen(p, &a, m->cur >= 0 ? m->key[m->cur].word : "", NULL, 1);
    }
}

/* The game's last words in the keys' place. */
static void draw_done(const NmPage *p)
{
    const UiNamePage *m = p->m;
    const float y0 = p->low + 45.0f, left = p->x + 18.0f + pl_off(&p->line, y0), right = p->line.leans ? p->xr + pl_off(&p->line, p->foot) : p->w - (float)m->in.safe_r;
    const float at[4] = { p->x, p->line.mid, p->foot, p->xr };
    float least, most;
    char line[4][PL_LINE];
    FxPart part;
    int i, n;

    pl_off_ends(&p->line, p->low, p->foot, &least, &most);
    if (pl_part(p->c, &part, "name keys", p->line.leans, fx_key_text(fx_key(7, at, sizeof at), m->question), p->x + least, p->low, fminf(p->end + most, p->w), p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, p->low, p->foot, PL_REST, 0);
        n = pl_lines(p->c, m->question, right - left - (p->line.leans ? 12.0f : 60.0f), 4, 4, line);
        for (i = 0; i < n; i++) {
            const float y = y0 + 24.0f * (float)i;

            pl_text(p->c, p->line.leans ? left : p->x + 18.0f + pl_off(&p->line, y0 + 24.0f * (float)(n - 1)), y, line[i], p->s->ink, pl_row_shadow(p->s, 0), 4);
        }
        fx_part_end(p->c, &part);
    }
}

/* ---- the page ---- */

static void draw_lines(const NmPage *p)
{
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, p->low - 2.0f, p->low + 4.0f, &least, &most);
    if (pl_part(p->c, &part, "name rule", p->line.leans, fx_key(0, &p->xr, sizeof p->xr), p->x + least, p->low - 2.0f, fminf(p->end + most, p->w), p->low + 4.0f)) {
        pl_band(p->c, &p->line, p->x, p->end, p->low - 1.05f, p->low + 3.6f, PL_INK, 255);
        pl_band(p->c, &p->line, p->x, p->end, p->low, p->low + 2.55f, p->s->accent, 255);
        fx_part_end(p->c, &part);
    }
    if (p->line.leans) {
        pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
        if (pl_part(p->c, &part, "name end", 0, fx_key(0, &p->xr, sizeof p->xr), p->xr + least, PL_TOP, p->w, p->foot)) {
            pl_band(p->c, &p->line, p->xr, p->w + FAR, PL_TOP, p->foot, p->s->ground, 255);
            pl_band_dots(p->c, &p->line, p->xr, p->w + FAR, PL_TOP, p->foot, p->s->ground_dot, 255, 4.5f, 1.125f);
            pl_seam_here(p->c, p->s, &p->line, p->xr, PL_TOP, p->foot, 0);
            fx_part_end(p->c, &part);
        }
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
}

static void draw_bar(const NmPage *p)
{
    UiNamePage *m = p->m;
    const char *word[4] = { "", "", "", "" };
    UiSpot spot[4];
    float x;
    int i;

    pl_top_bar(p->c, p->s, &m->in);
    x = pl_page_head(p->c, &m->in, UI_ENTRY_CARD, m->top.title);
    for (i = 0; i < m->n_tab && i < 4; i++) {
        word[i] = m->tabs[i].label;
    }
    if (m->done) {
        return;
    }
    x = fmaxf(x + 9.0f, p->x + pl_off(&p->line, 11.625f) + 3.75f);
    pl_bar_words_wide(p->c, p->s, p->line.leans, x, p->w - (float)m->in.safe_r - (p->line.leans ? 6.0f : 0.0f), word, ui_clamp(m->n_tab, 0, 4), m->tab, p->rgb, spot);
    for (i = 0; i < m->n_tab && i < 4; i++) {
        m->tabs[i].spot = spot[i];
    }
    if (m->cur_tab >= 0 && m->cur_tab < m->n_tab) {
        pl_bar_frame(p->c, p->line.leans, &spot[m->cur_tab], p->rgb);
    }
}

void pl_name(EidosUiCtx *c, int leans, UiNamePage *m)
{
    static const UiSpot nowhere;
    const NmPage p = page_at(c, leans, m);
    int i;

    for (i = 0; i < UI_NAME_KEYS; i++) {
        m->key[i].spot = nowhere;
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        m->button[i].spot = nowhere;
    }
    for (i = 0; i < 4; i++) {
        m->tabs[i].spot = nowhere;
    }
    draw_who(&p);
    draw_name(&p);
    if (m->done) {
        draw_done(&p);
    } else {
        draw_keys(&p);
    }
    draw_lines(&p);
    draw_bar(&p);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
