/*
 * engine/ui/pages/bw_gift.c -- Mystery Gift and its Card Album.  Harmonia:
 * the DS's cyan ground with the newest card and the menu beside it, the
 * album's twelve places with the chosen card in full.  Plasma: the cards as
 * leaning strips, the newest one's stands open; the album is two rows of
 * them.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bw_parts.h"
#include "../fine.h"
#include "../assets.h"
#include "../ui_lang.h"

#define GIFT_PATH "a/0/3/4"     /* UI_ARC_GIFT */
#define CARD_W    254
#define CARD_H    188
#define PLACE_W   117
#define PLACE_H   61
#define RING      31
#define CURSOR_X  7             /* the cursor's cell stands so far out from the place */
#define CURSOR_Y  6
#define PINK      0xF82890u
#define PALE      0xF8F8F8u
#define INK       0x5A525Au
#define INK_S     0xA8B0B0
#define DARK      0x101C20
#define SHADE     0x101014
#define TEAL      0x109CA8u
#define BAND      103

enum { ART_PLACE, ART_PLACES = 7, ART_EMPTY = 6 };  /* a place by its kind, then the same not picked up; the empty one */

static const UiSpot k_nowhere;
static UiImage g_card[6], g_place[ART_PLACES], g_cursor, g_ring, g_ground;
static u32 g_generation;

static void drop(UiImage *im)
{
    free((void *)im->rgba);
    memset(im, 0, sizeof *im);
}

static UiImage sheet(int w, int h)
{
    UiImage o = { w, h, (const u8 *)calloc((size_t)w * (size_t)h, 4) };

    return o;
}

/* Lays w x h dots of `from`, from (sx, sy) on, over `to` at (x, y). */
static void lay(UiImage *to, int x, int y, const UiImage *from, int sx, int sy, int w, int h)
{
    int i, j;

    for (j = 0; to->rgba != NULL && from->rgba != NULL && j < h; j++) {
        for (i = 0; i < w; i++) {
            const u8 *q = from->rgba + 4 * (size_t)((sy + j) * from->w + sx + i);

            if (sx + i < from->w && sy + j < from->h && x + i < to->w && y + j < to->h && q[3] != 0) {
                memcpy((u8 *)to->rgba + 4 * (size_t)((y + j) * to->w + x + i), q, 4);
            }
        }
    }
}

/* What stands outside the place's own light edge is clear. */
static void cut_outside(UiImage *im)
{
    int x, y, d;

    for (y = 0; im->rgba != NULL && y < im->h; y++) {
        for (d = 0; d < 2; d++) {
            for (x = 0; x < im->w; x++) {
                u8 *q = (u8 *)im->rgba + 4 * (size_t)(y * im->w + (d ? im->w - 1 - x : x));

                if (q[0] >= 100 || q[1] >= 100 || q[2] >= 100) {
                    break;
                }
                q[3] = 0;
            }
        }
    }
}

static int kind_of(const UiGiftCard *k)
{
    return ui_clamp(k->kind - 1, 0, 2);
}

/* The game's pictures of one card: its big sheet over the album's own ground. */
static const UiImage *card_art(int kind, int picked)
{
    const int row = kind + (picked ? 3 : 0);

    if (g_generation != eidos_ui_data_generation()) {
        int i;

        g_generation = eidos_ui_data_generation();
        for (i = 0; i < 6; i++) {
            drop(&g_card[i]);
        }
        for (i = 0; i < ART_PLACES; i++) {
            drop(&g_place[i]);
        }
        drop(&g_cursor);
        drop(&g_ring);
        drop(&g_ground);
    }
    if (g_card[row].rgba == NULL) {
        UiImage ground = ui_arc_screen(UI_ARC_GIFT, 10, 18, 1, 256, 192), face = ui_arc_screen_row(UI_ARC_GIFT, 13, 26, 4, 256, 192, row);

        g_card[row] = sheet(CARD_W, CARD_H);
        lay(&g_card[row], 0, 0, &ground, 1, 1, CARD_W, CARD_H);
        lay(&g_card[row], 0, 0, &face, 1, 1, CARD_W, CARD_H);
        drop(&ground);
        drop(&face);
    }
    return &g_card[row];
}

