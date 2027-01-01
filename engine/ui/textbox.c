/*
 * engine/ui/textbox.c -- the game's text windows as the interface's text
 * boxes, in the one-screen layout (engine/ui/textbox.h).
 *
 * Three kinds, from the approved mock-ups:
 *
 *   narration  white, a grey edge, cut corners (the plain window at the
 *              bottom of the field, signs, the professor's intro)
 *   balloon    the same white box with a tail to the speaker (people)
 *   system     black with the battle tiles' strip down the left (the PC,
 *              the save, notices)
 *
 * The words are the game's own: each window's bitmap (a BmpWin's Bmp of
 * 4-bit tiles) is copied letter by letter into the box, so the text prints
 * at the game's speed, in the game's font and every language, and the
 * box needs no knowledge of what is said.  The game's own windows are left
 * out of the screen (g2d_hw_hide_main_bgs) and its balloon polygons are not
 * drawn (bw_ui_text_own, stubs/ov/patch_ov021_talkmsgwin.c).
 *
 * Records (src/game/ov021/field_msgbg_types.h, talkmsgwin_types.h,
 * arm9/bmp_win_types.h, arm9/bmp_shared_types.h):
 *   FieldMsgBg  bgFrame 0x002, bgFrameSys 0x004, msgPrint[4] 0x010 (0x24
 *               each: printQue 0x0C, bmpWin 0x14), talkSys 0x15C
 *   TalkMsgWinSys param.bgLayer 0x010, windows 0x018 (0x64 each: state
 *               0x00, isPlain 0x02, bmpWin 0x0C)
 *   BmpWin      bgLayer 0x02, posX 0x03, posY 0x04, width 0x05, height
 *               0x06 (tiles), bmp 0x0C
 *   Bmp         pixels 0x00, width 0x04, height 0x06
 */

#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "textbox.h"
#include "kit.h"
#include "theme.h"
#include "theme_pages.h"

#define WEAK __attribute__((weak))

extern void *ov021_FIELDMAP_GetMsgBg(void *fieldMap) WEAK;
extern void *ov021_FIELDMAP_GetInfoWindow(void *fieldMap) WEAK;
extern int  bw_ui_talk_target_get(const void *win, int *x, int *y, int *side) WEAK;
extern int  bw_ui_field_wins(const void **out, int max) WEAK;

/* The approved colours (mock-ups n3A and n4b S1). */
#define TB_PAPER    0xFFFFFFu
#define TB_PEDGE    0x9698A0u
#define TB_INK      0x42424Au
#define TB_INKSH    0xADADB5u
#define TB_SYS      0x000000u
#define TB_SEDGE    0x464850u
#define TB_SYSSH    0x464850u
#define TB_HL       0x008BACu

/* ------------------------------------------------------------------ */
/* The game's window bitmaps                                           */
/* ------------------------------------------------------------------ */

typedef struct WinBmp {
    const u8 *px;
    int w, h;               /* pixels                                      */
    int ground, ink;        /* the commonest colour index, then the next    */
    int top, bottom;        /* the rows that hold anything (bottom
                               exclusive); top > bottom when blank          */
    int right;              /* the last column that holds anything + 1     */
    int left;               /* the first column that holds anything        */
    u16 letters;            /* the colours that are letters (bit per index;
                               the rest are their shadows): a word the game
                               prints in another colour (an item's name in
                               blue) is one of these besides `ink`         */
} WinBmp;

