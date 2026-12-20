/*
 * engine/ui/menus/cgear_help.c -- the C-Gear's help.
 */

#include "menus.h"

/* ------------------------------------------------------------------ */
/* The C-Gear's help                                                   */
/* ------------------------------------------------------------------ */

/*
 * cghelp: the C-Gear's help (overlay 124, the game's CG_HELP,
 * src/game/ov124/cg_help.c).  The game shows it on the lower screen alone,
 * one page at a time of twelve: a mark, a title, some lines, and the touch
 * buttons PREVIOUS, NEXT and QUIT.  Here it is one card over the blurred
 * field, as the C-Gear's other apps are (the game stops the field under
 * it): the page's mark, title and lines in the game's own words
 * (a/0/0/2 member 21, 22 in Japanese: the title is message `page`, the
 * lines message `page` + 12, with the game's own line breaks), the page's
 * number, and the keys: LEFT or L turns back, RIGHT or R turns on, B
 * leaves.  Each taps the game's button (gCgHelpTouchRects: rows 168 to 192,
 * columns 0 to 88, 88 to 176 and 176 to 256), so the game turns its own
 * page and the card shows the page the game is on.
 *
 * The mark is the game's own picture of the page, from its lower screen's
 * title box (columns 14 to 50 of rows 31 to 66).  The game changes its
 * screen once a turned page's text is printed (textDirty): the card keeps
 * the page before until then, so its words and its mark change together.
 *
 * CgHelpWork: phase 0x10 (4: it takes a touch), pageIndex 0x18 (a byte),
 * textDirty 0x1C (a page is being printed).
 */
#define HELP_OVERLAY 124
#define HELP_BANK    21
#define HELP_PAGES   12

static int g_help_shown = -1;      /* the page the card shows: the one the game's screen shows */
static int g_help_mark;            /* its mark has been taken from the game's screen */

static int cghelp_match(void)
{
    return app_work(HELP_OVERLAY) != NULL;
}

static void cghelp_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "L", "Previous", "R", "Next", "B", "Close" };
    static u8 mark[36 * 35 * 4];
    static UiImage mark_im = { 36, 35, mark };
    void *w = app_work(HELP_OVERLAY);
    int cw = c->canvas->w, ch = c->canvas->h, page, show, ready, lines = 0, widest = 0, x, y, cardw, cardh, hit, i;
    char title[96], body[600], num[24];
    const char *p;
    u32 edge;

    g_menu_frame = in->frame;
    view->mode = EIDOS_VIEW_WORLD;
    view->blur = 1;
    view->hold_world = 1;       /* an app: the field is not running */
    view->lower_only = 1;
    if (w == NULL) {
        return;
    }
    page = (int)rd8(w, 0x18);
    ready = rd32(w, 0x10) == 4 && rd32(w, 0x1C) == 0;
    if (ready || g_help_shown < 0) {
        g_help_shown = page;
    }
    show = g_help_shown;
    (void)ui_bank_text(2, HELP_BANK, (u32)show, title, (int)sizeof title, UI_TEXT_LINES, NULL);
    (void)ui_bank_text(2, HELP_BANK, (u32)show + HELP_PAGES, body, (int)sizeof body, UI_TEXT_LINES, NULL);
    /* the card as wide as the game's widest line, as tall as its lines */
    for (p = body; *p != '\0';) {
        char line[160];
        int n = 0, lw;

        while (*p != '\0' && *p != '\n' && n < (int)sizeof line - 1) {
            line[n++] = *p++;
        }
        line[n] = '\0';
        if (*p == '\n') {
            p++;
        }
        lw = ui_text_w(line, UI_FONT_LARGE);
        widest = lw > widest ? lw : widest;
        lines++;
    }
    cardw = ui_clamp(widest + 22, 236, cw - c->safe_l - c->safe_r - 8);
    cardh = 44 + (lines < 5 ? 5 : lines) * 15 + 8;
    x = c->safe_l + (cw - c->safe_l - c->safe_r - cardw) / 2;
    y = c->safe_t + (ch - ui_bar_h(c) - c->safe_t - cardh) / 2;
    if (!ui_app_window(c, "cghelp", &x, &y, &cardw, &cardh)) {
        ui_panel(c, x, y, cardw, cardh, CUT_DEF, 10, 0x060E1Au, 0x103C5Au, 245);
    }
    /* the page's mark on the black of the game's title box, as the game shows it now (some of them move) */
    if (ready && in->screen_rgba[1] != NULL) {
        for (i = 0; i < 35; i++) {
            memcpy(mark + (size_t)i * 36 * 4, eidos_ui_screen(in, 1) + ((size_t)(31 + i) * 256 + 14) * 4, 36 * 4);
        }
        g_help_mark = 1;
    }
    ui_fill(c, x + 8, y + 5, 38, 37, UI_RAW(0x000000u), 255);
    if (g_help_mark) {
        ui_image(c, x + 9, y + 6, &mark_im, 1);
    }
    ui_text(c, x + 52, y + 7, ui_tr("HELP"), UI_CYAN, UI_INK, UI_FONT_SMALL, 1);
    ui_text(c, x + 52, y + 19, title, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
    snprintf(num, sizeof num, "%d / %d", show + 1, HELP_PAGES);
    ui_text(c, x + cardw - 10 - ui_text_w(num, UI_FONT_SMALL), y + 7, num, UI_CYAN, UI_INK, UI_FONT_SMALL, 1);
    ui_fill(c, x + 8, y + 44, cardw - 16, 1, UI_CYAN, 255);
    for (p = body, i = 0; *p != '\0'; i++) {
        char line[160];
        int n = 0;

        while (*p != '\0' && *p != '\n' && n < (int)sizeof line - 1) {
            line[n++] = *p++;
        }
        line[n] = '\0';
        if (*p == '\n') {
            p++;
        }
        ui_text(c, x + 11, y + 49 + i * 15, line, UI_WHITE, UI_INK, UI_FONT_LARGE, 1);
    }

    /* keys: each is the game's own touch button, taken when the game reads them */
    edge = eidos_ui_keys_pressed();
    eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_L | BW_KEY_R | BW_KEY_A | BW_KEY_B);
    hit = menu_hint_bar(c, in, hints, 3);
    if (ready) {
        if (((edge & (BW_KEY_LEFT | BW_KEY_L)) || hit == 0) && page > 0) {
            tap(44, 180);
        } else if (((edge & (BW_KEY_RIGHT | BW_KEY_R | BW_KEY_A)) || hit == 1) && page < HELP_PAGES - 1) {
            tap(132, 180);
        } else if ((edge & BW_KEY_B) || hit == 2 || eidos_ui_right_click()) {
            tap(216, 180);
        }
    }
}

static void cghelp_reset(void)
{
    g_help_shown = -1;
    g_help_mark = 0;
}

const EidosUiRecipe menu_recipe_cghelp = {
    "cghelp", cghelp_match, cghelp_run, cghelp_reset, 0
};
