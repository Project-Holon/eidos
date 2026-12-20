/*
 * engine/ui/menus/entree.c -- the Entree (the Entralink's Monolith), and the parts it
 * shares with the Survey Radar.
 */

#include "menus.h"

extern void  *GAME_DATA_GetMyStatus(void *gd) MN_WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) MN_WEAK;

/* ------------------------------------------------------------------ */
/* The Entree (the Entralink's Monolith)                               */
/* ------------------------------------------------------------------ */

/*
 * The Entree's first screen (overlay 71, ov071/monolith_title.c) as a
 * window over the blurred Entralink (mock-up "entree"): the title, Receive
 * Pass Power, Check Status and Back as battle-style tiles.  A tile taps the
 * game's own button, so the game opens what it opens for the stylus; its
 * keys work as they did.  The Pass Power list and the status follow
 * (pass_power_run, entree_status_run).
 *
 * MonolithToolWork (ov071/monolith_tool_types.h): currentScreen 0x134.
 * Its words: a/0/0/2 file 69 (0 the title, 2 and 3 the two buttons).
 */
#define MONO_OVERLAY 71
#define MONO_TITLE   0          /* currentScreen: the first screen        */
#define MONO_POWER   2          /* the Pass Power list                    */
#define MONO_STATUS  3          /* the Entree's status                    */

static int entree_match(void)
{
    const u8 *w = (const u8 *)app_work(MONO_OVERLAY);

    if (w == NULL) {
        return 0;
    }
    if (getenv("EIDOS_UI_ENTREE_LOG") != NULL) {
        static int last = -1;

        if (w[0x134] != last) {
            fprintf(stderr, "eidos: ui entree screen %d\n", w[0x134]);
            last = w[0x134];
        }
    }
    return w[0x134] == MONO_TITLE || w[0x134] == MONO_POWER || w[0x134] == MONO_STATUS;
}

/* A battle sheet tile; returns its hit state. */
int menu_sheet_tile_hit(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int lit)
{
    EidosUiRect r;
    int st, rr;
    u32 col;

    r.x = x; r.y = y; r.w = w; r.h = h;
    st = eidos_ui_hit(r);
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

static void entree_title_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    int cw = c->canvas->w, ch = c->canvas->h, mw, mh = 150, mx, my;
    char name[24] = "", title[160];
    const UiTextTags tags = { .name = name };
    void *gd = game_data();

    (void)in;
    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;
    view->hide_2d = 1;
    if (gd != NULL && GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(GAME_DATA_GetMyStatus(gd)), 8, name, (int)sizeof name, 0);
    }
    (void)ui_bank_text(2, 69, 0, title, (int)sizeof title, UI_TEXT_LINES, &tags);
    mw = cw - 40 < 300 ? cw - 40 : 300;
    mx = (cw - mw) / 2;
    my = (ch - 17 - mh) / 2;
    if (!ui_app_window(c, "entree", &mx, &my, &mw, &mh)) {
        ui_panel(c, mx, my, mw, mh, UI_CUT_TL | UI_CUT_BR, 10, 0x060E1Au, 0x103C5Au, 245);
    }
    ui_text(c, mx + 12, my + 6, title[0] != '\0' ? title : ui_tr("ENTREE"), 0x62BEFFu, 0x313131u, UI_FONT_SMALL, 1);
    ui_fill(c, mx + 10, my + 19, mw - 20, 1, 0x103C5Au, 255);
    {
        /* the keys move the window's own cursor (the game's is on its
         * lower screen); A presses the tile under it */
        static int focus;
        u32 k = eidos_ui_keys_pressed();
        int i, pick = -1;
        const char *labels[3];

        labels[0] = ui_game_text(2, 69, 2);
        labels[1] = ui_game_text(2, 69, 3);
        labels[2] = ui_tr("Back");
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_A);
        if (k & BW_KEY_UP) focus = (focus + 2) % 3;
        if (k & BW_KEY_DOWN) focus = (focus + 1) % 3;
        if (k & BW_KEY_A) pick = focus;
        for (i = 0; i < 3; i++) {
            int st = menu_sheet_tile_hit(c, mx + 12, my + 30 + 36 * i, mw - 24, 30, labels[i],
                                    eidos_ui_keys_lit() && i == focus);

            if (st & EIDOS_UI_CLICK) pick = i;
            if (st & EIDOS_UI_HOVER) focus = i;
        }
        if (pick == 0) eidos_ui_tap(128, 58, 3);
        if (pick == 1) eidos_ui_tap(128, 115, 3);
        if (pick == 2) eidos_ui_press(BW_KEY_B, 2);
    }
    if (ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys) < 0) {
        /* the hints press their own keys */
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/* The window over the world, its title the game's words when they are
 * printed. */
const char *g_menu_in_app = "entree";    /* the screen's name for the theme (ui_app_window) */

void menu_in_window(EidosUiCtx *c, int x, int y, int w, int h, const void *title_bmp)
{
    const char *app = g_menu_in_app;

    g_menu_in_app = "entree";
    if (!ui_app_window(c, app, &x, &y, &w, &h)) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 10, IN_MBODY, IN_MEDGE, 245);
    }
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

