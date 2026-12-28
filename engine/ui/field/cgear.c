/*
 * engine/ui/field/cgear.c -- the C-Gear's bar, its panel and the buttons beside it.
 */

#include "field.h"
#include "spoken.h"
#include "cgear_page.h"

static int g_cgear_plain;           /* the theme's C-Gear sheet is the bar carried on: its button is not lit */
static int small_button_w(const char *label, const char *key);
extern void *GAMESYSTEM_GetEvent(void *gameSystem) __attribute__((weak));
extern int ov010_EVENT_SHORTCUT_MENU_MainEvent(void *event, int *seq, void *work) WEAK;
/* (the events it starts: the chosen screen's, and the one back from it) */
extern int ov010_EVENT_SHORTCUT_MENU_ProcEventMain(void *event, int *seq, void *work) WEAK;
extern int ov010_EVENT_SHORTCUT_MENU_ReturnEvent(void *event, int *seq, void *work) WEAK;

/* The game's list is on its screen: the shortcut's event runs (its list slides in, waits, or slides out), or an
 * event under the one that opens the chosen screen or comes back from it (the field's fade to that screen and
 * back).  Not under the events a choice starts on the field itself (the Bicycle, the Dowsing Machine): those
 * stay as they are.  A GameEvent: +0 the event that started it, +4 its function. */
int field_shortcut_any(const FieldNow *f)
{
    u8 *ev;
    int depth;

    if (GAMESYSTEM_GetEvent == NULL) {
        return 0;
    }
    ev = (u8 *)GAMESYSTEM_GetEvent(f->gs);
    if (ev != NULL && ov010_EVENT_SHORTCUT_MENU_MainEvent != NULL
        && (uintptr_t)rd32(ev, 4) == (uintptr_t)ov010_EVENT_SHORTCUT_MENU_MainEvent) {
        return 1;
    }
    for (depth = 0; ev != NULL && depth < 8; depth++) {
        const uintptr_t fn = (uintptr_t)rd32(ev, 4);

        if ((ov010_EVENT_SHORTCUT_MENU_ProcEventMain != NULL && fn == (uintptr_t)ov010_EVENT_SHORTCUT_MENU_ProcEventMain)
            || (ov010_EVENT_SHORTCUT_MENU_ReturnEvent != NULL && fn == (uintptr_t)ov010_EVENT_SHORTCUT_MENU_ReturnEvent)) {
            return 1;
        }
        ev = rdp(ev, 0);
    }
    return 0;
}

/* The shortcut's event: its step, or -1 when it is not the event that runs. */
int field_shortcut_step(const FieldNow *f)
{
    u8 *ev;

    if (GAMESYSTEM_GetEvent == NULL || ov010_EVENT_SHORTCUT_MENU_MainEvent == NULL) {
        return -1;
    }
    ev = (u8 *)GAMESYSTEM_GetEvent(f->gs);
    if (ev == NULL || (uintptr_t)rd32(ev, 4) != (uintptr_t)ov010_EVENT_SHORTCUT_MENU_MainEvent) {
        return -1;
    }
    return (int)rd32(ev, 8);
}

/* The shortcut's event runs, its list opening or up (steps 0 to 4). */
int field_shortcut_event(const FieldNow *f)
{
    const int step = field_shortcut_step(f);

    return step >= 0 && step <= 4;
}

u8 *field_shortcut_now(const FieldNow *f)
{
    u8 *ev, *work, *menu;

    if (GAMESYSTEM_GetEvent == NULL || ov010_EVENT_SHORTCUT_MENU_MainEvent == NULL) {
        return NULL;
    }
    ev = (u8 *)GAMESYSTEM_GetEvent(f->gs);
    if (ev == NULL || (uintptr_t)rd32(ev, 4) != (uintptr_t)ov010_EVENT_SHORTCUT_MENU_MainEvent ||
        (rd32(ev, 8) != 3u && rd32(ev, 8) != 4u)) {
        return NULL;
    }
    work = rdp(ev, 0x0C);
    menu = work != NULL ? rdp(work, 0x0C) : NULL;
    return menu != NULL && rdp(menu, 4) != NULL && rdp(menu, 8) != NULL ? menu : NULL;
}

/* The picture of the item a shortcut row names (the rows are the items'
 * names; an entry that is no item has none). */
