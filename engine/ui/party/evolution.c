/*
 * engine/ui/party/evolution.c -- the evolution scene.
 */

#include "party.h"

/* ------------------------------------------------------------------ */
/* The evolution scene (overlay 195, SHINKA_DEMO)                      */
/* ------------------------------------------------------------------ */

/* The game draws it on the top screen alone (the Pokemon on its glowing
 * stage, the message box under it): the window shows the scene across its
 * width, as a battle, with the message in the interface's box.  A click is
 * A (the messages go on), a right click B (the game's own: it stops the
 * evolution). */
static int evolution_match(void)
{
    return bw_overlay_is_loaded(EVO_OVERLAY);
}

/* engine/ui/battle/: the battle's party list, opened by the evolution scene */
int eidos_ui_plist_outside(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, void *sys,
                           const void *host);

/* YesNoMenu (ov067): its step and the answer under the key cursor */
#define YN_STATE        0x98
#define YN_CURSOR       0xC0

/* The scene's question when the new form learns a move with four known
 * (state 22: "Should a move be deleted...?"): the game's two buttons on
 * the bottom screen (YESNO_MENU, yes over rows 0 to 87, no under them) as
 * two buttons over the message box.  The keys work as on the DS. */
static void evolution_yesno(EidosUiCtx *c, const void *sc, int box_x, int box_y, int box_w)
{
    const void *yn = rdp(sc, SC_YESNO);
    int i, bw = 150, bh = 18;
    char label[48];

    if (yn == NULL || rds32(yn, YN_STATE) != 2) {
        return;
    }
    for (i = 0; i < 2; i++) {
        EidosUiRect r;
        int st, sel;

        r.x = box_x + box_w - bw;
        r.y = box_y - 6 - (2 - i) * (bh + 4);
        r.w = bw;
        r.h = bh;
        (void)strbuf_text(rdp(sc, i == 0 ? SC_STRBUF_YES : SC_STRBUF_NO), label, (int)sizeof label, 0);
        st = eidos_ui_hit(r);
        sel = (st & EIDOS_UI_HOVER) != 0 || (eidos_ui_keys_lit() && rds32(yn, YN_CURSOR) == i);
        ui_cmd_button(c, r.x, r.y, r.w, r.h, label, i == 0 ? UI_PINK : UI_GREY, sel);
        if (st & EIDOS_UI_CLICK) {
            eidos_ui_tap(128, i == 0 ? 44 : 140, 3);
        }
    }
}

/* engine/platform/text_instant.c: the window the game printed into last */
struct BmpWin;
struct BmpWin *eidos_text_last_window(u32 *count) BW_WEAK;   /* not in builds without the game */
extern void *BMP_WIN_GetBmp(void *win) __attribute__((weak));
extern u8 BMP_WIN_GetBgLayer(void *win) __attribute__((weak));

/* The game's message as the battle shows its own (engine/ui/battle/,
 * draw_battle_message): the window the game printed a message into last,
 * its letters at the DS size in the interface's box.  The window is read as
 * the game draws it, so a message comes page by page and letter by letter
 * as on the DS.  Only while the game shows it (its BG on: DISPCNT bits 8 to
 * 11 of the screen the window is on; the text stays in the bitmap after the
 * box is hidden), and only a window printed into after `since`.  Returns
 * whether a message is on show. */
static const u8 *message_bitmap(u32 since)
{
    u32 count = 0;
    void *win = eidos_text_last_window != NULL ? eidos_text_last_window(&count) : NULL;
    const u8 *bmp;
    int bw, bh;

    if (win == NULL || count == since || BMP_WIN_GetBmp == NULL || BMP_WIN_GetBgLayer == NULL) {
        return NULL;
    }
    /* The game may have deleted that window since it printed into it (after
     * an item is used the party screen deletes its message window and makes
     * another): the kept pointer then names freed memory, and reading it as
     * a window crashed (issue #33, a second Potion from the Bag).  A window
     * is the game's (BmpWin, arm9/bmp_win_types.h): in the game's memory,
     * tagged 0x7FB2, its bitmap at +0x0C and the bitmap's pixels in the
     * game's memory too, the bitmap as large as the window's tiles. */
    {
        const u8 *wp = (const u8 *)win, *bp, *pp;
        int tw, th;

        if (((uintptr_t)wp & 1u) != 0 || !bw_ds_game_ptr(wp) || !bw_ds_game_ptr(wp + 0x0F)
            || (rd16(wp, 0) & 0x7FFFu) != 0x7FB2u) {
            return NULL;
        }
        bp = (const u8 *)rdp(wp, 0x0C);
        if (bp == NULL || ((uintptr_t)bp & 3u) != 0 || !bw_ds_game_ptr(bp) || !bw_ds_game_ptr(bp + 7)) {
            return NULL;
        }
        pp = (const u8 *)rdp(bp, 0x00);
        tw = wp[5];
        th = wp[6];
        if (pp == NULL || tw <= 0 || th <= 0 || (int)rd16(bp, 0x04) != tw * 8 || (int)rd16(bp, 0x06) != th * 8
            || !bw_ds_game_ptr(pp) || !bw_ds_game_ptr(pp + (size_t)tw * (size_t)th * 32u - 1u)) {
            return NULL;
        }
    }
    {
        u32 layer = BMP_WIN_GetBgLayer(win);
        u32 dispcnt = bw_io_read32(layer < 4u ? 0x04000000u : 0x04001000u);

        if ((dispcnt & (0x100u << (layer & 3u))) == 0) {
            return NULL;
        }
    }
    bmp = (const u8 *)BMP_WIN_GetBmp(win);
    if (bmp == NULL || rdp(bmp, 0x00) == NULL) {
        return NULL;
    }
    bw = (int)rd16(bmp, 0x04);
    bh = (int)rd16(bmp, 0x06);
    if (bw <= 0 || bh <= 0 || bw > 256 || bh > 64) {
        return NULL;
    }
    return bmp;
}

