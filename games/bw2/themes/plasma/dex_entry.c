/*
 * games/bw2/themes/plasma/dex_entry.c -- an entry of the Pokedex: INFO, AREA,
 * CRY and FORMS, and the new entry after a catch.  Horos reads what was
 * measured in rows, Helix gives every measure a lane that fills as high as
 * it is.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dex_parts.h"

#include "ui_lang.h"

#define UP 75.0f                /* the feet of the shown one, up from the page's foot */
#define TEXT_H 129.0f           /* Horos: the words' piece                 */
#define MEASURE_W 93.0f         /* Helix: a measure's lane                 */
#define SCALE_Y 90.0f           /* ... and where the full height is        */
#define SEA 0x1C4C94u
#define MARK 0xF03040u
#define SEASON_LEAST 30.0f
#define LINE_MOVES 48.0f        /* Horos: how far the line gives way to a map that is a little too wide */
#define CRY_H 48.0f
#define BARS 60
#define WAVE 55.0f              /* the most a column of the cry reaches    */
#define OPEN_H 111.0f           /* Horos: the chosen form                  */
#define ROWS 6
#define LANES 4
#define NAME_H 46.5f
#define FEET 25.5f

static const char *const k_way[3] = { " in grass or caves", " on water", " by fishing" };
static const u32 k_way_rgb[3] = { 0x40B050u, 0x3088F0u, 0x9860D0u };

/* What the page's things are drawn in: the Pokemon's own colour, paler. */
static u32 own_rgb(const UiDexPage *m)
{
    const UiPageMon mon = dx_mon(m->shown.species, m->shown.form, m->shown.gender, 0, NULL);

    return pl_mix(pl_mon_type(&mon)->field, 0xFFFFFFu, 0.28f);
}

/* ---- INFO ---- */

typedef struct Measure {
    char value[24], unit[12];
    float part;                 /* of a scale's length                     */
} Measure;

/* "22.3 lbs.": the unit stands smaller beside the number. */
static void split(const char *s, Measure *q)
{
    const char *const cut = strrchr(s, ' ');

    snprintf(q->value, sizeof q->value, "%s", s[0] != '\0' ? s : "?");
    q->unit[0] = '\0';
    if (cut != NULL && cut > s && (cut[1] < '0' || cut[1] > '9')) {
        snprintf(q->unit, sizeof q->unit, "%s", cut + 1);
        q->value[cut - s < (int)sizeof q->value ? cut - s : (int)sizeof q->value - 1] = '\0';
    }
}

static float number(const char **s)
{
    float v = 0.0f, place = 0.0f;

    while (**s != '\0' && (**s < '0' || **s > '9')) {
        (*s)++;
    }
    for (; (**s >= '0' && **s <= '9') || **s == '.' || **s == ','; (*s)++) {
        if (**s == '.' || **s == ',') {
            place = 1.0f;
        } else {
            v = v * 10.0f + (float)(**s - '0');
            place *= 10.0f;
        }
    }
    return place > 0.0f ? v / place : v;
}

static float feet_of(const char *s)
{
    const char *at = s;
    float v = number(&at);

    if (strchr(s, '\'') == NULL && strstr(s, "\xE2\x80\x99") == NULL) {
        return v * 3.281f;
    }
    return v + number(&at) / 12.0f;
}

static float pounds_of(const char *s)
{
    const char *at = s;
    const float v = number(&at);

    return strstr(s, "lb") != NULL ? v : v * 2.2046f;
}

static void measures(const DxPage *p, Measure q[2])
{
    const UiDexMon *d = &p->m->shown;
    const float feet = feet_of(d->height), pounds = pounds_of(d->weight);

    split(d->height, &q[0]);
    split(d->weight, &q[1]);
    q[0].part = fminf(feet / (p->line.leans ? 6.6f : 10.0f), 1.0f);
    q[1].part = fminf(log10f(fmaxf(pounds, 1.0f)) / 3.0f, 1.0f);
}

/* The entry's words: its lines are made for the DS. */
static void draw_words(const DxPage *p, float x, float right, float edge, float y, float room)
{
    char t[512];
    char *at;
    int thirds = 4;
    float step = 21.75f;

    snprintf(t, sizeof t, "%s", p->m->shown.text[0] != '\0' ? p->m->shown.text : "?");
    for (at = strchr(t, '\n'); at != NULL; at = strchr(at, '\n')) {
        if (at > t && at[-1] == '-') {
            memmove(at, at + 1, strlen(at));
        } else {
            *at = ' ';
        }
    }
    if (pl_para(p->c, &p->line, t, x, right, edge, y, step, thirds, PL_MEASURE, -1) > y + room) {
        thirds = 3;
        step = 17.25f;
    }
    pl_para(p->c, &p->line, t, x, right, edge, y, step, thirds, p->m->shown.text[0] != '\0' ? p->s->ink : p->s->dim, pl_row_shadow(p->s, 0));
}

