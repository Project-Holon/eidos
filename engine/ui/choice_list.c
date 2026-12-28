/*
 * engine/ui/choice_list.c -- the game's own choice lists in the interface's
 * style (engine/ui/choice_list.h).
 *
 * BmpMenuList (arm9/bmp_menulist.c): items 0x00 (a BmpMenuListItem array:
 * a Strbuf and a value, 8 bytes each), count 0x10 (u16), rows 0x12 (u16).
 * Its scroll and row come from BMP_MENULIST_GetPos.  BmpWin
 * (arm9/bmp_win_types.h): bgLayer 0x02, posX 0x03, posY 0x04, width 0x05,
 * height 0x06, in tiles.
 */

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "choice_list.h"
#include "dsmem.h"
#include "input.h"
#include "theme.h"
#include "textbox.h"
#include "theme_pages.h"
#include "game_state.h"

#define WEAK __attribute__((weak))

extern void BMP_MENULIST_GetPos(void *menu, u16 *outScroll, u16 *outRow) WEAK;

#define CHOICE_MAX 32

static int g_target = -1;           /* the row asked for: >= 0 pick it,
                                       -2 - row: only move the cursor there */
static const void *g_list;          /* the list it was asked on             */
static u32 g_key_frame;             /* the last frame a key went in         */
static int g_hover = -1;            /* the row under the pointer last frame */
static int g_px, g_py;              /* the pointer last frame               */
static int g_pick;                  /* the press went down on the cursor's
                                       row, or on a row the mouse was already
                                       over: its click picks the row        */

/* A game string still alive: in the game's memory, with the magic the game
 * clears when it deletes one (arm9/strbuf.c, STRBUF_Delete). */
#define STRBUF_LIVE 0xB6F8D2ECu

static int live_strbuf(const u8 *sb)
{
    return sb != NULL && ((uintptr_t)sb & 3u) == 0 && bw_ds_game_ptr(sb) &&
           rd32(sb, 4) == STRBUF_LIVE;
}

/* Row i's text.  0 when the list is gone: B on a script's list frees its
 * items while the menu's event still names it for a frame (the Trainers'
 * School blackboard, #24); its strings are dead then. */
static int item_text(const u8 *list, int i, char *out, int n)
{
    u8 *items = rdp(list, 0), *sb;

    out[0] = '\0';
    if (items == NULL) {
        return 1;
    }
    if (!bw_ds_game_ptr(items)) {
        return 0;
    }
    sb = rdp(items, 8 * i);
    if (sb != NULL) {
        if (!live_strbuf(sb)) {
            return 0;
        }
        (void)ui_strbuf_utf8(sb, out, n, UI_TEXT_LINES);
    }
    return 1;
}

void ui_choice_list_idle(void)
{
    g_target = -1;
}

/* A place asked for the next list (ui_choice_list_place). */
static int g_pl_on, g_pl_x, g_pl_y, g_pl_w;
static const char *g_pl_title;
static const UiImage *(*g_pl_icon)(const char *text);

void ui_choice_list_place(int x, int y, int minw, const char *title, const UiImage *(*icon)(const char *text))
{
    g_pl_on = 1;
    g_pl_x = x;
    g_pl_y = y;
    g_pl_w = minw;
    g_pl_title = title;
    g_pl_icon = icon;
}

#define HL 0x008BACu        /* the interface's highlight (kit UI_CYAN2) */

/* a over b at k/16 */
static u32 mix16(u32 a, u32 b, int k)
{
    u32 o = 0;
    int sh;

    for (sh = 0; sh < 24; sh += 8) {
        u32 x = (a >> sh) & 255u, y = (b >> sh) & 255u;

        o |= ((x * (u32)k + y * (u32)(16 - k)) / 16u) << sh;
    }
    return o;
}

/* The pointer over the rows (`hover`: the row in view under it, or -1). */
static void choice_pointer(const u8 *list, int scroll, int cur, int hover)
{
    int px = -1, py = -1, pressed = 0, released = 0;
    int held = eidos_ui_pointer(&px, &py, &pressed, &released);
    int moved = px != g_px || py != g_py;

    if (pressed) {
        /* a finger lands where it presses; a mouse was over the row
         * before it pressed */
        g_pick = hover >= 0 && (scroll + hover == cur || (hover == g_hover && !moved));
    }
    /* the cursor follows a moving mouse; a finger moves it by a tap */
    if (hover >= 0 && !held && moved && scroll + hover != cur && g_target == -1) {
        g_target = -2 - (scroll + hover);
        g_list = list;
    }
    g_hover = hover;
    g_px = px;
    g_py = py;
}

