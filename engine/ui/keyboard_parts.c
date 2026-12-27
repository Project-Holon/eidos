/*
 * engine/ui/keyboard_parts.c -- the keys' look and their columns, for the name
 * entry (recipe_input.c) and the port's own keyboard (recipe_keyboard.c): one
 * keyboard look in the interface.
 */

#include "keyboard_parts.h"
#include "kit.h"

/* A key of any size: label centred both ways, one pixel-doubling step up
 * when the key is large. */
void ui_kb_key(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int cursor, int hover, int down,
               u32 accent)
{
    int font = UI_FONT_LARGE;
    int k = (h >= 30 && w >= 26) ? 2 : 1;
    int tw = ui_text_w(label, font) * k;
    int th = 15 * k;
    u32 fill = cursor ? UI_CYAN2 : (hover ? 0x242424u : UI_BODY2);
    u32 edge = cursor ? accent : (hover ? UI_EDGE2 : UI_EDGE);

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 3, fill, edge, 255);
    if (down) {
        ui_fill(c, x + 2, y + 2, w - 4, h - 4, 0xFFFFFF, 40);
    }
    ui_text(c, x + (w - tw) / 2, y + (h - th) / 2 + k - 1 + (k == 1 ? 0 : 0), label, UI_WHITE,
            cursor ? 0x003C50 : (s32)UI_EDGE, font, k);
}

/* Pick the column count that makes the keys closest to the wanted shape. */
int ui_kb_cols(int n, int aw, int ah, int gap)
{
    int cols, best = 1;
    long best_score = -1;

    for (cols = 1; cols <= n; cols++) {
        int rows = (n + cols - 1) / cols;
        int kw = (aw - (cols - 1) * gap) / cols;
        int kh = (ah - (rows - 1) * gap) / rows;
        long s;

        if (kw < 12 || kh < 12) {
            continue;
        }
        /* the key size, penalising a shape far from 1.15 : 1 */
        s = (long)ui_min(kw, kh * 12 / 10) * 100;
        if (kw > kh * 15 / 10) {
            s -= (long)(kw - kh * 15 / 10) * 60;
        }
        if (kh > kw * 12 / 10) {
            s -= (long)(kh - kw * 12 / 10) * 60;
        }
        if (s > best_score) {
            best_score = s;
            best = cols;
        }
    }
    return best;
}
