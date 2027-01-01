/*
 * games/bw2/themes/achroma/menu.c -- the X menu: one band along the foot, the
 * party on the black, the entries on the paper, three rows through both.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>

#include "achroma.h"
#include "theme.h"
#include "ui_lang.h"

#define BAND_H 151              /* from the band's top to the canvas's foot */
#define ROW_STEP 40
#define ROW_H 37
#define CUT_X (270.0f - 16.0f * AC_LEAN)        /* where the paper begins on the foot row, at 640 dots */
#define TAB_W 54.0f
#define TAB_RISE 8              /* the paper's tab stands this much over the band, its line with it */
#define SHOE_ROOM 8             /* the tab's black line and shadow, so that the player's shoes stay clear of its corner */
#define RISE 4                  /* the sheets were drawn for a lower foot bar: all of it stands this much higher */

static const u32 k_entry_rgb[UI_ENTRY_KINDS] = { AC_ORANGE, AC_RED, AC_BLUE, AC_GOLD, AC_VIOLET, AC_GREEN, AC_VIOLET };
/* the icon's name in the pictures; its lit steps follow it */
static const char *const k_entry_icon[UI_ENTRY_KINDS] = { "pokemon", "dex", "bag", "card", "save", "options", "save" };

/* ---- a Pokemon's card ---- */

static u32 hp_colour(int hp, int max, int mid)
{
    static const u32 col[2][3] = { { 0x008C29u, 0x9C6300u, 0x942131u }, { 0x00FF4Au, 0xFFB500u, 0xFF3142u } };

    return col[mid][hp * 2 > max ? 0 : hp * 5 > max ? 1 : 2];
}

/* The HP's bar, n dots long inside its black line; its empty part is dark. */
static void hp_bar(EidosUiCtx *c, int x, int y, int n, int hp, int max)
{
    int fill = max > 0 ? hp * n / max : 0;

    fill = fill == 0 && hp > 0 ? 1 : fill;
    ac_box(c, x, y, n + 2, 5, AC_BLACK);
    ac_box(c, x + 1, y + 1, fill, 3, hp_colour(hp, max, 0));
    ac_box(c, x + 1, y + 2, fill, 1, hp_colour(hp, max, 1));
    ac_box(c, x + 1 + fill, y + 1, n - fill, 3, 0x4A4A52u);
    ac_box(c, x + 1 + fill, y + 2, n - fill, 1, 0x6B6B73u);
}

static void picture_at(EidosUiCtx *c, const char *name, int x, int y)
{
    const UiImage *im = ac_picture(name);

    if (im != NULL) {
        fx_image(c, (float)x, (float)y, im, 3, 255, 0, 0);
    }
}

/* The game's "HP".  It is cut out of the battle's steel plate: that steel stays away, this one lies on black. */
static void hp_mark(EidosUiCtx *c, int x, int y)
{
    static const u32 steel[3] = { 0xC0C0C0u, 0xA8A8A8u, 0x303028u };
    const UiImage *im = ac_picture("hp-mark");
    int i, j;

    for (j = 0; im != NULL && j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            const u8 *p = im->rgba + (j * im->w + i) * 4;
            const u32 rgb = (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], five = rgb & 0xF8F8F8u;   /* (the game's five bits) */

            if (p[3] != 0 && five != steel[0] && five != steel[1] && five != steel[2]) {
                ac_box(c, x + i, y + j, 1, 1, rgb);
            }
        }
    }
}

