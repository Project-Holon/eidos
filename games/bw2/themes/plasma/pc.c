/*
 * games/bw2/themes/plasma/pc.c -- the PC boxes, for both styles: the box
 * open on its wallpaper, the party, the Pokemon chosen on its field, and
 * the words over the page (pc_parts.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "pc_parts.h"

#include "ui_lang.h"

#define PARTY_H 46.5f           /* Helix: the box's foot row               */
#define PARTY_W 49.5f           /* Horos: the band beside it               */
#define ICON 7                  /* thirds: a place of the box              */
#define SMALL 5                 /* of the party                            */
#define NAV_W 84.0f             /* the box's name between its arrows       */
#define FUNNEL_W 25.5f
#define BAR_H 23.25f

static const u32 k_mode[3] = { PC_RED, PC_BLUE, PC_GOLD };
static const UiSpot k_nowhere;

/* ---- pieces ---- */

float pc_cell_x(const PcPage *p, int i, float y)
{
    /* the row the point is in: a little to the right of it, so that a picture stands in the middle of its place */
    const float off = !p->line.leans && fabsf(y - p->line.mid) < 1.0f ? p->ch * 0.09f : pl_off(&p->line, y);

    return p->x0 + ((float)i + 0.5f) * p->cw + off;
}

void pc_icon(const PcPage *p, const UiImage *icon, int held, float x, float y, int thirds, int dark)
{
    const float dot = fx_dot(p->c, thirds);
    UiPageMon m;

    if (icon == NULL) {
        return;
    }
    memset(&m, 0, sizeof m);
    m.icon = icon;
    m.held = held;
    x -= 16.0f * dot;
    y -= 18.5f * dot;
    pl_mon_icon(p->c, &m, x, y, 0, thirds);
    if (dark) {
        fx_image(p->c, x, y, icon, thirds, 128, p->s->light ? 0x30343Cu : 0x10141Cu, 256);
    }
}

static void keep_between(const PcPage *p, float l, float r)
{
    const float up = pl_off(&p->line, 0.0f), lean = up - pl_off(&p->line, 1.0f), turn = p->line.leans ? 0.0f : p->line.mid;

    fx_clip_left(p->c, l + up, 0.0f, lean, turn);
    fx_clip_right(p->c, r + up, 0.0f, lean, turn);
}

void pc_wall(const PcPage *p, const UiImage *wall, u32 hue, float x0, float x1, float top, float low, float a, float b, float l, float r)
{
    const float wide = x1 - x0 + 112.5f, from = fmaxf(x0, 0.0f);
    int thirds = 1;
    EidosUiRect saved;

    pl_band(p->c, &p->line, l, r, a, b, hue, 255);
    if (wall == NULL || wall->rgba == NULL) {
        return;
    }
    while (thirds < 40 && (112.0f * fx_dot(p->c, thirds) < low - top || 154.0f * fx_dot(p->c, thirds) < wide - 22.5f)) {
        thirds++;
    }
    ui_push(p->c, 0, 0, &saved);
    ui_clip(p->c, -40, (int)floorf(a), (int)p->w + 80, (int)ceilf(b) - (int)floorf(a));
    keep_between(p, l, r);
    fx_image(p->c, from + (x1 - from) / 2.0f + (p->line.leans ? 0.0f : 22.5f) - 84.0f * fx_dot(p->c, thirds),
             (top + low) / 2.0f - 96.0f * fx_dot(p->c, thirds), wall, thirds, 255, 0, 0);
    fx_clip_open(p->c);
    ui_pop(p->c, 0, 0, &saved);
}

void pc_frame(const PcPage *p, float l, float r, float a, float b, u32 rgb)
{
    pl_band_frame(p->c, &p->line, l + 1.2f, r - 1.2f, a + 0.75f, b - 0.75f, 4.8f, PL_INK);
    pl_band_frame(p->c, &p->line, l + 2.25f, r - 2.25f, a + 1.8f, b - 1.8f, 2.775f, rgb);
}

void pc_grid_lines(const PcPage *p, float x0, float w, int cols, float top, float h, int rows)
{
    int i;

    for (i = 1; i < rows; i++) {
        pl_band(p->c, &p->line, p->xl, p->xr, top + (float)i * h - 0.675f, top + (float)i * h + 0.675f, p->s->dim, 255);
    }
    for (i = 1; i < cols; i++) {
        pl_band(p->c, &p->line, x0 + (float)i * w - 0.675f, x0 + (float)i * w + 0.675f, top, top + h * (float)rows, p->s->dim, 255);
    }
}