const UiImage *field_shortcut_icon(const char *text)
{
    static struct { char name[48]; int item; } cache[8];
    static int n;
    char buf[64];
    int i, id;

    for (i = 0; i < n; i++) {
        if (strcmp(cache[i].name, text) == 0) {
            return cache[i].item > 0 ? ui_item_icon((u16)cache[i].item) : NULL;
        }
    }
    i = n < 8 ? n++ : 0;
    snprintf(cache[i].name, sizeof cache[i].name, "%s", text);
    cache[i].item = 0;
    for (id = 1; id < 639; id++) {
        msg_text(54, (u32)id, buf, (int)sizeof buf);       /* the item names' bank */
        if (strcmp(buf, text) == 0) {
            cache[i].item = id;
            break;
        }
    }
    return cache[i].item > 0 ? ui_item_icon((u16)cache[i].item) : NULL;
}

int g_field_item_btn_x = -1;   /* the top bar's Item button, as last drawn */
int g_field_item_btn_bh;
int g_field_shortcut_open;     /* the shortcut list is up: the bar stays */
int g_field_shortcut_was;      /* it was up last frame */
u32 g_field_shortcut_since;    /* the frame it came up */

void field_bar_trapezoid(EidosUiCtx *c, int cx, int w, int h, int hot)
{
    int y;

    if (ui_theme_active()->clock_tab != NULL) {
        ui_theme_active()->clock_tab(c, cx, w, h, hot);
        return;
    }

    for (y = 0; y < h; y++) {
        int inset = y * 5 / (h > 1 ? h - 1 : 1);
        int x0 = cx - w / 2 + inset, x1 = cx + w / 2 - inset;

        ui_fill(c, x0, y, x1 - x0, 1, hot ? UI_EDGE : UI_BODY, 245);
        ui_fill(c, x0, y, 1, 1, UI_EDGE2, 255);
        ui_fill(c, x1 - 1, y, 1, 1, UI_EDGE2, 255);
    }
    ui_fill(c, cx - w / 2 + 5, h, w - 10, 1, UI_CYAN, 255);
}

int field_small_button(EidosUiCtx *c, int *x, int y, const char *label, int h,
                        const char *key)
{
    int w = small_button_w(label, key);
    EidosUiRect r;
    int st, xx = *x - w;

    r.x = xx;
    r.y = y;
    r.w = w;
    r.h = h;
    st = eidos_ui_hit(r);
    {
        /* lit: under the pointer (the Item button also while its list is open) */
        int lit = (st & EIDOS_UI_HOVER) || (g_field_shortcut_open && strcmp(label, "Item") == 0) ||
                  (g_field_show_cgear == 1 && !g_cgear_plain && strcmp(label, "C-GEAR") == 0);

        if (g_field_show_cgear == 1 && g_cgear_plain && strcmp(label, "C-GEAR") == 0) {
            lit = 0;                    /* its sheet is this button carried on: no lit strip between them */
        }
        UiPart button = { { xx, y, w, h }, lit, 0, 0, 0 };

        if (!ui_part(c, "bar-button", &button)) {
            ui_panel(c, xx, y + 1, w, h - 2, UI_CUT_TL | UI_CUT_BR, 3, lit ? UI_EDGE : UI_BODY, lit ? UI_CYAN : UI_EDGE2,
                     240);
        }
    }
    {
        int tx = xx + 5;

        if (key != NULL) {
            tx += ui_keycap(c, tx, y + (h - 13) / 2, key) + 3;
        }
        ui_text(c, tx, y + ui_text_y(h, UI_FONT_SMALL), ui_tr(label), UI_WHITE, UI_EDGE,
                UI_FONT_SMALL, 1);
    }
    *x = xx - 4;
    return st;
}

/* The C-Gear button as its mark alone (a ring with its bar), for a bar
 * too narrow for the word; the same place and clicks as field_small_button. */