/* What stands on the card, w dots wide and 44 high, the first 8 for the icon's head. */
static void mon_face(EidosUiCtx *c, const UiPageMon *m, int w, int light, int second, int fine)
{
    const u32 ink = light ? AC_INK : AC_WHITE;
    const s32 shadow = light ? 0xB8B8B0 : (s32)AC_BLACK;
    const int fits = ui_text_w(m->name, UI_FONT_LARGE) < w - 49;
    /* the cell of the state's seal: poisoned, paralysed, burned, asleep, frozen, fainted */
    static const u8 cell[6] = { 4, 1, 5, 3, 2, 6 };
    const int seal = m->maxhp > 0 && m->hp == 0 ? cell[5] : m->status >= 0 && m->status < 6 ? cell[m->status] : 0;
    const UiImage *icon = second && m->icon2 != NULL ? m->icon2 : m->icon;
    char t[16];
    int i;

    if (icon != NULL) {
        fx_image(c, 1.0f, 2.0f, icon, 3, 255, 0, 0);
    }
    if (m->held != 0) {
        ui_held_mark_game(c, 1, 2, m->held);
    }
    fx_text(c, 38.0f, fits ? 9.0f : 10.0f, m->name, ink, shadow, fits ? UI_FONT_LARGE : UI_FONT_MEDIUM, 3);
    if (m->egg) {
        return;
    }
    /* the blade the bar lies in, pointed at both ends */
    for (i = fine ? 7 : 0; i < 7; i++) {
        const int in = abs(i - 3);

        ac_box(c, 33 + in, 22 + i, w - 33 - 2 * in, 1, AC_BLACK);
    }
    hp_mark(c, 38, 22);
    hp_bar(c, 54, 23, w - 59, m->hp, m->maxhp);
    if (m->gender < 2) {
        picture_at(c, m->gender == 0 ? "sex-male" : "sex-female", w - 10, 7);
    }
    if (seal > 0) {
        if (light && m->hp > 0) {
            ac_box(c, 3, 29, 20, 9, 0x212121u);
            ac_box(c, 2, 30, 22, 7, 0x212121u);
        }
        snprintf(t, sizeof t, "status-%d", seal);
        picture_at(c, t, 2, 31);
    } else {
        snprintf(t, sizeof t, ui_tr("Lv.%d"), m->level);
        fx_text(c, 5.0f, 30.0f, t, ink, shadow, UI_FONT_MEDIUM, 3);
    }
    snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
    fx_text(c, (float)(w - 2 - ui_text_w(t, UI_FONT_MEDIUM)), 30.0f, t, ink, shadow, UI_FONT_MEDIUM, 3);
}

void ac_mon_card(EidosUiCtx *c, const UiPageMon *m, const AcMonCard *q)
{
    const float dot = fx_dot(c, q->thirds), over = q->h * AC_LEAN / 2.0f;
    const float l = q->x0 + (q->upright0 ? 0.0f : over) + 5.0f, r = q->x1 - over - 3.0f;
    const float at_x = ac_floor(c, l), at_y = ac_floor(c, q->y + q->h / 2.0f - 26.0f * dot);
    const int w = (int)((r - l) / dot), fine = ac_fine(c);
    AcCard k = { 0 };
    FxSheet s;

    k.x0 = q->x0;
    k.x1 = q->x1;
    k.y = q->y;
    k.h = q->h;
    k.paint = m == NULL ? AC_EMPTY : q->paint;
    k.upright0 = q->upright0;
    k.light = q->light;
    ac_card(c, &k, &ac_paper_menu[q->light ? AC_LOOK_WHITE2 : AC_LOOK_BLACK2]);
    if (m != NULL && fine && !m->egg) {     /* the bar's blade, whose tips are on window pixels: the face is drawn in dots */
        const float a = at_x + 33.0f * dot, b = at_x + (float)w * dot, t = at_y + 22.0f * dot, h = 3.5f * dot;
        const FxPoint p[6] = { { a + h, t }, { b - h, t }, { b, t + h }, { b - h, t + 2.0f * h }, { a + h, t + 2.0f * h }, { a, t + h } };

        fx_poly(c, p, 6, AC_BLACK, AC_BLACK, 255, FX_SOFT);
    }
    if (m != NULL && fx_sheet_begin(c, &s, w + 4, 46)) {
        mon_face(c, m, w, q->light && (q->paint == AC_REST || q->paint == AC_PARTY), q->second, fine);
        fx_sheet_end(c, &s, at_x, at_y, q->thirds, 255);
    }
}

/* ---- an entry ---- */

