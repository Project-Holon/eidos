/*
 * games/bw2/themes/plasma/dex.c -- the Pokedex: its list, and what its
 * pages share.  Horos opens the chosen row at the line's point, Helix gives
 * every Pokemon a lane, the chosen one a wide one.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "dex_parts.h"

#include "ui_lang.h"

#define LINE_X 300.75f
#define ENTRY_X 195.75f         /* Helix: the line beside an entry         */
#define SEARCH_X 247.5f         /* ... and beside the search               */
#define ENTRY_END 592.5f        /* where an entry's lanes end, on a page 640 dots wide */
#define UP 63.0f                /* the feet of the shown one, up from the page's foot */
/* Horos' list */
#define OPEN_H 69.0f
#define REST_LEAST 30.5f
/* Helix's */
#define LANES 7
#define LANE_W 62.5f
#define SIGN_H 58.5f
#define FEET 11.25f             /* over the lanes' names                   */

static const UiSpot k_nowhere;

/* ---- what the pages share ---- */

UiPageMon dx_mon(int species, int form, int gender, int shiny, const UiImage *icon)
{
    UiPageMon m;

    memset(&m, 0, sizeof m);
    m.name = "";
    m.species = species;
    m.form = form;
    m.gender = gender;
    m.shiny = shiny;
    m.status = UI_NO_VALUE;
    m.icon = icon;
    return m;
}

u32 dx_shown_key(const UiDexPage *m)
{
    const UiDexMon *q = &m->shown;
    const int v[11] = { q->species, q->form, q->gender, q->shiny, q->number, q->state, q->type1, q->type2, m->in.w, m->in.h, m->in.safe_l };

    return fx_key_text(fx_key_text(fx_key(0, v, sizeof v), q->name), q->kind);
}

static PlType field_of(const UiDexMon *q)
{
    const UiPageMon mon = dx_mon(q->species, q->form, q->gender, q->shiny, NULL);

    return q->species > 0 && q->state != 0 ? *pl_mon_type(&mon) : pl_field_type(DX_NONE);
}

void dx_field(const DxPage *p, float up, int how)
{
    const UiDexMon *q = &p->m->shown;
    const UiPageMon mon = dx_mon(q->species, q->form, q->gender | (p->m->back ? UI_MON_BACK : 0), q->shiny, NULL);
    const PlType t = how == DX_EMPTY ? pl_field_type(DX_NONE) : field_of(q);
    const float floor_y = p->foot - up, room = floor_y - PL_TOP - 4.5f, left = (float)p->m->in.safe_l;
    float least, most, h, w = pl_mon_width(p->c, &mon, room, &h), at = left + 132.0f;
    const int v[3] = { (int)(up * 4.0f), how, p->m->back };
    FxPart part;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    pl_field(p->c, &p->m->in, &t, floor_y, p->x + most);
    if (p->line.leans) {
        at = fminf((left + p->x) / 2.0f + pl_off(&p->line, floor_y - 45.0f) / 2.0f, p->x + pl_off(&p->line, floor_y) - 9.0f - w / 2.0f);
    }
    if (q->species <= 0 || how == DX_EMPTY) {
        return;
    }
    if (q->state == 0) {
        dx_centred(p, at - pl_off(&p->line, 187.5f), 187.5f, "?", pl_mix(t.field, 0xFFFFFFu, 0.25f), -1, 16);
        return;
    }
    if (pl_part(p->c, &part, "dex shadow", p->line.leans, fx_key(dx_shown_key(p->m), v, sizeof v), 0.0f, PL_TOP, p->x + most, p->foot)) {
        pl_mon_shadow(p->c, &mon, at, floor_y, room);
        fx_part_end(p->c, &part);
    }
    pl_mon_tinted(p->c, &mon, at, floor_y, room, how == DX_DARK ? 0u : p->m->move, 0x20242Cu, how == DX_DARK ? 256 : 0);
}

