/*
 * engine/ui/field/cgear_page.c -- the C-Gear with one screen as pages a
 * theme draws (pages/cgear.h): its menu under the top bar, and the page
 * where the player gives the board its colours.
 *
 * The board is the game's: what a frame is, which one carries a mark and
 * the shape of them all are read from the save (CGearSave), the pictures
 * come from the C-Gear's own archive.  A change goes through the C-Gear's
 * own functions (ov029), on the game's thread, by its own rule: the last
 * dark, IR, WIRELESS or ONLINE frame keeps its colour.  The DS does it with
 * the wrench at the C-Gear's foot; with one screen nothing else shows the
 * board, so its page takes the wrench's place.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../assets.h"
#include "../core/core.h"
#include "../key_move.h"
#include "../spoken.h"
#include "../theme.h"
#include "../theme_pages.h"
#include "cgear_page.h"

/* CGearWork (src/game/ov029/c_gear_types.h) */
#define GEAR_SAVE    0x020u     /* the save's part: the board                  */
#define GEAR_COMMAND 0x214u     /* what it was told to do, 0: nothing          */
#define GEAR_SHAPE   0x458u
#define GEAR_GIRL    0x459u
#define GEAR_ON      0x45Au

#define GEAR_OVERLAY 29
#define ROLL_KEYS (BW_KEY_L | BW_KEY_R)
#define SE_PAINT 0x628          /* C_GEAR_HandleButton's                       */
#define SE_MOVE  0x548
#define SE_REFUSED 0x552

extern u32 CGEAR_SAVE_GetPanelValue(const void *save, int column, int row) WEAK;
extern int CGEAR_SAVE_GetPanelFlag(const void *save, int column, int row) WEAK;
extern void ov029_C_GEAR_SetCellKind(void *work, void *save, int column, int row, int kind) WEAK;
extern int ov029_C_GEAR_CountCellsOfKind(void *work, int kind) WEAK;
extern void ov029_C_GEAR_HandleButton(void *work, int button) WEAK;

/* ---- the pictures (a/0/3/0): C_GEAR_LoadSkin, C_GEAR_DrawTile ---- */

#define GEAR_ARC "a/0/3/0"
#define COLORS_AT 0x28u         /* an NCLR's colours                           */
#define CHARS_AT  0x30u         /* an NCGR's characters                        */
#define SHEET     (UI_CGEAR_CELL * 5)

static const u8 k_colors[2] = { 13, 6 };        /* a palette for him and for her (d_021F31E0) */
static const u8 k_chars[2] = { 14, 7 };         /* the first shape's characters (d_021F32E0) */
static const u8 k_first[UI_CGEAR_KINDS] = { 24, 12, 16, 20, 24 };       /* a kind's first character (d_021F3354) */
/* a kind's row of the palette for each step (d_021F323C); a dark frame has its first in every column (d_021F32B3) */
static const u8 k_row[UI_CGEAR_KINDS][UI_CGEAR_LIT + 1] = {
    { 6, 5, 4, 3, 2 }, { 5, 4, 3, 2, 1 }, { 5, 4, 3, 2, 1 }, { 5, 4, 3, 2, 1 }, { 5, 4, 3, 2, 1 },
};
static const u8 k_step[UI_CGEAR_COLS] = { 0, 1, 2, 3, 4, 3, 2, 1, 0 };
/* the marks' sequences by kind (d_021F3548), and their colours (d_021F31C8) */
static const s8 k_mark_seq[UI_CGEAR_KINDS] = { -1, 8, 9, 10, -1 };
static const UiSheet k_mark_sheet[2] = { { GEAR_ARC, 22, 19, 21, 20 }, { GEAR_ARC, 22, 12, 21, 20 } };

static struct {
    UiImage im;
    int tried;
} g_cells[2][UI_CGEAR_SHAPES];
static u32 g_cells_gen;

static void frame_put(u8 *rgba, const u8 *chars, const u16 *colors, int kind, int step)
{
    int ty, tx, y, x;

    for (ty = 0; ty < 4; ty++) {
        for (tx = 0; tx < 4; tx++) {
            const u8 *t = chars + ((u32)k_first[kind] + (u32)ty * 32u + (u32)tx) * 32u;

            for (y = 0; y < 8; y++) {
                for (x = 0; x < 8; x++) {
                    const int v = t[y * 4 + x / 2] >> (x % 2 * 4) & 15;
                    u8 *q = rgba + ((size_t)(kind * UI_CGEAR_CELL + ty * 8 + y) * SHEET + (size_t)(step * UI_CGEAR_CELL + tx * 8 + x)) * 4;

                    if (v != 0) {
                        const u32 c = colors[k_row[kind][step] * 16 + v];

                        q[0] = (u8)((c & 31u) * 255u / 31u);
                        q[1] = (u8)((c >> 5 & 31u) * 255u / 31u);
                        q[2] = (u8)((c >> 10 & 31u) * 255u / 31u);
                        q[3] = 255;
                    }
                }
            }
        }
    }
}

