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
 *
 * The table of the rounds (ov320 wbt_list.c) is a page of the wide picture:
 * the game's ground over all of it, the eight Trainers at its two edges as the
 * game shows them (their sprites come from its own upper screen, so the plates
 * slide and the losers turn gray as there), the lines as long as the picture
 * is wide, the way of the winners lit as far as the game has it, the crown in
 * the middle, the banner at the top and the speaker's words in a message box.
 */

#include <stdlib.h>
#include <string.h>

#include "field/field.h"
#include "fine.h"
#include "kit.h"
#include "game_state.h"
#include "textbox.h"
#include "input.h"

#define OV_TABLE 320u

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

/* With its first row at y, the words of the two windows `name` and `kind`.  `dot`: canvas dots a dot of the screen. */
static void banner_draw(EidosUiCtx *c, void *name, void *kind, int rows, int dot, int y)
{
    const u32 ink = words_colour(15), shadow = words_colour(14);
    const int w = c->canvas->w;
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

/* The banner's size in this window, made anew when it changes: 0 when it cannot be. */
static int banner_ready(EidosUiCtx *c, const void *panel, int *rows, int *dot)
{
    const int eighth = c->canvas->h / 8;
    int across;

    *dot = eighth > ROWS + ROWS / 2 ? (eighth + ROWS / 2) / ROWS : 1;
    *rows = ui_clamp(eighth / *dot, ROWS_LEAST, ROWS_MOST);
    across = (c->canvas->w + *dot - 1) / *dot;
    return (g_banner.panel == panel && g_banner.w == across && g_banner.rows == *rows) || banner_make(panel, across, *rows);
}

int field_lower_own(EidosUiCtx *c, const FieldNow *f)
{
    int rows, dot;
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
    if (!banner_ready(c, f->panel, &rows, &dot)) {
        return 1;
    }
    if (g_banner.up < SLIDE) {
        g_banner.up++;
    }
    banner_draw(c, rdp(f->panel, PANEL_NAME), rdp(f->panel, PANEL_KIND), rows, dot, c->canvas->h - rows * dot * g_banner.up / SLIDE);
    return 1;
}

/* ---- the table of the rounds ---------------------------------------------- */

/* WbtList (ov320 wbt_list.c): the sprites (the Trainers' panels, their name plates, the lit lines), the windows */
#define LIST_ACTORS   0x14
#define ACTOR_PLATE   8
#define ACTOR_LINE    16
#define LIST_TITLE    0xFC
#define LIST_KIND     0x104
#define LIST_MESSAGE  0x10C
#define TRAINERS      8
#define COLUMN        4

#define TABLE_CHARS   4                 /* of ART: the ground's and the lines' characters, the two screens */
#define TABLE_GROUND  9
#define TABLE_LINES   10
#define GROUND_EDGE   16                /* the ground's lighter rows at the top, and at the bottom from row 136 */
#define GROUND_FOOT   136
#define CROWN_X       118               /* the crown in the lines' screen */
#define CROWN_Y       52
#define CROWN_W       20
#define CROWN_H       18

/* a Trainer on the DS's screen: the panel's place, how far a plate reaches past its own x */
#define PANEL_TOP     3
#define PANEL_STEP    36
#define PANEL_ROWS    36                /* (from one row over it: the winner's swells) */
#define PANEL_EDGE    36
#define PLATE_REACH   110
#define PLATE_TOP     3                 /* its rows under the panel's first */
#define PLATE_ROWS    29
#define STUB          39                /* where a line begins, from the picture's edge */

#define FOOT          80                /* the message box's room at the foot */
#define WHITE         0xFFFFFFu
#define LINE_SEQ_GONE 14                /* the line of one that lost the second round.  8, 10: a line grows, 9, 11: it is there */
#define FIRST_FRAMES  22                /* the frames in which it grows, in the first round and in the second */
#define SECOND_FRAMES 11

extern u32 CLACT_GetActorDrawEnable(void *actor);
extern s16 CLACT_GetActorSurfacePosAxis(void *actor, u32 space, u32 axis);
extern u16 CLACT_GetActorAnimSeq(void *actor);
extern u16 CLACT_GetActorAnimIndex(void *actor);

static struct {
    int w, h;
    u8 *base, *px;                      /* the ground, the white lines and the crown, and the picture of this frame */
    int top, step;                      /* the first panel's row, from one to the next */
} g_table;

static void table_rect(u8 *px, int x, int y, int w, int h, u32 rgb)
{
    int i, k;

    for (k = y < 0 ? 0 : y; k < y + h && k < g_table.h; k++) {
        for (i = x < 0 ? 0 : x; i < x + w && i < g_table.w; i++) {
            u8 *d = px + ((size_t)k * (size_t)g_table.w + (size_t)i) * 4;

            d[0] = (u8)(rgb >> 16);
            d[1] = (u8)(rgb >> 8);
            d[2] = (u8)rgb;
        }
    }
}

/* The row a line of Trainer `n` stands at (the rows of its two dots begin one above). */
static int trainer_row(int n)
{
    return g_table.top + (n % COLUMN) * g_table.step + 17;
}

/* The way of a round's winner, as corners from the left edge (right: from the right one). */
static int way(int line, int side, int (*at)[2])
{
    const int right = line < 4 ? line >= 2 : line == 5, first = line < 4 ? line : (line - 4) * 2 + side;
    const int part = STUB + (g_table.w / 2 - STUB) * 9 / 25;
    const int x1 = part > PLATE_REACH + 8 ? part : PLATE_REACH + 8;     /* (past the end of a plate that is out) */
    const int x2 = STUB + (g_table.w / 2 - STUB) * 17 / 25;
    const int a = trainer_row(first * 2), b = trainer_row(first * 2 + 1), middle = (a + b) / 2;
    const int centre = (trainer_row(0) + trainer_row(3)) / 2;
    int n = 0, i;

    if (line < 4) {
        const int from = side == 0 ? a : b;

        at[n][0] = STUB, at[n++][1] = from;
        at[n][0] = x1, at[n++][1] = from;
        at[n][0] = x1, at[n++][1] = middle;
        at[n][0] = x2, at[n++][1] = middle;
    } else {
        at[n][0] = x2, at[n++][1] = middle;
        at[n][0] = x2, at[n++][1] = centre;
    }
    for (i = 0; right && i < n; i++) {
        at[i][0] = g_table.w - at[i][0];
    }
    return n;
}

/* `part` of `whole` of the way, `thick` dots wide; a lit one has dots of the colour `spots` (0: none), `phase` on. */
static void way_draw(u8 *px, int (*at)[2], int n, int part, int whole, int thick, u32 rgb, u32 spots, int phase)
{
    int i, k, length = 0, gone = 0, end;

    for (i = 1; i < n; i++) {
        length += abs(at[i][0] - at[i - 1][0]) + abs(at[i][1] - at[i - 1][1]);
    }
    end = length * part / whole;
    for (i = 1; i < n && gone < end; i++) {
        const int dx = at[i][0] - at[i - 1][0], dy = at[i][1] - at[i - 1][1], all = abs(dx) + abs(dy);
        const int go = all < end - gone ? all : end - gone, sx = (dx > 0) - (dx < 0), sy = (dy > 0) - (dy < 0);
        const int x = at[i - 1][0], y = at[i - 1][1], half = thick / 2;

        table_rect(px, sx < 0 ? x - go - half : x - half, sy < 0 ? y - go - half : y - half, (sx != 0 ? go : 0) + thick,
                   (sy != 0 ? go : 0) + thick, rgb);
        for (k = (4 - (gone & 3) + phase) & 3; spots != 0u && k < go; k += 4) {
            table_rect(px, x + sx * k - 1, y + sy * k - 1, 2, 2, spots);
        }
        gone += go;
    }
}

static int table_make(int w, int h, int head)
{
    u8 *ground = (u8 *)calloc(2, (size_t)ART_W * ART_H * 4), *lines = ground + (size_t)ART_W * ART_H * 4;
    const u16 *back = (const u16 *)bw_ds_try_ptr(0x05000000u);
    const size_t size = (size_t)w * (size_t)h * 4;
    int x, y, i, at[4][2];

    free(g_table.base);
    g_table.w = 0;
    g_table.base = ground != NULL && back != NULL ? (u8 *)malloc(2 * size) : NULL;
    if (g_table.base == NULL) {
        free(ground);
        return 0;
    }
    g_table.px = g_table.base + size;
    g_table.w = w;
    g_table.h = h;
    g_table.top = head + 8;
    g_table.step = (h - FOOT - g_table.top - PANEL_STEP) / (COLUMN - 1);
    for (i = 0; i < ART_W * ART_H; i++) {
        ground[i * 4] = (u8)((back[0] & 31u) * 255u / 31u);
        ground[i * 4 + 1] = (u8)((back[0] >> 5 & 31u) * 255u / 31u);
        ground[i * 4 + 2] = (u8)((back[0] >> 10 & 31u) * 255u / 31u);
    }
    ui_dsmap_bg_live(ground, ART_W, ART_H, ART, TABLE_CHARS, TABLE_GROUND, 0, 0, 0, -1);
    ui_dsmap_bg_live(lines, ART_W, ART_H, ART, TABLE_CHARS, TABLE_LINES, 0, 0, 0, -1);
    for (y = 0; y < h; y++) {
        const int from = y < head + GROUND_EDGE ? (y < head ? 0 : y - head)
                       : y >= h - GROUND_EDGE ? GROUND_FOOT + y - (h - GROUND_EDGE)
                       : GROUND_EDGE + (y - head - GROUND_EDGE) % (GROUND_FOOT - GROUND_EDGE);

        for (x = 0; x < w; x++) {
            u8 *d = g_table.base + ((size_t)y * (size_t)w + (size_t)x) * 4;

            memcpy(d, ground + ((size_t)from * ART_W + (size_t)(x % ART_W)) * 4, 3);
            d[3] = 255;
        }
    }
    for (i = 0; i < 6; i++) {
        way_draw(g_table.base, at, way(i, 0, at), 1, 1, 2, WHITE, 0, 0);
        way_draw(g_table.base, at, way(i, 1, at), 1, 1, 2, WHITE, 0, 0);
    }
    y = (trainer_row(0) + trainer_row(3)) / 2;
    x = at[1][0];                       /* the last line's end: from there to the other side */
    table_rect(g_table.base, w - x < x ? w - x : x, y - 1, abs(w - 2 * x), 2, WHITE);
    for (i = 0; i < CROWN_W * CROWN_H; i++) {
        const u8 *s = lines + ((size_t)(CROWN_Y + i / CROWN_W) * ART_W + (size_t)(CROWN_X + i % CROWN_W)) * 4;

        if ((s[0] | s[1] | s[2]) != 0) {
            table_rect(g_table.base, w / 2 - CROWN_W / 2 + i % CROWN_W, y - 4 - CROWN_H + i / CROWN_W, 1, 1,
                       (u32)s[0] << 16 | (u32)s[1] << 8 | s[2]);
        }
    }
    free(ground);
    return 1;
}

/* A Trainer as the game shows it: the panel, and of the plate what has come out. */
static void trainer_draw(const u8 *work, const u8 *objs, int n)
{
    void *plate = rdp(work, LIST_ACTORS + 4 * (ACTOR_PLATE + n));
    const int right = n >= COLUMN, row = PANEL_TOP - 1 + PANEL_STEP * (n % COLUMN), top = g_table.top - 1 + g_table.step * (n % COLUMN);
    const int px = plate != NULL ? CLACT_GetActorSurfacePosAxis(plate, 0, 0) : (right ? 220 : -72);
    const int x0 = right ? px - 3 : 0, x1 = right ? ART_W : px + PLATE_REACH;
    int x, y;

    for (y = 0; y < PANEL_ROWS && row + y < ART_H; y++) {
        for (x = x0 < 0 ? 0 : x0; x < x1 && x < ART_W; x++) {
            const u8 *s = objs + ((size_t)(row + y) * ART_W + (size_t)x) * 4;
            const int beside = right ? x < ART_W - PANEL_EDGE : x >= PANEL_EDGE;

            if (s[3] != 0 && (!beside || (y > PLATE_TOP && y <= PLATE_TOP + PLATE_ROWS))) {
                table_rect(g_table.px, right ? g_table.w - ART_W + x : x, top + y, 1, 1, (u32)s[0] << 16 | (u32)s[1] << 8 | s[2]);
            }
        }
    }
}

/* The ways the winners have gone. */
static void lit_draw(const u8 *work)
{
    static const u32 grows[2] = { 0xFF7300u, 0xFFDE10u }, there[2] = { 0xFF1800u, 0xFFBD08u }, gone[2] = { 0x7B7B7Bu, 0xB4B4C5u };
    int i, at[4][2];

    for (i = 0; i < 6; i++) {
        void *line = rdp(work, LIST_ACTORS + 4 * (ACTOR_LINE + i));
        const u32 *rgb;
        int seq, frame, whole, part, side, y;

        if (line == NULL || CLACT_GetActorDrawEnable(line) == 0u) {
            continue;
        }
        seq = CLACT_GetActorAnimSeq(line);
        frame = CLACT_GetActorAnimIndex(line);
        whole = i < 4 ? FIRST_FRAMES : SECOND_FRAMES;
        y = CLACT_GetActorSurfacePosAxis(line, 0, 1);
        side = y == 48 || y == 120 || y == 92;                  /* the lower of the two (sLines' places) */
        rgb = seq == LINE_SEQ_GONE ? gone : (seq & 1) != 0 ? there : grows;
        part = rgb == grows ? frame + 1 : whole;
        way_draw(g_table.px, at, way(i, side, at), part, whole, 4, rgb[0], rgb[1], rgb == there ? frame & 3 : 0);
    }
}

/* What the speaker says: in the running style's own box as in the field, else in the plain one. */
static void said_draw(EidosUiCtx *c, const EidosUiFrame *in, const void *message)
{
    static UiFieldTalk talk;
    static u32 seen, since;
    const int cw = c->canvas->w, ch = c->canvas->h;

    if (UI_THEME_PAGE(field_talk)) {
        if (!ui_textbox_said(message, UI_TEXTBOX_NARRATION, &talk.said[0])) {
            return;
        }
        if (in->frame - seen > 2u) {
            since = in->frame;
        }
        seen = in->frame;
        ui_page_in(c, in, &talk.in);
        talk.in.age = in->frame - since;
        talk.in.closing = UI_NEVER;
        talk.n = 1;
        talk.purse = UI_NO_VALUE;
        talk.hints.hint[0].key = "A";
        talk.hints.hint[0].what = ui_tr("Next");
        talk.hints.n = 1;
        talk.hints.right = "";
        ui_theme_pages()->field_talk(c, &talk);
        (void)ui_page_hints_input(&talk.hints);
    } else {
        static const char *const hints[] = { "A", "Next" };
        static const u32 keys[] = { BW_KEY_A };
        const int bw = cw - 16 < 300 ? cw - 16 : 300, bh = ui_textbox_h(message);

        if (bh > 0) {
            ui_textbox_draw(c, UI_TEXTBOX_NARRATION, (cw - bw) / 2, ch - ui_bar_h(c) - 6 - bh, bw, message, -1, -1);
            ui_hints(c, ch - ui_bar_h(c), cw, hints, 1, keys);
        }
    }
}

static int table_match(void)
{
    void *gs = ui_game_system(), *cur = gs != NULL ? ui_procsys_top(rdp(gs, GAMESYS_PROCSYS)) : NULL;

    return cur != NULL && rd32(cur, PROC_SEQ) == 2u && rd32(cur, PROC_OVERLAY) == OV_TABLE;
}

static void table_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    const u8 *work = (const u8 *)rdp(ui_procsys_top(rdp(ui_game_system(), GAMESYS_PROCSYS)), PROC_WORK);
    const int cw = c->canvas->w, ch = c->canvas->h;
    EidosUiRect all = { 0, 0, cw, ch };
    const void *message;
    UiImage im;
    int rows, dot, w, h, n;

    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    view->hide_2d = 1;
    view->black_world = 1;
    eidos_ui_want_objs(0);
    if (work == NULL || !ui_dsmap_ready() || !banner_ready(c, work, &rows, &dot)) {
        return;
    }
    w = (cw + dot - 1) / dot;
    h = (ch + dot - 1) / dot;
    if ((g_table.w != w || g_table.h != h) && !table_make(w, h, rows)) {
        return;
    }
    memcpy(g_table.px, g_table.base, (size_t)w * (size_t)h * 4);
    lit_draw(work);
    for (n = 0; n < TRAINERS && in->objs_rgba[0] != NULL; n++) {
        trainer_draw(work, in->objs_rgba[0], n);
    }
    im.w = w;
    im.h = h;
    im.rgba = g_table.px;
    ui_image(c, 0, 0, &im, dot);
    banner_draw(c, rdp(work, LIST_TITLE), rdp(work, LIST_KIND), rows, dot, 0);
    message = rdp(work, LIST_MESSAGE);
    if (message != NULL && ui_bmpwin_bmp(message) != NULL) {
        said_draw(c, in, message);
    }
    if (eidos_ui_hit(all) & EIDOS_UI_CLICK) {
        eidos_ui_press(BW_KEY_A, 2);            /* the speaker goes on */
    }
}

static void table_reset(void)
{
    g_table.w = 0;                              /* (its palette is another one the next time) */
    g_banner.panel = NULL;
}

const EidosUiRecipe tournament_recipe = { "tournament-table", table_match, table_run, table_reset, 0 };
