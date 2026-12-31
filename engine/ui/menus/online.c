/*
 * engine/ui/menus/online.c -- the C-Gear's ONLINE page and the GAME SYNC scene.
 */

#include "menus.h"
#include "../theme_pages.h"

extern u32    POKE_TOOL_GetPartyValue(void *pp, u32 param, u32 arg) MN_WEAK;
#include "../core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

/* ------------------------------------------------------------------ */
/* The C-Gear's ONLINE page and GAME SYNC's scene                      */
/* ------------------------------------------------------------------ */

/*
 * online: the C-Gear's ONLINE menu and, after it, GAME SYNC's scene.  Both
 * are programs of overlay 123 (src/game/ov123/gsync_menu.c, gsync_state.c),
 * told apart by the program's own ProcData.
 *
 * The menu (GsyncMenuWork): the state's function 0x00, msgWin 0x224 (kept
 * when the message is taken off the screen: the state says whether it is
 * up), taskMenu 0x238 (YES and NO; it takes no keys).  Its three buttons are
 * GAME SYNC, the Wi-Fi settings and the return arrow.  The Wi-Fi settings
 * are Nintendo's own program (overlay 16), which the port does not have:
 * they are not offered.
 *
 * The scene (GsyncStateWork): the Pokemon 0x0C, the pictures 0x14
 * (GsyncDispWork: the actors at 0x74, the Pokemon's the 14th; particles of
 * 0x18 at 0x40F4: 20 items, then 10 Pokemon, one of each drifting at a
 * time), the words 0x18 (GsyncMessageWork: mainWindow 0x44, subWindow 0x48),
 * confirmMenu 0x1C.
 *
 * The words are the game's: a/0/0/2 member 39, 0 GAME SYNC, 42 what it is.
 *
 * The login every Wi-Fi feature uses (overlay 115, wifilogin_proc.c and
 * wifilogin_message.c; two programs: the login, and the goodbye after it)
 * is the same scene with the game's sleeping Musharna.  Login work
 * (WifiloginWork): task 0x30 (while YES and NO are up), disp 0x34, message
 * 0x38, state 0x40 (its mode 0x04: 1 the dream world's page with Musharna,
 * 0 the plain page of GTS and the Wi-Fi Club, whose question is a BmpMenu:
 * row 0x2D).  Goodbye (WifiloginMsgWork): task 0x00, disp 0x04,
 * message 0x08, state 0x10.  WifiloginMsg: window 0x2C (short, the words
 * come in one by one), window2 0x30 (long), task 0x54 (its menu 0x74, its
 * BmpMenu 0x78, the answer 0x7C, -1 until then); a
 * window is up while the tile map of its BG holds its tiles.
 * WifiloginDisp: mode 0x08, actors 0x99C (Musharna, its shadow).  The connection error
 * (net_err.c, GFL_NET_ERR_ShowSimpleScreen) stops the program while it is
 * up: an error is recorded (NetErrWork 0x5C), the upper screen shows BG1
 * alone and the lower one nothing (its icon's window and sprites at most).
 */
#define GS_OVERLAY 123
#define WL_OVERLAY_LOGIN 115
#define GS_PARTICLES 0x40F4u

extern void *bw_dsref_ov000_d_021DA674 MN_WEAK;        /* the menu's ProcData */
extern void *bw_dsref_ov000_d_021DA838 MN_WEAK;        /* GAME SYNC's */
extern void *bw_dsref_gNetSaveMainProc MN_WEAK;         /* the login's ProcData */
extern void *bw_dsref_gNetSaveRetryProc MN_WEAK;        /* the goodbye's */
extern void *bw_dsref_gNetErrWork MN_WEAK;
extern void *GAMESYSTEM_GetEvent(void *gameSystem) MN_WEAK;
extern int   ov006_EVENT_WIFICLUB_Main(void *ev, int *seq, void *work) MN_WEAK;
extern u32   GFL_NET_ERR_GetMessageId(void *info, u32 a) MN_WEAK;
extern void ov123_GSYNC_MENU_StateOpenConfirmMenu(void *) MN_WEAK;
extern void ov123_GSYNC_MENU_StateConfirmSelect(void *) MN_WEAK;
extern void ov123_GSYNC_MENU_StateSaveStart(void *) MN_WEAK;
extern void ov123_GSYNC_MENU_StateSaveFinish(void *) MN_WEAK;
extern void ov123_GSYNC_MENU_StateWaitTouchAfterMessage(void *) MN_WEAK;
extern void ov123_GSYNC_MENU_StateButtonsActive(void *) MN_WEAK;