static void info_rows(const DxPage *p)
{
    static const char *const name[2] = { "HT", "WT" };
    const PlSet *s = p->s;
    const float low = p->foot - TEXT_H, h = (low - PL_TOP) / 2.0f, right = p->w - (float)p->m->in.safe_r - 13.5f;
    const s32 shadow = pl_row_shadow(s, 0);
    const u32 rgb = own_rgb(p->m);
    Measure q[2];
    int i;

    measures(p, q);
    for (i = 0; i < 2; i++) {
        const float y = PL_TOP + (float)i * h, mid = y + h * 0.42f, m2 = y + h * 0.76f, x = p->x + 18.0f, w = right - 1.5f - x - pl_off(&p->line, m2);
        const float unit = q[i].unit[0] != '\0' ? fx_text_w(p->c, q[i].unit, UI_FONT_LARGE, 4) + 6.0f : 0.0f;

        dx_ground(p, p->x, p->end, y, y + h);
        if (i > 0) {
            pl_rule(p->c, s, &p->line, p->x, p->end, y);
        }
        pl_text(p->c, x + pl_off(&p->line, mid), mid, ui_tr(name[i]), s->dim, shadow, 4);
        pl_text_right(p->c, right - unit, mid, q[i].value, s->ink, shadow, 8);
        pl_text_right(p->c, right, mid + 3.75f, q[i].unit, s->dim, shadow, 4);
        pl_band(p->c, &p->line, x - 0.975f, x + w + 0.975f, m2 - 0.975f, m2 + 6.975f, PL_INK, 255);
        pl_band(p->c, &p->line, x, x + w, m2, m2 + 6.0f, 0x4A505Cu, 255);
        pl_band(p->c, &p->line, x, x + w * q[i].part, m2, m2 + 6.0f, rgb, 255);
    }
    dx_ground(p, p->x, p->end, low, p->foot);
    pl_band(p->c, &p->line, p->x, p->end, low - 1.05f, low + 1.05f, s->edge, 255);
    draw_words(p, p->x + 25.5f, p->end, right + 6.0f, low + 27.0f, TEXT_H - 24.0f);
}

/* A measure's lane is filled as high as it is. */
static void measure_lane(const DxPage *p, const Measure *q, const char *name, float l, float r)
{
    const PlSet *s = p->s;
    const PlLine *line = &p->line;
    const u32 rgb = own_rgb(p->m);
    const s32 shadow = pl_row_shadow(s, 0);
    const float full = p->foot - PL_TOP - SCALE_Y, y = p->foot - full * (0.12f + 0.8f * q->part), mid = (l + r) / 2.0f;
    int k;

    dx_ground(p, l, r, PL_TOP, p->foot);
    if (q->part > 0.0f) {
        pl_band_shade(p->c, line, l, r, y, p->foot, rgb, pl_mix(rgb, 0u, 0.25f));
        pl_band_dots(p->c, line, l, r, y, p->foot, pl_mix(rgb, 0u, 0.3f), 77, 6.0f, 1.2f);
        pl_band(p->c, line, l, r, y, y + 2.25f, pl_mix(rgb, 0xFFFFFFu, 0.5f), 255);
    }
    for (k = 1; k < 10; k++) {
        const float at = p->foot - full * (float)k / 10.0f;

        pl_band(p->c, line, r - (k == 5 ? 22.5f : 12.0f), r, at - 0.525f, at + 0.525f, s->dim, 204);
    }
    dx_centred(p, mid, PL_TOP + 16.5f, name, s->dim, shadow, 4);
    dx_centred(p, mid, PL_TOP + 40.5f, q->value, s->ink, shadow, pl_text_fit(p->c, q->value, r - l - 12.0f, 6));
    dx_centred(p, mid, PL_TOP + 58.5f, q->unit, s->dim, shadow, 3);
    pl_band(p->c, line, r - 0.675f, r + 0.675f, PL_TOP, p->foot, s->dim, 255);
}

static void info_lanes(const DxPage *p)
{
    Measure q[2];
    const float x = p->x + 2.0f * MEASURE_W;

    measures(p, q);
    measure_lane(p, &q[0], ui_tr("HT"), p->x, p->x + MEASURE_W);
    measure_lane(p, &q[1], ui_tr("WT"), p->x + MEASURE_W, x);
    dx_ground(p, x, p->xr, PL_TOP, p->foot);
    draw_words(p, x + 18.0f, p->xr - 13.5f, p->end, PL_TOP + 37.5f, p->foot - PL_TOP - 45.0f);
}

/* ---- AREA ---- */

typedef struct Area {
    float x, y1, y2;            /* the map's left side, its foot; the season's row */
    int thirds;
} Area;

