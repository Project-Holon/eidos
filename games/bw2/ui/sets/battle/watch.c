/*
 * games/bw2/ui/sets/battle/watch.c -- a finished Pokestar Studios film, watched.
 *
 * The DS plays the film again as a battle of its own (studioMode 2, ov62
 * pokewood_setup.c): the film with its lines on the upper screen, the seats on
 * the lower one, where the audience shows what it thinks (ov167 btl_client.c,
 * BTL_CLIENT_ReactAudience).  Here it is one picture, a cinema: the film over
 * the whole width, a dark strip with its lines, and the hall's seats seen from
 * behind along the bottom, the game's own drawing gone on to both sides.  The
 * people sit where the game puts them.  The countdown, the title, the opening
 * words, the credits and THE END stand in the same frame.
 */

#include <stdlib.h>
#include <string.h>

#include "battle/battle.h"
#include "fine.h"
#include "game_state.h"

#define OV_CARDS     321u               /* the countdown, the title, THE END: pictures of one DS screen */
#define OV_OPENING   324u               /* the opening and the credits: words over the film            */
#define OV_BATTLE    167u
#define SETUP_FILM   0xDD               /* BattleSetupParam: bits 3, 4 studioMode */
#define FILM_WATCHED 2

/* the film on the upper screen: from this row to that, in the scenes and in the other parts */
#define SCENE_TOP    8
#define SCENE_END    157
#define CARD_TOP     16
#define CARD_END     176
/* the hall on the lower screen: from over the last row's reactions to under the first row's people */
#define HALL_TOP     36
#define HALL_ROWS    144
#define WALL_END     50
#define SEATS_PERIOD 48                 /* the drawing comes again after two seats */
#define SEATS_ARC    "a/0/1/1"          /* BTLV_INPUT_ShowAudience, PKWD_BRIEFING_AUDIENCE_Init */
#define SEATS_CHARS  0x231
#define SEATS_SCREEN 0x235
#define VIEWERS      22                 /* the people, BtlvInput.viewerIcons and PkwdBriefingWork.audience.actors */
#define IN_VIEWERS   0x230
#define OPEN_VIEWERS 0x314
/* between them the film's lines, 16 rows each; its lower part is the hall's dark wall already */
#define LINE_ROWS    20
#define LINE_W       240

/* the close-ups: BtlStudioCutin, its script's values */
#define CUTIN_ARC    "a/2/7/4"
#define CUTIN_SCRIPT 0x0C
#define CUTIN_STEP   0x1A
#define CUTIN_ACTOR  0x24
#define CUTIN_ACTORS 4
#define CUTIN_LOADED 0x76
#define CUTIN_SEX    0x78
#define CUTIN_NEAR   32                 /* a picture this near to an edge of the screen belongs to that edge */
#define SCRIPT_HEAD  11
#define SCRIPT_STEP  9
#define SCRIPT_LOAD  4

extern u16 bw_io_read16(u32 addr);
extern void *ov167_BTL_MAIN_GetStudioCutin(void *main);
extern u32 CLACT_GetActorDrawEnable(void *actor);
extern s16 CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis);
extern u16 CLACT_GetActorAnimSeq(void *actor);
extern u16 CLACT_GetActorAnimIndex(void *actor);
extern u32 CLACT_GetActorPaletteOffset(void *actor);
extern int bw_anim_effect_bg_shown(void) __attribute__((weak));     /* sdk/move_anims.c */
extern void g2d_hw_hide_main_bgs(u32 mask) __attribute__((weak));

/* The part of a film that runs: its overlay, 0 when none does. */
static u32 film_part(void)
{
    void *gs = ui_game_system(), *cur = gs != NULL ? ui_procsys_top(rdp(gs, GAMESYS_PROCSYS)) : NULL;
    const u32 part = cur != NULL && rd32(cur, PROC_SEQ) == 2u ? rd32(cur, PROC_OVERLAY) : 0u;
    const u8 *setup;

    if (part == OV_CARDS || part == OV_OPENING) {
        return part;
    }
    if (part != OV_BATTLE || !gptr_ok(setup = rdp(cur, PROC_ARG)) || (setup[SETUP_FILM] >> 3 & 3) != FILM_WATCHED) {
        return 0u;
    }
    return part;
}

static int watch_match(void)
{
    return film_part() != 0u;
}

/* How bright the lower screen is, in 16ths of its colours (its fades are not in the palette memory): what most of
 * the seats' dots say. */
