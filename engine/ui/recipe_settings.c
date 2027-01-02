/*
 * engine/ui/recipe_settings.c -- the one-screen recipe for the port's own
 * settings screen (engine/platform/settings_ui.h): the title menu's
 * SETTINGS, and the screen the title menu's MULTIPLAYER row opens
 * (engine/platform/mod_options_proc.c).
 *
 * The model is the port's, so everything is read through the settings
 * screen's own calls (eidos_sui_*): the header, the rows, the choices, the
 * cursor, the help text.  A click becomes the keys the screen already
 * reads (the cursor moved to the row, then A, or LEFT / RIGHT to a
 * choice), pressed one at a time a few frames apart, so the screen does
 * everything it does for a player with a pad: its sounds, its questions,
 * its keyboard.
 */

#include <stdio.h>
#include <string.h>

#include "ui.h"
#include "kit.h"
#include "ui_lang.h"
#include "padglyph.h"
#include "input.h"
#include "settings_ui.h"
#include "theme_pages.h"

extern int bw_mod_title_in_settings(void);
/* Non-zero while the port's own options screen is up (set by
 * engine/platform/mod_options_proc.c): a flag here, so a build without the
 * game links this recipe without that screen's code. */
int eidos_ui_options_proc_up;

/* settings_page.c */
extern void ui_settings_page(EidosUiCtx *c, const EidosUiFrame *in);

/* ------------------------------------------------------------------ */
/* Keys, one at a time                                                 */
/* ------------------------------------------------------------------ */

#define QMAX 24

static u32 g_q[QMAX];
static int g_qn;
static u32 g_next;

static void q_clear(void)
{
    g_qn = 0;
}

static void q_push(u32 key, int times)
{
    while (times-- > 0 && g_qn < QMAX) {
        g_q[g_qn++] = key;
    }
}

static void q_step(u32 frame)
{
    if (g_qn == 0 || frame < g_next) {
        return;
    }
    eidos_ui_press(g_q[0], 2);
    memmove(g_q, g_q + 1, (size_t)(g_qn - 1) * sizeof(g_q[0]));
    g_qn--;
    g_next = frame + 5;
}

/* ------------------------------------------------------------------ */
/* Text that fits                                                      */
/* ------------------------------------------------------------------ */

/* `s` as drawn in at most `maxw` pixels: itself when it fits, else
 * shortened with "...": a path keeps its end (the folder's own name), any
 * other text its start.  Cuts fall between UTF-8 characters. */
static const char *fit(char *buf, size_t n, const char *s, int maxw, int font)
{
    size_t len = strlen(s), k;
    int path = strchr(s, '/') != NULL || strchr(s, '\\') != NULL;

    if (ui_text_w(s, font) <= maxw || n < 8) {
        return s;
    }
    if (path) {
        for (k = 1; k < len; k++) {
            if (((unsigned char)s[k] & 0xC0u) == 0x80u) {
                continue;                   /* inside a character          */
            }
            if (len - k + 4 > n) {
                continue;
            }
            memcpy(buf, "...", 3);
            memcpy(buf + 3, s + k, len - k + 1);
            if (ui_text_w(buf, font) <= maxw) {
                return buf;
            }
        }
    } else {
        for (k = len < n - 4 ? len : n - 4; k > 0; k--) {
            if (((unsigned char)s[k] & 0xC0u) == 0x80u) {
                continue;
            }
            memcpy(buf, s, k);
            memcpy(buf + k, "...", 4);
            if (ui_text_w(buf, font) <= maxw) {
                return buf;
            }
        }
    }
    snprintf(buf, n, "...");
    return buf;
}

/* ------------------------------------------------------------------ */
/* The recipe                                                          */
/* ------------------------------------------------------------------ */

/* engine/ui/recipe_input.c */
extern int eidos_ui_name_entry_up(void);

static int settings_match(void)
{
    /* the game's keyboard opened from a settings row (Multiplayer, Your
     * name) is its own scene: the settings do not cover it */
    if (eidos_ui_name_entry_up()) {
        return 0;
    }
    return bw_mod_title_in_settings() || eidos_ui_options_proc_up;
}