void pc_words(const PcPage *p, float x, float y, const char *s, int on, int thirds)
{
    pl_text(p->c, x + pl_off(&p->line, y), y, s, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), thirds);
}

/* ---- the box ---- */

static u32 party_there(const UiPcPage *m)
{
    u32 there = 0;
    int i;

    for (i = 0; i < PC_COLS; i++) {
        there |= (u32)(m->place[UI_PC_PARTY + i].icon != NULL) << i;
    }
    return there;
}

static void draw_box_ground(const PcPage *p)
{
    int i, j;

    pc_wall(p, p->m->wall, p->m->boxes[p->m->box].hue, p->xl, p->xr, PL_TOP, p->low, PL_TOP, p->low, p->xl, p->xr);
    if (p->line.leans) {
        for (i = 1; i < PC_COLS; i++) {
            const float x = p->x0 + (float)i * p->cw;

            if (i & 1) {
                pl_band(p->c, &p->line, x, x + p->cw, PL_TOP, p->low, PC_DARK, 18);
            }
            pl_band(p->c, &p->line, x - 0.6f, x + 0.6f, PL_TOP, p->low, 0xFFFFFFu, 77);
        }
        return;
    }
    pl_band(p->c, &p->line, p->xr - 9.0f, p->xr, PL_TOP, p->low, 0, 41);
    for (j = 0; j < PC_ROWS; j++) {
        for (i = 0; i < PC_COLS; i++) {
            const float x = p->x0 + (float)i * p->cw, y = PL_TOP + (float)j * p->ch;

            pl_band(p->c, &p->line, x + 2.25f, x + p->cw - 2.25f, y + 2.25f, y + p->ch - 2.25f, PC_DARK, 18);
        }
    }
}

/* The party's places without its Pokemon. */
static void draw_party_ground(const PcPage *p, u32 there)
{
    const float h = (p->foot - PL_TOP) / (float)PC_COLS;
    int i;

    for (i = 0; i < PC_COLS; i++) {
        const int how = (there >> i & 1u) != 0 ? PL_REST : PL_NONE;

        if (p->line.leans) {
            const float x = p->x0 + (float)i * p->cw;

            pl_band_row(p->c, p->s, &p->line, x, x + p->cw, p->low, p->foot, how, 0);
            if (i > 0) {
                pl_band(p->c, &p->line, x - 0.675f, x + 0.675f, p->low, p->foot, p->s->dim, 255);
            }
        } else {
            const float y = PL_TOP + (float)i * h;

            pl_band_row(p->c, p->s, &p->line, p->xr, p->d, y, y + h, how, 0);
            if (i > 0) {
                pl_band(p->c, &p->line, p->xr, p->d, y - 0.675f, y + 0.675f, p->s->dim, 255);
            }
        }
    }
}

static void draw_ground(const PcPage *p, int box)
{
    if (box) {
        draw_box_ground(p);
    }
    draw_party_ground(p, party_there(p->m));
    if (p->line.leans) {
        pl_band(p->c, &p->line, p->x0, p->xr, p->low - 1.05f, p->low + 3.6f, PL_INK, 255);
        pl_band(p->c, &p->line, p->x0, p->xr, p->low, p->low + 2.55f, p->s->accent, 255);
        pl_band_row(p->c, p->s, &p->line, p->xr, p->w + 105.0f, PL_TOP, p->foot, PL_NONE, 0);
        pl_seam_here(p->c, p->s, &p->line, p->x0, PL_TOP, p->foot, 0);
        pl_seam_here(p->c, p->s, &p->line, p->xr, PL_TOP, p->foot, 0);
    } else {
        pl_seam_here(p->c, p->s, &p->line, p->xr, PL_TOP, p->foot, 0);
        pl_seam_here(p->c, p->s, &p->line, p->d, PL_TOP, p->foot, 1);
    }
}

static void lay_ground(const PcPage *p, int box)
{
    const UiPcPage *m = p->m;
    const void *const wall[2] = { m->wall, m->wall != NULL ? m->wall->rgba : NULL };
    const u32 v[4] = { party_there(m), box ? m->boxes[m->box].hue : 0u, (u32)box, (u32)p->line.leans };
    const float at[4] = { p->w, p->foot, p->x0, p->line.mid };
    float least, most;
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (pl_part(p->c, &part, "pc ground", p->line.leans, fx_key(fx_key(fx_key(0, box ? wall : NULL, box ? sizeof wall : 0), v, sizeof v), at, sizeof at),
                p->line.leans ? p->x0 + least : 0.0f, PL_TOP, p->line.leans ? p->w : p->d + most, p->foot)) {
        draw_ground(p, box);
        fx_part_end(p->c, &part);
    }
}