static int hall_light(const u8 *live, const u8 *seats)
{
    int votes[17] = { 0 }, i, k, best = 16;

    for (i = (HALL_TOP + 40) * 256; i < 176 * 256; i += 37) {
        const int full = seats[i * 4], is = live[i * 4];

        if (full >= 64) {
            k = (is * 16 + full / 2) / full;
            votes[k > 16 ? 16 : k]++;
        }
    }
    for (k = 0; k < 17; k++) {
        best = votes[k] > votes[best] ? k : best;
    }
    return best;
}

/* The people who sit at the lower screen's edges, whose other half the DS does not show. */
static void people_beside(u8 *px, int w, int left, const u8 *actors, int light)
{
    static const UiSheet sheet = { SEATS_ARC, 0x237, -1, 0x238, 0x239 };
    const u16 *colours = (const u16 *)bw_ds_try_ptr(0x05000600u);
    int i, x, y;

    for (i = 0; i < VIEWERS && gptr_ok(actors) && colours != NULL; i++) {
        void *actor = rdp(actors, 4 * i);
        const UiImage *im;
        int ox = 0, oy = 0, ax, ay, base;

        if (!gptr_ok(actor) || !ui_dsmap_shows(actor)) {
            continue;
        }
        im = ui_cell_picture(&sheet, (int)CLACT_GetActorAnimSeq(actor), (int)CLACT_GetActorAnimIndex(actor), 4096, &ox, &oy);
        ax = CLACT_GetActorSurfacePosAxis(actor, 1, 0) + ox;
        ay = CLACT_GetActorSurfacePosAxis(actor, 1, 1) + oy - HALL_TOP;
        if (im == NULL || (ax >= 0 && ax + im->w <= 256)) {
            continue;
        }
        base = (int)(rd32(actor, 0x50) >> 5) + (int)CLACT_GetActorPaletteOffset(actor);     /* as in ds_map.c */
        for (y = 0; y < im->h; y++) {
            for (x = 0; x < im->w; x++) {
                const u8 *s = im->rgba + ((size_t)y * (size_t)im->w + (size_t)x) * 4;
                const int at = ax + x, to = left + at;
                u32 v;
                u8 *d;

                if (s[3] == 0 || (at >= 0 && at < 256) || to < 0 || to >= w || ay + y < 0 || ay + y >= HALL_ROWS) {
                    continue;
                }
                v = colours[((((rd32(actor, 0x60) >> 31) != 0u ? 0 : s[0] >> 4) + base) & 15) * 16 + (s[0] & 15)];
                d = px + ((size_t)(ay + y) * (size_t)w + (size_t)to) * 4;
                d[0] = (u8)((v & 31u) * 255u / 31u * (u32)light / 16u);
                d[1] = (u8)((v >> 5 & 31u) * 255u / 31u * (u32)light / 16u);
                d[2] = (u8)((v >> 10 & 31u) * 255u / 31u * (u32)light / 16u);
            }
        }
    }
}

/* The hall: the lower screen in the middle, the seats without people at its sides. */
static void hall_draw(EidosUiCtx *c, const EidosUiFrame *in, int y, int dot, const u8 *actors)
{
    static u8 *px, *seats;
    static int px_w;
    const int w = (c->canvas->w + dot - 1) / dot, left = (w - 256) / 2;
    const u8 *s = in->screen_rgba[1] != NULL ? eidos_ui_screen(in, 1) : NULL;
    UiImage im;
    int r, x, k, light;

    if (s == NULL || !ui_dsmap_ready() || (seats == NULL && (seats = (u8 *)malloc((size_t)256 * 192 * 4)) == NULL)) {
        return;
    }
    if (px_w != w) {
        free(px);
        px = (u8 *)malloc((size_t)w * HALL_ROWS * 4);
        px_w = px != NULL ? w : 0;
    }
    if (px == NULL) {
        return;
    }
    memset(seats, 0, (size_t)256 * 192 * 4);
    ui_dsmap_bg_live(seats, 256, 192, SEATS_ARC, SEATS_CHARS, SEATS_SCREEN, 1, 0, 0, -1);
    light = hall_light(s, seats);
    for (r = 0; r < HALL_ROWS; r++) {
        for (x = 0; x < w; x++) {
            const int at = x - left, side = ((at % SEATS_PERIOD) + SEATS_PERIOD) % SEATS_PERIOD;
            const u8 *from = (at >= 0 && at < 256 ? s : seats) + ((size_t)(HALL_TOP + r) * 256 + (size_t)(at >= 0 && at < 256 ? at : side)) * 4;
            u8 *to = px + ((size_t)r * (size_t)w + (size_t)x) * 4;

            for (k = 0; k < 3; k++) {
                to[k] = at >= 0 && at < 256 ? from[k] : (u8)(from[k] * light / 16);
            }
            if (HALL_TOP + r < WALL_END && at >= 0 && at < 256 && to[0] < 64 && to[1] < 64 && to[2] < 64) {
                /* the dark wall over the seats has a light of its own there: the same shade from side to side */
                from = seats + ((size_t)(HALL_TOP + r) * 256 + (size_t)at) * 4;
                for (k = 0; k < 3; k++) {
                    to[k] = (u8)(from[k] * light / 16);
                }
            }
            to[3] = 255;
        }
    }
    people_beside(px, w, left, actors, light);
    im.w = w;
    im.h = HALL_ROWS;
    im.rgba = px;
    ui_image(c, 0, y, &im, dot);
}