void dx_name(const DxPage *p, int ball)
{
    const UiDexMon *q = &p->m->shown;
    const float left = (float)p->m->in.safe_l, room = p->x + pl_off(&p->line, 56.0f) - left - (ball ? 42.0f : 24.0f);
    const char *const name = q->name[0] != '\0' ? q->name : "-----";
    const int thirds = pl_text_fit(p->c, name, room, 6), key[2] = { ball, thirds };
    float x = left + 12.0f;
    char t[24];
    FxPart part;

    if (q->species <= 0 || !pl_part(p->c, &part, "dex name", p->line.leans, fx_key(dx_shown_key(p->m), key, sizeof key), left, PL_TOP, p->x + 100.0f, 105.0f)) {
        return;
    }
    snprintf(t, sizeof t, "%s%03d", ui_tr("No."), q->number);
    pl_text(p->c, left + 15.0f, 39.75f, t, 0xF0F2F8u, (s32)PL_SHADOW, 3);
    pl_text_deep(p->c, left + 14.25f, 45.75f + 1.3f * (float)(6 - thirds), name, PL_PAPER, thirds);
    if (ball && q->state == 2) {
        pl_ball(p->c, left + 31.5f + fx_text_w(p->c, name, UI_FONT_LARGE, thirds), 57.75f, 3);
    }
    pl_text(p->c, left + 15.0f, 79.5f, q->kind, PL_PAPER, (s32)PL_SHADOW, 3);
    if (q->type1 != UI_NO_VALUE) {
        pl_type(p->c, x, 88.5f, q->type1);
        x += 36.0f;
    }
    if (q->type2 != UI_NO_VALUE) {
        pl_type(p->c, x, 88.5f, q->type2);
    }
    fx_part_end(p->c, &part);
}

void dx_centred(const DxPage *p, float mid, float y, const char *s, u32 ink, s32 shadow, int thirds)
{
    pl_text(p->c, mid + pl_off(&p->line, y) - fx_text_w(p->c, s, UI_FONT_LARGE, thirds) / 2.0f, y, s, ink, shadow, thirds);
}

UiSpot dx_spot(const DxPage *p, float l, float r, float y0, float y1)
{
    UiSpot s = pl_band_spot(&p->line, l, r, y0, y1);

    if (!p->line.leans && r >= p->w) {
        s.lean_r = 0.0f;
    }
    return s;
}

void dx_ground(const DxPage *p, float l, float r, float y0, float y1)
{
    pl_band_row(p->c, p->s, &p->line, l, r, y0, y1, PL_REST, 0);
}

/* ---- Horos' list ---- */

typedef struct Rows {
    float open, rest, over;
    int n, at;                  /* how many are seen; the open one, or -1  */
} Rows;

static Rows rows_of(const DxPage *p)
{
    const UiDexPage *m = p->m;
    const float h = p->foot - PL_TOP;
    Rows r;

    r.open = OPEN_H;
    r.n = 1 + (int)((h - OPEN_H) / REST_LEAST);
    r.n = r.n > UI_DEX_ROWS - 1 ? UI_DEX_ROWS - 1 : r.n;
    r.at = m->slide == 0 && m->cur < r.n ? m->cur : -1;
    r.rest = r.at >= 0 ? (h - OPEN_H) / (float)(r.n - 1) : h / (float)r.n;
    r.open = r.at >= 0 ? OPEN_H : r.rest;
    r.over = (float)m->slide * r.rest / 256.0f;
    return r;
}

static void row_at(const Rows *r, int i, float *y, float *h)
{
    *h = i == r->at ? r->open : r->rest;
    *y = PL_TOP + (float)i * r->rest + (r->at >= 0 && i > r->at ? r->open - r->rest : 0.0f) - r->over;
}