/* ------------------------------------------------------------------ */
/* The tab row                                                         */
/* ------------------------------------------------------------------ */

/*
 * The sections as one row of tabs.  When they do not all fit (the mods'
 * own tabs come after the port's, any number of them), the row scrolls:
 * an arrow at each end moves it by a tab, as do the wheel over it and a
 * drag of it (a finger), and the tab shown is brought into the row when
 * it changes (L and R, a click).  The row never takes a second line, so
 * the rows under it keep their place at every window size.
 */
static int g_strip_first;               /* the first tab the row shows    */
static int g_strip_seen = -2;           /* the tab shown when last drawn  */
static int g_strip_drag;                /* 1 while a press on the row is held */
static int g_strip_drag_x, g_strip_drag_first, g_strip_dragged;
static int g_strip_wheel;               /* the row took the wheel this frame */

#define STRIP_GAP   3                   /* between two tabs               */
#define STRIP_ARROW 16                  /* an arrow's width               */
#define STRIP_H     14
#define STRIP_DRAG_STEP 40              /* the drag that moves the row by a tab */

static int strip_tab_w(int i, int pad)
{
    return ui_text_w(eidos_sui_tab_name(i), UI_FONT_SMALL) + pad;
}

/* The last tab that fits from `first` in `room` pixels (first - 1: none). */
static int strip_last(int first, int tabs, int pad, int room)
{
    int i, x = 0;

    for (i = first; i < tabs; i++) {
        x += strip_tab_w(i, pad) + (i > first ? STRIP_GAP : 0);
        if (x > room) {
            break;
        }
    }
    return i - 1;
}

/* One arrow at the row's end: dir -1 the left one.  Returns 1 when it
 * was clicked while it can move the row. */
static int strip_arrow(EidosUiCtx *c, int x, int y, int dir, int can)
{
    EidosUiRect r;
    int st;
    const char *glyph = dir < 0 ? "\xE2\x86\x90" : "\xE2\x86\x92";

    if (!can) {
        return 0;                       /* the row's end: no arrow, its place kept */
    }
    r.x = x; r.y = y; r.w = STRIP_ARROW; r.h = STRIP_H;
    st = eidos_ui_hit(r);
    ui_panel(c, x, y, STRIP_ARROW, STRIP_H, UI_CUT_TL | UI_CUT_BR, 4,
             (st & EIDOS_UI_HOVER) ? 0x242424u : UI_BODY2, can ? UI_EDGE2 : UI_EDGE, 255);
    ui_text(c, x + (STRIP_ARROW - ui_text_w(glyph, UI_FONT_SMALL)) / 2, y + ui_text_y(STRIP_H, UI_FONT_SMALL),
            glyph, can ? ((st & EIDOS_UI_HOVER) ? UI_WHITE : UI_CYAN) : UI_EDGE, -1, UI_FONT_SMALL, 1);
    return can && (st & EIDOS_UI_CLICK) != 0;
}

/* The row of tabs from (x, y), w wide; returns nothing, a click on a tab
 * asks the screen for it. */