/* A picture's dot (x, y) right of the leaning line that is at `edge` on the row's middle: on window pixels. */
static void cut_dot(EidosUiCtx *c, int x, int y, float edge, u32 rgb)
{
    const int sub = fx_sub(c);
    int i;

    for (i = 0; i < sub; i++) {
        const float l = (edge + (0.5f - ((float)i + 0.5f) / (float)sub) * AC_LEAN) * (float)sub;
        int a = x * sub;

        if (l > (float)a) {
            a = (int)floorf(l);
            if (a >= (x + 1) * sub) {
                continue;
            }
            fx_put_px(c, a, y * sub + i, rgb, (int)(255.0f * (1.0f - (l - (float)a))));
            a++;
        }
        fx_run_px(c, a, (x + 1) * sub, y * sub + i, rgb, 255);
    }
}

/* The game's picture runs out from under the card's coloured end: its own straight left side is cut to the lean. */
static void entry_icon(EidosUiCtx *c, const UiImage *im, float edge_foot, float mid, float foot)
{
    int x, y, x0 = im->w, y0 = im->h, y1 = 0, top;
    float at = 1e9f;

#define SOLID(x, y) (im->rgba[((y) * im->w + (x)) * 4 + 3] != 0)
#define EDGE(y) (edge_foot + (foot - ((float)(top + (y)) + 0.5f)) * AC_LEAN + 7.0f)
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (SOLID(x, y)) {
                x0 = x < x0 ? x : x0;
                y0 = y < y0 ? y : y0;
                y1 = y;
            }
        }
    }
    top = (int)(mid - (float)(y0 + y1 + 1) / 2.0f + 0.5f);
    for (y = y0; y <= y1; y++) {
        if (x0 < im->w && SOLID(x0, y) && EDGE(y) < at) {
            at = EDGE(y);
        }
    }
    at = (float)(int)at;
    for (y = y0; y <= y1; y++) {
        for (x = x0; x < im->w; x++) {
            const float dot = at + (float)(x - x0);

            if (SOLID(x, y) && dot + (ac_fine(c) ? 1.5f : 0.5f) >= EDGE(y)) {
                const u8 *p = im->rgba + (y * im->w + x) * 4;

                if (ac_fine(c)) {
                    cut_dot(c, (int)dot, top + y, EDGE(y), (u32)p[0] << 16 | (u32)p[1] << 8 | p[2]);
                    continue;
                }
                ac_box(c, (int)dot, top + y, 1, 1, (u32)p[0] << 16 | (u32)p[1] << 8 | p[2]);
            }
        }
    }
#undef EDGE
#undef SOLID
}

static void draw_entry(EidosUiCtx *c, const UiFieldMenu *m, UiFieldMenuEntry *e, float x0, float x1, float y, int upright1, int chosen)
{
    const int look = m->in.look, light = look == AC_LOOK_WHITE2;
    const float mid = y + (float)ROW_H / 2.0f, foot = (float)m->in.h;
    const float room = x1 - x0 - 58.0f - (upright1 ? 0.0f : 8.0f);
    const int thirds = fx_text_w(c, e->label, UI_FONT_LARGE, 4) > room ? 3 : 4;
    AcCard k = { 0 };
    const UiImage *icon;
    char name[32];

    k.x0 = x0;
    k.x1 = x1;
    k.y = y;
    k.h = ROW_H;
    k.tab = TAB_W;
    k.cap = 7.0f;
    k.cap_rgb = k_entry_rgb[e->kind];
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.upright1 = upright1;
    k.light = light;
    k.flash = chosen && m->press_age < 4 ? 255 : 0;
    ac_card(c, &k, &ac_paper_menu[look]);
    snprintf(name, sizeof name, "menu-%s-%d", k_entry_icon[e->kind], chosen ? 3 : 0);
    icon = ac_picture(name);
    icon = icon != NULL ? icon : e->icon;
    if (icon != NULL) {
        entry_icon(c, icon, x0 - (foot - mid) * AC_LEAN, mid + 1.0f, foot);
    }
    ac_text(c, x0 + 50.0f, mid - (thirds == 4 ? 7.0f : 5.0f), e->label, AC_WHITE, light && !chosen, UI_FONT_LARGE, thirds);
    e->spot.r.x = (int)(x0 + (float)ROW_H / 2.0f * AC_LEAN);
    e->spot.r.y = (int)y - RISE;
    e->spot.r.w = (int)(x1 - x0);
    e->spot.r.h = ROW_H;
    e->spot.lean_l = AC_LEAN;
    e->spot.lean_r = upright1 ? 0.0f : AC_LEAN;
}

