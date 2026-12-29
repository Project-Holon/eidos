/*
 * games/bw2/themes/plasma/title.c -- the title menu: the save one goes on
 * with at the left, on a colour of its own, the list in the middle, and at
 * the right the title's scene, which goes on behind the page.  Without a
 * save the scene is seen at the left as well.
 *
 * From the title Horos' two sides close on the point.  Helix' lanes slide
 * along their own slant, the save's from below and the list's from above.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "title_parts.h"

#define LINE_POINT 228.0f       /* the list's left side: Horos' point, Helix' half way down */
#define LINE_LEANS 252.0f
#define LIST_W 194.0f           /* and how wide it is                      */
#define SCENE_LEAST 90.0f       /* a window with less room beside it has the list up to its end */
#define OPEN_H 70.5f            /* the row at Horos' point                 */
#define ROWS (UI_TITLE_ROWS + 1)
#define SEEN 8                  /* rows of a list that takes all the height */
#define INSET 19.5f             /* the words, from the line                */
#define FAR 150.0f
#define FLOOR 97.5f             /* the coloured ground's floor, up from the foot */
#define FEET 45.0f
#define FIGURE_H 120.0f
#define FIGURE_POINT 163.5f     /* the player's middle                     */
#define FIGURE_LEANS 159.0f
#define WORDS_W 114.0f          /* the lines of words beside the player    */
#define HEAD_IN 78.0f           /* the head in the scene, from the right end */
#define HEAD_AT 94.0f           /* and beside the scene's own middle       */
#define HEAD_ROW_END 484.0f     /* the list's right side beside the head, at its furthest: Helix', and Horos' with the point low */
#define HEAD_GAP 10.0f

typedef struct Title {
    EidosUiCtx *c;
    const PlSet *s;
    UiTitlePage *m;
    PlLine line;
    float x, xr;                /* the list's sides                        */
    float left, w, foot;
    int n, cur, save;           /* rows; the chosen one or -1; 1: the first is the save */
    int thirds;                 /* the letters of the rows at rest         */
    int open;                   /* 1: the scene has a place at the right   */
    float y[ROWS + 1];
    u32 rgb;
} Title;

static const UiSpot k_nowhere;

static const char *row_label(const Title *l, int i)
{
    return l->save && i == 0 ? l->m->card.label : l->m->row[i - l->save].label;
}

/* Which of the saves it is, on the save's row: its room. */
static float which_w(const Title *l, int i)
{
    return l->save && i == 0 && l->m->card.n_save > 1 ? 48.0f : 0.0f;
}

static float row_end(const Title *l, float y)
{
    return fminf(l->xr + pl_off(&l->line, y), l->w) - 10.5f;
}

int tl_sides(const UiPageIn *in, int leans, float *x, float *xr)
{
    *x = (float)in->safe_l + (leans ? LINE_LEANS : LINE_POINT);
    *xr = *x + LIST_W;
    if ((float)(in->w - in->safe_r) - *xr >= SCENE_LEAST) {
        return 1;
    }
    *xr = (float)in->w + FAR;
    return 0;
}

static Title title_at(EidosUiCtx *c, int leans, UiTitlePage *m)
{
    const UiPageIn *in = &m->in;
    float open, rest;
    Title l;
    int i;

    l.c = c;
    l.s = pl_set(in->look);
    l.m = m;
    l.rgb = pl_entry_rgb(UI_ENTRY_BAG);
    l.left = (float)in->safe_l;
    l.w = (float)(in->w - in->safe_r);
    l.open = tl_sides(in, leans, &l.x, &l.xr);
    l.foot = (float)(in->h - pl_foot_h(in));
    l.save = m->card.there != 0;
    l.n = m->n_row + l.save;
    l.cur = m->on_card && l.save ? 0 : m->cur >= 0 ? m->cur + l.save : -1;
    open = !leans && l.cur >= 0 ? OPEN_H : 0.0f;    /* Horos: the chosen one is high, it stands at the point */
    rest = (l.foot - PL_TOP - open) / (float)((l.n < SEEN ? SEEN : l.n) - (open > 0.0f));
    l.y[0] = PL_TOP;
    for (i = 0; i < l.n; i++) {
        l.y[i + 1] = l.y[i] + (open > 0.0f && i == l.cur ? open : rest);
    }
    l.line = pl_line(leans, leans || l.cur < 0 ? (PL_TOP + l.foot) / 2.0f : (l.y[l.cur] + l.y[l.cur + 1]) / 2.0f);
    l.thirds = 4;
    for (i = 0; i < l.n; i++) {
        const float y = (l.y[i] + l.y[i + 1]) / 2.0f;

        if ((leans || i != l.cur) && l.x + INSET + pl_off(&l.line, y) + fx_text_w(c, row_label(&l, i), UI_FONT_LARGE, 4) + which_w(&l, i) > row_end(&l, y)) {
            l.thirds = 3;
        }
    }
    return l;
}