/*
 * The Pass Power list (ov071/monolith_power.c, the list on the lower
 * screen, the information on the upper): the powers as tiles on the left,
 * the current power and the chosen one's text on the right, the game's
 * message as a system box under the window and its YES / NO beside it.
 *
 * MonolithListWork (sub proc): entryBitmaps 0x024, entryDisabled 0x1B4,
 * entryCount 0x27C (rows 1 .. count - 2 are powers), messageWindow 0x280,
 * titleWindow 0x284, messagePrinter 0x294 (non-zero while a message is
 * up), cursor 0x2F4 (0xFFFF none), yesNoMenu 0x310 (a TaskMenuWork).
 * MonolithInfoWork (top proc): windows[3] 0x00 (the header, the current
 * power, the chosen power's text).  YES / NO: a/0/0/2 file 69, 30 and 31.
 */
#define MONO_ROWS     5         /* tiles shown at once                    */
#define MONO_NONE     0xFFFFu

static int g_pp_target = -1;    /* the row the keys are moving to          */
static int g_pp_pick;           /* then A                                   */
static int g_pp_wait;
static int g_pp_first = 1;      /* the first row shown                      */
static int g_pp_seen = -1;      /* the game's cursor last frame             */

/* Moves the game's cursor to g_pp_target with its keys (one press every
 * few frames), then presses A when a pick was asked. */
static void pp_drive(const u8 *l)
{
    int cur = (int)rd32(l, 0x2F4);

    if (g_pp_target < 0) {
        return;
    }
    if (rdp(l, 0x294) != NULL || rdp(l, 0x310) != NULL) {
        g_pp_target = -1;
        return;
    }
    if (g_pp_wait > 0) {
        g_pp_wait--;
        return;
    }
    g_pp_wait = 4;
    if (cur == (int)MONO_NONE || cur < g_pp_target) {
        eidos_ui_press(BW_KEY_DOWN, 2);
    } else if (cur > g_pp_target) {
        eidos_ui_press(BW_KEY_UP, 2);
    } else {
        if (g_pp_pick) {
            eidos_ui_press(BW_KEY_A, 2);
        }
        g_pp_target = -1;
        g_pp_pick = 0;
    }
}