int field_cgear_mark_button(EidosUiCtx *c, int *x, int h)
{
    int w = 20, xx = *x - w, st, cy = h / 2;
    EidosUiRect r;

    r.x = xx;
    r.y = 0;
    r.w = w;
    r.h = h;
    st = eidos_ui_hit(r);
    ui_panel(c, xx, 1, w, h - 2, UI_CUT_TL | UI_CUT_BR, 3,
             (st & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY, (st & EIDOS_UI_HOVER) ? UI_CYAN : UI_EDGE2, 240);
    ui_ellipse(c, xx + 5, cy - 5, 10, 10, UI_BODY, UI_WHITE, 255);
    ui_fill(c, xx + 9, cy - 1, 2, 2, UI_CYAN, 255);
    *x = xx - 4;
    return st;
}

/*
 * The game's own lower screen as a sheet over the world, in the one-screen
 * view: the field's lower screens that have no screen of their own here
 * (the Union Room's, the Entralink's map, the Tag Log).  It stands at 1x on
 * the right, below the bar, in a frame; the pointer held on it is the
 * stylus.  Returns -1 when the canvas is too small for it (the caller falls
 * back to the two screens), else 0.
 */
int field_lower_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int ch, int top)
{
    const int w = 256, h = 192;
    int px, py, mx, my;
    EidosUiRect r;

    if (in->screen_rgba[1] == NULL || cw < w + 12 || ch < top + h + 8) {
        return -1;
    }
    px = cw - w - 6;
    py = top + (ch - top - h) / 2;
    ui_fill(c, px - 3, py - 3, w + 6, h + 6, UI_EDGE, 255);
    ui_fill(c, px - 2, py - 2, w + 4, h + 4, UI_CYAN, 255);
    ui_fill(c, px - 1, py - 1, w + 2, h + 2, UI_INK, 255);
    ui_blit_screen(c, px, py, eidos_ui_screen(in, 1), 0, 0, w, h, 1, 0);
    r.x = px;
    r.y = py;
    r.w = w;
    r.h = h;
    (void)eidos_ui_hit(r);
    if (eidos_ui_held() && eidos_ui_mouse_pos(&mx, &my) && mx >= px && my >= py
        && mx < px + w && my < py + h) {
        eidos_ui_tap(mx - px, my - py, 2);
    }
    return 0;
}

/*
 * The C-Gear's drop-down: a short sheet under the bar, the one-screen
 * stand-in for the C-Gear's lower screen.  A tile for each button of the
 * game's own screen that leads to a screen this view has: the three channels
 * in the C-Gear's own colours (IR red, Online blue, Wireless orange), each
 * lit while that channel has someone; the C-Gear's power; and the Survey
 * Radar.  A tile taps its button on the game's C-Gear, so the game does what
 * it does for a stylus: it opens the channel's app (the Wireless app then
 * takes the window, lower-only), asks to switch the C-Gear off or on
 * (field_power_card), opens the Survey Radar (its screens are engine/ui/menus/'s).
 *
 * The Tag Log and the help, two more buttons of the C-Gear's foot, have
 * their tiles too: each has a screen of this view (engine/ui/menus/
 * eidos_ui_taglog, the field's lower-screen mode 4, and recipe_cghelp).
 * The panel's layout editor and its skin button change the lower screen's
 * own look only: no tile.  (Until 2026-12-01 a C-GEAR tile showed the whole
 * lower screen in a window for all of these.)
 *
 * IR is greyed out and takes no click: eidos has no infrared link yet.
 * While the C-Gear is off the game takes its power button alone
 * (C_GEAR_HandleButton), so the Survey Radar is greyed out as well.  `on`
 * has a bit per tile with a state (IR, ONLINE, WIRELESS, the power) that
 * says On rather than Off.  Returns 1 to close.
 */
#define CG_TILES 7
#define CG_STATE 4                  /* the first four have a state (On, Off) */

int g_field_cgear_btn_x = -1;     /* the top bar's C-GEAR button's left edge, as last drawn */
/* The bar with no buttons and no click of its own (the place, the time and the link's lights stay): a page that
 * takes the keys is over the field (the Tag Log, lower_run), so Menu and Item would name keys the page has, and
 * a sheet or a list from the bar would open over the page. */
int g_field_bar_bare;
static int g_cgear_drop_bottom;    /* the row under the drop, as last drawn (each style's own height) */
void *g_field_cgear_panel;        /* the game's C-Gear (CGearWork), this frame's; NULL none */

/* The channel at a touch point of the game's C-Gear (ov029 c_gear.c). */
extern int ov029_C_GEAR_HitTestTile(const void *work, int touchX, int touchY, int *outCol, int *outRow) WEAK;