/* Where place i stands: its sides and its rows. */
static void place_box(const PcPage *p, int i, float *l, float *r, float *a, float *b)
{
    if (i < UI_PC_PARTY) {
        *l = p->x0 + (float)(i % PC_COLS) * p->cw;
        *r = *l + p->cw;
        *a = PL_TOP + (float)(i / PC_COLS) * p->ch;
        *b = *a + p->ch;
    } else if (p->line.leans) {
        *l = p->x0 + (float)(i - UI_PC_PARTY) * p->cw;
        *r = *l + p->cw;
        *a = p->low + 2.55f;
        *b = p->foot;
    } else {
        const float h = (p->foot - PL_TOP) / (float)PC_COLS;

        *l = p->xr + 2.0f;
        *r = p->d - 2.0f;
        *a = PL_TOP + (float)(i - UI_PC_PARTY) * h;
        *b = *a + h;
    }
}

static void place_middle(const PcPage *p, int i, float *x, float *y)
{
    float l, r, a, b;

    place_box(p, i, &l, &r, &a, &b);
    *y = i >= UI_PC_PARTY && p->line.leans ? p->low + PARTY_H / 2.0f + 1.5f : (a + b) / 2.0f;
    *x = i < UI_PC_PARTY ? pc_cell_x(p, i % PC_COLS, *y) : (l + r) / 2.0f + pl_off(&p->line, *y);
}

static void draw_place(const PcPage *p, int i)
{
    const UiPcPlace *q = &p->m->place[i];
    float x, y;
    int l, r, low, thirds = i < UI_PC_PARTY ? ICON : SMALL;

    if (q->icon != NULL) {
        place_middle(p, i, &x, &y);
        if (i >= UI_PC_PARTY && !p->line.leans) {       /* Horos' party stands between two lines */
            pl_own_box(q->icon, &l, &r, &low);
            thirds -= r - l > 24;
        }
        pc_icon(p, q->icon, q->held, x, y, thirds, q->miss);
    }
}

/* ---- the Pokemon shown ---- */

/* Horos' field begins at its line. */
static void draw_field_horos(const PcPage *p, const PlType *t, float floor_y)
{
    EidosUiCtx *c = p->c;
    const float x = p->d, l = x - 6.75f, r = p->w + 6.75f, z = floor_y - 30.0f, low = p->foot + 6.75f;
    const u32 between = pl_mix(t->field, t->stripe, 0.5f), deep = pl_mix(t->foot, 0u, 0.22f);

    pl_box(c, l, PL_TOP, r, low, t->field, 255);
    pl_fill(c, (const FxPoint[5]){ { x + 90.0f, PL_TOP }, { x + 157.5f, PL_TOP }, { x + 30.0f, p->foot }, { l, p->foot }, { l, 247.5f } }, 5, t->stripe, 255);
    pl_lean(c, x + 177.0f, x + 196.5f, PL_TOP, x + 49.5f, x + 69.0f, p->foot, between, 255);
    pl_dots(c, (const FxPoint[4]){ { l, PL_TOP }, { r, PL_TOP }, { r, z }, { l, z } }, 4, t->foot, 56, 7.5f, 1.65f);
    pl_fill(c, (const FxPoint[4]){ { l, z + 6.0f }, { r, z - 6.0f }, { r, low }, { l, low } }, 4, t->foot, 255);
    pl_fill(c, (const FxPoint[4]){ { l, z + 55.5f }, { r, z + 43.5f }, { r, low }, { l, low } }, 4, deep, 255);
    pl_fill(c, (const FxPoint[4]){ { l, z + 4.5f }, { r, z - 7.5f }, { r, z - 6.0f }, { l, z + 6.0f } }, 4, t->stripe, 255);
}

static void lay_field(const PcPage *p, const PlType *t, float floor_y)
{
    const u32 rgb[3] = { t->field, t->stripe, t->foot };
    const float at[3] = { p->w, floor_y, p->d };
    float least, most;
    FxPart part;

    if (p->line.leans) {
        pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
        pl_field(p->c, &p->m->in, t, floor_y, p->x0 + most);
    } else if (pl_part(p->c, &part, "pc field", 0, fx_key(fx_key(0, rgb, sizeof rgb), at, sizeof at), p->d - 3.0f, PL_TOP, p->w, p->foot)) {
        draw_field_horos(p, t, floor_y);
        fx_part_end(p->c, &part);
    }
}

