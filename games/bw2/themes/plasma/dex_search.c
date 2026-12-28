/*
 * games/bw2/themes/plasma/dex_search.c -- the Pokedex' search: its five rows
 * and START and RESET beside the one that is looked for, what a row can be
 * in the field's place, and what came of it.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "dex_parts.h"

#define UP 67.5f                /* the feet of the shown one, up from the page's foot */
#define ROWS 6
#define COLOURS 10
#define FAR_LEFT 195.0f

/* The colours a Pokemon can be looked for by, in the game's order. */
static const u32 k_colour[COLOURS] = { 0xE04040u, 0x4070E0u, 0xF0C830u, 0x40B050u, 0x282830u, 0x9A6638u, 0x8A50C0u, 0x909098u, 0xF4F4F0u, 0xF090B8u };

/* The row whose choices are open, or the lit one. */
static int row_at(const UiDexPage *m)
{
    int i;

    for (i = 0; i < UI_DEX_FIELDS && m->step == UI_DEX_CHOICES; i++) {
        if (m->field[i].label != NULL && strcmp(m->field[i].label, m->heading) == 0) {
            return i;
        }
    }
    return m->step == UI_DEX_ANSWER ? -1 : m->cur_field;
}

/* What a row is set to; the open one's changes while its choices are read. */
static const char *value_of(const UiDexPage *m, int i, int at, char *t, size_t n)
{
    const char *const v = m->field[i].value;

    if (m->step == UI_DEX_CHOICES && i == at && m->picked_label[0][0] != '\0') {
        snprintf(t, n, "%s%s%s", m->picked[0], m->picked[0][0] != '\0' && m->picked[1][0] != '\0' ? " / " : "", m->picked[1]);
        return t[0] != '\0' ? t : "-";
    }
    return v != NULL && v[0] != '\0' ? v : "-";
}

static void draw_shape(const DxPage *p, const UiImage *im, float x, float y, int thirds)
{
    pl_goods_icon(p->c, im, x, y, thirds);
}

static void draw_row(const DxPage *p, int i, int at, float y, float h)
{
    const UiDexPage *m = p->m;
    const PlSet *s = p->s;
    const int on = i == at;
    const float mid = y + h / 2.0f, x = p->x + 18.0f + pl_off(&p->line, mid), far_r = p->w - (float)m->in.safe_r;
    const float right = p->line.leans ? fminf(far_r - 15.0f, far_r + 45.0f + pl_off(&p->line, mid)) : far_r - 13.5f;
    const char *const label = m->field[i].label != NULL ? m->field[i].label : "";
    char t[80];
    const char *const value = value_of(m, i, at, t, sizeof t);
    const float room = right - x - fx_text_w(p->c, label, UI_FONT_LARGE, 4) - 12.0f;

    pl_band_row(p->c, s, &p->line, p->x, p->end, y, y + h, on ? PL_CHOSEN : PL_REST, DX_RED);
    pl_text(p->c, x, mid, label, on ? pl_mix(s->on_ink, 0x808890u, 0.4f) : s->dim, pl_row_shadow(s, on), 4);
    if (m->field[i].shape != NULL) {
        draw_shape(p, m->field[i].shape, right - (float)m->field[i].shape->w * fx_dot(p->c, 3) / 2.0f, mid, 3);
    } else if (p->m->step != UI_DEX_CHOICES && m->field[i].type[0] != UI_NO_VALUE) {
        const int two = m->field[i].type[1] != UI_NO_VALUE && m->field[i].type[1] != m->field[i].type[0];

        pl_type(p->c, right - (two ? 69.0f : 33.0f), mid - 6.0f, m->field[i].type[0]);
        if (two) {
            pl_type(p->c, right - 33.0f, mid - 6.0f, m->field[i].type[1]);
        }
    } else if (p->m->step != UI_DEX_CHOICES && m->field[i].colour >= 0 && m->field[i].colour < COLOURS) {
        const float left = right - 15.0f;

        pl_box(p->c, left, mid - 7.5f, right, mid + 7.5f, PL_INK, 255);
        pl_box(p->c, left + 1.05f, mid - 6.45f, right - 1.05f, mid + 6.45f, k_colour[m->field[i].colour], 255);
        pl_text_right(p->c, left - 6.0f, mid, value, pl_row_ink(s, on), pl_row_shadow(s, on), pl_text_fit(p->c, value, room - 21.0f, 4));
    } else {
        pl_text_right(p->c, right, mid, value, pl_row_ink(s, on), pl_row_shadow(s, on), pl_text_fit(p->c, value, room, 4));
    }
}

