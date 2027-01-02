/*
 * games/bw2/themes/plasma/mon.c -- a Pokemon on a page: its picture with
 * its shadow, its marks, the field it stands on, and the words beside it
 * (plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#include "../pictures.h"

#define EGG 650                 /* the Eggs' own pictures                  */
#define EGG_MANAPHY 651
#define MANAPHY 490

static u16 front_species(const UiPageMon *m)
{
    return m->egg ? (u16)(m->species == MANAPHY ? EGG_MANAPHY : EGG) : (u16)m->species;
}

static const UiImage *standing(const UiPageMon *m, int *dx, int *dy, int *w, int *h)
{
    return ui_mon_front_form_stand(front_species(m), m->egg ? 0 : (u8)m->form, m->gender, m->shiny, 0, dx, dy, w, h);
}

/* Twice the plain size; a very large one, and one that would not fit, smaller. */
static int size_in(EidosUiCtx *c, int h, float room)
{
    int thirds = h > 110 ? 4 : 6;

    while (thirds > 2 && (float)h * fx_dot(c, thirds) > room) {
        thirds--;
    }
    return thirds;
}

void pl_mon_tinted(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room, u32 t, u32 tint, int mix)
{
    int dx, dy, w, h;

    if (standing(m, &dx, &dy, &w, &h) != NULL) {
        (void)fx_mon(c, x, foot, front_species(m), m->egg ? 0 : (u8)m->form, m->gender, m->shiny, t, size_in(c, h, room), tint, mix, NULL);
    }
}

void pl_mon(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room, u32 t)
{
    pl_mon_tinted(c, m, x, foot, room, t, 0, 0);
}

float pl_mon_width(EidosUiCtx *c, const UiPageMon *m, float room, float *height)
{
    int dx, dy, w = 0, h = 0;
    float dot;

    if (standing(m, &dx, &dy, &w, &h) == NULL) {
        w = h = 0;
    }
    dot = fx_dot(c, size_in(c, h, room));
    if (height != NULL) {
        *height = (float)h * dot;
    }
    return (float)w * dot;
}

#define SOLID(im, x, y) ((im)->rgba[((y) * (im)->w + (x)) * 4 + 3] != 0)
#define COLUMNS 256

float pl_mon_shift(EidosUiCtx *c, const UiPageMon *m, float room, float gap)
{
    int dx, dy, w, h, u, v, s, wide, best = -1, at = 0, same = 0;
    const UiImage *im = standing(m, &dx, &dy, &w, &h);
    int column[COLUMNS];
    float dot;

    if (im == NULL || im->rgba == NULL || w > COLUMNS) {
        return 0.0f;
    }
    dot = fx_dot(c, size_in(c, h, room));
    wide = (int)(gap / dot);
    if (w <= wide) {
        return 0.0f;
    }
    /* the upper half, where the head is; they all look to the left, so what is there counts for more */
    for (u = 0; u < w; u++) {
        const int x = u - dx - w / 2;

        column[u] = 0;
        for (v = 0; v <= h * 55 / 100; v++) {
            const int y = v - dy - h;

            column[u] += x >= 0 && x < im->w && y >= 0 && y < im->h && SOLID(im, x, y);
        }
    }
    for (s = 0; s + wide <= w; s++) {
        int sum = 0;

        for (u = s; u < s + wide; u++) {
            sum += column[u];
        }
        sum = sum * 1000 / (1000 + 500 * s / (w - wide + 1));
        if (sum > best) {
            best = sum;
            at = s;
            same = 1;
        } else if (sum == best && s == at + same) {
            same++;
        }
    }
    return ((float)w / 2.0f - ((float)at + (float)(same - 1) / 2.0f + (float)wide / 2.0f)) * dot;
}

#define FLAT 0.20f              /* the shadow: the picture laid flat, leaning to the right */
#define OVER 0.46f
#define SHADE_W 1400

