/*
 * engine/ui/pages/bw_trade.c -- a trade between two players.  Harmonia:
 * the two offers one over the other, the party or a box at the right, and
 * the Pokemon looked at in its place.  Plasma: the two offers on both sides
 * of a leaning line, the party or a row of a box on the band; the Pokemon
 * looked at stands in the partner's half.
 */
#include <stdio.h>
#include <string.h>

#include "bw_parts.h"
#include "../fine.h"
#include "../textbox.h"
#include "../ui_lang.h"

#define PALE   0xF8F8F8u
#define INK    0x404048u
#define INK_SH 0xC8C8D0
#define SHADE  0x101014
#define RED    0xF83030u

static const UiSpot k_nowhere;

static void picture(EidosUiCtx *c, int x, int y, const UiImage *im, int k, int a)
{
    fx_image(c, (float)x, (float)y, im, 3 * k, a, 0, 0);
}

static void spots_clear(UiTradePage *m)
{
    int i;

    for (i = 0; i < UI_TRADE_CELLS; i++) {
        m->cell[i].mon.spot = k_nowhere;
    }
    for (i = 0; i < 2 * UI_TRADE_OFFERS; i++) {
        m->side[i / 3].offer[i % 3].mon.spot = k_nowhere;
    }
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        m->feeling_spot[i] = k_nowhere;
    }
    memset(m->say.ask.spot, 0, sizeof m->say.ask.spot);
    m->box_back = m->box_on = m->row_up = m->row_down = k_nowhere;
}

/* What the game says now, or the page's own words; returns 0 for nothing. */
static int says(EidosUiCtx *c, const UiTradePage *m, int x, int y, int w, int h, u32 ink, u32 accent, s32 shade)
{
    char t[256];
    int i;

    if (m->say.said.text != NULL) {
        for (i = 0; i < m->say.said.lines; i++) {
            (void)ui_letters_said(c, m->say.said.text, i, x, y + ui_max(0, h - 34) / 2 + 17 * i, UI_RAW(ink), UI_RAW(accent), UI_RAW((u32)shade), NULL);
        }
        return 1;
    }
    if (m->say.words != NULL && m->say.words[0] != '\0') {
        /* a wide place: the DS's own line ends are not needed */
        snprintf(t, sizeof t, "%s", m->say.words);
        for (i = 0; w > 606 && t[i] != '\0'; i++) {
            t[i] = t[i] == '\n' ? ' ' : t[i];
        }
        const int lines = ui_clamp(ui_wrap(t, w, UI_FONT_LARGE, NULL, NULL), 1, 2);

        bw_words(c, x, y + ui_max(0, h - 17 * lines) / 2, w, 17, 0, 2, t, ink, shade);
        return 1;
    }
    return 0;
}

/* The side's state as the game prints it, from x or up to it. */
static void state(EidosUiCtx *c, const UiTradeSide *s, int x, int y, int right, u32 ink, s32 shade)
{
    int w = 0;

    if (s->state.text == NULL) {
        return;
    }
    (void)ui_letters_said(NULL, s->state.text, 0, 0, 0, 0, 0, 0, &w);
    (void)ui_letters_said(c, s->state.text, 0, right ? x - w : x, y, UI_RAW(ink), UI_RAW(ink), UI_RAW((u32)shade), NULL);
}

/* A feeling with the middle of its dots at (cx, cy). */
static void feeling(EidosUiCtx *c, const UiImage *im, int cx, int cy, int a)
{
    int x, y, x0 = 99, y0 = 99, x1 = -1, y1 = -1;

    if (im == NULL) {
        return;
    }
    for (y = 0; y < (int)im->h; y++) {
        for (x = 0; x < (int)im->w; x++) {
            if (im->rgba[4 * (y * (int)im->w + x) + 3] != 0) {
                x0 = ui_min(x0, x);
                x1 = ui_max(x1, x);
                y0 = ui_min(y0, y);
                y1 = ui_max(y1, y);
            }
        }
    }
    if (x1 >= 0) {
        picture(c, cx - (x0 + x1 + 1) / 2, cy - (y0 + y1 + 1) / 2, im, 1, a);
    }
}