/* ---- the save, at the left ---- */

/* Each save has a colour, so that another one is seen at once. */
static u32 save_rgb(int save)
{
    static const u8 type[6] = { 10, 11, 9, 6, 12, 13 };

    return pl_type_colours(type[ui_max(save - 1, 0) % 6])->field;
}

/* What the left side is drawn with. */
typedef struct Left {
    EidosUiCtx *c;
    float x;
} Left;

static void left_words(const Left *l, float y, const char *words, int thirds)
{
    pl_text(l->c, l->x + 13.5f, y, words, PL_PAPER, (s32)PL_SHADOW, thirds);
}

static void draw_place(const Left *l, const char *place, float y)
{
    char line[2][PL_LINE];
    int n;

    if (strchr(place, '\n') == NULL && fx_text_w(l->c, place, UI_FONT_LARGE, 4) <= WORDS_W + 12.0f) {
        left_words(l, y, place, 4);
        return;
    }
    n = pl_lines(l->c, place, WORDS_W, 3, 2, line);
    if (n > 0) {
        left_words(l, n > 1 ? y - 4.5f : y, line[0], 3);
    }
    if (n > 1) {
        left_words(l, y + 7.5f, line[1], 3);
    }
}

void tl_save(EidosUiCtx *c, const UiPageIn *in, const UiTitleCard *d, const UiImage *logo, const UiImage *fine, const PlLine *line, float x, float foot)
{
    const char *const label[3] = { d->time_label, d->badges_label, d->seen[0] != '\0' ? d->seen_label : "" };
    const char *const value[3] = { d->time, d->badges, d->seen };
    const PlType t = pl_field_type(save_rgb(d->save));
    const Left l = { c, (float)in->safe_l };
    const float room = x - l.x - 27.0f;
    float least, most, wide = 0.0f;
    int i;

    pl_off_ends(line, PL_TOP, foot, &least, &most);
    pl_field(c, in, &t, foot - FLOOR, x + most);
    bw2_logo_draw(c, logo, fine, l.x + 10.5f, 30.0f, TL_LOGO);
    pl_figure(c, d->player, l.x + (line->leans ? FIGURE_LEANS : FIGURE_POINT), foot - FEET, FIGURE_H);
    left_words(&l, 154.5f, d->name, pl_text_fit(c, d->name, fminf(room, 135.0f), 5));
    draw_place(&l, d->place, 174.0f);
    for (i = 0; i < 3; i++) {
        wide = fmaxf(wide, fx_text_w(c, label[i], UI_FONT_LARGE, 3));
    }
    for (i = 0; i < 3; i++) {
        const float y = 201.0f + 18.0f * (float)i;

        if (label[i][0] != '\0') {
            left_words(&l, y, label[i], 3);
            pl_text(c, l.x + 13.5f + wide + 9.0f, y, value[i], PL_PAPER, (s32)PL_SHADOW, 4);
        }
    }
    for (i = 0; i < d->n_key && i < UI_TITLE_KEYS; i++) {
        left_words(&l, 256.5f + 13.5f * (float)i, d->key[i].name, 3);
    }
    for (i = 0; i < d->n_mon && i < 6; i++) {
        UiPageMon q = d->mon[i];

        q.held = 0;
        if (q.icon != NULL) {
            pl_mon_icon(c, &q, l.x + 24.0f + 30.0f * (float)i - (float)q.icon->w / 2.0f, foot - 22.5f - (float)q.icon->h / 2.0f,
                        d->lit && (in->frame / 8u) % 2u == 1u, 3);
        }
    }
}