static int bmp_scan(const u8 *bmp, WinBmp *b)
{
    int cnt[16] = { 0 }, x, y, i;

    memset(b, 0, sizeof(*b));
    if (bmp == NULL || (b->px = rdp(bmp, 0)) == NULL) {
        return 0;
    }
    b->w = rd16(bmp, 0x04);
    b->h = rd16(bmp, 0x06);
    if (b->w <= 0 || b->h <= 0 || b->w > 256 || b->h > 192 || (b->w & 7) || (b->h & 7)) {
        return 0;
    }
    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            cnt[ui_tile4_px(b->px, b->w, x, y)]++;
        }
    }
    for (i = 1; i < 16; i++) {
        if (cnt[i] > cnt[b->ground]) {
            b->ground = i;
        }
    }
    {
        /* every colour: a letter has its shadow right of, below or
         * diagonally from it; a shadow has its letter left of or above it */
        int as_letter[16] = { 0 }, as_shadow[16] = { 0 };

        for (y = 0; y < b->h; y++) {
            for (x = 0; x < b->w; x++) {
                int v = ui_tile4_px(b->px, b->w, x, y);

                if (v == b->ground) {
                    continue;
                }
                if (x + 1 < b->w) {
                    int r = ui_tile4_px(b->px, b->w, x + 1, y);

                    if (r != b->ground && r != v) { as_letter[v]++; as_shadow[r]++; }
                }
                if (y + 1 < b->h) {
                    int d = ui_tile4_px(b->px, b->w, x, y + 1);

                    if (d != b->ground && d != v) { as_letter[v]++; as_shadow[d]++; }
                    if (x + 1 < b->w) {
                        int dd = ui_tile4_px(b->px, b->w, x + 1, y + 1);

                        if (dd != b->ground && dd != v) { as_letter[v]++; as_shadow[dd]++; }
                    }
                }
            }
        }
        b->letters = 0;
        for (i = 0; i < 16; i++) {
            if (i != b->ground && cnt[i] > 0 && as_letter[i] > as_shadow[i]) {
                b->letters |= (u16)(1u << i);
            }
        }
    }
    /* prefer default ink (palette index 1) among confirmed letter colours so
     * accented/highlighted substrings never flip the main text to accent;
     * fall back to the dominant pixel colour only for unshadowed bitmaps */
    b->ink = -1;
    if ((b->letters & (1u << 1)) != 0u) {
        b->ink = 1;
    } else if (b->letters != 0u) {
        for (i = 0; i < 16; i++) {
            if (((b->letters >> i) & 1u) != 0u
                && (b->ink < 0 || cnt[i] > cnt[b->ink])) {
                b->ink = i;
            }
        }
    } else {
        for (i = 0; i < 16; i++) {
            if (i != b->ground && cnt[i] > 0
                && (b->ink < 0 || cnt[i] > cnt[b->ink])) {
                b->ink = i;
            }
        }
        if (b->ink >= 0) {
            b->letters |= (u16)(1u << b->ink);
        }
    }
    b->top = b->h;
    b->bottom = 0;
    b->left = b->w;
    for (y = 0; y < b->h; y++) {
        for (x = 0; x < b->w; x++) {
            if (ui_tile4_px(b->px, b->w, x, y) != b->ground) {
                if (y < b->top) b->top = y;
                if (y + 1 > b->bottom) b->bottom = y + 1;
                if (x + 1 > b->right) b->right = x + 1;
                if (x < b->left) b->left = x;
            }
        }
    }
    return 1;
}

static int win_bmp(const u8 *bmpwin, WinBmp *b)
{
    if (bmpwin == NULL) {
        memset(b, 0, sizeof(*b));
        return 0;
    }
    return bmp_scan(rdp(bmpwin, 0x0C), b);
}

/* The game's "more" arrow in a window's bitmap (APP_KEYCURSOR_DrawMark): 10
 * columns from 11 before the right end, the last 9 rows.  It is there when
 * that place holds a shape whose first row is a run of 6 or more and whose
 * rows get no wider going down (a triangle), with two empty columns before
 * it (letters that end a line there have neither). */
#define KC_W 11
#define KC_H 9

static int more_arrow(const WinBmp *b)
{
    int x0 = b->w - KC_W, y0 = b->h - KC_H, xx, yy, last = 99, seen = 0;

    if (x0 < 4 || y0 < 0) {
        return 0;
    }
    for (yy = y0; yy < b->h; yy++) {
        int run = 0, best = 0;

        if (ui_tile4_px(b->px, b->w, x0 - 1, yy) != b->ground || ui_tile4_px(b->px, b->w, x0 - 2, yy) != b->ground) {
            return 0;
        }
        for (xx = x0; xx < b->w; xx++) {
            run = ui_tile4_px(b->px, b->w, xx, yy) != b->ground ? run + 1 : 0;
            if (run > best) {
                best = run;
            }
        }
        if (best == 0) {
            if (seen) {
                last = 0;
            }
            continue;
        }
        if (!seen && best < 6) {
            return 0;
        }
        if (best > last) {
            return 0;
        }
        seen = 1;
        last = best;
    }
    return seen;
}

/* The window's letters at (x, y): the letters in `ink`, the rest (their
 * shadow, the "more" cursor) in `shadow`.  `arrow_dx`: the "more" arrow,
 * when it is there, is drawn that far to the right of its own place. */