static const UiImage *moving(const UiPageMon *p, int moves, u32 frame)
{
    return moves && ((frame / 16) & 1) && p->icon2 != NULL ? p->icon2 : p->icon;
}

/* "Terrakion" with its sign; returns the right end. */
static int name_sign(EidosUiCtx *c, const UiPageMon *p, int x, int y, int w, u32 ink, s32 shadow)
{
    const int end = x + ui_min(ui_text_w(p->name, UI_FONT_LARGE), w);

    bw_text_in(c, x, y, w, p->name, ink, shadow, 0);
    if (!p->egg && p->gender < 2) {
        ui_gender(c, end + 3, y, p->gender, UI_FONT_LARGE);
    }
    return end + 14;
}

/* ability, item, nature, first trainer: a label and its word; `lean`: a row begins that much further left. */
static void facts(EidosUiCtx *c, const UiTradeLook *l, int x, int y, int right, int step, int lean, u32 label, u32 ink, s32 shade)
{
    const char *const what[4] = { ui_tr("Ability"), ui_tr("Item"), ui_tr("Nature"), ui_tr("OT") };
    const char *const word[4] = { l->ability, l->item, l->nature, l->ot };
    int i, w = 0;

    for (i = 0; i < 4; i++) {
        w = ui_max(w, ui_text_w(what[i], UI_FONT_SMALL));
    }
    for (i = 0; i < 4; i++) {
        const int at = x - lean * i;

        bw_text_small(c, at, y + step * i + 3, w, what[i], label, -1, 0);
        bw_text_in(c, at + w + 8, y + step * i, right - at - w - 8, word[i], ink, shade, 0);
    }
}