void tl_which(EidosUiCtx *c, const UiTitleCard *d, float right, float y, u32 ink, s32 shadow, u32 arrow)
{
    char t[24];
    float w;
    int k;

    snprintf(t, sizeof t, "%d/%d", d->save, d->n_save);
    w = fx_text_w(c, t, UI_FONT_LARGE, 3);
    pl_text(c, right - 9.0f - w, y, t, ink, shadow, 3);
    for (k = 0; k < 2; k++) {
        const float at = k == 0 ? right - w - 17.25f : right - 0.75f, r = k == 0 ? -4.5f : 4.5f;
        const FxPoint p[3] = { { at - r / 2.0f, y + r }, { at - r / 2.0f, y - r }, { at + r / 2.0f, y } };

        pl_fill(c, p, 3, arrow, 255);
    }
}

void tl_which_spots(UiTitleCard *d, float right, float y)
{
    const int x = (int)right;

    d->before.r = (EidosUiRect){ x - 52, (int)y - 13, 26, 26 };
    d->after.r = (EidosUiRect){ x - 19, (int)y - 13, 26, 26 };
}

/* ---- the list ---- */

/* A label in one line, or in two where it has no room. */
static void draw_label(const Title *l, int i)
{
    const int on = i == l->cur, high = on && !l->line.leans;
    const float y = (l->y[i] + l->y[i + 1]) / 2.0f, x = l->x + INSET + pl_off(&l->line, y), room = row_end(l, y) - which_w(l, i) - x;
    const char *label = row_label(l, i);
    const int thirds = pl_text_fit(l->c, label, room, high ? 6 : l->thirds);
    char line[2][PL_LINE];
    int k;

    if (which_w(l, i) > 0.0f) {
        tl_which(l->c, &l->m->card, row_end(l, y), y, pl_row_ink(l->s, on), pl_row_shadow(l->s, on), l->rgb);
    }
    if (fx_text_w(l->c, label, UI_FONT_LARGE, thirds) > room && pl_lines(l->c, label, room - 3.0f, 3, 2, line) == 2) {
        for (k = 0; k < 2; k++) {
            const float at = y + (k == 0 ? -6.75f : 6.75f);

            pl_text(l->c, l->x + INSET + pl_off(&l->line, at), at, line[k], pl_row_ink(l->s, on), pl_row_shadow(l->s, on), 3);
        }
        return;
    }
    pl_text(l->c, x, y, label, pl_row_ink(l->s, on), pl_row_shadow(l->s, on), thirds);
}

static u32 list_key(const Title *l)
{
    const UiTitleCard *d = &l->m->card;
    const int v[6] = { l->n, l->cur, l->save, d->save, d->n_save, l->open };
    u32 key = fx_key(fx_key(0, v, sizeof v), &l->x, sizeof l->x);
    int i;

    key = fx_key(key, l->y, sizeof l->y[0] * (size_t)(l->n + 1));
    for (i = 0; i < l->n; i++) {
        key = fx_key_text(key, row_label(l, i));
    }
    return key;
}

static void draw_list(const Title *l)
{
    EidosUiCtx *const c = l->c;
    const PlSet *const s = l->s;
    const float low = l->y[l->n];
    float least, most;
    FxPart part;
    int i;

    pl_off_ends(&l->line, PL_TOP, l->foot, &least, &most);
    if (!pl_part(c, &part, "title rows", s->light, list_key(l), l->x + least, PL_TOP, fminf(l->xr + most, (float)l->m->in.w), l->foot)) {
        return;
    }
    for (i = 0; i < l->n; i++) {
        pl_band_row(c, s, &l->line, l->x, l->xr, l->y[i], l->y[i + 1], i == l->cur ? PL_CHOSEN : PL_REST, l->rgb);
        if (i > 0) {
            pl_band(c, &l->line, l->x, l->xr, l->y[i] - 0.675f, l->y[i] + 0.675f, s->dim, 255);
        }
    }
    if (low < l->foot - 0.75f) {
        pl_band_row(c, s, &l->line, l->x, l->xr, low, l->foot, PL_NONE, 0);
        pl_band(c, &l->line, l->x, l->xr, low - 0.675f, low + 0.675f, s->dim, 255);
    }
    if (l->cur >= 0) {
        pl_band_frame(c, &l->line, l->x + 3.75f, l->open ? l->xr - 3.75f : l->xr, l->y[l->cur] + 0.75f, l->y[l->cur + 1] - 0.75f, 2.775f, l->rgb);
    }
    for (i = 0; i < l->n; i++) {
        draw_label(l, i);
    }
    fx_part_end(c, &part);
}