static Area area_at(const DxPage *p)
{
    const float foot = p->foot - (p->line.leans ? SEASON_LEAST : 2.0f * SEASON_LEAST), r = p->line.leans ? p->xr : p->w;
    Area a;
    float w;

    a.thirds = 6;
    while (a.thirds > 2 && (168.0f * fx_dot(p->c, a.thirds) > foot - PL_TOP || (!p->line.leans && 256.0f * fx_dot(p->c, a.thirds) > r - p->x + LINE_MOVES))) {
        a.thirds--;
    }
    w = 256.0f * fx_dot(p->c, a.thirds);
    a.y1 = PL_TOP + 168.0f * fx_dot(p->c, a.thirds);
    a.y2 = p->line.leans ? a.y1 : p->m->season[0] == '\0' ? p->foot : a.y1 + (p->foot - a.y1) * 0.52f;
    a.x = p->line.leans ? (p->x + r) / 2.0f + pl_off(&p->line, (PL_TOP + a.y1) / 2.0f) - w / 2.0f : r - p->x > w + 24.0f ? (p->x + r - w) / 2.0f + 12.0f : r - w;
    a.x = floorf(a.x * (float)fx_sub(p->c)) / (float)fx_sub(p->c);
    return a;
}

static void draw_mark(const DxPage *p, float x, float y)
{
    static const float r[3] = { 5.4f, 4.35f, 3.0f };
    static const u32 rgb[3] = { PL_INK, PL_PAPER, MARK };
    int i;

    for (i = 0; i < 3; i++) {
        pl_fill(p->c, (const FxPoint[4]){ { x, y - r[i] }, { x + r[i], y }, { x, y + r[i] }, { x - r[i], y } }, 4, rgb[i], 255);
    }
}

static void draw_cursor(const DxPage *p, float x, float y)
{
    const float r = 9.0f;
    int i, k;

    for (k = 0; k < 2; k++) {
        const float e = k == 0 ? 1.05f : 0.0f;
        const u32 rgb = k == 0 ? PL_INK : PL_PAPER;

        for (i = 0; i < 4; i++) {
            const float a = x + ((i & 1) != 0 ? r - 6.0f : -r), b = y + ((i & 2) != 0 ? r - 6.0f : -r);
            const float u = (i & 2) != 0 ? y + r - 2.1f : y - r, v = (i & 1) != 0 ? x + r - 2.1f : x - r;

            pl_box(p->c, a - e, u - e, a + 6.0f + e, u + 2.1f + e, rgb, 255);
            pl_box(p->c, v - e, b - e, v + 2.1f + e, b + 6.0f + e, rgb, 255);
        }
    }
}

static void draw_map(const DxPage *p, const Area *a)
{
    const UiDexPage *m = p->m;
    const float up = pl_off(&p->line, 0.0f), k = fx_dot(p->c, a->thirds);
    EidosUiRect saved;
    int i;

    pl_band(p->c, &p->line, p->x, p->xr, PL_TOP, a->y1, SEA, 255);
    ui_push(p->c, 0, 0, &saved);
    ui_clip(p->c, 0, (int)floorf(PL_TOP), (int)p->w, (int)ceilf(a->y1) - (int)floorf(PL_TOP));
    if (p->line.leans) {
        fx_clip_left(p->c, p->x + up, 0.0f, 0.30f, 0.0f);
        fx_clip_right(p->c, p->xr + up, 0.0f, 0.30f, 0.0f);
    } else {
        fx_clip_left(p->c, p->x + up, 0.0f, 0.36f, p->line.mid);
    }
    if (m->map != NULL) {
        const UiImage *const wide = pl_wide_map(m->map, 1);

        fx_image(p->c, a->x - (wide != m->map ? (float)PL_MAP_WEST * k : 0.0f), PL_TOP, wide, a->thirds, 255, 0, 0);
    }
    for (i = 0; i < m->n_place; i++) {
        draw_mark(p, a->x + ((float)m->place[i].x + 0.5f) * k, PL_TOP + ((float)m->place[i].y + 0.5f) * k);
    }
    if (m->looking && m->look_x != UI_NO_VALUE) {
        draw_cursor(p, a->x + ((float)m->look_x + 0.5f) * k, PL_TOP + ((float)m->look_y + 0.5f) * k);
    }
    fx_clip_open(p->c);
    ui_pop(p->c, 0, 0, &saved);
}

static void draw_season(const DxPage *p, const Area *a)
{
    UiDexPage *m = p->m;
    const float mid = (a->y2 + p->foot) / 2.0f, r = p->line.leans ? p->xr : p->w - pl_off(&p->line, mid), at = (p->x + r) / 2.0f + pl_off(&p->line, mid);
    const float w = fmaxf(fx_text_w(p->c, m->season, UI_FONT_LARGE, 4) / 2.0f, 37.5f) + 15.0f;
    int i;

    if (a->y2 < p->foot) {
        dx_ground(p, p->x, p->xr, a->y2, p->foot);
    }
    if (m->season[0] == '\0') {
        return;
    }
    pl_text(p->c, at - fx_text_w(p->c, m->season, UI_FONT_LARGE, 4) / 2.0f, mid, m->season, p->s->ink, pl_row_shadow(p->s, 0), 4);
    for (i = -1; i <= 1; i += 2) {
        const float x = at + (float)i * w, d = (float)i;

        pl_fill(p->c, d > 0.0f ? (const FxPoint[3]){ { x + 3.75f, mid }, { x - 2.25f, mid + 4.5f }, { x - 2.25f, mid - 4.5f } }
                               : (const FxPoint[3]){ { x - 3.75f, mid }, { x + 2.25f, mid - 4.5f }, { x + 2.25f, mid + 4.5f } }, 3, p->s->accent, 255);
    }
}

