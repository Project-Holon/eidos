/*
 * tests/ui_test_pages.c -- the whole pages' side for the interface tests
 * (test_ui_kit, test_ui_input) that build the themes without the screens:
 * no page is open, so what the themes' pages call is never reached.  A test
 * that does reach it stops here.
 */
#include <stdio.h>
#include <stdlib.h>

#include "fine.h"
#include "theme.h"
#include "theme_pages.h"
#include "pages/cgear.h"

static void reached(const char *what)
{
    fprintf(stderr, "tests/ui_test_pages.c: %s: a page drawn without its screen\n", what);
    abort();
}

int ui_theme_look(void)
{
    return 0;
}

const UiThemePages *ui_theme_pages(void)
{
    return NULL;                    /* the plain arrangement */
}

void eidos_ui_want_fine(void)
{
    reached("eidos_ui_want_fine");
}

int fx_sub(const EidosUiCtx *c)
{
    (void)c;
    reached("fx_sub");
    return 1;
}

u32 fx_key(u32 key, const void *data, size_t n)
{
    (void)data; (void)n;
    reached("fx_key");
    return key;
}

void fx_run_px(EidosUiCtx *c, int x0, int x1, int y, u32 rgb, int a)
{
    (void)c; (void)x0; (void)x1; (void)y; (void)rgb; (void)a;
    reached("fx_run_px");
}

void ui_cgear_cell(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, int k, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)k; (void)a;
    reached("ui_cgear_cell");
}

void ui_cgear_cell_half(EidosUiCtx *c, const UiImage *cells, int kind, int step, int x, int y, u32 tint, int a)
{
    (void)c; (void)cells; (void)kind; (void)step; (void)x; (void)y; (void)tint; (void)a;
    reached("ui_cgear_cell_half");
}

void ui_cgear_board_half(EidosUiCtx *c, const UiCgearBoard *b, int x, int y, u32 dark)
{
    (void)c; (void)b; (void)x; (void)y; (void)dark;
    reached("ui_cgear_board_half");
}

void ui_cgear_board_large(EidosUiCtx *c, UiCgearCustom *m, int x, int y, u32 rim, int right)
{
    (void)c; (void)m; (void)x; (void)y; (void)rim; (void)right;
    reached("ui_cgear_board_large");
}