/* The frames of a shape, in every kind and step; NULL when the data is missing. */
static const UiImage *cells_of(int girl, int shape)
{
    UiImage *im = &g_cells[girl][shape].im;
    u32 cs = 0, ps = 0;
    u8 *chr, *pal;
    int k, s;

    if (g_cells_gen != eidos_ui_data_generation()) {
        for (k = 0; k < 2; k++) {
            for (s = 0; s < UI_CGEAR_SHAPES; s++) {
                free((void *)g_cells[k][s].im.rgba);
                memset(&g_cells[k][s], 0, sizeof g_cells[k][s]);
            }
        }
        g_cells_gen = eidos_ui_data_generation();
    }
    if (g_cells[girl][shape].tried) {
        return im->rgba != NULL ? im : NULL;
    }
    g_cells[girl][shape].tried = 1;
    chr = ui_path_member(GEAR_ARC, (u32)k_chars[girl] + (u32)shape, &cs);
    pal = ui_path_member(GEAR_ARC, k_colors[girl], &ps);
    if (chr != NULL && pal != NULL && cs >= CHARS_AT + (24u + 3u * 32u + 4u) * 32u && ps >= COLORS_AT + 7u * 32u) {
        u16 colors[7 * 16];

        memcpy(colors, pal + COLORS_AT, sizeof colors);
        im->rgba = (u8 *)calloc((size_t)SHEET * SHEET, 4);
        for (k = 0; im->rgba != NULL && k < UI_CGEAR_KINDS; k++) {
            im->w = im->h = SHEET;
            for (s = 0; s <= UI_CGEAR_LIT; s++) {
                frame_put((u8 *)im->rgba, chr + CHARS_AT, colors, k, s);
            }
        }
    }
    free(chr);
    free(pal);
    return im->rgba != NULL ? im : NULL;
}

/* ---- the themes' drawing ---- */

static const u8 *cell_dot(const UiImage *cells, int kind, int step, int x, int y)
{
    return cells->rgba + ((size_t)(kind * UI_CGEAR_CELL + y) * (size_t)cells->w + (size_t)(step * UI_CGEAR_CELL + x)) * 4;
}

static u32 dot_rgb(const u8 *q)
{
    return (u32)q[0] << 16 | (u32)q[1] << 8 | q[2];
}

void ui_cgear_cell(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, int k, int a)
{
    int i, j;

    for (j = 0; cells != NULL && j < UI_CGEAR_CELL; j++) {
        for (i = 0; i < UI_CGEAR_CELL; i++) {
            const u8 *q = cell_dot(cells, kind, step, i, j);

            if (q[3] != 0) {
                ui_fill(c, x + i * k, y + j * k, k, k, UI_RAW(dot_rgb(q)), a);
            }
        }
    }
}

void ui_cgear_cell_half(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, u32 tint, int a)
{
    int i, j, n;

    for (j = 0; cells != NULL && j < UI_CGEAR_CELL / 2; j++) {
        for (i = 0; i < UI_CGEAR_CELL / 2; i++) {
            const u8 *best = NULL;
            int light = -1;

            for (n = 0; n < 4; n++) {
                const u8 *q = cell_dot(cells, kind, step, 2 * i + (n & 1), 2 * j + (n >> 1));
                const int l = q[3] != 0 ? q[0] + q[1] + q[2] : -1;

                if (l > light) {
                    light = l;
                    best = q;
                }
            }
            if (best != NULL && (tint == 0 || light >= 50)) {
                ui_fill(c, x + i, y + j, 1, 1, UI_RAW(tint != 0 ? tint : dot_rgb(best)), a);
            }
        }
    }
}

void ui_cgear_board_half(EidosUiCtx *c, const UiCgearBoard *b, int x, int y, u32 dark)
{
    int col, row;

    for (col = 0; col < UI_CGEAR_COLS; col++) {
        for (row = 0; row < b->rows[col]; row++) {
            const UiCgearCell *q = &b->cell[col][row];
            const int cx = x + 16 * col, cy = y + (col & 1 ? 0 : 8) + 16 * row, from_side = col < 5 ? col : 8 - col;

            if (q->kind == UI_CGEAR_DARK) {
                ui_cgear_cell_half(c, b->cells, UI_CGEAR_PLAIN, UI_CGEAR_LIT, cx, cy, dark, 255);
                continue;
            }
            /* (the sides less dark than the game's: so small they would be lost) */
            ui_cgear_cell_half(c, b->cells, q->kind, q->mark ? UI_CGEAR_LIT : 2 + from_side / 2, cx, cy, 0, 255);
            if (q->mark) {
                ui_fill(c, cx + 7, cy + 6, 2, 4, UI_RAW(0xFFFFFFu), 255);
                ui_fill(c, cx + 6, cy + 7, 4, 2, UI_RAW(0xFFFFFFu), 255);
            }
        }
    }
}

/* A mark with its name: up and to the right as on the DS, to the left in the last two columns, and down in the top row of
 * the longer ones, so that it stays on the page.  The letters are never mirrored. */