static void draw_letters_at(EidosUiCtx *c, const WinBmp *b, int x, int y, u32 ink, u32 shadow, int arrow_dx)
{
    int xx, yy;
    /* a word in another colour: the interface's accent, light on a dark
     * box, dark on a white one */
    u32 accent = ((ink >> 16) & 255u) > 160u ? 0x7FD0FFu : 0x007A9Cu;
    int moved = arrow_dx != 0 && more_arrow(b);

    for (yy = 0; yy < b->h; yy++) {
        for (xx = 0; xx < b->w; xx++) {
            int v = ui_tile4_px(b->px, b->w, xx, yy);

            if (v != b->ground && moved && xx >= b->w - KC_W && yy >= b->h - KC_H) {
                ui_fill(c, x + xx + arrow_dx, y + yy, 1, 1, v == b->ink ? ink : shadow, 255);
                continue;
            }
            if (v != b->ground) {
                u32 col = v == b->ink ? ink : (b->letters >> v) & 1u ? accent : shadow;

                ui_fill(c, x + xx, y + yy, 1, 1, col, 255);
            }
        }
    }
}

static void draw_letters(EidosUiCtx *c, const WinBmp *b, int x, int y, u32 ink, u32 shadow)
{
    draw_letters_at(c, b, x, y, ink, shadow, 0);
}

const void *ui_bmpwin_bmp(const void *bmpwin)
{
    const u8 *w = (const u8 *)bmpwin;

    if (w == NULL || (rd16(w, 0) & 0x7FFFu) != 0x7FB2u) {
        return NULL;
    }
    return rdp(w, 0x0C);
}

extern void *BG_SYS_GetBuf(int channel) __attribute__((weak));

int ui_bmpwin_up(const void *bmpwin)
{
    const u8 *w = (const u8 *)bmpwin;
    const u16 *map;

    if (ui_bmpwin_bmp(w) == NULL || BG_SYS_GetBuf == NULL || w[2] > 7) {
        return 0;
    }
    map = (const u16 *)BG_SYS_GetBuf(w[2]);
    return map != NULL && (map[w[4] * 32 + w[3]] & 0x3FFu) == (rd16(w, 0x0A) & 0x3FFu);
}

int ui_letters(EidosUiCtx *c, const void *bmp, int x, int y, u32 ink, u32 shadow, int *w, int *h)
{
    WinBmp b;

    if (w != NULL) *w = 0;
    if (h != NULL) *h = 0;
    if (!bmp_scan((const u8 *)bmp, &b) || b.ink < 0 || b.top >= b.bottom) {
        return 0;
    }
    if (w != NULL) *w = b.right - b.left;
    if (h != NULL) *h = b.bottom - b.top;
    if (c != NULL) {
        draw_letters(c, &b, x - b.left, y - b.top, ink, shadow);
        ACC_HOOK(acc_drawn_bmp, c->ox + x, c->oy + y, bmp);
    }
    return 1;
}

int ui_letters_line(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 shadow, int *w)
{
    WinBmp b;
    int xx, yy, left, right = 0;

    if (w != NULL) *w = 0;
    if (line < 0 || !bmp_scan((const u8 *)bmp, &b) || b.ink < 0 || (line + 1) * 16 > b.h) {
        return 0;
    }
    left = b.w;
    for (yy = line * 16; yy < line * 16 + 16; yy++) {
        for (xx = 0; xx < b.w; xx++) {
            if (ui_tile4_px(b.px, b.w, xx, yy) != b.ground) {
                left = xx < left ? xx : left;
                right = xx + 1 > right ? xx + 1 : right;
            }
        }
    }
    if (right <= left) {
        return 0;
    }
    if (w != NULL) *w = right - left;
    for (yy = line * 16; c != NULL && yy < line * 16 + 16; yy++) {
        for (xx = left; xx < right; xx++) {
            int v = ui_tile4_px(b.px, b.w, xx, yy);

            if (v != b.ground) {
                ui_fill(c, x + xx - left, y + yy - line * 16, 1, 1, v == b.ink || ((b.letters >> v) & 1u) ? ink : shadow, 255);
            }
        }
    }
    return 1;
}