/* A screen's picture is one frame older than the film beside it: `v` of it under the fade of now (`is`, the master
 * brightness: to black under 0, to white over it) and not the one it was made with (`was`). */
static int faded_on(int v, int was, int is)
{
    if (was <= -16 || was >= 16) {
        return v;
    }
    v = was < 0 ? v * 16 / (16 + was) : (v * 16 - 255 * was) / (16 - was);
    v = v < 0 ? 0 : v > 255 ? 255 : v;
    return is < 0 ? v * (16 + (is < -16 ? -16 : is)) / 16 : v + (255 - v) * (is > 16 ? 16 : is) / 16;
}

static int brightness_now(void)
{
    const u32 r = bw_io_read16(0x0400006Cu), by = (r & 31u) > 16u ? 16u : r & 31u;

    return (r >> 14 & 3u) == 1u ? (int)by : (r >> 14 & 3u) == 2u ? -(int)by : 0;
}

/* The fade the screen's picture was made with, and the one of now. */
static int fade_was(const EidosUiFrame *in, int *is)
{
    static u32 seen;
    static int last;
    int was;

    *is = brightness_now();
    was = in->frame - seen <= 1u ? last : *is;
    seen = in->frame;
    last = *is;
    return was;
}

/* The credits stand beside a narrow film (PKWD_BRIEFING_SetCreditsWindow, window 0): their ground goes on to both
 * sides. */
static int credits_sides(EidosUiCtx *c, const EidosUiFrame *in, int film)
{
    const int w = c->canvas->w, wide = film * 256 / (CARD_END - CARD_TOP), left = (w - wide) / 2;
    const u8 *s = in->screen_rgba[0] != NULL ? eidos_ui_screen(in, 0) : NULL;
    u32 ground;
    int is;
    const int was = fade_was(in, &is);

    if (s == NULL || (bw_io_read16(0x04000000u) & 0x2000u) == 0u) {
        return 0;
    }
    s += ((size_t)96 * 256 + (bw_io_read16(0x04000040u) >> 8 != 0u ? 1u : 253u)) * 4;       /* the edge without the film */
    ground = (u32)faded_on(s[0], was, is) << 16 | (u32)faded_on(s[1], was, is) << 8 | (u32)faded_on(s[2], was, is);
    ui_fill(c, 0, 0, left + 1, film, ground, 255);
    ui_fill(c, left + wide - 1, 0, w - left - wide + 1, film, ground, 255);
    return 1;
}

#define EDGE_COLS 8                     /* the outer dots of a row that give its colour */
#define EDGE_LIKE 60                    /* as far as its colour may be from the row's, over the three channels */
#define EDGE_ROWS 14                    /* the rows over and under it that count too */

/* The colour a row of the screen ends in: the mean of the outer dots around it that are like the row's own, so that
 * neither the grain nor a scratch of the film is drawn out to the side, while a bar or a line across keeps its edge. */