/* The album's twelve frames and the DS's own cursor round one of them. */
static void places_art(void)
{
    UiImage page;
    const UiImage *t;
    int i;

    (void)card_art(0, 1);               /* (another game's data: all of it is read again) */
    if (g_place[0].rgba != NULL) {
        return;
    }
    page = ui_arc_screen(UI_ARC_GIFT, 10, 17, 1, 256, 192);
    for (i = 0; i < ART_PLACES; i++) {
        t = ui_member_tiles(GIFT_PATH, 10, 1, i == ART_EMPTY ? 3u : (u32)(i % 3 + (i < 3 ? 0 : 5)), i == ART_EMPTY ? 0x180u : 0x40u, 32, 7);

        g_place[i] = sheet(PLACE_W, PLACE_H);
        lay(&g_place[i], 0, 0, &page, 7, 30, PLACE_W, PLACE_H);
        if (t != NULL) {
            lay(&g_place[i], 17, 2, t, 0, 0, 96, 56);
        }
        ui_picture_free(t);
        cut_outside(&g_place[i]);
    }
    drop(&page);
    t = ui_member_cell(GIFT_PATH, 9, 0, 32, 2, 0);
    if (t != NULL) {
        g_cursor = sheet(t->w, t->h);
        lay(&g_cursor, 0, 0, t, 0, 0, t->w, t->h);
        ui_picture_free(t);
    }
}

/* The mark at a card's head alone. */
static const UiImage *ring_art(void)
{
    const UiImage *k = card_art(0, 1);
    size_t i;

    if (g_ring.rgba == NULL && k->rgba != NULL) {
        g_ring = sheet(RING, RING);
        lay(&g_ring, 0, 0, k, 10, 7, RING, RING);
        for (i = 0; g_ring.rgba != NULL && i < RING * RING; i++) {
            if (g_ring.rgba[4 * i] < 200) {
                ((u8 *)g_ring.rgba)[4 * i + 3] = 0;
            }
        }
    }
    return &g_ring;
}

static void picture(EidosUiCtx *c, int x, int y, const UiImage *im, int k, int a)
{
    if (im != NULL && im->rgba != NULL) {
        fx_image(c, (float)x, (float)y, im, 3 * k, a, 0, 0);
    }
}

/* What a card brings, its middle at (x, y). */
static void gift_icon(EidosUiCtx *c, const UiGiftCard *k, int x, int y, int size, int a)
{
    if (k->icon != NULL) {
        picture(c, x - k->icon->w * size / 2, y - k->icon->h * size / 2, k->icon, size, a);
    }
}

/* The mark of words that wait: down (Harmonia), to the right (Plasma). */
static void more_mark(EidosUiCtx *c, int x, int y, int right, u32 rgb)
{
    int i;

    for (i = 0; i < 5; i++) {
        if (right) {
            bw_box(c, x + i, y + i, 1, 11 - 2 * i, rgb, 255);
        } else {
            bw_box(c, x + i, y + i, 11 - 2 * i, 1, rgb, 255);
        }
    }
}

/* Three dots that come one after the other while something goes on. */
static void busy_dots(EidosUiCtx *c, int x, int y, u32 age, u32 rgb)
{
    int i;

    for (i = 0; i < 3; i++) {
        bw_box(c, x + 9 * i, y, 5, 5, rgb, (int)(age / 16u % 4u) > i ? 255 : 70);
    }
}

static void gift_spots_clear(UiGiftPage *m)
{
    int i;

    for (i = 0; i < UI_GIFT_ROWS; i++) {
        m->row[i].spot = k_nowhere;
    }
    memset(m->say.ask.spot, 0, sizeof m->say.ask.spot);
    m->say.ask.up = m->say.ask.down = m->say.ask.panel = k_nowhere;
}

static void album_spots_clear(UiAlbumPage *m)
{
    memset(m->spot, 0, sizeof m->spot);
    memset(m->say.ask.spot, 0, sizeof m->say.ask.spot);
    m->say.ask.up = m->say.ask.down = m->say.ask.panel = m->back_spot = k_nowhere;
}

/* ---------------------------------------------------------------- */
/* Harmonia                                                          */
/* ---------------------------------------------------------------- */

