/*
 * engine/ui/menus/trade.c -- the in-game trades.
 */

#include "menus.h"

extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) MN_WEAK;
extern void *GAMESYSTEM_GetEvent(void *gameSystem) MN_WEAK;

extern void g2d_hw_hide_main_bgs(u32 mask) MN_WEAK;

extern int ov021_FLD_TRADE_EventMain(void *event, u32 *seq, void *work) MN_WEAK;

const u8 *menu_trade_event_work(void)
{
    void *gs = ui_game_system();
    const u8 *ev = gs != NULL && GAMESYSTEM_GetEvent != NULL ? (const u8 *)GAMESYSTEM_GetEvent(gs) : NULL;
    int depth;

    for (depth = 0; ev != NULL && depth < 6; depth++) {
        if (ov021_FLD_TRADE_EventMain != NULL
            && (uintptr_t)rd32(ev, 4) == (uintptr_t)ov021_FLD_TRADE_EventMain) {
            return (const u8 *)rdp(ev, 0x0C);
        }
        ev = (const u8 *)rdp(ev, 0);
    }
    return NULL;
}

static int trade_match(void)
{
    return app_work(TRADE_OVERLAY) != NULL && menu_trade_event_work() != NULL;
}

void menu_trade_mon(EidosUiCtx *c, void *mon, int x, int y, u32 frame)
{
    int sp, lv, fm;
    const UiImage *ic;
    char name[32], lvt[12];

    if (mon == NULL || POKE_TOOL_GetPartyValue == NULL) {
        return;
    }
    sp = (int)POKE_TOOL_GetPartyValue(mon, 5, 0);
    lv = (int)POKE_TOOL_GetPartyValue(mon, 0x9E, 0);
    fm = (int)POKE_TOOL_GetPartyValue(mon, 0x6F, 0);
    ic = ui_mon_icon((u16)sp, (u8)fm, (frame / 16) & 1);
    if (ic != NULL) {
        ui_image(c, x, y, ic, 1);
    }
    name[0] = '\0';
    ui_species_name(sp, name, (int)sizeof name);
    ui_text(c, x + 34, y + 2, name, UI_WHITE, IN_SHADOW, UI_FONT_LARGE, 1);
    snprintf(lvt, sizeof lvt, ui_trf("Lv. %d"), lv);
    ui_text(c, x + 34, y + 18, lvt, UI_GREY, IN_SHADOW, UI_FONT_SMALL, 1);
}

static void trade_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Next" };
    static const u32 keys[] = { BW_KEY_A };
    const u8 *tw = (const u8 *)app_work(TRADE_OVERLAY), *ew = menu_trade_event_work(), *win;
    int cw = c->canvas->w, ch = c->canvas->h, pw = 240, px = (cw - pw) / 2, py = 6, i;
    EidosUiRect all;

    view->mode = EIDOS_VIEW_WORLD;
    view->hide_2d = 0;
    if (tw == NULL || ew == NULL) {
        return;
    }
    win = (const u8 *)rdp(tw, 0x71C);
    if (win != NULL && ui_bmpwin_bmp(win) != NULL && g2d_hw_hide_main_bgs != NULL && win[2] < 4) {
        g2d_hw_hide_main_bgs(1u << win[2]);
    }
    {
        int fx = px, fy = py, fw = pw, fh = 58;

        if (!ui_app_window(c, "trade-head", &fx, &fy, &fw, &fh)) {
            ui_panel(c, px, py, pw, 58, UI_CUT_TL | UI_CUT_BR, 9, IN_MBODY, IN_MEDGE, 235);
        }
    }
    menu_trade_mon(c, rdp(ew, 0x4C), px + 10, py + 14, in->frame);
    menu_trade_mon(c, rdp(ew, 0x48), px + pw / 2 + 12, py + 14, in->frame);
    for (i = 0; i < 5; i++) {
        ui_fill(c, px + pw / 2 - 6 + i, py + 29 - (4 - i), 1, 2 * (4 - i) + 1, IN_HL, 255);
    }
    if (win != NULL && ui_bmpwin_bmp(win) != NULL) {
        int bh = ui_textbox_h(win), bw = cw - 16 < 300 ? cw - 16 : 300;

        if (bh > 0) {
            ui_textbox_draw(c, UI_TEXTBOX_NARRATION, (cw - bw) / 2, ch - 17 - 6 - bh, bw, win, -1, -1);
        }
    }
    all.x = 0; all.y = 0; all.w = cw; all.h = ch - ui_bar_h(c);
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 1, keys);
}

static void trade_reset(void)
{
}

const EidosUiRecipe menu_recipe_trade = {
    "npc_trade", trade_match, trade_run, trade_reset, 0
};
