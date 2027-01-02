/*
 * engine/access/apps_map.c -- the Town Map and Fly (overlay 72,
 * src/game/ov072/townmap.c).
 *
 * The game's cursor is an arrow that moves pixel by pixel and is drawn to the
 * nearest town, so the arrows alone are hard to use by ear: L and R, which
 * the game does not use here, set the cursor on the place before or after.
 * The game then does all the rest as if the arrow had been moved there.
 */
#include <stdio.h>
#include <string.h>

#include "apps.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "input.h"
#include "ui.h"
#include "ui_lang.h"

extern u32  ZONEDATA_GetPlaceNameId(u32 id) __attribute__((weak));
extern void UI_SetInputMode(u32 mode) __attribute__((weak));

/* TownMapWork (ov072/townmap_types.h) */
#define TM_CURSOR_X 0x40u       /* TownMapCursor 0x38: x 0x08, y 0x0A (s16)  */
#define TM_CURSOR_Y 0x42u
#define TM_TOWNS    0x58u       /* TownMapMap 0x50: towns, townCount, scroll */
#define TM_COUNT    0x5Cu
#define TM_SCROLL_X 0x60u
#define TM_SCROLL_Y 0x64u
#define TM_ZOOMING  0x88u       /* TownMapScroll 0x78: zooming 0x10          */
#define TM_ARGS     0x130u      /* mode 0x00: 1 the Town Map item, only to look */
#define TM_HOVER    0x134u
#define TM_ZOOMED   0x138u
/* TownMapTown, 0x44 bytes */
#define TT_SIZE     0x44u
#define TT_INFO     0x04u       /* the table: 27 u16 a row                   */
#define TT_INDEX    0x08u
#define TT_CENTER_X 0x14u       /* values[2], [3]                            */
#define TT_CENTER_Y 0x18u
#define TT_VISITED  0x38u
#define TT_SELECT   0x3Cu
#define TT_LOCKED   0x40u

#define BANK_PLACE  89
#define BANK_MAP    185         /* 0 "Fly to where?", the descriptions       */

static const void *g_hover;

static const u8 *map_work(void)
{
    return (const u8 *)ui_game_app(72);
}

static int looking(const u8 *w)
{
    const u8 *args = (const u8 *)rdp(w, TM_ARGS);

    return args != NULL && rd32(args, 0) == 1u;
}

static u32 field(const u8 *town, u32 col)
{
    const u8 *info = (const u8 *)rdp(town, TT_INFO);

    return info != NULL ? rd16(info, rd32(town, TT_INDEX) * 54u + 2u * col) : 0xFFFFu;
}

/* A place L and R stop at: shown on the map, and one to fly to for Fly. */
static int stop(const u8 *w, const u8 *town)
{
    return rd32(town, TT_LOCKED) == 0u && (looking(w) || rd32(town, TT_SELECT) != 0u);
}

static void town_part(AccLine *l, const u8 *w, const u8 *town, int more)
{
    const u32 flag = field(town, 15), text = field(town, 17);
    const int count = (int)rd32(w, TM_COUNT);
    int i, at = 0, of = 0;

    acc_part(l, "%s", ZONEDATA_GetPlaceNameId != NULL ? ui_game_line(2, BANK_PLACE, ZONEDATA_GetPlaceNameId(field(town, 0))) : "");
    if (!looking(w)) {
        acc_part(l, "%s", rd32(town, TT_SELECT) != 0u ? acc_keys(ui_tr("{A} flies here")) : ui_tr("no flight here"));
    }
    for (i = 0; i < count; i++) {
        const u8 *t = (const u8 *)rdp(w, TM_TOWNS) + TT_SIZE * (u32)i;

        if (stop(w, t)) {
            of++;
            at = t == town ? of : at;
        }
    }
    if (text != 0xFFFFu) {
        acc_part(l, "%s", ui_game_line(2, BANK_MAP, text));
    }
    if (more && (flag == 0xFFFFu || rd32(town, TT_VISITED) != 0u)) {
        /* what is there: the map lists it for a place the player has seen */
        for (i = 18; i <= 23; i++) {
            if (field(town, (u32)i) != 0xFFFFu) {
                acc_part(l, "%s", ui_game_line(2, BANK_MAP, field(town, (u32)i)));
            }
        }
    }
    if (at > 0) {
        acc_position(l, at, of);
    }
}

static int map_match(void)
{
    return map_work() != NULL;
}

static void map_poll(int entering)
{
    const u8 *w = map_work(), *town;
    AccLine l;

    if (w == NULL) {
        return;
    }
    town = (const u8 *)rdp(w, TM_HOVER);
    if (!entering && (const void *)town == g_hover) {
        return;
    }
    acc_line_start(&l);
    if (entering) {
        acc_part(&l, "%s", looking(w) ? ui_tr("Town Map") : ui_game_line(2, BANK_MAP, 0));
    }
    if (town != NULL) {
        town_part(&l, w, town, 0);
    }
    g_hover = town;
    acc_line_say(&l, ACC_NOW);
    if (entering) {
        acc_say(ACC_QUEUE, acc_keys(ui_tr("{L} and {R} go from place to place.")));
    }
}

/* To the next place in the map's own table, from the one under the cursor. */
static void step(u8 *w, int dir)
{
    const u8 *towns = (const u8 *)rdp(w, TM_TOWNS), *now = (const u8 *)rdp(w, TM_HOVER), *t = NULL;
    const int count = (int)rd32(w, TM_COUNT);
    int i, at, x, y;
    s16 v;

    if (towns == NULL || count <= 0 || count > 100 || rd32(w, TM_ZOOMED) != 0u || rd32(w, TM_ZOOMING) != 0u) {
        return;                 /* zoomed in, a place can lie off the screen */
    }
    at = now != NULL ? (int)((u32)(now - towns) / TT_SIZE) : dir > 0 ? -1 : count;
    for (i = 0; i < count && t == NULL; i++) {
        at = (at + dir + count) % count;
        if (stop(w, towns + TT_SIZE * (u32)at)) {
            t = towns + TT_SIZE * (u32)at;
        }
    }
    if (t == NULL || t == now) {
        return;
    }
    x = rds32(w, TM_SCROLL_X) + rds32(t, TT_CENTER_X);
    y = rds32(w, TM_SCROLL_Y) + rds32(t, TT_CENTER_Y);
    if (x < 0 || x > 0xF8 || y < 8 || y > 0xA8) {
        return;
    }
    v = (s16)x;
    memcpy(w + TM_CURSOR_X, &v, sizeof v);
    v = (s16)y;
    memcpy(w + TM_CURSOR_Y, &v, sizeof v);
    if (UI_SetInputMode != NULL) {
        UI_SetInputMode(0);     /* the keys' cursor, as an arrow key would */
    }
}

int app_map_flies(void)
{
    const u8 *w = map_work();

    return w != NULL && !looking(w);
}

void app_map_step(int dir)
{
    step((u8 *)map_work(), dir);
}

void app_map_keys(void)
{
    u8 *w = (u8 *)map_work();
    const u32 keys = w != NULL ? eidos_ui_keys_pressed() : 0u;

    if (keys & BW_KEY_R) {
        step(w, 1);
    } else if (keys & BW_KEY_L) {
        step(w, -1);
    }
}

static void map_lines(void)
{
    const u8 *w = map_work(), *town = w != NULL ? (const u8 *)rdp(w, TM_HOVER) : NULL;

    if (town != NULL) {
        town_part(acc_lines_each(), w, town, 1);
    }
}

const AccScreen app_screen_townmap = { "townmap", map_match, map_poll, NULL, map_lines };