static void draw_row(const DxPage *p, const UiDexRow *q, int on, float y, float h)
{
    const float mid = y + h / 2.0f, x = p->x + 18.0f + pl_off(&p->line, mid), right = p->w - (float)p->m->in.safe_r;
    const u32 ink = q->state != 0 || on ? pl_row_ink(p->s, on) : p->s->dim;
    const s32 shadow = pl_row_shadow(p->s, on);
    const float words = x + (on ? 103.5f : 67.5f), end = right - (on ? 48.0f : 42.0f);
    char t[16];

    if (q->icon != NULL) {
        const int thirds = on ? 6 : 3;
        const float dot = fx_dot(p->c, thirds);

        fx_image(p->c, x + (on ? 21.0f : 13.5f) - 16.0f * dot, mid - 18.5f * dot - (on ? 3.0f : 0.75f), q->icon, thirds, 255, 0, 0);
    }
    snprintf(t, sizeof t, "%03d", q->number);
    pl_text(p->c, x + (on ? 60.0f : 34.5f), mid, t, on ? pl_mix(p->s->on_ink, 0x808890u, 0.5f) : p->s->dim, shadow, on ? 5 : 4);
    pl_text(p->c, words, mid, q->name[0] != '\0' ? q->name : "-----", ink, shadow, pl_text_fit(p->c, q->name, end - words, on ? 6 : 4));
    if (q->state == 2) {
        pl_ball(p->c, right - (on ? 24.0f : 22.5f), mid, on ? 4 : 3);
    }
}

static u32 list_key(const UiDexPage *m)
{
    const int v[10] = { m->n, m->first, m->n_row, m->cur, m->slide, m->in.w, m->in.h, m->in.safe_r, m->in.safe_l, 0 };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    for (i = 0; i < m->n_row; i++) {
        const UiDexRow *q = &m->row[i];
        const int own[5] = { q->species, q->form, q->gender, q->number, q->state };

        key = fx_key_text(fx_key(fx_key(key, own, sizeof own), &q->icon, sizeof q->icon), q->name);
    }
    return key;
}

/* The arrows of a longer list; one that stands on the chosen row takes that row's ink. */
static void more(const DxPage *p, const Rows *r)
{
    const UiDexPage *m = p->m;

    if (m->first > 0) {
        pl_arrow(p->c, p->w - 7.5f, PL_TOP + 10.5f, -1.0f, 3.75f, pl_row_ink(p->s, r->at == 0));
    }
    if (m->first + r->n < m->n) {
        pl_arrow(p->c, p->w - 7.5f, p->foot - 10.5f, 1.0f, 3.75f, pl_row_ink(p->s, r->at == r->n - 1));
    }
}

static void list_rows(const DxPage *p)
{
    UiDexPage *m = p->m;
    const Rows r = rows_of(p);
    float least, most, y, h;
    FxPart part;
    int i;

    m->seen_rows = r.n;
    m->list = pl_band_spot(&p->line, p->x, p->w, PL_TOP, p->foot);
    for (i = 0; i < m->n_row; i++) {
        row_at(&r, i, &y, &h);
        m->row[i].spot = dx_spot(p, p->x, p->w, fmaxf(y, PL_TOP), fminf(y + h, p->foot));
    }
    dx_field(p, UP, 0);
    dx_name(p, 0);
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (pl_part(p->c, &part, "dex list", 0, list_key(m), p->x + least, PL_TOP, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, PL_TOP, p->foot, PL_NONE, 0);
        for (i = 0; i < m->n_row; i++) {
            const int on = i == r.at;

            row_at(&r, i, &y, &h);
            h = i + 1 == r.n && r.over == 0.0f ? p->foot - y : h;
            pl_band_row(p->c, p->s, &p->line, p->x, p->end, y, y + h, on ? PL_CHOSEN : m->row[i].state != 0 ? PL_REST : PL_NONE, DX_RED);
            if (i > 0 && !on && i - 1 != r.at) {
                pl_rule(p->c, p->s, &p->line, p->x, p->end, y);
            }
            draw_row(p, &m->row[i], on, y, h);
        }
        if (r.at >= 0) {
            row_at(&r, r.at, &y, &h);
            pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, y + 0.75f, y + h - 0.75f, 2.775f, DX_RED);
        }
        more(p, &r);
        fx_part_end(p->c, &part);
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
}