static void place_spots(const Title *l)
{
    UiTitleCard *d = &l->m->card;
    int i;

    d->spot = d->before = d->after = k_nowhere;
    for (i = 0; i < UI_TITLE_ROWS; i++) {
        l->m->row[i].spot = k_nowhere;
    }
    for (i = 0; i < l->n; i++) {
        UiSpot *at = l->save && i == 0 ? &d->spot : &l->m->row[i - l->save].spot;

        if (l->open) {
            *at = pl_band_spot(&l->line, l->x, l->xr, l->y[i], l->y[i + 1]);
        } else {
            *at = pl_band_spot(&l->line, l->x, (float)l->m->in.w - pl_off(&l->line, l->y[i]), l->y[i], l->y[i + 1]);
            at->lean_r = 0.0f;
        }
    }
    if (which_w(l, 0) > 0.0f) {
        const float y = (l->y[0] + l->y[1]) / 2.0f;

        tl_which_spots(d, row_end(l, y), y);
    }
}

/* ---- the page ---- */

void tl_ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, float foot)
{
    const float w = (float)in->w;
    const FxPoint p[4] = { { 0.0f, PL_TOP }, { w, PL_TOP }, { w, foot }, { 0.0f, foot } };
    FxPart part;

    if (pl_part(c, &part, "title ground", s->light, 0, 0.0f, PL_TOP, w, foot)) {
        pl_fill(c, p, 4, s->ground, 255);
        pl_dots(c, p, 4, s->ground_dot, 255, 4.5f, 1.125f);
        fx_part_end(c, &part);
    }
}

/* eidos' buttons as words of the bar, the one under the pointer lit. */
static void tl_chips(EidosUiCtx *c, const PlSet *s, int leans, UiTitlePage *m, u32 rgb, float x)
{
    static char upper[UI_TITLE_CHIPS][64];
    const char *word[UI_TITLE_CHIPS];
    UiSpot spot[UI_TITLE_CHIPS];
    int of[UI_TITLE_CHIPS], n = 0, cur = -1, i;

    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        UiTitleChip *k = &m->chip[i];

        k->spot = k_nowhere;
        if (k->shown) {
            pl_upper(upper[n], sizeof upper[n], k->label);
            word[n] = upper[n];
            cur = k->lit ? n : cur;
            of[n++] = i;
        }
    }
    if (n == 0) {
        return;
    }
    pl_bar_words(c, s, leans, x, (float)(m->in.w - m->in.safe_r) - 6.0f, word, n, cur, rgb, spot);
    for (i = 0; i < n; i++) {
        m->chip[of[i]].spot = spot[i];
    }
}

void tl_scene(const UiPageIn *in, int open)
{
    const float k = (float)in->h / 360.0f, w = (float)(in->w - in->safe_r), half = (float)in->w / 2.0f;
    const int left = bw2_title_head_left();
    float dx = (w - half) / k - HEAD_IN - HEAD_AT;

    if (left > 0) {
        dx = fmaxf(dx, ((float)in->safe_l + HEAD_ROW_END - half) / k + HEAD_GAP + (float)left);
    }
    ui_page_title_scene(open ? dx : 0.0f, 0.0f);
}

/* The bar at the top, with the version and eidos' own buttons. */
static void title_bar(const Title *l)
{
    UiTitlePage *const m = l->m;
    float head;

    pl_top_bar(l->c, l->s, &m->in);
    head = pl_page_head(l->c, &m->in, UI_ENTRY_BAG, m->version);
    tl_chips(l->c, l->s, l->line.leans, m, l->rgb, fmaxf(head + 12.0f, l->left + (l->line.leans ? 247.5f : 225.0f)));
}