static const struct {
    const char *name;
    u32 colour;                     /* its mark's; 0: no mark */
    int tx, ty;                     /* its button on the game's C-Gear */
    int kind;                       /* a channel: its hexagons' kind (C_GEAR_OnButtonEvent), found on the board */
} k_cg[CG_TILES] = {
    /* the channels, their hexagons found on the board (cgear_channel) */
    { "IR", 0xE0384Au, 0, 0, 1 },
    { "ONLINE", 0x2F7FE8u, 0, 0, 3 },
    { "WIRELESS", 0xF08A24u, 0, 0, 2 },
    /* two buttons of the C-Gear's foot, each the middle of its row in the
     * game's touch table (ov029 d_021F3272, rows 162 to 178: the power in
     * columns 214 to 230, the Survey Radar in 26 to 42) */
    { "C-GEAR", 0x38C878u, 222, 170, 0 },
    { "SURVEY RADAR", 0, 34, 170, 0 },
    /* the Tag Log in columns 64 to 144, the help in 190 to 206 */
    { "TAG LOG", 0, 104, 170, 0 },
    { "HELP", 0, 198, 170, 0 },
};

/*
 * A tap on a channel's hexagon.  The player can paint the board, so a
 * channel's hexagons are where this save has them: the game is asked what
 * lies at each point (its own hit test), and the tap goes to a point with the
 * same hexagon 8 pixels to every side.  0 when the board has none.
 */
static int cgear_channel(int kind, int *x, int *y)
{
    int px, py;

    if (g_field_cgear_panel == NULL || ov029_C_GEAR_HitTestTile == NULL || !bw_overlay_is_loaded(29)) {
        return 0;
    }
    for (py = 24; py < 160; py += 4) {
        for (px = 12; px < 244; px += 4) {
            static const int k_dx[5] = { 0, -8, 8, 0, 0 }, k_dy[5] = { 0, 0, 0, -8, 8 };
            int col = -1, row = -1, k;

            for (k = 0; k < 5; k++) {
                int c = -1, r = -1;

                if (ov029_C_GEAR_HitTestTile(g_field_cgear_panel, px + k_dx[k], py + k_dy[k], &c, &r) != kind || (k != 0 && (c != col || r != row))) {
                    break;
                }
                col = c;
                row = r;
            }
            if (k == 5) {
                *x = px;
                *y = py;
                return 1;
            }
        }
    }
    return 0;
}

static void cgear_tap(int tile)
{
    int x = k_cg[tile].tx, y = k_cg[tile].ty;

    if (k_cg[tile].kind != 0 && !cgear_channel(k_cg[tile].kind, &x, &y)) {
        return;
    }
    eidos_ui_tap(x, y, 3);
}

/* The sheet's tiles for the keys of engine/access (spoken.h). */
int cgear_ui_tile(int i, const char **name, int *state)
{
    const int on = g_field_cgear_panel != NULL && rd8(g_field_cgear_panel, 0x45A) != 0;    /* (field_run: comm) */

    if (i == CG_TILES && g_field_cgear_panel != NULL && cgear_page_on()) {
        *name = ui_tr("CUSTOMIZATION");
        *state = on ? -1 : -2;
        return 1;
    }
    if (i < 0 || i >= CG_TILES || g_field_cgear_panel == NULL) {
        return 0;
    }
    *name = ui_tr(k_cg[i].name);
    *state = i == 0 || (i > 3 && !on) ? -2 : i < CG_STATE ? on : -1;
    return 1;
}

int cgear_ui_press(int i)
{
    const char *name;
    int state;

    if (!cgear_ui_tile(i, &name, &state) || state == -2) {
        return 0;
    }
    if (i == CG_TILES) {
        g_field_show_cgear = 2;
        return 1;
    }
    cgear_tap(i);
    return 1;
}