/* The place under the cursor and how the Pokemon is met there, under its feet. */
static void draw_looked(const DxPage *p)
{
    const UiDexPage *m = p->m;
    const float x = (float)m->in.safe_l + 15.0f;
    float y = p->foot - 57.0f;
    int i;

    pl_text(p->c, x, y, m->look_name, PL_PAPER, (s32)PL_SHADOW, pl_text_fit(p->c, m->look_name, p->x + pl_off(&p->line, y) - x - 9.0f, 4));
    for (i = 0; i < 3; i++) {
        if ((m->look_kinds & (1 << i)) != 0) {
            const char *t = ui_tr(k_way[i]);

            t += *t == ' ';
            y += 15.0f;
            pl_box(p->c, x, y - 4.2f, x + 8.4f, y + 4.2f, PL_INK, 255);
            pl_box(p->c, x + 1.05f, y - 3.15f, x + 7.35f, y + 3.15f, k_way_rgb[i], 255);
            pl_text(p->c, x + 13.5f, y, t, PL_PAPER, (s32)PL_SHADOW, 3);
        }
    }
}

static void draw_found(const DxPage *p, const Area *a)
{
    const UiDexPage *m = p->m;
    const int none = m->unknown[0] != '\0', leans = p->line.leans;
    const float y = leans ? p->foot - 21.0f : (a->y1 + a->y2) / 2.0f, x = leans ? (float)m->in.safe_l + 15.0f : p->x + 18.0f + pl_off(&p->line, y);
    const u32 ink = leans ? PL_PAPER : none ? p->s->dim : p->s->ink;
    const s32 shadow = leans ? (s32)PL_SHADOW : pl_row_shadow(p->s, 0);

    if (none) {
        pl_text(p->c, x, y, m->unknown, ink, shadow, 4);
    } else if (m->n_place > 0) {
        draw_mark(p, x + 6.0f, y);
        pl_text(p->c, x + 16.5f, y, ui_tr("Found here"), ink, shadow, 4);
    }
}

static u32 area_key(const UiDexPage *m)
{
    const int v[8] = { m->n_place, m->looking, m->look_x, m->look_y, m->look_kinds, m->in.w, m->in.h, m->in.safe_r };
    u32 key = fx_key(fx_key(0, v, sizeof v), &m->map, sizeof m->map);
    int i;

    for (i = 0; i < m->n_place; i++) {
        key = fx_key(key, &m->place[i].x, 2 * sizeof m->place[i].x);
    }
    if (m->map != NULL && m->map->rgba != NULL) {       /* the player moves on it */
        key = fx_key(key, m->map->rgba, (size_t)m->map->w * (size_t)m->map->h * 4u);
    }
    return fx_key_text(fx_key_text(fx_key_text(key, m->season), m->unknown), m->look_name);
}

static void draw_area(const DxPage *p)
{
    const Area a = area_at(p);

    draw_map(p, &a);
    if (!p->line.leans) {
        dx_ground(p, p->x, p->xr, a.y1, a.y2);
        draw_found(p, &a);
    }
    draw_season(p, &a);
    if (!p->line.leans) {
        pl_rule(p->c, p->s, &p->line, p->x, p->xr, a.y2);
    }
    pl_band(p->c, &p->line, p->x, p->xr, a.y1 - 1.05f, a.y1 + 1.05f, p->s->edge, 255);
}

static void area_spots(const DxPage *p)
{
    UiDexPage *m = p->m;
    const Area a = area_at(p);
    const float k = fx_dot(p->c, a.thirds), mid = p->x + ((p->line.leans ? p->xr : p->w - pl_off(&p->line, (a.y2 + p->foot) / 2.0f)) - p->x) / 2.0f;

    m->map_spot.r = (EidosUiRect){ (int)floorf(a.x + 0.5f), (int)PL_TOP, (int)(256.0f * k), (int)(168.0f * k) };
    if (m->season[0] != '\0') {
        m->season_less = pl_band_spot(&p->line, p->x, mid, a.y2, p->foot);
        m->season_more = dx_spot(p, mid, p->line.leans ? p->xr : p->w, a.y2, p->foot);
        m->season_more.r.x = m->season_less.r.x + m->season_less.r.w;
    }
}

/* ---- CRY ---- */