int ui_letters_said(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 accent, u32 shadow, int *w)
{
    WinBmp b;
    int xx, yy, right = 0, arrow;

    if (w != NULL) *w = 0;
    if (line < 0 || !bmp_scan((const u8 *)bmp, &b) || b.ink < 0 || (line + 1) * 16 > b.h) {
        return 0;
    }
    arrow = more_arrow(&b);
    for (yy = line * 16; yy < line * 16 + 16; yy++) {
        for (xx = 0; xx < b.w; xx++) {
            const int v = ui_tile4_px(b.px, b.w, xx, yy);

            if (v == b.ground || (arrow && xx >= b.w - KC_W && yy >= b.h - KC_H)) {
                continue;
            }
            right = xx + 1 > right ? xx + 1 : right;
            if (c != NULL) {
                ui_fill(c, x + xx, y + yy - line * 16, 1, 1, v == b.ink ? ink : (b.letters >> v) & 1u ? accent : shadow, 255);
            }
        }
    }
    if (w != NULL) *w = right;
    return right > 0;
}

void ui_letters_dump(const void *bmp, const char *path)
{
    WinBmp b;
    FILE *f;
    int x, y;

    if (!bmp_scan((const u8 *)bmp, &b) || (f = fopen(path, "wb")) == NULL) {
        return;
    }
    fprintf(f, "P5\n%d %d\n15\n", b.w, b.h);
    for (y = 0; y < b.h; y++) {
        for (x = 0; x < b.w; x++) {
            fputc(ui_tile4_px(b.px, b.w, x, y), f);
        }
    }
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* The boxes                                                           */
/* ------------------------------------------------------------------ */

/* How far (x, y) lies inside the line through a and b, on the side of
 * the point o (pixels; negative outside).  Counted along the row for a
 * steep line and along the column for a flat one, so the places 0 to 1 in
 * are one pixel on every step of the line: a line of one even thickness. */
static float side_in(float ax, float ay, float bx, float by, float ox, float oy, float x, float y)
{
    float nx = ay - by, ny = bx - ax, len = fmaxf(fabsf(nx), fabsf(ny));
    float d;

    if (len <= 0.0f) {
        return 1e9f;
    }
    d = (nx * (x - ax) + ny * (y - ay)) / len;
    return nx * (ox - ax) + ny * (oy - ay) < 0.0f ? -d : d;
}

#define TAIL_RIM 2                      /* lines in a box's border (every theme's: at most two) */

/* The game's balloon tail (TALKMSGWIN_DrawBalloonShape): a triangle from
 * two base points (a, b) on the box to the point the game aims it at (t).
 * The box's border goes on along its two long sides, line by line, and
 * opens where the tail leaves, so box and tail are one shape (the game's
 * frame has a notch there); of the box itself (bx, by, bw, bh) only that
 * opening is painted.  rim: the colours of the border's two lines from the
 * outside in, then of the paper beside them. */
static void tail(EidosUiCtx *c, int bx, int by, int bw, int bh, float ax, float ay,
                 float b2x, float b2y, float tx, float ty, const u32 rim[TAIL_RIM + 1])
{
    int x0 = (int)floorf(fminf(fminf(ax, b2x), tx)), x1 = (int)ceilf(fmaxf(fmaxf(ax, b2x), tx));
    int y0 = (int)floorf(fminf(fminf(ay, b2y), ty)), y1 = (int)ceilf(fmaxf(fmaxf(ay, b2y), ty));
    int x, y;

    for (y = y0; y <= y1; y++) {
        int run = -1;
        u32 run_col = 0;

        for (x = x0; x <= x1 + 1; x++) {
            float px = (float)x + 0.5f, py = (float)y + 0.5f;
            int has = 0;
            u32 col = 0;

            if (x <= x1) {
                float da = side_in(ax, ay, tx, ty, b2x, b2y, px, py);
                float db = side_in(b2x, b2y, tx, ty, ax, ay, px, py);
                float dc = side_in(ax, ay, b2x, b2y, tx, ty, px, py);
                const float in = da < db ? da : db;             /* from the nearer long side */
                const int line = in < 1.0f ? 0 : in < 2.0f ? 1 : TAIL_RIM;

                if (in >= 0.0f && dc >= 0.0f) {
                    const int dx = x - bx < bx + bw - 1 - x ? x - bx : bx + bw - 1 - x;
                    const int dy = y - by < by + bh - 1 - y ? y - by : by + bh - 1 - y;
                    const int deep = dx < dy ? dx : dy;         /* how deep in the box (< 0: outside it) */

                    has = deep < 0 || (deep < TAIL_RIM && line > deep);
                    col = rim[line];
                }
            }
            if (run >= 0 && (!has || col != run_col)) {
                ui_fill(c, run, y, x - run, 1, run_col, 255);
                run = -1;
            }
            if (has && run < 0) {
                run = x;
                run_col = col;
            }
        }
    }
}

/* The box's border as it was just drawn, read from the picture at the middle of the tail's base (mx, my) inwards
 * from the side it leaves: whatever a theme draws its box with, the tail continues it. */
static void tail_rim(const EidosUiCtx *c, int side, int x, int y, int w, int h, int mx, int my,
                     u32 rim[TAIL_RIM + 1])
{
    int i;

    for (i = 0; i <= TAIL_RIM; i++) {
        int px = c->ox + (side == 3 ? x + i : side == 4 ? x + w - 1 - i : mx);
        int py = c->oy + (side == 3 || side == 4 ? my : side == 1 || side == 5 || side == 6 ? y + i : y + h - 1 - i);

        if (px >= 0 && py >= 0 && px < c->canvas->w && py < c->canvas->h) {
            const u8 *p = ui_canvas_at(c->canvas, px, py);

            rim[i] = UI_RAW(((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2]);
        }
    }
}

/* The game's tail base for a side (TALKMSGWIN_CalcTail, on the frame box
 * x, y, w, h): 16 pixels wide at the middle of the side it leaves, or 64
 * pixels in from a corner for a window whose tail keeps to one edge.
 * 0 when the side has no tail. */
static int tail_base(int side, int x, int y, int w, int h, float *ax, float *ay, float *bx, float *by)
{
    int base = w >= 16 && h >= 16 ? 16 : h;

    switch (side) {
    case 1:                             /* TALKMSGWIN_TAIL_SIDE_TOP          */
    case 2:                             /* TALKMSGWIN_TAIL_SIDE_BOTTOM       */
        *ax = (float)(x + w / 2 - base / 2);
        *bx = (float)(x + w / 2 + base / 2);
        *ay = *by = (float)(side == 1 ? y + 3 : y + h - 3);
        return 1;
    case 3:                             /* TALKMSGWIN_TAIL_SIDE_LEFT         */
    case 4:                             /* TALKMSGWIN_TAIL_SIDE_RIGHT        */
        *ax = *bx = (float)(side == 3 ? x + 1 : x + w - 1);
        *ay = (float)(y + h / 2 - base / 2);
        *by = (float)(y + h / 2 + base / 2);
        return 1;
    case 5:                             /* TALKMSGWIN_TAIL_SIDE_TOP_LEFT     */
    case 7:                             /* TALKMSGWIN_TAIL_SIDE_BOTTOM_LEFT  */
        *ax = (float)(x + 0x40);
        *bx = (float)(x + 0x50);
        *ay = *by = (float)(side == 5 ? y + 4 : y + h - 4);
        return 1;
    case 6:                             /* TALKMSGWIN_TAIL_SIDE_TOP_RIGHT    */
    case 8:                             /* TALKMSGWIN_TAIL_SIDE_BOTTOM_RIGHT */
        *ax = (float)(x + w - 0x50);
        *bx = (float)(x + w - 0x40);
        *ay = *by = (float)(side == 6 ? y + 4 : y + h - 4);
        return 1;
    default:
        return 0;
    }
}

/* The battle tiles' strip (engine/ui/battle/ sheet_tile): columns 3..5 down
 * the left, its top following the cut top-left corner. */
static void strip(EidosUiCtx *c, int x, int y, int h, int cut, u32 col)
{
    int r;

    for (r = 3; r < h - 3; r++) {
        int left = 3 + (r < cut + 2 ? cut + 2 - r : 0);

        if (left < 6) {
            ui_fill(c, x + left, y + r, 6 - left, 1, col, 255);
        }
    }
}

void ui_textbox_frame(EidosUiCtx *c, int kind, int x, int y, int w, int h)
{
    if (ui_theme_active()->textbox != NULL) {
        u32 fill, edge, ink, shadow;

        ui_theme_active()->textbox(c, kind, x, y, w, h, &fill, &edge, &ink, &shadow);
        return;
    }
    if (kind == UI_TEXTBOX_SYSTEM) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 7, TB_SYS, TB_SEDGE, 255);
        strip(c, x, y, h, 7, TB_HL);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 7, TB_PAPER, TB_PEDGE, 255);
    }
}