int field_cgear_drop(EidosUiCtx *c, const EidosUiFrame *in, int cw, int top,
                      int wireless_lit, int online_lit, int on)
{
    const int bw = 76, bhh = 28, gap = 4, pad = 5, foot_h = 16;
    /* one row of tiles where the window has the room (beside the fast-forward badge's place), else the tiles
     * with a state in a row and the one-line ones in a second, shorter row under it */
    int two_rows = pad * 2 + CG_TILES * bw + (CG_TILES - 1) * gap > cw - 8 - 54;
    int per_row = two_rows ? CG_STATE : CG_TILES;
    int w = pad * 2 + per_row * bw + (per_row - 1) * gap, h = pad * 2 + bhh + (two_rows ? gap + foot_h : 0);
    int x0 = cw - w - 4, y0 = top + 2, i, res = 0, themed = 0;
    int power = (on >> 3) & 1;
    int lit[CG_TILES], off[CG_TILES];

    (void)in;
    for (i = 0; i < CG_TILES; i++) {
        lit[i] = 0;
        off[i] = i >= CG_STATE && !power;   /* the Survey Radar while the C-Gear is off */
    }
    off[0] = 1;                             /* IR: eidos has no infrared link yet */
    lit[1] = online_lit;
    lit[2] = wireless_lit;
    lit[3] = power;
    g_cgear_drop_bottom = 0;
    if (ui_theme_active()->cgear_sheet != NULL && g_field_cgear_btn_x >= 0) {
        /* a theme's own sheet: a list of rows from the C-GEAR button */
        const UiThemeOps *t = ui_theme_active();

        g_cgear_plain = t->cgear_sheet(c, g_field_cgear_btn_x, top, small_button_w("C-GEAR", NULL), CG_TILES);
        for (i = 0; i < CG_TILES; i++) {
            UiPart row = { { 0, 0, 0, 0 }, 0, 0, 0, 0 };
            EidosUiRect r;
            int st, tx, ty, own_mark;
            u32 col = k_cg[i].colour, ink;

            t->cgear_row_rect(c, i, &r);
            if (r.y + r.h + 2 > g_cgear_drop_bottom) {
                g_cgear_drop_bottom = r.y + r.h + 2;
            }
            st = off[i] ? 0 : eidos_ui_hit(r);
            own_mark = t->cgear_row(c, i, (st & EIDOS_UI_HOVER) != 0, col, off[i] ? 0 : lit[i] ? 2 : 1, &row);
            tx = row.r.x;
            ty = row.r.y;
            if (col != 0 && !own_mark) {        /* the tile's colour at the words' left */
                ui_fill(c, tx - 7, ty + 2, 3, r.h - 8, UI_RAW(col), off[i] ? 90 : lit[i] ? 255 : 150);
            }
            ink = row.light ? 0x181818u : off[i] ? 0x8A8A8Au : 0xF8F8F8u;
            if (i < CG_STATE) {
                const char *status = i == 0 ? "Not available" : ((on >> i) & 1) ? "On" : "Off";

                ui_text(c, tx, ty, ui_tr(k_cg[i].name), UI_RAW(ink), row.light ? -1 : (s32)UI_RAW(0x0C0C0Cu),
                        UI_FONT_SMALL, 1);
                ui_text(c, tx, ty + 11, ui_tr(status),
                        UI_RAW(row.light ? 0x505058u : off[i] ? 0x6A6A6Au : lit[i] ? col : 0xB0B0B0u), -1, UI_FONT_SMALL, 1);
            } else {
                /* one line, in the middle of its row (a theme may make these rows shorter) */
                ui_text(c, tx, r.y + ui_text_y(r.h, UI_FONT_SMALL), ui_tr(k_cg[i].name), UI_RAW(ink),
                        row.light ? -1 : (s32)UI_RAW(0x0C0C0Cu), UI_FONT_SMALL, 1);
            }
            if (st & EIDOS_UI_CLICK) {
                cgear_tap(i);
                res = 1;
            }
        }
        return res;
    }
    if (ui_theme_active_has_frame() && g_field_cgear_btn_x >= 0) {
        /* a theme: the drop hangs from the C-GEAR button, made of the bar */
        x0 = g_field_cgear_btn_x;
        if (x0 + w > cw - 4) {
            x0 = cw - 4 - w;
        }
        y0 = top;
        themed = ui_part_at(c, "sheet", x0, y0, w, h);
    }
    if (!ui_theme_active_has_frame() && g_field_cgear_btn_x >= 0) {
        /* Kosmos: the drop hangs from the C-GEAR button as well, and keeps
         * left of the fast-forward badge's place (engine/ui/core/ speed_badge: the
         * top right corner under the bar, some 50 wide), which hid its last
         * tile from the corner it used to stand in */
        x0 = g_field_cgear_btn_x;
        if (x0 + w > cw - 4 - 54) {
            x0 = cw - 4 - 54 - w;
        }
    }
    if (y0 + h + 2 > g_cgear_drop_bottom) {
        g_cgear_drop_bottom = y0 + h + 2;
    }
    if (x0 < 2) {
        x0 = 2;
    }
    if (!themed) {
        ui_panel(c, x0, y0, w, h, UI_CUT_BL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 235);
        ui_fill(c, x0 + 5, y0 + h - 1, w - 10, 1, UI_CYAN, 255);
    }
    /* the tiles in a row: two lines for one with a state, its name alone in the middle for the others */
    for (i = 0; i < CG_TILES; i++) {
        int foot = i >= CG_STATE, low = foot && two_rows;
        int nfoot = CG_TILES - CG_STATE;
        int tw = low ? (w - pad * 2 - (nfoot - 1) * gap) / nfoot : bw, th = low ? foot_h : bhh;
        int bx = low ? x0 + pad + (i - CG_STATE) * (tw + gap) : x0 + pad + i * (tw + gap);
        int by = low ? y0 + pad + bhh + gap : y0 + pad;
        EidosUiRect r = { bx, by, tw, th };
        int st = off[i] ? 0 : eidos_ui_hit(r);
        u32 col = k_cg[i].colour;
        const char *name = ui_tr(k_cg[i].name);
        const char *status = i == 0 ? "Not available" : ((on >> i) & 1) ? "On" : "Off";
        int nx = foot ? bx + (tw - ui_text_w(name, UI_FONT_SMALL)) / 2 : bx + 11;
        int ny = foot ? by + ui_text_y(th, UI_FONT_SMALL) : by + 3;

        if (themed) {
            /* the theme's tile; a tile's own colour as a strip at its left
             * (dim while it is off or not there) */
            UiPart tile = { { bx, by, tw, th }, (st & EIDOS_UI_HOVER) != 0, 0, 0, 0 };

            (void)ui_part(c, "sheet-tile", &tile);
            if (!foot) {
                ui_fill(c, bx + 4, by + 5, 3, th - 10, UI_RAW(col), off[i] ? 90 : lit[i] ? 255 : 150);
                ui_text(c, bx + 11, by + 15, ui_tr(status), UI_RAW(off[i] ? 0x6A6A6Au : lit[i] ? col : 0xB0B0B0u), -1,
                        UI_FONT_SMALL, 1);
            }
            ui_text(c, nx, ny, name, UI_RAW(off[i] ? 0x8A8A8Au : 0xF8F8F8u), (s32)UI_RAW(0x0C0C0Cu), UI_FONT_SMALL, 1);
        } else {
            ui_panel(c, bx, by, tw, th, UI_CUT_TL | UI_CUT_BR, 4, (st & EIDOS_UI_HOVER) ? UI_EDGE : UI_BODY2,
                     lit[i] ? col : UI_EDGE2, off[i] ? 150 : 245);
            if (!foot) {
                ui_fill(c, bx + 4, by + 4, 3, th - 8, lit[i] ? col : UI_EDGE2, 255);
                ui_text(c, bx + 11, by + 15, ui_tr(status), off[i] ? UI_EDGE2 : lit[i] ? col : UI_GREY, -1, UI_FONT_SMALL,
                        1);
            }
            ui_text(c, nx, ny, name, off[i] ? UI_GREY : lit[i] || foot ? UI_WHITE : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
        }
        if (st & EIDOS_UI_CLICK) {
            cgear_tap(i);
            res = 1;
        }
    }
    return res;
}

void field_cgear_press(int entry)
{
    if (entry >= 0 && entry < CG_TILES) {
        cgear_tap(entry);
    }
}

/* A tile of the plain sheet, in the theme's own look where it has one. */
static void plain_tile(EidosUiCtx *c, int themed, int x, int y, int w, int h, int hot, u32 edge, int a, UiSpot *spot)
{
    if (themed) {
        UiPart tile = { { x, y, w, h }, hot, 0, 0, 0 };

        (void)ui_part(c, "sheet-tile", &tile);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 4, hot ? UI_EDGE : UI_BODY2, hot ? UI_CYAN : edge, a);
    }
    memset(spot, 0, sizeof *spot);
    spot->r = ui_rect(x, y, w, h);
}

