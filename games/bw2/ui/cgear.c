/*
 * games/bw2/ui/cgear.c -- the C-Gear's sheet under the field's bar.
 *
 * Black's sheet has a tile for each hexagon of its C-Gear; this game's has
 * panels (ov079 c_gear.c).  Until the sheet has tiles of its own it shows the
 * game's lower screen, where the pointer is the stylus.
 */

#include "field/field.h"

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