int ui_textbox_band(void)
{
    const UiThemeOps *t = ui_theme_active();

    return t != NULL && t->message_band;
}

static int g_band_lift;
/* The box being drawn is a card in a corner (the money window), never a
 * band across the screen: a band lay over the words of whoever speaks. */
static int g_card;

void ui_textbox_band_lift(int rows)
{
    g_band_lift = rows > 0 ? rows : 0;
}

int ui_textbox_place(EidosUiCtx *c, int kind, int y, int h)
{
    int top;

    if (!ui_textbox_band() || kind == UI_TEXTBOX_BALLOON || g_card) {
        return y;
    }
    top = ui_hints_top();
    top = top >= 0 ? top - c->oy : c->canvas->h - c->safe_b - c->oy;
    return top - 6 - h - g_band_lift;
}

int ui_textbox_h(const void *bmpwin)
{
    WinBmp b;

    if (!win_bmp((const u8 *)bmpwin, &b) || b.ink < 0 || b.top >= b.bottom) {
        return 0;
    }
    return b.h + 10;
}

int ui_textbox_said(const void *bmpwin, int kind, struct UiSaid *o)
{
    static const u8 kind_of[3] = { UI_SAID_PLAIN, UI_SAID_PERSON, UI_SAID_SYSTEM };     /* by UI_TEXTBOX_* */
    WinBmp b;

    memset(o, 0, sizeof *o);
    o->who_x = o->who_y = UI_NO_VALUE;
    if (!win_bmp((const u8 *)bmpwin, &b) || b.ink < 0 || b.top >= b.bottom) {
        return 0;
    }
    o->text = ui_bmpwin_bmp(bmpwin);
    o->lines = b.h / 16;
    o->kind = kind_of[kind];
    o->more = more_arrow(&b);
    return 1;
}