/* The sheet of field_cgear_drop with the player's shape on the channels'
 * tiles, and under its right end one entry more, with the player's board. */
void field_cgear_plain(EidosUiCtx *c, UiCgearMenu *m)
{
    const int bw = 76, bhh = 28, gap = 4, pad = 5, foot_h = 16, room = m->in.w - 4 - 54;
    const int two_rows = pad * 2 + CG_TILES * bw + (CG_TILES - 1) * gap > room - 4, per_row = two_rows ? CG_STATE : CG_TILES;
    const int w = pad * 2 + per_row * bw + (per_row - 1) * gap, h = pad * 2 + bhh + (two_rows ? gap + foot_h : 0);
    const int bx0 = ui_max(m->from.r.x + w > room ? room - w : m->from.r.x, 2), y0 = m->bar, cx = bx0 + w - 166, cy = y0 + h - 1;
    const int themed = ui_theme_active_has_frame();
    int i, tx;

    if (themed) {
        (void)ui_part_at(c, "sheet", bx0, y0, w, h);
    } else {
        ui_panel(c, bx0, y0, w, h, UI_CUT_BL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 235);
        ui_fill(c, bx0 + 5, y0 + h - 1, w - 10, 1, UI_CYAN, 255);
    }
    /* the player's board: the sheet goes on down with it */
    {
        UiCgearEntry *e = &m->entry[UI_GEAR_CUSTOMIZE];
        const int hot = m->at_lit && m->cur == UI_GEAR_CUSTOMIZE;

        if (themed) {
            (void)ui_part_at(c, "sheet", cx, cy, 166, 88);
        } else {
            ui_panel(c, cx, cy, 166, 88, UI_CUT_BL | UI_CUT_BR, 5, UI_BODY, UI_EDGE, 255);
            ui_fill(c, cx + 1, cy - 5, 164, 6, UI_BODY, 255);
            ui_fill(c, cx + 165, cy - 6, 1, 8, UI_EDGE, 255);
            ui_fill(c, cx + 5, cy + 87, 156, 1, UI_CYAN, 255);
        }
        plain_tile(c, themed, cx + 5, cy, 156, 83, hot, UI_EDGE2, e->off ? 150 : 245, &e->spot);
        if (hot && !themed) {
            ui_fill(c, cx + 9, cy, 152, 1, UI_CYAN, 255);
        }
        ui_fill(c, cx + 9, cy + 14, 148, 65, UI_RAW(0x050808u), 255);
        ui_cgear_board_half(c, m->board, cx + 11, cy + 15, 0x2C443Au);
        ui_text(c, cx + 13, cy + 3, e->label, e->off ? UI_GREY : UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
    }
    for (i = 0; i < CG_TILES; i++) {
        UiCgearEntry *e = &m->entry[i];
        const int foot = i >= CG_STATE, low = foot && two_rows, nfoot = CG_TILES - CG_STATE;
        const int tw = low ? (w - pad * 2 - (nfoot - 1) * gap) / nfoot : bw, th = low ? foot_h : bhh;
        const int bx = low ? bx0 + pad + (i - CG_STATE) * (tw + gap) : bx0 + pad + i * (tw + gap);
        const int by = low ? y0 + pad + bhh + gap : y0 + pad;
        const int hot = m->at_lit && m->cur == i && !e->off;

        plain_tile(c, themed, bx, by, tw, th, hot, e->lit ? e->rgb : UI_EDGE2, e->off ? 150 : 245, &e->spot);
        if (!foot) {
            ui_fill(c, bx + 4, by + 4, 3, th - 8, e->lit ? e->rgb : UI_EDGE2, 255);
            tx = ui_text(c, bx + 11, by + 15, e->state, e->off ? UI_EDGE2 : e->lit ? e->rgb : UI_GREY, -1, UI_FONT_SMALL, 1);
            /* the player's shape, where the words leave it the room ("Not available" does not) */
            if (e->kind > 0 && !(e->kind == UI_CGEAR_IR && e->off)) {
                EidosUiRect saved;

                ui_push(c, 0, 0, &saved);
                ui_clip(c, tx + 1, by, bx + tw - tx - 1, th);
                ui_cgear_cell_half(c, m->board->cells, e->kind, UI_CGEAR_LIT, bx + 58, by + 1, 0,
                                   e->off || !m->gear_on ? 110 : e->lit ? 255 : 200);
                ui_pop(c, 0, 0, &saved);
                ui_push(c, 0, 0, &saved);
                ui_clip(c, bx, by, tw, 15);
                ui_cgear_cell_half(c, m->board->cells, e->kind, UI_CGEAR_LIT, bx + 58, by + 1, 0,
                                   e->off || !m->gear_on ? 110 : e->lit ? 255 : 200);
                ui_pop(c, 0, 0, &saved);
            }
            ui_text(c, bx + 11, by + 3, e->label, e->off ? UI_GREY : e->lit ? UI_WHITE : UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
        } else {
            char fit[48];
            const char *name = ui_text_fit(fit, sizeof fit, e->label, tw - 4, UI_FONT_SMALL);

            ui_text(c, bx + (tw - ui_text_w(name, UI_FONT_SMALL)) / 2, by + ui_text_y(th, UI_FONT_SMALL), name,
                    e->off ? UI_GREY : UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
        }
    }
    m->foot = cy + 90;
}

#define INTRO_ONLINE 18             /* the frame ONLINE lights            */
#define INTRO_WIRELESS 28           /* and WIRELESS                       */
#define INTRO_HOLD 90               /* frames it stays after WIRELESS lit */

int g_field_intro_t = -1;          /* frames into the start-up, -1: none */
int g_field_intro_shown;           /* frames the sheet has shown (it starts
                                     * once the bar is down)              */
int g_field_intro_fold;            /* frames of folding left             */
int g_field_intro_done;            /* it has folded: not again this start-up */

int field_intro_showing(void)
{
    return (g_field_intro_t >= 0 && !g_field_intro_done) || g_field_intro_fold > 0;
}

void field_cgear_intro_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int bh)
{
    EidosUiRect saved;
    int t, open, glow = 0, k, online, wireless;

    if (g_field_intro_fold == 0 && (g_field_intro_shown >= INTRO_WIRELESS + INTRO_HOLD || g_field_text_up)) {
        g_field_intro_fold = INTRO_UNFOLD;        /* its moment is over: it folds */
        g_field_intro_done = 1;
    }
    t = g_field_intro_fold > 0 ? INTRO_WIRELESS + INTRO_HOLD : g_field_intro_shown++;
    online = t >= INTRO_ONLINE;
    wireless = t >= INTRO_WIRELESS;

    {
        /* the style's own sheet's height (as drawn on the frame before;
         * the whole screen on the first) */
        int reach = g_cgear_drop_bottom > bh ? g_cgear_drop_bottom - bh : c->canvas->h - bh;

        open = g_field_intro_fold > 0 ? g_field_intro_fold * reach / INTRO_UNFOLD
               : t < INTRO_UNFOLD ? (t + 1) * reach / INTRO_UNFOLD : c->canvas->h - bh;
    }
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, bh, cw, open);
    if (cgear_page_on()) {
        const CgearLinks l = { wireless, online, (online << 1) | (wireless << 2) | 8 };

        g_cgear_drop_bottom = cgear_page_show(c, in, bh, &l);
    } else {
        (void)field_cgear_drop(c, in, cw, bh, wireless, online, (online << 1) | (wireless << 2) | 8);
    }
    ui_pop(c, 0, 0, &saved);
    /* the glow along the bar's edge: a flash as each channel lights, then a
     * slow breath (about two seconds) while the C-Gear starts */
    for (k = 0; k < 2; k++) {
        int at = k == 0 ? INTRO_ONLINE : INTRO_WIRELESS;

        if (t >= at && t < at + 12) {
            int a = 255 - (t - at) * 16;

            glow = a > glow ? a : glow;
        }
    }
    if (wireless && g_field_intro_fold == 0) {
        int ph = (t - INTRO_WIRELESS) % 120;
        int tri = ph < 60 ? ph : 120 - ph;      /* 0..60..0 */

        glow = glow > 70 + tri * 2 ? glow : 70 + tri * 2;
    }
    if (glow > 0) {
        ui_fill(c, 0, bh, cw, 1, UI_CYAN, glow);
        ui_fill(c, 0, bh + 1, cw, 1, UI_CYAN, glow / 3);
    }
}