/* The DS's Wonder Card at its own size; words: what stands on its paper, NULL: its message. */
static void h_card(EidosUiCtx *c, int x, int y, const UiGiftCard *k, const char *card_label, const char *date_label, const char *words)
{
    int j;

    picture(c, x, y, card_art(kind_of(k), k->there && k->picked), 1, 255);
    bw_text_in(c, x + 46, y + 17, 110, card_label, PALE, 0xA0A0B0, 0);
    if (!k->there) {
        bw_words(c, x + 17, y + 71, 220, 16, 0, 5, words, INK, INK_S);
        return;
    }
    if (k->egg) {
        for (j = 0; j < 28; j++) {
            int h = 0;

            while ((h + 1) * (h + 1) + (j - 14) * (j - 14) <= 196) {
                h++;
            }
            bw_box(c, x + 182 - h, y + 100 + j, 2 * h, 1, 0x9CBDBDu, 255);
        }
    } else if (k->front != NULL) {
        bw_shape(c, x + 182 - k->front->w / 2, y + 148 - k->front->h, k->front, 0x9CBDBDu, 255);
    }
    bw_text_in(c, x + 17, y + 47, 220, k->title, INK, INK_S, 0);
    bw_words(c, x + 17, y + 71, 220, 16, 0, 5, words != NULL ? words : k->message, INK, INK_S);
    gift_icon(c, k, x + 215, y + 20, 1, 255);
    if (k->date[0] != '\0') {
        bw_text_in(c, x + 34, y + 160, 100, date_label, PALE, 0xA0A0B0, 0);
        bw_text_right(c, x + 226, y + 160, k->date, PALE, 0xA0A0B0);
    }
}

static void h_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit, int off, UiSpot *spot)
{
    harmonia_oct(c, x, y, w, h, 7, 0, lit ? 0x801858u : 0x14383Eu, lit ? 0x801858u : 0x14383Eu, 255);
    harmonia_oct(c, x, y, w, h, 7, 1, lit ? 0xF858B8u : 0xA8E8E8u, lit ? 0xF858B8u : 0xA8E8E8u, off ? 120 : 255);
    harmonia_oct(c, x, y, w, h, 7, 2, lit ? 0xF8A8D8u : 0x6CA0A4u, lit ? 0xF8A8D8u : 0x6CA0A4u, off ? 120 : 255);
    harmonia_oct(c, x, y, w, h, 7, 3, 0x7C9494u, 0x5C8488u, 255);
    if (off) {
        harmonia_oct(c, x, y, w, h, 7, 3, 0x2C5054u, 0x2C5054u, 150);
    }
    bw_text_in(c, x + 12, y + ui_text_y(h, UI_FONT_LARGE), w - 24, label, off ? 0x9CB4B4u : PALE, 0x303C40, 0);
    if (!off) {
        *spot = bw_spot(x, y, w, h);
    }
}

static void h_cyan(EidosUiCtx *c, int left, int w, int foot)
{
    EidosUiRect was;
    int x, y;

    (void)card_art(0, 1);
    if (g_ground.rgba == NULL) {
        g_ground = ui_arc_screen(UI_ARC_GIFT, 15, 31, 6, 256, 192);
    }
    bw_box(c, 0, 0, w, foot, 0x18C8D8u, 255);
    ui_push(c, 0, 0, &was);
    ui_clip(c, 0, 0, w, foot);
    for (y = -4; g_ground.rgba != NULL && y < foot; y += 192) {
        for (x = (left - 64) % 256 - 256; x < w; x += 256) {
            picture(c, x, y, &g_ground, 1, 255);
        }
    }
    ui_pop(c, 0, 0, &was);
}

/* The answers in a white window whose foot is on row `foot`. */
static void h_answers(EidosUiCtx *c, UiAnswers *a, int right, int foot)
{
    int i, w = 52;

    for (i = 0; i < a->n; i++) {
        w = ui_max(w, ui_text_w(a->label[i], UI_FONT_LARGE));
    }
    w += 40;
    if (a->n > 0) {
        const int x = right - w, y = foot - 18 * a->n - 10;

        harmonia_white_window(c, x, y, w, 18 * a->n + 10);
        for (i = 0; i < a->n; i++) {
            bw_text(c, x + 24, y + 6 + 18 * i, a->label[i], 0x484850u, 0xC8C8D0);
            a->spot[i] = bw_spot(x + 2, y + 5 + 18 * i, w - 4, 18);
        }
        if (a->cur >= 0) {
            for (i = 0; i < 5; i++) {
                bw_box(c, x + 12 + i, y + 10 + 18 * a->cur - 1 + i, 1, 9 - 2 * i, 0x484850u, 255);
            }
        }
        a->panel = bw_spot(x, y, w, 18 * a->n + 10);
    }
}

