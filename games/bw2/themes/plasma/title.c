/*
 * games/bw2/themes/plasma/title.c -- the title menu: the title's scene with
 * the game's logo has the left, one list the right.  The save one goes on
 * with is its first row; the scene shows a little through the others.
 * eidos' own buttons are words in the bar.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#define LIST_POINT 256.0f       /* the line, from the page's right end: Horos', Helix's */
#define LIST_LEANS 220.0f
#define CARD_H 88.5f            /* the save's row at Horos' point, and in Helix */
#define SAVE_H 81.0f
#define OPEN_H 70.5f            /* another row at Horos' point             */
#define ROWS (UI_TITLE_ROWS + 1)
#define SEEN 8                  /* rows of a list that takes all the height */
#define SEEN_NEW 5              /* without a save, Helix' would be too high */
#define THROUGH 214             /* a row at rest: 5 of 6 parts of 255      */
#define FAR 150.0f
#define LOGO 0.75f              /* its dot                                 */

typedef struct List {
    EidosUiCtx *c;
    const PlSet *s;
    UiTitlePage *m;
    PlLine line;
    float x, right, end, foot;  /* the line's place; where words end, where the ground does; the foot */
    int n, cur, save;           /* rows; the chosen one or -1; 1: the first is the save */
    int thirds;                 /* the letters of the rows at rest         */
    float y[ROWS + 1];
    u32 rgb;
} List;

static const UiSpot k_nowhere;

static const char *row_label(const List *l, int i)
{
    return l->save && i == 0 ? l->m->card.label : l->m->row[i - l->save].label;
}

static List list_at(EidosUiCtx *c, int leans, UiTitlePage *m)
{
    const UiPageIn *in = &m->in;
    const float w = (float)(in->w - in->safe_r);
    float first, open, rest;
    List l;
    int i;

    l.c = c;
    l.s = pl_set(in->look);
    l.m = m;
    l.rgb = pl_entry_rgb(UI_ENTRY_BAG);
    l.x = w - (leans ? LIST_LEANS : LIST_POINT);
    l.right = w - 12.0f;
    l.end = (float)in->w + FAR;
    l.foot = (float)(in->h - pl_foot_h(in));
    l.save = m->card.there != 0;
    l.n = m->n_row + l.save;
    l.cur = m->on_card && l.save ? 0 : m->cur >= 0 ? m->cur + l.save : -1;
    if (leans) {                                    /* the save is high, all others are as high as each other */
        first = l.save ? SAVE_H : 0.0f;
        rest = l.save ? (l.foot - PL_TOP - first) / (float)(l.n - 1) : (l.foot - PL_TOP) / (float)(l.n < SEEN ? SEEN + 1 : l.n);
        open = rest;
    } else {                                        /* the chosen one is high, it stands at the point */
        open = l.cur < 0 ? 0.0f : l.cur == 0 ? CARD_H : OPEN_H;
        rest = (l.foot - PL_TOP - open) / (float)((l.n < SEEN ? SEEN : l.n) - (l.cur >= 0));
        first = 0.0f;
    }
    l.y[0] = PL_TOP;
    for (i = 0; i < l.n; i++) {
        l.y[i + 1] = l.y[i] + (first > 0.0f && i == 0 ? first : i == l.cur ? open : rest);
    }
    l.line = pl_line(leans, leans || l.cur < 0 ? (PL_TOP + l.foot) / 2.0f : (l.y[l.cur] + l.y[l.cur + 1]) / 2.0f);
    l.thirds = 4;
    for (i = l.save; i < l.n; i++) {
        const float y = (l.y[i] + l.y[i + 1]) / 2.0f;

        if (i != l.cur && l.x + 19.5f + pl_off(&l.line, y) + fx_text_w(c, row_label(&l, i), UI_FONT_LARGE, 4) > l.right + 6.0f) {
            l.thirds = 3;
        }
    }
    return l;
}

/* ---- the save ---- */

static void draw_words(const List *l, float y, const char *words, int chosen, int thirds, float right)
{
    const float x = l->x + 19.5f + pl_off(&l->line, y);

    pl_text(l->c, x, y, words, pl_row_ink(l->s, chosen), pl_row_shadow(l->s, chosen), pl_text_fit(l->c, words, right - x, thirds));
}