static void draw_figure(const PcPage *p, float floor_y)
{
    const UiPcPage *m = p->m;
    const float room = floor_y - 74.0f;
    float x = p->d + 9.0f + (p->w - (float)m->in.safe_r - p->d - 9.0f) / 2.0f;
    UiPageMon egg;
    int l, r, low;

    if (p->line.leans) {
        x = (p->x0 - pl_off(&p->line, floor_y)) / 2.0f + pl_off(&p->line, floor_y - 40.0f);
    }
    if (m->who.egg) {
        memset(&egg, 0, sizeof egg);
        egg.egg = 1;
        egg.gender = 2;
        pl_mon_shadow(p->c, &egg, x, floor_y, room);
        pl_mon(p->c, &egg, x, floor_y, room, 0);
    } else if (m->who.picture != NULL && m->who.picture->rgba != NULL) {
        if (p->line.leans) {        /* a wide one keeps away from the line */
            pl_own_box(m->who.picture, &l, &r, &low);
            x = fminf(x, fmaxf((float)(r - l + 1) + 4.0f, p->x0 + pl_off(&p->line, floor_y - (float)low * 0.8f) - (float)(r - l + 1) - 6.75f));
        }
        pl_figure(p->c, m->who.picture, x, floor_y, room);
    }
}

static void fact(const PcPage *p, float x, float gap, float y, const char *name, const char *value, u32 ink)
{
    const float room = (p->line.leans ? p->x0 + pl_off(&p->line, y) : p->w - (float)p->m->in.safe_r) - 8.0f - x - gap;

    pl_text(p->c, x, y, name, ink, (s32)PL_SHADOW, 3);
    pl_text(p->c, x + gap, y, value, PL_PAPER, (s32)PL_SHADOW, fx_text_w(p->c, value, UI_FONT_LARGE, 3) > room ? 2 : 3);
}

static void draw_facts(const PcPage *p, const PlType *t)
{
    EidosUiCtx *c = p->c;
    const UiPcPage *m = p->m;
    const float x = p->line.leans ? (float)m->in.safe_l + 15.0f : p->d + 12.0f + pl_off(&p->line, 39.75f);
    const float end = p->line.leans ? p->x0 + pl_off(&p->line, 66.0f) - 12.0f : p->w - (float)m->in.safe_r - 9.0f;
    const char *const name[3] = { m->label.nature, m->label.ability, m->label.item };
    const char *const value[3] = { m->who.nature, m->who.ability, m->who.item };
    float gap = 46.5f, at, level;
    char n[16];
    int i;

    if (!m->who.there) {
        const UiPcBox *b = &m->boxes[m->box];

        snprintf(n, sizeof n, "%d/%d", b->n, UI_PC_PARTY);
        pl_text_deep(c, x - 0.75f, 36.0f, b->name, PL_PAPER, pl_text_fit(c, b->name, end - x, 6));
        pl_text(c, x, 69.75f, b->n == 0 ? ui_tr("No Pok\xC3\xA9mon here") : n, PL_PAPER, (s32)PL_SHADOW, b->n == 0 ? 3 : 4);
        return;
    }
    if (m->who.egg) {
        pl_text_deep(c, x - 0.75f, 36.0f, m->who.name, PL_PAPER, pl_text_fit(c, m->who.name, end - x, 6));
        return;
    }
    level = x + fmaxf(48.0f, fx_text_w(c, m->who.number, UI_FONT_LARGE, 3) + 6.0f);
    pl_text(c, x, 39.75f, m->who.number, 0xF0F2F8u, (s32)PL_SHADOW, 3);
    pl_text(c, level, 39.75f, m->who.level, PL_PAPER, (s32)PL_SHADOW, 3);
    pl_sex(c, level + fx_text_w(c, m->who.level, UI_FONT_LARGE, 3) + 4.0f, 38.0f, m->who.gender, 3);
    pl_text_deep(c, x - 0.75f, 45.75f, m->who.name, PL_PAPER, pl_text_fit(c, m->who.name, end - x, 6));
    pl_type(c, x - 3.0f, 70.5f, m->who.type[0]);
    if (m->who.type[1] != m->who.type[0]) {
        pl_type(c, x + 33.0f, 70.5f, m->who.type[1]);
    }
    for (i = 0; i < 3; i++) {
        gap = fmaxf(gap, fx_text_w(c, name[i], UI_FONT_LARGE, 3) + 6.0f);
    }
    at = p->line.leans ? x : p->d + 12.4f + pl_off(&p->line, p->foot - 15.0f);
    for (i = 0; i < 3; i++) {
        fact(p, at, gap, p->foot - 49.5f + 15.75f * (float)i, name[i], value[i], pl_mix(t->stripe, 0xFFFFFFu, 0.55f));
    }
}

