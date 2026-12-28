/*
 * engine/ui/pages/harmonia_cgear.c -- Harmonia's C-Gear with one screen: the
 * list under the bar's button, its foot wider for the player's board, and
 * the page of the colours, which is the C-Gear's own screen made large.
 */
#include <stdio.h>

#include "bw_parts.h"

#define SHADE    0x0C0C0C
#define TILE_W   74
#define TILE_H   25
#define TILE_ROW 28
#define SHEET_W  86
#define FOOT_W   168            /* the sheet's foot with the board             */
#define FOOT_H   92
#define PALE     0xF8F8F8u
#define SCREEN   0x060A06u      /* the C-Gear's black                          */

/* A piece of the sheet: sides, and at its foot the lines of the bar. */
static void sheet(EidosUiCtx *c, int x, int y, int w, int h, int foot)
{
    bw_box(c, x, y, w, h, 0x181818u, 245);
    bw_box(c, x, y, 1, h, 0x4A5262u, 255);
    bw_box(c, x + w - 1, y, 1, h, 0x4A5262u, 255);
    if (foot) {
        bw_box(c, x, y + h - 2, w, 1, 0x313139u, 255);
        bw_box(c, x, y + h - 1, w, 1, 0x4A5262u, 255);
        bw_box(c, x, y + h, w, 1, 0x7B8B9Cu, 255);
        bw_box(c, x, y + h + 1, w, 2, 0x000000u, 60);
    }
}

static void tile(EidosUiCtx *c, int x, int y, int w, int h, int hot, UiSpot *spot)
{
    bw_box(c, x, y, w, h, 0x101010u, 255);
    bw_box(c, x + 1, y + 1, w - 2, h - 2, hot ? 0xF8F8F8u : 0x4A5262u, 255);
    bw_box(c, x + 2, y + 2, w - 4, h - 4, hot ? 0x4A5268u : 0x24242Au, 255);
    *spot = bw_spot(x, y, w, h);
}

/* The player's shape at the tile's right end; the words keep the room they need under it. */
static void shape(EidosUiCtx *c, const UiCgearMenu *m, const UiCgearEntry *e, int x, int y, int words_end, int words_y)
{
    const int a = e->off || !m->gear_on ? 110 : e->lit ? 255 : 200;
    int part;

    for (part = 0; part < 2; part++) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        if (part == 0) {
            ui_clip(c, x, y, 16, words_y - y);
        } else {
            ui_clip(c, words_end + 1, words_y, x + 16 - words_end - 1, y + 16 - words_y);
        }
        ui_cgear_cell_half(c, m->board->cells, e->kind, UI_CGEAR_LIT, x, y, 0, a);
        ui_pop(c, 0, 0, &saved);
    }
}

void harmonia_cgear(EidosUiCtx *c, UiCgearMenu *m)
{
    const int x = ui_min(m->from.r.x, m->in.w - 4 - (m->board != NULL ? FOOT_W : SHEET_W)), y = m->bar;
    const int rows = m->board != NULL ? m->n - 1 : m->n, h = rows * TILE_ROW + 4;
    int i;

    sheet(c, x, y, SHEET_W, m->board != NULL ? h : h + 2, m->board == NULL);
    for (i = 0; i < rows; i++) {
        UiCgearEntry *e = &m->entry[i];
        const int tx = x + 17, ty = y + 4 + TILE_ROW * i, hot = m->at_lit && m->cur == i && !e->off;
        const u32 ink = e->off ? 0x8A8A8Au : PALE;

        tile(c, x + 6, ty, TILE_W, TILE_H, hot, &e->spot);
        if (e->rgb != 0) {
            bw_box(c, tx - 7, ty + 4, 3, TILE_H - 8, e->rgb, e->off ? 90 : e->lit ? 255 : 150);
        }
        if (e->state[0] == '\0') {
            bw_text_small(c, tx, ty + ui_text_y(TILE_H, UI_FONT_SMALL), TILE_W - 15, e->label, ink, SHADE, 0);
            continue;
        }
        if (m->board != NULL && e->kind > 0 && !(e->kind == UI_CGEAR_IR && e->off)) {     /* ("Not available" needs its room) */
            shape(c, m, e, x + 62, ty + 1, tx + ui_text_w(e->state, UI_FONT_SMALL), ty + 14);
        }
        bw_text_small(c, tx, ty + 2, TILE_W - 13, e->label, ink, SHADE, 0);
        bw_text_small(c, tx, ty + 13, TILE_W - 13, e->state, e->off ? 0x6A6A6Au : e->lit ? e->rgb : 0xB0B0B0u, -1, 0);
    }
    m->foot = y + h + 5;
    if (m->board != NULL) {
        UiCgearEntry *e = &m->entry[rows];
        const int fy = y + h, hot = m->at_lit && m->cur == rows && !e->off;

        sheet(c, x, fy, FOOT_W, FOOT_H, 1);
        bw_box(c, x + SHEET_W - 1, fy, FOOT_W - SHEET_W + 1, 1, 0x4A5262u, 255);
        tile(c, x + 6, fy + 3, FOOT_W - 12, FOOT_H - 8, hot, &e->spot);
        bw_box(c, x + 10, fy + 17, FOOT_W - 20, FOOT_H - 26, 0x060A08u, 255);
        ui_cgear_board_half(c, m->board, x + 12, fy + 18, 0x2C443Au);
        bw_text_small(c, x + 14, fy + 6, FOOT_W - 24, e->label, e->off ? 0x8A8A8Au : PALE, SHADE, 0);
        m->foot = fy + FOOT_H + 3;
    }
}