/* What the game says, in its white window. */
static void h_words(EidosUiCtx *c, UiSay *s, int x, int y, int h)
{
    harmonia_white_window(c, x, y, 624, h);
    (void)bw_say(c, s, x + 12, y, 602, h + 1, 0x484850u, 0x2040E0u, 0xC8C8D0);
    if (s->said.text != NULL && s->said.more && s->ask.n == 0) {
        more_mark(c, x + 604, y + h - 12, 0, 0x606068u);
    }
    h_answers(c, &s->ask, x + 624, y - 6);
    s->top = y;
}

/* The rows beside the card, from row y on. */
static void h_rows(EidosUiCtx *c, UiGiftPage *m, int x, int y, int off)
{
    const int close = m->n > 4, step = close ? 28 : 50;
    int i;

    for (i = 0; i < m->n; i++) {
        UiGiftRow *r = &m->row[i];
        const int leaves = m->step != UI_GIFT_PICK && m->step != UI_GIFT_OFFER && m->first + i == m->total - 1 && m->total > 1;
        const int w = leaves ? ui_clamp(ui_text_w(r->label, UI_FONT_LARGE) + 24, 110, 264) : 264, by = y + step * i;

        h_button(c, x, by, w, 26, r->label, i == m->cur && !off, !r->on, &r->spot);
        if (r->line[0] != '\0' && !close) {
            bw_text_in(c, x + 12, by + 29, 252, r->line, 0xC8E8E8u, DARK, 0);
        }
        if (off) {
            r->spot = k_nowhere;
        }
    }
    if (m->total > m->n) {
        bw_note_bar(x + 270, y, 8, step * m->n - 2, m->first, m->n, m->total);
        bw_box(c, x + 272, y, 4, step * m->n - 2, 0x14383Eu, 255);
        bw_box(c, x + 272, y + (step * m->n - 2) * m->first / m->total, 4, (step * m->n - 2) * m->n / m->total, 0xA8E8E8u, 255);
    }
}