/* After the rows: the asked row, of the pointer's or of a test's. */
static void choice_walk(const EidosUiFrame *in, const u8 *list, int count, int cur)
{
    /* Tests: EIDOS_DEBUG_PICK="Battle,Battles for two,Confirm" picks the
     * next named entry when a list holding it opens, as a click would */
    {
        static int picked;
        const char *want = getenv("EIDOS_DEBUG_PICK");

        if (want != NULL && g_target == -1) {
            const char *p = want;
            char label[48];
            int k, n = 0;

            for (k = 0; k < picked && p != NULL; k++) {
                p = strchr(p, ',');
                p = p != NULL ? p + 1 : NULL;
            }
            while (p != NULL && p[n] != '\0' && p[n] != ',' && n < (int)sizeof label - 1) {
                label[n] = p[n];
                n++;
            }
            label[n] = '\0';
            for (k = 0; n > 0 && k < count; k++) {
                char t[48];

                if (item_text(list, k, t, (int)sizeof t) && strcmp(t, label) == 0) {
                    g_target = k;
                    g_list = list;
                    picked++;
                    fprintf(stderr, "eidos: debug pick '%s' (row %d)\n", label, k);
                    break;
                }
            }
        }
    }
    /* walk the game's cursor to the asked row, one key every other frame */
    if (g_target != -1 && g_list == list) {
        int target = g_target >= 0 ? g_target : -2 - g_target;

        if (in->frame - g_key_frame >= 2u) {
            g_key_frame = in->frame;
            if (cur < target) {
                eidos_ui_press(BW_KEY_DOWN, 1);
            } else if (cur > target) {
                eidos_ui_press(BW_KEY_UP, 1);
            } else {
                if (g_target >= 0) {
                    eidos_ui_press(BW_KEY_A, 2);
                }
                g_target = -1;
            }
        }
    } else {
        g_target = -1;
    }
}

int ui_answers_read(const void *list_p, const EidosUiFrame *in, UiAnswers *a)
{
    static char words[UI_ANSWERS_MAX][48], longest[48];
    static const void *was;
    static int was_cur;
    static u32 cur_at, press_at, seen;
    static int pressed;
    const u8 *list = (const u8 *)list_p;
    u16 sc = 0, rw = 0;
    int i, wide = -1, rows, count;

    a->n = 0;
    if (list == NULL || BMP_MENULIST_GetPos == NULL) {
        g_target = -1;
        return 0;
    }
    count = rd16(list, 0x10);
    rows = rd16(list, 0x12);
    if (count < 1 || count > CHOICE_MAX || rows < 1) {
        g_target = -1;
        return 0;
    }
    rows = rows > count ? count : rows > UI_ANSWERS_MAX ? UI_ANSWERS_MAX : rows;
    BMP_MENULIST_GetPos((void *)(uintptr_t)list, &sc, &rw);
    if (list != was || in->frame - seen > 2u) {
        memset(a, 0, sizeof *a);
        was = list;
        was_cur = -1;
        pressed = 0;
    }
    seen = in->frame;
    if (sc + rw != was_cur) {
        was_cur = sc + rw;
        cur_at = in->frame;
    }
    if (!pressed && (g_target >= 0 || (eidos_ui_keys_pressed() & BW_KEY_A) != 0)) {
        pressed = 1;
        press_at = in->frame;
    }
    for (i = 0; i < count; i++) {
        char probe[48];
        int w;

        if (!item_text(list, i, probe, (int)sizeof probe)) {
            g_target = -1;
            return 0;
        }
        w = ui_text_w(probe, UI_FONT_LARGE);
        if (w > wide) {
            wide = w;
            memcpy(longest, probe, sizeof longest);
        }
        if (i >= sc && i < sc + rows) {
            memcpy(words[i - sc], probe, sizeof probe);
        }
    }
    for (i = 0; i < rows; i++) {
        a->label[i] = words[i];
        a->icon[i] = NULL;
    }
    a->longest = longest;
    a->first = sc;
    a->total = count;
    a->cur = rw < rows ? rw : -1;
    a->cur_age = in->frame - cur_at;
    a->press_age = pressed ? in->frame - press_at : UI_NEVER;
    a->n = rows;
    return 1;
}