static void draw_who(const PcPage *p)
{
    const UiPcPage *m = p->m;
    const PlType box = pl_field_type(PC_BOX_RGB);
    const PlType *const t = m->who.there && !m->who.egg ? pl_type_colours(m->who.type[0] == 0 && m->who.type[1] > 0 ? m->who.type[1] : m->who.type[0]) : &box;
    const float floor_y = p->foot - (p->line.leans ? 78.0f : 75.0f);

    lay_field(p, t, floor_y);
    if (m->open != UI_PC_FILTER && m->open != UI_PC_CHOICE) {
        draw_figure(p, floor_y);
    }
}

/* ---- the cursor and the hand ---- */

static int over_place(const UiPcPage *m)
{
    const int at = m->hand.on ? m->hand.over : m->at_lit ? m->at : m->chosen;

    return at >= 0 && at < UI_PC_PLACES ? at : -1;
}

static void draw_cursor(const PcPage *p)
{
    const UiPcPage *m = p->m;
    const int at = over_place(m), mode = m->hand.on && m->hand.item ? 2 : m->n_tool > 0 ? ui_clamp(m->tool_cur, 0, 2) : 0;
    float l, r, a, b, x, y;

    if (at >= 0 && !(m->hand.on && m->hand.follows && m->hand.bad)) {
        place_box(p, at, &l, &r, &a, &b);
        if (at < UI_PC_PARTY) {
            pc_frame(p, l, r, a, b, k_mode[mode]);
        } else {
            pl_band_frame(p->c, &p->line, l + 1.5f, r - 1.5f, a + 0.75f, b - 0.75f, 3.0f, k_mode[mode]);
        }
    }
    if (!m->hand.on || m->hand.icon == NULL) {
        return;
    }
    if (m->hand.follows) {
        x = (float)m->hand.x;
        y = (float)m->hand.y;
    } else if (at >= 0) {
        place_middle(p, at, &x, &y);
        x += 9.0f;
        y -= 9.0f;
    } else {
        x = m->name.r.w > 0 ? (float)(m->name.r.x + m->name.r.w / 2) : p->w / 2.0f;
        y = 40.0f;
    }
    if (m->hand.item) {
        pl_goods_icon(p->c, m->hand.icon, x + 14.0f, y - 12.0f, 5);
    } else {
        pc_icon(p, m->hand.icon, 0, x, y - 4.0f, at >= UI_PC_PARTY ? ICON : 9, 0);
    }
}

/* ---- the words over the page ---- */

static void bar_piece(const PcPage *p, float x, float w, float a, float b, u32 rgb)
{
    const float up = p->line.leans ? (BAR_H / 2.0f - a) * 0.30f : 0.0f, down = p->line.leans ? (BAR_H / 2.0f - b) * 0.30f : 0.0f;

    pl_lean(p->c, x + up, x + w + up, a, x + down, x + w + down, b, rgb, 255);
}

static void bar_frame(const PcPage *p, float x, float w)
{
    bar_piece(p, x + 1.5f, w - 3.0f, 1.5f, 4.2f, PC_RED);
    bar_piece(p, x + 1.5f, w - 3.0f, BAR_H - 4.2f, BAR_H - 1.5f, PC_RED);
    bar_piece(p, x + 1.5f, 2.7f, 1.5f, BAR_H - 1.5f, PC_RED);
    bar_piece(p, x + w - 4.2f, 2.7f, 1.5f, BAR_H - 1.5f, PC_RED);
}

static UiSpot bar_spot(const PcPage *p, float x, float w)
{
    const float lean = p->line.leans ? 0.30f : 0.0f, up = BAR_H / 2.0f * lean;
    const UiSpot s = { { (int)(x + up), 0, (int)(x + w + up) - (int)(x + up), (int)PL_TOP }, lean, lean, 0 };

    return s;
}

static void side_arrow(const PcPage *p, float x, float way)
{
    const float y = BAR_H / 2.0f;

    pl_fill(p->c, way < 0.0f ? (const FxPoint[3]){ { x - 4.5f, y }, { x + 2.7f, y - 5.4f }, { x + 2.7f, y + 5.4f } }
                             : (const FxPoint[3]){ { x + 4.5f, y }, { x - 2.7f, y + 5.4f }, { x - 2.7f, y - 5.4f } }, 3, p->s->ink, 255);
}