static int g_on_cur;                    /* the answer chosen by the keys (the game's menu takes none) */
static const void *g_on_menu;

/* The login's program, past its start: the game's own, or the Wi-Fi Club's,
 * which its event runs (EVENT_WIFICLUB_Main's steps 10 and 31, the program
 * list at 0x1C of its work). */
static void *login_proc(void)
{
    void *gs = MN_GAME && bw_overlay_is_loaded(WL_OVERLAY_LOGIN) ? ui_game_system() : NULL;
    void *ev, *cur;
    int k;

    if (gs == NULL || &bw_dsref_gNetSaveMainProc == NULL || &bw_dsref_gNetSaveRetryProc == NULL) {
        return NULL;
    }
    for (k = 0; k < 2; k++) {
        cur = NULL;
        if (k == 0) {
            cur = ui_procsys_top(rdp(gs, GAMESYS_PROCSYS));
        } else if (GAMESYSTEM_GetEvent != NULL && ov006_EVENT_WIFICLUB_Main != NULL && (ev = GAMESYSTEM_GetEvent(gs)) != NULL
                   && (uintptr_t)rdp(ev, 0x04) == (uintptr_t)ov006_EVENT_WIFICLUB_Main
                   && (rd32(ev, 0x08) == 10u || rd32(ev, 0x08) == 31u) && rdp(ev, 0x0C) != NULL) {
            void *sys = rdp(rdp(ev, 0x0C), 0x1C);

            cur = sys != NULL ? rdp(sys, 0x08) : NULL;
        }
        if (cur != NULL && rd32(cur, 0x04) == WL_OVERLAY_LOGIN && rd32(cur, 0x08) == 2u && rdp(cur, 0x14) != NULL
            && (rdp(cur, 0x00) == bw_dsref_gNetSaveMainProc || rdp(cur, 0x00) == bw_dsref_gNetSaveRetryProc)) {
            return cur;
        }
    }
    return NULL;
}

/* 0 none of the programs, 1 the menu, 2 GAME SYNC, 3 the login, 4 the goodbye. */
static int online_program(void)
{
    void *cur, *lp = login_proc();
    const void *data;

    if (lp != NULL) {
        return rdp(lp, 0x00) == bw_dsref_gNetSaveMainProc ? 3 : 4;
    }
    cur = app_work(GS_OVERLAY) != NULL ? ui_game_proc() : NULL;
    data = cur != NULL ? rdp(cur, 0x00) : NULL;
    if (data == NULL || &bw_dsref_ov000_d_021DA674 == NULL || &bw_dsref_ov000_d_021DA838 == NULL) {
        return 0;
    }
    return data == bw_dsref_ov000_d_021DA674 ? 1 : data == bw_dsref_ov000_d_021DA838 ? 2 : 0;
}

static int online_match(void)
{
    return online_program() != 0;
}

/* The stars of GAME SYNC's night, the same every time. */
static void online_stars(EidosUiCtx *c, int x, int y, int w, int h)
{
    static const u8 at[10][2] = { { 8, 20 }, { 19, 44 }, { 29, 16 }, { 40, 34 }, { 64, 18 }, { 75, 40 }, { 85, 22 }, { 94, 52 },
                                  { 13, 70 }, { 91, 78 } };
    int i;

    for (i = 0; i < 10; i++) {
        int sx = x + w * at[i][0] / 100, sy = y + h * at[i][1] / 100;

        ui_fill(c, sx - 1, sy, 3, 1, UI_RAW(0xB070F0u), 160);
        ui_fill(c, sx, sy - 1, 1, 3, UI_RAW(0xB070F0u), 160);
        ui_fill(c, sx, sy, 1, 1, UI_RAW(0xFFFFFFu), 255);
    }
}