/* The six numbers, three in a row. */
static void stats(EidosUiCtx *c, const UiTradeLook *l, int x, int y, int right, int step, int lean, u32 label, u32 ink, s32 shade)
{
    char n[12];
    int i;

    if (l->stat[0] == UI_NO_VALUE) {
        return;
    }
    for (i = 0; i < UI_TRADE_STATS; i++) {
        const int from = x - lean * (i / 3), w = (right - from + 10) / 3, at = from + w * (i % 3), ty = y + step * (i / 3);

        snprintf(n, sizeof n, "%d", l->stat[i]);
        bw_text_right(c, at + w - 10, ty, n, ink, shade);
        bw_text_small(c, at, ty + 3, w - 14 - ui_text_w(n, UI_FONT_LARGE), l->stat_name[i], label, -1, 0);
    }
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

static void hexagon(EidosUiCtx *c, int x, int y, int w, int h, int p, u32 rim, u32 in)
{
    harmonia_point_box(c, x, y, w, h, p, 0, rim, rim, 255);
    harmonia_point_box(c, x, y, w, h, p, 1, in, in, 255);
}

static void h_offers(EidosUiCtx *c, UiTradePage *m, int left, int top)
{
    int i, j;
    char t[8];

    for (j = 0; j < 2; j++) {
        UiTradeSide *s = &m->side[j];
        const int x0 = left + 6, y = top + 8 + 130 * j, end = x0 + 382;
        const int who = end - ui_min(ui_text_w(s->who, UI_FONT_LARGE), 90);

        bw_box(c, x0, y, 392, 124, 0x202024u, 255);
        bw_box(c, x0 + 1, y + 1, 390, 122, j ? 0xC86060u : 0x5890D8u, 255);
        bw_box(c, x0 + 1, y + 1, 390, 20, j ? 0x903838u : 0x305CA0u, 255);
        bw_text_in(c, x0 + 10, y + 4, 150, s->label, PALE, 0x202024, 0);
        bw_text_in(c, who, y + 4, 90, s->who, PALE, 0x202024, 0);
        state(c, s, x0 + 170, y + 3, 0, PALE, 0x202024);
        feeling(c, s->feeling >= 0 ? m->feeling[s->feeling] : NULL, who - 16, y + 11, 255);
        for (i = 0; i < UI_TRADE_OFFERS; i++) {
            UiTradeOffer *o = &s->offer[i];
            const int x = left + 16 + 127 * i, lit = m->cur_offer == 3 * j + i || (m->step == UI_TRADE_DEAL && m->deal[j] == i);

            hexagon(c, x, y + 26, 118, 92, 18, lit ? RED : 0xB0B0B8u, 0xF4F4F8u);
            if (lit) {
                harmonia_point_box(c, x, y + 26, 118, 92, 18, 2, RED, RED, 255);
                harmonia_point_box(c, x, y + 26, 118, 92, 18, 3, 0xF4F4F8u, 0xF4F4F8u, 255);
            }
            snprintf(t, sizeof t, "%d", i + 1);
            bw_text(c, x + 20, y + 30, t, 0x909098u, INK_SH);
            if (o->there) {
                const UiImage *ic = moving(&o->mon, lit, m->in.frame);

                if (ic != NULL) {
                    ui_image(c, x + 59 - (int)ic->w, y + 22, ic, 2);
                }
                bw_text_in(c, x + 10, y + 98, 98, o->mon.name, INK, INK_SH, 1);
                o->mon.spot = bw_spot(x, y + 26, 118, 92);
            }
        }
    }
}

static void h_head(EidosUiCtx *c, int x, int y, int h)
{
    harmonia_paper_window(c, x, y, 226, h);
    bw_box(c, x + 2, y + 4, 222, 22, 0xDCDCE2u, 255);
}

static void h_box(EidosUiCtx *c, UiTradePage *m, int x, int y)
{
    const int party = m->n <= 6;
    int i;

    h_head(c, x, y, 212);
    bw_arrow(c, x + 12, y + 10, -1, INK);
    bw_arrow(c, x + 208, y + 10, 1, INK);
    bw_text_in(c, x + 28, y + 7, 170, m->box_name, INK, INK_SH, 1);
    m->box_back = bw_spot(x, y, 60, 28);
    m->box_on = bw_spot(x + 166, y, 60, 28);
    m->across = party ? 3 : 6;
    for (i = 0; i < m->n; i++) {
        UiTradeCell *cell = &m->cell[i];
        const int lit = i == m->cur && m->feeling_cur < 0 && !m->feeling_off;
        const UiImage *ic = moving(&cell->mon, lit, m->cur_age);
        const u32 rim = lit ? RED : 0xB0B0B8u, in = cell->offered ? 0xD8E4F4u : 0xFAFAFAu;
        const int cx = party ? x + 8 + 72 * (i % 3) : x + 6 + 36 * (i % 6), cy = party ? y + 34 + 88 * (i / 3) : y + 30 + 36 * (i / 6);

        if (party) {
            hexagon(c, cx, cy, 66, 80, 14, rim, in);
        } else {
            hexagon(c, cx, cy, 34, 34, 8, rim, in);
        }
        if (cell->there) {
            if (ic != NULL) {
                picture(c, party ? cx + 33 - (int)ic->w : cx + 1, party ? cy + 4 : cy - 2, ic, party ? 2 : 1, cell->offered ? 90 : 255);
            }
            cell->mon.spot = party ? bw_spot(cx, cy, 66, 80) : bw_spot(cx, cy, 36, 36);
        }
    }
}

static void h_look(EidosUiCtx *c, const UiTradePage *m, int x, int y)
{
    const UiTradeLook *l = &m->look;
    char t[32];
    int i;

    h_head(c, x, y, 212);
    if (!l->there) {
        return;
    }
    (void)name_sign(c, &l->mon, x + 10, y + 7, 90, INK, INK_SH);
    if (l->mon.egg) {
        if (l->mon.icon != NULL) {
            ui_image(c, x + 113 - (int)l->mon.icon->w, y + 74, l->mon.icon, 2);
        }
        return;
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), l->mon.level);
    bw_text_right(c, x + 216, y + 7, t, INK, INK_SH);
    if (l->front != NULL) {
        ui_image(c, x + 52 - (int)l->front->w / 2, y + 122 - (int)l->front->h, l->front, 1);
    }
    ui_type_tag(c, x + 106, y + 32, 46, l->type1);
    if (l->type2 != UI_NO_VALUE) {
        ui_type_tag(c, x + 156, y + 32, 46, l->type2);
    }
    facts(c, l, x + 106, y + 48, x + 218, 18, 0, 0x707078u, INK, INK_SH);
    stats(c, l, x + 10, y + 125, x + 216, 16, 0, 0x707078u, INK, INK_SH);
    for (i = 0; i < 4; i++) {
        const UiPageMove *v = &l->move[i];
        const int px = x + 8 + 106 * (i & 1), py = y + 160 + 24 * (i >> 1);

        bw_box(c, px, py, 103, 22, 0xB0B0B8u, 255);
        bw_box(c, px + 1, py + 1, 101, 20, 0xE4E4EAu, 255);
        if (v->there) {
            snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
            bw_box(c, px + 1, py + 1, 4, 20, ui_type_color(v->type), 255);
            bw_text_in(c, px + 9, py + ui_text_y(22, UI_FONT_LARGE), 90 - ui_text_w(t, UI_FONT_SMALL), v->name, INK, INK_SH, 0);
            bw_text_small(c, px + 100 - ui_text_w(t, UI_FONT_SMALL), py + ui_text_y(22, UI_FONT_SMALL), 40, t, 0x707078u, -1, 0);
        }
    }
}