static void strip_draw(EidosUiCtx *c, int x, int y, int w, int tabs, int tab, int pad)
{
    int i, total = 0, left = x, room = w, last, px, py, pressed, released, held;
    EidosUiRect row;

    for (i = 0; i < tabs; i++) {
        total += strip_tab_w(i, pad) + (i > 0 ? STRIP_GAP : 0);
    }
    if (total <= w) {
        g_strip_first = 0;
    } else {
        /* the arrows take the ends; the tabs the room between */
        left = x + STRIP_ARROW + STRIP_GAP;
        room = w - 2 * (STRIP_ARROW + STRIP_GAP);
        row.x = left; row.y = y; row.w = room; row.h = STRIP_H;

        /* a drag of the row (the finger's way): a tab a step */
        held = eidos_ui_pointer(&px, &py, &pressed, &released);
        if (pressed && px >= row.x && px < row.x + row.w && py >= row.y && py < row.y + row.h) {
            g_strip_drag = 1;
            g_strip_drag_x = px;
            g_strip_drag_first = g_strip_first;
            g_strip_dragged = 0;
        }
        if (g_strip_drag && held) {
            int dx = px - g_strip_drag_x;

            if (dx > 6 || dx < -6) {
                g_strip_dragged = 1;
            }
            g_strip_first = g_strip_drag_first - dx / STRIP_DRAG_STEP;
        } else if (!held) {
            g_strip_drag = 0;
        }
        if (eidos_ui_wheel(row) != 0) {
            g_strip_first -= eidos_ui_wheel(row);
            g_strip_wheel = 1;          /* (and not the list under it as well) */
        }
        if (tab != g_strip_seen && tab >= 0) {
            /* the tab shown changed: into the row */
            if (tab < g_strip_first) {
                g_strip_first = tab;
            }
            while (g_strip_first < tab && strip_last(g_strip_first, tabs, pad, room) < tab) {
                g_strip_first++;
            }
        }
        /* never past the end: the row stays full */
        if (g_strip_first > tabs - 1) {
            g_strip_first = tabs - 1;
        }
        while (g_strip_first > 0 && strip_last(g_strip_first - 1, tabs, pad, room) >= tabs - 1) {
            g_strip_first--;
        }
        if (g_strip_first < 0) {
            g_strip_first = 0;
        }
    }
    g_strip_seen = tab;
    last = total <= w ? tabs - 1 : strip_last(g_strip_first, tabs, pad, room);
    if (total > w) {
        if (strip_arrow(c, x, y, -1, g_strip_first > 0)) {
            g_strip_first--;
        }
        if (strip_arrow(c, x + w - STRIP_ARROW, y, 1, last < tabs - 1)) {
            g_strip_first++;
        }
    }
    for (i = g_strip_first; i <= last; i++) {
        const char *name = eidos_sui_tab_name(i);
        int tw = strip_tab_w(i, pad), st, sel = i == tab;
        EidosUiRect r;

        r.x = left; r.y = y; r.w = tw; r.h = STRIP_H;
        st = eidos_ui_hit(r);
        ui_panel(c, left, y, tw, STRIP_H, UI_CUT_TL | UI_CUT_BR, 4,
                 sel ? UI_CYAN2 : ((st & EIDOS_UI_HOVER) ? 0x242424u : UI_BODY2),
                 sel ? UI_CYAN : UI_EDGE, 255);
        ui_text(c, left + pad / 2, y + ui_text_y(STRIP_H, UI_FONT_SMALL), name,
                sel ? UI_WHITE : UI_GREY, sel ? 0x003C50 : (s32)UI_EDGE, UI_FONT_SMALL, 1);
        if ((st & EIDOS_UI_CLICK) && !sel && !g_strip_dragged) {
            /* straight to the section, as a touch: one step, one sound */
            q_clear();
            eidos_sui_request_tab(i);
        }
        left += tw + STRIP_GAP;
    }
    if (!g_strip_drag) {
        g_strip_dragged = 0;
    }
}

static void settings_reset(void)
{
    q_clear();
    g_strip_seen = -2;                  /* the shown tab is brought into the row */
    g_strip_drag = 0;
}

