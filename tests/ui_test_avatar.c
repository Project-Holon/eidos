/*
 * tests/ui_test_avatar.c -- the player's look for the interface tests
 * (test_ui_kit, test_ui_input, test_ui_pc), which build the kit's sources
 * without the platform library that holds engine/avatar: every picture of
 * the player keeps the game's own colours.
 */
#include "avatar.h"

u32 avatar_version(void)
{
    return 1;
}

int avatar_recolor(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look, u8 *rgba)
{
    (void)idx; (void)w; (void)h; (void)pal; (void)c0_clear; (void)look; (void)rgba;
    return 0;                       /* the game's own colours */
}

/* The game's text windows (engine/ui/textbox.c is in the platform library):
 * none, unless a test says which of its own are printed on and shown. */
#include "textbox.h"

int (*ui_test_window)(const void *win);

const void *ui_bmpwin_bmp(const void *win)
{
    return win;
}

int ui_bmpwin_up(const void *win)
{
    return ui_test_window != NULL && win != NULL && ui_test_window(win);
}

int ui_letters(EidosUiCtx *c, const void *bmp, int x, int y, u32 ink, u32 shadow, int *w, int *h)
{
    int up = ui_bmpwin_up(bmp);

    (void)c; (void)x; (void)y; (void)ink; (void)shadow;
    if (w != NULL) *w = up ? 100 : 0;
    if (h != NULL) *h = up ? 12 : 0;
    return up;
}

int ui_letters_line(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 shadow, int *w)
{
    (void)line;
    return ui_letters(c, bmp, x, y, ink, shadow, w, NULL);
}