static void h_feelings(EidosUiCtx *c, UiTradePage *m, int x, int y)
{
    int i;

    harmonia_paper_window(c, x, y, 226, 42);
    bw_text_in(c, x + 8, y + 14, 48, m->feeling_short, 0x707078u, INK_SH, 0);
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        const int px = x + 58 + 41 * i, lit = i == m->feeling_cur;

        harmonia_oct(c, px, y + 7, 38, 30, 6, 0, lit ? RED : 0x505058u, lit ? RED : 0x505058u, 255);
        harmonia_oct(c, px, y + 7, 38, 30, 6, lit ? 2 : 1, 0xFFFFFFu, 0xE0E0E8u, 255);
        feeling(c, m->feeling[i], px + 18, y + 21, m->feeling_off ? 90 : 255);
        m->feeling_spot[i] = m->feeling_off ? k_nowhere : bw_spot(px, y + 5, 41, 34);
    }
}

void harmonia_trade(EidosUiCtx *c, UiTradePage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l + ui_max(0, m->in.w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int top = ui_max(0, foot - 343) / 2, ask = m->say.ask.n;
    int i;

    spots_clear(m);
    m->offers_across = 3;
    bw_box(c, 0, 0, m->in.w, foot, 0x8E8E92u, 255);
    for (i = 0; i < foot; i += 3) {
        bw_box(c, 0, i, m->in.w, 1, 0x9E9EA2u, 255);
    }
    for (i = 0; i < m->in.w; i += 3) {
        bw_box(c, i, 0, 1, foot, 0x9E9EA2u, 255);
    }
    h_offers(c, m, left, top);
    if (m->step == UI_TRADE_OFFER || !m->look.there) {
        h_box(c, m, left + 408, top + 4);
    } else {
        h_look(c, m, left + 408, top + 4);
    }
    if (ask > 0) {
        /* the answers stand where the feelings were: none can be sent now */
        const int step = 37, y = top + 224 + (112 - step * ask + 5) / 2;

        for (i = 0; i < ask && i < 3; i++) {
            harmonia_plate(c, left + 410, y + step * i, 222, 32, m->say.ask.label[i], i == m->say.ask.cur, i == ask - 1, &m->say.ask.spot[i]);
        }
    } else {
        h_feelings(c, m, left + 408, top + 224);
    }
    harmonia_white_window(c, left + 6, top + 276, ask > 0 ? 392 : 628, 60);
    (void)says(c, m, left + 18, top + 276, ask > 0 ? 370 : 606, 60, 0x484850u, 0x2040E0u, INK_SH);
    m->say.top = m->in.h;
    m->panel = bw_spot(0, 0, m->in.w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

#define BAND_H  93
#define PLATE_H 170
#define PLATE_W 80
#define GREY    0x8C8C94u

static const u32 k_hue[2] = { 0x2868C8u, 0xC03848u };

/* The front picture with its middle at xm and its foot on yb, moved so that nothing of it comes nearer than six dots to
 * the white line, whose left edge is `line` on row `high` and half a dot further a row. */
static void p_mon(EidosUiCtx *c, const UiTradeOffer *o, int side, int xm, int yb, int line, int high)
{
    const UiImage *f = o->front;
    int x, y, k = 1, px, py, d = 0;

    if (f == NULL) {
        f = o->mon.icon;
        k = 2;
    }
    if (f == NULL) {
        return;
    }
    px = xm - (int)f->w * k / 2;
    py = yb - (int)f->h * k;
    for (y = 0; y < (int)f->h; y++) {
        for (x = 0; x < (int)f->w; x++) {
            if (f->rgba[4 * (y * (int)f->w + x) + 3] != 0) {
                const int l = line + (high - (py + k * y)) / 2, out = side ? l + 10 - (px + k * x) : px + k * x - (l - 6);

                d = ui_max(d, out);
            }
        }
    }
    ui_image(c, px + (side ? d : -d), py, f, k);
}

static void p_offers(EidosUiCtx *c, UiTradePage *m, int line, int high, int yb, int sides)
{
    const int at = line + (high - yb) / 2, pick = m->step == UI_TRADE_PICK || m->step == UI_TRADE_DEAL;
    int i, j;
    char t[8];

    for (j = 0; j < sides; j++) {
        for (i = 0; i < UI_TRADE_OFFERS; i++) {
            UiTradeOffer *o = &m->side[j].offer[i];
            const u32 hue = k_hue[j];
            const int x = j ? at + 16 + (PLATE_W + 6) * i : at - 12 - PLATE_W - (PLATE_W + 6) * (2 - i), y = yb - PLATE_H;
            const int s = o->there && (m->step == UI_TRADE_DEAL ? m->deal[j] == i : pick ? m->cur_offer == 3 * j + i : j == 0);

            plasma_lean(c, x, y, PLATE_W, PLATE_H, s ? 0x141414u : 0, s ? 0x141414u : 0, s ? 255 : o->there ? 110 : 60);
            if (s) {
                plasma_lean(c, x + 1, y + 1, PLATE_W - 2, PLATE_H - 2, 0xFFFFFFu, 0xDCDEE8u, 255);
                plasma_lean(c, x + 1, y + 1, 5, PLATE_H - 2, rx_mix(hue, 0xFFFFFFu, 40, 100), hue, 255);
            } else {
                plasma_lean(c, x, y, o->there ? 4 : 2, PLATE_H, rx_mix(hue, 0xFFFFFFu, o->there ? 30 : 10, 100), hue, o->there ? 255 : 140);
            }
            if (o->there) {
                bw_text_in(c, x + 14, yb - 19, PLATE_W - 14, o->mon.name, s ? RX_INK : PALE, s ? (s32)RX_INK_SH : SHADE, 0);
                o->mon.spot = bw_spot(x + LEAN(PLATE_H), y, PLATE_W, PLATE_H);
                o->mon.spot.lean_l = o->mon.spot.lean_r = 0.5f;
            } else {
                snprintf(t, sizeof t, "%d", i + 1);
                bw_text_in(c, x + PLATE_H / 4, yb - PLATE_H / 2 - 9, PLATE_W, t, rx_mix(hue, 0xFFFFFFu, 55, 100), SHADE, 1);
            }
        }
    }
    for (j = 0; j < sides; j++) {
        for (i = 0; i < UI_TRADE_OFFERS; i++) {
            const int x = j ? at + 16 + (PLATE_W + 6) * i : at - 12 - PLATE_W - (PLATE_W + 6) * (2 - i);

            if (m->side[j].offer[i].there) {
                p_mon(c, &m->side[j].offer[i], j, x + PLATE_W / 2 + 34, yb - 28, line, high);
            }
        }
    }
}

/* A move on its leaning plate, h high. */
static void p_move(EidosUiCtx *c, const UiPageMove *v, int x, int y, int w, int h)
{
    char n[24];
    int pp;

    plasma_chip(c, x, y, w, h, v->there ? ui_type_color(v->type) : 0x606068u, 0, v->there ? 255 : 120);
    if (v->there) {
        snprintf(n, sizeof n, "%d/%d", v->pp, v->maxpp);
        pp = ui_text_w(n, UI_FONT_SMALL);
        bw_text_in(c, x + LEAN(h) + 10, y + ui_text_y(h, UI_FONT_LARGE), w - LEAN(h) - 14 - pp, v->name, PALE, SHADE, 0);
        bw_text_small(c, x + w - pp, y + ui_text_y(h, UI_FONT_SMALL), pp + 2, n, 0xC8C8D0u, -1, 0);
    }
}

/* The Pokemon looked at, in the partner's half: its rows follow the line. */
static void p_look(EidosUiCtx *c, const UiTradeLook *l, int line, int high, int right, int dy)
{
#define EDGE(y) (line + 18 + (high - (y)) / 2)
    const int y0 = 8 + dy;
    char t[24];
    int i;

    if (!l->there) {
        return;
    }
    (void)name_sign(c, &l->mon, EDGE(y0 + 14), y0, 120, 0xFFFFFFu, SHADE);
    if (l->mon.egg) {
        if (l->mon.icon != NULL) {
            ui_image(c, (EDGE(y0 + 120) + right) / 2 - (int)l->mon.icon->w, y0 + 70, l->mon.icon, 2);
        }
        return;
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), l->mon.level);
    bw_text_right(c, right, y0, t, RX_ACCENT, SHADE);
    ui_type_tag(c, EDGE(y0 + 32), y0 + 20, 46, l->type1);
    if (l->type2 != UI_NO_VALUE) {
        ui_type_tag(c, EDGE(y0 + 32) + 50, y0 + 20, 46, l->type2);
    }
    if (l->front != NULL) {
        ui_image(c, right - 44 - (int)l->front->w / 2, y0 + 118 - (int)l->front->h, l->front, 1);
    }
    facts(c, l, EDGE(y0 + 52), y0 + 38, right - 84, 18, 9, 0xE0A0A8u, PALE, SHADE);
    stats(c, l, EDGE(y0 + 134), y0 + 120, right, 17, 8, 0xE0A0A8u, 0xFFFFFFu, SHADE);
    for (i = 0; i < 4; i++) {
        const int h = 28, y = y0 + 164 + 34 * (i >> 1), x = line + 14 + (high - y - h) / 2, w = (right - 14 - x - 6) / 2;

        p_move(c, &l->move[i], x + (w + 6) * (i & 1), y, w, h);
    }
#undef EDGE
}

/* The same on the band, while the offers can be chosen among. */
static void p_band_look(EidosUiCtx *c, const UiTradeLook *l, int left, int y)
{
    char t[24];
    int i, x;

    if (!l->there) {
        return;
    }
    x = name_sign(c, &l->mon, left + 14, y, 76, 0xFFFFFFu, SHADE);
    if (l->mon.egg) {
        return;
    }
    snprintf(t, sizeof t, "%s%d", ui_tr("Lv."), l->mon.level);
    x = bw_text(c, x + 6, y, t, RX_ACCENT, SHADE) + 10;
    ui_type_tag(c, x, y + 2, 46, l->type1);
    x += 50;
    if (l->type2 != UI_NO_VALUE) {
        ui_type_tag(c, x, y + 2, 46, l->type2);
        x += 50;
    }
    {
        const char *const word[4] = { l->ability, l->item, l->nature, l->ot };
        const char *const what[4] = { "", "", "", ui_tr("OT") };
        const int w = (left + 636 - ui_max(x + 6, left + 262)) / 4;

        x = ui_max(x + 6, left + 262);
        for (i = 0; i < 4; i++) {
            const int lw = what[i][0] != '\0' ? ui_text_w(what[i], UI_FONT_SMALL) + 6 : 0;

            bw_box(c, x + w * i, y + 3, 1, 10, 0x70707Au, 255);
            bw_text_small(c, x + w * i + 6, y + 3, lw + 1, what[i], 0xA8A8B0u, -1, 0);
            bw_text_in(c, x + w * i + 6 + lw, y, w - 10 - lw, word[i], PALE, SHADE, 0);
        }
    }
    if (l->stat[0] != UI_NO_VALUE) {
        for (i = 0; i < UI_TRADE_STATS; i++) {
            const int at = left + 14 + 103 * i;

            snprintf(t, sizeof t, "%d", l->stat[i]);
            bw_text_small(c, at, y + 20, 60, l->stat_name[i], 0xA8A8B0u, -1, 0);
            bw_text(c, at + ui_min(ui_text_w(l->stat_name[i], UI_FONT_SMALL), 60) + 6, y + 17, t, 0xFFFFFFu, SHADE);
        }
    }
    for (i = 0; i < 4; i++) {
        p_move(c, &l->move[i], left + 8 + 156 * i, y + 36, 146, 24);
    }
}

/* A small arrow up or down, its tip at the middle x. */
static void p_step(EidosUiCtx *c, int x, int y, int down)
{
    int k;

    for (k = 0; k < 5; k++) {
        bw_box(c, x - k, down ? y + 4 - k : y + k, 2 * k + 1, 1, 0xFFFFFFu, 255);
    }
}

/* The party or one row of a box, and the feelings. */
static void p_strip(EidosUiCtx *c, UiTradePage *m, int left, int y)
{
    const int rows = m->n > 6, first = rows ? ui_max(m->cur, 0) / 6 * 6 : 0;
    char t[32];
    int i;

    bw_arrow(c, left + 14, y + 18, -1, 0xFFFFFFu);
    bw_arrow(c, left + 70, y + 18, 1, 0xFFFFFFu);
    bw_text_in(c, left + 26, y + 12, 40, m->box_name, 0xFFFFFFu, SHADE, 0);
    m->box_back = bw_spot(left + 4, y + 8, 38, 28);
    m->box_on = bw_spot(left + 42, y + 8, 42, 28);
    if (rows) {
        p_step(c, left + 30, y + 2, 0);
        p_step(c, left + 30, y + 35, 1);
        snprintf(t, sizeof t, "%d/%d", first / 6 + 1, (m->n + 5) / 6);
        bw_text_small(c, left + 44, y + 32, 30, t, 0xA8A8B0u, -1, 0);
        m->row_up = bw_spot(left + 14, y - 6, 34, 14);
        m->row_down = bw_spot(left + 14, y + 29, 30, 17);
    }
    for (i = 0; i < 6 && first + i < m->n; i++) {
        UiTradeCell *cell = &m->cell[first + i];
        const int x = left + 90 + 58 * i, lit = first + i == m->cur && m->feeling_cur < 0;
        const UiImage *ic = moving(&cell->mon, lit, m->cur_age);

        plasma_chip(c, x, y, 50, 40, k_hue[0], lit, 255);
        if (cell->there) {
            if (ic != NULL) {
                picture(c, x + 20, y + 1, ic, 1, cell->offered ? 90 : 255);
            }
            cell->mon.spot = bw_spot(x + LEAN(40), y, 50, 40);
            cell->mon.spot.lean_l = cell->mon.spot.lean_r = 0.5f;
        }
    }
    for (i = 0; i < UI_TRADE_FEELINGS; i++) {
        const int x = left + 438 + 46 * i;

        plasma_chip(c, x, y, 38, 40, GREY, i == m->feeling_cur, 255);
        feeling(c, m->feeling[i], x + 31, y + 20, m->feeling_off ? 90 : 255);
        if (!m->feeling_off) {
            m->feeling_spot[i] = bw_spot(x + LEAN(40), y, 38, 40);
            m->feeling_spot[i].lean_l = m->feeling_spot[i].lean_r = 0.5f;
        }
    }
}

void plasma_trade(EidosUiCtx *c, UiTradePage *m)
{
    const int foot = bw_foot(c, &m->in), left = m->in.safe_l + ui_max(0, m->in.w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int high = foot - BAND_H, up = high - 250, line = left + 256 - up * 3 / 16, w = m->in.w, right = left + 628;
    const int looks = m->step == UI_TRADE_LOOK && m->look.there, ask = m->say.ask.n;
    int i;

    spots_clear(m);
    m->across = 6;
    m->offers_across = 6;
    for (i = 0; i < 2; i++) {
        const int x0 = i ? line + 1 : 0, x1 = i ? w : line + 1;

        rx_slab(c, 0, high, (i ? line + 1 + high / 2 : 0) * FP, x0 * FP, (i ? w : x1 + high / 2) * FP, x1 * FP, 0, high, 0, 0,
                rx_mix(k_hue[i], 0x101014u, 60, 100), rx_mix(k_hue[i], 0x101014u, 28, 100), 255);
    }
    plasma_lean(c, line, 0, 4, high, 0xFFFFFFu, 0xFFFFFFu, 255);
    for (i = 0; i < (looks ? 1 : 2); i++) {
        const UiTradeSide *s = &m->side[i];
        const int ww = ui_text_w(s->who, UI_FONT_LARGE);

        if (i == 0) {
            bw_text(c, left + 14, 8, s->label, 0xFFFFFFu, SHADE);
            bw_text(c, left + 14, 24, s->who, 0xA8C8F8u, SHADE);
        } else {
            bw_text_right(c, right, 8, s->label, 0xFFFFFFu, SHADE);
            bw_text_right(c, right, 24, s->who, 0xF8B8C0u, SHADE);
        }
        state(c, s, i ? right : left + 14, 39, i, PALE, SHADE);
        feeling(c, s->feeling >= 0 ? m->feeling[s->feeling] : NULL, i ? right - ww - 16 : left + 14 + ww + 16, 32, 255);
    }
    p_offers(c, m, line, high, 226 + up / 2, looks ? 1 : 2);
    if (looks) {
        p_look(c, &m->look, line, high, right, up / 2);
    }
    plasma_band(c, 0, high, w, BAND_H, 255);
    if (ask > 0) {
        (void)says(c, m, left + 14, high + 8, 612, 30, PALE, RX_ACCENT, SHADE);
        for (i = 0; i < ask && i < 3; i++) {
            plasma_key_plate(c, left + 514 - 114 * (ask - 1 - i), high + 38, 104, 36, m->say.ask.label[i], k_hue[0], i == m->say.ask.cur, &m->say.ask.spot[i]);
        }
    } else if (m->step == UI_TRADE_OFFER && !m->feeling_off) {
        (void)says(c, m, left + 14, high + 1, 612, 30, PALE, RX_ACCENT, SHADE);
        p_strip(c, m, left, high + 36);
    } else if (m->step == UI_TRADE_PICK && m->look.there) {
        p_band_look(c, &m->look, left, high + 10);
    } else {
        (void)says(c, m, left + 14, high + 8, 612, 30, PALE, RX_ACCENT, SHADE);
    }
    m->say.top = high;
    m->panel = bw_spot(0, 0, w, foot);
    ui_theme_pages()->hints(c, &m->in, &m->hints, k_hue[0]);
}
