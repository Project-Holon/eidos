/*
 * engine/ui/menus/townmap.c -- the town map and Fly.
 */

#include "menus.h"
#include "../theme_pages.h"
#include "townmap_page.h"

/* ------------------------------------------------------------------ */
/* The town map and Fly                                                */
/* ------------------------------------------------------------------ */

/*
 * The town map (overlay 72, ov072/townmap.c: Fly's "Fly to where?" and the
 * Town Map item; mock-up "town_map") as one window over the blurred world:
 * the game's own map from its lower screen, three quarters of its size,
 * with its cursor, routes and towns as it draws them; on the right the
 * town under the cursor in the game's words (its upper screen: the name,
 * the description, the places in it); the prompt as the title.  The map
 * is the stylus: a press on it taps the game's map there (a town is
 * chosen, a drag scrolls).  Fly (A), Zoom and Back tap or press what the
 * game offers; the keys are the game's.
 *
 * TownMapWork (ov072/townmap_types.h): selection.box.win 0xB0 (the upper
 * screen: name, description, places), panel.win 0xC4 (the prompt),
 * args 0x130 (TownMapArgs: mode at 0, 1 = view only, the Town Map item:
 * no town is picked, so no Fly), hoverTown 0x134.  The lower screen's bar:
 * zoom (177, 179), back (243, 179).
 */
#define TM_OVERLAY 72
#define TM_MAP_H   168          /* the map above the game's bar           */

/*
 * The map as the game's lower screen shows it, from its data (townmap.c):
 * the map's picture under the zoom (TownMapScroll 0x78: scale +0x14, pos
 * +0x20), the sprites of its unit (TownMapGfx 0x00: its unit +0x04, their
 * characters +0x1C) and the label's words (TownMapLabel 0xD4: its window
 * first), which the game's scroll puts four rows lower.
 */
static u8 *g_tm_px;

static const u8 *townmap_picture(const u8 *w)
{
    static const UiSheet sheet = { "a/0/8/5", 8, 2, 12, 19 };
    const UiImage *map = ui_town_map();
    const u8 *gfx = (const u8 *)rdp(w, 0x00);

    if (map == NULL || gfx == NULL || !ui_dsmap_ready()) {
        return NULL;
    }
    if (g_tm_px == NULL && (g_tm_px = (u8 *)malloc((size_t)256 * TM_MAP_H * 4u)) == NULL) {
        return NULL;
    }
    ui_dsmap_ground(g_tm_px, 256, TM_MAP_H, map, (s32)rd32(w, 0x78 + 0x14), (int)rd32(w, 0x78 + 0x20), (int)rd32(w, 0x78 + 0x24));
    ui_dsmap_unit(g_tm_px, 256, TM_MAP_H, rdp(gfx, 0x04), rd32(gfx, 0x1C), &sheet, 1, 3);
    /* (the label: its plate at 0x10 shows; at 0x18 it still opens, without words) */
    if (ui_dsmap_shows(rdp(w, 0xD4 + 0x10)) && rd32(w, 0xD4 + 0x18) == 0u) {
        ui_dsmap_words(g_tm_px, 256, TM_MAP_H, rdp(w, 0xD4), 0, 4);
    }
    ui_dsmap_unit(g_tm_px, 256, TM_MAP_H, rdp(gfx, 0x04), rd32(gfx, 0x1C), &sheet, 0, 0);
    return g_tm_px;
}

/* The map (three quarters of the DS screen) and the town's text beside it, a
 * whole line of the game's upper screen, need 480 columns: with fewer the
 * text's right end was cut off. */
static int townmap_fits(EidosUiCtx *c)
{
    return c->canvas->w >= 480;
}

static int townmap_match(void)
{
    if (app_work(TM_OVERLAY) == NULL) {
        return 0;
    }
    eidos_ui_want_fit(townmap_fits);
    return 1;
}

