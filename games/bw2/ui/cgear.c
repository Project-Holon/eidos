/*
 * games/bw2/ui/cgear.c -- the C-Gear's sheet under the field's bar.
 *
 * Black's sheet has a tile for each hexagon of its C-Gear; this game's has
 * panels (ov079 c_gear.c).  Until the sheet has tiles of its own it shows the
 * game's lower screen, where the pointer is the stylus.
 */

#include "field/field.h"
#include "field/cgear_page.h"

int cgear_ui_tile(int i, const char **name, int *state)
{
    (void)i; (void)name; (void)state;
    return 0;
}

int cgear_ui_press(int i)
{
    (void)i;
    return 0;
}

int field_cgear_drop(EidosUiCtx *c, const EidosUiFrame *in, int cw, int top,
                     int wireless_lit, int online_lit, int on)
{
    (void)wireless_lit; (void)online_lit; (void)on;
    return field_lower_sheet(c, in, cw, c->canvas->h, top) < 0;
}

/* The menu with the player's board and the page of its colours (engine/ui/field/cgear_page.c) are Black's: this
 * game's C-Gear has no shapes to colour. */
int cgear_page_on(void)
{
    return 0;
}

int cgear_page_menu(EidosUiCtx *c, const EidosUiFrame *in, int top, const CgearLinks *l)
{
    (void)c; (void)in; (void)top; (void)l;
    return 1;
}

int cgear_page_custom(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    (void)c; (void)view; (void)in;
    return 1;
}

void cgear_page_tail(EidosUiCtx *c, const EidosUiFrame *in)
{
    (void)c; (void)in;
}

void cgear_page_reset(void)
{
}

void cgear_page_want(void)
{
}

/* The older themes' pages draw the board with these: there is none here (UiCgearMenu.board is NULL). */
void ui_not_bound(const char *what);

void ui_cgear_cell(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, int k, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)k; (void)a;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_cell_half(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, u32 tint, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)tint; (void)a;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_board_half(EidosUiCtx *c, const UiCgearBoard *b, int x, int y, u32 dark)
{
    (void)c; (void)b; (void)x; (void)y; (void)dark;
    ui_not_bound("the C-Gear's board");
}

void ui_cgear_board_large(EidosUiCtx *c, UiCgearCustom *m, int x, int y, u32 rim, int right)
{
    (void)c; (void)m; (void)x; (void)y; (void)rim; (void)right;
    ui_not_bound("the C-Gear's board");
}

/* The C-Gear switched on for the first time: the sheet unfolds, shows the
 * game's own start-up (C_GEAR_FlashPanels, C_GEAR_OpenPanels) and folds with
 * its end (field_run) or when a text comes up. */
void field_cgear_intro_sheet(EidosUiCtx *c, const EidosUiFrame *in, int cw, int bh)
{
    const int reach = c->canvas->h - bh;
    EidosUiRect saved;
    int open;

    if (g_field_intro_fold == 0 && g_field_text_up) {
        g_field_intro_fold = INTRO_UNFOLD;
        g_field_intro_done = 1;
    }
    open = g_field_intro_fold > 0 ? g_field_intro_fold : ++g_field_intro_shown;
    open = open < INTRO_UNFOLD ? open * reach / INTRO_UNFOLD : reach;
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, bh, cw, open);
    (void)field_lower_sheet(c, in, cw, c->canvas->h, bh);
    ui_pop(c, 0, 0, &saved);
}