/* A picture's shadow: (dx, dy) its corner from the middle of its feet, h its own height, k its pixels' size. */
static void lay_shadow(EidosUiCtx *c, const UiImage *im, int dx, int dy, int h, int k, float x, float foot)
{
    const int sub = fx_sub(c);
    int y, i, j;
    const int ground = (int)floorf(foot * (float)sub + 0.5f), left = (int)floorf(x * (float)sub + 0.5f) + dx * k;
    u8 lit[SHADE_W];

    for (y = ground - (int)((float)(h * k) * FLAT); y <= ground; y++) {
        int from = -1;

        memset(lit, 0, sizeof lit);
        for (j = 0; j < 3; j++) {                       /* three looks at every row: its edges are soft */
            const float up = ((float)(ground - y) - ((float)j + 0.5f) / 3.0f) / FLAT;
            const int row = -dy - 1 - (int)floorf(up / (float)k), over = (int)floorf(up * OVER + 0.5f);

            if (up < 0.0f || row < 0 || row >= im->h) {
                continue;
            }
            for (i = 0; i < im->w * k && i + over < SHADE_W; i++) {
                lit[i + over] = (u8)(lit[i + over] + SOLID(im, i / k, row));
            }
        }
        for (i = 1; i <= SHADE_W; i++) {                /* runs of the same darkness */
            const int now = i < SHADE_W ? lit[i] : 0;

            if (now != lit[i - 1]) {
                if (lit[i - 1] != 0) {
                    fx_run_px(c, left + (from < 0 ? 0 : from), left + i, y, 0x06080Cu, lit[i - 1] * 128 / 3);
                }
                from = i;
            }
        }
    }
}

void pl_mon_shadow(EidosUiCtx *c, const UiPageMon *m, float x, float foot, float room)
{
    int dx, dy, w, h;
    const UiImage *im = standing(m, &dx, &dy, &w, &h);

    if (im != NULL && im->rgba != NULL) {
        lay_shadow(c, im, dx, dy, h, fx_px(c, size_in(c, h, room)), x, foot);
    }
}

void pl_figure(EidosUiCtx *c, const UiImage *im, float x, float foot, float room)
{
    int l, r, low;
    int thirds = 6;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    pl_own_box(im, &l, &r, &low);
    while (thirds > 2 && (float)low * fx_dot(c, thirds) > room) {
        thirds--;
    }
    lay_shadow(c, im, -(l + r + 1) / 2, -(low + 1), low + 1, fx_px(c, thirds), x, foot);
    fx_image(c, x - (float)((l + r + 1) / 2) * fx_dot(c, thirds), foot - (float)(low + 1) * fx_dot(c, thirds), im, thirds, 255, 0, 0);
}

void pl_mon_icon(EidosUiCtx *c, const UiPageMon *m, float x, float y, int second, int thirds)
{
    const UiImage *icon = second && m->icon2 != NULL ? m->icon2 : m->icon;
    FxSheet sheet;

    if (icon == NULL) {
        return;
    }
    if (m->held == 0) {
        fx_image(c, x, y, icon, thirds, 255, 0, 0);
        return;
    }
    if (fx_sheet_begin(c, &sheet, icon->w + 8, icon->h + 8)) {
        ui_image(c, 0, 0, icon, 1);
        ui_held_mark_game(c, 0, 0, m->held);
        fx_sheet_end(c, &sheet, x, y, thirds, 255);
    }
}

void pl_type_sized(EidosUiCtx *c, float x, float y, int type, int thirds)
{
    char name[16];

    if (type >= 0 && type != UI_TYPE_UNKNOWN) {
        snprintf(name, sizeof name, "type-%d", type);
        fx_image(c, x, y, bw2_picture(name), thirds, 255, 0, 0);
    }
}

void pl_type(EidosUiCtx *c, float x, float y, int type)
{
    pl_type_sized(c, x, y, type, 3);
}

void pl_sex(EidosUiCtx *c, float x, float y, int gender, int thirds)
{
    if (gender == 0 || gender == 1) {
        fx_image(c, x, y - 8.0f * fx_dot(c, thirds), bw2_picture(gender == 0 ? "sex-male" : "sex-female"), thirds, 255, 0, 0);
    }
}

#define EXP_W 24
#define EXP_H 8