static void mark_large(EidosUiCtx *c, const UiCgearCustom *m, int kind, int col, int row, int x, int y, int right)
{
    const UiImage *im = m->mark[kind];
    const int left = col >= 7, down = (col & 1) && row == 0;
    int i, j, w = 0;

    if (im == NULL) {
        return;
    }
    x += 2 * UI_CGEAR_CELL / 2;
    y += 2 * UI_CGEAR_CELL / 2;
    /* from the frame's middle: the ring to 10, then the line, then the name from 20 on */
    for (j = 0; left && j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            if (im->rgba[((size_t)j * (size_t)im->w + (size_t)i) * 4 + 3] != 0 && i > w) {
                w = i;
            }
        }
    }
    for (j = 0; j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            const u8 *q = im->rgba + ((size_t)j * (size_t)im->w + (size_t)i) * 4;
            const int fx = m->mark_x[kind] - UI_CGEAR_CELL / 2 + i, fy = m->mark_y[kind] - UI_CGEAR_CELL / 2 + j;
            const int name = fx >= 18;
            int px = fx, py = fy;

            if (q[3] == 0) {
                continue;
            }
            if (left) {
                px = name ? -19 - (m->mark_x[kind] - UI_CGEAR_CELL / 2 + w - fx) : -fx;
            }
            if (down) {
                py = name ? fy + 34 : -2 - fy;     /* (the ring's middle is a dot above the frame's) */
            }
            if (x + 2 * px + 2 <= right) {
                ui_fill(c, x + 2 * px, y + 2 * py, 2, 2, UI_RAW(dot_rgb(q)), 255);
            }
        }
    }
}

/* The frame's outline two dots of it wide, all round it, in one colour. */
static void rim_large(EidosUiCtx *c, const UiImage *cells, int kind, int x, int y, u32 rgb)
{
    int a, b, i, j;

    for (a = -2; a <= 2; a++) {
        for (b = -2; b <= 2; b++) {
            if (abs(a) + abs(b) != 2 && abs(a) + abs(b) != 3) {
                continue;
            }
            for (j = 0; j < UI_CGEAR_CELL; j++) {
                for (i = 0; i < UI_CGEAR_CELL; i++) {
                    if (cell_dot(cells, kind, UI_CGEAR_LIT, i, j)[3] != 0) {
                        ui_fill(c, x + 2 * (i + a), y + 2 * (j + b), 2, 2, UI_RAW(rgb), 255);
                    }
                }
            }
        }
    }
}

void ui_cgear_board_large(EidosUiCtx *c, UiCgearCustom *m, int x, int y, u32 rim, int right)
{
    const UiCgearBoard *b = m->board;
    int pass, col, row;

    for (pass = 0; pass < 3; pass++) {
        for (col = 0; col < UI_CGEAR_COLS; col++) {
            for (row = 0; row < b->rows[col]; row++) {
                const UiCgearCell *q = &b->cell[col][row];
                const int cx = x + 64 * col, cy = y + (col & 1 ? 0 : 32) + 64 * row;
                const int cur = m->at_lit && col == m->cur_col && row == m->cur_row;

                if (pass == 0) {
                    memset(&m->cell_spot[col][row], 0, sizeof m->cell_spot[col][row]);
                    m->cell_spot[col][row].r = ui_rect(cx, cy, 64, 64);
                    if (!cur) {
                        ui_cgear_cell(c, b->cells, q->kind, q->step, cx, cy, 2, 255);
                    }
                } else if (pass == 1 && cur && b->cells != NULL) {
                    rim_large(c, b->cells, q->kind != UI_CGEAR_DARK ? q->kind : UI_CGEAR_PLAIN, cx, cy, rim);
                    ui_cgear_cell(c, b->cells, q->kind, UI_CGEAR_LIT, cx, cy, 2, 255);
                } else if (pass == 2 && q->mark) {
                    mark_large(c, m, q->kind, col, row, cx, cy, right);
                }
            }
        }
    }
}

/* ---- the board ---- */

static UiCgearBoard g_board;

static void board_read(void)
{
    static const u32 k_rgb[2][UI_CGEAR_KINDS] = { { 0x0C1C14u, 0xE02840u, 0xF89818u, 0x1090F8u, 0x18A060u },
                                                  { 0x1C0C18u, 0xE02840u, 0xF89818u, 0x1090F8u, 0x803078u } };
    const u8 *gear = (const u8 *)g_field_cgear_panel;
    const void *save = rdp(gear, GEAR_SAVE);
    UiCgearBoard *b = &g_board;
    int col, row;

    memset(b, 0, sizeof *b);
    b->on = rd8(gear, GEAR_ON) != 0;
    b->girl = rd8(gear, GEAR_GIRL) == 1u;
    b->shape = rd8(gear, GEAR_SHAPE) % UI_CGEAR_SHAPES;
    b->cells = cells_of(b->girl, b->shape);
    memcpy(b->rgb, k_rgb[b->girl], sizeof b->rgb);
    for (col = 0; col < UI_CGEAR_COLS; col++) {
        b->rows[col] = col & 1 ? 4 : 3;
        for (row = 0; row < b->rows[col] && b->on; row++) {     /* (off: C_GEAR_GetCellKind says dark) */
            UiCgearCell *q = &b->cell[col][row];
            const int marked = CGEAR_SAVE_GetPanelFlag(save, col, row) != 0;

            q->kind = (int)(CGEAR_SAVE_GetPanelValue(save, col, row) % UI_CGEAR_KINDS);
            q->mark = marked && k_mark_seq[q->kind] >= 0;
            q->step = q->kind == UI_CGEAR_DARK && !marked ? 0 : marked ? UI_CGEAR_LIT : k_step[col];
        }
    }
}