/* Everything on this side of the line at x only: what stands left of it, or right of it. */
static void keep_side(const Title *l, float x, int left)
{
    const float at = x + pl_off(&l->line, PL_TOP), lean = pl_off(&l->line, PL_TOP) - pl_off(&l->line, PL_TOP + 1.0f);
    const float turn = l->line.leans ? 0.0f : l->line.mid - PL_TOP;

    if (left) {
        fx_clip_right(l->c, at, PL_TOP, lean, turn);
    } else {
        fx_clip_left(l->c, at, PL_TOP, lean, turn);
    }
}

/* The page on its way from the title, or back to it. */
static void title_comes(Title *l)
{
    EidosUiCtx *const c = l->c;
    UiTitlePage *const m = l->m;
    const int leans = l->line.leans;
    const float side = bw2_title_away(m, 0.12f, leans ? 0.80f : 0.86f), list = leans ? bw2_title_away(m, 0.26f, 0.94f) : side;
    const float bars = bw2_title_away(m, 0.14f, 0.66f);
    const float slant = pl_off(&l->line, 0.0f) - pl_off(&l->line, 1.0f);    /* Helix: so far to the left on each row down */
    float least, most;
    EidosUiRect saved;
    int dx, dy;

    pl_off_ends(&l->line, PL_TOP, l->foot, &least, &most);
    if (l->save) {
        dy = leans ? (int)((float)m->in.h * side) : 0;
        dx = leans ? -(int)(slant * (float)dy) : -(int)((l->x + most + 12.0f) * side);
        ui_push(c, dx, dy, &saved);
        keep_side(l, l->x, 1);
        tl_save(c, &m->in, &m->card, NULL, NULL, &l->line, l->x, l->foot);
        fx_clip_open(c);
        ui_pop(c, dx, dy, &saved);
    }
    bw2_logo_way(c, m, l->left + 10.5f, 30.0f, TL_LOGO);
    dy = leans ? -(int)((l->foot + 6.0f) * list) : 0;
    dx = leans ? -(int)(slant * (float)dy) : (int)(((float)m->in.w - l->x - least + 12.0f) * list);
    ui_push(c, dx, dy, &saved);
    draw_list(l);
    pl_seam(c, l->s, &l->line, l->x, PL_TOP, l->foot, 1);
    if (l->open) {
        pl_seam(c, l->s, &l->line, l->xr, PL_TOP, l->foot, 0);
    }
    ui_pop(c, dx, dy, &saved);
    dy = -(int)((PL_TOP + 4.0f) * bars);
    ui_push(c, 0, dy, &saved);
    title_bar(l);
    ui_pop(c, 0, dy, &saved);
    dy = (int)((float)(pl_foot_h(&m->in) + 4) * bars);
    ui_push(c, 0, dy, &saved);
    pl_hints(c, &m->in, &m->hints, l->s->accent);
    ui_pop(c, 0, dy, &saved);
}

void pl_title(EidosUiCtx *c, int leans, UiTitlePage *m)
{
    Title l;

    l = title_at(c, leans, m);
    m->one_list = 1;
    if (!m->scene) {
        tl_ground(c, l.s, &m->in, l.foot);
    } else {
        tl_scene(&m->in, l.open);
    }
    place_spots(&l);
    if (m->come < 1.0f) {
        title_comes(&l);
        return;
    }
    if (l.save) {
        tl_save(c, &m->in, &m->card, m->logo, m->logo_fine, &l.line, l.x, l.foot);
    } else {
        bw2_logo_draw(c, m->logo, m->logo_fine, l.left + 10.5f, 30.0f, TL_LOGO);
    }
    draw_list(&l);
    pl_seam(c, l.s, &l.line, l.x, PL_TOP, l.foot, 1);
    if (l.open) {
        pl_seam(c, l.s, &l.line, l.xr, PL_TOP, l.foot, 0);
    }
    title_bar(&l);
    pl_hints(c, &m->in, &m->hints, l.s->accent);
}