/* ---- Helix's list ---- */

typedef struct Lane {
    float l, r;
    int on;
} Lane;

static Lane lane_at(const DxPage *p, int i)
{
    const UiDexPage *m = p->m;
    const float left = (float)m->in.safe_l, w = p->w - left - (float)m->in.safe_r;
    const float small = m->slide != 0 || m->cur < 0 ? w / (float)LANES : LANE_W * fminf(1.0f, w / 640.0f), wide = w - 38.25f - small * (float)(LANES - 1);
    const int open = m->slide == 0 ? m->cur : -1;
    Lane a;

    a.on = i == open;
    if (open < 0) {
        a.l = left + ((float)i - (float)m->slide / 256.0f) * small;
        a.r = a.l + small;
    } else {
        a.l = left + 19.125f + (float)i * small + (i > open ? wide - small : 0.0f);
        a.r = a.l + (a.on ? wide : small);
    }
    if (open >= 0 && i == 0) {
        a.l = -DX_FAR;
    }
    if (open >= 0 && i == LANES - 1) {
        a.r = p->w + DX_FAR;
    }
    return a;
}

static float lane_mid(const DxPage *p, const Lane *a, float y)
{
    const float off = pl_off(&p->line, y);

    return (fmaxf(a->l, (float)p->m->in.safe_l - off) + fminf(a->r, p->w - (float)p->m->in.safe_r - off)) / 2.0f;
}

static void lane_ground(const DxPage *p, const Lane *a, const UiDexRow *q, float low)
{
    const PlLine *l = &p->line;
    const float w = fminf(a->r, p->w) - fmaxf(a->l, 0.0f), z = low - 54.0f, from = a->l < 0.0f ? a->r - w : a->l;
    const UiPageMon mon = dx_mon(q->species, q->form, q->gender, 0, NULL);
    const PlType *const t = pl_mon_type(&mon);

    if (q->state == 0) {
        pl_band_row(p->c, p->s, l, a->l, a->r, PL_TOP, low, PL_NONE, 0);
        return;
    }
    pl_band(p->c, l, a->l, a->r, PL_TOP, low, t->field, 255);
    pl_band(p->c, l, from, from + w * (a->on ? 0.30f : 0.34f), PL_TOP, low, t->stripe, 255);
    if (a->on) {
        pl_band(p->c, l, from + w * 0.46f, from + w * 0.56f, PL_TOP, low, pl_mix(t->field, t->stripe, 0.5f), 255);
    }
    pl_band_dots(p->c, l, a->l, a->r, PL_TOP, low, t->foot, 61, 7.5f, 1.65f);
    pl_band(p->c, l, a->l, a->r, z, low, t->foot, 255);
    pl_band(p->c, l, a->l, a->r, z - 1.5f, z, t->stripe, 255);
}

static void lane_mon(const DxPage *p, const Lane *a, const UiDexRow *q, float low, int shadow)
{
    const UiPageMon mon = a->on ? dx_mon(q->species, p->m->shown.form, p->m->shown.gender, p->m->shown.shiny, NULL) : dx_mon(q->species, q->form, q->gender, 0, NULL);
    const float feet = low - FEET, room = feet - PL_TOP - 30.0f, wide = a->r - a->l - 6.0f;
    float h, w = pl_mon_width(p->c, &mon, room, &h);
    const float x = lane_mid(p, a, feet - h * 0.5f) + pl_off(&p->line, feet - h * 0.5f) + (w > wide ? pl_mon_shift(p->c, &mon, room, wide) : 0.0f);
    const float up = pl_off(&p->line, 0.0f);

    fx_clip_left(p->c, a->l + 1.95f + up, 0.0f, 0.30f, 0.0f);
    fx_clip_right(p->c, a->r - 1.95f + up, 0.0f, 0.30f, 0.0f);
    if (shadow) {
        pl_mon_shadow(p->c, &mon, x, feet, room);
    }
    if (!shadow || !a->on) {
        pl_mon(p->c, &mon, x, feet, room, a->on ? p->m->move : 0u);
    }
    fx_clip_open(p->c);
}

