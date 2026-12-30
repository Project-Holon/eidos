/*
 * engine/ui/menus/common.c -- the parts the menus share, and the list of the menus.
 */

#include "menus.h"

extern u8     UI_GetInputMode(void) MN_WEAK;

/* The first row and the height of the capitals' letter pixels of each font
 * (glyph value 1 only: value 2 is the shadow), measured from the glyph of
 * 'H', so a label is centred on the letters themselves. */
static Metric g_metric[3];

const Metric *menu_font_metric(int font)
{
    Metric *m = &g_metric[font];
    UiGlyph g;
    int x, y, i = 0, top = -1, bot = -1;

    if (m->ok) {
        return m;
    }
    if (!ui_font_glyph(font, 'H', &g)) {
        static const Metric fb[3] = { { 2, 11, 0 }, { 0, 8, 0 }, { 3, 8, 0 } };

        return &fb[font];
    }
    for (y = 0; y < g.cell_h; y++) {
        for (x = 0; x < g.cell_w; x++, i++) {
            int v = (g.bitmap[(i * 2) >> 3] >> (6 - ((i & 3) * 2))) & 3;

            if (v == 1) {
                if (top < 0) {
                    top = y;
                }
                bot = y;
            }
        }
    }
    if (top < 0) {
        top = 0;
        bot = g.cell_h - 1;
    }
    m->top = top;
    m->h = bot - top + 1;
    m->ok = 1;
    return m;
}

/* The y that centres the capitals in a box of height h. */
int menu_text_cy(int h, int font)
{
    const Metric *m = menu_font_metric(font);

    return (h - m->h + 1) / 2 - m->top;
}

/* Text in a box of w x h at (x, y): align 0 left with pad, 1 centre, 2 right
 * with pad.  Returns the text's width. */
int menu_box_text(EidosUiCtx *c, int x, int y, int w, int h, const char *s,
                    u32 color, s32 shadow, int font, int align, int pad)
{
    int tw = ui_text_w(s, font);
    int tx = align == 1 ? x + (w - tw) / 2 : (align == 2 ? x + w - pad - tw : x + pad);

    ui_text(c, tx, y + menu_text_cy(h, font), s, color, shadow, font, 1);
    return tw;
}

Modal menu_modal_rect(const EidosUiCtx *c, int fw_pct, int wmin, int wmax,
                        int fh_pct, int hmin, int hmax, int hneed)
{
    Modal m;
    /* inside the safe area, above the hint bar (lifted by safe_b) */
    int cw = c->canvas->w - c->safe_l - c->safe_r, ch = c->canvas->h;
    int avail = ch - ui_bar_h(c) - c->safe_t;

    m.w = ui_clamp(cw * fw_pct / 100, wmin, wmax);
    m.h = ui_clamp(ch * fh_pct / 100 - ui_bar_h(c), hmin, hmax);
    if (m.h < hneed) {
        m.h = hneed;
    }
    if (m.w > cw - 8) {
        m.w = cw - 8;
    }
    if (m.h > avail - 4) {
        m.h = avail - 4;
    }
    m.x = c->safe_l + (cw - m.w) / 2;
    m.y = c->safe_t + (avail - m.h) / 2;
    return m;
}

/* A pill: a small cut-corner box with a centred label.  state 0 plain, 1
 * chosen, 2 hover. */
void menu_pill(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                 int state, u32 accent, u32 accent2, int font)
{
    u32 fill = UI_BODY, edge = UI_EDGE, col = UI_EDGE2;
    s32 sh = -1;

    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, h, state == 1);
    if (state == 1) {
        fill = accent2;
        edge = accent;
        col = UI_WHITE;
        sh = 0x003C50;
    } else if (state == 2) {
        fill = accent2;
        edge = UI_EDGE;
        col = UI_WHITE;
        sh = 0x003C50;
    }
    ui_panel(c, x, y, w, h, CUT_DEF, 3, fill, edge, 255);
    menu_box_text(c, x, y, w, h, label, col, sh, font, 1, 0);
}

/* The key hints bar: ui_hints draws it, the clicks are read here (a press
 * of the key with the wake-up of the game's hidden cursor).  Returns the
 * index of the hint clicked this frame, or -1. */