/* The same as a picture for a theme's page, and its lines of 16 rows. */
const void *party_message_picture(u32 since, int *lines)
{
    const u8 *bmp = message_bitmap(since);

    *lines = bmp != NULL ? (int)rd16(bmp, 0x06) / 16 : 0;
    return bmp;
}

int party_game_message(EidosUiCtx *c, u32 since, int x, int y, int w, int h)
{
    const u8 *bmp = message_bitmap(since), *px;
    int bw, bh, cnt[16] = { 0 }, ground = 0, ink = -1, xx, yy, i;

    if (bmp == NULL) {
        return 0;
    }
    px = rdp(bmp, 0x00);
    bw = (int)rd16(bmp, 0x04);
    bh = (int)rd16(bmp, 0x06);
    for (yy = 0; yy < bh; yy++) {
        for (xx = 0; xx < bw; xx++) {
            cnt[ui_tile4_px(px, bw, xx, yy)]++;
        }
    }
    for (i = 1; i < 16; i++) {
        if (cnt[i] > cnt[ground]) {
            ground = i;
        }
    }
    /* the letters are colour 1 (the evolution prints with
     * GF_FONT_SetTextColor(1, 2, 15), and so do most windows); the most
     * used other colour when the window has no colour 1 */
    if (ground != 1 && cnt[1] > 0) {
        ink = 1;
    } else {
        for (i = 0; i < 16; i++) {
            if (i != ground && cnt[i] > 0 && (ink < 0 || cnt[i] > cnt[ink])) {
                ink = i;
            }
        }
    }
    if (ink < 0) {
        return 0;                       /* an empty window: no message */
    }
    {
        u32 ink_c = UI_WHITE, sh_c = UI_EDGE;

        if (ui_theme_active()->textbox != NULL) {
            /* a theme's own message box, the letters in its colours */
            u32 fill, edge;

            ui_theme_active()->textbox(c, UI_TEXTBOX_NARRATION | 16, x, y, w, h, &fill, &edge, &ink_c, &sh_c);
        } else {
            ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 225);
        }
        for (yy = 0; yy < bh && yy + 4 < h; yy++) {
            for (xx = 0; xx < bw && xx + 10 < w; xx++) {
                int v = ui_tile4_px(px, bw, xx, yy);

                if (v != ground) {
                    ui_fill(c, x + 10 + xx, y + (h - bh) / 2 + yy, 1, 1, v == ink ? ink_c : sh_c, 255);
                }
            }
        }
    }
    return 1;
}

static u32 g_evo_since;
static int g_evo_seen;

static void evolution_reset(void)
{
    g_evo_seen = 0;
}

static void evolution_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    EidosUiRect all;
    const void *sc = party_evo_scene();

    /* When the evolution teaches a move the game asks on the bottom screen:
     * FORGET or KEEP OLD MOVES (drawn here), then the moves, in the battle's
     * party list after a battle (its page, below) or in the summary after a
     * Rare Candy (the summary's recipe). */
    if (sc != NULL && rds32(sc, SC_STATE) == 28 &&
        eidos_ui_plist_outside(c, view, in, rdp(sc, SC_TCB), (const u8 *)sc + SC_PLISTHOST)) {
        view->hide_2d = 1;          /* the scene's message box under it */
        return;
    }
    /* the scene across the window, as a battle: the game's message box
     * (its 2D) is not shown, its message is in the interface's box, where
     * the battle has its own */
    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    view->hide_2d = 1;
    view->spare_world = 1;      /* the party list after it shows the field */
    if (!g_evo_seen) {
        if (eidos_text_last_window != NULL) {
            (void)eidos_text_last_window(&g_evo_since);  /* printed before the scene: not its */
        }
        g_evo_seen = 1;
    }
    {
        int cw = c->canvas->w, ch = c->canvas->h, bw = cw * 2 / 3;
        static const char *const hints[] = { "A", "Next" };
        static const u32 keys[] = { BW_KEY_A };
        static const char *const hints_yn[] = { "A", "Choose", ARROWS, "Move" };
        static const u32 keys_yn[] = { BW_KEY_A, 0 };
        int state = sc != NULL ? rds32(sc, SC_STATE) : 0;

        /* not while the list opens and closes (states 27 to 30): the
         * question stays in the window, under the game's fade */
        if (state < 27 || state > 30) {
            (void)party_game_message(c, g_evo_since, (cw - bw) / 2, ch - ui_bar_h(c) - 6 - 40, bw, 40);
        }
        if (state == 22) {
            evolution_yesno(c, sc, (cw - bw) / 2, ch - ui_bar_h(c) - 6 - 40, bw);
            draw_hints(c, hints_yn, keys_yn, 2);
            return;
        }
        draw_hints(c, hints, keys, 1);
    }
    all.x = 0;
    all.y = 0;
    all.w = c->canvas->w;
    all.h = c->canvas->h;
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    } else if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

const EidosUiRecipe party_recipe_evolution = {
    "evolution", evolution_match, evolution_run, evolution_reset, 0
};