/* Five bars of the wave, those before `lit` played already. */
static void draw_bars(const DxPage *p, int five, float w, float mid, float most, int lit)
{
    const UiDexPage *m = p->m;
    const u32 rgb = own_rgb(m), bright = pl_mix(rgb, p->s->accent, 0.75f);
    int i, k;

    for (i = five * 5; i < five * 5 + 5; i++) {
        const float l = p->x + (float)i * w;
        int lo = 0, hi = 0;

        for (k = i * m->n_wave / BARS; m->n_wave > 0 && k <= (i + 1) * m->n_wave / BARS && k < m->n_wave; k++) {
            lo = m->wave_lo[k] < lo ? m->wave_lo[k] : lo;
            hi = m->wave_hi[k] > hi ? m->wave_hi[k] : hi;
        }
        pl_band(p->c, &p->line, l + w * 0.2f, l + w * 0.8f, mid - fmaxf(1.2f, (float)hi * most / WAVE), mid + fmaxf(1.2f, (float)-lo * most / WAVE), i < lit ? bright : rgb, 255);
    }
}

/* Kept five by five: while the cry is heard only the bars it has come to are drawn again. */
static void draw_wave(const DxPage *p, float y1)
{
    const UiDexPage *m = p->m;
    const float mid = (PL_TOP + y1) / 2.0f, right = p->line.leans ? p->xr : p->w - (float)m->in.safe_r - 6.0f, w = (right - p->x) / (float)BARS;
    const float most = (y1 - PL_TOP) / 2.0f - 9.0f;
    const int played = m->cry_on && m->cry_ms > 0 ? (int)((float)BARS * fminf(1.0f, (float)m->cry_at / (float)m->cry_ms)) : 0;
    const float at[4] = { p->x, w, p->line.mid, y1 };
    const u32 rgb = own_rgb(m), key = fx_key(fx_key(fx_key(fx_key(0, m->wave_lo, (size_t)m->n_wave), m->wave_hi, (size_t)m->n_wave), at, sizeof at), &rgb, sizeof rgb);
    float least, most_off;
    FxPart part;
    int i;

    pl_off_ends(&p->line, PL_TOP, y1, &least, &most_off);
    if (pl_part(p->c, &part, "dex wave", p->line.leans, fx_key(0, at, sizeof at), p->x + least, PL_TOP, p->w, y1)) {
        pl_band_row(p->c, p->s, &p->line, p->x, p->xr, PL_TOP, y1, PL_NONE, 0);
        fx_part_end(p->c, &part);
    }
    for (i = 0; i < BARS / 5; i++) {
        const int lit = played <= i * 5 ? 0 : played >= i * 5 + 5 ? 5 : played - i * 5;
        const float l = p->x + (float)(i * 5) * w;

        if (pl_part(p->c, &part, "dex bars", i, fx_key(key, &lit, sizeof lit), l + least, PL_TOP, l + 5.0f * w + most_off, y1)) {
            draw_bars(p, i, w, mid, most, i * 5 + lit);
            fx_part_end(p->c, &part);
        }
    }
}

static void draw_cry(const DxPage *p)
{
    UiDexPage *m = p->m;
    UiPageButton *const b[2] = { &m->play, &m->stop };
    const float y1 = p->foot - CRY_H, y = p->foot - CRY_H / 2.0f, x = p->x + 18.0f + pl_off(&p->line, y);
    const char *const name = ui_tr("LENGTH");
    const int v[7] = { m->play.lit, m->play.off, m->play.shown, m->stop.lit, m->stop.off, m->stop.shown, m->cry_ms };
    const float at[4] = { p->x, p->xr, p->line.mid, y1 };
    const u32 key = fx_key_text(fx_key_text(fx_key(fx_key(0, v, sizeof v), at, sizeof at), m->play.label), m->stop.label);
    float end = p->line.leans ? p->xr : p->w - pl_off(&p->line, y), least, most, wide[2];
    char t[24];
    FxPart part;
    int i;

    for (i = 0; i < 2; i++) {
        wide[i] = b[i]->shown ? fmaxf(fx_text_w(p->c, b[i]->label, UI_FONT_LARGE, 4) + 30.0f, 66.0f) : 0.0f;
    }
    draw_wave(p, y1);
    pl_off_ends(&p->line, y1, p->foot, &least, &most);
    if (pl_part(p->c, &part, "dex cry", p->line.leans, key, p->x + least, y1 - 2.0f, p->w, p->foot)) {
        dx_ground(p, p->x, p->xr, y1, p->foot);
        pl_text(p->c, x, y, name, p->s->dim, pl_row_shadow(p->s, 0), 4);
        if (m->cry_ms > 0) {
            snprintf(t, sizeof t, "%d.%02d s", m->cry_ms / 1000, m->cry_ms % 1000 / 10);
            pl_text(p->c, x + 12.0f + fx_text_w(p->c, name, UI_FONT_LARGE, 4), y, t, p->s->ink, pl_row_shadow(p->s, 0), 4);
        }
        for (i = 0; i < 2; i++) {
            const int on = b[i]->lit && !b[i]->off;
            const float r = i == 0 ? end - wide[1] : end, l = r - wide[i];

            if (b[i]->shown) {
                pl_band_row(p->c, p->s, &p->line, l, i == 1 && !p->line.leans ? p->end : r, y1, p->foot, on ? PL_CHOSEN : PL_REST, DX_RED);
                pl_band(p->c, &p->line, l - 0.675f, l + 0.675f, y1, p->foot, p->s->dim, 255);
                dx_centred(p, (l + r) / 2.0f, y, b[i]->label, b[i]->off ? p->s->dim : pl_row_ink(p->s, on), pl_row_shadow(p->s, on), 4);
            }
        }
        pl_band(p->c, &p->line, p->x, p->xr, y1 - 1.05f, y1 + 1.05f, p->s->edge, 255);
        fx_part_end(p->c, &part);
    }
    for (i = 1; i >= 0; i--) {
        if (b[i]->shown) {
            b[i]->spot = dx_spot(p, end - wide[i], i == 1 && !p->line.leans ? p->w : end, y1, p->foot);
            end -= wide[i];
        }
    }
}