static void pass_power_run(EidosUiCtx *c, const u8 *w)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    const u8 *l = (const u8 *)proc_work_of(rdp(w, 0x130));
    const u8 *top = (const u8 *)proc_work_of(rdp(w, 0x12C));
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - 24 < 460 ? cw - 24 : 460;
    int tw = 168, body = MONO_ROWS * 32 - 4, mh = IN_HEAD + body + 10;
    int mx = (cw - mw) / 2, my = (ch - 17 - mh - 48) / 2;
    int count, cur, i, msg, menu, rx, rw, y;
    EidosUiRect wheel;

    if (my < 4) my = 4;
    if (l == NULL || (count = l[0x27C]) < 3 || count > 50) {
        menu_in_window(c, mx, my, mw, mh, NULL);
        return;
    }
    cur = (int)rd32(l, 0x2F4);
    msg = rdp(l, 0x294) != NULL;
    menu = rdp(l, 0x310) != NULL;
    menu_in_window(c, mx, my, mw, mh, win_bmp_of(rdp(l, 0x284)));

    /* the list: keep the game's cursor in view when it moves; the wheel
     * scrolls the tiles */
    if (cur != g_pp_seen && cur != (int)MONO_NONE) {
        if (cur < g_pp_first) g_pp_first = cur;
        if (cur >= g_pp_first + MONO_ROWS) g_pp_first = cur - MONO_ROWS + 1;
    }
    g_pp_seen = cur;
    wheel.x = mx; wheel.y = my; wheel.w = tw + 12; wheel.h = mh;
    g_pp_first -= eidos_ui_wheel(wheel);
    if (g_pp_first > count - 1 - MONO_ROWS) g_pp_first = count - 1 - MONO_ROWS;
    if (g_pp_first < 1) g_pp_first = 1;
    for (i = 0; i < MONO_ROWS; i++) {
        int row = g_pp_first + i, st;

        if (row > count - 2) {
            break;
        }
        st = menu_in_tile_words(c, mx + 12, my + IN_HEAD + 32 * i, tw, 28, rdp(l, 0x24 + 4 * (u32)row), NULL,
                           row == cur, rd32(l, 0x1B4 + 4 * (u32)row) != 0);
        if (!msg && !menu && (st & EIDOS_UI_CLICK)) {
            g_pp_target = row;
            g_pp_pick = 1;
            g_pp_wait = 0;
        }
    }
    if (count - 2 > MONO_ROWS) {
        /* where the shown rows sit in the list */
        int bh = body * MONO_ROWS / (count - 2), by = body * (g_pp_first - 1) / (count - 2);

        ui_fill(c, mx + 12 + tw + 3, my + IN_HEAD, 2, body, UI_EDGE, 255);
        ui_fill(c, mx + 12 + tw + 3, my + IN_HEAD + by, 2, bh, IN_HL, 255);
    }

    /* the current power and the chosen one's words, from the upper screen */
    rx = mx + 12 + tw + 10;
    rw = mx + mw - 12 - rx;
    y = my + IN_HEAD;
    if (top != NULL) {
        const void *h0 = win_bmp_of(rdp(top, 0x00)), *h1 = win_bmp_of(rdp(top, 0x04));
        const void *h2 = win_bmp_of(rdp(top, 0x08));
        int a0 = 0, a1 = 0, a2 = 0, bw;

        ui_letters(NULL, h0, 0, 0, 0, 0, &bw, &a0);
        ui_letters(NULL, h1, 0, 0, 0, 0, &bw, &a1);
        ui_letters(NULL, h2, 0, 0, 0, 0, &bw, &a2);
        in_panel(c, rx, y, rw, 10 + a0 + 6 + a1 + 8);
        ui_letters(c, h0, rx + 10, y + 6, UI_GREY, IN_SHADOW, NULL, NULL);
        ui_letters(c, h1, rx + 10, y + 6 + a0 + 6, UI_WHITE, IN_SHADOW, NULL, NULL);
        y += 10 + a0 + 6 + a1 + 8 + 4;
        if (a2 > 0) {
            in_panel(c, rx, y, rw, a2 + 14);
            ui_letters(c, h2, rx + 10, y + 7, UI_WHITE, IN_SHADOW, NULL, NULL);
        }
    }
    if (menu_in_tile_words(c, rx, my + IN_HEAD + body - 26, rw, 26, NULL, ui_tr("Back"), 0, 0)
        & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_B, 2);
    }

    /* the game's message under the window; YES / NO beside it */
    if (msg) {
        const void *mwin = rdp(l, 0x280);
        int bh = ui_textbox_h(mwin), bw = menu ? mw - 96 : mw, by = my + mh + 4;

        if (bh > 0) {
            EidosUiRect r;

            ui_textbox_draw(c, UI_TEXTBOX_SYSTEM, mx, by, bw, mwin, -1, -1);
            r.x = mx; r.y = by; r.w = bw; r.h = bh;
            if (!menu && (eidos_ui_hit(r) & EIDOS_UI_CLICK)) {
                eidos_ui_press(BW_KEY_A, 2);
            }
        }
        if (menu) {
            const u8 *tm = (const u8 *)rdp(l, 0x310);
            int tcur = tm[0x00], j;

            for (j = 0; j < 2; j++) {
                const char *lab = ui_game_text(2, 69, 30u + (u32)j);
                int st = menu_in_tile_words(c, mx + mw - 92, by + 22 * j, 92, 20, NULL,
                                       lab[0] != '\0' ? lab : (j == 0 ? ui_tr("YES") : ui_tr("NO")),
                                       eidos_ui_keys_lit() && tcur == j, 0);

                if (st & EIDOS_UI_CLICK) {
                    /* TaskMenuWork init 0x20: charPosX 0x30, charPosY 0x31,
                     * width 0x32, height 0x33 (posType 0: the top left) */
                    eidos_ui_tap(tm[0x30] * 8 + tm[0x32] * 4, tm[0x31] * 8 + tm[0x33] * 8 * j + tm[0x33] * 4, 3);
                }
            }
        }
    }
    pp_drive(l);
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