/* Which of the saves it is, between two arrows. */
static void draw_which(const List *l, float y, int chosen)
{
    const UiTitleCard *d = &l->m->card;
    const float x = l->right;
    char t[24];
    float w;
    int k;

    snprintf(t, sizeof t, "%d/%d", d->save, d->n_save);
    w = fx_text_w(l->c, t, UI_FONT_LARGE, 3);
    pl_text(l->c, x - 9.0f - w, y, t, pl_row_ink(l->s, chosen), pl_row_shadow(l->s, chosen), 3);
    for (k = 0; k < 2; k++) {
        const float at = k == 0 ? x - w - 17.25f : x - 0.75f, r = k == 0 ? -4.5f : 4.5f;
        const FxPoint p[3] = { { at - r / 2.0f, y + r }, { at - r / 2.0f, y - r }, { at + r / 2.0f, y } };

        pl_fill(l->c, p, 3, l->rgb, 255);
    }
}

static float which_w(const List *l)
{
    return l->m->card.n_save > 1 ? 45.0f : 0.0f;
}

/* Words that are wider than w end in three dots. */
static void cut_words(EidosUiCtx *c, char *t, float w)
{
    size_t n = strlen(t);

    if (fx_text_w(c, t, UI_FONT_LARGE, 3) <= w) {
        return;
    }
    while (n > 4 && fx_text_w(c, t, UI_FONT_LARGE, 3) > w) {
        n--;
        while (n > 4 && (((u8)t[n] & 0xC0u) == 0x80u || t[n - 1] == ' ')) {
            n--;
        }
        memcpy(t + n, "...", 4);
    }
}

static void draw_save(const List *l, int leans)
{
    const UiTitleCard *d = &l->m->card;
    const float at[3] = { PL_TOP + 18.0f, PL_TOP + 35.25f, PL_TOP + 48.75f }, icons = l->y[1] - 16.5f;
    const int on = l->cur == 0;
    char t[200];
    int i;

    draw_words(l, at[0], d->label, on, leans ? 5 : 6, l->right - which_w(l));
    if (d->n_save > 1) {
        draw_which(l, at[0], on);
    }
    snprintf(t, sizeof t, "%s%s%s", d->name, d->place[0] != '\0' ? ", " : "", d->place);
    for (i = 0; t[i] != '\0'; i++) {
        t[i] = t[i] == '\n' ? ' ' : t[i];
    }
    cut_words(l->c, t, l->right + 6.0f - l->x - 19.5f - pl_off(&l->line, at[1]));
    draw_words(l, at[1], t, on, 3, l->right + 6.0f);
    if (d->seen[0] != '\0') {
        snprintf(t, sizeof t, "%s  %s %s  %s %s", d->time, d->badges_label, d->badges, d->seen_label, d->seen);
    } else {
        snprintf(t, sizeof t, "%s  %s %s", d->time, d->badges_label, d->badges);
    }
    draw_words(l, at[2], t, on, 3, l->right + 6.0f);
    for (i = 0; i < d->n_mon && i < 6; i++) {
        UiPageMon q = d->mon[i];

        q.held = 0;
        if (q.icon != NULL) {
            pl_mon_icon(l->c, &q, l->x + 30.0f + pl_off(&l->line, icons) + 28.5f * (float)i - (float)q.icon->w / 2.0f,
                        icons - (float)q.icon->h / 2.0f, d->lit && (l->m->in.frame / 8u) % 2u == 1u, 3);
        }
    }
}

/* What the key system is set to, under the logo. */
static void draw_keys(const List *l)
{
    const UiTitleCard *d = &l->m->card;
    const float x = (float)l->m->in.safe_l + 13.5f;
    const u32 ink = l->s->light ? l->s->ink : PL_PAPER;
    const s32 shadow = l->s->light ? -1 : (s32)PL_SHADOW;
    int i;

    if (!d->there || d->n_key <= 0) {
        return;
    }
    pl_text(l->c, x, 138.0f, d->keys_label, ink, shadow, 3);
    for (i = 0; i < d->n_key && i < UI_TITLE_KEYS; i++) {
        pl_text(l->c, x, 156.0f + 18.0f * (float)i, d->key[i].name, ink, shadow, 4);
    }
}