static void funnel(const PcPage *p, float x, float y, u32 rgb)
{
    pl_fill(p->c, (const FxPoint[4]){ { x - 6.75f, y - 6.0f }, { x + 6.75f, y - 6.0f }, { x + 1.65f, y + 0.75f }, { x - 1.65f, y + 0.75f } }, 4, rgb, 255);
    pl_fill(p->c, (const FxPoint[4]){ { x - 1.65f, y }, { x + 1.65f, y }, { x + 1.65f, y + 4.5f }, { x - 1.65f, y + 6.75f } }, 4, rgb, 255);
}

static int filter_open(const UiPcPage *m)
{
    return m->open == UI_PC_FILTER || m->open == UI_PC_CHOICE;
}

static void draw_nav(const PcPage *p, float x)
{
    UiPcPage *m = p->m;
    int page, pages = 0;
    char count[16];
    const char *name = m->boxes[m->open == UI_PC_BOXLIST ? ui_clamp(m->box_cur, 0, m->n_box - 1) : m->box].name;
    int thirds;

    if (m->open == UI_PC_WALLPAPERS) {      /* the arrows turn its pages */
        pc_wall_page(p, &page, &pages);
        snprintf(count, sizeof count, "%d/%d", page + 1, pages);
        name = pages > 1 ? count : name;
    }
    thirds = pl_text_fit(p->c, name, NAV_W - 34.0f, 4);

    side_arrow(p, x + 9.75f, -1.0f);
    side_arrow(p, x + NAV_W - 9.75f, 1.0f);
    if (pages > 1) {
        m->row_back = bar_spot(p, x, NAV_W / 2.0f);
        m->row_on = bar_spot(p, x + NAV_W / 2.0f, NAV_W / 2.0f);
    }
    pl_text(p->c, x + (NAV_W - fx_text_w(p->c, name, UI_FONT_LARGE, thirds)) / 2.0f, BAR_H / 2.0f, name, p->s->ink, pl_row_shadow(p->s, 0), thirds);
    if (m->open == UI_PC_LOOK) {
        m->prev = bar_spot(p, x, 24.0f);
        m->name = bar_spot(p, x + 24.0f, NAV_W - 48.0f);
        m->next = bar_spot(p, x + NAV_W - 24.0f, 24.0f);
        if (m->at_lit && m->at >= UI_PC_AT_PREV && m->at <= UI_PC_AT_NEXT) {
            bar_frame(p, m->at == UI_PC_AT_NAME ? x + 22.0f : m->at == UI_PC_AT_PREV ? x - 1.0f : x + NAV_W - 24.0f,
                      m->at == UI_PC_AT_NAME ? NAV_W - 44.0f : 25.0f);
        }
    }
}

/* What the box's own buttons do: words beside its name. */
static void draw_acts(const PcPage *p, float x, float right)
{
    UiPcPage *m = p->m;
    const int cur = m->open == UI_PC_LOOK && m->at_lit ? m->at - UI_PC_AT_ACT : -1;
    const char *word[UI_PC_ACTS];
    char large[UI_PC_ACTS][40];
    UiSpot spot[UI_PC_ACTS];
    int i;

    for (i = 0; i < m->n_act && i < UI_PC_ACTS; i++) {
        pl_upper(large[i], sizeof large[i], m->act[i].label);
        word[i] = large[i];
    }
    if (i == 0) {
        return;
    }
    pl_bar_words(p->c, p->s, p->line.leans, x, right, word, i, cur, PC_RED, spot);
    while (m->open == UI_PC_LOOK && i-- > 0) {
        m->act[i].spot = spot[i];
    }
}

/* Horos: ONE, GROUP, ITEMS and the filter at the bar's right end; "PARTY" over its band. */
static void draw_bar_end(const PcPage *p)
{
    UiPcPage *m = p->m;
    const float end = p->w - (float)m->in.safe_r, top = pl_off(&p->line, PL_TOP);
    const float x = p->xr + PARTY_W / 2.0f + top - 4.0f, w = fx_text_w(p->c, ui_tr("PARTY"), UI_FONT_LARGE, 3);
    const char *word[3];
    UiSpot spot[3];
    int i;

    pl_text(p->c, x - w / 2.0f, BAR_H / 2.0f, ui_tr("PARTY"), p->s->dim, pl_row_shadow(p->s, 0), 3);
    pl_arrow(p->c, x + w / 2.0f + 7.0f, BAR_H / 2.0f, 1.0f, 3.0f, p->s->dim);
    if (m->n_tool > 0) {
        for (i = 0; i < m->n_tool && i < 3; i++) {
            word[i] = m->tool[i].label;
        }
        pl_bar_words(p->c, p->s, 0, p->d + top + 3.0f, end - FUNNEL_W - 1.0f, word, i, m->tool_cur, k_mode[ui_clamp(m->tool_cur, 0, 2)], spot);
        while (i-- > 0) {
            m->tool[i].spot = spot[i];
        }
    }
    if (m->filter.here || m->filter.on || filter_open(m)) {
        const int lit = filter_open(m);

        if (lit) {
            pl_shade(p->c, (const FxPoint[4]){ { end - FUNNEL_W, 0 }, { p->w, 0 }, { p->w, BAR_H }, { end - FUNNEL_W, BAR_H } }, 4, p->s->on_top, p->s->on_low);
            pl_box(p->c, end - FUNNEL_W, BAR_H - 2.7f, p->w, BAR_H, PC_RED, 255);
        } else if (m->filter.on) {
            pl_box(p->c, end - FUNNEL_W, 0.0f, p->w, BAR_H, PC_BLUE, 255);
        }
        funnel(p, end - FUNNEL_W / 2.0f, BAR_H / 2.0f, lit ? pl_row_ink(p->s, 1) : m->filter.on ? 0xFFFFFFu : p->s->ink);
        m->filter.sign.spot = bar_spot(p, end - FUNNEL_W, FUNNEL_W + (float)m->in.safe_r);
    }
}