/* ---- FORMS ---- */

typedef struct Forms {
    int first, n, held;         /* the first one in view, how many places; the one it is held against, or -1 */
    float open, rest;
} Forms;

static Forms forms_at(const DxPage *p)
{
    const UiDexPage *m = p->m;
    const int few = p->line.leans || m->n_form <= LANES, places = few ? LANES : ROWS, at = m->other_form >= 0 ? m->other_form : m->cur_form;
    Forms f;

    f.n = places;
    f.first = m->n_form <= places ? 0 : at - places / 2;
    f.first = f.first > m->n_form - places ? m->n_form - places : f.first;
    f.first = f.first < 0 ? 0 : f.first;
    if (m->other_form >= 0 && m->cur_form < f.first) {      /* both of them, when they stand near enough */
        f.first = at - m->cur_form < places ? m->cur_form : f.first;
    } else if (m->other_form >= 0 && m->cur_form >= f.first + places) {
        f.first = m->cur_form - at < places ? m->cur_form - places + 1 : f.first;
    }
    f.held = m->other_form;
    f.open = OPEN_H;
    f.rest = (p->foot - PL_TOP - OPEN_H) / (float)(places - 1);
    if (m->cur_form < f.first || m->cur_form >= f.first + places) {
        f.open = f.rest = (p->foot - PL_TOP) / (float)places;
    }
    return f;
}

static float form_row(const DxPage *p, const Forms *f, int i, float *h)
{
    const int at = p->m->cur_form - f->first;

    *h = i == at ? f->open : f->rest;
    return PL_TOP + (float)i * f->rest + (at >= 0 && i > at ? f->open - f->rest : 0.0f);
}

/* Which sex and whether it shines: the right end of a form's piece. */
static void form_signs(const DxPage *p, int i, float right, float y, int large)
{
    const UiDexPage *m = p->m;
    const int thirds = large ? 5 : 4;

    if (m->form[i].gender == 0 || m->form[i].gender == 1) {
        right -= 8.0f * fx_dot(p->c, thirds);
        pl_sex(p->c, right, y, m->form[i].gender, thirds);
        right -= 9.0f;
    }
    if (m->form[i].shiny) {
        pl_star(p->c, right - 4.5f, y, large ? 8.1f : 6.6f, PL_INK);
        pl_star(p->c, right - 4.5f, y, large ? 6.3f : 5.1f, 0xF0C030u);
    }
}

static void more_forms(const DxPage *p, const Forms *f)
{
    const float x = p->w - 7.5f;

    if (f->first > 0) {
        pl_arrow(p->c, x, PL_TOP + 10.5f, -1.0f, 3.75f, p->s->accent);
    }
    if (f->first + f->n < p->m->n_form) {
        pl_arrow(p->c, x, p->foot - 10.5f, 1.0f, 3.75f, p->s->accent);
    }
}

/* One size for all names at rest. */
static int names_fit(const DxPage *p, float room)
{
    int i, thirds = 4;

    for (i = 0; i < p->m->n_form; i++) {
        thirds = pl_text_fit(p->c, p->m->form[i].name, room, thirds);
    }
    return thirds;
}