/* The chosen one's sign: number and name, what kind it is, its types. */
static void wide_sign(const DxPage *p, const Lane *a, const UiDexRow *q, float low)
{
    const UiDexMon *d = &p->m->shown;
    const s32 shadow = pl_row_shadow(p->s, 1);
    const float y1 = low + 18.0f, y2 = low + 40.5f, l = fmaxf(a->l, 6.0f + (float)p->m->in.safe_l - pl_off(&p->line, p->foot));
    const float r = fminf(a->r, p->w - (float)p->m->in.safe_r - pl_off(&p->line, low)), x1 = l + 12.0f + pl_off(&p->line, y1), x2 = l + 12.0f + pl_off(&p->line, y2);
    float right = r - 9.0f + pl_off(&p->line, y2);
    char t[16];

    snprintf(t, sizeof t, "%03d", q->number);
    pl_text(p->c, x1, y1, t, pl_mix(p->s->on_ink, 0x808890u, 0.5f), shadow, 4);
    pl_text(p->c, x1 + 33.0f, y1, q->name[0] != '\0' ? q->name : "-----", p->s->on_ink, shadow,
            pl_text_fit(p->c, q->name, r + pl_off(&p->line, y1) - x1 - 63.0f, 6));
    if (q->state == 2) {
        pl_ball(p->c, r - 18.0f + pl_off(&p->line, y1), y1, 3);
    }
    pl_text(p->c, x2, y2, d->kind, p->s->on_ink, shadow, 3);
    if (d->type2 != UI_NO_VALUE) {
        pl_type(p->c, right - 33.0f, y2 - 6.0f, d->type2);
        right -= 36.0f;
    }
    if (d->type1 != UI_NO_VALUE) {
        pl_type(p->c, right - 33.0f, y2 - 6.0f, d->type1);
    }
}

static void lane_sign(const DxPage *p, const Lane *a, const UiDexRow *q, float low)
{
    const u32 ink = q->state != 0 ? p->s->ink : p->s->dim;
    const s32 shadow = pl_row_shadow(p->s, 0);
    const float y1 = low + 18.0f, y2 = low + 38.25f;
    char t[16];

    if (a->on) {
        pl_band_row(p->c, p->s, &p->line, a->l, a->r, low, p->foot, PL_CHOSEN, DX_RED);
        wide_sign(p, a, q, low);
        return;
    }
    pl_band_row(p->c, p->s, &p->line, a->l, a->r, low, p->foot, q->state != 0 ? PL_REST : PL_NONE, 0);
    snprintf(t, sizeof t, "%03d", q->number);
    dx_centred(p, lane_mid(p, a, y1), y1, t, ink, shadow, 4);
    dx_centred(p, lane_mid(p, a, y2), y2, q->name[0] != '\0' ? q->name : "-----", ink, shadow, fx_text_w(p->c, q->name, UI_FONT_LARGE, 3) > a->r - a->l - 6.0f ? 2 : 3);
}

