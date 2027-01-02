/*
 * engine/ui/menus/relearn.c -- the move relearner and the move tutors.
 */

#include "menus.h"
#include "../theme_pages.h"
#include "relearn.h"

/* ------------------------------------------------------------------ */
/* The move relearner and the move tutors                              */
/* ------------------------------------------------------------------ */

/*
 * The move relearner (overlay 173, ov173/poke_summary_main.c, opened by
 * SCRCMD_PROC_CallMoveRelearn; the tutors open the same screen; mock-up
 * "move_relearn"): a window with the moves the Pokemon can learn as tiles
 * (type, name, PP), the chosen one's power, accuracy and text on the
 * right, the game's question as a system box and its YES / NO as a list.
 * A tile taps the game's own row when it is on the game's screen, else
 * the keys move the game's cursor there; the keys stay the game's.
 *
 * PokeSummaryWork (ov173/poke_summary_types.h): mon 0x000 (PokeSummaryMon:
 * moveList 0x10, selectedIndex 0x14 (the highlighted one of the four rows
 * on screen), scrollIndex 0x16 (the top row): the move is the list's
 * scrollIndex + selectedIndex), moveCount 0x1B8,
 * msgWindow 0x1C0, taskMenu 0x1E0.  The lower screen: rows at
 * (128, 80 + 24 * row), back (232, 180).  Move data: WAZA_TOOL_GetParam
 * (0 type, 3 power, 4 accuracy, 5 PP); names a/0/0/2 file 203, texts 202.
 */
#define RL_OVERLAY 173
#define RL_ROWS    6

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param) MN_WEAK;

static int g_rl_target = -1, g_rl_wait, g_rl_last, g_rl_steps, g_rl_take;

void relearn_go(int row, int take)
{
    g_rl_target = row;
    g_rl_take = take;
    g_rl_wait = 0;
    g_rl_last = -1;
    g_rl_steps = 0;
}

/* The keys walk the game's cursor to a row off its screen; the walk
 * stops at the row, when the cursor no longer moves, after as many
 * steps as the list has rows, or when the player presses a key, so it
 * can never hold the screen (#24: it pressed DOWN for ever). */
static void relearn_walk(const EidosUiFrame *in, int sel, int count)
{
    if (g_rl_target >= 0 && in != NULL && in->buttons != 0) {
        g_rl_target = -1;
    }
    if (g_rl_target < 0) {
        return;
    }
    if (g_rl_wait > 0) {
        g_rl_wait--;
    } else if (sel == g_rl_target || g_rl_target >= count || sel == g_rl_last || g_rl_steps > count) {
        if (sel == g_rl_target && g_rl_take) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        g_rl_target = -1;
    } else {
        eidos_ui_press(sel < g_rl_target ? BW_KEY_DOWN : BW_KEY_UP, 2);
        g_rl_last = sel;
        g_rl_steps++;
        g_rl_wait = 6;
    }
}

/* The game closes its task menu and keeps the pointer: it stands only while
 * the screen is in the step that reads it (POKE_SUMMARY_MAIN_UpdateMenu). */
void *relearn_menu(const u8 *w)
{
    enum { STEP_MENU = 4 };
    const void *proc = ui_game_proc();

    return proc != NULL && rd32(proc, PROC_SUBSEQ) == STEP_MENU ? rdp(w, 0x1E0) : NULL;
}

static int relearn_match(void)
{
    const u8 *w = (const u8 *)app_work(RL_OVERLAY);

    return w != NULL && rdp(w, 0x000) != NULL && rdp(rdp(w, 0x000), 0x10) != NULL;
}