static void form_rows(const DxPage *p, const Forms *f)
{
    const UiDexPage *m = p->m;
    float least, most, h, y;
    int i, rest;

    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    rest = names_fit(p, p->w - (float)m->in.safe_r - p->x - most - 144.0f);
    for (i = 0; i < f->n; i++) {
        const int k = f->first + i, there = k < m->n_form, on = k == m->cur_form, thirds = on ? 6 : f->rest >= 48.0f ? 4 : 3;
        const float dot = fx_dot(p->c, thirds);
        float mid, x, right = p->w - (float)m->in.safe_r - 18.0f;

        y = form_row(p, f, i, &h);
        h = i + 1 == f->n ? p->foot - y : h;
        mid = y + h / 2.0f;
        x = p->x + 21.0f + pl_off(&p->line, mid);
        pl_band_row(p->c, p->s, &p->line, p->x, p->end, y, y + h, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST, DX_RED);
        if (i > 0 && !on && k - 1 != m->cur_form) {
            pl_rule(p->c, p->s, &p->line, p->x, p->end, y);
        }
        if (there) {
            const UiImage *const icon = ui_mon_icon((u16)m->shown.species, (u8)m->form[k].form, m->form[k].gender, 0);

            if (icon != NULL) {
                fx_image(p->c, x + 25.5f - 16.0f * dot, mid - 18.5f * dot - 1.5f, icon, thirds, 255, 0, 0);
            }
            form_signs(p, k, right, mid, on);
            pl_text(p->c, x + 72.0f, mid, m->form[k].name, pl_row_ink(p->s, on), pl_row_shadow(p->s, on),
                    on ? pl_text_fit(p->c, m->form[k].name, right - 42.0f - x - 72.0f, 6) : rest);
        }
    }
    for (i = 0; i < f->n && f->first + i < m->n_form; i++) {
        const int k = f->first + i;

        if (k == m->cur_form || k == f->held) {
            y = form_row(p, f, i, &h);
            pl_band_frame(p->c, &p->line, p->x + 3.75f, p->end, y + 0.75f, y + h - 0.75f, 2.775f, k == m->cur_form ? DX_RED : p->s->accent);
        }
    }
    more_forms(p, f);
}

static void form_lanes(const DxPage *p, const Forms *f)
{
    const UiDexPage *m = p->m;
    const float w = (p->xr - p->x) / (float)f->n, low = p->foot - NAME_H, z = low - 72.0f, feet = low - FEET, up = pl_off(&p->line, 0.0f);
    int i;

    for (i = 0; i < f->n; i++) {
        const int k = f->first + i, there = k < m->n_form, on = k == m->cur_form;
        const float l = p->x + (float)i * w, r = l + w, y = p->foot - NAME_H / 2.0f;

        if (there) {
            const UiPageMon mon = dx_mon(m->shown.species, m->form[k].form, m->form[k].gender | (m->back ? UI_MON_BACK : 0), m->form[k].shiny, NULL);
            const PlType *const t = pl_mon_type(&mon);
            const float room = feet - PL_TOP - 30.0f;
            float h, wide = pl_mon_width(p->c, &mon, room, &h);
            const float x = (l + r) / 2.0f + pl_off(&p->line, feet - 30.0f) + (wide > w - 6.0f ? pl_mon_shift(p->c, &mon, room, w - 6.0f) : 0.0f);

            pl_band(p->c, &p->line, l, r, PL_TOP, low, t->field, 255);
            pl_band(p->c, &p->line, l, l + w * 0.34f, PL_TOP, low, t->stripe, 255);
            pl_band_dots(p->c, &p->line, l, r, PL_TOP, z, t->foot, 61, 7.5f, 1.65f);
            pl_band(p->c, &p->line, l, r, z, low, t->foot, 255);
            fx_clip_left(p->c, l + up, 0.0f, 0.30f, 0.0f);
            fx_clip_right(p->c, r + up, 0.0f, 0.30f, 0.0f);
            pl_mon_shadow(p->c, &mon, x, feet, room);
            pl_mon(p->c, &mon, x, feet, room, 0);
            fx_clip_open(p->c);
        } else {
            pl_band_row(p->c, p->s, &p->line, l, r, PL_TOP, low, PL_NONE, 0);
        }
        pl_band_row(p->c, p->s, &p->line, l, r, low, p->foot, !there ? PL_NONE : on ? PL_CHOSEN : PL_REST, DX_RED);
        if (there) {
            const float top = PL_TOP + 18.0f;

            form_signs(p, k, r - 12.0f + pl_off(&p->line, top), top, 0);
            dx_centred(p, (l + r) / 2.0f, y, m->form[k].name, pl_row_ink(p->s, on), pl_row_shadow(p->s, on), names_fit(p, w - 12.0f));
        }
    }
    pl_band(p->c, &p->line, p->x, p->xr, low - 1.05f, low + 1.05f, p->s->edge, 255);
    for (i = 1; i < f->n; i++) {
        const float x = p->x + (float)i * w;

        pl_band(p->c, &p->line, x - 0.9f, x + 0.9f, PL_TOP, p->foot, p->s->edge, 255);
    }
    for (i = 0; i < f->n && f->first + i < m->n_form; i++) {
        const int k = f->first + i;
        const float l = p->x + (float)i * w;

        if (k == m->cur_form || k == f->held) {
            pl_band_frame(p->c, &p->line, l + (i > 0 ? 1.5f : 3.75f), l + w - 1.5f, PL_TOP + 0.75f, p->foot - 0.75f, 3.0f, k == m->cur_form ? DX_RED : p->s->accent);
        }
    }
    if (m->n_form > f->n) {
        char t[24];

        snprintf(t, sizeof t, "%d/%d", (f->held >= 0 ? f->held : m->cur_form) + 1, m->n_form);
        pl_text_right(p->c, p->w - (float)m->in.safe_r - 9.0f, p->foot - 15.0f, t, p->s->dim, pl_row_shadow(p->s, 0), 4);
    }
}