/* ---- the page of the colours ---- */

/* The C-Gear's screen: black with a fine dot, in its white and blue frame. */
void harmonia_gear_screen(EidosUiCtx *c, int x0, int w, int h)
{
    static const u32 k_line[4] = { 0x003850u, 0xF8F8F8u, 0x98C0E0u, 0xF8F8F8u };
    int i, x, y;

    bw_box(c, x0 - 4, 0, w + 8, h, 0x101014u, 255);
    bw_box(c, x0 - 2, 0, w + 6, h, 0x004860u, 255);
    for (i = 0; i < 4; i++) {
        harmonia_oct(c, x0 + 2 + i, 3 + i, w - 6 - 2 * i, h - 7 - 2 * i, 22, 0, k_line[i], k_line[i], 255);
    }
    harmonia_oct(c, x0 + 8, 9, w - 18, h - 19, 20, 0, SCREEN, SCREEN, 255);
    for (y = 12; y < h - 13; y += 2) {
        for (x = x0 + 12 + (y & 2); x < x0 + w - 14; x += 4) {
            bw_box(c, x, y, 1, 1, 0x141810u, 255);
        }
    }
}

/* Its head: the clock, the name in the middle, the battery. */
void harmonia_gear_head(EidosUiCtx *c, int x, int w, const UiPageTop *top, const char *title)
{
    int i;

    bw_text(c, x + 34, 18, top->clock, 0x20C060u, 0x062010);
    bw_text_in(c, x + 76, 18, w - 156, title, PALE, 0x202428, 1);
    bw_box(c, x + w - 62, 20, 26, 9, 0x20C060u, 255);
    bw_box(c, x + w - 61, 21, 24, 7, SCREEN, 255);
    for (i = 0; i < 3; i++) {
        bw_box(c, x + w - 59 + 7 * i, 22, 6, 5, 0x20C060u, 255);
    }
}

void harmonia_cgear_custom(EidosUiCtx *c, UiCgearCustom *m)
{
    const UiCgearBoard *b = m->board;
    const int foot = bw_foot(c, &m->in), left = (m->in.w - 640) / 2, down = (foot - 343) / 2, low = foot - 343;
    const int now = b->cell[m->cur_col][m->cur_row].kind;
    const u32 line = b->girl ? 0x903880u : 0x18A060u;
    int i;

    bw_box(c, 0, 0, m->in.w, foot, 0x101014u, 255);
    harmonia_gear_screen(c, 6, m->in.w - 12, foot);
    harmonia_gear_head(c, 6, m->in.w - 12, &m->top, m->top.title);
    ui_cgear_board_large(c, m, left + 32, down + 36, PALE, m->in.w);

    harmonia_oct(c, left + 60, 296 + low, 212, 34, 8, 0, line, line, 255);
    harmonia_oct(c, left + 60, 296 + low, 212, 34, 8, 1, SCREEN, SCREEN, 255);
    for (i = 0; i < UI_CGEAR_SHAPES; i++) {
        const int x = left + 66 + 40 * i, on = i == b->shape;

        if (on) {
            harmonia_oct(c, x, 298 + low, 40, 30, 6, 0, PALE, PALE, 255);
            harmonia_oct(c, x, 298 + low, 40, 30, 6, 2, 0x103828u, 0x0C2C1Cu, 255);
        }
        ui_cgear_cell(c, m->shape[i], on ? UI_CGEAR_ONLINE : UI_CGEAR_PLAIN, UI_CGEAR_LIT, x + 4, 297 + low, 1, 255);
        m->shape_spot[i] = bw_spot(x, 296 + low, 40, 34);
    }
    bw_arrow(c, left + 48, 309 + low, -1, PALE);
    bw_arrow(c, left + 284, 309 + low, 1, PALE);
    m->prev = bw_spot(left + 36, 296 + low, 24, 34);
    m->next = bw_spot(left + 272, 296 + low, 24, 34);

    harmonia_oct(c, left + 318, 298 + low, 264, 30, 10, 0, line, line, 255);
    harmonia_oct(c, left + 318, 298 + low, 264, 30, 10, 1, SCREEN, SCREEN, 255);
    for (i = 0; i < UI_CGEAR_KINDS; i++) {
        const int x = left + 327 + 50 * i, on = i == now;

        if (on) {
            harmonia_oct(c, x - 3, 301 + low, 52, 24, 5, 0, PALE, PALE, 255);
        }
        harmonia_oct(c, x, 304 + low, 46, 18, 4, 0, b->rgb[i], rx_mix(b->rgb[i], 0, 25, 100), m->color[i].off ? 90 : 255);
        bw_text_small(c, x + 1, 304 + low + ui_text_y(18, UI_FONT_SMALL), 44, m->color[i].label, 0xFFFFFFu, 0x101014, 1);
        m->color[i].spot = bw_spot(x - 2, 298 + low, 50, 30);
    }
    if (m->refused) {
        bw_text_right(c, m->in.w - 82, 18, m->words, 0xF8E060u, 0x101014);
    }
    ui_theme_pages()->hints(c, &m->in, &m->hints, 0);
}