void ui_answers_input(const void *list_p, const EidosUiFrame *in, const UiAnswers *a)
{
    const u8 *list = (const u8 *)list_p;
    const int cur = a->first + a->cur;
    int i, hover = -1, st[UI_ANSWERS_MAX];

    for (i = 0; i < a->n; i++) {
        st[i] = ui_spot_hit(&a->spot[i]);
        ACC_HOOK(acc_drawn_row, a->spot[i].r.x, a->spot[i].r.y, a->spot[i].r.w, a->spot[i].r.h, i == a->cur);
        if (st[i] & EIDOS_UI_HOVER) {
            hover = i;
        }
    }
    choice_pointer(list, a->first, cur, hover);
    for (i = 0; i < a->n; i++) {
        if (st[i] & EIDOS_UI_CLICK) {
            g_target = g_pick ? a->first + i : -2 - (a->first + i);
            g_list = list;
        }
    }
    if (a->total > a->n) {
        i = eidos_ui_wheel(ui_spot_box(&a->panel));
        i += (ui_spot_hit(&a->up) & EIDOS_UI_CLICK) != 0;
        i -= (ui_spot_hit(&a->down) & EIDOS_UI_CLICK) != 0;
        if (i != 0 && g_target == -1) {
            int to = cur - i;

            to = to < 0 ? 0 : to >= a->total ? a->total - 1 : to;
            g_target = -2 - to;
            g_list = list;
        }
    }
    if (a->n > 1 && a->spot[0].r.w > 0 && a->spot[0].r.y == a->spot[1].r.y) {
        /* the answers stand side by side; the game's list has them under each other */
        const u32 k = eidos_ui_keys_pressed();

        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        if ((k & BW_KEY_LEFT) && cur > 0) {
            ui_game_key(BW_KEY_UP);
        } else if ((k & BW_KEY_RIGHT) && cur < a->total - 1) {
            ui_game_key(BW_KEY_DOWN);
        }
    }
    choice_walk(in, list, a->total, cur);
}

static int sheet_frame(EidosUiCtx *c, int x, int y, int w, int h)
{
    return ui_part_at(c, "sheet", x, y, w, h);
}