/* The C-Gear's own code and the board are there. */
static int board_there(void)
{
    return g_field_cgear_panel != NULL && bw_overlay_is_loaded(GEAR_OVERLAY) && rdp(g_field_cgear_panel, GEAR_SAVE) != NULL
        && CGEAR_SAVE_GetPanelValue != NULL && CGEAR_SAVE_GetPanelFlag != NULL && ov029_C_GEAR_SetCellKind != NULL
        && ov029_C_GEAR_CountCellsOfKind != NULL && ov029_C_GEAR_HandleButton != NULL;
}

int cgear_page_on(void)
{
    const char *e = ui_getenv("EIDOS_UI_PAGES");

    if ((e != NULL && e[0] == '0') || !board_there()) {
        return 0;
    }
    return UI_THEME_PAGE(cgear) || ui_theme_active()->cgear_sheet == NULL;
}

/* ---- the menu ---- */

static UiCgearMenu g_menu;
static u32 g_seen, g_opened, g_cur_at, g_closed;
static int g_going;             /* it goes back into the bar */
static int g_keep_cur;          /* back from its page: the cursor stays */
static volatile int g_fresh, g_drawn;   /* CGEAR_UI_*: what was drawn a moment ago, for cgear_ui_now, which has no frame of its own */

static void menu_fill(const EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    static const struct {
        const char *label;
        s8 kind;
        u32 rgb;
    } k_entry[UI_CGEAR_ENTRIES] = {
        { "IR", UI_CGEAR_IR, 0xE0384Au }, { "ONLINE", UI_CGEAR_ONLINE, 0x2F7FE8u }, { "WIRELESS", UI_CGEAR_WIRELESS, 0xF08A24u },
        { "C-GEAR", UI_NO_VALUE, 0x38C878u }, { "SURVEY RADAR", UI_NO_VALUE, 0 }, { "TAG LOG", UI_NO_VALUE, 0 },
        { "HELP", UI_NO_VALUE, 0 }, { "CUSTOMIZATION", UI_NO_VALUE, 0 },
    };
    UiCgearMenu *m = &g_menu;
    int i;

    board_read();
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = g_going ? in->frame - g_closed : UI_NEVER;
    memset(&m->from, 0, sizeof m->from);
    m->from.r = ui_rect(g_field_cgear_btn_x, 0, small_button_w("C-GEAR", NULL), top);
    m->bar = top;
    m->board = &g_board;
    m->gear_on = l->on >> UI_GEAR_POWER & 1;
    m->n = UI_CGEAR_ENTRIES;
    for (i = 0; i < m->n; i++) {
        UiCgearEntry *e = &m->entry[i];

        e->label = ui_tr(k_entry[i].label);
        e->kind = k_entry[i].kind;
        e->rgb = k_entry[i].rgb;
        e->placed = 1;
        e->picture = NULL;
        e->on = i == UI_GEAR_IR || i > UI_GEAR_POWER ? UI_NO_VALUE : l->on >> i & 1;
        e->state = i == UI_GEAR_IR ? ui_tr("Not available") : e->on == UI_NO_VALUE ? "" : ui_tr(e->on ? "On" : "Off");
        e->lit = i == UI_GEAR_ONLINE ? l->online : i == UI_GEAR_WIRELESS ? l->wireless : i == UI_GEAR_POWER && m->gear_on;
        /* IR: eidos has no infrared link yet.  Off, the C-Gear takes its power button alone (C_GEAR_HandleButton) */
        e->off = i == UI_GEAR_IR || (i > UI_GEAR_POWER && !m->gear_on);
    }
    m->words = m->question = m->warning = "";
    m->hints.n = 0;
    m->hints.right = "";
}

static void menu_draw(EidosUiCtx *c, const EidosUiFrame *in)
{
    UiCgearMenu *m = &g_menu;
    int i;

    for (i = 0; i < m->n; i++) {
        m->entry[i].spot.r.w = 0;
    }
    m->way = m->foot = 0;
    m->cur_age = in->frame - g_cur_at;
    if (UI_THEME_PAGE(cgear)) {
        ui_theme_pages()->cgear(c, m);
    } else {
        field_cgear_plain(c, m);
    }
    if (m->way > 0 && (g_going || m->in.age <= (u32)m->way)) {
        ui_page_own_motion();
    }
}