/* ---- the rows ---- */

/* A label in one line, or in two where it has no room. */
static void draw_label(const List *l, int i)
{
    const int on = i == l->cur, high = on && !l->line.leans;
    const float y = (l->y[i] + l->y[i + 1]) / 2.0f, x = l->x + 19.5f + pl_off(&l->line, y), room = l->right + 6.0f - x;
    const char *label = row_label(l, i);
    const int thirds = pl_text_fit(l->c, label, room, high ? 6 : l->thirds);
    char line[2][PL_LINE];

    if (fx_text_w(l->c, label, UI_FONT_LARGE, thirds) > room && pl_lines(l->c, label, room, 3, 2, line) == 2) {
        draw_words(l, y - 6.75f, line[0], on, 3, l->right + 6.0f);
        draw_words(l, y + 6.75f, line[1], on, 3, l->right + 6.0f);
        return;
    }
    pl_text(l->c, x, y, label, pl_row_ink(l->s, on), pl_row_shadow(l->s, on), thirds);
}

static u32 list_key(const List *l)
{
    const UiTitleCard *d = &l->m->card;
    const int v[6] = { l->n, l->cur, l->save, d->save, d->n_save, d->lit ? (int)(l->m->in.frame / 8u) % 2 : 0 };
    u32 key = fx_key(fx_key(0, v, sizeof v), &l->x, sizeof l->x);
    int i;

    key = fx_key(key, l->y, sizeof l->y[0] * (size_t)(l->n + 1));
    for (i = 0; i < l->n; i++) {
        key = fx_key_text(key, row_label(l, i));
    }
    if (l->save) {
        key = fx_key_text(fx_key_text(fx_key_text(key, d->name), d->place), d->time);
        key = fx_key_text(fx_key_text(fx_key_text(fx_key_text(key, d->badges_label), d->badges), d->seen_label), d->seen);
        for (i = 0; i < d->n_mon && i < 6; i++) {
            key = fx_key(fx_key(key, &d->mon[i].icon, sizeof d->mon[i].icon), &d->mon[i].icon2, sizeof d->mon[i].icon2);
        }
    }
    return key;
}

static void draw_list(const List *l, int leans)
{
    EidosUiCtx *const c = l->c;
    const PlSet *const s = l->s;
    float least, most;
    FxPart part;
    int i;

    pl_off_ends(&l->line, PL_TOP, l->foot, &least, &most);
    if (!pl_part(c, &part, "title rows", s->light, list_key(l), l->x + least, PL_TOP, (float)l->m->in.w, l->foot)) {
        return;
    }
    for (i = 0; i < l->n; i++) {
        const float y0 = l->y[i], y1 = l->y[i + 1];

        if (i == l->cur) {
            pl_band_row(c, s, &l->line, l->x, l->end, y0, y1, PL_CHOSEN, l->rgb);
        } else {
            pl_band_row_thin(c, s, &l->line, l->x, l->end, y0, y1, l->m->scene ? THROUGH : 255);
        }
        if (i > 0) {
            pl_band(c, &l->line, l->x, l->end, y0 - 0.675f, y0 + 0.675f, s->dim, 255);
        }
    }
    if (l->y[l->n] < l->foot - 0.75f) {
        pl_band(c, &l->line, l->x, l->end, l->y[l->n] - 0.675f, l->y[l->n] + 0.675f, s->dim, 255);
    }
    if (l->cur >= 0) {
        pl_band_frame(c, &l->line, l->x + 3.75f, l->end, l->y[l->cur] + 0.75f, l->y[l->cur + 1] - 0.75f, 2.775f, l->rgb);
    }
    for (i = 0; i < l->n; i++) {
        if (i == 0 && l->save && (leans || l->cur == 0)) {
            draw_save(l, leans);
        } else {
            draw_label(l, i);
        }
    }
    fx_part_end(c, &part);
}

