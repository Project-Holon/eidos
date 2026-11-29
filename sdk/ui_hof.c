/*
 * sdk/ui_hof.c -- what the Hall of Fame (overlay 180, src/game/ov180/
 * hall_of_fame_scene.c and hall_of_fame_sprites.c) needs to know of the
 * one-screen interface (engine/ui/recipe_menus.c, the scene "ending"), for
 * stubs/ov/patch_ov180_hall_of_fame_scene.c and _sprites.c.
 *
 * While the one-screen Hall of Fame draws (it says so every frame,
 * bw_ui_hof_mark):
 *
 *   a Pokemon's type effect, which the DS draws over both screens through
 *   one camera each, is drawn through one camera whose window the
 *   interface gives (bw_ui_hof_view_set): the window's own shape, so the
 *   effect fills it;
 *
 *   the champion's sprites (the trainer, the sparkles) live on a surface
 *   as wide as the interface's stage (bw_ui_hof_stage_set: its DS
 *   coordinates of the corner and its size), not the DS screen's 256 x
 *   192, and the game's two bands and their text stay off (the style
 *   draws its own).
 *
 * When it stops drawing (the two-screen layout), the game's own cameras
 * and screen are back within a few frames.
 */

#include "types.h"
#include "input.h"

static volatile int g_marked;
static volatile u32 g_marked_at;

/* The one-screen Hall of Fame drew this frame. */
void bw_ui_hof_mark(void)
{
    g_marked_at = bw_input_frame_number();
    g_marked = 1;
}

/* 1 while the one-screen Hall of Fame draws (it drew within the last 4
 * input frames). */
int bw_ui_hof_own(void)
{
    return g_marked && bw_input_frame_number() - g_marked_at <= 4u;
}

/* The effect camera's orthographic window (fx32: top, bottom, left, right)
 * for the DS's 4:3 frame; the one-screen world widens it to the window. */
static volatile s32 g_view[4] = { 0xE000, -0x4000, -0xC000, 0xC000 };

void bw_ui_hof_view_set(s32 top, s32 bottom, s32 left, s32 right)
{
    g_view[0] = top;
    g_view[1] = bottom;
    g_view[2] = left;
    g_view[3] = right;
}

void bw_ui_hof_view(s32 *top, s32 *bottom, s32 *left, s32 *right)
{
    *top = g_view[0];
    *bottom = g_view[1];
    *left = g_view[2];
    *right = g_view[3];
}

/* The champion's stage in the lower screen's DS coordinates: its top left
 * corner (x0, y0) and its size (w up to 448, h up to 192). */
static volatile s32 g_stage[4] = { 0, 0, 256, 192 };

void bw_ui_hof_stage_set(s32 x0, s32 y0, s32 w, s32 h)
{
    g_stage[0] = x0;
    g_stage[1] = y0;
    g_stage[2] = w < 256 ? 256 : w > 448 ? 448 : w;
    g_stage[3] = h < 1 ? 1 : h > 192 ? 192 : h;
}

void bw_ui_hof_stage(s32 *x0, s32 *y0, s32 *w, s32 *h)
{
    *x0 = g_stage[0];
    *y0 = g_stage[1];
    *w = g_stage[2];
    *h = g_stage[3];
}