static void textbox_draw(EidosUiCtx *c, int kind, int x, int y, int w, const void *bmpwin,
                         int tail_x, int tail_y, int tail_side)
{
    WinBmp b;
    int h, tx, ty, themed = 0;
    u32 fill, edge, ink, shadow;

    if (!win_bmp((const u8 *)bmpwin, &b) || b.ink < 0 || b.top >= b.bottom) {
        return;                         /* nothing printed in it yet        */
    }
    h = b.h + 10;
    y = ui_textbox_place(c, kind, y, h);
    if (kind == UI_TEXTBOX_SYSTEM) {
        fill = TB_SYS; edge = TB_SEDGE; ink = UI_WHITE; shadow = TB_SYSSH;
    } else {
        fill = TB_PAPER; edge = TB_PEDGE; ink = TB_INK; shadow = TB_INKSH;
    }
    if (ui_theme_active()->textbox != NULL) {
        themed = 1;
        ui_theme_active()->textbox(c, g_card ? kind : kind | 16, x, y, w, h, &fill, &edge, &ink, &shadow);
    } else {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 7, fill, edge, 255);
    }
    if (kind == UI_TEXTBOX_BALLOON && tail_x >= 0) {
        /* the tail over the box, so it opens the box's edge where it
         * leaves; none when the point it aims at is inside the box */
        float ax, ay, bx, by;

        if (tail_base(tail_side, x, y, w, h, &ax, &ay, &bx, &by)
            && !(tail_x >= x && tail_x < x + w && tail_y >= y && tail_y < y + h)) {
            u32 rim[TAIL_RIM + 1] = { edge, fill, fill };

            tail_rim(c, tail_side, x, y, w, h, (int)((ax + bx) * 0.5f), (int)((ay + by) * 0.5f), rim);
            tail(c, x, y, w, h, ax, ay, bx, by, (float)tail_x, (float)tail_y, rim);
        }
    }
    if (kind == UI_TEXTBOX_SYSTEM && !themed) {
        strip(c, x, y, h, 7, TB_HL);
    }
    tx = x + (kind == UI_TEXTBOX_SYSTEM ? 10 : 8);
    ty = y + 5;
    if (kind == UI_TEXTBOX_BALLOON) {
        /* the "more" arrow in the box's bottom right corner: in its own
         * place it stands over the root of the balloon's tail */
        int want = x + w - 8 - (KC_W - 1), has = tx + b.w - KC_W;

        draw_letters_at(c, &b, tx, ty, ink, shadow, want > has ? want - has : 0);
    } else {
        draw_letters(c, &b, tx, ty, ink, shadow);
    }
    ACC_HOOK(acc_drawn_bmp, c->ox + tx, c->oy + ty, ui_bmpwin_bmp(bmpwin));
}

void ui_textbox_draw(EidosUiCtx *c, int kind, int x, int y, int w, const void *bmpwin,
                     int tail_x, int tail_y)
{
    (void)tail_x;
    (void)tail_y;
    textbox_draw(c, kind, x, y, w, bmpwin, -1, -1, 0);
}

