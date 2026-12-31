/*
 * games/bw2/ui/sets/battle/reel.c -- a Pokestar Studios film while it is made.
 *
 * The DS shows two things over that battle that no other one has
 * (BTLV_CLACT_InitGauge, ov168/btlv_clact.c), sprites of the upper screen: the
 * strip of film with a picture for every turn, the one of now red, and before
 * a turn the band with its number ("SCENE 01").  The interface hides that
 * screen's sprites, as in every battle, so it draws both here from them: the
 * strip in the upper left corner (between the plates, or under them, in a
 * style that has a plate there), the band across the whole picture.  Its
 * commands have names of their own too.
 */
#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "fine.h"
#include "game_state.h"

#define OV_BATTLE    167u
#define SETUP_FILM   0xDD               /* BattleSetupParam: bits 3, 4 studioMode */
#define FILM_MADE    1
#define EFF_CLACT    0x1A0              /* BtlvEff.clact */
#define CLACT_GAUGE  0x38               /* BtlvClact: gauge[22], popup[2], the actor first */
#define CLACT_POPUP  0x198
#define CLACT_STEP   0x10
#define CELLS        22
#define SEQ_BLANK    17                 /* a cell past the strip's end */
#define SCREEN_W     256
#define STRIP_ROWS   18
#define FILM_PURPLE  0xC573FFu
#define BAND_MIDDLE  96                 /* the popup's row */
#define BAND_HALF    12

extern int g2d_hw_objs_dsmem(int screen, u8 *out);
extern u32 CLACT_GetActorDrawEnable(void *actor);
extern int ov168_BTLV_EFFECT_GetVisibilityMode(void);
extern u16 CLACT_GetActorAnimSeq(void *actor);
extern void bw2_film_clap(void);       /* world/film_clap.c */

void film_reel_draw(EidosUiCtx *c, const UiBattle *m);

int film_made(void);
const char *film_command(int i, const char *words);
u32 film_command_rgb(int i);

/* The battle that runs makes a film. */
int film_made(void)
{
    void *gs = ui_game_system(), *cur = gs != NULL ? ui_procsys_top(rdp(gs, GAMESYS_PROCSYS)) : NULL;
    const u8 *setup;

    return cur != NULL && rd32(cur, PROC_SEQ) == 2u && rd32(cur, PROC_OVERLAY) == OV_BATTLE && gptr_ok(setup = rdp(cur, PROC_ARG))
        && (setup[SETUP_FILM] >> 3 & 3) == FILM_MADE;
}

/* The word of command i (the game's order: fight, bag, Pokemon, run), `words` in every other battle. */
const char *film_command(int i, const char *words)
{
    if (!film_made()) {
        return words;
    }
    if (i == 1 && ov168_BTLV_EFFECT_GetVisibilityMode() == 1) {
        return ui_tr("SHOOTER");        /* with the Wonder Launcher */
    }
    return i == 0 ? ui_tr("ACTION!") : i == 1 ? ui_tr("SCENARIO") : i == 3 ? ui_tr("RETIRE") : words;
}

/* Its colour where a film's is not the one of the same command elsewhere, else 0: the second one is purple (the game's
 * palette, a/0/1/1 member 0x1ED), the others keep theirs. */
u32 film_command_rgb(int i)
{
    return i == 1 && film_made() ? FILM_PURPLE : 0u;
}

/* `w` dots of a row of the screen's sprites, from its dot x. */
static void row_draw(EidosUiCtx *c, const u8 *objs, int x, int row, int w, int to_x, int to_y, int dot)
{
    UiImage im;

    im.w = w;
    im.h = 1;
    im.rgba = objs + ((size_t)row * SCREEN_W + (size_t)x) * 4;
    ui_image(c, to_x, to_y, &im, dot);
}

/* The colour of the band in a row, its words left aside (they are less than half as wide as the screen); NULL: no band. */
static const u8 *band_ground(const u8 *row)
{
    const u8 *l = row, *r = row + (SCREEN_W - 1) * 4;

    return l[3] == 0 || r[3] == 0 ? NULL : memcmp(l, r, 4) == 0 || memcmp(l, row + SCREEN_W / 2 * 4, 4) == 0 ? l : r;
}

/* The band before a turn, across the whole picture.  Its words come in at one edge of the DS's screen, rest in the middle
 * and leave at the other: here they go from edge to edge of the picture in the same time. */
static void band_draw(EidosUiCtx *c, const u8 *objs, int dot)
{
    int from = SCREEN_W, to = 0, x, y, at_x;

    for (y = -BAND_HALF; y < BAND_HALF; y++) {
        const u8 *row = objs + (size_t)(BAND_MIDDLE + y) * SCREEN_W * 4, *g = band_ground(row);

        if (g == NULL) {
            continue;
        }
        ui_fill(c, 0, c->canvas->h / 2 + y * dot, c->canvas->w, dot, (u32)g[0] << 16 | (u32)g[1] << 8 | g[2], 255);
        for (x = 0; x < SCREEN_W; x++) {
            if (memcmp(row + x * 4, g, 4) != 0) {
                from = x < from ? x : from;
                to = x >= to ? x + 1 : to;
            }
        }
    }
    if (from >= to) {
        return;
    }
    at_x = to - from < SCREEN_W ? from * (c->canvas->w - (to - from) * dot) / (SCREEN_W - (to - from)) : 0;
    for (y = -BAND_HALF; y < BAND_HALF; y++) {
        if (band_ground(objs + (size_t)(BAND_MIDDLE + y) * SCREEN_W * 4) != NULL) {
            row_draw(c, objs, from, BAND_MIDDLE + y, to - from, at_x, c->canvas->h / 2 + y * dot, dot);
        }
    }
}

void film_reel_draw(EidosUiCtx *c, const UiBattle *m)
{
    static u8 *objs;
    const int dot = c->canvas->h >= 720 ? c->canvas->h / 360 : 1;       /* (a fine canvas: larger dots) */
    const u8 *clact;
    void *popup;
    int cells = 0, x, top, y;
    Bt b;

    if (m->state == UI_BTL_STORY || !film_made() || !bt_read(&b) || !gptr_ok(b.eff) || !gptr_ok(clact = rdp(b.eff, EFF_CLACT))
        || (objs == NULL && (objs = (u8 *)malloc((size_t)SCREEN_W * 192 * 4)) == NULL) || g2d_hw_objs_dsmem(0, objs) != 0) {
        return;
    }
    bw2_film_clap();
    while (cells < CELLS) {
        void *cell = rdp(clact, CLACT_GAUGE + CLACT_STEP * cells);

        if (!gptr_ok(cell) || CLACT_GetActorAnimSeq(cell) == SEQ_BLANK) {
            break;
        }
        cells++;
    }
    x = c->safe_l + 4 * dot;
    top = c->safe_t + 4 * dot;
    if (m->between.w > 0) {
        const int w = (cells * 8 + 8) * dot, fits = w <= m->between.w;

        x = fits ? m->between.x + (m->between.w - w) / 2 : (c->canvas->w - w) / 2;
        top = fits ? m->between.y : m->free_y;
    }
    for (y = 0; y < STRIP_ROWS && cells > 0; y++) {
        row_draw(c, objs, 0, y, cells * 8 + 8, x, top + y * dot, dot);
    }
    popup = rdp(clact, CLACT_POPUP);
    if (!gptr_ok(popup) || CLACT_GetActorDrawEnable(popup) == 0u) {
        return;
    }
    band_draw(c, objs, dot);
}