static void button(const DxPage *p, UiPageButton *b, float l, float r, float y)
{
    const float mid = (y + p->foot) / 2.0f;
    const int on = b->lit && !b->off;

    pl_band_row(p->c, p->s, &p->line, l, r, y, p->foot, on ? PL_CHOSEN : PL_REST, DX_RED);
    if (b->shown && b->label != NULL) {
        pl_text(p->c, l + 18.0f + pl_off(&p->line, mid), mid, b->label, b->off ? p->s->dim : pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 4);
    }
    if (on) {
        pl_band_frame(p->c, &p->line, l + 3.75f, r > p->w ? r : r - 2.25f, y + 0.75f, p->foot - 0.75f, 2.775f, DX_RED);
    }
}

static u32 rows_key(const DxPage *p, int at)
{
    const UiDexPage *m = p->m;
    const int v[6] = { m->step, at, m->start.lit, m->reset.lit, m->start.off, m->in.safe_r };
    const float x[3] = { p->x, p->line.mid, p->foot };
    u32 key = fx_key(fx_key(0, v, sizeof v), x, sizeof x);
    char t[80];
    int i;

    for (i = 0; i < UI_DEX_FIELDS; i++) {
        key = fx_key(fx_key(key, m->field[i].type, sizeof m->field[i].type), &m->field[i].colour, sizeof m->field[i].colour);
        key = fx_key_text(fx_key(key, &m->field[i].shape, sizeof m->field[i].shape), value_of(m, i, at, t, sizeof t));
    }
    return fx_key_text(key, m->step == UI_DEX_CHOICES ? m->done.label : "");
}

static void draw_rows(const DxPage *p, int at)
{
    UiDexPage *m = p->m;
    const float h = (p->foot - PL_TOP) / (float)ROWS, y = p->foot - h, cut = p->x + (p->line.leans ? 165.0f : 169.5f);
    float least, most;
    FxPart part;
    int i;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (pl_part(p->c, &part, "dex search", p->line.leans, rows_key(p, at), p->x + least, PL_TOP, p->w, p->foot)) {
        for (i = 0; i < UI_DEX_FIELDS; i++) {
            draw_row(p, i, at, PL_TOP + (float)i * h, h);
        }
        if (m->step == UI_DEX_CHOICES) {
            button(p, &m->done, p->x, p->end, y);
        } else {
            button(p, &m->start, p->x, cut, y);
            button(p, &m->reset, cut, p->end, y);
            pl_band(p->c, &p->line, cut - 0.675f, cut + 0.675f, y, p->foot, p->s->dim, 255);
        }
        for (i = 1; i < ROWS; i++) {
            pl_rule(p->c, p->s, &p->line, p->x, p->end, PL_TOP + (float)i * h);
        }
        if (at >= 0 && at < UI_DEX_FIELDS) {
            pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, PL_TOP + (float)at * h + 0.75f, PL_TOP + (float)(at + 1) * h - 0.75f, 2.775f, DX_RED);
        }
        fx_part_end(p->c, &part);
    }
    if (m->step == UI_DEX_SEARCH) {
        for (i = 0; i < UI_DEX_FIELDS; i++) {
            m->field[i].spot = dx_spot(p, p->x, p->w, PL_TOP + (float)i * h, PL_TOP + (float)(i + 1) * h);
        }
        m->start.spot = pl_band_spot(&p->line, p->x, cut, y, p->foot);
        m->reset.spot = dx_spot(p, cut, p->w, y, p->foot);
        m->reset.spot.r.x = m->start.spot.r.x + m->start.spot.r.w;
    } else if (m->step == UI_DEX_CHOICES && m->done.shown) {
        m->done.spot = dx_spot(p, p->x, p->w, y, p->foot);
    }
}

/* ---- what a row can be ---- */

typedef struct Grid {
    int cols, rows, thirds, colours;
    float w, h, low;
} Grid;

static float cell_mid(const DxPage *p, const Grid *g, int i, float y)
{
    const float left = (float)p->m->in.safe_l, off = pl_off(&p->line, y), at = ((float)(i % g->cols) + 0.5f) * g->w + left;

    if (p->line.leans && i % g->cols == 0) {
        return left + fmaxf(g->w / 2.0f + off * 0.7f, (g->w + off) / 2.0f);
    }
    return at + off * (p->line.leans ? 0.7f : 0.8f);
}