static u32 row_end(const u8 *s, int row, int x0, int was, int is)
{
    int sum[3] = { 0, 0, 0 }, own[3] = { 0, 0, 0 }, r, x, ch, n = 0;
    u32 out = 0;

    for (x = 0; x < EDGE_COLS; x++) {
        for (ch = 0; ch < 3; ch++) {
            own[ch] += s[((size_t)row * 256 + (size_t)(x0 + x)) * 4 + ch];
        }
    }
    for (r = row - EDGE_ROWS; r <= row + EDGE_ROWS; r++) {
        for (x = 0; x < EDGE_COLS; x++) {
            const u8 *d = s + ((size_t)(r < CARD_TOP ? CARD_TOP : r >= CARD_END ? CARD_END - 1 : r) * 256 + (size_t)(x0 + x)) * 4;

            if (abs(d[0] - own[0] / EDGE_COLS) + abs(d[1] - own[1] / EDGE_COLS) + abs(d[2] - own[2] / EDGE_COLS) <= EDGE_LIKE) {
                sum[0] += d[0], sum[1] += d[1], sum[2] += d[2], n++;
            }
        }
    }
    for (ch = 0; ch < 3; ch++) {
        out = out << 8 | (u32)faded_on(n != 0 ? sum[ch] / n : own[ch] / EDGE_COLS, was, is);
    }
    return out;
}

/* A picture of one DS screen goes on to both sides in the colours of its edges. */
static void card_sides(EidosUiCtx *c, const EidosUiView *view, const EidosUiFrame *in, int film)
{
    const int w = c->canvas->w, wide = film * 256 / (CARD_END - CARD_TOP), left = (w - wide) / 2;
    const u8 *s = in->screen_rgba[0] != NULL ? eidos_ui_screen(in, 0) : NULL;
    int y, is;
    const int was = fade_was(in, &is);

    for (y = 0; s != NULL && y < film; y++) {
        /* (the row the box shows there) */
        const int at = ((2 * y + 1) * c->canvas->k / 2 - view->box_y) * 192 / view->box_h;
        const int row = at < CARD_TOP ? CARD_TOP : at >= CARD_END ? CARD_END - 1 : at;

        ui_fill(c, 0, y, left + 1, 1, row_end(s, row, 0, was, is), 255);
        ui_fill(c, left + wide - 2, y, w - left - wide + 2, 1, row_end(s, row, 256 - EDGE_COLS, was, is), 255);
    }
}

/* A picture of the upper screen, its corner at (x, y) of a screen whose dot is `per192` / 192 pixels: as sharp as the
 * film under it.  `fade`: the master brightness. */
static void screen_picture(EidosUiCtx *c, const UiImage *im, int x, int y, int per192, int fade)
{
    int row, i;

    for (row = 0; row < im->h; row++) {
        const u8 *s = im->rgba + (size_t)row * (size_t)im->w * 4;
        const int y0 = y + row * per192 / 192, y1 = y + (row + 1) * per192 / 192;
        int at, from, to;

        for (from = 0; from < im->w; from = to) {
            const u8 *d = s + from * 4;
            const u32 rgb = (u32)faded_on(d[0], 0, fade) << 16 | (u32)faded_on(d[1], 0, fade) << 8 | (u32)faded_on(d[2], 0, fade);

            for (to = from + 1; to < im->w && memcmp(s + to * 4, d, 4) == 0; to++) {
            }
            for (i = y0; d[3] != 0 && i < y1; i++) {
                at = x + from * per192 / 192;
                fx_run_px(c, at, x + to * per192 / 192, i, rgb, 255);
            }
        }
    }
}

/*
 * A close-up over the film (pokewood_cutin.c): up to four sprites of the upper screen, which slide in from its edges.
 * Each stands at its edge of the wide picture here, one that touches none in the middle.  A step of its script may load
 * other pictures: those of the last one that did are up.
 */
