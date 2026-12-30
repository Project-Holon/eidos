/*
 * tests/ui_test_pages.c -- the whole pages' side for the interface tests
 * (test_ui_kit, test_ui_input) that build the themes without the screens:
 * no page is open, so what the themes' pages call is never reached.  A test
 * that does reach it stops here.
 */
#include <stdio.h>
#include <stdlib.h>

#include "fine.h"
#include "name.h"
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

float fx_dot(const EidosUiCtx *c, int thirds)
{
    (void)c; (void)thirds;
    reached("fx_dot");
    return 1.0f;
}

float fx_text(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, s32 shadow, int font, int thirds)
{
    (void)c; (void)x; (void)y; (void)utf8; (void)rgb; (void)shadow; (void)font; (void)thirds;
    reached("fx_text");
    return 0.0f;
}

float fx_text_w(const EidosUiCtx *c, const char *utf8, int font, int thirds)
{
    (void)c; (void)utf8; (void)font; (void)thirds;
    reached("fx_text_w");
    return 0.0f;
}

void fx_image(EidosUiCtx *c, float x, float y, const UiImage *im, int thirds, int a, u32 tint, int mix)
{
    (void)c; (void)x; (void)y; (void)im; (void)thirds; (void)a; (void)tint; (void)mix;
    reached("fx_image");
}

int ui_letters_said(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 accent, u32 shadow, int *w)
{
    (void)c; (void)bmp; (void)line; (void)x; (void)y; (void)ink; (void)accent; (void)shadow; (void)w;
    reached("ui_letters_said");
    return 0;
}

void ui_settings_window(UiSettingsPage *m, int show, int step)
{
    (void)m; (void)show; (void)step;
    reached("ui_settings_window");
}

const char *ui_getenv(const char *name)
{
    return getenv(name);
}

/* The game's own word for a type: these tests have no game text, the interface's word stands. */
int ui_type_game_name(int type, char *out, int cap)
{
    (void)type; (void)out; (void)cap;
    return 0;
}

#ifndef UI_TEST_GAME_TEXT      /* (test_ui_input has the game's texts, game_text.c) */
const char *ui_item_full_name(u32 id, char *out, int cap)
{
    (void)id; (void)cap;
    reached("ui_item_full_name");
    return out;
}
#endif

void namein_take_ready(const NameState *s, char word[][UI_NAME_READY_MAX], int n, int take)
{
    (void)s;
    (void)word;
    (void)n;
    (void)take;                     /* no ready names without the name page */
}