static void draw_pick(const DxPage *p, const Grid *g, int i, float y, float h)
{
    const UiDexPage *m = p->m;
    const UiDexPick *q = &m->pick[i];
    const int on = i == m->cur_pick;
    const float mid = y + h / 2.0f, x = cell_mid(p, g, i, mid);
    const u32 ink = pl_row_ink(p->s, on);
    float right = x;

    if (q->shape != NULL) {
        const int thirds = (float)q->shape->h * fx_dot(p->c, 4) < h - 6.0f ? 4 : 3;

        draw_shape(p, q->shape, x, mid, thirds);
        right += (float)q->shape->w * fx_dot(p->c, thirds) / 2.0f;
    } else if (q->type != UI_NO_VALUE) {
        pl_type_sized(p->c, x - 16.0f * fx_dot(p->c, 4), mid - 8.0f * fx_dot(p->c, 4), q->type, 4);
        right += 16.0f * fx_dot(p->c, 4) - 1.5f;
    } else if (g->colours) {
        const float w = fx_text_w(p->c, q->text, UI_FONT_LARGE, g->thirds), l = x - (w + 22.5f) / 2.0f;

        pl_box(p->c, l, mid - 7.5f, l + 15.0f, mid + 7.5f, PL_INK, 255);
        pl_box(p->c, l + 1.05f, mid - 6.45f, l + 13.95f, mid + 6.45f, k_colour[i], 255);
        pl_text(p->c, l + 22.5f, mid, q->text, ink, pl_row_shadow(p->s, on), g->thirds);
        right += (w + 22.5f) / 2.0f;
    } else {
        const float w = fx_text_w(p->c, q->text, UI_FONT_LARGE, g->thirds);

        pl_text(p->c, x - w / 2.0f, mid, q->text, ink, pl_row_shadow(p->s, on), g->thirds);
        right += w / 2.0f;
    }
    if (q->marked) {
        pl_tick(p->c, right + 9.75f, mid - 2.1f, PL_INK);
        pl_tick(p->c, right + 9.0f, mid - 3.0f, 0x30C050u);
    }
}

static u32 picks_key(const DxPage *p, const Grid *g)
{
    const UiDexPage *m = p->m;
    const int v[4] = { m->n_pick, m->cur_pick, g->cols, m->in.safe_l };
    const float at[3] = { g->low, p->x, p->line.mid };
    u32 key = fx_key(fx_key(0, v, sizeof v), at, sizeof at);
    int i;

    for (i = 0; i < m->n_pick; i++) {
        const UiDexPick *q = &m->pick[i];

        key = fx_key_text(fx_key(fx_key(fx_key(key, &q->shape, sizeof q->shape), &q->type, sizeof q->type), &q->marked, sizeof q->marked), q->text);
    }
    return key;
}

