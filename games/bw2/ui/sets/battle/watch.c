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

/* A colour of 0 to 31 under the DS's master brightness, in 16ths: to black under 0, to white over it.  The DS does it
 * with 6 bits. */
static int under_fade(int v, int by)
{
    int n = v != 0 ? 2 * v + 1 : 0;

    if (by == 0) {
        return v * 255 / 31;
    }
    n = by < 0 ? n - (n * -by >> 4) : n + ((63 - n) * by >> 4);
    return n << 2 | n >> 4;
}

static int step31(int v)
{
    return (v * 31 + 127) / 255;
}

/* How bright the lower screen is, in 16ths of its colours (its fades are not in the palette memory): what most of
 * the seats' dots say. */
static int hall_light(const u8 *live, const u8 *seats)
{
    int votes[17] = { 0 }, i, k, best = 16;

    for (i = (HALL_TOP + 40) * 256; i < 176 * 256; i += 37) {
        const int full = seats[i * 4], is = live[i * 4];

        if (full >= 64) {
            for (k = 0; k < 17; k++) {
                votes[k] += under_fade(step31(full), k - 16) == is;
            }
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
                d[0] = (u8)under_fade((int)(v & 31u), light - 16);
                d[1] = (u8)under_fade((int)(v >> 5 & 31u), light - 16);
                d[2] = (u8)under_fade((int)(v >> 10 & 31u), light - 16);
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
                to[k] = at >= 0 && at < 256 ? from[k] : (u8)under_fade(step31(from[k]), light - 16);
            }
            if (HALL_TOP + r < WALL_END && at >= 0 && at < 256 && to[0] < 64 && to[1] < 64 && to[2] < 64) {
                /* the dark wall over the seats has a light of its own there: the same shade from side to side */
                from = seats + ((size_t)(HALL_TOP + r) * 256 + (size_t)at) * 4;
                for (k = 0; k < 3; k++) {
                    to[k] = (u8)under_fade(step31(from[k]), light - 16);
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
    static u8 table[256];
    static int of[2] = { 0, 0 };
    int i, k;

    if (was == is || was <= -16 || was >= 16) {
        return v;
    }
    if (of[0] != was || of[1] != is) {
        for (i = 0; i < 256; i++) {
            int best = 256, first = 0, last = 0;

            for (k = 0; k < 32; k++) {                  /* the colours that look like this one under that fade: the middle one */
                const int off = abs(under_fade(k, was) - i);

                first = off < best ? k : first;
                last = off <= best ? k : last;
                best = off < best ? off : best;
            }
            table[i] = (u8)under_fade((first + last) / 2, is);
        }
        of[0] = was;
        of[1] = is;
    }
    return table[v < 0 ? 0 : v > 255 ? 255 : v];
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

#define MOST_WIDE 4096                  /* pixels a drawn picture may be wide here */

/* The dots `from` to `from` + n of the film's rows of a DS screen's picture, `wide` pixels at `at`, as sharp as the film: a pixel
 * over two dots is a mix of them.  `out0` and `out1`: how far the colours of its first and last dots go on. */
static void rows_draw(EidosUiCtx *c, const u8 *s, int from, int n, int at, int wide, int out0, int out1, int high, int was, int is)
{
    static u32 line[MOST_WIDE];
    const int rows = CARD_END - CARD_TOP;
    const float step = (float)rows / (float)high;               /* (dots in a pixel) */
    int x, y, ch, old = -1;

    for (y = 0; y < high && wide <= MOST_WIDE; y++) {
        const float v = (float)y * step, vt = (v + step - (float)((int)v + 1)) / step;
        const int r0 = CARD_TOP + (int)v, r1 = r0 + 1 < CARD_END ? r0 + 1 : r0;
        const float down = vt < 0.0f ? 0.0f : vt;
        int begin = out0;

        for (x = 0; x < wide && (r0 != old || down > 0.0f); x++) {
            const float u = (float)x * (float)n / (float)wide, ut = (u + step - (float)((int)u + 1)) / step;
            const int c0 = from + ui_clamp((int)u, 0, n - 1), c1 = from + ui_clamp((int)u + 1, 0, n - 1);
            const float over = ut < 0.0f ? 0.0f : ut;
            const u8 *a = s + ((size_t)r0 * 256 + (size_t)c0) * 4, *b = s + ((size_t)r0 * 256 + (size_t)c1) * 4;
            const u8 *d = s + ((size_t)r1 * 256 + (size_t)c0) * 4, *e = s + ((size_t)r1 * 256 + (size_t)c1) * 4;
            u32 rgb = 0;

            for (ch = 0; ch < 3; ch++) {
                const float p = (float)faded_on(a[ch], was, is), q = (float)faded_on(b[ch], was, is);
                const float m = (float)faded_on(d[ch], was, is), o = (float)faded_on(e[ch], was, is);
                const float top = p + (q - p) * over, low = m + (o - m) * over;

                rgb = rgb << 8 | (u32)(top + (low - top) * down + 0.5f);
            }
            line[x] = rgb;
        }
        old = down > 0.0f ? -1 : r0;
        for (x = 1; x < wide; x++) {
            if (line[x] != line[x - 1]) {
                fx_run_px(c, begin, at + x, y, line[x - 1], 255);
                begin = at + x;
            }
        }
        fx_run_px(c, begin, out1, y, line[wide - 1], 255);
    }
}

#define WORDS_W 136                    /* the columns of the credits' ground: their words and the margin beside them */

/*
 * The credits (PKWD_BRIEFING_RunCredits) stand beside the film, or with no film over the whole screen.  Beside it window 0
 * is the film's half (PKWD_BRIEFING_SetCreditsWindow).  Here the film is the picture, and the words lie over it on their
 * ground at the left or the right edge, as wide as on the DS and as they stand there.  Without a film their ground goes
 * on to both sides.
 */
static void credits_draw(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, int film)
{
    const u32 dispcnt = (u32)bw_io_read16(0x04000000u);
    const int sub = ui_canvas_sub(c->canvas), w = c->canvas->w * sub, high = film * sub, rows = CARD_END - CARD_TOP;
    const int wide = (WORDS_W * high + rows / 2) / rows;
    const int right = bw_io_read16(0x04000040u) >> 8 != 0u;             /* the film's side */
    const int from = right ? 0 : 256 - WORDS_W, at = right ? c->safe_l * sub : w - c->safe_r * sub - wide;
    const u8 *s;
    int is;
    const int was = fade_was(in, &is);

    if ((dispcnt & 0x0800u) == 0u || in->screen_rgba[0] == NULL) {
        return;                         /* (the opening's words lie on the film) */
    }
    s = eidos_ui_screen(in, 0);
    if ((dispcnt & 0x2000u) == 0u) {
        const u8 *g = s + ((size_t)96 * 256 + 1u) * 4;
        const u32 ground = (u32)faded_on(g[0], was, is) << 16 | (u32)faded_on(g[1], was, is) << 8 | (u32)faded_on(g[2], was, is);
        const int left = (c->canvas->w - film * 256 / rows) / 2;

        ui_fill(c, 0, 0, left + 1, film, ground, 255);
        ui_fill(c, c->canvas->w - left - 1, 0, left + 1, film, ground, 255);
        return;
    }
    view->hide_2d = 1;
    rows_draw(c, s, from, WORDS_W, at, wide, right ? 0 : at, right ? at + wide : w, high, was, is);
}

#define EDGE_COLS 8                     /* the outer dots of a row that give its colour */
#define EDGE_LIKE 60                    /* as far as its colour may be from the row's, over the three channels */
#define EDGE_ROWS 14                    /* the rows over and under it that count too */

/* The colour a row of the screen ends in: the mean of the outer dots around it that are like the row's own, so that
 * neither the grain nor a scratch of the film is drawn out to the side, while a bar or a line across keeps its edge. */
static u32 row_end(const u8 *s, int row, int x0, int like)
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

            if (abs(d[0] - own[0] / EDGE_COLS) + abs(d[1] - own[1] / EDGE_COLS) + abs(d[2] - own[2] / EDGE_COLS) <= like) {
                sum[0] += d[0], sum[1] += d[1], sum[2] += d[2], n++;
            }
        }
    }
    for (ch = 0; ch < 3; ch++) {
        out = out << 8 | (u32)(n != 0 ? sum[ch] / n : own[ch] / EDGE_COLS);
    }
    return out;
}

static u32 rgb_mix(u32 a, u32 b, float t)
{
    u32 out = 0;
    int ch;

    for (ch = 16; ch >= 0; ch -= 8) {
        const float x = (float)(a >> ch & 255u), y = (float)(b >> ch & 255u);

        out = out << 8 | (u32)(x + (y - x) * t + 0.5f);
    }
    return out;
}

/* A picture of one DS screen, and to both sides of it the colours of its edges.  The middle comes from the same picture as they
 * do: the screen itself is a frame further, in a fade a step. */
static void card_draw(EidosUiCtx *c, const EidosUiFrame *in, int film)
{
    const int sub = ui_canvas_sub(c->canvas), w = c->canvas->w * sub, high = film * sub, rows = CARD_END - CARD_TOP;
    const int wide = high * 256 / rows, left = (w - wide) / 2;
    const float step = (float)rows / (float)high;
    const u8 *s = in->screen_rgba[0] != NULL ? eidos_ui_screen(in, 0) : NULL;
    const int fade = abs(brightness_now()), like = EDGE_LIKE * (16 - fade) / 16;     /* (a faded picture's colours lie closer) */
    int y, i, row = -1;
    u32 ends[2][2] = { { 0u, 0u }, { 0u, 0u } };        /* of a row and the one under it */

    for (y = 0; s != NULL && y < high; y++) {
        const float v = (float)y * step, part = (v + step - (float)((int)v + 1)) / step;
        const int at = CARD_TOP + (int)v, next = at + 1 < CARD_END ? at + 1 : at;
        u32 rgb[2];

        for (i = 0; i < 2 && at != row; i++) {
            ends[0][i] = row_end(s, at, i == 0 ? 0 : 256 - EDGE_COLS, like);
            ends[1][i] = row_end(s, next, i == 0 ? 0 : 256 - EDGE_COLS, like);
        }
        row = at;
        for (i = 0; i < 2; i++) {
            rgb[i] = rgb_mix(ends[0][i], ends[1][i], part < 0.0f ? 0.0f : part);
        }
        fx_run_px(c, 0, left, y, rgb[0], 255);
        fx_run_px(c, left + wide, w, y, rgb[1], 255);
    }
    if (s != NULL) {
        rows_draw(c, s, 0, 256, left, wide, left, left + wide, high, 0, 0);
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
        card_draw(c, in, film);
    } else if (part == OV_OPENING) {
        credits_draw(c, view, in, film);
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