/* eidos's own drawing: WIRELESS's panel, header and tiles in the channel's blue; GAME SYNC in the DS's violet. */
static void online_kosmos(EidosUiCtx *c, UiOnline *m)
{
    const u32 blue = 0x2F7FE8u, violet = 0xB070F0u;
    int cw = c->canvas->w - c->safe_l - c->safe_r, avail = c->canvas->h - ui_bar_h(c) - c->safe_t;
    int w = cw - 16 < 340 ? cw - 16 : 340, x = c->safe_l + (cw - w) / 2, y, h, i, mh = 0, mw = 0;

    if (m->msg != NULL) {
        (void)ui_letters(NULL, m->msg, 0, 0, 0, 0, &mw, &mh);
    }
    if (m->letter) {
        int bx;

        ui_online_letter(NULL, m, 0, 0, 0, 0, &mw, &mh);
        w = mw + 40 > w ? (mw + 40 < cw - 16 ? mw + 40 : cw - 16) : w;
        x = c->safe_l + (cw - w) / 2;
        h = 34 + mh + 14 + (m->answer[0] != NULL ? 30 : 0);
        y = c->safe_t + (avail - h) / 2;
        ui_panel(c, x, y, w, h, CUT_DEF, 10, 0x0C0818u, 0x3C2466u, 250);
        ui_header(c, x + 4, y + 4, w - 8, m->name, NULL, NULL, violet);
        ui_online_letter(c, m, x + 18, y + 34, UI_WHITE, UI_INK, NULL, NULL);
        if (m->busy) {
            ui_spinner(c, x + w - 30, y + h - 28, (int)(m->frame / 4u), violet);
        }
        bx = x + w - 12;
        for (i = 1; i >= 0 && m->answer[0] != NULL; i--) {
            int bw = ui_text_w(m->answer[i], UI_FONT_LARGE) + 22 < 50 ? 50 : ui_text_w(m->answer[i], UI_FONT_LARGE) + 22;

            m->answer_box[i].x = bx - bw;
            m->answer_box[i].y = y + h - 32;
            m->answer_box[i].w = bw;
            m->answer_box[i].h = 22;
            menu_pill(c, bx - bw, y + h - 32, bw, 22, m->answer[i], m->cur == i, UI_CYAN, UI_CYAN2, UI_FONT_LARGE);
            bx -= bw + 6;
        }
        return;
    }
    if (m->scene) {
        const int sh = 100;
        int sx, sy, r;

        h = 32 + sh + 8 + 34 + 14;
        y = c->safe_t + (avail - h) / 2;
        sx = x + 12;
        sy = y + 32;
        ui_panel(c, x, y, w, h, CUT_DEF, 10, 0x0C0818u, 0x3C2466u, 250);
        ui_header(c, x + 4, y + 4, w - 8, m->name, NULL, NULL, violet);
        ui_panel(c, sx, sy, w - 24, sh, CUT_DEF, 8, UI_RAW(0x1C1038u), UI_RAW(0x6C44A8u), 255);
        for (i = 1; i < sh - 1; i++) {
            /* its night, lighter to the ground, inside the cut corners */
            int l = i < 8 ? 8 - i : 0, rr = sh - 1 - i < 8 ? 8 - (sh - 1 - i) : 0;

            ui_fill(c, sx + 1 + l, sy + i, w - 26 - l - rr, 1,
                    UI_RAW(((0x1Cu + (0x4Au - 0x1Cu) * (u32)i / sh) << 16) | ((0x10u + (0x30u - 0x10u) * (u32)i / sh) << 8)
                           | (0x38u + (0x9Au - 0x38u) * (u32)i / sh)), 255);
        }
        online_stars(c, sx, sy, w - 24, sh);
        for (r = 0; r < 4; r++) {
            ui_ellipse(c, x + w / 2 - 58 + r * 2, sy + 70 + r, 116 - r * 4, 25 - r * 2, UI_RAW(0xC898FFu), UI_NONE, r == 3 ? 255 : 70);
        }
        for (i = 0; i < UI_ONLINE_DRIFT; i++) {
            if (m->drift[i].im != NULL) {
                ui_online_stand(c, m->drift[i].im, sx + (w - 24) * m->drift[i].x / 256, sy + 24 + m->drift[i].y * sh / 100, 1);
            }
        }
        if (m->mon != NULL) {
            ui_online_stand(c, m->mon, x + w / 2, sy + 84, m->mon_k);
        }
        if (m->msg != NULL) {
            (void)ui_letters(c, m->msg, x + 18, sy + sh + 10, UI_WHITE, UI_INK, NULL, NULL);
        }
        if (m->busy) {
            ui_spinner(c, x + w - 34, sy + sh + 12, (int)(m->frame / 4u), violet);
        }
        return;
    }
    {
        int lines = ui_online_line(NULL, 0, 0, w - 24 - 30, m->line, 0, -1, 11, 0), th = 32 + lines * 11 + 6;
        int bar = mh + 16 < 36 ? 36 : mh + 16;

        h = 34 + th + 12;
        y = c->safe_t + (avail - h) / 2 - (m->msg != NULL ? (bar + 8) / 2 : 0);
        ui_panel(c, x, y, w, h, CUT_DEF, 10, 0x060E1Au, 0x103C5Au, 250);
        ui_header(c, x + 4, y + 4, w - 8, m->title, NULL, NULL, blue);
        m->tile.x = x + 12;
        m->tile.y = y + 34;
        m->tile.w = w - 24;
        m->tile.h = th;
        ui_panel(c, m->tile.x, m->tile.y, m->tile.w, th, CUT_DEF, 8, m->lit ? 0x12305Cu : UI_BODY2, m->lit ? blue : UI_EDGE, 250);
        /* the channel's colour along the tile's left edge and its cut corner */
        for (i = 4; i < th - 4; i++) {
            int in = i < 9 ? 9 - i : 0;

            ui_fill(c, m->tile.x + 4 + in, m->tile.y + i, 4, 1, blue, 255);
        }
        ui_text(c, m->tile.x + 18, m->tile.y + 9, m->name, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
        (void)ui_online_line(c, m->tile.x + 18, m->tile.y + 29, w - 24 - 30, m->line, UI_LIGHT, UI_INK, 11, 0);
        if (m->msg != NULL) {
            int by = y + h + 8, right = x + w - 12;

            ui_fill(c, m->tile.x, m->tile.y, m->tile.w, th, 0x000000u, 90);
            ui_panel(c, x, by, w, bar, CUT_DEF, 6, UI_BODY, UI_EDGE2, 250);
            for (i = 4; i < bar - 4; i++) {
                int in = i < 8 ? 8 - i : 0;

                ui_fill(c, x + 4 + in, by + i, 4, 1, UI_CYAN, 255);
            }
            (void)ui_letters(c, m->msg, x + 18, by + (bar - (mh < 15 ? 13 : mh)) / 2, UI_WHITE, UI_INK, NULL, NULL);
            for (i = 1; i >= 0 && m->answer[0] != NULL; i--) {
                int bw = ui_text_w(m->answer[i], UI_FONT_LARGE) + 22 < 50 ? 50 : ui_text_w(m->answer[i], UI_FONT_LARGE) + 22;

                m->answer_box[i].x = right - bw;
                m->answer_box[i].y = by + (bar - 22) / 2;
                m->answer_box[i].w = bw;
                m->answer_box[i].h = 22;
                menu_pill(c, right - bw, m->answer_box[i].y, bw, 22, m->answer[i], m->cur == i, UI_CYAN, UI_CYAN2, UI_FONT_LARGE);
                right -= bw + 6;
            }
            if (m->busy) {
                ui_spinner(c, right - 16, by + (bar - 14) / 2, (int)(m->frame / 4u), UI_CYAN);
            }
        }
    }
}

static void login_run(EidosUiCtx *c, const EidosUiFrame *in, const u8 *w, int program, UiOnline *m, u32 edge, int pressed)
{
    static const UiSheet sheet = { "a/1/4/3", 9, 3, 12, 25 };
    static const char *const h_next[] = { "A", "Next" }, *const h_ask[] = { "A", "Choose", "B", "Back" };
    static char err[400];
    const UiThemeOps *th = ui_theme_active();
    const u8 *msg = (const u8 *)rdp(w, program == 3 ? 0x38 : 0x08), *disp = (const u8 *)rdp(w, program == 3 ? 0x34 : 0x04);
    const u8 *ew = &bw_dsref_gNetErrWork != NULL ? (const u8 *)bw_dsref_gNetErrWork : NULL;
    static int want = -1;
    const void *menu = NULL, *list = NULL;
    u32 planes = (bw_io_read32(0x04000000u) >> 8) & 0x1Fu, sub = (bw_io_read32(0x04001000u) >> 8) & 0x1Fu;
    int i, hit, failed = ew != NULL && rd32(ew, 0x5C) != 0u && (planes & 0xFu) == 2u && (sub == 0u || sub == 0x12u);

    m->title = m->name = "Wi-Fi";
    if (failed && GFL_NET_ERR_GetMessageId != NULL) {
        /* the connection error's words, as the game prints them: the message, with the error's number */
        char num[12];
        const char *slots[1] = { num };

        snprintf(num, sizeof num, "%05d", (int)rd32(ew, 0x48));
        ui_game_text_fill(2, 0xE8, GFL_NET_ERR_GetMessageId((void *)(uintptr_t)(ew + 0x48), rd32(ew, 0x60)), slots, 1, err, (int)sizeof err);
        m->text = err;
        m->letter = 1;
    } else if (msg != NULL) {
        if (ui_bmpwin_up(rdp(msg, 0x30))) {
            m->msg = ui_bmpwin_bmp(rdp(msg, 0x30));
            m->letter = 1;
        } else if (ui_bmpwin_up(rdp(msg, 0x2C))) {
            m->msg = ui_bmpwin_bmp(rdp(msg, 0x2C));
            m->busy = rdp(msg, 0x80) != NULL;           /* its time mark */
        }
        if (rdp(w, program == 3 ? 0x30 : 0x00) != NULL) {
            if (rd32(msg, 0x54) == 0u) {
                menu = rdp(msg, 0x74);
                menu = ui_taskmenu_count(menu) == 2 ? menu : NULL;
            } else if (rd32(msg, 0x7C) == 0xFFFFFFFFu) {
                list = rdp(msg, 0x78);
            }
        }
        if (disp != NULL && rd32(disp, 0x08) == 1u) {
            m->mon = ui_dsmap_picture(rdp(disp, 0x99C), &sheet);
            m->mon_k = 1;
        } else {
            m->letter = 1;
        }
    }
    if (menu != NULL || list != NULL) {
        m->answer[0] = ui_game_text(2, 0xE8, 28);
        m->answer[1] = ui_game_text(2, 0xE8, 29);
        m->cur = menu != NULL ? *(const u8 *)menu != 0 : ((const u8 *)list)[0x2D] != 0;
        m->letter = 1;
    }
    if (list == NULL) {
        want = -1;
    } else if (want >= 0) {
        /* the list's cursor moves by keys only: to the answer tapped, then A */
        eidos_ui_press(m->cur == want ? BW_KEY_A : want ? BW_KEY_DOWN : BW_KEY_UP, 4);
        want = m->cur == want ? -1 : want;
    }
    if (th != NULL && th->online != NULL) {
        th->online(c, m);
    } else {
        online_kosmos(c, m);
    }
    if (m->answer[0] != NULL) {
        hit = menu_hint_bar(c, in, h_ask, 2);
        for (i = 0; i < 2; i++) {
            if (eidos_ui_hit(m->answer_box[i]) & EIDOS_UI_CLICK) {
                if (menu != NULL) {
                    ui_taskmenu_tap(menu, i);
                } else {
                    want = i;
                }
            }
        }
        if (hit == 0) {
            eidos_ui_press(BW_KEY_A, 4);
        } else if (hit == 1 || eidos_ui_right_click()) {
            eidos_ui_press(BW_KEY_B, 4);
        }
        return;
    }
    hit = menu_hint_bar(c, in, h_next, failed || (m->letter && !m->busy && m->msg != NULL) ? 1 : 0);
    (void)edge;
    if (hit == 0 || (pressed && (failed || (m->letter && !m->busy && m->msg != NULL)))) {
        eidos_ui_press(BW_KEY_A, 4);
    }
}

static UiOnlinePage g_on_page;          /* the ONLINE page, when the theme draws it whole */

/* Draws the theme's page from the same model; returns the hint that was tapped, or -1. */
static int online_page(EidosUiCtx *c, const EidosUiFrame *in, const UiOnline *o)
{
    UiOnlinePage *m = &g_on_page;
    static char clock[8];
    static u32 seen, opened;
    int i;

    if (in->frame - seen > 2u) {
        memset(m, 0, sizeof *m);
        opened = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, o->title, "", clock, (int)sizeof clock);
    m->button.label = o->name;
    m->button.words = o->line;
    m->button.lit = o->msg == NULL;
    m->said = o->msg;
    m->busy = o->busy;
    memset(&m->ask, 0, sizeof m->ask);
    m->ask.n = m->ask.total = o->answer[0] != NULL ? 2 : 0;
    m->ask.cur = o->cur;
    for (i = 0; i < m->ask.n; i++) {
        m->ask.label[i] = o->answer[i];
    }
    m->hints.n = 0;
    m->hints.right = "";
    if (!o->busy) {
        ui_page_hint(&m->hints, "A", ui_tr("Choose"));
        ui_page_hint(&m->hints, "B", ui_tr("Back"));
    }
    ui_theme_pages()->online(c, m);
    return ui_page_hints_tapped(&m->hints);
}

static void online_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const h_page[] = { "A", "Choose", "B", "Back" };
    static const char *const h_next[] = { "A", "Next" };
    const UiThemeOps *th = ui_theme_active();
    int program = online_program();
    void *lp = program >= 3 ? login_proc() : NULL, *w = lp != NULL ? rdp(lp, 0x14) : app_work(GS_OVERLAY);
    static u32 last;
    u32 edge = eidos_ui_keys_seen(&last);
    UiOnline m;
    int i, hit, scene = program >= 2, px, py, pressed = 0, released;

    g_menu_frame = in->frame;
    menu_pend_pump();
    (void)eidos_ui_pointer(&px, &py, &pressed, &released);
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;      /* an app: the field is not running */
    view->hide_2d = 1;
    if (w == NULL) {
        return;
    }
    memset(&m, 0, sizeof m);
    m.scene = scene;
    m.frame = in->frame;
    m.title = ui_tr("ONLINE");
    m.name = wl_game_word(0, "GAME SYNC");
    m.line = ui_game_text(2, 39, 42);
    m.lit = 1;
    m.mon_k = 2;
    if (program >= 3) {
        login_run(c, in, w, program, &m, edge, pressed);
        return;
    }
    if (scene) {
        const u8 *disp = (const u8 *)rdp(w, 0x14), *words = (const u8 *)rdp(w, 0x18);
        const u8 *mon = (const u8 *)rdp(w, 0x0C);
        void *menu = rdp(w, 0x1C);
        int k;

        if (words != NULL && rdp(words, 0x44) != NULL) {
            m.msg = ui_bmpwin_bmp(rdp(words, 0x44));
        }
        if (disp != NULL && mon != NULL && rdp(disp, 0x74u + 13u * 4u) != NULL && POKE_TOOL_GetPartyValue != NULL) {
            m.mon = ui_mon_icon((u16)POKE_TOOL_GetPartyValue((void *)(uintptr_t)mon, PARAM_SPECIES, 0),
                                (u8)POKE_TOOL_GetPartyValue((void *)(uintptr_t)mon, PARAM_FORM, 0),
                                (int)POKE_TOOL_GetPartyValue((void *)(uintptr_t)mon, PARAM_GENDER, 0), (int)(in->frame / 24u) & 1);
        }
        for (k = 0; disp != NULL && k < 30; k++) {
            const u8 *p = disp + GS_PARTICLES + (size_t)k * 0x18u;
            int slot = k < 20 ? 0 : 1;

            if (rd16(p, 0x0E) != 0 && rd16(p, 0x16) == 0 && rdp(p, 0x00) != NULL && rd16(p, 0x10) != 0) {
                m.drift[slot].im = slot == 0 ? ui_item_icon((u16)rd16(p, 0x10))
                                             : ui_mon_icon((u16)rd16(p, 0x10), (u8)rd16(p, 0x12), rd16(p, 0x14), 0);
                m.drift[slot].x = (int)rd16(p, 0x04);
                m.drift[slot].y = (int)((rd16(p, 0x06) + rd16(p, 0x0C)) >> 2);
                m.drift[slot].size = 256;
            }
        }
        if (th != NULL && th->online != NULL) {
            th->online(c, &m);
        } else {
            online_kosmos(c, &m);
        }
        /* the game's YES and NO, when it asks */
        if (menu != NULL) {
            (void)ui_taskmenu(c, menu, c->canvas->w - c->safe_r - 12, c->canvas->h - ui_bar_h(c) - 8, UI_CHOICE_SYSTEM);
        }
        hit = menu_hint_bar(c, in, h_next, 1);
        if (hit == 0 || (menu == NULL && (pressed || (edge & BW_KEY_A)))) {
            tap(128, 96);
        }
        return;
    }

    {
        void *state = rdp(w, 0x00), *menu = rdp(w, 0x238);
        int asks = state == (void *)ov123_GSYNC_MENU_StateConfirmSelect && menu != NULL;
        int up = asks || state == (void *)ov123_GSYNC_MENU_StateOpenConfirmMenu || state == (void *)ov123_GSYNC_MENU_StateSaveStart
                 || state == (void *)ov123_GSYNC_MENU_StateSaveFinish
                 || state == (void *)ov123_GSYNC_MENU_StateWaitTouchAfterMessage;
        int ready = state == (void *)ov123_GSYNC_MENU_StateButtonsActive;
        const int paged = UI_THEME_PAGE(online);

        if (menu != g_on_menu) {
            g_on_menu = menu;
            g_on_cur = 0;
        }
        m.busy = state == (void *)ov123_GSYNC_MENU_StateSaveStart || state == (void *)ov123_GSYNC_MENU_StateSaveFinish;
        if (up && rdp(w, 0x224) != NULL) {
            m.msg = ui_bmpwin_bmp(rdp(w, 0x224));
        }
        if (asks) {
            m.answer[0] = wl_game_word(4, "YES");
            m.answer[1] = wl_game_word(5, "NO");
            if (edge & (BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT)) {
                g_on_cur ^= 1;
            }
        }
        m.cur = g_on_cur;
        if (paged) {
            view->sharp = 1;
            hit = online_page(c, in, &m);
        } else {
            if (th != NULL && th->online != NULL) {
                th->online(c, &m);
            } else {
                online_kosmos(c, &m);
            }
            hit = menu_hint_bar(c, in, h_page, m.busy ? 0 : 2);
        }
        if (asks) {
            for (i = 0; i < 2; i++) {
                int st = paged ? ui_spot_hit(&g_on_page.ask.spot[i]) : eidos_ui_hit(m.answer_box[i]);

                if (st & EIDOS_UI_HOVER) {
                    g_on_cur = i;
                }
                if (st & EIDOS_UI_CLICK) {
                    ui_taskmenu_tap(menu, i);
                }
            }
            if ((edge & BW_KEY_A) || hit == 0) {
                ui_taskmenu_tap(menu, g_on_cur);
            } else if ((edge & BW_KEY_B) || hit == 1 || eidos_ui_right_click()) {
                ui_taskmenu_tap(menu, 1);
            }
        } else if (state == (void *)ov123_GSYNC_MENU_StateWaitTouchAfterMessage) {
            if ((edge & (BW_KEY_A | BW_KEY_B)) || hit >= 0 || pressed) {
                tap(128, 60);
            }
        } else if (ready) {
            if ((edge & BW_KEY_A) || hit == 0
                || ((paged ? ui_spot_hit(&g_on_page.button.spot) : eidos_ui_hit(m.tile)) & EIDOS_UI_CLICK)) {
                tap(128, 80);
            } else if ((edge & BW_KEY_B) || hit == 1 || eidos_ui_right_click()) {
                tap(224, 176);
            }
        }
    }
}

static void online_reset(void)
{
    g_on_cur = 0;
    g_on_menu = NULL;
}

const EidosUiRecipe menu_recipe_online = {
    "online", online_match, online_run, online_reset, 0
};