static void draw_picks(const DxPage *p, float low)
{
    UiDexPage *m = p->m;
    const int n = m->n_pick, special = n > 0 && (m->pick[0].shape != NULL || m->pick[0].type != UI_NO_VALUE);
    const float left = (float)m->in.safe_l;
    float least, most;
    FxPart part;
    Grid g;
    int i;

    g.cols = special ? 3 : n <= 6 ? 1 : n <= 12 ? 2 : 4;
    g.rows = n > 0 ? (n + g.cols - 1) / g.cols : 1;
    g.colours = n == COLOURS && !special;
    g.w = (p->x - left) / (float)g.cols;
    g.low = low;
    g.h = (low - PL_TOP) / (float)g.rows;
    g.thirds = g.cols == 4 ? 5 : 4;
    for (i = 0; i < n && !special; i++) {
        g.thirds = pl_text_fit(p->c, m->pick[i].text, g.w - (g.colours ? 37.5f : 15.0f), g.thirds);
    }
    m->pick_cols = g.cols;
    pl_off_ends(&p->line, PL_TOP, low, &least, &most);
    if (pl_part(p->c, &part, "dex picks", p->line.leans, picks_key(p, &g), 0.0f, PL_TOP, p->x + most, low)) {
        for (i = 0; i < g.rows * g.cols; i++) {
            const float y = PL_TOP + (float)(i / g.cols) * g.h, l = i % g.cols > 0 ? left + (float)(i % g.cols) * g.w : -FAR_LEFT;

            pl_band_row(p->c, p->s, &p->line, l, left + (float)(i % g.cols + 1) * g.w, y, y + g.h, i >= n ? PL_NONE : i == m->cur_pick ? PL_CHOSEN : PL_REST, DX_RED);
        }
        for (i = 1; i < g.rows; i++) {
            pl_rule(p->c, p->s, &p->line, -FAR_LEFT, p->x, PL_TOP + (float)i * g.h);
        }
        for (i = 1; i < g.cols; i++) {
            pl_band(p->c, &p->line, left + (float)i * g.w - 0.675f, left + (float)i * g.w + 0.675f, PL_TOP, low, p->s->dim, 255);
        }
        for (i = 0; i < n; i++) {
            const float y = PL_TOP + (float)(i / g.cols) * g.h, y1 = y + g.h, r = left + (float)(i % g.cols + 1) * g.w - (i % g.cols == g.cols - 1 ? 3.75f : 1.5f);

            draw_pick(p, &g, i, y, g.h);
            if (i == m->cur_pick) {
                const float edge = fmaxf(-pl_off(&p->line, y), -pl_off(&p->line, y1)) + 2.25f;

                pl_band_frame(p->c, &p->line, i % g.cols > 0 ? left + (float)(i % g.cols) * g.w + 1.5f : edge, r, y + 0.75f, y1 - 0.75f, 2.775f, DX_RED);
            }
        }
        fx_part_end(p->c, &part);
    }
    for (i = 0; i < n; i++) {
        const float y = PL_TOP + (float)(i / g.cols) * g.h;
        UiSpot *const q = &m->pick[i].spot;

        *q = pl_band_spot(&p->line, i % g.cols > 0 ? left + (float)(i % g.cols) * g.w : left, left + (float)(i % g.cols + 1) * g.w, y, y + g.h);
        if (i % g.cols == 0) {
            q->r.w += q->r.x;
            q->r.x = 0;
            q->lean_l = 0.0f;
        }
    }
}

/* ---- the page ---- */

void dx_search(const DxPage *page)
{
    DxPage own = *page;
    const DxPage *const p = &own;
    UiDexPage *m = own.m;
    const int at = row_at(m), stand = at >= 0 ? at : m->cur_field;
    const float h = (own.foot - PL_TOP) / (float)ROWS;
    char t[128];
    PlNote note;

    if (!own.line.leans) {
        own.line = pl_line(0, PL_TOP + (fminf(fmaxf((float)stand, 0.0f), 5.0f) + 0.5f) * h);
    }
    if (m->step == UI_DEX_ANSWER && m->found != UI_NO_VALUE && m->found > 0) {
        snprintf(t, sizeof t, "%d %s", m->found, m->said);
    } else {
        snprintf(t, sizeof t, "%s", m->said);
    }
    note = pl_note(p->c, &p->line, (float)m->in.safe_l, p->x, t, p->foot, 4);
    if (m->step == UI_DEX_CHOICES) {
        draw_picks(p, p->foot - note.h);
    } else {
        dx_field(p, UP, m->step == UI_DEX_ANSWER && m->found == 0 ? DX_EMPTY : DX_DARK);
    }
    pl_note_draw(p->c, p->s, &p->line, (float)m->in.safe_l, p->x, &note, p->foot);
    if (m->step == UI_DEX_ANSWER && m->searching != UI_NO_VALUE) {
        const float y = p->foot - note.h - 16.5f, l = (float)m->in.safe_l + 15.0f, r = p->x + fminf(pl_off(&p->line, y), pl_off(&p->line, y + 6.0f)) - 18.0f;

        pl_box(p->c, l - 0.975f, y - 0.975f, r + 0.975f, y + 6.975f, PL_INK, 255);
        pl_box(p->c, l, y, r, y + 6.0f, 0x4A505Cu, 255);
        pl_box(p->c, l, y, l + (r - l) * (float)m->searching / 1000.0f, y + 6.0f, DX_RED, 255);
    }
    draw_rows(p, at);
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
    if (m->step == UI_DEX_ANSWER && m->done.shown) {
        m->done.spot.r = (EidosUiRect){ 0, (int)PL_TOP + 1, m->in.w, (int)(p->foot - PL_TOP) - 1 };
    }
}