/* ---- the page ---- */

int ac_band_down(const UiPageIn *in)
{
    if (in->closing != UI_NEVER) {
        const float t = ((float)in->closing + 1.0f) / 6.0f;

        return t < 1.0f ? (int)(t * t * 148.0f) : AC_BAND_GONE;
    }
    if (in->age < 7u) {
        const float t = 1.0f - ((float)in->age + 1.0f) / 8.0f;

        return (int)(t * t * t * 148.0f);
    }
    return 0;
}

void ac_field_menu(EidosUiCtx *c, UiFieldMenu *m)
{
    const int look = m->in.look, light = look == AC_LOOK_WHITE2;
    const int down = ac_band_down(&m->in);
    const float foot = (float)m->in.h, top = foot - (float)BAND_H + (float)RISE;
    const float cut = CUT_X + (float)(m->in.w - 640), dx = (float)(m->in.w - 640);
    const u32 chosen_rgb = m->cur >= 0 && m->cur < m->n ? k_entry_rgb[m->entry[m->cur].kind] : AC_ORANGE;
    AcSheet s = { 0 };
    EidosUiRect saved;
    int i;

    m->by_place = 1;
    m->panel.r.x = 0;
    m->panel.r.y = m->in.h - BAND_H;
    m->panel.r.w = m->in.w;
    m->panel.r.h = BAND_H;
    if (down == AC_BAND_GONE) {
        return;
    }
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);  /* the game darkens the world by a third */
    }
    ui_page_world_foot(m->in.h - BAND_H - TAB_RISE - SHOE_ROOM + down);
    ui_push(c, 0, down - RISE, &saved);
    s.x = -90.0f;
    s.y = top;
    s.foot = m->in.h;
    s.light = light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, &ac_paper);
    s.x = cut;
    s.tab = 92.0f;
    s.paper = 1;
    s.edge = chosen_rgb;
    ac_sheet(c, &s, &ac_paper_menu[look]);
    for (i = 0; i < 6; i++) {
        const float y = top + 9.0f + (float)(i / 2 * ROW_STEP);
        const float e = cut + (foot - y - (float)ROW_H / 2.0f) * AC_LEAN, half = (e - dx - 10.0f) / 2.0f;
        UiPageMon *mon = i < m->n_mon ? &m->mon[i] : NULL;
        const float x0 = i % 2 != 0 ? dx + half + 8.0f : dx + 5.0f, x1 = i % 2 != 0 ? e - 5.0f : dx + half + 4.0f;
        AcMonCard q = { x0, x1, y, (float)ROW_H, i % 2 == 0, light, AC_REST, 3, 0 };

        if (mon != NULL) {
            q.paint = !mon->egg && mon->hp == 0 ? AC_FAINTED : mon->hover ? AC_CHOSEN : AC_REST;
        }
        ac_mon_card(c, mon, &q);
        if (mon != NULL) {
            mon->spot.r.x = (int)(x0 + (float)ROW_H / 2.0f * AC_LEAN);
            mon->spot.r.y = (int)y - RISE;
            mon->spot.r.w = (int)(x1 - x0);
            mon->spot.r.h = ROW_H;
            mon->spot.lean_l = i % 2 == 0 ? 0.0f : AC_LEAN;
            mon->spot.lean_r = AC_LEAN;
        }
    }
    for (i = 0; i < m->n; i++) {
        const int place = m->entry[i].place, right = place % 2;
        const float y = top + 9.0f + (float)(place / 2 * ROW_STEP);
        const float e = cut + (foot - y - (float)ROW_H / 2.0f) * AC_LEAN;

        draw_entry(c, m, &m->entry[i], e + (right ? 171.0f : 11.0f), right ? (float)(m->in.w - 6) : e + 166.0f, y, right, i == m->cur);
    }
    ui_pop(c, 0, down - RISE, &saved);
    ui_push(c, 0, down, &saved);
    ac_hints(c, &m->in, &m->hints, 0, light);
    ui_pop(c, 0, down, &saved);
}