/* The battle plate's "EXP" without the plate: its blues and its black stay. */
static const UiImage *exp_mark(void)
{
    static u8 px[EXP_W * EXP_H * 4];
    static const UiImage mark = { EXP_W, EXP_H, px };
    const UiImage *im = bw2_picture("exp-mark");
    int i;

    if (im == NULL || im->rgba == NULL || im->w != EXP_W || im->h != EXP_H) {
        return NULL;
    }
    memcpy(px, im->rgba, sizeof px);
    for (i = 0; i < EXP_W * EXP_H; i++) {
        const u8 *const v = &px[i * 4];

        if (v[0] > 0x18 && v[2] < v[0] + 0x28) {
            px[i * 4 + 3] = 0;
        }
    }
    return &mark;
}

void pl_exp_mark_sized(EidosUiCtx *c, float x, float y, int thirds)
{
    fx_image(c, x, y, exp_mark(), thirds, 255, 0, 0);
}

void pl_exp_mark(EidosUiCtx *c, float x, float y)
{
    pl_exp_mark_sized(c, x, y, 3);
}

#define EXP_BLUE 0x1CB0F0u

/* A piece of the bar from x0 to x1 with its lean. */
static void exp_piece(EidosUiCtx *c, float x0, float x1, float y, float h, u32 top, u32 low)
{
    const float lean = h * 0.4f;
    const FxPoint at[4] = { { x0 + lean, y }, { x1 + lean, y }, { x1, y + h }, { x0, y + h } };

    pl_shade(c, at, 4, top, low);
}

void pl_exp_bar(EidosUiCtx *c, float x, float y, float w, float h, int now, int all, int pieces)
{
    const float part = all > 0 ? fminf(1.0f, fmaxf(0.0f, (float)now / (float)all)) : 0.0f;
    int i;

    exp_piece(c, x - 0.975f, x + w + 0.975f, y - 0.975f, h + 1.95f, PL_INK, PL_INK);
    exp_piece(c, x, x + w, y, h, 0x4A505Cu, 0x4A505Cu);
    if (part > 0.0f) {
        exp_piece(c, x, x + w * part, y, h, pl_mix(EXP_BLUE, 0xFFFFFFu, 0.18f), EXP_BLUE);
    }
    for (i = 1; i < pieces; i++) {
        const float at = x + w * (float)i / (float)pieces;

        exp_piece(c, at, at + 0.75f, y, h, PL_INK, PL_INK);
    }
}

void pl_state_or_level(EidosUiCtx *c, const UiPageMon *m, float x, float y, u32 ink, s32 shadow, int thirds)
{
    const float dot = fx_dot(c, thirds);
    char t[16];

    if (pl_has_state(m)) {
        pl_state_sized(c, x, y - 6.0f * dot, m, 1, thirds);
        return;
    }
    fx_image(c, x, y - 4.0f * dot, bw2_picture("lv-mark"), thirds, 255, 0, 0);
    snprintf(t, sizeof t, "%d", m->level);
    pl_text(c, x + 10.0f * dot, y, t, ink, shadow, thirds);
}

u32 pl_note_ink(const PlSet *s, int note, int chosen, int *off)
{
    const int good = note == UI_NOTE_ABLE || note == UI_NOTE_ORDER;

    *off = note == UI_NOTE_UNABLE || note == UI_NOTE_LEARNED || note == UI_NOTE_BANNED;
    if (chosen) {
        return good ? (s->light ? 0x58D878u : 0x188038u) : s->on_ink;
    }
    return good ? (s->light ? 0x188038u : 0x58D878u) : note == UI_NOTE_LEARNED ? s->accent : s->dim;
}

u32 pl_place_key(const UiPartyPlace *p, int more)
{
    u32 key = 1u;

    if (p->there) {
        key = pl_mon_key(&p->mon, more);
        key = fx_key(key, &p->note, sizeof p->note);
        key = p->note != UI_NOTE_NONE ? fx_key_text(key, p->note_text) : key;
    }
    return key;
}

/* ---- the field ---- */