static void townmap_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const hints[] = { "A", "Fly", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const char *const hints_view[] = { "B", "Back" };
    static const u32 keys_view[] = { BW_KEY_B };
    const u8 *w = (const u8 *)app_work(TM_OVERLAY);
    const u8 *args, *map;
    int pick;
    int cw = c->canvas->w, ch = c->canvas->h;
    int mapw = 256 * 3 / 4, maph = TM_MAP_H * 3 / 4;
    int mw = cw - 16 < 480 ? cw - 16 : 480;
    int iw = 0, ih = 0, mh, mx, my, rx, rw, y, left_h, right_h;
    const void *info;
    EidosUiRect r;

    (void)in;
    in_view(view);
    if (w == NULL) {
        return;
    }
    if (UI_THEME_PAGE(townmap)) {
        townmap_page(c, in, w);
        return;
    }
    args = (const u8 *)rdp(w, 0x130);
    pick = args == NULL || rd32(args, 0) != 1;      /* a town is picked (Fly); the Town Map item only shows */
    info = win_bmp_of(rdp(w, 0xB0));
    ui_letters(NULL, info, 0, 0, 0, 0, &iw, &ih);
    left_h = maph + 4 + 4 + 24;
    right_h = ih + 16;
    mh = IN_HEAD + (left_h > right_h ? left_h : right_h) + 10;
    mx = (cw - mw) / 2;
    my = (ch - ui_bar_h(c) - mh) / 2;
    if (my < 2) my = 2;
    menu_in_window(c, "townmap", mx, my, mw, mh, win_bmp_of(rdp(w, 0xC4)));
    /* the game's map */
    ui_panel(c, mx + 10, my + IN_HEAD, mapw + 4, maph + 4, UI_CUT_TL | UI_CUT_BR, 4, UI_BODY2, UI_EDGE, 255);
    map = townmap_picture(w);
    if (map != NULL) {
        int dx, dy;

        for (dy = 0; dy < maph; dy++) {
            for (dx = 0; dx < mapw; dx++) {
                const u8 *p = map + ((size_t)(dy * 4 / 3) * 256 + (size_t)(dx * 4 / 3)) * 4;

                ui_fill(c, mx + 12 + dx, my + IN_HEAD + 2 + dy, 1, 1, UI_RAW((u32)p[0] << 16 | (u32)p[1] << 8 | p[2]), 255);
            }
        }
    }
    r.x = mx + 12; r.y = my + IN_HEAD + 2; r.w = mapw; r.h = maph;
    {
        /* held: the game's stylus; a quick tap too, which may go down and up between two frames */
        const int hit = eidos_ui_hit(r), click = (hit & EIDOS_UI_CLICK) != 0;
        int px, py;

        if ((click || (eidos_ui_held() && (hit & EIDOS_UI_HOVER))) && eidos_ui_mouse_pos(&px, &py)) {
            eidos_ui_tap(ui_clamp((px - r.x) * 4 / 3, 0, 255), ui_clamp((py - r.y) * 4 / 3, 0, 167), click ? 4 : 2);
        }
    }
    /* Fly, Zoom and Back under the map */
    y = my + IN_HEAD + maph + 8;
    {
        int n = pick ? 3 : 2, tw = (mapw + 4 - 4 * (n - 1)) / n, x = mx + 10;

        if (pick) {
            if (menu_in_tile_words(c, x, y, tw, 24, NULL, ui_tr("Fly"), rdp(w, 0x134) != NULL && eidos_ui_keys_lit(), 0)
                & EIDOS_UI_CLICK) {
                eidos_ui_press(BW_KEY_A, 2);
            }
            x += tw + 4;
        }
        if (menu_in_tile_words(c, x, y, tw, 24, NULL, ui_tr("Zoom"), 0, 0) & EIDOS_UI_CLICK) {
            eidos_ui_tap(177, 179, 3);
        }
        if (menu_in_tile_words(c, x + tw + 4, y, tw, 24, NULL, ui_tr("Back"), 0, 0) & EIDOS_UI_CLICK) {
            eidos_ui_tap(243, 179, 3);
        }
    }
    /* the town under the cursor, in the game's words (its upper screen) */
    rx = mx + 10 + mapw + 4 + 8;
    rw = mx + mw - 10 - rx;
    in_panel(c, rx, my + IN_HEAD, rw, mh - IN_HEAD - 10);
    if (ih > 0) {
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, rx + 2, my + IN_HEAD + 2, rw - 4, mh - IN_HEAD - 14);
        ui_letters(c, info, rx + (iw < rw - 12 ? (rw - iw) / 2 : 6), my + IN_HEAD + 8, UI_WHITE, IN_SHADOW, NULL, NULL);
        ui_pop(c, 0, 0, &saved);
    }
    if (pick) {
        ui_hints(c, ch - ui_bar_h(c), cw, hints, 2, keys);
    } else {
        ui_hints(c, ch - ui_bar_h(c), cw, hints_view, 1, keys_view);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
}

static void townmap_reset(void)
{
}

const EidosUiRecipe menu_recipe_townmap = {
    "townmap", townmap_match, townmap_run, townmap_reset, 0
};

/* ------------------------------------------------------------------ */
/* After a catch: the Pokedex registration and the nickname question   */
/* ------------------------------------------------------------------ */

/*
 * After a catch (overlay 92's battle return pushes overlay 207,
 * ov207/zukan_toroku_graphic.c and zukan_nickname.c; mock-up
 * "catch_nickname"): over the held picture of the battle, the caught
 * Pokemon's card (its picture, number, name and types, REGISTERED when it
 * is new to the Pokedex) and the game's question in the battle's message
 * box, its YES and NO as the battle's tiles.  A tile taps the game's own
 * button (the battle input's yes/no, 127,56 and 127,104); the keys are the
 * game's.
 *
 * EventBattleReturnWork (ov092): caughtMon 0x08, catchArgs 0x0C
 * (wasAlreadyCaught first), procSys 0x40.  ZukanTorokuWork (ov207):
 * nickname 0x24.  ZukanNicknameWork: bmpWin 0x24 (the question), input
 * 0x54 (the yes/no).
 */