void harmonia_gift(EidosUiCtx *c, UiGiftPage *m)
{
    const int foot = bw_foot(c, &m->in), w = m->in.w, left = m->in.safe_l + ui_max(0, w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int top = ui_max(0, foot - 343) / 2, say = foot - 69, comes = m->step == UI_GIFT_RECEIVING || m->step == UI_GIFT_RECEIVED;
    const int shows = comes || m->step == UI_GIFT_OFFER, off = m->step == UI_GIFT_SAY || m->step == UI_GIFT_SEARCH;

    gift_spots_clear(m);
    m->across = 0;
    h_cyan(c, left, w, foot);
    bw_box(c, 0, 14, w, say - 26, 0x1C2A2Eu, 205);
    bw_box(c, 0, 14, w, 1, 0xE0F8F8u, 255);
    bw_box(c, 0, 16, w, 1, 0x5C8488u, 255);
    bw_box(c, 0, say - 15, w, 1, 0x5C8488u, 255);
    bw_box(c, 0, say - 13, w, 1, 0xE0F8F8u, 255);
    bw_text(c, left + 38, top + 24, shows ? m->gift.kind_word : m->newest_label, PALE, DARK);
    if (!shows) {
        bw_text_right(c, left + 288, top + 24, m->top.right[0] != '\0' ? m->top.right : m->cards_words, PALE, DARK);
        h_card(c, left + 36, top + 46, &m->newest, m->card_label, m->date_label, m->newest.there ? NULL : m->none);
    } else {
        h_card(c, left + 36, top + 46, &m->gift, m->card_label, m->date_label,
               m->step != UI_GIFT_RECEIVED && m->gift_text[0] != '\0' ? m->gift_text : NULL);
    }
    if (comes) {
        const int a = ui_min(255, (int)(m->step == UI_GIFT_RECEIVED ? 32u : m->step_age) * 8);

        if (m->gift.front != NULL) {
            picture(c, left + 472 - m->gift.front->w, top + 214 - 2 * m->gift.front->h, m->gift.front, 2, a);
        } else {
            gift_icon(c, &m->gift, left + 472, top + 138, 3, a);
        }
    } else {
        h_rows(c, m, left + 340, top + 46, off);
    }
    if (off) {
        ui_fill(c, 0, 14, w, say - 26, 0, 130);
    }
    h_words(c, &m->say, left + 8, say, 60);
    if (m->step == UI_GIFT_SEARCH || m->step == UI_GIFT_RECEIVING) {
        busy_dots(c, left + 594, say + 46, m->step_age, 0x606068u);
    }
    m->panel = bw_spot(0, 0, w, foot);
    bw_box(c, 0, foot, w, m->in.h - foot, 0x101014u, 255);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* A place of the album; hand: this card is being swapped. */
static void h_place(EidosUiCtx *c, const UiGiftCard *k, int i, int x, int y, int lit, int hand)
{
    char t[12];

    picture(c, x, y, &g_place[k->there ? kind_of(k) + (k->picked ? 0 : 3) : ART_EMPTY], 1, 255);
    if (k->there) {
        gift_icon(c, k, x + 86, y + 19, 1, 255);
        bw_text_right(c, x + 105, y + 36, k->date, 0x8B8B94u, 0xD0D0D8);
    }
    if ((lit || hand) && g_cursor.rgba != NULL) {
        fx_image(c, (float)(x - CURSOR_X), (float)(y - CURSOR_Y), &g_cursor, 3, 255, 0xF8D0E8u, lit ? 0 : 150);
    }
    snprintf(t, sizeof t, "%d", i + 1);
    bw_text_in(c, x, y + 4, 18, t, 0x52E8FFu, 0x202828, 1);
}

void harmonia_album(EidosUiCtx *c, UiAlbumPage *m)
{
    const int foot = bw_foot(c, &m->in), w = m->in.w, left = m->in.safe_l + ui_max(0, w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int top = ui_max(0, foot - 343) / 2, says = m->step != UI_ALBUM_LOOK, high = m->step == UI_ALBUM_CARD || m->step == UI_ALBUM_ERASE || m->step == UI_ALBUM_SAY;
    int i;

    album_spots_clear(m);
    m->columns = 3;
    places_art();
    bw_box(c, 0, 0, w, foot, 0x393939u, 255);
    for (i = 28; i < foot; i += 8) {
        bw_box(c, 0, i, w, 1, 0x4A4A4Au, 255);
    }
    for (i = 6; i < w; i += 13) {
        bw_box(c, i, 24, 1, foot - 24, 0x4A4A4Au, 255);
    }
    bw_box(c, 0, 0, w, 24, 0x202020u, 255);
    bw_box(c, 0, 2, w, 1, 0x606060u, 255);
    bw_box(c, 0, 21, w, 1, 0x909090u, 255);
    bw_box(c, 0, 22, w, 1, 0x48D8F0u, 255);
    bw_text_in(c, left, 5, 376, m->top.title, PALE, 0x606060, 1);
    bw_text_right(c, left + 628, 5, m->top.right, PALE, 0x606060);
    for (i = 0; i < UI_ALBUM_CARDS; i++) {
        const int x = left + 8 + 120 * (i % 3), y = top + 29 + 64 * (i / 3);

        h_place(c, &m->card[i], i, x, y, i == m->cur, i == m->swap);
        if (m->say.ask.n == 0) {
            m->spot[i] = bw_spot(x, y, PLACE_W, PLACE_H);
        }
    }
    if (m->cur >= 0 && m->card[m->cur].there) {
        h_card(c, left + 378, top + (high ? 28 : 56), &m->card[m->cur], m->card_label, m->date_label, NULL);
    } else if (m->cards == 0) {
        bw_words(c, left + 388, top + 120, 236, 17, 0, 3, m->none, 0xC8C8C8u, 0x202020);
    }
    if (!high) {
        const int y = top + (m->step == UI_ALBUM_SWAP ? 256 : 300), lit = m->cur < 0;

        harmonia_oct(c, left + 542, y, 84, 22, 6, 0, lit ? 0x801858u : 0x202020u, lit ? 0x801858u : 0x202020u, 255);
        harmonia_oct(c, left + 542, y, 84, 22, 6, 1, lit ? 0xF858B8u : 0xE8E8E8u, lit ? 0xF858B8u : 0xC0C0C0u, 255);
        harmonia_oct(c, left + 542, y, 84, 22, 6, 2, 0x8B8B8Bu, 0x8B8B8Bu, 255);
        bw_text_in(c, left + 546, y + ui_text_y(22, UI_FONT_LARGE), 76, m->back, PALE, 0x606060, 1);
        m->back_spot = bw_spot(left + 542, y, 84, 22);
    }
    if (says) {
        h_words(c, &m->say, left + 8, foot - 47, 40);
    }
    m->panel = bw_spot(0, 0, w, foot);
    bw_box(c, 0, foot, w, m->in.h - foot, 0x101014u, 255);
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}

/* ---------------------------------------------------------------- */
/* Plasma                                                            */
/* ---------------------------------------------------------------- */

static u32 p_hue(const UiGiftCard *k)
{
    return !k->there || k->kind == UI_GIFT_POKEMON ? TEAL : k->kind == UI_GIFT_ITEM ? 0xF07090u : 0xE0A030u;
}

static UiSpot lean_spot(int x, int y, int w, int h)
{
    UiSpot s = bw_spot(x + h / 2, y, w, h);

    s.lean_l = s.lean_r = 0.5f;
    return s;
}

/* What is asked, as plates on the band. */
static void p_answers(EidosUiCtx *c, UiAnswers *a, int left, int y)
{
    int i;

    for (i = 0; i < a->n && i < 5; i++) {
        plasma_key_plate(c, left + 8 + 116 * i, y, 108, 34, a->label[i], PINK, i == a->cur, &a->spot[i]);
    }
}

/* The album's other cards as strips behind the newest one. */
static void p_strips(EidosUiCtx *c, const UiGiftPage *m, int left, int high)
{
    const UiGiftCard *k[UI_ALBUM_CARDS];
    static const UiGiftCard none;
    int i, n = 0, last = -1;

    for (i = 0; i < UI_ALBUM_CARDS; i++) {
        last = m->before[i].there ? i : last;
    }
    for (i = 0; i < last; i++) {
        if (m->before[i].there) {
            k[n++] = &m->before[i];
        }
    }
    for (i = -(left + 37) / 38; i < 9; i++) {
        const int at = n > 9 ? n - 9 + i : i, x = left - 110 + 38 * i;
        const UiGiftCard *o = i >= 0 && at < n ? k[at] : &none;

        plasma_lean(c, x, 0, 34, high, rx_mix(p_hue(o), 0x101014u, 40, 100), rx_mix(p_hue(o), 0x101014u, 70, 100), 255);
        if (o->there) {
            const int y = high - 240 + ((i & 1) ? 172 : 84);

            gift_icon(c, o, x + 17 + (high - y) / 2 + ((i & 1) ? 0 : 0), y, 1, 255);
        }
    }
}

/* The plate that stands open: the newest card, or the gift that comes. */
static void p_open(EidosUiCtx *c, const UiGiftPage *m, const UiGiftCard *k, const char *label, int left, int high, int a)
{
    const u32 hue = p_hue(k);
    const int d = high - 240;           /* a taller page: the plate's foot stands on the band */

    plasma_lean(c, left + 236, 0, 230, high, 0xFFFFFFu, 0xFFFFFFu, 255);
    plasma_lean(c, left + 240, 0, 222, high, rx_mix(hue, 0xFFFFFFu, 20, 100), rx_mix(hue, 0x101014u, 70, 100), 255);
    plasma_lean(c, left + 470, 0, 80, high, 0, 0, 90);
    plasma_lean(c, left + 554, 0, 80, high, 0, 0, 60);
    if (!k->there) {
        bw_words(c, left + 330 + d / 4, d / 2 + 90, 150, 17, 8, 5, m->none, 0xFFFFFFu, 0x102C38);
        return;
    }
    picture(c, left + 362 + d / 2, 26, ring_art(), 1, 255);
    bw_text_in(c, left + 400 + d / 2, 33, 158, k->title, 0xFFFFFFu, 0x102C38, 0);
    if (k->front != NULL) {
        picture(c, left + 410 - k->front->w, d + 214 - 2 * k->front->h, k->front, 2, a);
    } else {
        gift_icon(c, k, left + 400, d + 150, 3, a);
    }
    bw_text_in(c, left + 512, d + 190, 122, label, 0xA8F0F8u, SHADE, 0);
    bw_text(c, left + 504, d + 206, k->date, PALE, SHADE);
    bw_text_in(c, left + 496, d + 222, 138, k->state, k->picked ? 0xA8F0A8u : 0xF8D868u, SHADE, 0);
}

static void p_rows(EidosUiCtx *c, UiGiftPage *m, int left, int y, int off)
{
    static const int k_w[4] = { 150, 170, 170, 96 }, k_x[4] = { 8, 166, 344, 522 };
    int i;

    for (i = 0; i < m->n; i++) {
        UiGiftRow *r = &m->row[i];
        const int fours = m->total <= 4, x = left + (fours ? k_x[i] : 24 + 148 * (i - ui_clamp(m->cur - 2, 0, ui_max(0, m->n - 4))));
        const int w = m->n == 1 ? 328 : fours ? k_w[i] : 140;

        if (x < left || x + w > left + 640) {
            continue;                   /* more than four gifts: those round the chosen one */
        }
        plasma_key_plate(c, x, y, w, 34, r->label, PINK, i == m->cur && !off, &r->spot);
        if (!r->on || off) {
            plasma_lean(c, x, y, w, 34, 0x101014u, 0x101014u, 130);
            r->spot = k_nowhere;
        }
    }
    if (m->total > 4) {
        bw_arrow(c, left + 8, y + 13, -1, m->first + m->cur > 0 ? 0xFFFFFFu : 0x606068u);
        bw_arrow(c, left + 628, y + 13, 1, m->first + m->cur + 1 < m->total ? 0xFFFFFFu : 0x606068u);
    }
    if (m->cur >= 0 && m->cur < m->n && !off) {
        bw_text_in(c, left + 14, y + 45, 612, m->row[m->cur].line, 0xA8A8B0u, SHADE, 0);
    }
}

void plasma_gift(EidosUiCtx *c, UiGiftPage *m)
{
    const int foot = bw_foot(c, &m->in), w = m->in.w, left = m->in.safe_l + ui_max(0, w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int high = foot - BAND, comes = m->step == UI_GIFT_RECEIVING || m->step == UI_GIFT_RECEIVED;
    const int shows = comes || m->step == UI_GIFT_OFFER, waits = m->say.said.text != NULL && m->say.said.more && m->say.ask.n == 0;

    gift_spots_clear(m);
    m->across = 1;
    plasma_page_ground(c, TEAL, w, foot);
    if (shows) {
        p_open(c, m, &m->gift, m->gift.kind_word, left, high, ui_min(255, (int)(m->step == UI_GIFT_RECEIVING ? m->step_age : 32u) * 8));
        bw_words(c, left + 14, 40, 224 + (high - 240) / 2, 17, 0, 10, m->step == UI_GIFT_RECEIVED || m->gift_text[0] == '\0' ? m->gift.message : m->gift_text,
                 0xF0F0F0u, SHADE);
    } else {
        p_strips(c, m, left, high);
        p_open(c, m, &m->newest, m->newest_label, left, high, 255);
    }
    plasma_band(c, 0, high, w, BAND, 255);
    bw_text(c, left + 8, 6, m->top.title, 0xFFFFFFu, 0x102C38);
    if (m->say.ask.n > 0) {
        (void)bw_say(c, &m->say, left + 14, high + 9, 612, 34, 0xFFFFFFu, RX_ACCENT, SHADE);
        p_answers(c, &m->say.ask, left, high + 54);
    } else if (waits || comes || m->step >= UI_GIFT_SEARCH || m->n == 0) {
        (void)bw_say(c, &m->say, left + 14, high + 12, 590, 34, 0xFFFFFFu, RX_ACCENT, SHADE);
        if (waits) {
            more_mark(c, left + 616, high + 82, 1, 0xFFFFFFu);
        } else if (m->step == UI_GIFT_SEARCH || m->step == UI_GIFT_RECEIVING) {
            busy_dots(c, left + 600, high + 84, m->step_age, 0xFFFFFFu);
        }
    } else {
        (void)bw_say(c, &m->say, left + 14, high + 9, 480, 17, 0xFFFFFFu, RX_ACCENT, SHADE);
        if (!shows) {
            bw_text_right(c, left + 628, high + 9, m->cards_words, 0xC8C8D0u, SHADE);
        }
        p_rows(c, m, left, high + 32, 0);
    }
    m->say.top = high;
    m->panel = bw_spot(0, 0, w, foot);
    bw_box(c, 0, foot, w, m->in.h - foot, 0x101014u, 255);
    ui_theme_pages()->hints(c, &m->in, &m->hints, TEAL);
}

static void p_place(EidosUiCtx *c, const UiGiftCard *k, int i, int x, int y, int lit, int hand)
{
    const u32 hue = p_hue(k);
    char t[12];

    if (lit || hand) {
        plasma_lean(c, x - 3, y - 3, 88, 104, 0x141414u, 0x141414u, 255);
        plasma_lean(c, x - 2, y - 2, 86, 102, lit ? PINK : 0xF8C0DCu, lit ? PINK : 0xF8C0DCu, 255);
        plasma_lean(c, x + 1, y + 1, 80, 96, 0x103438u, 0x103438u, 255);
    }
    plasma_lean(c, x + 1, y + 1, 80, 96, k->there ? rx_mix(hue, 0x101014u, lit ? 10 : 62, 100) : 0,
                k->there ? rx_mix(hue, 0x101014u, lit ? 40 : 30, 100) : 0, k->there ? 255 : 90);
    if (k->there) {
        gift_icon(c, k, x + 66, y + 44, 1, 255);
        if (!k->picked) {
            bw_box(c, x + 90, y + 8, 6, 6, 0xF8D868u, 255);     /* a gift that waits */
        }
    }
    snprintf(t, sizeof t, "%d", i + 1);
    bw_text_small(c, x + 12, y + 81, 30, t, k->there ? 0xFFFFFFu : 0x607478u, 0x102024, 0);
}

void plasma_album(EidosUiCtx *c, UiAlbumPage *m)
{
    const int foot = bw_foot(c, &m->in), w = m->in.w, left = m->in.safe_l + ui_max(0, w - m->in.safe_l - m->in.safe_r - 640) / 2;
    const int high = foot - BAND, top = (high - 240) / 2;
    const UiGiftCard *k = m->cur >= 0 && m->card[m->cur].there ? &m->card[m->cur] : NULL;
    char t[80], words[512];
    int i;

    album_spots_clear(m);
    m->columns = 6;
    plasma_page_ground(c, TEAL, w, foot);
    bw_text(c, left + 8, 6, m->top.title, 0xFFFFFFu, SHADE);
    for (i = 0; i < UI_ALBUM_CARDS; i++) {
        const int x = left + 2 + 90 * (i % 6) + (i < 6 ? 56 : 0), y = top + 24 + 106 * (i / 6);

        p_place(c, &m->card[i], i, x, y, i == m->cur, i == m->swap);
        if (m->say.ask.n == 0) {
            m->spot[i] = lean_spot(x + 1, y + 1, 80, 96);
        }
    }
    plasma_band(c, 0, high, w, BAND, 255);
    if (m->cur >= 0) {
        snprintf(t, sizeof t, "%d/%d", m->cur + 1, UI_ALBUM_CARDS);
        bw_text_right(c, left + 628, high + 7, t, 0xC8C8D0u, SHADE);
    }
    if (k != NULL) {
        bw_text_in(c, left + 14, high + 7, 340, k->title, 0xFFFFFFu, SHADE, 0);
    }
    if (m->step == UI_ALBUM_LOOK) {
        if (k != NULL) {
            snprintf(t, sizeof t, "%s   %s", m->date_label, k->date);
            bw_text_right(c, left + 570, high + 7, t, 0xC8C8D0u, SHADE);
            bw_one_line(words, sizeof words, k->message);
            bw_words(c, left + 14, high + 30, 612, 17, 0, 4, words, 0xF0F0F0u, SHADE);
        } else if (m->cards == 0) {
            bw_text_in(c, left + 14, high + 30, 612, m->none, 0xF0F0F0u, SHADE, 0);
        }
    } else {
        (void)bw_say(c, &m->say, left + 14, high + 27, 612, m->say.ask.n > 0 || m->step == UI_ALBUM_SWAP ? 17 : 34, 0xFFFFFFu, RX_ACCENT, SHADE);
        if (m->say.said.text != NULL && m->say.said.more && m->say.ask.n == 0) {
            more_mark(c, left + 616, high + 82, 1, 0xFFFFFFu);
        }
        p_answers(c, &m->say.ask, left, high + 54);
    }
    if (m->cur < 0 && m->say.ask.n == 0) {      /* the game's cursor stands on BACK, which has no place among the cards */
        plasma_key_plate(c, left + 8, high + 54, 108, 34, m->back, PINK, 1, &m->back_spot);
    }
    m->say.top = high;
    m->panel = bw_spot(0, 0, w, foot);
    bw_box(c, 0, foot, w, m->in.h - foot, 0x101014u, 255);
    ui_theme_pages()->hints(c, &m->in, &m->hints, TEAL);
}