static void cutin_draw(EidosUiCtx *c, const EidosUiView *view, const Bt *b, int film)
{
    const int w = c->canvas->w * ui_canvas_sub(c->canvas), k = c->canvas->k;
    const int per192 = view->box_h * ui_canvas_sub(c->canvas) / k, top = view->box_y * ui_canvas_sub(c->canvas) / k;   /* (in its pixels) */
    const u8 *cutin = gptr_ok(b->main) ? (const u8 *)ov167_BTL_MAIN_GetStudioCutin(b->main) : NULL, *script;
    const int fade = brightness_now();
    const u16 *data, *files;
    EidosUiRect saved;
    UiSheet sheet;
    int i, sex;

    if (!gptr_ok(cutin) || rd16(cutin, CUTIN_LOADED) == 0u || !gptr_ok(script = rdp(cutin, CUTIN_SCRIPT)) || !gptr_ok(data = rdp(script, 0))) {
        return;
    }
    sex = rd16(cutin, CUTIN_SEX) == 0u ? 0 : 4;
    files = data + 3 + sex;
    for (i = 0; i < (int)rd16(cutin, CUTIN_STEP); i++) {
        const u16 *step = data + SCRIPT_HEAD + i * SCRIPT_STEP;

        if (step[0] == SCRIPT_LOAD) {
            files = step + 1 + sex;
        }
    }
    sheet.path = CUTIN_ARC;
    sheet.clr = files[0];
    sheet.chr = files[1];
    sheet.cer = files[2];
    sheet.anr = files[3];
    ui_push(c, 0, 0, &saved);
    ui_clip(c, 0, 0, c->canvas->w, film);
    for (i = CUTIN_ACTORS - 1; i >= 0; i--) {
        void *actor = rdp(cutin, CUTIN_ACTOR + 4 * i);
        const UiImage *im;
        int ox, oy, x, gap, at;

        if (!gptr_ok(actor) || CLACT_GetActorDrawEnable(actor) == 0u
            || (im = ui_cell_picture(&sheet, CLACT_GetActorAnimSeq(actor), CLACT_GetActorAnimIndex(actor), 4096, &ox, &oy)) == NULL) {
            continue;
        }
        x = CLACT_GetActorSurfacePosAxis(actor, 0, 0) + ox;
        gap = 256 - (128 + ox + im->w);         /* to the right edge from where it rests, the middle's place */
        at = 128 + ox <= CUTIN_NEAR && 128 + ox <= gap ? x * per192 / 192 : gap <= CUTIN_NEAR ? w - (256 - x) * per192 / 192
                                                                                            : w / 2 + (x - 128) * per192 / 192;
        screen_picture(c, im, at, top + (CLACT_GetActorSurfacePosAxis(actor, 0, 1) + oy) * per192 / 192, per192, fade);
    }
    ui_pop(c, 0, 0, &saved);
}

static void watch_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const int w = c->canvas->w, h = c->canvas->h, dot = h >= 720 ? h / 360 : 1;     /* (a fine canvas: larger dots) */
    const int hall = h - HALL_ROWS * dot, film = hall - LINE_ROWS * dot;
    const u32 part = film_part();
    Bt b;
    const int scene = part == OV_BATTLE && bt_read(&b);
    const int top = scene ? SCENE_TOP : CARD_TOP, end = scene ? SCENE_END : CARD_END;
    UiBattleSay say;
    int i;

    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    view->own_fade = 1;                 /* what is drawn from the screens has their fades */
    view->box_x = 0;
    view->box_w = in->win_w;
    view->box_h = (film * c->canvas->k * 192 + end - top - 1) / (end - top);    /* (up: no row over or under it shows) */
    view->box_y = -((top * view->box_h + 191) / 192);
    ui_fill(c, 0, film, w, h - film, 0x000000u, 255);
    if (scene) {
        hall_draw(c, in, hall, dot, b.in != NULL ? b.in + IN_VIEWERS : NULL);
    } else if (part == OV_OPENING) {
        void *work = rdp(ui_procsys_top(rdp(ui_game_system(), GAMESYS_PROCSYS)), PROC_WORK);

        hall_draw(c, in, hall, dot, gptr_ok(work) ? (const u8 *)work + OPEN_VIEWERS : NULL);
    }
    if (part == OV_CARDS) {
        card_sides(c, view, in, film);
    } else if (part == OV_OPENING) {
        (void)credits_sides(c, in, film);
    }
    if (!scene) {
        return;
    }
    view->hide_2d = 1;
    if (!bt_held_view(view) && bw_anim_effect_bg_shown != NULL && bw_anim_effect_bg_shown() && g2d_hw_hide_main_bgs != NULL) {
        view->hide_2d = 0;              /* a move's own background, as in battle/plain.c */
        view->wide_bg = 1;
        g2d_hw_hide_main_bgs(0x2u | 0x4u | 0x10u);
    }
    cutin_draw(c, view, &b, film);
    memset(&say, 0, sizeof say);
    bt_page_say(&b, &say);
    for (i = 0; i < say.lines && say.letters != NULL; i++) {
        (void)fx_said(c, say.letters, i, (float)((w - LINE_W * dot) / 2), (float)(film + (3 + 16 * i) * dot), UI_WHITE, UI_WHITE, 0x505050u,
                      3 * dot, NULL);
    }
}

static const EidosUiRecipe watch_recipe = { "film-watch", watch_match, watch_run, NULL, 0 };

const EidosUiRecipe *const ui_recipes_watch[] = { &watch_recipe };
const u32 ui_recipes_watch_count = 1;