static void list_lanes(const DxPage *p)
{
    UiDexPage *m = p->m;
    const float low = p->foot - SIGN_H;
    const int n = m->n_row < LANES + (m->slide != 0) ? m->n_row : LANES + (m->slide != 0), open = m->slide == 0 ? m->cur : -1;
    FxPart part;
    int i;

    m->seen_rows = LANES;
    m->list.r = (EidosUiRect){ 0, (int)PL_TOP + 1, m->in.w, (int)(p->foot - PL_TOP) };
    if (pl_part(p->c, &part, "dex lanes", 1, fx_key(list_key(m), &m->shown.type1, 2 * sizeof m->shown.type1), 0.0f, PL_TOP, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, -DX_FAR, p->end, PL_TOP, low, PL_NONE, 0);
        pl_band_row(p->c, p->s, &p->line, -DX_FAR, p->end, low, p->foot, PL_NONE, 0);
        for (i = 0; i < n; i++) {
            const Lane a = lane_at(p, i);

            lane_ground(p, &a, &m->row[i], low);
            if (m->row[i].state != 0) {
                lane_mon(p, &a, &m->row[i], low, 1);
            }
        }
        for (i = 0; i < n; i++) {
            const Lane a = lane_at(p, i);

            lane_sign(p, &a, &m->row[i], low);
        }
        pl_band(p->c, &p->line, -DX_FAR, p->end, low - 1.05f, low + 1.05f, p->s->edge, 255);
        for (i = 0; i <= n && i < LANES + (open < 0); i++) {
            const Lane a = lane_at(p, i);

            if (i != open && i != open + 1 && (i > 0 || open < 0)) {
                pl_seam_here(p->c, p->s, &p->line, a.l, PL_TOP, p->foot, 0);
            }
        }
        for (i = open; i >= 0 && i <= open + 1 && i <= n; i++) {
            if (i > 0 && i < LANES) {
                const Lane a = lane_at(p, i);

                pl_seam_here(p->c, p->s, &p->line, a.l, PL_TOP, p->foot, 1);
            }
        }
        for (i = 0; i < n; i++) {
            const Lane a = lane_at(p, i);

            if (!a.on && m->row[i].state == 2) {
                const float y = PL_TOP + 21.0f;

                pl_ball(p->c, lane_mid(p, &a, y) + pl_off(&p->line, y), y, 3);
            }
        }
        fx_part_end(p->c, &part);
    }
    for (i = 0; i < n; i++) {
        const Lane a = lane_at(p, i);

        m->row[i].spot = pl_band_spot(&p->line, a.l, a.r, PL_TOP, p->foot);
        if (a.on && m->row[i].state != 0) {
            lane_mon(p, &a, &m->row[i], low, 0);
        }
    }
}

/* ---- the bar ---- */

/* "SEEN 34": returns where it begins. */
static float count(const DxPage *p, float right, const char *label, int n)
{
    char t[16];

    if (n == UI_NO_VALUE) {
        return right;
    }
    snprintf(t, sizeof t, "%d", n);
    pl_text_right(p->c, right, 11.625f, t, p->s->ink, pl_row_shadow(p->s, 0), 4);
    right -= fx_text_w(p->c, t, UI_FONT_LARGE, 4) + 4.5f;
    pl_text_right(p->c, right, 11.625f, label, p->s->dim, pl_row_shadow(p->s, 0), 3);
    return right - fx_text_w(p->c, label, UI_FONT_LARGE, 3) - 12.0f;
}

static void draw_bar(const DxPage *p)
{
    UiDexPage *m = p->m;
    const float right = p->w - (float)m->in.safe_r - 9.0f;
    const int entry = m->step >= UI_DEX_INFO && m->step <= UI_DEX_FORMS;
    const char *word[UI_DEX_TABS];
    UiSpot spot[UI_DEX_TABS];
    float head;
    int i;

    pl_top_bar(p->c, p->s, &m->in);
    head = pl_page_head(p->c, &m->in, UI_ENTRY_DEX, entry ? ui_tr("POK\xC3\x89" "DEX") : m->top.title);
    if (m->step == UI_DEX_LIST) {
        (void)count(p, count(p, right, m->owned_label, m->owned), m->seen_label, m->seen);
        pl_text(p->c, head + 12.0f, 11.625f, m->top.right, p->s->dim, pl_row_shadow(p->s, 0), 3);
    } else if (entry) {
        for (i = 0; i < UI_DEX_TABS; i++) {
            word[i] = m->tab[i].label;
        }
        pl_bar_words(p->c, p->s, p->line.leans, fmaxf(p->line.leans ? p->x + pl_off(&p->line, 12.75f) + 4.5f : (float)m->in.safe_l + 225.0f, head + 9.0f), right + 3.0f, word,
                     UI_DEX_TABS, m->cur_tab, pl_entry_rgb(UI_ENTRY_OPTIONS), spot);
        for (i = 0; i < UI_DEX_TABS; i++) {
            m->tab[i].spot = spot[i];
        }
    } else if (m->step != UI_DEX_OPENING && m->step != UI_DEX_NEW) {
        pl_text_right(p->c, right, 11.625f, m->top.right, p->s->dim, pl_row_shadow(p->s, 0), 3);
    }
}