void pl_field_here(EidosUiCtx *c, const UiPageIn *in, const PlType *t, float floor_y)
{
    const float w = (float)in->w + 6.75f, low = (float)in->h + 6.75f, z = floor_y - 30.0f, run = (low + 6.75f) * 0.3407f;
    const u32 between = pl_mix(t->field, t->stripe, 0.5f), deep = pl_mix(t->foot, 0u, 0.22f);
    const FxPoint sky[4] = { { -6.75f, -6.75f }, { w, -6.75f }, { w, z }, { -6.75f, z } };

    pl_box(c, -6.75f, -6.75f, w, low, t->field, 255);
    pl_lean(c, 45.0f, 112.5f, -6.75f, 45.0f - run, 112.5f - run, low, t->stripe, 255);
    pl_lean(c, 132.0f, 151.5f, -6.75f, 132.0f - run, 151.5f - run, low, between, 255);
    pl_dots(c, sky, 4, t->foot, 56, 7.5f, 1.65f);
    pl_fill(c, (const FxPoint[4]){ { -6.75f, z + 6.0f }, { w, z - 6.0f }, { w, low }, { -6.75f, low } }, 4, t->foot, 255);
    pl_fill(c, (const FxPoint[4]){ { -6.75f, z + 55.5f }, { w, z + 43.5f }, { w, low }, { -6.75f, low } }, 4, deep, 255);
    pl_fill(c, (const FxPoint[4]){ { -6.75f, z + 4.5f }, { w, z - 7.5f }, { w, z - 6.0f }, { -6.75f, z + 6.0f } }, 4, t->stripe, 255);
}

void pl_field(EidosUiCtx *c, const UiPageIn *in, const PlType *t, float floor_y, float right)
{
    const float at[2] = { floor_y, right };
    const u32 rgb[3] = { t->field, t->stripe, t->foot };
    FxPart part;

    if (fx_part_begin(c, &part, "plasma field", fx_key(fx_key(0, rgb, sizeof rgb), at, sizeof at), 0, 0, (int)right + 4, in->h)) {
        pl_field_here(c, in, t, floor_y);
        fx_part_end(c, &part);
    }
}

/* ---- the page after the next key ---- */

#define STILL 12                /* frames a choice stands before the next is drawn ahead */

void pl_party_ahead(EidosUiCtx *c, const UiPartyPage *m, void (*page)(EidosUiCtx *c, UiPartyPage *m))
{
    static UiPartyPage next;
    FxSpare spare;
    int i, drawn = 0;

    if (m->cur < 0 || m->cur_age < STILL || m->act.n > 0 || m->stats != 0 || m->said.text != NULL) {
        return;
    }
    for (i = m->cur + 1; i >= m->cur - 1 && !drawn; i -= 2) {
        if (i < 0 || i > 5 || !m->place[i].there) {
            continue;
        }
        if (!fx_spare_begin(c, &spare)) {
            return;
        }
        next = *m;
        next.cur = next.detail = i;
        next.cur_age = 0;
        page(c, &next);
        drawn = fx_spare_end(c, &spare);
    }
}

/* ---- what the game says or asks ---- */


void pl_words(EidosUiCtx *c, const UiSaid *said, const char *prompt, float room, PlWords *w)
{
    int i;

    memset(w, 0, sizeof *w);
    w->thirds = 4;
    if (said != NULL && said->text != NULL) {
        float most = 0.0f;

        w->said = said;
        for (i = 0; i < said->lines && i < 4; i++) {
            float wide = 0.0f;

            if (fx_said(NULL, said->text, i, 0.0f, 0.0f, 0, 0, 0, 3, &wide) && wide > 0.0f) {
                w->n = i + 1;
                most = fmaxf(most, wide);
            }
        }
        if (most * fx_dot(c, 4) > room) {
            w->thirds = 3;
        }
        return;
    }
    w->n = pl_lines(c, prompt, room, 4, 4, w->line);
}

float pl_words_h(const PlWords *w)
{
    return w->n == 0 ? 0.0f : 43.5f + (w->n > 1 ? (float)(w->n - 1) * 18.75f - 9.0f : 0.0f);
}

/* x: the words' left side, y: the piece's first row. */
void pl_words_draw(EidosUiCtx *c, const PlSet *s, const PlWords *w, float x, float y)
{
    const s32 shadow = pl_row_shadow(s, 0);
    int i;

    for (i = 0; i < w->n; i++) {
        const float mid = y + 15.9f + (float)i * 18.75f;

        if (w->said != NULL) {
            fx_said(c, w->said->text, i, x, mid - 8.0f * fx_dot(c, w->thirds), s->ink, s->accent, shadow < 0 ? s->row_top : (u32)shadow, w->thirds,
                    NULL);
        } else {
            pl_text(c, x, mid, w->line[i], s->ink, shadow, w->thirds);
        }
    }
}