int menu_hint_bar(EidosUiCtx *c, const EidosUiFrame *in, const char *const *pairs, int n)
{
    int bh, y = ui_bottom_bar(c, c->canvas->h - ui_bar_h(c), 17, &bh), i, x = 6 + ui_safe_left(c);
    int hit = -1;

    (void)in;
    ui_hints(c, y, c->canvas->w, pairs, n, NULL);
    for (i = 0; i < n; i++) {
        int kw = ui_text_w(pairs[2 * i], UI_FONT_SMALL) + 8;
        int aw = ui_text_w(ui_tr(pairs[2 * i + 1]), UI_FONT_SMALL);
        EidosUiRect r;

        if (kw < 13) {
            kw = 13;
        }
        r.x = x - 2;
        r.y = y;
        r.w = kw + 4 + aw + 4;
        r.h = bh;
        if (eidos_ui_hit(r) & EIDOS_UI_CLICK) {
            hit = i;
        }
        x += kw + 4 + aw + 10;
    }
    return hit;
}

/* ------------------------------------------------------------------ */
/* Key presses                                                         */
/* ------------------------------------------------------------------ */

typedef struct Pending { u32 keys; u32 at; } Pending;
static Pending g_pend[4];
u32 g_menu_frame;

void menu_pend_clear(void)
{
    memset(g_pend, 0, sizeof g_pend);
}

/* Press `keys` after `delay` frames. */
void menu_pend_press(u32 keys, u32 delay)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (g_pend[i].keys == 0) {
            g_pend[i].keys = keys;
            g_pend[i].at = g_menu_frame + delay;
            return;
        }
    }
}

void menu_pend_pump(void)
{
    int i;

    for (i = 0; i < 4; i++) {
        if (g_pend[i].keys != 0 && g_menu_frame >= g_pend[i].at) {
            eidos_ui_press(g_pend[i].keys, 2);
            g_pend[i].keys = 0;
        }
    }
}

/* A game button from a click: after a touch the game hides its cursor and
 * eats the first button press, so X (the harmless wake-up) goes first. */
void menu_press_key(u32 keys)
{
    if (UI_GetInputMode != NULL && UI_GetInputMode() == 1 && keys != BW_KEY_B &&
        keys != BW_KEY_X && keys != BW_KEY_Y) {
        eidos_ui_press(BW_KEY_X, 2);
        menu_pend_press(keys, 6);
    } else {
        eidos_ui_press(keys, 2);
    }
}

/* ------------------------------------------------------------------ */
/* The outside click                                                   */
/* ------------------------------------------------------------------ */

/* A click outside the modal (above the footer) is B: four strips around it
 * are hit regions, so the press must have begun and ended outside. */
int menu_outside_click(const EidosUiCtx *c, Modal m)
{
    int cw = c->canvas->w, ch = c->canvas->h - ui_bar_h(c);
    EidosUiRect r[4];
    int i, hit = 0;

    r[0].x = 0;           r[0].y = 0;           r[0].w = cw;           r[0].h = m.y;
    r[1].x = 0;           r[1].y = m.y + m.h;   r[1].w = cw;           r[1].h = ch - (m.y + m.h);
    r[2].x = 0;           r[2].y = m.y;         r[2].w = m.x;          r[2].h = m.h;
    r[3].x = m.x + m.w;   r[3].y = m.y;         r[3].w = cw - (m.x + m.w); r[3].h = m.h;
    for (i = 0; i < 4; i++) {
        if (r[i].w > 0 && r[i].h > 0 && (eidos_ui_hit(r[i]) & EIDOS_UI_CLICK)) {
            hit = 1;
        }
    }
    return hit;
}

/* A battle sheet tile; returns its hit state. */
int menu_sheet_tile_hit(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit)
{
    EidosUiRect r;
    int st, rr;
    u32 col;

    r.x = x; r.y = y; r.w = w; r.h = h;
    st = eidos_ui_hit(r);
    ACC_HOOK(acc_drawn_row, c->ox + x, c->oy + y, w, h, lit);
    lit = lit || (st & EIDOS_UI_HOVER);
    col = lit ? 0x008BACu : UI_EDGE2;
    ui_panel(c, x, y - (lit ? 1 : 0), w, h, UI_CUT_TL | UI_CUT_BR, 5, lit ? 0x05343Eu : UI_BODY,
             lit ? 0x008BACu : UI_EDGE, 242);
    for (rr = 3; rr < h - 3; rr++) {
        int left = 3 + (rr < 7 ? 7 - rr : 0);

        if (left < 6) {
            ui_fill(c, x + left, y - (lit ? 1 : 0) + rr, 6 - left, 1, col, 255);
        }
    }
    ui_text(c, x + 12, y - (lit ? 1 : 0) + ui_text_y(h, UI_FONT_LARGE), label, UI_WHITE, 0x313131u,
            UI_FONT_LARGE, 1);
    return st;
}
