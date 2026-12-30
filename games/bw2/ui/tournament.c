/*
 * games/bw2/ui/tournament.c -- the lower screen of the World Tournament.
 *
 * In the tournament's halls the DS shows the tournament's name and its kind
 * of battle on the lower screen all the time (field sub-screen mode 11, ov081
 * wbt_subscreen.c).  Here a slice of that screen is a banner along the
 * window's bottom edge: the striped ground, as wide as the window, the first of
 * its two pale bands with both words, and the crest behind it, moved up so that
 * the crown shows, in the colours the crest has in each row.  It comes up
 * when the hall opens and stays; a message takes its place.
 */

#include <stdlib.h>
#include <string.h>

#include "field/field.h"
#include "fine.h"
#include "kit.h"
#include "input.h"


#define MODE_TOURNAMENT 11u

/* WORLD_TOURNAMENT_SUBSCREEN_LoadGraphics: the characters, the ground, the crest, all in the palette memory's colours */
#define ART          "a/2/4/5"
#define ART_CHARS    3
#define ART_GROUND   7
#define ART_CREST    8
#define ART_W        256
#define ART_H        192

#define PANEL_NAME   0x20               /* WorldTournamentSubscreen.windows: the name's, the kind's */
#define PANEL_KIND   0x28
#define WORDS_ROW    2                  /* their palette row, ink 15 and shadow 14 */

#define SLICE_TOP    22                 /* the banner's first row of the screen ... */
#define CREST_TOP    52                 /* ... the crest's row that stands there ... */
#define BAND_MIDDLE  40                 /* ... the middle of the pale band, and as many rows as an eighth of the window */
#define ROWS         45                 /* (its rows in a window of 360 dots; a finer canvas draws each of them larger) */
#define ROWS_LEAST   36
#define ROWS_MOST    60
#define MARGIN       14
#define SLIDE        14                 /* frames to come up */
#define WAIT         50u                /* frames without a message before it does */

extern void *BMP_WIN_GetBmp(void *window) __attribute__((weak));

static struct {
    const void *panel;                  /* the lower screen it was made from */
    int w, rows;
    u8 *px;                             /* w x rows, RGBA */
    int up;                             /* 0 to SLIDE */
    u32 message;                        /* the last frame with one */
} g_banner;

/* The colour the crest has most in a row of the screen; NULL: it is not there. */
static const u8 *crest_colour(const u8 *ground, const u8 *crest, int row)
{
    const u8 *g = ground + (size_t)row * ART_W * 4, *s = crest + (size_t)row * ART_W * 4, *best = NULL;
    int x, i, most = 0;

    for (x = 0; x < ART_W; x++) {
        int n = 0;

        for (i = x; i < ART_W && memcmp(g + x * 4, s + x * 4, 3) != 0; i++) {
            n += memcmp(s + i * 4, s + x * 4, 3) == 0;
        }
        if (n > most) {
            most = n;
            best = s + x * 4;
        }
    }
    return best;
}

static int banner_make(const void *panel, int w, int rows)
{
    u8 *ground = (u8 *)calloc(2, (size_t)ART_W * ART_H * 4), *crest = ground + (size_t)ART_W * ART_H * 4;
    u8 *px = ground != NULL ? (u8 *)realloc(g_banner.px, (size_t)w * (size_t)rows * 4) : NULL;
    int x, y;

    if (px == NULL) {
        free(ground);
        return 0;
    }
    g_banner.px = px;
    ui_dsmap_bg_live(ground, ART_W, ART_H, ART, ART_CHARS, ART_GROUND, 1, 0, 0, -1);
    memcpy(crest, ground, (size_t)ART_W * ART_H * 4);
    ui_dsmap_bg_live(crest, ART_W, ART_H, ART, ART_CHARS, ART_CREST, 1, 0, 0, -1);
    for (y = 0; y < rows; y++) {
        const u8 *row = ground + (size_t)(SLICE_TOP + y) * ART_W * 4;               /* of one colour each */
        const u8 *was = ground + (size_t)(CREST_TOP + y) * ART_W * 4, *is = crest + (size_t)(CREST_TOP + y) * ART_W * 4;
        const u8 *gold = crest_colour(ground, crest, SLICE_TOP + y);

        for (x = 0; x < w; x++) {
            const int at = x - w / 2 + ART_W / 2;

            memcpy(px, gold != NULL && at >= 0 && at < ART_W && memcmp(was + at * 4, is + at * 4, 3) != 0 ? gold : row, 3);
            px[3] = 255;
            px += 4;
        }
    }
    free(ground);
    g_banner.panel = panel;
    g_banner.w = w;
    g_banner.rows = rows;
    return 1;
}

