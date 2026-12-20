/*
 * engine/ui/battle/tiles.c -- the tiles of the menus, and moving over them with the
 * keys, the stick and the pointer.
 */

#include "battle.h"

/* ------------------------------------------------------------------ */
/* The sheets' tiles                                                   */
/* ------------------------------------------------------------------ */

/* colour over the dark body at k/16 */
static u32 tint16(u32 col, int k)
{
    u32 r = (((col >> 16) & 255u) * (u32)k + ((UI_BODY >> 16) & 255u) * (u32)(16 - k)) / 16u;
    u32 g = (((col >> 8) & 255u) * (u32)k + ((UI_BODY >> 8) & 255u) * (u32)(16 - k)) / 16u;
    u32 bl = ((col & 255u) * (u32)k + (UI_BODY & 255u) * (u32)(16 - k)) / 16u;

    return (r << 16) | (g << 8) | bl;
}

/* A tile of a sheet: dark with a strip of its colour on the left; the
 * chosen one tinted with that colour and edged in it (raised a pixel by
 * the caller); a disabled one greyed. */
void bt_sheet_tile(EidosUiCtx *c, int x, int y, int w, int h, u32 col, int sel, int enabled)
{
    if (!enabled) {
        col = UI_EDGE2;
        sel = 0;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel ? tint16(col, 5) : UI_BODY,
             sel ? col : UI_EDGE, 240);
    {
        /* the strip, following the cut top-left corner */
        int r;

        for (r = 3; r < h - 3; r++) {
            int left = 3 + (r < 7 ? 7 - r : 0);

            if (left < 6) {
                ui_fill(c, x + left, y + r, 6 - left, 1, col, 255);
            }
        }
    }
}

void bt_action_tile(EidosUiCtx *c, int x, int y, int w, int h, const char *label, u32 col,
                        int sel, int enabled)
{
    int tw = ui_text_w(label, UI_FONT_MEDIUM);   /* the small font has no E acute */

    bt_sheet_tile(c, x, y, w, h, col, sel, enabled);
    ui_text(c, x + (w - tw) / 2, y + ui_text_y(h, UI_FONT_MEDIUM), label,
            !enabled ? UI_EDGE2 : sel ? UI_WHITE : col, (s32)dark3(enabled ? col : UI_EDGE2),
            UI_FONT_MEDIUM, 1);
}

/* A move: the name (the medium font when the large one does not fit),
 * then its type in the type's colour and the PP. */