int ui_choice_list(EidosUiCtx *c, const EidosUiFrame *in, void *list_p, const void *win_p,
                   float ox, float oy, float s, int style)
{
    const u8 *list = (const u8 *)list_p, *win = (const u8 *)win_p;
    int cw = c->canvas->w, chh = c->canvas->h;
    int count, rows, scroll, row, cur;
    int gx0, gy0, gx1, gy1, pitch, bh, w, h, x, y, i, hover = -1;
    char text[CHOICE_MAX][48];
    EidosUiRect r;
    int placed = g_pl_on, head = 0, indent = 0;

    g_pl_on = 0;
    if (list == NULL || win == NULL || BMP_MENULIST_GetPos == NULL) {
        g_target = -1;
        return 0;
    }
    count = rd16(list, 0x10);
    rows = rd16(list, 0x12);
    if (count < 1 || count > CHOICE_MAX || rows < 1) {
        g_target = -1;
        return 0;
    }
    if (rows > count) {
        rows = count;
    }
    {
        u16 sc = 0, rw = 0;

        BMP_MENULIST_GetPos((void *)list_p, &sc, &rw);
        scroll = sc;
        row = rw;
    }
    cur = scroll + row;

    /* the game's window, its frame included, in canvas pixels: the list
     * stands where the game's stood, at its right edge */
    gx1 = (int)(ox + (float)((win[3] + win[5] + 1) * 8) * s + 0.99f);
    gy0 = (int)(oy + (float)((win[4] - 1) * 8) * s);
    (void)gx0; (void)gy1;
    pitch = placed && g_pl_icon != NULL ? 26 : 18;
    indent = placed && g_pl_icon != NULL ? 28 : 0;
    bh = pitch;
    w = 0;
    for (i = 0; i < count; i++) {
        /* as wide as the longest entry of the whole list, not of the rows shown: the panel keeps its width
         * while the list scrolls (#83: it grew when a longer name came into view and shrank again) */
        char probe[48];
        int tw;

        if (!item_text(list, i, probe, (int)sizeof probe)) {
            g_target = -1;
            return 0;
        }
        tw = ui_text_w(probe, UI_FONT_LARGE) + 30 + indent;
        if (tw > w) {
            w = tw;
        }
    }
    for (i = 0; i < rows; i++) {
        if (!item_text(list, scroll + i, text[i], (int)sizeof text[i])) {
            g_target = -1;
            return 0;
        }
    }
    h = 4 + rows * pitch + 4;
    x = gx1 - w;
    y = gy0;
    if (placed) {
        head = g_pl_title != NULL ? 15 : 0;
        w = w < g_pl_w ? g_pl_w : w;
        h += head;
        x = g_pl_x;
        y = g_pl_y;
    }
    if (x + w > cw - 4) x = cw - 4 - w;
    if (x < 4) x = 4;
    if (y + h > chh - 4) y = chh - 4 - h;
    if (y < 4) y = 4;

    /* the panel in the style of the box it answers (mock-ups n9, n3A) */
    if (placed && sheet_frame(c, x, y, w, h)) {
        /* a theme's sheet, made of the bar it hangs from */
    } else if (ui_theme_active()->textbox != NULL) {
        ui_textbox_frame(c, style == UI_CHOICE_WHITE ? UI_TEXTBOX_NARRATION : UI_TEXTBOX_SYSTEM, x, y, w, h);
    } else if (style == UI_CHOICE_SYSTEM) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x464850u, 240);
    } else if (style == UI_CHOICE_WHITE) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, 0xFFFFFFu, 0x9698A0u, 255);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 235);
    }
    if (head > 0) {
        /* the panel's name, a rule under it */
        u32 tink = style == UI_CHOICE_WHITE ? 0x42424Au : UI_LIGHT;

        ui_text(c, x + 8, y + 3 + ui_text_y(12, UI_FONT_SMALL), g_pl_title, tink, -1, UI_FONT_SMALL, 1);
        ui_fill(c, x + 6, y + head, w - 12, 1, tink, 90);
    }
    for (i = 0; i < rows; i++) {
        r.x = x + 3; r.y = y + 4 + head + i * pitch; r.w = w - 6; r.h = bh;
        if (eidos_ui_hit(r) & EIDOS_UI_HOVER) {
            hover = i;
        }
    }
    choice_pointer(list, scroll, cur, hover);
    for (i = 0; i < rows; i++) {
        int ry = y + 4 + head + i * pitch, st, lit = row == i;
        u32 ink, shadow;

        ACC_HOOK(acc_drawn_row, c->ox + x + 3, c->oy + ry, w - 6, bh, lit);
        r.x = x + 3; r.y = ry; r.w = w - 6; r.h = bh;
        st = eidos_ui_hit(r);
        if (ui_theme_active()->choice_row != NULL) {
            char padded[80];
            const UiImage *ic = indent > 0 ? g_pl_icon(text[i]) : NULL;
            int sp = ui_text_w(" ", UI_FONT_LARGE), k = 0;

            /* the label stands past the picture */
            while (indent > 0 && sp > 0 && k * sp < indent && k < 20) {
                padded[k++] = ' ';
            }
            snprintf(padded + k, sizeof padded - (size_t)k, "%s", text[i]);
            ui_theme_active()->choice_row(c, style, r.x, ry, r.w, bh, padded, lit);
            if (ic != NULL) {
                EidosUiRect saved;

                ui_push(c, 0, 0, &saved);
                ui_clip(c, r.x, ry, r.w, bh);
                ui_image(c, r.x + 6 + (24 - ic->w) / 2, ry + (bh - ic->h) / 2, ic, 1);
                ui_pop(c, 0, 0, &saved);
            }
            if (st & EIDOS_UI_CLICK) {
                g_target = g_pick ? scroll + i : -2 - (scroll + i);
                g_list = list;
            }
            continue;
        }
        if (lit) {
            /* the battle sheet's chosen tile: tinted with the accent,
             * edged in it, its strip, raised a pixel */
            u32 base = style == UI_CHOICE_WHITE ? 0xFFFFFFu : UI_BODY;
            u32 tintc = style == UI_CHOICE_WHITE ? mix16(HL, base, 4) : mix16(HL, base, 5);
            int rr;

            ui_panel(c, r.x, ry - 1, r.w, bh, UI_CUT_TL | UI_CUT_BR, 5, tintc, HL, 250);
            for (rr = 3; rr < bh - 3; rr++) {
                int left = 3 + (rr < 7 ? 7 - rr : 0);

                if (left < 6) {
                    ui_fill(c, r.x + left, ry - 1 + rr, 6 - left, 1, HL, 255);
                }
            }
        }
        if (style == UI_CHOICE_WHITE) {
            ink = 0x42424Au; shadow = 0xADADB5u;
        } else {
            ink = lit ? UI_WHITE : UI_LIGHT; shadow = 0x464850u;
        }
        ui_text(c, r.x + 10 + indent, ry - (lit ? 1 : 0) + ui_text_y(bh, UI_FONT_LARGE), text[i], ink, shadow,
                UI_FONT_LARGE, 1);
        if (indent > 0) {
            const UiImage *ic = g_pl_icon(text[i]);

            if (ic != NULL) {
                EidosUiRect saved;

                ui_push(c, 0, 0, &saved);
                ui_clip(c, r.x, ry - 1, r.w, bh);
                ui_image(c, r.x + 8 + (24 - ic->w) / 2, ry - (lit ? 1 : 0) + (bh - ic->h) / 2, ic, 1);
                ui_pop(c, 0, 0, &saved);
            }
        }
        if (st & EIDOS_UI_CLICK) {
            g_target = g_pick ? scroll + i : -2 - (scroll + i);
            g_list = list;
        }
    }
    /* more rows above or below: the game scrolls its window with the keys */
    if (count > rows) {
        if (scroll > 0) {
            for (i = 0; i < 4; i++) {
                ui_fill(c, x + w / 2 - i, y + 1 + i, 2 * i + 1, 1, UI_CYAN, 255);
            }
        }
        if (scroll + rows < count) {
            for (i = 0; i < 4; i++) {
                ui_fill(c, x + w / 2 - i, y + h - 2 - i, 2 * i + 1, 1, UI_CYAN, 255);
            }
        }
        r.x = x; r.y = y; r.w = w; r.h = h;
        i = eidos_ui_wheel(r);
        if (i != 0 && g_target == -1) {
            int t = cur - i;

            t = t < 0 ? 0 : t >= count ? count - 1 : t;
            g_target = -2 - t;
            g_list = list;
        }
    }

    choice_walk(in, list, count, cur);
    return 1;
}