/* ------------------------------------------------------------------ */
/* The field's windows                                                 */
/* ------------------------------------------------------------------ */

typedef struct FieldWin {
    const u8 *bmpwin;
    int kind;
    const u8 *talkwin;      /* its TalkMsgWin (the tail's target), or NULL */
} FieldWin;

static int field_wins(void *fm, FieldWin *out, int max, u32 *hide, const void *skip)
{
    u8 *bg, *talk;
    int n = 0, i, j;
    u32 frame, sysf;

    *hide = 0;
    if (fm == NULL || ov021_FIELDMAP_GetMsgBg == NULL || (bg = (u8 *)ov021_FIELDMAP_GetMsgBg(fm)) == NULL) {
        return 0;
    }
    frame = rd16(bg, 0x002);
    sysf = rd16(bg, 0x004);
    talk = rdp(bg, 0x15C);
    if (talk != NULL) {
        int any_talk = 0;

        for (i = 0; i < 32 && n < max; i++) {
            const u8 *w = talk + 0x18 + 0x64 * i;
            u16 st = rd16(w, 0);
            const u8 *bw = rdp(w, 0x0C);

            if (st != 0 && st != 6) {
                any_talk = 1;
                if (bw != NULL && bw[2] < 4) {
                    *hide |= 1u << bw[2];
                }
            }
            if ((st == 3 || st == 4 || st == 5) && bw != NULL) {
                out[n].bmpwin = bw;
                out[n].kind = w[2] ? UI_TEXTBOX_NARRATION : UI_TEXTBOX_BALLOON;
                out[n].talkwin = w;
                n++;
            }
        }
        if (any_talk) {
            if (rd32(talk, 0x10) < 4) *hide |= 1u << rd32(talk, 0x10);
            if (frame < 4) *hide |= 1u << frame;
            if (sysf < 4) *hide |= 1u << sysf;
        }
    }
    if (bw_ui_field_wins != NULL) {
        const void *wins[16];
        int m = bw_ui_field_wins(wins, 16);

        for (i = 0; i < m && n < max; i++) {
            const u8 *bw = (const u8 *)wins[i];
            int dup = 0;

            if (bw == skip || (rd16(bw, 0) & 0x7FFFu) != 0x7FB2u) {
                continue;               /* the list's own, or not live      */
            }
            for (j = 0; j < n; j++) {
                dup |= out[j].bmpwin == bw;
            }
            if (dup) {
                continue;
            }
            out[n].bmpwin = bw;
            out[n].kind = bw[9] == 0xE ? UI_TEXTBOX_SYSTEM : UI_TEXTBOX_NARRATION;
            out[n].talkwin = NULL;
            n++;
        }
    }
    if (n > 0) {
        if (frame < 4) *hide |= 1u << frame;
        if (sysf < 4) *hide |= 1u << sysf;
        for (i = 0; i < n; i++) {
            if (out[i].bmpwin[2] < 4) *hide |= 1u << out[i].bmpwin[2];
        }
        if (talk != NULL && rd32(talk, 0x10) < 4) *hide |= 1u << rd32(talk, 0x10);
    }
    return n;
}

int ui_textbox_field_active(void *fm)
{
    FieldWin w[8];
    u32 hide;

    return field_wins(fm, w, 8, &hide, NULL) > 0;
}

int ui_textbox_field_kind(void *fm, const void *bmpwin)
{
    u8 *bg;

    if (fm == NULL || ov021_FIELDMAP_GetMsgBg == NULL || (bg = (u8 *)ov021_FIELDMAP_GetMsgBg(fm)) == NULL
        || bmpwin == NULL) {
        return UI_TEXTBOX_NARRATION;
    }
    return ((const u8 *)bmpwin)[9] == 0xE ? UI_TEXTBOX_SYSTEM : UI_TEXTBOX_NARRATION;
}

/* Boxes ui_textbox_field drew last time: a window the game keeps open with
 * nothing printed in it (it clears the text some frames before it closes
 * the window) draws no box. */
static int g_field_drawn;

int ui_textbox_field_drawn(void)
{
    return g_field_drawn;
}

/* The information window (the money a vending machine or a shop counter
 * shows: FIELDMAP_GetInfoWindow, a FieldMsgWin whose BmpWin is at +0x00). */