void bt_move_tile(EidosUiCtx *c, int x, int y, int w, int h, int type, const char *name,
                      int pp, int maxpp, int sel, int enabled)
{
    u32 col = ui_type_color(type);
    char s2[24];
    int font = ui_text_w(name, UI_FONT_LARGE) <= w - 9 - 5 ? UI_FONT_LARGE : UI_FONT_MEDIUM;

    bt_sheet_tile(c, x, y, w, h, col, sel, enabled);
    ui_text(c, x + 9, y + (font == UI_FONT_LARGE ? 1 : 2), name, enabled ? UI_WHITE : UI_EDGE2,
            UI_EDGE, font, 1);
    ui_text(c, x + 9, y + h - 11, ui_type_name(type), enabled ? col : UI_EDGE2,
            (s32)dark3(col), UI_FONT_SMALL, 1);
    snprintf(s2, sizeof(s2), "%d/%d", pp, maxpp);
    ui_text(c, x + w - 8 - ui_text_w(s2, UI_FONT_SMALL), y + h - 11, s2,
            !enabled ? UI_EDGE2 : sel ? UI_WHITE : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
}
int g_bt_mv_rise_t = 1000;

int bt_mv_rise(int i, int h)
{
    int t = g_bt_mv_rise_t - 2 * i;
    float u, e;

    if (t >= MV_RISE_FRAMES) {
        return 0;
    }
    u = t <= 0 ? 0.0f : (float)t / (float)MV_RISE_FRAMES;
    e = 1.0f - (1.0f - u) * (1.0f - u) * (1.0f - u);
    return (int)((float)(h + 4) * (1.0f - e) + 0.5f);
}

/* The enabled entry of `n` the arrow (dx, dy) goes to from `cur` by the places `at`: the nearest one that way (a step
 * across costs `across_w` steps along), else, the arrow wrapping round, the farthest one the other way; -1 none. */
static int near_entry(const int *enabled, int cur, const EidosUiRect *at, int n, int dx, int dy, int across_w)
{
    int pass, i;

    for (pass = 0; pass < 2; pass++) {
        int best = -1, best_cost = 0;

        for (i = 0; i < n; i++) {
            int ex = (at[i].x + at[i].w / 2) - (at[cur].x + at[cur].w / 2);
            int ey = (at[i].y + at[i].h / 2) - (at[cur].y + at[cur].h / 2);
            int along = ex * dx + ey * dy, across = ex * dy + ey * dx, cost;

            if (i == cur || !enabled[i] || (pass == 0 ? along <= 0 : along >= 0)) {
                continue;
            }
            cost = along + across_w * (across < 0 ? -across : across);    /* (wrapping: along < 0, the farthest least) */
            if (best < 0 || cost < best_cost) {
                best = i;
                best_cost = cost;
            }
        }
        if (best >= 0) {
            return best;
        }
    }
    return -1;
}

/* The arrows over a 2 x 2 sheet (entry = row * 2 + column): left and
 * right change the column, up and down the row; a disabled entry is not
 * a stop.  Returns the new entry, or -1. */
int bt_grid_step(const int *enabled, int cur, const EidosUiRect *at)
{
    u32 k = eidos_ui_keys_pressed();
    int to;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (cur < 0 || cur > 3) {
        cur = 0;
    }
    if (at != NULL) {
        /* a theme's places (a row, a column, a diamond): the nearest
         * enabled entry in the arrow's direction */
        int dx = (k & BW_KEY_RIGHT) ? 1 : (k & BW_KEY_LEFT) ? -1 : 0;
        int dy = dx != 0 ? 0 : (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

        if (dx == 0 && dy == 0) {
            return -1;
        }
        return near_entry(enabled, cur, at, 4, dx, dy, 2);
    }
    if (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) {
        to = cur ^ 1;
    } else if (k & (BW_KEY_UP | BW_KEY_DOWN)) {
        to = cur ^ 2;
    } else {
        return -1;
    }
    return enabled[to] ? to : -1;
}

/* The arrow pressed this frame (taken from the game): the enabled entry of `n`, nearest to `cur` in its direction by
 * the places `at` the screen draws them in, or -1 (bt_grid_step's way for a theme's places, over any number of
 * entries: a rotation battle's moves and its two rotate buttons, #75). */
int bt_near_step(const int *enabled, int cur, const EidosUiRect *at, int n)
{
    u32 k = eidos_ui_keys_pressed();
    int dx = (k & BW_KEY_RIGHT) ? 1 : (k & BW_KEY_LEFT) ? -1 : 0;
    int dy = dx != 0 ? 0 : (k & BW_KEY_DOWN) ? 1 : (k & BW_KEY_UP) ? -1 : 0;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (dx == 0 && dy == 0) {
        return -1;
    }
    /* (a step across counts four times one along: the rotate buttons sit a little to the side of a move, and
     * the other button on the same row is the arrow's, Plasma) */
    return near_entry(enabled, cur, at, n, dx, dy, 4);
}

/*
 * EIDOS_DEBUG_AUTO_PLAYER (a test switch, docs/test-switches.md): the
 * trainer AI chose a move for the player's side (sdk/ui_text.c holds it),
 * and the menus pick it as a player would: FIGHT after a moment, then the
 * cursor steps over the moves to that one, rests on it and chooses it.
 */

/* The entry clicked last and when: the game puts its cursor back on the
 * first entry when it takes a touch (BTLV_INPUT_ProcessButtonSelection), so
 * for a moment after a click the clicked entry is the one shown lit. */
int g_bt_click_cur = -1;
static int g_click_screen;
static u32 g_click_frame;

/* The game resets its own cursor to the first entry when a choice is taken
 * (BTLV_INPUT_ProcessButtonSelection), whether by a touch or by A, and keeps
 * it there while the screen changes.  The entry chosen stays lit until the
 * screen is another one. */
void bt_note_click(const Bt *b, int entry)
{
    g_bt_click_cur = entry;
    g_click_screen = b->screen;
    g_click_frame = bw_input_frame_number();
}

/* The entry the game's cursor rests on when it opens screen 1, 2, 3 or 5
 * (BTLV_INPUT_UpdateWazaRow): the last choice made on that screen
 * (BtlvInput.lastChoice, +0x242, per party slot), or -1 for other screens. */
static int rest_cursor(const Bt *b)
{
    const u8 *lc = b->in + 0x242 + (rd32(b->in, 0x27C) % 3u) * 8;

    switch (b->screen) {
    case 1:
    case 2:
    case 5:
        return lc[b->screen] & 15;
    case 3:
        return ((lc[3] >> 4) == lc[2] ? lc[3] : 0) & 15;
    }
    return -1;
}

/* The game's cursor, steadied.  When a choice is taken or a screen is left
 * (BTLV_INPUT_ProcessKeyInput) the game zeroes its cursor and sets the redraw
 * bit, and only puts the cursor back on the last choice when the next screen
 * is up.  Until then the entry shown is the one the game will rest on: the
 * cursor as it was before, or the last choice of the screen just opened. */
static int game_cursor(const Bt *b)
{
    static int stable_screen = -1, stable_cur, last_screen;
    static u32 last_call;
    u32 f = rd32(b->in, 0x68), now = bw_input_frame_number();
    int cur = (int)((f >> 5) & 15u), rest;

    if (now - last_call > 3 || b->screen != last_screen) {
        stable_screen = -1;     /* another screen, or a bag or party screen was up in between */
    }
    last_call = now;
    last_screen = b->screen;
    rest = rest_cursor(b);
    if (rest < 0) {
        stable_screen = -1;
        return cur;
    }
    /* busy, animation tasks, redraw pending, input locked */
    if ((f & (0xFu | (1u << 13) | (1u << 31))) == 0) {
        stable_screen = b->screen;
        stable_cur = cur;
        return cur;
    }
    return stable_screen == b->screen ? stable_cur : rest;
}

int bt_input_cursor(const Bt *b)
{
    if (g_bt_click_cur >= 0 && g_click_screen == b->screen &&
        bw_input_frame_number() - g_click_frame < 90) {
        return g_bt_click_cur;
    }
    g_bt_click_cur = -1;
    return game_cursor(b);
}

/* A taken with the keys: the entry under the game's cursor is the choice. */
void bt_note_key_choice(const Bt *b, int cur)
{
    if (g_bt_click_cur < 0 && cur >= 0 && cur < 4 && (eidos_ui_keys_pressed() & BW_KEY_A) != 0) {
        bt_note_click(b, cur);
    }
}

/* Move the game's cursor to entry `to` (the same bits bt_input_cursor reads):
 * the interface lays the entries out as a column, the game as a square, so
 * up and down are the interface's and the game's cursor follows them. */

void bt_set_input_cursor(const Bt *b, int to)
{
    u32 v = rd32(b->in, 0x68);

    eidos_ui_sound(0x552);     /* BTLV_INPUT_PlayCursorSe */

    v = (v & ~(15u << 5)) | ((u32)(to & 15) << 5);
    memcpy(b->in + 0x68, &v, 4);
    {
        u8 *vis = rdp(b->in, 0x274);

        if (vis != NULL) {
            *vis = 1;
        }
    }
    g_bt_click_cur = -1;
}

/* Up and down along a column of entries in display order; disabled ones are
 * skipped.  Returns the new entry, or -1 when the keys did not move. */
int g_bt_column_across;     /* bt_column_step: the entries are side by side */

int bt_column_step(const int *order, int n, const int *enabled, int cur)
{
    u32 k = eidos_ui_keys_pressed();
    int pos = 0, i, step;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (g_bt_column_across) {
        /* the entries stand side by side: left and right step through them */
        k = ((k & BW_KEY_LEFT) ? BW_KEY_UP : 0) | ((k & BW_KEY_RIGHT) ? BW_KEY_DOWN : 0);
    }
    if ((k & (BW_KEY_UP | BW_KEY_DOWN)) == 0) {
        return -1;
    }
    for (i = 0; i < n; i++) {
        if (order[i] == cur) {
            pos = i;
        }
    }
    step = (k & BW_KEY_UP) ? -1 : 1;
    for (i = 1; i < n; i++) {
        int p2 = pos + step * i;

        if (p2 < 0 || p2 >= n) {
            break;
        }
        if (enabled[order[p2]]) {
            return order[p2];
        }
    }
    return -1;
}

/* ------------------------------------------------------------------ */
/* Corners on the Pokemon themselves (double and triple battles)       */
/* ------------------------------------------------------------------ */

/* sdk/battle_view.c: where a Pokemon was drawn (linked into the game only) */