static void form_spots(const DxPage *p, const Forms *f)
{
    UiDexPage *m = p->m;
    const float w = (p->xr - p->x) / (float)f->n;
    float h, y;
    int i;

    m->form_first = f->first;
    m->form_cols = p->line.leans ? f->n : 1;
    for (i = 0; i < f->n && f->first + i < m->n_form; i++) {
        y = form_row(p, f, i, &h);
        m->form[f->first + i].spot = p->line.leans ? pl_band_spot(&p->line, p->x + (float)i * w, p->x + (float)(i + 1) * w, PL_TOP, p->foot)
                                                   : dx_spot(p, p->x, p->w, y, y + h);
    }
}

/* ---- the page ---- */

static u32 entry_key(const DxPage *p)
{
    const UiDexPage *m = p->m;
    const int v[6] = { m->step, m->cur_form, m->other_form, m->n_form, m->back, m->in.safe_r };
    const float at[3] = { p->x, p->xr, p->line.mid };
    u32 key = fx_key(fx_key(dx_shown_key(m), v, sizeof v), at, sizeof at);
    int i;

    if (m->step == UI_DEX_AREA) {
        const u32 area = area_key(m);

        return fx_key(key, &area, sizeof area);
    }
    if (m->step == UI_DEX_FORMS) {
        for (i = 0; i < m->n_form; i++) {
            key = fx_key_text(fx_key(key, &m->form[i].form, 3 * sizeof m->form[i].form), m->form[i].name);
        }
        return key;
    }
    return fx_key_text(fx_key_text(fx_key_text(key, m->shown.height), m->shown.weight), m->shown.text);
}

void dx_entry(const DxPage *page)
{
    DxPage own = *page;
    const DxPage *const p = &own;
    UiDexPage *m = own.m;
    const int leans = own.line.leans, info = m->step == UI_DEX_INFO || m->step == UI_DEX_NEW;
    float least, most;
    Forms f = { 0, 0, -1, 0.0f, 0.0f };
    FxPart part;

    if (m->step == UI_DEX_FORMS && m->n_form > 0) {
        f = forms_at(p);
        if (!leans && m->cur_form >= f.first && m->cur_form < f.first + f.n) {
            float h, y = form_row(p, &f, m->cur_form - f.first, &h);

            own.line = pl_line(0, y + h / 2.0f);
        }
        form_spots(p, &f);
    } else if (info && !leans) {
        own.line = pl_line(0, p->foot - 64.5f);
    } else if (m->step == UI_DEX_AREA && !leans) {
        own.x = fminf(own.x, own.w - 256.0f * fx_dot(own.c, area_at(p).thirds));
    }
    dx_field(p, UP, 0);
    dx_name(p, 1);
    if (m->step == UI_DEX_AREA) {
        if (m->looking) {
            draw_looked(p);
        } else if (leans) {
            const Area a = area_at(p);

            draw_found(p, &a);
        }
        area_spots(p);
    }
    pl_off_ends(&p->line, PL_TOP, p->foot, &least, &most);
    if (m->step == UI_DEX_CRY) {
        draw_cry(p);
    } else if (pl_part(p->c, &part, "dex entry", leans, entry_key(p), p->x + least, PL_TOP, p->w, p->foot)) {
        if (info && leans) {
            info_lanes(p);
        } else if (info) {
            info_rows(p);
        } else if (m->step == UI_DEX_AREA) {
            draw_area(p);
        } else if (f.n == 0) {
            pl_band_row(p->c, p->s, &p->line, p->x, p->xr, PL_TOP, p->foot, PL_NONE, 0);
        } else if (leans) {
            form_lanes(p, &f);
        } else {
            form_rows(p, &f);
        }
        fx_part_end(p->c, &part);
    }
    if (leans && pl_part(p->c, &part, "dex right", 0, fx_key(0, &p->xr, sizeof p->xr), p->xr - 60.0f, PL_TOP, p->w, p->foot)) {
        pl_band_row(p->c, p->s, &p->line, p->xr, p->end, PL_TOP, p->foot, PL_NONE, 0);
        pl_seam_here(p->c, p->s, &p->line, p->xr, PL_TOP, p->foot, 0);
        fx_part_end(p->c, &part);
    }
    if (m->news[0] != '\0') {
        const PlNote note = pl_note(p->c, &p->line, (float)m->in.safe_l, p->x, m->news, p->foot, 4);

        pl_note_draw(p->c, p->s, &p->line, (float)m->in.safe_l, p->x, &note, p->foot);
    }
    pl_seam(p->c, p->s, &p->line, p->x, PL_TOP, p->foot, 1);
}