static void menu_begin(const EidosUiFrame *in)
{
    if (in->frame - g_seen > 2u) {
        g_opened = in->frame;
        g_going = 0;
        if (!g_keep_cur) {
            g_menu.cur = UI_GEAR_ONLINE;
        }
        g_keep_cur = 0;
        g_menu.at_lit = eidos_ui_keys_lit();
    }
    g_seen = in->frame;
}

static void menu_to(int entry, const EidosUiFrame *in)
{
    if (entry != g_menu.cur) {
        g_menu.cur = entry;
        g_cur_at = in->frame;
    }
}

/* The arrows: the nearest entry that way, wherever the theme has put it.  A leaning column counts as upright, or the
 * entry above would lie to the right too. */
static void menu_keys(u32 k, const EidosUiFrame *in)
{
    UiCgearMenu *m = &g_menu;
    EidosUiRect at[UI_CGEAR_ENTRIES];
    int can[UI_CGEAR_ENTRIES], i, dx, dy, to;

    if (!ui_key_arrow(k, &dx, &dy)) {
        return;
    }
    for (i = 0; i < m->n; i++) {
        at[i] = m->entry[i].spot.r;
        at[i].x += (int)(m->entry[i].spot.lean_l * (float)at[i].y);
        can[i] = !m->entry[i].off && at[i].w > 0;
    }
    for (i = 0; i < m->n; i++) {
        const int beside = at[i].x >= at[m->cur].x + at[m->cur].w || at[i].x + at[i].w <= at[m->cur].x;
        const int apart = at[i].y >= at[m->cur].y + at[m->cur].h || at[i].y + at[i].h <= at[m->cur].y;

        /* in the entry's own row or column; only the board under a row of entries is reached from all of them */
        can[i] &= dx != 0 ? beside && !apart : apart && (!beside || i == UI_GEAR_CUSTOMIZE);
    }
    to = ui_key_nearest(at, can, m->n, m->cur, dx, dy, 2, UI_KEY_CONE);
    if (to >= 0) {
        menu_to(to, in);
        eidos_ui_sound(SE_MOVE);
    }
}

int cgear_page_menu(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    UiCgearMenu *m = &g_menu;
    int i, hint, chosen = -1, over = 0;
    u32 k;

    menu_begin(in);
    menu_fill(c, in, top, l);
    m->shows = 0;
    g_drawn = CGEAR_UI_MENU;
    g_fresh = 12;
    eidos_ui_take_keys(UI_KEY_ARROWS | BW_KEY_A | BW_KEY_B);
    k = m->in.age == 0 ? 0 : eidos_ui_keys_pressed();
    if (m->entry[m->cur].off) {
        menu_to(UI_GEAR_POWER, in);     /* the C-Gear went off */
    }
    /* (not while it slides in: the entries pass under a pointer that rests) */
    for (i = 0; i < m->n && m->in.age > (u32)m->way; i++) {
        const int st = m->entry[i].off ? 0 : ui_spot_hit(&m->entry[i].spot);

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit()) {
            menu_to(i, in);
            over = 1;
        }
        if (st & EIDOS_UI_CLICK) {
            menu_to(i, in);
            chosen = i;
        }
    }
    menu_keys(k, in);
    m->at_lit = over || eidos_ui_keys_lit();
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = ui_tr("Choose");
    m->hints.hint[1].key = "Arrows";
    m->hints.hint[1].what = ui_tr("Move");
    m->hints.hint[2].key = "B";
    m->hints.hint[2].what = ui_tr("Close");
    m->hints.n = 3;
    m->hints.hint[0].spot.r.w = m->hints.hint[1].spot.r.w = m->hints.hint[2].spot.r.w = 0;
    menu_draw(c, in);
    hint = ui_page_hints_tapped(&m->hints);
    if ((k & BW_KEY_A) || hint == 0) {
        chosen = m->cur;
    }
    if (chosen >= 0) {
        eidos_ui_sound(0x54C);
        if (chosen == UI_GEAR_CUSTOMIZE) {
            g_keep_cur = 1;
            g_going = 0;
            return 2;
        }
        field_cgear_press(chosen);
    }
    if (chosen >= 0 || (k & BW_KEY_B) || hint == 2 || field_right_click(in)) {
        if (chosen < 0) {
            eidos_ui_sound(0x551);
        }
        g_going = m->way > 0;
        g_closed = in->frame;
        return 1;
    }
    return 0;
}

int cgear_page_show(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    menu_begin(in);
    menu_fill(c, in, top, l);
    g_menu.in.age = 600;            /* (the sheet's own unfolding is laid over it) */
    g_menu.shows = 1;
    g_menu.at_lit = 0;
    menu_draw(c, in);
    return g_menu.foot;
}

