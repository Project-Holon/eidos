/*
 * engine/ui/menus/diploma.c -- the diplomas for the Unova Pokedex and the
 * National Pokedex.  Only a theme with a page for them has one; without it
 * the game's own screens show.
 */

#include "menus.h"
#include "../theme_pages.h"

extern void       *GAME_DATA_GetMyStatus(void *gd) MN_WEAK;
extern const u16  *MYSTATUS_GetName(const void *status) MN_WEAK;
extern u16         bw_io_read16(u32 addr) MN_WEAK;

/* Overlay 221 (chihou_zukan_award.c) and 222 (zenkoku_zukan_award.c): the paper is the main engine's screen, the
 * other one holds a pattern.  Text: a/0/0/3 member 1, 0 and 4 "PLAYER: <name>". */
#define DIPLOMA_OVERLAY_REGION   221
#define DIPLOMA_OVERLAY_NATIONAL 222
#define DIPLOMA_BANK     1

static int diploma_kind(void)
{
    return app_work(DIPLOMA_OVERLAY_REGION) != NULL ? UI_DIPLOMA_REGION : app_work(DIPLOMA_OVERLAY_NATIONAL) != NULL ? UI_DIPLOMA_NATIONAL : -1;
}

static int diploma_match(void)
{
    if (diploma_kind() < 0) {
        return 0;
    }
    ui_page_want_large(UI_LARGE_DIPLOMA);
    return UI_THEME_PAGE(diploma);
}

static const char *diploma_what(int kind)
{
    return kind == UI_DIPLOMA_NATIONAL ? ui_tr("The complete National Pok\xC3\xA9" "dex")
                                       : ui_tr("All the Pok\xC3\xA9mon in the Unova region");
}

static void diploma_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static UiDiplomaPage m;
    static UiImage paper;
    static char clock[8], name[40], player[80];
    static u32 seen, opened;
    void *gd = game_data(), *me = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;
    const char *slot[1];
    int hint;

    view->blur = 1;
    view->sharp = 1;
    if (in->frame - seen > 2u) {
        memset(&m, 0, sizeof m);
        opened = in->frame;
    }
    seen = in->frame;
    ui_page_in(c, in, &m.in);
    m.in.age = in->frame - opened;
    m.in.closing = UI_NEVER;
    m.kind = diploma_kind();
    name[0] = '\0';
    if (me != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(me), 8, name, (int)sizeof name, 0);
    }
    slot[0] = name;
    ui_game_text_fill(3, DIPLOMA_BANK, 4, slot, 1, player, (int)sizeof player);
    ui_page_top(&m.top, ui_tr("DIPLOMA"), name, clock, (int)sizeof clock);
    m.name = name;
    m.player = player;
    m.what = diploma_what(m.kind);
    paper.w = UI_DIPLOMA_W;
    paper.h = UI_DIPLOMA_H;
    paper.rgba = eidos_ui_screen(in, bw_io_read16 != NULL && (bw_io_read16(0x04000304u) & 0x8000u) != 0u ? 0 : 1);
    m.paper = paper.rgba != NULL ? &paper : NULL;
    m.hints.n = 0;
    m.hints.right = "";
    ui_page_hint(&m.hints, "B", ui_tr("Back"));
    ui_theme_pages()->diploma(c, &m);

    /* A and B are the game's own keys here; a tap anywhere closes it, as on the DS */
    hint = ui_page_hints_tapped(&m.hints);
    if (hint == 0 || eidos_ui_right_click() || (in->mouse.pressed && hint == -1)) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

const EidosUiRecipe menu_recipe_diploma = {
    "diploma", diploma_match, diploma_run, NULL, 0
};
