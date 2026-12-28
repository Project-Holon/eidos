/*
 * engine/ui/menus/in_window.c -- the window, the tiles and the arrows the
 * smaller apps share (menus.h, menu_in_*).
 */

#include "menus.h"

/* The window over the world, its title the game's words when they are
 * printed. */
void menu_in_window(EidosUiCtx *c, const char *app, int x, int y, int w, int h, const void *title_bmp)
{
    (void)ui_window(c, app, &x, &y, &w, &h, NULL);
    if (title_bmp != NULL) {
        ui_letters(c, title_bmp, x + 12, y + 5, IN_TITLE, IN_SHADOW, NULL, NULL);
    }
    ui_fill(c, x + 10, y + IN_HEAD - 4, w - 20, 1, IN_MEDGE, 255);
}

/* A battle tile (engine/ui/battle/ sheet_tile): the strip down the left,
 * the chosen one tinted, edged and lifted a pixel.  Returns the hit state;
 * *dy gets the lift for what is drawn on it. */
int menu_in_tile(EidosUiCtx *c, int x, int y, int w, int h, int lit, int *dy)
{
    EidosUiRect r;
    int st, rr, lift;
    u32 col;

    r.x = x; r.y = y; r.w = w; r.h = h;
    st = eidos_ui_hit(r);
    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, h, lit);
    lit = lit || (st & EIDOS_UI_HOVER);
    lift = lit ? -1 : 0;
    col = lit ? IN_HL : UI_EDGE2;
    ui_panel(c, x, y + lift, w, h, UI_CUT_TL | UI_CUT_BR, 5, lit ? 0x05343Eu : UI_BODY,
             lit ? IN_HL : UI_EDGE, 242);
    for (rr = 3; rr < h - 3; rr++) {
        int left = 3 + (rr < 7 ? 7 - rr : 0);

        if (left < 6) {
            ui_fill(c, x + left, y + lift + rr, 6 - left, 1, col, 255);
        }
    }
    if (dy != NULL) {
        *dy = lift;
    }
    return st;
}

/* A tile labelled with the game's printed words (a Bmp), or with `text`
 * when it has none. */
int menu_in_tile_words(EidosUiCtx *c, int x, int y, int w, int h, const void *bmp, const char *text,
                         int lit, int dim)
{
    int dy, bw, bh, st = menu_in_tile(c, x, y, w, h, lit, &dy);
    u32 ink = dim ? UI_GREY : UI_WHITE;

    if (bmp != NULL && ui_letters(NULL, bmp, 0, 0, 0, 0, &bw, &bh)) {
        ui_letters(c, bmp, x + 12, y + dy + (h - bh) / 2, ink, IN_SHADOW, NULL, NULL);
    } else if (text != NULL) {
        ui_text(c, x + 12, y + dy + ui_text_y(h, UI_FONT_LARGE), text, ink, IN_SHADOW, UI_FONT_LARGE, 1);
    }
    return st;
}

/* A system box holding a text of the game's banks (lines split at '\n'),
 * h high. */
void menu_in_sys_text(EidosUiCtx *c, int x, int y, int w, int h, const char *s)
{
    char line[160];
    int n = 0, ly = y + 6;

    ui_textbox_frame(c, UI_TEXTBOX_SYSTEM, x, y, w, h);
    for (;; s++) {
        if (*s == '\n' || *s == '\0') {
            line[n] = '\0';
            ui_text(c, x + 12, ly, line, UI_WHITE, 0x464850u, UI_FONT_LARGE, 1);
            ly += 16;
            n = 0;
            if (*s == '\0') {
                break;
            }
        } else if (n < (int)sizeof line - 1) {
            line[n++] = *s;
        }
    }
}

/* A left or right arrow in a tile, a hit region of its own. */
int menu_in_arrow(EidosUiCtx *c, int x, int y, int h, int right, int lit)
{
    EidosUiRect r;
    int st, i, cy = y + h / 2;
    u32 col;

    r.x = x; r.y = y; r.w = 16; r.h = h;
    st = eidos_ui_hit(r);
    col = (lit || (st & EIDOS_UI_HOVER)) ? UI_WHITE : IN_HL;
    for (i = 0; i < 5; i++) {
        int xx = right ? x + 6 + i : x + 10 - i;

        ui_fill(c, xx, cy - (4 - i), 1, 2 * (4 - i) + 1, col, 255);
    }
    return st;
}