/* ------------------------------------------------------------------ */
/* The game's touch menus (APP_TASKMENU)                               */
/* ------------------------------------------------------------------ */

/*
 * TaskMenuWork (arm9/app_taskmenu.c): cursorPos 0x00 (u8), isDisableKey
 * 0x10, itemWork 0x1C (TaskMenuItem, 0x0C each: a Strbuf first), and the
 * template at 0x20: itemNum 0x24 (u8), posType 0x2C, charPosX 0x30,
 * charPosY 0x31, width 0x32, height 0x33 (characters; posType not 0: the
 * position is the bottom right).
 */
static int g_tm_focus;              /* our own row when the game takes no keys */
static const void *g_tm_menu;

int ui_taskmenu_count(const void *menu)
{
    int n = menu != NULL ? ((const u8 *)menu)[0x24] : 0;

    return n > 0 && n <= 8 ? n : 0;
}

void ui_taskmenu_tap(const void *menu_p, int i)
{
    const u8 *m = (const u8 *)menu_p;
    int n = ui_taskmenu_count(menu_p), cx, cy, w, h, px, py;

    if (n == 0 || i < 0 || i >= n) {
        return;
    }
    cx = m[0x30];
    cy = m[0x31];
    w = m[0x32] != 0 ? m[0x32] : 13;
    h = m[0x33] != 0 ? m[0x33] : 3;
    px = rd32(m, 0x2C) != 0 ? cx - w : cx;
    py = rd32(m, 0x2C) != 0 ? cy - h * n : cy;
    eidos_ui_tap(px * 8 + w * 4, py * 8 + 8 * h * i + h * 4, 3);
}

int ui_taskmenu(EidosUiCtx *c, void *menu_p, int right, int bottom, int style)
{
    return ui_taskmenu_labels(c, menu_p, right, bottom, style, NULL);
}