/*
 * The Entree's status (ov071/monolith_title.c, MonolithToolStats on the
 * lower screen): its six windows (the title, the total level, the two
 * versions' levels, the time, the missions, the Pass Powers) in two
 * panels, and Back.
 */
static void entree_status_run(EidosUiCtx *c, const u8 *w)
{
    static const char *const hints[] = { "B", "Back" };
    static const u32 keys[] = { BW_KEY_B };
    const u8 *s = (const u8 *)proc_work_of(rdp(w, 0x130));
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw = cw - 24 < 360 ? cw - 24 : 360;
    int hh[6] = { 0 }, i, bw, pa, pb, mh, mx, my, y;
    const void *b[6];

    for (i = 0; i < 6; i++) {
        b[i] = s != NULL ? win_bmp_of(rdp(s, 4 * (u32)i)) : NULL;
        if (b[i] != NULL) {
            ui_letters(NULL, b[i], 0, 0, 0, 0, &bw, &hh[i]);
        }
    }
    pa = 8 + hh[1] + 6 + hh[2] + 8;
    pb = 8 + hh[3] + 5 + hh[4] + 5 + hh[5] + 8;
    mh = IN_HEAD + pa + 6 + pb + 6 + 26 + 10;
    mx = (cw - mw) / 2;
    my = (ch - 17 - mh) / 2;
    menu_in_window(c, mx, my, mw, mh, b[0]);
    y = my + IN_HEAD;
    in_panel(c, mx + 12, y, mw - 24, pa);
    ui_letters(c, b[1], mx + 22, y + 8, UI_WHITE, IN_SHADOW, NULL, NULL);
    ui_letters(c, b[2], mx + 22, y + 8 + hh[1] + 6, UI_WHITE, IN_SHADOW, NULL, NULL);
    y += pa + 6;
    in_panel(c, mx + 12, y, mw - 24, pb);
    ui_letters(c, b[3], mx + 22, y + 8, UI_WHITE, IN_SHADOW, NULL, NULL);
    ui_letters(c, b[4], mx + 22, y + 8 + hh[3] + 5, UI_WHITE, IN_SHADOW, NULL, NULL);
    ui_letters(c, b[5], mx + 22, y + 8 + hh[3] + 5 + hh[4] + 5, UI_WHITE, IN_SHADOW, NULL, NULL);
    y += pb + 6;
    if (menu_in_tile_words(c, mx + 12, y, mw - 24, 26, NULL, ui_tr("Back"), eidos_ui_keys_lit(), 0)
        & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    ui_hints(c, ch - ui_bar_h(c), cw, hints, 1, keys);
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void entree_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *w = (const u8 *)app_work(MONO_OVERLAY);

    if (w == NULL) {
        return;
    }
    if (w[0x134] == MONO_TITLE) {
        entree_title_run(c, view, in);
        return;
    }
    in_view(view);
    if (w[0x134] == MONO_POWER) {
        pass_power_run(c, w);
    } else {
        g_pp_target = -1;
        entree_status_run(c, w);
    }
}

static void entree_reset(void)
{
    g_pp_target = -1;
    g_pp_seen = -1;
}

const EidosUiRecipe menu_recipe_entree = {
    "entree", entree_match, entree_run, entree_reset, 0
};