static void place_spots(const List *l, int leans)
{
    UiTitleCard *d = &l->m->card;
    int i;

    d->spot = d->before = d->after = k_nowhere;
    for (i = 0; i < UI_TITLE_ROWS; i++) {
        l->m->row[i].spot = k_nowhere;
    }
    for (i = 0; i < l->n; i++) {
        UiSpot *at = l->save && i == 0 ? &d->spot : &l->m->row[i - l->save].spot;

        *at = pl_band_spot(&l->line, l->x, (float)l->m->in.w - pl_off(&l->line, l->y[i]), l->y[i], l->y[i + 1]);
        at->lean_r = 0.0f;
    }
    if (l->save && d->n_save > 1 && (leans || l->cur == 0)) {
        const int x = (int)l->right, y = (int)PL_TOP + 5;

        d->before.r = (EidosUiRect){ x - 52, y, 26, 26 };
        d->after.r = (EidosUiRect){ x - 20, y, 26, 26 };
    }
}

/* ---- the page ---- */

/* The logo, smooth where its dot is no whole pixel. */
static void draw_logo(EidosUiCtx *c, const UiImage *im, float x, float y)
{
    const float sub = (float)fx_sub(c), k = LOGO * sub;
    const int w = (int)((float)im->w * k), h = (int)((float)im->h * k), x0 = (int)(x * sub), y0 = (int)(y * sub);
    FxPart part;
    int px, py, i, j, n;

    if (!pl_part(c, &part, "title logo", 0, fx_key(0, &im, sizeof im), x, y, x + (float)im->w * LOGO + 1.0f, y + (float)im->h * LOGO + 1.0f)) {
        return;
    }
    for (py = 0; py < h; py++) {
        for (px = 0; px < w; px++) {
            u32 sum[4] = { 0, 0, 0, 0 };

            for (j = 0; j < 4; j++) {
                for (i = 0; i < 4; i++) {
                    const int u = ui_min((int)(((float)px + ((float)i + 0.5f) / 4.0f) / k), im->w - 1);
                    const int v = ui_min((int)(((float)py + ((float)j + 0.5f) / 4.0f) / k), im->h - 1);
                    const u8 *p = (const u8 *)im->rgba + ((size_t)v * im->w + (size_t)u) * 4u;

                    for (n = 0; n < 3; n++) {
                        sum[n] += (u32)p[n] * p[3];
                    }
                    sum[3] += p[3];
                }
            }
            if (sum[3] > 0) {
                fx_put_px(c, x0 + px, y0 + py, sum[0] / sum[3] << 16 | sum[1] / sum[3] << 8 | sum[2] / sum[3], (int)((sum[3] + 8u) / 16u));
            }
        }
    }
    fx_part_end(c, &part);
}

/* Without the title's scene the page has a ground of its own. */
static void draw_ground(EidosUiCtx *c, const PlSet *s, const UiPageIn *in, float foot)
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
static void draw_chips(const List *l, int leans, float x)
{
    static char upper[UI_TITLE_CHIPS][64];
    const char *word[UI_TITLE_CHIPS];
    UiSpot spot[UI_TITLE_CHIPS];
    int of[UI_TITLE_CHIPS], n = 0, cur = -1, i;

    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        UiTitleChip *k = &l->m->chip[i];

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
    pl_bar_words(l->c, l->s, leans, x, (float)(l->m->in.w - l->m->in.safe_r) - 6.0f, word, n, cur, l->rgb, spot);
    for (i = 0; i < n; i++) {
        l->m->chip[of[i]].spot = spot[i];
    }
}

void pl_title(EidosUiCtx *c, int leans, UiTitlePage *m)
{
    const List l = list_at(c, leans, m);
    float head;

    m->one_list = 1;
    if (!m->scene) {
        draw_ground(c, l.s, &m->in, l.foot);
    }
    if (m->logo != NULL) {
        draw_logo(c, m->logo, (float)m->in.safe_l + 10.5f, 30.0f);
    }
    draw_keys(&l);
    draw_list(&l, leans);
    pl_seam(c, l.s, &l.line, l.x, PL_TOP, l.foot, 1);
    place_spots(&l, leans);
    pl_top_bar(c, l.s, &m->in);
    head = pl_page_head(c, &m->in, UI_ENTRY_BAG, m->version);
    draw_chips(&l, leans, fmaxf(head + 12.0f, (float)m->in.safe_l + (leans ? 247.5f : 225.0f)));
    pl_hints(c, &m->in, &m->hints, l.s->accent);
}