/* ---- the page ---- */

static DxPage page_at(EidosUiCtx *c, int leans, UiDexPage *m)
{
    const int entry = (m->step >= UI_DEX_INFO && m->step <= UI_DEX_FORMS) || m->step == UI_DEX_NEW;
    const float narrow = fmaxf(0.0f, 640.0f - (float)m->in.w);
    float mid, y, h;
    DxPage p;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.w = (float)m->in.w;
    p.end = p.w + DX_FAR;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.x = LINE_X - narrow;
    p.xr = p.end;
    mid = leans ? p.foot / 2.0f : (PL_TOP + p.foot) / 2.0f;
    p.line = pl_line(leans, mid);
    if (leans) {
        p.x = (float)m->in.safe_l + (entry ? ENTRY_X : SEARCH_X) - narrow * 0.6f;
        p.xr = entry ? ENTRY_END + p.w - 640.0f - (float)m->in.safe_r : p.end;
    } else if (m->step == UI_DEX_LIST && m->cur >= 0 && m->slide == 0) {
        const Rows r = rows_of(&p);

        if (r.at >= 0) {
            row_at(&r, r.at, &y, &h);
            p.line = pl_line(0, y + h / 2.0f);
        }
    }
    return p;
}

static void clear_spots(UiDexPage *m)
{
    int i;

    for (i = 0; i < UI_DEX_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_DEX_TABS; i++) {
        m->tab[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_DEX_FORMS_N; i++) {
        m->form[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_DEX_FIELDS; i++) {
        m->field[i].spot = k_nowhere;
    }
    for (i = 0; i < UI_DEX_PICKS; i++) {
        m->pick[i].spot = k_nowhere;
    }
    m->list = m->map_spot = m->season_less = m->season_more = m->play.spot = m->stop.spot = k_nowhere;
    m->start.spot = m->reset.spot = m->done.spot = k_nowhere;
    memset(m->ask.spot, 0, sizeof m->ask.spot);
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
}

void pl_dex(EidosUiCtx *c, const PlTalkShape *shape, int leans, UiDexPage *m)
{
    const DxPage p = page_at(c, leans, m);

    clear_spots(m);
    switch (m->step) {
    case UI_DEX_LIST:
        if (leans) {
            list_lanes(&p);
        } else {
            list_rows(&p);
        }
        break;
    case UI_DEX_INFO: case UI_DEX_AREA: case UI_DEX_CRY: case UI_DEX_FORMS: case UI_DEX_NEW:
        dx_entry(&p);
        break;
    case UI_DEX_SEARCH: case UI_DEX_CHOICES: case UI_DEX_ANSWER:
        dx_search(&p);
        break;
    default: {
        const PlType t = pl_field_type(DX_NONE);

        pl_field(c, &m->in, &t, p.foot - UP, p.w);
        break;
    }
    }
    if (m->step == UI_DEX_NEW && (m->asks != NULL || m->ask.n > 0)) {
        static UiSay say;

        memset(&say.said, 0, sizeof say.said);
        say.said.text = m->asks;
        say.said.lines = 2;
        say.said.who_x = UI_NO_VALUE;
        say.words = "";
        say.ask = m->ask;
        pl_say_over(c, shape, &m->in, &say, 0.0f, DX_RED);
        m->ask = say.ask;
    }
    draw_bar(&p);
    pl_hints(c, &m->in, &m->hints, p.s->accent);
}