static const u8 *info_window(void *fm)
{
    const u8 *iw = ov021_FIELDMAP_GetInfoWindow != NULL ? (const u8 *)ov021_FIELDMAP_GetInfoWindow(fm) : NULL;

    return iw != NULL ? rdp(iw, 0) : NULL;
}

u32 ui_textbox_field_said(void *fm, float ox, float oy, float s, const void *skip, struct UiSaid *said, int max, int *n,
                          const void **money)
{
    static const u8 kind_of[3] = { UI_SAID_PLAIN, UI_SAID_PERSON, UI_SAID_SYSTEM };     /* by UI_TEXTBOX_* */
    FieldWin w[8];
    u32 hide;
    const int all = field_wins(fm, w, 8, &hide, skip);
    const u8 *info = info_window(fm);
    int i;

    *n = 0;
    *money = NULL;
    g_field_drawn = 0;
    for (i = 0; i < all; i++) {
        WinBmp b;
        UiSaid *o;
        int px, py, side;

        if (!win_bmp(w[i].bmpwin, &b) || b.ink < 0 || b.top >= b.bottom) {
            continue;                       /* nothing printed in it yet */
        }
        g_field_drawn++;
        if (w[i].bmpwin == info) {
            *money = ui_bmpwin_bmp(w[i].bmpwin);
            continue;
        }
        if (*n == max) {
            memmove(said, said + 1, (size_t)(max - 1) * sizeof *said);
            (*n)--;
        }
        o = &said[(*n)++];
        o->text = ui_bmpwin_bmp(w[i].bmpwin);
        o->lines = b.h / 16;
        o->kind = kind_of[w[i].kind];
        o->more = more_arrow(&b);
        o->who_x = o->who_y = UI_NO_VALUE;
        if (w[i].kind == UI_TEXTBOX_BALLOON && w[i].talkwin != NULL && bw_ui_talk_target_get != NULL
            && bw_ui_talk_target_get(w[i].talkwin, &px, &py, &side)) {
            o->who_x = (int)(ox + (float)px * s);
            o->who_y = (int)(oy + (float)py * s);
        }
    }
    return hide;
}

u32 ui_textbox_field(EidosUiCtx *c, void *fm, float ox, float oy, float s, const void *skip)
{
    FieldWin w[8];
    u32 hide;
    int n = field_wins(fm, w, 8, &hide, skip), i;
    int cw = c->canvas->w, ch = c->canvas->h;
    const u8 *info = info_window(fm);       /* a card at the top right, the way the bar shows status */

    g_field_drawn = 0;

    for (i = 0; i < n; i++) {
        const u8 *bw = w[i].bmpwin;
        int gx = (int)(ox + (float)((bw[3] - 1) * 8) * s);
        int gy = (int)(oy + (float)((bw[4] - 1) * 8) * s);
        int gw = (int)((float)((bw[5] + 2) * 8) * s);
        int bwid = bw[5] * 8 + 16;
        int x, y, tx = -1, ty = -1, side = 0;

        /* the game's place, the box as wide as the game's (not less than
         * its letters need), kept on the screen */
        if (bwid < gw) bwid = gw;
        x = gx + (gw - bwid) / 2;
        y = gy;
        if (x + bwid > cw - 4) x = cw - 4 - bwid;
        if (x < 4) x = 4;
        if (bwid > cw - 8) {
            /* about as wide as the canvas (the DS's 256 columns fill a 4:3
             * or a 5:4 window): no room for the margins, and the left one
             * pushed the box's right end off the window */
            x = (cw - bwid) / 2;
        }
        if (y + bw[6] * 8 + 10 > ch - 4) y = ch - 4 - (bw[6] * 8 + 10);
        if (y < 4) y = 4;
        if (bw == info) {
            x = cw - 4 - bwid;
            y = 4;
        }
        if (w[i].kind == UI_TEXTBOX_BALLOON && bw_ui_talk_target_get != NULL) {
            int px, py;

            if (w[i].talkwin != NULL && bw_ui_talk_target_get(w[i].talkwin, &px, &py, &side)) {
                tx = (int)(ox + (float)px * s);
                ty = (int)(oy + (float)py * s);
            }
        }
        g_card = bw == info;
        textbox_draw(c, w[i].kind, x, y, bwid, bw, tx, ty, side);
        g_card = 0;
        {
            WinBmp b;

            if (win_bmp(bw, &b) && b.ink >= 0 && b.top < b.bottom) {
                g_field_drawn++;            /* textbox_draw's own test */
            }
        }
    }
    return hide;
}