static u32 words_colour(int index)
{
    const u16 *p = (const u16 *)bw_ds_try_ptr(0x05000400u + (u32)(WORDS_ROW * 16 + index) * 2u);
    const u32 c = p != NULL ? *p : 0u;

    return ((c & 31u) * 255u / 31u) << 16 | ((c >> 5 & 31u) * 255u / 31u) << 8 | (c >> 10 & 31u) * 255u / 31u;
}

/* `dot`: canvas dots a dot of the screen. */
static void banner_draw(EidosUiCtx *c, const u8 *panel, int rows, int dot, int up)
{
    void *name = rdp(panel, PANEL_NAME), *kind = rdp(panel, PANEL_KIND);
    const u32 ink = words_colour(15), shadow = words_colour(14);
    const int w = c->canvas->w, y = c->canvas->h - rows * dot * up / SLIDE;
    const float edge = (float)(MARGIN * dot);
    UiImage im;
    float nw = 0.0f, nh = 0.0f, kw = 0.0f, kh = 0.0f, middle = (float)(y + (BAND_MIDDLE - SLICE_TOP) * dot);
    int big = 5;

    im.w = g_banner.w;
    im.h = rows;
    im.rgba = g_banner.px;
    ui_image(c, 0, y, &im, dot);
    if (BMP_WIN_GetBmp == NULL || name == NULL || kind == NULL) {
        return;
    }
    name = BMP_WIN_GetBmp(name);
    kind = BMP_WIN_GetBmp(kind);
    (void)fx_letters(NULL, name, 0, 0.0f, 0.0f, ink, shadow, 3, &nw, &nh);
    (void)fx_letters(NULL, kind, 0, 0.0f, 0.0f, ink, shadow, 3, &kw, &kh);
    while (big > 3 && (nw * (float)big / 3.0f + kw) * (float)dot + 3.0f * edge > (float)(w - c->safe_l - c->safe_r)) {
        big--;                          /* a long name beside a long kind of battle */
    }
    (void)fx_letters(c, name, 0, edge + (float)c->safe_l, middle - nh * (float)(big * dot) / 6.0f, ink, shadow, big * dot, NULL, NULL);
    (void)fx_letters(c, kind, 0, (float)(w - c->safe_r) - edge - kw * (float)dot, middle - kh * (float)dot / 2.0f, ink, shadow, 3 * dot,
                     NULL, NULL);
}

int field_lower_own(EidosUiCtx *c, const FieldNow *f)
{
    const int eighth = c->canvas->h / 8, dot = eighth > ROWS + ROWS / 2 ? (eighth + ROWS / 2) / ROWS : 1;
    const int rows = ui_clamp(eighth / dot, ROWS_LEAST, ROWS_MOST), across = (c->canvas->w + dot - 1) / dot;
    const u32 now = bw_input_frame_number();

    if (f->mode != MODE_TOURNAMENT) {
        return 0;
    }
    if (g_banner.panel != f->panel) {
        g_banner.up = 0;
        g_banner.message = now - WAIT;
    }
    if (g_field_text_up) {
        g_banner.message = now;
        g_banner.up = 0;                /* the message box stands in its place */
    }
    if (f->panel == NULL || !ui_dsmap_ready() || now - g_banner.message < WAIT) {
        return 1;
    }
    if ((g_banner.panel != f->panel || g_banner.w != across || g_banner.rows != rows)
        && !banner_make(f->panel, across, rows)) {
        return 1;
    }
    if (g_banner.up < SLIDE) {
        g_banner.up++;
    }
    banner_draw(c, f->panel, rows, dot, g_banner.up);
    return 1;
}