void cgear_page_tail(EidosUiCtx *c, const EidosUiFrame *in)
{
    if (!g_going && g_field_show_cgear == 0 && in->frame - g_seen == 1u && g_menu.way > 0 && !g_menu.shows) {
        g_going = 1;                    /* closed by the bar's own button */
        g_closed = in->frame;
    }
    if (!g_going || in->frame == g_closed) {
        return;
    }
    if (in->frame - g_closed > (u32)g_menu.way || !UI_THEME_PAGE(cgear) || !board_there()) {
        g_going = 0;
        return;
    }
    g_menu.in.closing = in->frame - g_closed;
    menu_draw(c, in);
}

/* ---- the page of the colours ---- */

static UiCgearCustom g_custom;
static u32 g_custom_seen, g_custom_opened;

/* What the game is asked to do, on its own thread. */
static struct {
    volatile int busy;
    int col, row, kind;         /* the frame gets this kind ...                */
    int steps;                  /* ... or, above 0, the shape goes on so many  */
} g_ask;

static void ask_run(void *arg)
{
    u8 *gear = (u8 *)g_field_cgear_panel;

    (void)arg;
    if (gear != NULL && board_there() && rd8(gear, GEAR_ON) != 0 && rd32(gear, GEAR_COMMAND) == 0u) {
        for (; g_ask.steps > 0; g_ask.steps--) {
            ov029_C_GEAR_HandleButton(gear, 5);
        }
        if (g_ask.kind >= 0) {
            const int now = (int)(CGEAR_SAVE_GetPanelValue(rdp(gear, GEAR_SAVE), g_ask.col, g_ask.row));

            if (now == UI_CGEAR_PLAIN || ov029_C_GEAR_CountCellsOfKind(gear, now) > 1) {
                ov029_C_GEAR_SetCellKind(gear, rdp(gear, GEAR_SAVE), g_ask.col, g_ask.row, g_ask.kind);
            }
        }
    }
    g_ask.busy = 0;
}

static void ask(int kind, int steps)
{
    if (g_ask.busy) {
        return;
    }
    g_ask.col = g_custom.cur_col;
    g_ask.row = g_custom.cur_row;
    g_ask.kind = kind;
    g_ask.steps = steps;
    g_ask.busy = 1;
    if (!eidos_ui_game_call(ask_run, NULL)) {
        g_ask.busy = 0;
    } else if (kind >= 0) {
        eidos_ui_sound(SE_PAINT);       /* (the shape's button has its sound from the game) */
    }
}

static int count_of(int kind)
{
    int col, row, n = 0;

    for (col = 0; col < UI_CGEAR_COLS; col++) {
        for (row = 0; row < g_board.rows[col]; row++) {
            n += g_board.cell[col][row].kind == kind;
        }
    }
    return n;
}

/* UP and DOWN in the column; LEFT and RIGHT to the frame with the same number from the top, from a fourth to the third. */
static void custom_move(u32 k)
{
    UiCgearCustom *m = &g_custom;
    int col = m->cur_col, row = m->cur_row, dx, dy;

    if (!ui_key_arrow(k, &dx, &dy)) {
        return;
    }
    col = ui_clamp(col + dx, 0, UI_CGEAR_COLS - 1);
    row = ui_clamp(row + dy, 0, g_board.rows[col] - 1);
    if (col != m->cur_col || row != m->cur_row) {
        m->cur_col = col;
        m->cur_row = row;
        eidos_ui_sound(SE_MOVE);
    }
}