int ui_taskmenu_labels(EidosUiCtx *c, void *menu_p, int right, int bottom, int style,
                       const char *const *labels)
{
    const u8 *m = (const u8 *)menu_p;
    int n = ui_taskmenu_count(menu_p), i, w = 0, h, x, y, cur, keys_off, pick = -1;
    char text[8][48];
    u32 k = eidos_ui_keys_pressed();
    EidosUiRect r;

    if (n == 0) {
        return 0;
    }
    for (i = 0; i < n; i++) {
        u8 *items = rdp(m, 0x1C), *sb = items != NULL ? rdp(items, 0x0C * i) : NULL;
        int tw;

        text[i][0] = '\0';
        if (labels != NULL) {
            if (labels[i] != NULL) {
                strncpy(text[i], labels[i], sizeof text[i] - 1);
                text[i][sizeof text[i] - 1] = '\0';
            }
        } else {
            (void)ui_strbuf_utf8(sb, text[i], (int)sizeof text[i], UI_TEXT_LINES);
        }
        tw = ui_text_w(text[i], UI_FONT_LARGE) + 30;
        if (tw > w) w = tw;
    }
    if (w < 60) w = 60;
    h = 4 + n * 18 + 4;
    x = right - w;
    y = bottom - h;
    if (menu_p != g_tm_menu) {
        g_tm_menu = menu_p;
        g_tm_focus = m[0x00] < n ? m[0x00] : 0;
    }
    /* the game moves its own cursor with the keys, unless it takes none
     * (then the keys move ours and A taps the row) */
    keys_off = rd32(m, 0x10) != 0;
    if (keys_off) {
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_A);
        if (k & BW_KEY_UP) g_tm_focus = (g_tm_focus + n - 1) % n;
        if (k & BW_KEY_DOWN) g_tm_focus = (g_tm_focus + 1) % n;
        if (k & BW_KEY_A) pick = g_tm_focus;
        cur = g_tm_focus;
    } else {
        cur = m[0x00];
    }
    if (ui_theme_active()->textbox != NULL) {
        ui_textbox_frame(c, style == UI_CHOICE_WHITE ? UI_TEXTBOX_NARRATION : UI_TEXTBOX_SYSTEM, x, y, w, h);
    } else if (style == UI_CHOICE_SYSTEM) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, 0x000000u, 0x464850u, 240);
    } else if (style == UI_CHOICE_WHITE) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, 0xFFFFFFu, 0x9698A0u, 255);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 235);
    }
    for (i = 0; i < n; i++) {
        int ry = y + 4 + i * 18, st, lit, rr;
        u32 ink, shadow;

        r.x = x + 3; r.y = ry; r.w = w - 6; r.h = 18;
        st = eidos_ui_hit(r);
        if (st & EIDOS_UI_HOVER) {
            g_tm_focus = i;
        }
        lit = (st & EIDOS_UI_HOVER) || (eidos_ui_keys_lit() && i == cur);
        ACC_HOOK(acc_drawn_row, c->ox + r.x, c->oy + ry, r.w, 18, lit);
        if (ui_theme_active()->choice_row != NULL) {
            ui_theme_active()->choice_row(c, style, r.x, ry, r.w, 18, text[i], lit);
            if (st & EIDOS_UI_CLICK) {
                pick = i;
            }
            continue;
        }
        if (lit) {
            u32 base = style == UI_CHOICE_WHITE ? 0xFFFFFFu : UI_BODY;

            ui_panel(c, r.x, ry - 1, r.w, 18, UI_CUT_TL | UI_CUT_BR, 5,
                     mix16(HL, base, style == UI_CHOICE_WHITE ? 4 : 5), HL, 250);
            for (rr = 3; rr < 18 - 3; rr++) {
                int left = 3 + (rr < 7 ? 7 - rr : 0);

                if (left < 6) {
                    ui_fill(c, r.x + left, ry - 1 + rr, 6 - left, 1, HL, 255);
                }
            }
        }
        if (style == UI_CHOICE_WHITE) {
            ink = 0x42424Au; shadow = 0xADADB5u;
        } else {
            ink = lit ? UI_WHITE : UI_LIGHT; shadow = 0x464850u;
        }
        ui_text(c, r.x + 10, ry - (lit ? 1 : 0) + ui_text_y(18, UI_FONT_LARGE), text[i], ink, shadow,
                UI_FONT_LARGE, 1);
        if (st & EIDOS_UI_CLICK) {
            pick = i;
        }
    }
    if (pick >= 0) {
        ui_taskmenu_tap(menu_p, pick);
    }
    return 1;
}