/* Helix: the same as plates in the lane at the right. */
static UiSpot plate(const PcPage *p, float y, int lit, u32 rgb, float *x)
{
    const float h = 22.5f;

    *x = p->xr + 9.0f;
    pl_band(p->c, &p->line, *x - 1.5f, p->w + 105.0f, y - 1.5f, y + h + 1.5f, PL_INK, 255);
    pl_band_shade(p->c, &p->line, *x, p->w + 105.0f, y, y + h, lit ? p->s->on_top : p->s->row_top, lit ? p->s->on_low : p->s->row_low);
    pl_band(p->c, &p->line, *x, *x + 4.5f, y, y + h, rgb, 255);
    return pl_band_spot(&p->line, p->xr, p->w + 40.0f, y - 2.0f, y + h + 2.0f);
}

static void draw_lane(const PcPage *p)
{
    UiPcPage *m = p->m;
    const float low = p->foot - 23.25f, x0 = p->xr + pl_off(&p->line, low) + 15.75f;
    float x;
    int i;

    for (i = 0; i < m->n_tool && i < 3; i++) {
        const float y = p->foot - 128.5f + 27.0f * (float)i;
        const int lit = i == m->tool_cur;

        m->tool[i].spot = plate(p, y, lit, lit ? k_mode[i] : p->s->dim, &x);
        pc_words(p, x + 13.5f, y + 11.25f, m->tool[i].label, lit, 3);
    }
    if (m->filter.here || m->filter.on || filter_open(m)) {
        const float y = p->foot - 166.0f;
        const int lit = filter_open(m);

        m->filter.sign.spot = plate(p, y, lit, lit ? PC_RED : PC_BLUE, &x);
        if (!lit && m->filter.on) {
            pl_band(p->c, &p->line, x, p->w + 105.0f, y, y + 22.5f, PC_BLUE, 255);
        }
        funnel(p, x + 19.5f + pl_off(&p->line, y + 11.25f), y + 11.25f, lit ? pl_row_ink(p->s, 1) : m->filter.on ? 0xFFFFFFu : p->s->ink);
    }
    if (m->open != UI_PC_WALLPAPERS && m->open != UI_PC_CHOICE) {
        pl_text(p->c, x0 + 6.75f, low, ui_tr("PARTY"), p->s->dim, pl_row_shadow(p->s, 0), 3);
        pl_fill(p->c, (const FxPoint[3]){ { x0 - 3.0f, low }, { x0 + 1.8f, low - 3.6f }, { x0 + 1.8f, low + 3.6f } }, 3, p->s->dim, 255);
    }
}

static void draw_bar(const PcPage *p)
{
    const UiPcPage *m = p->m;
    char title[48];
    float head, x;

    pl_upper(title, sizeof title, ui_tr("Boxes"));
    pl_top_bar(p->c, p->s, &m->in);
    head = pl_page_head(p->c, &m->in, UI_ENTRY_POKEMON, title);
    x = fmaxf(head, p->line.leans ? p->x0 + pl_off(&p->line, BAR_H / 2.0f) + 3.0f : (float)m->in.safe_l + 91.5f);
    draw_nav(p, x);
    draw_acts(p, x + NAV_W + 8.0f, p->line.leans ? p->w - (float)m->in.safe_r - 6.0f : p->xr + pl_off(&p->line, PL_TOP) - 6.0f);
    if (!p->line.leans) {
        draw_bar_end(p);
    }
}