static void relearn_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Learn", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static int first;
    const u8 *w = (const u8 *)app_work(RL_OVERLAY), *mon;
    const u16 *moves;
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - 24 < 460 ? cw - 24 : 460, mh = IN_HEAD + RL_ROWS * 30 + 8;
    int mx = (cw - mw) / 2, my, lw, rx, rw, count, sel, scroll, i, y;
    char name[40], line[48];

    (void)in;
    in_view(view);
    if (w == NULL || (mon = (const u8 *)rdp(w, 0x000)) == NULL || (moves = (const u16 *)rdp(mon, 0x10)) == NULL) {
        return;
    }
    count = w[0x1B8];
    if (count <= 0 || count > 64) {
        for (count = 0; count < 64 && moves[count] != 0 && moves[count] != 0xFFFFu; count++) {
        }
    }
    scroll = (int)rd16(mon, 0x16);
    sel = scroll + (int)rd16(mon, 0x14);     /* the move in the whole list */
    if (UI_THEME_PAGE(moves)) {
        relearn_page(c, in, (u8 *)(uintptr_t)w, moves, count, sel);
        relearn_walk(in, sel, count);
        return;
    }
    my = (ch - ui_bar_h(c) - mh - 48) / 2;
    if (my < 4) my = 4;
    menu_in_window(c, "relearn-list", mx, my, mw, mh, NULL);
    if (ui_theme_active_has_frame()) {
        ui_header(c, mx + 3, my + 3, mw - 6, ui_tr("REMEMBER A MOVE"), "", "", UI_SKY);     /* the theme's own head */
    } else {
        ui_text(c, mx + 12, my + 6, ui_tr("REMEMBER A MOVE"), IN_TITLE, IN_SHADOW, UI_FONT_SMALL, 1);
    }
    lw = mw * 11 / 20;
    if (sel < first) first = sel;
    if (sel >= first + RL_ROWS) first = sel - RL_ROWS + 1;
    if (first > count - RL_ROWS) first = count - RL_ROWS;
    if (first < 0) first = 0;
    for (i = 0; i < RL_ROWS && first + i < count; i++) {
        int row = first + i, mv = moves[row], st, dy, type, font;
        char cut[48];
        const char *game = ui_game_text(2, 203, (u32)mv);
        const char *nm = ui_move_name_modern(mv, game);

        st = menu_in_tile(c, mx + 12, my + IN_HEAD + 30 * i, lw - 12, 26, row == sel, &dy);
        snprintf(name, sizeof name, "%s", nm != NULL ? nm : game);
        nm = ui_name_fit(cut, sizeof cut, name, lw - 12 - 50 - 24 - 4, &font);
        ui_text(c, mx + 24, my + IN_HEAD + 30 * i + dy + ui_text_y(26, font), nm, UI_WHITE, IN_SHADOW, font, 1);
        type = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)mv, 0) : 0;
        ui_type_tag(c, mx + lw - 12 - 50, my + IN_HEAD + 30 * i + dy + 7, 46, type);
        if (st & EIDOS_UI_CLICK) {
            if (row >= scroll && row < scroll + 4) {
                eidos_ui_tap(128, 80 + 24 * (row - scroll), 3);
            } else {
                relearn_go(row, 0);
            }
        }
    }
    /* the chosen move: its numbers and its text */
    rx = mx + lw + 6;
    rw = mx + mw - 12 - rx;
    y = my + IN_HEAD;
    if (sel >= 0 && sel < count) {
        int mv = moves[sel], pw, ac, pp;
        int px[3] = { 10, 90, 150 }, vx[3] = { 50, 116, 166 }, j;
        char desc[400];

        pw = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)mv, 3) : 0;
        ac = ui_move_accuracy((u32)mv);
        pp = WAZA_TOOL_GetParam != NULL ? (int)WAZA_TOOL_GetParam((u32)mv, 5) : 0;
        /* the three numbers at their places in a panel of 186 or more;
         * in a narrower one (a tablet's 4:3 canvas) in three equal columns,
         * each value just after its label, so PP stays inside */
        if (rw < 186) {
            static const char *const labs[3] = { "POWER", "ACC", "PP" };

            for (j = 0; j < 3; j++) {
                px[j] = 8 + j * (rw - 12) / 3;
                vx[j] = px[j] + ui_text_w(ui_tr(labs[j]), UI_FONT_SMALL) + 3;
            }
        }
        in_panel(c, rx, y, rw, RL_ROWS * 30 - 34);
        ui_text(c, rx + px[0], y + 6, ui_tr("POWER"), UI_GREY, IN_SHADOW, UI_FONT_SMALL, 1);
        snprintf(line, sizeof line, "%s", pw > 1 ? "" : "---");
        if (pw > 1) snprintf(line, sizeof line, "%d", pw);
        ui_text(c, rx + vx[0], y + 3, line, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
        ui_text(c, rx + px[1], y + 6, ui_tr("ACC"), UI_GREY, IN_SHADOW, UI_FONT_SMALL, 1);
        snprintf(line, sizeof line, "%s", "---");
        if (ac > 0 && ac <= 100) snprintf(line, sizeof line, "%d", ac);
        ui_text(c, rx + vx[1], y + 3, line, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
        ui_text(c, rx + px[2], y + 6, ui_tr("PP"), UI_GREY, IN_SHADOW, UI_FONT_SMALL, 1);
        snprintf(line, sizeof line, "%d", pp);
        ui_text(c, rx + vx[2], y + 3, line, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
        ui_fill(c, rx + 8, y + 20, rw - 16, 1, UI_EDGE, 255);
        flatten(ui_game_text(2, 202, (u32)mv), desc, (int)sizeof desc);
        wrapped(c, rx + 10, y + 26, rw - 20, 13, UI_FONT_SMALL, desc, UI_LIGHT, IN_SHADOW, 6);
    }
    if (menu_in_tile_words(c, rx, my + IN_HEAD + RL_ROWS * 30 - 30, rw, 26, NULL, ui_tr("Back"), 0, 0) & EIDOS_UI_CLICK) {
        eidos_ui_tap(232, 180, 3);
    }
    /* the game's question and its YES / NO: the game prints its messages
     * into BMP window 7 (bmpWindows at 0x004, POKE_SUMMARY_MAIN_
     * StartTextStream); 0x1C0 holds no message, so before, the "Give up?"
     * question after B never showed and its YES / NO could not be
     * answered (#24) */
    {
        const void *mwin = rdp(w, 0x004 + 7 * 4);
        int bh = mwin != NULL ? ui_textbox_h(mwin) : 0;

        if (bh > 0) {
            ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, mx, my + mh + 4, mw, mwin, -1, -1);
        }
        if (relearn_menu(w) != NULL) {
            ui_taskmenu(c, relearn_menu(w), mx + mw, my + mh, UI_CHOICE_SYSTEM);
        }
    }
    relearn_walk(in, sel, count);
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void relearn_reset(void)
{
    g_rl_target = -1;
}

const EidosUiRecipe menu_recipe_relearn = {
    "relearn", relearn_match, relearn_run, relearn_reset, 0
};