/* What the pointer did: the colour it asked for, or -1; *steps: the shape it asked for. */
static int custom_pointer(int *steps)
{
    UiCgearCustom *m = &g_custom;
    int col, row, i, kind = -1;

    for (col = 0; col < UI_CGEAR_COLS; col++) {
        for (row = 0; row < g_board.rows[col]; row++) {
            const int st = ui_spot_hit(&m->cell_spot[col][row]);

            if (((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() && !eidos_ui_is_touch()) || (st & EIDOS_UI_CLICK)) {
                m->cur_col = col;
                m->cur_row = row;
            }
            if (st & EIDOS_UI_CLICK) {
                kind = (g_board.cell[col][row].kind + 1) % UI_CGEAR_KINDS;
            }
        }
    }
    for (i = 0; i < UI_CGEAR_SHAPES; i++) {
        if (ui_spot_hit(&m->shape_spot[i]) & EIDOS_UI_CLICK) {
            *steps = (i + UI_CGEAR_SHAPES - g_board.shape) % UI_CGEAR_SHAPES;
        }
    }
    *steps = ui_spot_hit(&m->next) & EIDOS_UI_CLICK ? 1 : ui_spot_hit(&m->prev) & EIDOS_UI_CLICK ? UI_CGEAR_SHAPES - 1 : *steps;
    for (i = 0; i < UI_CGEAR_KINDS; i++) {
        if (ui_spot_hit(&m->color[i].spot) & EIDOS_UI_CLICK) {
            kind = i;
        }
    }
    return kind;
}

static void custom_fill(EidosUiCtx *c, const EidosUiFrame *in)
{
    static const char *const k_name[UI_CGEAR_KINDS] = { "", "IR", "WIRELESS", "ONLINE", "" };
    static char clock[8], words[96];
    UiCgearCustom *m = &g_custom;
    const int now = g_board.cell[m->cur_col][m->cur_row].kind;
    int i;

    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_custom_opened;
    m->in.closing = UI_NEVER;
    ui_page_top(&m->top, ui_tr("CUSTOMIZATION"), "", clock, (int)sizeof clock);
    m->board = &g_board;
    m->at_lit = 1;                  /* (a colour touched directly goes to it) */
    m->shape_label = ui_tr("Shape");
    m->color_label = ui_tr("Color");
    m->refused = now != UI_CGEAR_PLAIN && count_of(now) <= 1;
    for (i = 0; i < UI_CGEAR_KINDS; i++) {
        m->mark[i] = k_mark_seq[i] < 0 ? NULL
                                       : ui_cell_picture(&k_mark_sheet[g_board.girl], k_mark_seq[i], 0, 4096, &m->mark_x[i],
                                                         &m->mark_y[i]);
        /* its place: the frame's corner and (16, 15) (C_GEAR_UpdateTileMarkers) */
        m->mark_x[i] += 16;
        m->mark_y[i] += 15;
        m->color[i].label = k_name[i][0] != '\0' ? ui_tr(k_name[i]) : "";
        m->color[i].off = m->refused && i != now;
    }
    for (i = 0; i < UI_CGEAR_SHAPES; i++) {
        m->shape[i] = cells_of(g_board.girl, i);
    }
    if (m->refused && k_name[now][0] != '\0') {
        snprintf(words, sizeof words, ui_tr("One %s frame must stay."), ui_tr(k_name[now]));
        m->words = words;
    } else {
        m->words = ui_tr(m->refused ? "One dark frame must stay." : "You can customize them to your liking.");
    }
    m->hints.n = 3;
    m->hints.right = "";
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = ui_tr("Color");
    m->hints.hint[0].off = m->refused;
    m->hints.hint[1].key = "L R";
    m->hints.hint[1].what = ui_tr("Shape");
    m->hints.hint[2].key = "B";
    m->hints.hint[2].what = ui_tr("Back");
}

/* Kosmos: the C-Gear's screen in a panel, the two choices as lists under it. */
static void custom_plain(EidosUiCtx *c, UiCgearCustom *m)
{
    const char *pairs[6];
    const int x0 = (m->in.w - 640) / 2, y0 = (m->in.h - 360) / 2, now = m->board->cell[m->cur_col][m->cur_row].kind;
    int i, x;

    ui_header(c, 6, 5, m->in.w - 12, ui_tr("C-GEAR"), m->top.title, NULL, UI_SKY);
    ui_panel(c, x0 + 8, y0 + 29, 624, 262, UI_CUT_TL | UI_CUT_BR, 7, 0x040806u, UI_SKY, 255);
    ui_cgear_board_large(c, m, x0 + 32, y0 + 32, 0x70D8F8u, x0 + 628);
    ui_panel(c, x0 + 8, y0 + 294, 624, 46, UI_CUT_TL | UI_CUT_BR, 7, UI_BODY, UI_EDGE, 255);
    x = ui_text(c, x0 + 16, y0 + 297, m->color_label, UI_SKY, UI_EDGE, UI_FONT_LARGE, 1);
    ui_text(c, x + 12, y0 + 297, m->words, m->refused ? UI_BAGY : UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
    for (i = 0; i < UI_CGEAR_KINDS; i++) {
        const int kx = x0 + 14 + 75 * i, ky = y0 + 314, on = i == now, off = m->color[i].off;

        ui_panel(c, kx, ky, 72, 22, UI_CUT_TL | UI_CUT_BR, 4, on ? UI_NAVY2 : UI_BODY2, on ? UI_CYAN : UI_EDGE2, 255);
        ui_fill(c, kx + 5, ky + 5, 12, 12, UI_EDGE2, 255);
        ui_fill(c, kx + 6, ky + 6, 10, 10, UI_RAW(m->board->rgb[i]), off ? 90 : 255);
        if (m->color[i].label[0] != '\0') {
            const int font = ui_text_w(m->color[i].label, UI_FONT_LARGE) > 50 ? UI_FONT_SMALL : UI_FONT_LARGE;

            ui_text(c, kx + 20, ky + ui_text_y(22, font), m->color[i].label, off ? UI_GREY : UI_WHITE, UI_EDGE, font, 1);
        }
        memset(&m->color[i].spot, 0, sizeof m->color[i].spot);
        m->color[i].spot.r = ui_rect(kx, ky, 75, 22);
    }
    ui_text(c, x0 + 426 - ui_text_w(m->shape_label, UI_FONT_LARGE), y0 + 297, m->shape_label, UI_SKY, UI_EDGE, UI_FONT_LARGE, 1);
    for (i = 0; i < UI_CGEAR_SHAPES; i++) {
        const int kx = x0 + 432 + 39 * i, ky = y0 + 298, on = i == m->board->shape;

        ui_panel(c, kx, ky, 37, 38, UI_CUT_TL | UI_CUT_BR, 4, on ? UI_NAVY2 : UI_BODY2, on ? UI_CYAN : UI_EDGE2, 255);
        ui_cgear_cell(c, m->shape[i], on ? UI_CGEAR_ONLINE : UI_CGEAR_PLAIN, UI_CGEAR_LIT, kx + 3, ky + 3, 1, 255);
        memset(&m->shape_spot[i], 0, sizeof m->shape_spot[i]);
        m->shape_spot[i].r = ui_rect(kx, ky, 39, 38);
    }
    for (i = 0; i < 3; i++) {
        pairs[2 * i] = m->hints.hint[i].key;
        pairs[2 * i + 1] = m->hints.hint[i].what;
    }
    ui_hints(c, m->in.h - 17, m->in.w, pairs, 3, NULL);
}

int cgear_page_custom(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    UiCgearCustom *m = &g_custom;
    int steps = 0, kind = -1, hint, themed;
    u32 k;

    if (!board_there() || rd8(g_field_cgear_panel, GEAR_ON) == 0u) {
        return 1;
    }
    board_read();
    if (in->frame - g_custom_seen > 2u) {
        g_custom_opened = in->frame;
        memset(m, 0, sizeof *m);
        m->cur_col = 4;
        m->cur_row = 1;
    }
    g_custom_seen = in->frame;
    g_drawn = CGEAR_UI_COLORS;
    g_fresh = 12;
    themed = UI_THEME_PAGE(cgear_custom);
    view->blur = 1;
    view->sharp = themed;
    eidos_ui_take_keys(BW_KEY_GAME);
    k = in->frame == g_custom_opened ? 0 : eidos_ui_keys_pressed();
    if (in->frame != g_custom_opened) {
        kind = custom_pointer(&steps);
    }
    custom_move(k);
    memset(m->cell_spot, 0, sizeof m->cell_spot);
    memset(m->shape_spot, 0, sizeof m->shape_spot);
    memset(&m->prev, 0, sizeof m->prev);
    memset(&m->next, 0, sizeof m->next);
    custom_fill(c, in);
    if (themed) {
        ui_theme_pages()->cgear_custom(c, m);
    } else {
        custom_plain(c, m);
    }
    hint = ui_page_hints_tapped(&m->hints);
    if ((k & BW_KEY_A) || hint == 0) {
        kind = (g_board.cell[m->cur_col][m->cur_row].kind + 1) % UI_CGEAR_KINDS;
    }
    if ((k & BW_KEY_R) || hint == 1) {
        steps = 1;
    } else if (k & BW_KEY_L) {
        steps = UI_CGEAR_SHAPES - 1;
    }
    if (steps > 0) {
        ask(-1, steps);
    } else if (kind >= 0 && kind != g_board.cell[m->cur_col][m->cur_row].kind) {
        if (m->refused) {
            eidos_ui_sound(SE_REFUSED);
        } else {
            ask(kind, 0);
        }
    }
    if ((k & BW_KEY_B) || hint == 2 || field_right_click(in)) {
        eidos_ui_sound(0x551);
        return 1;
    }
    return 0;
}

/* The page of the colours needs 640 x 360 dots. */
static int custom_fits(EidosUiCtx *c)
{
    return c->canvas->w >= 640 && c->canvas->h >= 360;
}

void cgear_page_want(void)
{
    if (g_field_show_cgear == 2) {
        eidos_ui_want_fit(custom_fits);
    } else if (g_field_show_cgear == 1 || g_going || field_intro_showing()) {
        ui_page_want_narrow(UI_LARGE_CGEAR);
        if (ui_theme_pages() != NULL && ui_theme_pages()->cgear != NULL && ui_theme_pages()->cgear_fine) {
            eidos_ui_want_fine();
        }
    }
}

void cgear_ui_now(CgearUiNow *out)
{
    memset(out, 0, sizeof *out);
    out->name = out->state = out->words = "";
    if (g_fresh <= 0 || !board_there()) {
        return;
    }
    g_fresh--;
    if (g_field_show_cgear == 2 && g_drawn == CGEAR_UI_COLORS) {
        const UiCgearCell *q = &g_board.cell[g_custom.cur_col][g_custom.cur_row];

        out->kind = CGEAR_UI_COLORS;
        out->col = g_custom.cur_col;
        out->row = g_custom.cur_row;
        out->color = q->kind;
        out->shape = g_board.shape;
        out->refused = g_custom.refused;
        out->words = g_custom.words != NULL ? g_custom.words : "";
    } else if (g_field_show_cgear == 1 && g_drawn == CGEAR_UI_MENU && !g_menu.shows) {
        const UiCgearEntry *e = &g_menu.entry[g_menu.cur];

        out->kind = CGEAR_UI_MENU;
        out->cur = g_menu.cur;
        out->n = g_menu.n;
        out->name = e->label;
        out->state = e->state;
    }
}

void cgear_page_reset(void)
{
    g_going = g_keep_cur = 0;
}