/* ---- the page ---- */

static PcPage page_at(EidosUiCtx *c, int leans, UiPcPage *m)
{
    const float narrow = fmaxf(0.0f, 640.0f - (float)m->in.w) / 64.0f;
    PcPage p;

    m->box = ui_clamp(m->box, 0, UI_PC_BOXES - 1);
    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.line = pl_line(leans, leans ? p.foot / 2.0f : (PL_TOP + p.foot) / 2.0f);
    p.x0 = (float)m->in.safe_l + (leans ? 207.0f - 25.5f * narrow : 4.5f);
    p.cw = (leans ? 64.125f : 58.5f) - 6.375f * narrow;
    p.low = p.foot - (leans ? PARTY_H : 0.0f);
    p.ch = (p.low - PL_TOP) / (float)PC_ROWS;
    p.xr = p.x0 + (float)PC_COLS * p.cw + (leans ? 0.0f : 6.75f);
    p.xl = leans ? p.x0 : fminf(-75.0f, -0.42f * p.line.mid);
    p.d = p.xr + PARTY_W;
    return p;
}

static void clear_spots(UiPcPage *m)
{
    int i;

    for (i = 0; i < UI_PC_PLACES; i++) {
        m->place[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_BOXES; i++) {
        m->boxes[i].spot = m->boxes[i].file = k_nowhere;
    }
    for (i = 0; i < UI_PC_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_BUTTONS; i++) {
        m->button[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_ACTS; i++) {
        m->act[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_MARKS; i++) {
        m->mark[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        m->filter.row[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_PC_CHOICES; i++) {
        m->choice.row[i].spot = k_nowhere;
    }
    m->tool[0].spot = m->tool[1].spot = m->tool[2].spot = m->filter.sign.spot = m->filter.turn.spot = m->filter.reset.spot = k_nowhere;
    m->prev = m->next = m->name = m->grid = m->panel = m->close.spot = m->choice.back = m->choice.on = m->row_back = m->row_on = k_nowhere;
    m->rows_seen = m->across_rows = m->across_boxes = m->choice.seen = m->choice.across = m->choice.paged = 0;
}

static void place_spots(const PcPage *p)
{
    UiPcPage *m = p->m;
    float l, r, a, b;
    int i;

    for (i = 0; i < UI_PC_PLACES; i++) {
        place_box(p, i, &l, &r, &a, &b);
        m->place[i].spot = pl_band_spot(&p->line, l, r, a, b);
    }
    m->grid = pl_band_spot(&p->line, p->line.leans ? p->x0 : (float)m->in.safe_l, p->xr, PL_TOP, p->low);
}

void pl_pc(EidosUiCtx *c, int leans, UiPcPage *m)
{
    const PcPage p = page_at(c, leans, m);
    const int listed = m->open == UI_PC_BOXLIST || m->open == UI_PC_WALLPAPERS || m->open == UI_PC_CHOICE;
    const PlType box = pl_field_type(PC_BOX_RGB);
    const char *const right = m->hints.right;
    int i;

    clear_spots(m);
    draw_who(&p);
    lay_ground(&p, !listed);
    for (i = listed ? UI_PC_PARTY : 0; i < UI_PC_PLACES; i++) {
        draw_place(&p, i);
    }
    if (filter_open(m)) {
        pc_filter(&p);
    } else {
        draw_facts(&p, m->who.there && !m->who.egg ? pl_type_colours(m->who.type[0]) : &box);
    }
    if (m->open == UI_PC_LOOK) {
        place_spots(&p);
    } else if (m->open == UI_PC_MENU || m->open == UI_PC_ASK || m->open == UI_PC_MARK) {
        pc_menu(&p);
    } else if (m->open == UI_PC_BOXLIST) {
        pc_box_list(&p);
    } else if (m->open == UI_PC_WALLPAPERS) {
        pc_wallpapers(&p);
    } else if (m->open == UI_PC_CHOICE) {
        pc_choices(&p);
    }
    if (listed) {
        pl_seam(c, p.s, &p.line, p.xr, PL_TOP, p.foot, 0);
    }
    if (leans) {
        draw_lane(&p);
    }
    draw_bar(&p);
    if (m->open == UI_PC_LOOK) {
        draw_cursor(&p);
    }
    if (m->hints.right == NULL || m->hints.right[0] == '\0') {
        m->hints.right = m->open == UI_PC_ASK || m->open == UI_PC_FILTER || m->open == UI_PC_CHOICE ? "" : m->words;
    }
    pl_hints_words(c, &m->in, &m->hints, p.s->accent);
    m->hints.right = right;
}