static void settings_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Choose", "B", "Back", "L R", "Section" };
    static const u32 hint_keys[] = { BW_KEY_A, BW_KEY_B, BW_KEY_R };
    int cw = c->canvas->w, ch = c->canvas->h;
    int mw, mh, mx, my, i, n, cur, rowh = 20, top, tab_pad = 16;
    int tabs = eidos_sui_tab_count(), tab = eidos_sui_tab(), level = eidos_sui_level();
    char head[48], value[48], label[48];
    int target = -1, target_choice = -1, target_adj = 0, target_zone = -1;
    int first = 0, shown = 0, total = 0;

    view->mode = EIDOS_VIEW_WORLD;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hide_2d = 1;
    if (UI_THEME_PAGE(settings)) {
        view->hold_world = 1;
        view->sharp = 1;
        ui_settings_page(c, in);
        return;
    }

    n = eidos_sui_row_count();
    cur = eidos_sui_cursor_row();
    eidos_sui_row_text(0, head, sizeof(head), value, sizeof(value));

    mw = cw * 80 / 100;
    if (mw > 460) mw = 460;
    if (mw < 300) mw = 300;
    /* every section's tab: on a narrow canvas (a tablet's 4:3 screen) the
     * panel widens up to the window's margins, then the tabs' own padding
     * narrows, and what still does not fit scrolls in the row (strip_draw) */
    if (level == 1 && tabs > 1) {
        int need = 0;

        for (i = 0; i < tabs; i++) {
            need += ui_text_w(eidos_sui_tab_name(i), UI_FONT_SMALL) + tab_pad + 3;
        }
        if (need - 3 > mw - 16) {
            mw = need - 3 + 16 < cw - 16 ? need - 3 + 16 : cw - 16;
        }
        while (need - 3 > mw - 16 && tab_pad > 8) {
            tab_pad -= 2;
            need -= 2 * tabs;
        }
    }
    mh = ch - ui_bar_h(c) - 16;
    if (mh > 270) mh = 270;
    mx = (cw - mw) / 2;
    my = (ch - ui_bar_h(c) - mh) / 2;
    (void)ui_window(c, "settings", &mx, &my, &mw, &mh, NULL);
    {
        /* a mod's tab: the mod's name at the header's right, so two tabs
         * of one title (a mod's Display and the port's) are told apart */
        const char *owner = level == 1 ? eidos_sui_tab_owner(tab) : NULL;
        char who[64];

        ui_header(c, mx + 4, my + 4, mw - 8, ui_tr("SETTINGS"), head[0] != '\0' ? head : NULL,
                  owner != NULL ? fit(who, sizeof(who), owner, mw / 3, UI_FONT_LARGE) : NULL, UI_CYAN);
    }
    top = my + 30;

    /* the sections as tabs, inside a section */
    g_strip_wheel = 0;
    if (level == 1 && tabs > 1) {
        strip_draw(c, mx + 8, top, mw - 16, tabs, tab, tab_pad);
        top += 19;
    }

    /* the rows */
    (void)eidos_sui_scroll(&first, &shown, &total);
    for (i = 1; i < n; i++) {
        int sel = i == cur && eidos_ui_keys_lit(), ry = top + (i - 1) * (rowh + 2), rw = mw - 16 - 8;
        int is_back = eidos_sui_has_back() && i == n - 1;
        int active = 0, nch, st, pctl;
        char keyname[48];
        char names[3][20];
        EidosUiRect r;

        if (ry + rowh > my + mh - 40) {
            break;
        }
        eidos_sui_row_text(i, label, sizeof(label), value, sizeof(value));
        if (eidos_sui_row_heading(i)) {
            /* a mod's heading: its title on the panel and a rule after
             * it, no box (the cursor passes over it) */
            const char *h = label[0] == ' ' ? label + 2 : label;
            int hx = mx + 8 + (label[0] == ' ' ? 12 : 4), hw = ui_text_w(h, UI_FONT_MEDIUM);

            ui_text(c, hx, ry + rowh - 15, h, UI_CYAN, -1, UI_FONT_MEDIUM, 1);
            if (hx + hw + 8 < mx + 8 + rw) {
                ui_fill(c, hx + hw + 6, ry + rowh - 8, mx + 8 + rw - (hx + hw + 6), 1, UI_EDGE2, 255);
            }
            continue;
        }
        r.x = mx + 8; r.y = ry; r.w = rw; r.h = rowh;
        st = eidos_ui_hit(r);
        if ((st & EIDOS_UI_HOVER) && i != cur && g_qn == 0 && !eidos_sui_capturing()) {
            /* the cursor follows the mouse, so a key goes on from the row
             * the mouse was on */
            (void)eidos_sui_hover(i);
        }
        ui_panel(c, mx + 8, ry, rw, rowh, UI_CUT_TL | UI_CUT_BR, 5,
                 sel ? 0x0A283Cu : (is_back ? 0x141418u : ((st & EIDOS_UI_HOVER) ? 0x1C1C1Cu : UI_BODY)),
                 sel ? UI_CYAN : ((st & EIDOS_UI_HOVER) ? UI_EDGE2 : UI_EDGE), 255);
        ui_text(c, mx + 16, ry + ui_text_y(rowh, UI_FONT_LARGE), label,
                is_back ? UI_GREY : UI_WHITE, sel ? 0x003C50 : (s32)UI_EDGE, UI_FONT_LARGE, 1);
        nch = eidos_sui_row_choices(i, &active, names);
        if (nch > 0) {
            int cwid = 52, j, cx = mx + 8 + rw - 8 - cwid * nch;

            for (j = 0; j < nch; j++) {
                EidosUiRect pr;
                int pst, on = j == active;

                pr.x = cx + j * cwid; pr.y = ry + 3; pr.w = cwid - 4; pr.h = 14;
                pst = eidos_ui_hit(pr);
                if (on) {
                    ui_panel(c, pr.x, pr.y, pr.w, pr.h, UI_CUT_TL | UI_CUT_BR, 3, UI_CYAN2, UI_CYAN, 255);
                } else if (pst & EIDOS_UI_HOVER) {
                    ui_panel(c, pr.x, pr.y, pr.w, pr.h, UI_CUT_TL | UI_CUT_BR, 3, 0x242424u, UI_EDGE2, 255);
                }
                ui_text(c, pr.x + (pr.w - ui_text_w(names[j], UI_FONT_SMALL)) / 2,
                        pr.y + ui_text_y(14, UI_FONT_SMALL), names[j], on ? UI_WHITE : UI_EDGE2,
                        on ? 0x003C50 : -1, UI_FONT_SMALL, 1);
                if (pst & EIDOS_UI_CLICK) {
                    target = i;
                    target_choice = j - active;
                    target_zone = j;
                }
            }
        } else if ((pctl = eidos_sui_row_pad(i, keyname, sizeof(keyname))) >= 0) {
            /* a binding with a pad control: the key, then the control's icon
             * in the pad's own look */
            int gw = ui_pad_glyph_w(ui_pad_family(), pctl), right = mx + 8 + rw - 8;
            char kv[64];

            snprintf(kv, sizeof(kv), "%s  /", keyname[0] != '\0' ? keyname : "-");
            ui_pad_glyph(c, right - gw, ry + (rowh - 13) / 2, ui_pad_family(), pctl);
            ui_text(c, right - gw - 5 - ui_text_w(kv, UI_FONT_LARGE),
                    ry + ui_text_y(rowh, UI_FONT_LARGE), kv, UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
        } else if (value[0] != '\0') {
            /* from the right: the right arrow, the value, the left arrow;
             * the value at most half the row (a long one is shortened) */
            int adj = eidos_sui_row_adjustable(i);
            int right = mx + 8 + rw - 8, aw = 14, vw, vx;
            char shown[96];
            const char *v = fit(shown, sizeof(shown), value, rw / 2, UI_FONT_LARGE);

            vw = ui_text_w(v, UI_FONT_LARGE);
            vx = right - vw - (adj ? aw + 4 : 4);
            if (adj) {
                EidosUiRect lr, rr;
                int ls, rs;

                rr.x = right - aw; rr.y = ry; rr.w = aw; rr.h = rowh;
                lr.x = vx - 4 - aw; lr.y = ry; lr.w = aw; lr.h = rowh;
                ls = eidos_ui_hit(lr);
                rs = eidos_ui_hit(rr);
                ui_text(c, lr.x + (aw - ui_text_w("\xE2\x86\x90", UI_FONT_LARGE)) / 2,
                        ry + ui_text_y(rowh, UI_FONT_LARGE), "\xE2\x86\x90",
                        (ls & EIDOS_UI_HOVER) ? UI_WHITE : UI_CYAN, -1, UI_FONT_LARGE, 1);
                ui_text(c, rr.x + (aw - ui_text_w("\xE2\x86\x92", UI_FONT_LARGE)) / 2,
                        ry + ui_text_y(rowh, UI_FONT_LARGE), "\xE2\x86\x92",
                        (rs & EIDOS_UI_HOVER) ? UI_WHITE : UI_CYAN, -1, UI_FONT_LARGE, 1);
                if (ls & EIDOS_UI_CLICK) { target = i; target_adj = -1; }
                if (rs & EIDOS_UI_CLICK) { target = i; target_adj = 1; }
            }
            ui_text(c, vx, ry + ui_text_y(rowh, UI_FONT_LARGE), v, UI_LIGHT, UI_EDGE,
                    UI_FONT_LARGE, 1);
        }
        if ((st & EIDOS_UI_CLICK) && target < 0) {
            target = i;
        }
    }
    if (total > shown && shown > 0) {
        ui_scrollbar(c, mx + mw - 10, top, (EIDOS_SUI_VISIBLE + 1) * (rowh + 2) - 2,
                     first, shown, total, UI_CYAN);
    }

    /* the help text for the highlighted row */
    {
        int hy = my + mh - 36, hn = eidos_sui_help_count(), j;

        ui_panel(c, mx + 8, hy, mw - 16, 30, UI_CUT_TL | UI_CUT_BR, 5, UI_BODY2, UI_EDGE, 255);
        for (j = 0; j < hn && j < 2; j++) {
            char line[96];

            char shown[96];

            eidos_sui_help_line(j, line, sizeof(line));
            ui_text(c, mx + 16, hy + 2 + j * 13,
                    fit(shown, sizeof(shown), line, mw - 32, UI_FONT_MEDIUM),
                    UI_LIGHT, UI_EDGE, UI_FONT_MEDIUM, 1);
        }
    }

    ui_hints(c, ch - ui_bar_h(c), cw, hints, level == 1 && tabs > 1 ? 3 : 2, hint_keys);

    /* what the mouse asked for: a touch of that row, answered by the
     * screen at its next step (a choice by its place, an arrow as the
     * value's step, anything else as the row itself), not a key for each
     * row or section on the way */
    if (target >= 1 && g_qn == 0 && !eidos_sui_capturing()) {
        int zone = target_zone >= 0 ? target_zone
                 : target_adj > 0 ? EIDOS_SUI_ZONE_INC
                 : target_adj < 0 ? EIDOS_SUI_ZONE_DEC : -1;

        (void)target_choice;
        if (zone == -1 && target != cur && eidos_sui_row_adjustable(target)) {
            (void)eidos_sui_hover(target);   /* a value row: the click picks it */
        } else {
            eidos_sui_request_touch(target, zone);
        }
    }
    {
        EidosUiRect whole, panel;

        whole.x = 0; whole.y = 0; whole.w = cw; whole.h = ch - ui_bar_h(c);
        panel.x = mx; panel.y = my; panel.w = mw; panel.h = mh;
        if (eidos_ui_right_click() ||
            (target < 0 && (eidos_ui_hit(whole) & EIDOS_UI_CLICK) &&
             !(eidos_ui_hit(panel) & (EIDOS_UI_HOVER | EIDOS_UI_CLICK)))) {
            q_clear();
            q_push(BW_KEY_B, 1);
        }
        if (eidos_ui_wheel(panel) != 0 && !g_strip_wheel) {
            int w = eidos_ui_wheel(panel);

            /* the rows scroll as a page does, quietly; only a question or
             * an edit, which take no scrolling, still get the keys */
            if (!eidos_sui_wheel(w)) {
                q_push(w > 0 ? BW_KEY_UP : BW_KEY_DOWN, w > 0 ? w : -w);
            }
        }
    }
    q_step(in->frame);
}

static const EidosUiRecipe recipe_settings = { "settings", settings_match, settings_run,
                                               settings_reset, 0 };

const EidosUiRecipe *const ui_recipes_settings[] = { &recipe_settings };
const u32 ui_recipes_settings_count = 1;
