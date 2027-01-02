/*
 * engine/ui/kit.c -- the interface kit: the pieces, drawn into the canvas.
 *
 * What this file is
 * -----------------
 *
 * The one-screen layout redraws, with new shapes, what the second screen
 * held (docs/ui-kit.md).  Every piece is code: it draws from a few
 * primitives at the DS pixel size into the canvas (engine/ui/ui.h), in the
 * colours Black and White draw, with the game's own font (assets.c) and
 * icons (assets_icons.c).  Nothing here is shipped as an image.  The shapes
 * and sizes follow the design prototype piece by piece.
 *
 * The canvas
 * ----------
 *
 * The canvas is straight (not premultiplied) RGBA.  Drawing blends source
 * over the pixel already there, so a translucent panel shows what is under
 * it, and an opaque one replaces it.  A piece that is built from several
 * layers (a panel is an outline, an edge and a fill) decides each pixel's
 * single colour first and blends once, so a translucent piece is uniformly
 * translucent and its layers do not show through each other.
 *
 * Panels
 * ------
 *
 * A panel is three nested shapes, each one pixel inside the last: a black
 * outline, an edge colour, the fill.  A shape is the box with some corners
 * cut at 45 degrees; the cut of the shape at inset i is `corner - i/2` so
 * the three diagonals stay parallel.  A pixel at (dx, dy) from a cut
 * corner is inside when dx + dy >= cut.
 *
 * Text
 * ----
 *
 * ui_text draws the game's font: glyph value 1 in the letter colour, 2 in
 * the shadow colour.  The caps of each font sit at fixed rows inside its
 * cell (first inked row and cap height below); ui_text_y(h, font) is the y
 * that puts the capitals in the middle of a box of height h, so every row
 * and button centres its label the same way.  Every row that holds an
 * icon is made at least icon height + 6 tall, and its text is centred in
 * that height.
 *
 * The context
 * -----------
 *
 * A piece is drawn at (x, y) in the context's current origin.  ui_push
 * moves the origin; the clip is in canvas pixels.
 */

#include <stddef.h>
#include <stdlib.h>
#include <stdio.h>
#include <ctype.h>
#include <string.h>

#include "ui_lang.h"

#include "assets.h"
#include "kit.h"
#include "theme.h"
#include "padglyph.h"
#include "type_icons.h"

/* ------------------------------------------------------------------ */
/* Themes                                                              */
/* ------------------------------------------------------------------ */

/* accent, accent2, fill, edge */
const UiTheme UI_THEME_MENU    = { UI_CYAN,   UI_CYAN2, UI_BODY,  UI_EDGE };
const UiTheme UI_THEME_PARTY   = { UI_SKY,    UI_NAVY2, UI_NAVY,  0x084A73u };
const UiTheme UI_THEME_BAG     = { UI_WHITE,  UI_PINK2, 0x3C0A1Au, UI_RED };
const UiTheme UI_THEME_DEX     = { UI_LIME,   0x285014u, UI_BODY2, UI_EDGE };
const UiTheme UI_THEME_CARD    = { UI_CARD,   UI_CARD_D, 0x08201Cu, UI_CARD_D };
const UiTheme UI_THEME_BATTLE  = { UI_CURSOR, UI_RED2,  UI_BODY,  UI_EDGE };
const UiTheme UI_THEME_OPTIONS = { UI_CYAN,   UI_CYAN2, UI_BODY2, UI_EDGE };

#define SHADOW_DARK   0x313131u     /* text shadow on plates               */
#define SHADOW_SEL    0x003C50u     /* text shadow on a selected cyan row  */

/* ------------------------------------------------------------------ */
/* The context and the primitives                                      */
/* ------------------------------------------------------------------ */

static int list_begin(EidosUiCanvas *canvas);

void ui_begin(EidosUiCtx *c, EidosUiCanvas *canvas, int w, int h, int k)
{
    ui_begin_fine(c, canvas, w, h, k, 1);
}

void ui_begin_fine(EidosUiCtx *c, EidosUiCanvas *canvas, int w, int h, int k, int sub)
{
    size_t need;

    if (ui_theme_active() != NULL && ui_theme_active()->frame_begin != NULL) {
        ui_theme_active()->frame_begin();
    }

    if (w < 1) {
        w = 1;
    }
    if (h < 1) {
        h = 1;
    }
    if (sub < 1) {
        sub = 1;
    }
    c->side = 0;
    need = (size_t)w * (size_t)h * 4 * (size_t)sub * (size_t)sub;
    if (canvas->rgba == NULL || canvas->w != w || canvas->h != h || ui_canvas_sub(canvas) != sub) {
        u8 *p = (u8 *)realloc(canvas->rgba, need);
        if (p == NULL) {
            /* Out of memory: keep the old picture's size and draw nothing. */
            c->canvas = canvas;
            c->ox = c->oy = 0;
            c->clip.x = c->clip.y = c->clip.w = c->clip.h = 0;
            return;
        }
        canvas->rgba = p;
        canvas->w = w;
        canvas->h = h;
        canvas->sub = sub;
    }
    canvas->k = k;
    if (!list_begin(canvas)) {          /* (else ui_paint empties what it draws again) */
        memset(canvas->rgba, 0, need);
    }
    canvas->generation++;
    c->canvas = canvas;
    c->ox = 0;
    c->oy = 0;
    c->clip.x = 0;
    c->clip.y = 0;
    c->clip.w = w;
    c->clip.h = h;
}

void ui_push(EidosUiCtx *c, int dx, int dy, EidosUiRect *saved_clip)
{
    if (saved_clip != NULL) {
        *saved_clip = c->clip;
    }
    c->ox += dx;
    c->oy += dy;
}

void ui_pop(EidosUiCtx *c, int dx, int dy, const EidosUiRect *saved_clip)
{
    c->ox -= dx;
    c->oy -= dy;
    if (saved_clip != NULL) {
        c->clip = *saved_clip;
    }
}

void ui_clip(EidosUiCtx *c, int x, int y, int w, int h)
{
    int x0 = c->ox + x, y0 = c->oy + y, x1 = x0 + w, y1 = y0 + h;
    int cx1 = c->clip.x + c->clip.w, cy1 = c->clip.y + c->clip.h;

    if (x0 < c->clip.x) {
        x0 = c->clip.x;
    }
    if (y0 < c->clip.y) {
        y0 = c->clip.y;
    }
    if (x1 > cx1) {
        x1 = cx1;
    }
    if (y1 > cy1) {
        y1 = cy1;
    }
    c->clip.x = x0;
    c->clip.y = y0;
    c->clip.w = x1 > x0 ? x1 - x0 : 0;
    c->clip.h = y1 > y0 ? y1 - y0 : 0;
}

/* 2^40 / (oa * 255) rounded up, for an output alpha oa of 1 to 255: with it
 * (x * k) >> 40 is x / (oa * 255) exactly for every x below 2^24, and the
 * blend's numerators are below that (at most 255 * (65025 + 127) + 32512).
 * Checked for every x and every oa. */
static unsigned long long g_blend_recip[256];

static void blend_recip_init(void)
{
    unsigned oa;

    for (oa = 1; oa < 256u; oa++) {
        unsigned den = oa * 255u;

        g_blend_recip[oa] = ((1ull << 40) + den - 1u) / den;
    }
}

/* Blend one colour over `n` canvas pixels in a row at `d` (straight alpha). */
static void blend_run(u8 *d, int n, u32 rgb, int a)
{
    int sr = (int)((rgb >> 16) & 255), sg = (int)((rgb >> 8) & 255), sb = (int)(rgb & 255);
    int ia = 255 - a, ws = a * 255;     /* source weight (x255)        */
    u8 *end = d + (size_t)(n > 0 ? n : 0) * 4u;

    if (a <= 0) {
        return;
    }
    if (a >= 255) {
        const u32 v = (u32)sr | ((u32)sg << 8) | ((u32)sb << 16) | 0xFF000000u;

        for (; d < end; d += 4) {
            memcpy(d, &v, 4);
        }
        return;
    }
    if (g_blend_recip[1] == 0) {
        blend_recip_init();
    }
    {
        /* A panel lies over pixels that are mostly alike, so a pixel with the
         * value of the one before it takes its result.  (A pixel is read as
         * one number, red in its low byte: every system the port runs on is
         * little-endian.)  An opaque one is worked out two channels at a
         * time, 16 bits each: (s * a + d * (255 - a) + 127) / 255, where the
         * division is exact as two shifts for values under 65536. */
        const u32 k_rb = (((u32)sr | ((u32)sb << 16)) * (u32)a) + 0x007F007Fu;
        const u32 k_g = (u32)sg * (u32)a + 127u;
        u32 last = 0, out = 0;
        int have = 0;

        for (; d < end; d += 4) {
            u32 v;

            if (have) {
                /* (two dots at once while both are the last one) */
                const unsigned long long pair = ((unsigned long long)last << 32) | last;
                const unsigned long long done = ((unsigned long long)out << 32) | out;
                unsigned long long two;

                while (end - d >= 8) {
                    memcpy(&two, d, 8);
                    if (two != pair) {
                        break;
                    }
                    memcpy(d, &done, 8);
                    d += 8;
                }
                if (d >= end) {
                    break;
                }
            }
            memcpy(&v, d, 4);
            if (!have || v != last) {
                last = v;
                have = 1;
                if (v >= 0xFF000000u) {
                    u32 t = (v & 0x00FF00FFu) * (u32)ia + k_rb;
                    u32 g = ((v >> 8) & 255u) * (u32)ia + k_g;

                    t = ((t + 0x00010001u + ((t >> 8) & 0x00FF00FFu)) >> 8) & 0x00FF00FFu;
                    g = (g + 1u + (g >> 8)) & 0xFF00u;
                    out = t | g | 0xFF000000u;
                } else if (v < 0x01000000u) {
                    out = (u32)sr | ((u32)sg << 8) | ((u32)sb << 16) | ((u32)a << 24);
                } else {
                    int da = (int)(v >> 24);
                    int oa = a + (da * ia + 127) / 255;
                    int wd = da * ia;                  /* destination weight (x255)   */
                    int den = oa * 255;
                    unsigned long long k = g_blend_recip[oa];   /* x / den as (x * k) >> 40 */
                    u32 r2 = (u32)(((unsigned long long)(unsigned)(sr * ws + (int)(v & 255u) * wd + den / 2) * k) >> 40);
                    u32 g2 = (u32)(((unsigned long long)(unsigned)(sg * ws + (int)((v >> 8) & 255u) * wd + den / 2) * k) >> 40);
                    u32 b2 = (u32)(((unsigned long long)(unsigned)(sb * ws + (int)((v >> 16) & 255u) * wd + den / 2) * k) >> 40);

                    out = (r2 & 255u) | ((g2 & 255u) << 8) | ((b2 & 255u) << 16) | ((u32)oa << 24);
                }
            }
            memcpy(d, &out, 4);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The picture as a list                                               */
/* ------------------------------------------------------------------ */

/*
 * The interface draws its whole picture again for every frame, and most of
 * it is what it was.  With the list on, the primitives note what they would
 * draw; at the frame's end (ui_paint) each square of 16 x 16 dots has a
 * 64-bit number made from everything noted that touches it, and only the
 * squares whose number changed are emptied and drawn again.
 *
 * EIDOS_UI_LIST=1 on, 0 off (drawn at once), "check": drawn at once and from
 * the list too, in a canvas of its own, and the two compared.  On for the
 * Vita, where the drawing is what a frame waits for.
 */
enum { OP_FILL, OP_PANEL, OP_IMAGE, OP_TEXT, OP_DOTS };
enum { SQ = 16, SQ_COLS = 64, SQ_ROWS = 40 };

typedef struct UiCmd {
    short cx0, cy0, cx1, cy1;       /* the clip, inside the canvas          */
    short bx0, by0, bx1, by1;       /* what it touches of it                */
    int op, x, y;                   /* its place, the origin added          */
    int w, h, p[8];
    u32 size, data;                 /* its bytes in l_data (`data` last: a place, not content) */
} UiCmd;

typedef struct SqNum { u32 a, b; } SqNum;

static UiCmd *l_cmd;
static u32 l_n, l_cap;
static u8 *l_data;
static u32 l_size, l_dcap;
static EidosUiCanvas *l_cv;         /* the canvas that is kept as a list (ui_list_canvas) */
static int l_on;                    /* what is drawn on it now is noted     */
static int l_bad;                   /* out of memory: this one is not whole */
int ui_list_mode = -1;              /* 0 off, 1 on, 2 check (-1: by the switch) */
static int l_foreign = 1;           /* the canvas holds something else than the list painted */
static const u8 *l_px;              /* the canvas l_sq's `old` is about     */
static int l_w, l_h;
/* A number for each square, of this frame's list and of the one painted, and the squares to paint (taken once, list_begin). */
typedef struct SqTables {
    SqNum now[SQ_ROWS][SQ_COLS], old[SQ_ROWS][SQ_COLS];
    u8 dirty[SQ_ROWS][SQ_COLS];
} SqTables;
static SqTables *l_sq;
static EidosUiCanvas l_own;         /* check: what the list paints,         */
static int l_own_whole = 1;         /* ... all of it next time              */

static void fill_now(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a);
static void image_now(EidosUiCtx *c, int x, int y, const UiImage *im, int k);
static void text_now(EidosUiCtx *c, int x, int y, const char *s, u32 color, s32 shadow, int font, int k);
static void panel_now(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner, u32 fill, u32 edge, int a,
                      u32 split_rgb, int split_x, u32 ink);

/* Whether what is drawn on c's canvas is noted.  Drawn on it at any other
 * time, it is no longer what the list painted. */
static int noted(const EidosUiCtx *c)
{
    if (c->canvas != l_cv || l_cv == NULL) {
        return 0;
    }
    if (!l_on) {
        l_foreign = 1;
    }
    return l_on;
}

/* ... and drawn at once all the same (check). */
#define ALSO_DRAWN (ui_list_mode == 2)

/*
 * The small fills that follow one another, one note for all of them: an icon
 * or a button drawn dot by dot is a hundred.  Two words each: its place and
 * size, clipped already; its colour and alpha.
 */
enum { DOT_MAX = 256, DOT_SIDE = 32, DOTS_SIDE = 40 };
static u32 d_buf[DOT_MAX * 2];
static u32 d_n;
static int d_x0, d_y0, d_x1, d_y1;

static UiCmd *list_cmd(void)
{
    if (l_n == l_cap) {
        u32 cap = l_cap != 0u ? l_cap * 2u : 2048u;
        UiCmd *g = (UiCmd *)realloc(l_cmd, cap * sizeof *g);

        if (g == NULL) {
            l_bad = 1;
            return NULL;
        }
        l_cmd = g;
        l_cap = cap;
    }
    memset(&l_cmd[l_n], 0, sizeof l_cmd[l_n]);
    return &l_cmd[l_n++];
}

/* Room for a note's bytes; NULL (and the note taken back) when there is none. */
static u8 *list_room(UiCmd *m, u32 n)
{
    u32 at = (l_size + 7u) & ~7u;

    if (at + n + 8u > l_dcap) {
        u32 cap = (at + n + 8u) * 2u + 65536u;
        u8 *g = (u8 *)realloc(l_data, cap);

        if (g == NULL) {
            l_bad = 1;
            l_n--;
            return NULL;
        }
        l_data = g;
        l_dcap = cap;
    }
    m->data = at;
    m->size = n;
    l_size = at + n;
    memset(l_data + at + (n & ~3u), 0, 4);      /* (the last word's spare bytes) */
    return l_data + at;
}

static void num_words(SqNum *h, const void *words, size_t n)
{
    const u8 *w = (const u8 *)words;
    u32 a = h->a, b = h->b, v;

    for (; n != 0; n--, w += 4) {
        memcpy(&v, w, 4);
        a = (a ^ v) * 0x9E3779B1u;
        a ^= a >> 15;
        b = (b + v) * 0x85EBCA77u;
        b ^= b >> 13;
    }
    h->a = a;
    h->b = b;
}

/* The note is whole: the squares it touches take its number. */
static void list_end(const UiCmd *m)
{
    SqNum h = { 0x811C9DC5u, 0x2545F491u };
    SqTables *t = l_sq;
    int r, q, c0 = m->bx0 / SQ, c1 = (m->bx1 - 1) / SQ, r0 = m->by0 / SQ, r1 = (m->by1 - 1) / SQ;

    num_words(&h, m, offsetof(UiCmd, data) / 4u);
    num_words(&h, l_data + m->data, (m->size + 3u) / 4u);
    for (r = r0; r <= r1; r++) {
        for (q = c0; q <= c1; q++) {
            num_words(&t->now[r][q], &h.a, 1);
            num_words(&t->now[r][q], &h.b, 1);
        }
    }
}

static void dots_flush(void)
{
    const u32 n = d_n;
    UiCmd *m;
    u8 *to;

    d_n = 0;
    if (n == 0u || (m = list_cmd()) == NULL || (to = list_room(m, n * 8u)) == NULL) {
        return;
    }
    memcpy(to, d_buf, n * 8u);
    m->op = OP_DOTS;
    m->w = (int)n;
    m->cx0 = m->bx0 = (short)d_x0;
    m->cy0 = m->by0 = (short)d_y0;
    m->cx1 = m->bx1 = (short)d_x1;
    m->cy1 = m->by1 = (short)d_y1;
    list_end(m);
}

/* A new note at (x, y) of what touches (x0, y0) to (x1, y1), the origin not
 * added; NULL when that is all clipped away. */
static UiCmd *list_new(const EidosUiCtx *c, int op, int x, int y, int x0, int y0, int x1, int y1)
{
    int cx0 = c->clip.x > 0 ? c->clip.x : 0, cy0 = c->clip.y > 0 ? c->clip.y : 0;
    int cx1 = c->clip.x + c->clip.w, cy1 = c->clip.y + c->clip.h;
    UiCmd *m;

    if (cx1 > c->canvas->w) cx1 = c->canvas->w;
    if (cy1 > c->canvas->h) cy1 = c->canvas->h;
    x0 += c->ox;
    x1 += c->ox;
    y0 += c->oy;
    y1 += c->oy;
    if (x0 < cx0) x0 = cx0;
    if (y0 < cy0) y0 = cy0;
    if (x1 > cx1) x1 = cx1;
    if (y1 > cy1) y1 = cy1;
    if (x0 >= x1 || y0 >= y1) {
        return NULL;
    }
    dots_flush();
    if ((m = list_cmd()) == NULL) {
        return NULL;
    }
    m->cx0 = (short)cx0;
    m->cy0 = (short)cy0;
    m->cx1 = (short)cx1;
    m->cy1 = (short)cy1;
    m->bx0 = (short)x0;
    m->by0 = (short)y0;
    m->bx1 = (short)x1;
    m->by1 = (short)y1;
    m->op = op;
    m->x = c->ox + x;
    m->y = c->oy + y;
    return m;
}

static void list_fill(const EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a)
{
    UiCmd *m;

    if (a <= 0 || w <= 0 || h <= 0) {
        return;
    }
    rgb &= 0xFFFFFFu;
    a = a > 255 ? 255 : a;
    if (w <= DOT_SIDE && h <= DOT_SIDE) {
        int x0 = c->ox + x, y0 = c->oy + y, x1 = x0 + w, y1 = y0 + h, ux0, uy0, ux1, uy1;

        if (x0 < c->clip.x) x0 = c->clip.x;
        if (y0 < c->clip.y) y0 = c->clip.y;
        if (x1 > c->clip.x + c->clip.w) x1 = c->clip.x + c->clip.w;
        if (y1 > c->clip.y + c->clip.h) y1 = c->clip.y + c->clip.h;
        if (x0 < 0) x0 = 0;
        if (y0 < 0) y0 = 0;
        if (x1 > l_w) x1 = l_w;
        if (y1 > l_h) y1 = l_h;
        if (x0 >= x1 || y0 >= y1) {
            return;
        }
        rgb |= (u32)a << 24;
        if (d_n != 0u) {
            u32 *last = &d_buf[d_n * 2u - 2u];

            /* (the dot after the last one, the same colour: the last one longer) */
            if (last[1] == rgb && x0 == (int)(last[0] & 1023u) + (int)(last[0] >> 20 & 63u)
                && y0 == (int)(last[0] >> 10 & 1023u) && y1 - y0 == (int)(last[0] >> 26) && x1 - d_x0 <= DOTS_SIDE
                && (last[0] >> 20 & 63u) + (u32)(x1 - x0) < 64u) {
                last[0] += (u32)(x1 - x0) << 20;
                d_x1 = x1 > d_x1 ? x1 : d_x1;
                return;
            }
        }
        ux0 = d_n != 0u && d_x0 < x0 ? d_x0 : x0;
        uy0 = d_n != 0u && d_y0 < y0 ? d_y0 : y0;
        ux1 = d_n != 0u && d_x1 > x1 ? d_x1 : x1;
        uy1 = d_n != 0u && d_y1 > y1 ? d_y1 : y1;
        if (d_n == DOT_MAX || ux1 - ux0 > DOTS_SIDE || uy1 - uy0 > DOTS_SIDE) {
            dots_flush();
            ux0 = x0;
            uy0 = y0;
            ux1 = x1;
            uy1 = y1;
        }
        d_x0 = ux0;
        d_y0 = uy0;
        d_x1 = ux1;
        d_y1 = uy1;
        d_buf[d_n * 2u] = (u32)x0 | (u32)y0 << 10 | (u32)(x1 - x0) << 20 | (u32)(y1 - y0) << 26;
        d_buf[d_n * 2u + 1u] = rgb;
        d_n++;
        return;
    }
    if ((m = list_new(c, OP_FILL, x, y, x, y, x + w, y + h)) == NULL) {
        return;
    }
    m->w = w;
    m->h = h;
    m->p[0] = (int)rgb;
    m->p[1] = a;
    list_end(m);
}

/* Room for a picture of w x h to fill in; list_end when it is. */
static UiCmd *list_image(const EidosUiCtx *c, int x, int y, int w, int h, int k, u8 **px)
{
    UiCmd *m = w > 0 && h > 0 ? list_new(c, OP_IMAGE, x, y, x, y, x + w * k, y + h * k) : NULL;

    if (m == NULL || (*px = list_room(m, (u32)w * (u32)h * 4u)) == NULL) {
        return NULL;
    }
    m->w = w;
    m->h = h;
    m->p[0] = k;
    return m;
}

/* What of the list touches (x0, y0) to (x1, y1), drawn there on `cv`, from note `from` on. */
static void list_draw(EidosUiCanvas *cv, u32 from, int x0, int y0, int x1, int y1)
{
    EidosUiCtx c;
    u32 i;

    memset(&c, 0, sizeof c);
    c.canvas = cv;
    for (i = from; i < l_n; i++) {
        const UiCmd *m = &l_cmd[i];
        int cx0, cy0, cx1, cy1;

        if (m->bx0 >= x1 || m->bx1 <= x0 || m->by0 >= y1 || m->by1 <= y0) {
            continue;
        }
        cx0 = m->cx0 > x0 ? m->cx0 : x0;
        cy0 = m->cy0 > y0 ? m->cy0 : y0;
        cx1 = m->cx1 < x1 ? m->cx1 : x1;
        cy1 = m->cy1 < y1 ? m->cy1 : y1;
        c.clip.x = cx0;
        c.clip.y = cy0;
        c.clip.w = cx1 - cx0;
        c.clip.h = cy1 - cy0;
        switch (m->op) {
        case OP_FILL:
            fill_now(&c, m->x, m->y, m->w, m->h, (u32)m->p[0], m->p[1]);
            break;
        case OP_PANEL:
            panel_now(&c, m->x, m->y, m->w, m->h, m->p[0], m->p[1], (u32)m->p[2], (u32)m->p[3], m->p[4], (u32)m->p[5],
                      m->p[6], (u32)m->p[7]);
            break;
        case OP_DOTS: {
            const u32 *d = (const u32 *)(const void *)(l_data + m->data), *e = d + (size_t)m->w * 2u;

            for (; d < e; d += 2) {
                fill_now(&c, (int)(d[0] & 1023u), (int)(d[0] >> 10 & 1023u), (int)(d[0] >> 20 & 63u), (int)(d[0] >> 26),
                         d[1] & 0xFFFFFFu, (int)(d[1] >> 24));
            }
            break;
        }
        case OP_IMAGE: {
            UiImage im;

            memset(&im, 0, sizeof im);
            im.w = m->w;
            im.h = m->h;
            im.rgba = l_data + m->data;
            if (m->p[1] != 0) {
                memcpy(&im.rgba, &m->p[2], sizeof im.rgba);
            }
            image_now(&c, m->x, m->y, &im, m->p[0]);
            break;
        }
        default:
            text_now(&c, m->x, m->y, (const char *)(l_data + m->data), (u32)m->p[0], (s32)m->p[1], m->p[2], m->p[3]);
            break;
        }
    }
}

/* What is drawn so far at a dot of the canvas: noted, not there yet. */
static void list_dot(int x, int y, u8 px[4])
{
    EidosUiCanvas *to = ALSO_DRAWN ? &l_own : l_cv;
    u8 *d = to->rgba + ((size_t)y * (size_t)l_w + (size_t)x) * 4u, kept[4];
    u32 i;

    dots_flush();
    i = l_n;
    while (i > 0u) {
        const UiCmd *m = &l_cmd[--i];

        if (m->op == OP_FILL && m->p[1] >= 255 && x >= m->bx0 && x < m->bx1 && y >= m->by0 && y < m->by1) {
            break;                  /* nothing under it shows */
        }
    }
    memcpy(kept, d, 4);
    memset(d, 0, 4);
    list_draw(to, i, x, y, x + 1, y + 1);
    memcpy(px, d, 4);
    memcpy(d, kept, 4);
}

int ui_listed(const EidosUiCtx *c)
{
    return l_on && c->canvas == l_cv;
}

void ui_list_canvas(EidosUiCanvas *canvas)
{
    l_cv = canvas;
}

/* A frame's start on its canvas: 1 when it is noted (the canvas keeps the last picture until ui_paint). */
static int list_begin(EidosUiCanvas *canvas)
{
    if (canvas != l_cv || l_cv == NULL) {
        return 0;
    }
    if (ui_list_mode < 0) {
        const char *e = getenv("EIDOS_UI_LIST");

#if defined(__vita__)
        ui_list_mode = 1;
#else
        ui_list_mode = 0;
#endif
        if (e != NULL && e[0] != '\0') {
            ui_list_mode = strcmp(e, "check") == 0 ? 2 : e[0] != '0';
        }
    }
    if (ui_list_mode != 0 && l_sq == NULL && (l_sq = (SqTables *)calloc(1, sizeof *l_sq)) == NULL) {
        ui_list_mode = 0;           /* no memory for it: the whole canvas is painted, as elsewhere */
    }
    l_on = ui_list_mode != 0 && ui_canvas_sub(canvas) == 1 && canvas->w <= SQ * SQ_COLS && canvas->h <= SQ * SQ_ROWS;
    l_bad = 0;
    l_n = l_size = d_n = 0;
    if (l_on) {
        memset(l_sq->now, 0, sizeof l_sq->now);
    }
    if (l_px != canvas->rgba || l_w != canvas->w || l_h != canvas->h) {
        l_px = canvas->rgba;
        l_w = canvas->w;
        l_h = canvas->h;
        l_foreign = 1;
        if (ALSO_DRAWN) {
            free(l_own.rgba);
            l_own = *canvas;
            l_own.rgba = (u8 *)calloc((size_t)l_w * (size_t)l_h, 4);
            l_own_whole = 1;
        }
    }
    if (l_on && ALSO_DRAWN && l_own.rgba == NULL) {
        l_on = 0;
    }
    if (!l_on) {
        l_foreign = l_own_whole = 1;
    }
    return l_on && !ALSO_DRAWN;
}

static void list_check(void)
{
    static unsigned long frames, bad;
    int x, y;

    frames++;
    if (memcmp(l_own.rgba, l_cv->rgba, (size_t)l_w * (size_t)l_h * 4u) != 0) {
        for (y = 0; y < l_h; y++) {
            for (x = 0; x < l_w; x++) {
                const u8 *p = l_own.rgba + ((size_t)y * (size_t)l_w + (size_t)x) * 4u;
                const u8 *q = l_cv->rgba + ((size_t)y * (size_t)l_w + (size_t)x) * 4u;

                if (memcmp(p, q, 4) != 0) {
                    if (bad++ < 40u) {
                        fprintf(stderr, "eidos: ui list: picture %lu differs, first at %d %d: %02x%02x%02x%02x, want %02x%02x%02x%02x\n",
                                frames, x, y, p[0], p[1], p[2], p[3], q[0], q[1], q[2], q[3]);
                    }
                    memcpy(l_own.rgba, l_cv->rgba, (size_t)l_w * (size_t)l_h * 4u);
                    return;
                }
            }
        }
    }
    if (frames % 600u == 0u) {
        fprintf(stderr, "eidos: ui list: %lu pictures compared, %lu differ\n", frames, bad);
    }
}

int ui_paint(int *y0, int *y1)
{
    SqTables *t = l_sq;
    u8 (*dirty)[SQ_COLS];
    EidosUiCanvas *to = ALSO_DRAWN ? &l_own : l_cv;
    int cols, rows, r, q, whole;

    *y0 = *y1 = 0;
    if (!l_on) {
        l_foreign = 1;
        return 0;
    }
    dots_flush();
    l_on = 0;
    dirty = t->dirty;
    cols = 1 + (l_w - 1) / SQ;
    rows = 1 + (l_h - 1) / SQ;
    /* (check: its canvas holds what the list painted, whatever went on in the other) */
    whole = ALSO_DRAWN ? l_own_whole : l_foreign;
    l_own_whole = 0;
    *y0 = l_h;
    for (r = 0; r < rows; r++) {
        for (q = 0; q < cols; q++) {
            dirty[r][q] = whole || t->now[r][q].a != t->old[r][q].a || t->now[r][q].b != t->old[r][q].b;
        }
    }
    for (r = 0; r < rows; r++) {
        for (q = 0; q < cols; q++) {
            int q1, r1, i, j, x0, x1, yy0, yy1;

            if (!dirty[r][q]) {
                continue;
            }
            for (q1 = q; q1 < cols && dirty[r][q1]; q1++) {
            }
            for (r1 = r + 1; r1 < rows; r1++) {
                for (i = q; i < q1 && dirty[r1][i]; i++) {
                }
                if (i < q1) {
                    break;
                }
            }
            for (j = r; j < r1; j++) {
                memset(&dirty[j][q], 0, (size_t)(q1 - q));
            }
            x0 = q * SQ;
            x1 = q1 * SQ < l_w ? q1 * SQ : l_w;
            yy0 = r * SQ;
            yy1 = r1 * SQ < l_h ? r1 * SQ : l_h;
            for (j = yy0; j < yy1; j++) {
                memset(to->rgba + ((size_t)j * (size_t)l_w + (size_t)x0) * 4u, 0, (size_t)(x1 - x0) * 4u);
            }
            list_draw(to, 0u, x0, yy0, x1, yy1);
            *y0 = yy0 < *y0 ? yy0 : *y0;
            *y1 = yy1 > *y1 ? yy1 : *y1;
        }
    }
    memcpy(t->old, t->now, sizeof t->old);
    l_foreign = l_bad;
    if (ALSO_DRAWN) {
        l_own_whole = l_bad;
        if (!l_bad) {
            list_check();
        }
        l_foreign = 1;
        return 0;                   /* (the canvas was drawn as without the list) */
    }
    return !whole && !l_bad;
}

void ui_paint_touch(const EidosUiCanvas *canvas)
{
    int a, b;

    if (canvas != l_cv || l_cv == NULL) {
        return;
    }
    if (l_on) {
        (void)ui_paint(&a, &b);
    }
    l_foreign = 1;
}

void ui_dot(const EidosUiCtx *c, int x, int y, u8 px[4])
{
    if (l_on && c->canvas == l_cv && !ALSO_DRAWN) {
        list_dot(x, y, px);
        return;
    }
    memcpy(px, ui_canvas_at(c->canvas, x, y), 4);
    if (l_on && c->canvas == l_cv) {
        u8 own[4];

        list_dot(x, y, own);
        if (memcmp(own, px, 4) != 0) {
            fprintf(stderr, "eidos: ui list: the dot at %d %d differs\n", x, y);
        }
    }
}

void ui_blend_run(u8 *d, int n, u32 rgb, int a)
{
    blend_run(d, n, rgb, a);
}

/* Blend one colour over `n` canvas pixels in a row from (px, py). */
static void blend_dots(EidosUiCanvas *cv, int px, int py, int n, u32 rgb, int a)
{
    const int s = ui_canvas_sub(cv);
    u8 *d = ui_canvas_at(cv, px, py);
    int i;

    for (i = 0; i < s; i++, d += (size_t)cv->w * (size_t)s * 4u) {
        blend_run(d, n * s, rgb, a);
    }
}

/* One pixel at (x, y) in the current origin, clipped. */
static void put_now(EidosUiCtx *c, int x, int y, u32 rgb, int a)
{
    int px = c->ox + x, py = c->oy + y;

    if (px < c->clip.x || py < c->clip.y || px >= c->clip.x + c->clip.w ||
        py >= c->clip.y + c->clip.h) {
        return;
    }
    if (px < 0 || py < 0 || px >= c->canvas->w || py >= c->canvas->h) {
        return;
    }
    blend_dots(c->canvas, px, py, 1, rgb, a);
}

static void put(EidosUiCtx *c, int x, int y, u32 rgb, int a)
{
    if (noted(c)) {
        list_fill(c, x, y, 1, 1, rgb, a);
        if (!ALSO_DRAWN) {
            return;
        }
    }
    put_now(c, x, y, rgb, a);
}

/* Every colour drawn goes through the active theme's colour map
 * (theme.h): fills, lines, shapes and text, never images. */
#define tc(rgb) ui_theme_color(rgb)

void ui_pixel(EidosUiCtx *c, int x, int y, u32 rgb, int a)
{
    put(c, x, y, tc(rgb), a);
}

void ui_fill(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a)
{
    rgb = tc(rgb);
    if (noted(c)) {
        list_fill(c, x, y, w, h, rgb, a);
        if (!ALSO_DRAWN) {
            return;
        }
    }
    fill_now(c, x, y, w, h, rgb, a);
}

static void fill_now(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb, int a)
{
    /* the rectangle clipped once, then each pixel blended as put() would */
    int x0 = c->ox + x, y0 = c->oy + y, x1 = x0 + w, y1 = y0 + h, px, py;
    size_t W;

    if (x0 < c->clip.x) x0 = c->clip.x;
    if (y0 < c->clip.y) y0 = c->clip.y;
    if (x1 > c->clip.x + c->clip.w) x1 = c->clip.x + c->clip.w;
    if (y1 > c->clip.y + c->clip.h) y1 = c->clip.y + c->clip.h;
    if (x0 < 0) x0 = 0;
    if (y0 < 0) y0 = 0;
    if (x1 > c->canvas->w) x1 = c->canvas->w;
    if (y1 > c->canvas->h) y1 = c->canvas->h;
    if (x0 >= x1 || y0 >= y1 || a <= 0) {
        return;
    }
    {
        /* from here on in the buffer's pixels */
        const int s = ui_canvas_sub(c->canvas);

        x0 *= s;
        x1 *= s;
        y0 *= s;
        y1 *= s;
        W = (size_t)c->canvas->w * (size_t)s;
    }
    if (a >= 255) {
        /* opaque: the first row's pixels written, every other row copied
         * from it (what blend_run writes for a = 255) */
        u8 *row0 = c->canvas->rgba + ((size_t)y0 * W + (size_t)x0) * 4u;
        size_t n = (size_t)(x1 - x0) * 4u;
        const u32 v = ((rgb >> 16) & 255u) | (rgb & 0xFF00u) | ((rgb & 255u) << 16) | 0xFF000000u;

        for (px = x0; px < x1; px++) {
            memcpy(row0 + (size_t)(px - x0) * 4u, &v, 4);
        }
        for (py = y0 + 1; py < y1; py++) {
            memcpy(c->canvas->rgba + ((size_t)py * W + (size_t)x0) * 4u, row0, n);
        }
        return;
    }
    if ((x1 - x0) * (y1 - y0) >= 16384) {
        /* A large fill (a dimmed screen): over an opaque pixel each
         * channel's result depends on that channel's old value alone, so
         * blend_run's sums for that case are worked out once for every
         * value and looked up; other pixels go through blend_run. */
        int sr = (int)((rgb >> 16) & 255), sg = (int)((rgb >> 8) & 255), sb = (int)(rgb & 255);
        int ia = 255 - a, v, t;
        u8 tr[256], tg[256], tb[256];

        for (v = 0; v < 256; v++) {
            t = sr * a + v * ia + 127;
            tr[v] = (u8)((t + 1 + (t >> 8)) >> 8);
            t = sg * a + v * ia + 127;
            tg[v] = (u8)((t + 1 + (t >> 8)) >> 8);
            t = sb * a + v * ia + 127;
            tb[v] = (u8)((t + 1 + (t >> 8)) >> 8);
        }
        {
            /* (a pixel as one number: the one before it gave the same result) */
            u32 last = 0, out = 0;
            int have = 0;

            for (py = y0; py < y1; py++) {
                u8 *d = c->canvas->rgba + ((size_t)py * W + (size_t)x0) * 4u;
                u8 *end = d + (size_t)(x1 - x0) * 4u;

                for (; d < end; d += 4) {
                    u32 v;

                    if (have) {
                        const unsigned long long pair = ((unsigned long long)last << 32) | last;
                        const unsigned long long done = ((unsigned long long)out << 32) | out;
                        unsigned long long two;

                        while (end - d >= 8) {
                            memcpy(&two, d, 8);
                            if (two != pair) {
                                break;
                            }
                            memcpy(d, &done, 8);
                            d += 8;
                        }
                        if (d >= end) {
                            break;
                        }
                    }
                    memcpy(&v, d, 4);
                    if (have && v == last) {
                        memcpy(d, &out, 4);
                        continue;
                    }
                    if (v >= 0xFF000000u) {
                        d[0] = tr[d[0]];
                        d[1] = tg[d[1]];
                        d[2] = tb[d[2]];
                    } else {
                        blend_run(d, 1, rgb, a);
                    }
                    last = v;
                    memcpy(&out, d, 4);
                    have = 1;
                }
            }
        }
        return;
    }
    for (py = y0; py < y1; py++) {
        blend_run(c->canvas->rgba + ((size_t)py * W + (size_t)x0) * 4u, x1 - x0, rgb, a);
    }
}

void ui_line(EidosUiCtx *c, int x0, int y0, int x1, int y1, u32 rgb, int a)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1;
    int dy = -(y1 > y0 ? y1 - y0 : y0 - y1);
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1;
    int err;

    rgb = tc(rgb);
    err = dx + dy;
    for (;;) {
        int e2;

        put(c, x0, y0, rgb, a);
        if (x0 == x1 && y0 == y1) {
            break;
        }
        e2 = 2 * err;
        if (e2 >= dy) {
            err += dy;
            x0 += sx;
        }
        if (e2 <= dx) {
            err += dx;
            y0 += sy;
        }
    }
}

/* Is pixel (px, py) inside the ellipse that fills a w x h box? */
static int in_ellipse(int px, int py, int w, int h)
{
    long long u = 2LL * px + 1 - w, v = 2LL * py + 1 - h;

    if (px < 0 || py < 0 || px >= w || py >= h) {
        return 0;
    }
    return u * u * (long long)h * h + v * v * (long long)w * w <= (long long)w * w * (long long)h * h;
}

/* A row's columns inside the ellipse, first to last (first > last: none).
 * The columns are symmetric about the middle and inside from some column on
 * to the middle, so the first is found by halving. */
static void ellipse_row(int yy, int w, int h, int *first, int *last)
{
    int lo = 0, hi = (w - 1) / 2;

    if (yy < 0 || yy >= h || w <= 0 || !in_ellipse(hi, yy, w, h)) {
        *first = 1;
        *last = 0;
        return;
    }
    while (lo < hi) {
        int mid = (lo + hi) / 2;

        if (in_ellipse(mid, yy, w, h)) {
            hi = mid;
        } else {
            lo = mid + 1;
        }
    }
    *first = lo;
    *last = w - 1 - lo;
}

/* Columns x0 to x1 of a row in one colour (already through the theme's
 * map), clipped as put() clips. */
static void span(EidosUiCtx *c, int x0, int x1, int y, u32 rgb, int a)
{
    int px0 = c->ox + x0, px1 = c->ox + x1 + 1, py = c->oy + y;

    if (noted(c)) {
        list_fill(c, x0, y, x1 + 1 - x0, 1, rgb, a);
        if (!ALSO_DRAWN) {
            return;
        }
    }
    if (py < c->clip.y || py >= c->clip.y + c->clip.h || py < 0 || py >= c->canvas->h) {
        return;
    }
    if (px0 < c->clip.x) px0 = c->clip.x;
    if (px1 > c->clip.x + c->clip.w) px1 = c->clip.x + c->clip.w;
    if (px0 < 0) px0 = 0;
    if (px1 > c->canvas->w) px1 = c->canvas->w;
    if (px0 < px1) {
        blend_dots(c->canvas, px0, py, px1 - px0, rgb, a);
    }
}

void ui_ellipse(EidosUiCtx *c, int x, int y, int w, int h, u32 fill, u32 outline, int a)
{
    int yy, pf = 1, pl = 0, cf, cl, nf, nl;

    fill = tc(fill);
    outline = tc(outline);
    if (outline == UI_NONE) {
        outline = fill;                 /* an edge pixel takes the fill */
    }
    ellipse_row(0, w, h, &cf, &cl);
    for (yy = 0; yy < h; yy++, pf = cf, pl = cl, cf = nf, cl = nl) {
        int inf, inl;

        ellipse_row(yy + 1, w, h, &nf, &nl);
        if (cf > cl) {
            continue;
        }
        if (outline == fill) {
            if (fill != UI_NONE) {
                span(c, x + cf, x + cl, y + yy, fill, a);
            }
            continue;
        }
        /* the inner pixels: both side neighbours and the ones above and
         * below are inside; the rest of the row is the edge */
        inf = cf + 1;
        inl = cl - 1;
        if (pf > inf) inf = pf;
        if (nf > inf) inf = nf;
        if (pl < inl) inl = pl;
        if (nl < inl) inl = nl;
        if (pf > pl || nf > nl || inf > inl) {
            span(c, x + cf, x + cl, y + yy, outline, a);
            continue;
        }
        span(c, x + cf, x + inf - 1, y + yy, outline, a);
        if (fill != UI_NONE) {
            span(c, x + inf, x + inl, y + yy, fill, a);
        }
        span(c, x + inl + 1, x + cl, y + yy, outline, a);
    }
}

/*
 * A rectangle of a DS screen (256 x 192 RGBA, as the game composed it),
 * drawn at (x, y) scaled by k.  With key set, the backdrop is left out:
 * every pixel of the colour at the rectangle's top-left corner that is
 * reachable from the rectangle's edge (a flood from the border), so the
 * game's own picture comes without the panel it was drawn on, while the
 * same colour inside the picture stays.
 */
void ui_blit_screen(EidosUiCtx *c, int x, int y, const u8 *screen,
                    int sx, int sy, int w, int h, int k, int key)
{
    static u8 mask[256 * 192];
    static int stack[256 * 192];
    const u8 *bg;
    int xx, yy, dx, dy, sp = 0;

    if (screen == NULL || w <= 0 || h <= 0 || sx < 0 || sy < 0 ||
        sx + w > 256 || sy + h > 192) {
        return;
    }
    if (k < 1) {
        k = 1;
    }
    memset(mask, 0, (size_t)w * (size_t)h);
    if (key) {
        bg = screen + ((size_t)sy * 256 + (size_t)sx) * 4;
        for (yy = 0; yy < h; yy++) {
            for (xx = 0; xx < w; xx++) {
                if (xx == 0 || yy == 0 || xx == w - 1 || yy == h - 1) {
                    stack[sp++] = yy * w + xx;
                }
            }
        }
        while (sp > 0) {
            int i = stack[--sp], px = i % w, py = i / w;
            const u8 *p = screen + ((size_t)(sy + py) * 256 + (size_t)(sx + px)) * 4;

            if (mask[i] || p[0] != bg[0] || p[1] != bg[1] || p[2] != bg[2]) {
                continue;
            }
            mask[i] = 1;
            if (px > 0 && !mask[i - 1] && sp < 256 * 192) stack[sp++] = i - 1;
            if (px < w - 1 && !mask[i + 1] && sp < 256 * 192) stack[sp++] = i + 1;
            if (py > 0 && !mask[i - w] && sp < 256 * 192) stack[sp++] = i - w;
            if (py < h - 1 && !mask[i + w] && sp < 256 * 192) stack[sp++] = i + w;
        }
    }
    if (noted(c)) {
        u8 *to;
        UiCmd *m = list_image(c, x, y, w, h, k, &to);

        if (m != NULL) {
            for (yy = 0; yy < h; yy++) {
                const u8 *p = screen + ((size_t)(sy + yy) * 256 + (size_t)sx) * 4;

                for (xx = 0; xx < w; xx++, to += 4, p += 4) {
                    u32 v;

                    memcpy(&v, p, 4);
                    v = mask[yy * w + xx] ? 0u : v | 0xFF000000u;
                    memcpy(to, &v, 4);
                }
            }
            list_end(m);
        }
        if (!ALSO_DRAWN) {
            return;
        }
    }
    {
        /* Each source pixel's k x k block written straight into the canvas
         * row by row, clipped once: what put() writes for a = 255 (the
         * colour, alpha 255), and every canvas pixel belongs to one block,
         * so the order of the writes does not matter. */
        EidosUiCanvas *cv = c->canvas;
        int cx0 = c->clip.x > 0 ? c->clip.x : 0, cy0 = c->clip.y > 0 ? c->clip.y : 0;
        int cx1 = c->clip.x + c->clip.w < cv->w ? c->clip.x + c->clip.w : cv->w;
        int cy1 = c->clip.y + c->clip.h < cv->h ? c->clip.y + c->clip.h : cv->h;
        int bx = c->ox + x, by = c->oy + y;
        const int s = ui_canvas_sub(cv);

        /* (in the buffer's pixels) */
        cx0 *= s;
        cy0 *= s;
        cx1 *= s;
        cy1 *= s;
        bx *= s;
        by *= s;
        k *= s;
        for (yy = 0; yy < h; yy++) {
            for (dy = 0; dy < k; dy++) {
                int py = by + yy * k + dy;
                u8 *row;

                if (py < cy0 || py >= cy1) {
                    continue;
                }
                row = cv->rgba + (size_t)py * (size_t)cv->w * (size_t)s * 4u;
                for (xx = 0; xx < w; xx++) {
                    const u8 *p = screen + ((size_t)(sy + yy) * 256 + (size_t)(sx + xx)) * 4;
                    int px0 = bx + xx * k, px1 = px0 + k;

                    if (mask[yy * w + xx]) {
                        continue;
                    }
                    if (px0 < cx0) px0 = cx0;
                    if (px1 > cx1) px1 = cx1;
                    for (dx = px0; dx < px1; dx++) {
                        u8 *d = row + (size_t)dx * 4u;

                        d[0] = p[0];
                        d[1] = p[1];
                        d[2] = p[2];
                        d[3] = 255;
                    }
                }
            }
        }
    }
}

void ui_blit_screen_half(EidosUiCtx *c, int x, int y, const u8 *screen,
                         int sx, int sy, int w, int h)
{
    int xx, yy;

    if (screen == NULL || w < 2 || h < 2 || sx < 0 || sy < 0 || sx + w > 256 || sy + h > 192) {
        return;
    }
    for (yy = 0; yy + 1 < h; yy += 2) {
        for (xx = 0; xx + 1 < w; xx += 2) {
            const u8 *p = screen + ((size_t)(sy + yy) * 256 + (size_t)(sx + xx)) * 4;
            u32 r = (u32)p[0] + p[4] + p[1024] + p[1028];
            u32 g = (u32)p[1] + p[5] + p[1025] + p[1029];
            u32 b = (u32)p[2] + p[6] + p[1026] + p[1030];

            put(c, x + xx / 2, y + yy / 2, (((r + 2) / 4) << 16) | (((g + 2) / 4) << 8) | ((b + 2) / 4), 255);
        }
    }
}

void ui_image(EidosUiCtx *c, int x, int y, const UiImage *im, int k)
{
    if (im == NULL || im->rgba == NULL) {
        return;
    }
    if (k < 1) {
        k = 1;
    }
    if (noted(c)) {
        u8 *to;
        UiCmd *m = list_image(c, x, y, im->w, im->h, k, &to);

        if (m != NULL) {
            memcpy(to, im->rgba, (size_t)im->w * (size_t)im->h * 4u);
            list_end(m);
        }
        if (!ALSO_DRAWN) {
            return;
        }
    }
    image_now(c, x, y, im, k);
}

void ui_image_kept(EidosUiCtx *c, int x, int y, const UiImage *im, u32 serial)
{
    if (noted(c)) {
        UiCmd *m = im->w > 0 && im->h > 0 ? list_new(c, OP_IMAGE, x, y, x, y, x + im->w, y + im->h) : NULL;

        if (m != NULL) {
            m->w = im->w;
            m->h = im->h;
            m->p[0] = 1;
            m->p[1] = 1;
            memcpy(&m->p[2], &im->rgba, sizeof im->rgba);       /* (4 or 8 bytes: p[2] and p[3]) */
            m->p[4] = (int)serial;
            list_end(m);
        }
        if (!ALSO_DRAWN) {
            return;
        }
    }
    image_now(c, x, y, im, 1);
}

static void image_now(EidosUiCtx *c, int x, int y, const UiImage *im, int k)
{
    int xx, yy, dy, cx0, cy0, cx1, cy1, s, bx, by;

    /* the part of the canvas a dot may land on, worked out once (put()'s tests) */
    cx0 = c->clip.x > 0 ? c->clip.x : 0;
    cy0 = c->clip.y > 0 ? c->clip.y : 0;
    cx1 = c->clip.x + c->clip.w < c->canvas->w ? c->clip.x + c->clip.w : c->canvas->w;
    cy1 = c->clip.y + c->clip.h < c->canvas->h ? c->clip.y + c->clip.h : c->canvas->h;
    if (k == 1 && ui_canvas_sub(c->canvas) == 1) {
        /* a dot a dot: the part that shows, row by row */
        int fx, lx, fy, ly;

        bx = c->ox + x;
        by = c->oy + y;
        fx = bx < cx0 ? cx0 - bx : 0;
        lx = bx + im->w > cx1 ? cx1 - bx : im->w;
        fy = by < cy0 ? cy0 - by : 0;
        ly = by + im->h > cy1 ? cy1 - by : im->h;

        for (yy = fy; yy < ly && fx < lx; yy++) {
            const u8 *p = im->rgba + ((size_t)yy * (size_t)im->w + (size_t)fx) * 4u, *e = p + (size_t)(lx - fx) * 4u;
            u8 *d = c->canvas->rgba + ((size_t)(by + yy) * (size_t)c->canvas->w + (size_t)(bx + fx)) * 4u;

            for (; p < e; p += 4, d += 4) {
                if (p[3] == 255) {
                    memcpy(d, p, 4);
                } else if (p[3] != 0) {
                    blend_run(d, 1, ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2], p[3]);
                }
            }
        }
        return;
    }
    /* in the buffer's pixels */
    s = ui_canvas_sub(c->canvas);
    cx0 *= s;
    cy0 *= s;
    cx1 *= s;
    cy1 *= s;
    bx = (c->ox + x) * s;
    by = (c->oy + y) * s;
    k *= s;
    for (yy = 0; yy < im->h; yy++) {
        for (xx = 0; xx < im->w; xx++) {
            const u8 *p = im->rgba + ((size_t)yy * (size_t)im->w + (size_t)xx) * 4;
            int x0, x1;
            u32 rgb;

            if (p[3] == 0) {
                continue;
            }
            x0 = bx + xx * k;
            x1 = x0 + k;
            if (x0 < cx0) x0 = cx0;
            if (x1 > cx1) x1 = cx1;
            if (x0 >= x1) {
                continue;
            }
            rgb = ((u32)p[0] << 16) | ((u32)p[1] << 8) | p[2];
            for (dy = 0; dy < k; dy++) {
                int py = by + yy * k + dy;
                u8 *d;

                if (py < cy0 || py >= cy1) {
                    continue;
                }
                d = c->canvas->rgba + ((size_t)py * (size_t)c->canvas->w * (size_t)s + (size_t)x0) * 4u;
                if (p[3] == 255 && k == 1) {
                    memcpy(d, p, 4);
                } else {
                    blend_run(d, x1 - x0, rgb, p[3]);
                }
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* Text                                                                */
/* ------------------------------------------------------------------ */

/* The first inked row of the capitals and their height, per font. */
static const int k_cap_top[3] = { 2, 0, 3 };
static const int k_cap_h[3]   = { 11, 8, 8 };

/* Next UTF-8 code point; invalid bytes give '?'. */
u32 ui_text_next(const char **sp)
{
    const u8 *s = (const u8 *)*sp;
    u32 c = s[0];
    int n, i;

    if (c < 0x80) {
        *sp += 1;
        return c;
    }
    if ((c & 0xE0) == 0xC0) {
        n = 1;
        c &= 0x1F;
    } else if ((c & 0xF0) == 0xE0) {
        n = 2;
        c &= 0x0F;
    } else if ((c & 0xF8) == 0xF0) {
        n = 3;
        c &= 0x07;
    } else {
        *sp += 1;
        return '?';
    }
    for (i = 1; i <= n; i++) {
        if ((s[i] & 0xC0) != 0x80) {
            *sp += i;
            return '?';
        }
        c = (c << 6) | (s[i] & 0x3F);
    }
    *sp += n + 1;
    return c;
}

/* By the colour on the canvas there, under the text's middle, for the theme
 * (a light theme's dark ink on a light fill, light on a dark one). */
void ui_text_colours_at(const EidosUiCtx *c, int x, int y, u32 *color, s32 *shadow)
{
    int bx = c->ox + x, by = c->oy + y;
    u32 behind = 0;

    if (bx >= 0 && by >= 0 && bx < c->canvas->w && by < c->canvas->h) {
        u8 px[4];

        ui_dot(c, bx, by, px);
        behind = ((u32)px[0] << 16) | ((u32)px[1] << 8) | px[2];
    }
    ui_theme_text(color, shadow, behind);
}

/* ui_text's letters, their colours settled.  A letter's dots fall on places
 * of their own, so they can go row by row. */
static void text_now(EidosUiCtx *c, int x, int y, const char *s, u32 color, s32 shadow, int font, int k)
{
    /* in the buffer's pixels */
    const int sub = ui_canvas_sub(c->canvas);
    const int cx0 = (c->clip.x > 0 ? c->clip.x : 0) * sub, cy0 = (c->clip.y > 0 ? c->clip.y : 0) * sub;
    const int cx1 = (c->clip.x + c->clip.w < c->canvas->w ? c->clip.x + c->clip.w : c->canvas->w) * sub;
    const int cy1 = (c->clip.y + c->clip.h < c->canvas->h ? c->clip.y + c->clip.h : c->canvas->h) * sub;
    u32 ink[4];

    ink[0] = 0;
    ink[1] = ((color >> 16) & 255u) | (color & 0xFF00u) | ((color & 255u) << 16) | 0xFF000000u;
    ink[2] = ink[3] = shadow < 0 ? 0u
                     : (((u32)shadow >> 16) & 255u) | ((u32)shadow & 0xFF00u) | (((u32)shadow & 255u) << 16) | 0xFF000000u;
    x = (x + c->ox) * sub;
    y = (y + c->oy) * sub;
    k *= sub;
    while (*s != '\0') {
        u32 code = ui_text_next(&s);
        UiGlyph g;
        int gx, gy, bx;

        if (!ui_font_glyph(font, code, &g)) {
            x += ui_font_fallback_adv(font) * k;
            continue;
        }
        bx = x + g.bearing * k;
        x += g.adv * k;
        if (bx >= cx1 || bx + g.cell_w * k <= cx0) {
            continue;
        }
        for (gy = 0; gy < g.cell_h; gy++) {
            const int i = gy * g.cell_w;
            int dy;

            for (dy = 0; dy < k; dy++) {
                const int py = y + gy * k + dy;
                u8 *row;

                if (py < cy0 || py >= cy1) {
                    continue;
                }
                row = c->canvas->rgba + (size_t)py * (size_t)c->canvas->w * (size_t)sub * 4u;
                for (gx = 0; gx < g.cell_w; gx++) {
                    const u32 v = ink[(g.bitmap[(i + gx) >> 2] >> (6 - (((i + gx) & 3) * 2))) & 3];
                    int px = bx + gx * k, pe = px + k;

                    for (; v != 0u && px < pe; px++) {
                        if (px >= cx0 && px < cx1) {
                            memcpy(row + (size_t)px * 4u, &v, 4);
                        }
                    }
                }
            }
        }
    }
}

/* The note of a text, over the box its letters' cells take. */
static void list_text(const EidosUiCtx *c, int x, int y, const char *utf8, u32 color, s32 shadow, int font, int k)
{
    const char *s = utf8;
    const u32 n = (u32)strlen(utf8) + 1u;
    int at = x, x0 = 0, x1 = 0, h = 0, some = 0;
    UiCmd *m;
    u8 *to;

    while (*s != '\0') {
        UiGlyph g;
        int l;

        if (!ui_font_glyph(font, ui_text_next(&s), &g)) {
            at += ui_font_fallback_adv(font) * k;
            continue;
        }
        l = at + g.bearing * k;
        x0 = !some || l < x0 ? l : x0;
        x1 = !some || l + g.cell_w * k > x1 ? l + g.cell_w * k : x1;
        h = g.cell_h > h ? g.cell_h : h;
        some = 1;
        at += g.adv * k;
    }
    m = some ? list_new(c, OP_TEXT, x, y, x0, y, x1, y + h * k) : NULL;
    if (m != NULL && (to = list_room(m, n)) != NULL) {
        memcpy(to, utf8, n);
        m->p[0] = (int)(color & 0xFFFFFFu);
        m->p[1] = shadow < 0 ? -1 : (int)((u32)shadow & 0xFFFFFFu);
        m->p[2] = font;
        m->p[3] = k;
        list_end(m);
    }
}

int ui_text(EidosUiCtx *c, int x, int y, const char *utf8, u32 color,
            s32 shadow, int font, int k)
{
    /* drawn as given: a label's call site translates it (ui_tr), a name
     * or the game's text is already in its language */
    ui_lang_note_drawn(utf8);
    if (utf8 == NULL) {
        return x;
    }
    ACC_HOOK(acc_drawn_text, c->ox + x, c->oy + y, utf8);
    ui_text_colours_at(c, x + 2, y + 6 * k, &color, &shadow);
    if (k < 1) {
        k = 1;
    }
    if (noted(c)) {
        list_text(c, x, y, utf8, color, shadow, font, k);
        if (!ALSO_DRAWN) {
            return x + ui_text_w(utf8, font) * k;
        }
    }
    text_now(c, x, y, utf8, color, shadow, font, k);
    return x + ui_text_w(utf8, font) * k;
}

int ui_text_w(const char *utf8, int font)
{
    const char *s = utf8;
    int w = 0;

    ui_lang_note_drawn(utf8);
    if (utf8 == NULL) {
        return 0;
    }
    while (*s != '\0') {
        u32 code = ui_text_next(&s);
        UiGlyph g;

        w += ui_font_glyph(font, code, &g) ? g.adv : ui_font_fallback_adv(font);
    }
    return w;
}

/* floor(v / 2) */
static int half_floor(int v)
{
    return v >= 0 ? v / 2 : -((-v + 1) / 2);
}

int ui_text_y(int h, int font)
{
    if (font < 0 || font > 2) {
        font = 0;
    }
    return half_floor(h - k_cap_h[font]) - k_cap_top[font];
}

static int is_space(char ch)
{
    return ch == ' ' || ch == '\t' || ch == '\n' || ch == '\r';
}

int ui_wrap(const char *utf8, int width, int font,
            void (*line)(void *user, const char *start, int len), void *user)
{
    const char *p = utf8;
    const char *ls = NULL, *le = NULL;      /* the current line            */
    int lines = 0;

    if (utf8 == NULL) {
        return 0;
    }
    while (*p != '\0') {
        const char *ws, *we;
        char tmp[512];
        int tl;

        while (*p != '\0' && is_space(*p)) {
            if (*p == '\n' && ls != NULL) {
                if (line != NULL) {
                    line(user, ls, (int)(le - ls));
                }
                lines++;
                ls = NULL;
            }
            p++;
        }
        if (*p == '\0') {
            break;
        }
        ws = p;
        while (*p != '\0' && !is_space(*p)) {
            p++;
        }
        we = p;
        if (ls == NULL) {
            ls = ws;
            le = we;
            continue;
        }
        /* would ls..we fit? */
        tl = (int)(we - ls);
        if (tl > (int)sizeof tmp - 1) {
            tl = (int)sizeof tmp - 1;
        }
        memcpy(tmp, ls, (size_t)tl);
        tmp[tl] = '\0';
        if (ui_text_w(tmp, font) > width) {
            if (line != NULL) {
                line(user, ls, (int)(le - ls));
            }
            lines++;
            ls = ws;
            le = we;
        } else {
            le = we;
        }
    }
    if (ls != NULL) {
        if (line != NULL) {
            line(user, ls, (int)(le - ls));
        }
        lines++;
    }
    return lines;
}

EidosUiRect ui_rect(int x, int y, int w, int h)
{
    const EidosUiRect r = { x, y, w, h };

    return r;
}

typedef struct WrapOut {
    EidosUiCtx *c;
    int x, y, step, n, max, font;
    u32 color;
    s32 shadow;
} WrapOut;

static void wrap_out_line(void *user, const char *start, int len)
{
    WrapOut *w = (WrapOut *)user;
    char tmp[256];

    if (w->n >= w->max) {
        return;
    }
    len = ui_min(len, (int)sizeof tmp - 1);
    memcpy(tmp, start, (size_t)len);
    tmp[len] = '\0';
    ui_text(w->c, w->x, w->y + w->n * w->step, tmp, w->color, w->shadow, w->font, 1);
    w->n++;
}

int ui_text_wrapped(EidosUiCtx *c, int x, int y, int width, int step, int max,
                    const char *utf8, u32 color, s32 shadow, int font)
{
    WrapOut w = { c, x, y, step, 0, max, font, color, shadow };

    (void)ui_wrap(utf8, width, font, wrap_out_line, &w);
    return w.n;
}

const char *ui_text_fit(char *buf, size_t n, const char *utf8, int maxw, int font)
{
    size_t k;

    if (ui_text_w(utf8, font) <= maxw || n < 5) {
        return utf8;
    }
    for (k = strlen(utf8) < n - 4 ? strlen(utf8) : n - 4; k > 0; k--) {
        if (((unsigned char)utf8[k] & 0xC0u) == 0x80u) {
            continue;                           /* inside a character */
        }
        memcpy(buf, utf8, k);
        memcpy(buf + k, "...", 4);
        if (ui_text_w(buf, font) <= maxw) {
            return buf;
        }
    }
    return "...";
}

const char *ui_name_fit(char *buf, size_t n, const char *utf8, int maxw, int *font)
{
    *font = ui_text_w(utf8, UI_FONT_LARGE) <= maxw ? UI_FONT_LARGE : UI_FONT_MEDIUM;
    return ui_text_fit(buf, n, utf8, maxw, *font);
}

/* Draw `len` bytes of text (not NUL-terminated). */
static int text_n(EidosUiCtx *c, int x, int y, const char *s, int len, u32 color,
                  s32 shadow, int font)
{
    char tmp[256];

    if (len > (int)sizeof tmp - 1) {
        len = (int)sizeof tmp - 1;
    }
    memcpy(tmp, s, (size_t)len);
    tmp[len] = '\0';
    return ui_text(c, x, y, tmp, color, shadow, font, 1);
}

/* ------------------------------------------------------------------ */
/* Panels                                                              */
/* ------------------------------------------------------------------ */

/* Is (px, py) inside the panel shape at the given inset? */
static int in_shape(int px, int py, int w, int h, int cut, int corner, int inset)
{
    int cc = corner - inset / 2;
    int dx = px - inset, dy = py - inset;
    int rx = (w - 1 - inset) - px, by = (h - 1 - inset) - py;

    if (cc < 0) {
        cc = 0;
    }
    if (dx < 0 || dy < 0 || rx < 0 || by < 0) {
        return 0;
    }
    if ((cut & UI_CUT_TL) && dx + dy < cc) {
        return 0;
    }
    if ((cut & UI_CUT_TR) && rx + dy < cc) {
        return 0;
    }
    if ((cut & UI_CUT_BR) && rx + by < cc) {
        return 0;
    }
    if ((cut & UI_CUT_BL) && dx + by < cc) {
        return 0;
    }
    return 1;
}

/* The panel, with an optional lighter fill right of a diagonal (the start
 * menu's buttons): pixels with x >= split_x + (h - y) take split_rgb. */
static void panel_split(EidosUiCtx *c, int x, int y, int w, int h, int cut,
                        int corner, u32 fill, u32 edge, int a, u32 split_rgb,
                        int split_x)
{
    u32 ink = tc(UI_INK);

    fill = tc(fill);
    edge = tc(edge);
    split_rgb = tc(split_rgb);
    if (noted(c)) {
        UiCmd *m = list_new(c, OP_PANEL, x, y, x, y, x + w, y + h);

        if (m != NULL) {
            m->w = w;
            m->h = h;
            m->p[0] = cut;
            m->p[1] = corner;
            m->p[2] = (int)fill;
            m->p[3] = (int)edge;
            m->p[4] = a;
            m->p[5] = (int)split_rgb;
            m->p[6] = split_x;
            m->p[7] = (int)ink;
            list_end(m);
        }
        if (!ALSO_DRAWN) {
            return;
        }
    }
    panel_now(c, x, y, w, h, cut, corner, fill, edge, a, split_rgb, split_x, ink);
}

static void panel_now(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner, u32 fill, u32 edge, int a,
                      u32 split_rgb, int split_x, u32 ink)
{
    int xx, yy;

    for (yy = 0; yy < h; yy++) {
        /* the row's inner run (inside at inset 2: plain fill) is one
         * interval, every constraint being a bound on x; only the pixels
         * outside it take the three shape tests */
        int lo = 0, hi = w - 1;
        /* (a row no corner reaches: in_shape at inset i is i <= x <= w-1-i,
         * as every cut's sum is at least the row's distance, corner or more) */
        const int plain = w > 4 && yy - 2 >= corner && h - 3 - yy >= corner && yy >= 2 && yy <= h - 3;

        if (c->oy + y + yy < c->clip.y || c->oy + y + yy >= c->clip.y + c->clip.h) {
            continue;
        }
        if (plain) {
            lo = 2;
            hi = w - 3;
        }
        while (!plain && lo <= hi && !in_shape(lo, yy, w, h, cut, corner, 2)) {
            lo++;
        }
        while (!plain && hi >= lo && !in_shape(hi, yy, w, h, cut, corner, 2)) {
            hi--;
        }
        if (lo <= hi) {
            int py = c->oy + y + yy, x0 = c->ox + x + lo, x1 = c->ox + x + hi + 1;

            if (py >= c->clip.y && py < c->clip.y + c->clip.h && py >= 0 && py < c->canvas->h) {
                if (x0 < c->clip.x) x0 = c->clip.x;
                if (x0 < 0) x0 = 0;
                if (x1 > c->clip.x + c->clip.w) x1 = c->clip.x + c->clip.w;
                if (x1 > c->canvas->w) x1 = c->canvas->w;
                if (x0 < x1) {
                    /* the fill up to the split's column, the split's colour
                     * from it on (px - c->ox - x >= split_x + (h - yy)) */
                    int sx = split_rgb != UI_NONE ? c->ox + x + split_x + (h - yy) : x1;

                    if (sx < x0) sx = x0;
                    if (sx > x1) sx = x1;
                    blend_dots(c->canvas, x0, py, sx - x0, fill, a);
                    blend_dots(c->canvas, sx, py, x1 - sx, split_rgb, a);
                }
            }
        }
        if (plain) {
            put_now(c, x, y + yy, ink, a);
            put_now(c, x + 1, y + yy, edge, a);
            put_now(c, x + w - 2, y + yy, edge, a);
            put_now(c, x + w - 1, y + yy, ink, a);
            continue;
        }
        for (xx = 0; xx < w; xx++) {
            u32 col;

            if (xx == lo && lo <= hi) {
                xx = hi;            /* the inner run is drawn */
                continue;
            }
            if (!in_shape(xx, yy, w, h, cut, corner, 0)) {
                continue;
            }
            if (!in_shape(xx, yy, w, h, cut, corner, 1)) {
                col = ink;
            } else if (!in_shape(xx, yy, w, h, cut, corner, 2)) {
                col = edge;
            } else {
                col = fill;
                if (split_rgb != UI_NONE && xx >= split_x + (h - yy)) {
                    col = split_rgb;
                }
            }
            put_now(c, x + xx, y + yy, col, a);
        }
    }
}

void ui_def_panel(EidosUiCtx *c, int x, int y, int w, int h, int cut, int corner,
              u32 fill, u32 edge, int a)
{
    panel_split(c, x, y, w, h, cut, corner, fill, edge, a, UI_NONE, 0);
}

/* The default cut: top left and bottom right. */
#define CUT_DEF (UI_CUT_TL | UI_CUT_BR)

/* ------------------------------------------------------------------ */
/* Header, hints, bar, tags                                            */
/* ------------------------------------------------------------------ */

#define HEADER_CUT 6

void ui_def_header(EidosUiCtx *c, int x, int y, int w, const char *title,
               const char *sub, const char *right, u32 accent)
{
    const int h = 22;
    int i, tx, ty = ui_text_y(h - 3, UI_FONT_LARGE);

    /* the title bar, its top left corner cut like the modal's (a header
     * sits a few pixels inside a modal whose corner is cut 6 to 12, and a
     * square corner would cross the modal's edge) */
    for (i = 0; i < h - 3; i++) {
        int in = i < HEADER_CUT ? HEADER_CUT - i : 0;

        ui_fill(c, x + in, y + i, w - in, 1, UI_BODY2, 255);
    }
    ui_fill(c, x, y + h - 3, w, 1, accent, 255);            /* the accent rule  */
    ui_fill(c, x, y + h - 2, w, 1, UI_INK, 255);
    for (i = 0; i < 5; i++) {                               /* the chevron      */
        ui_fill(c, x + 4 + i, y + 4 + i, 1, 11 - 2 * i, accent, 255);
    }
    tx = ui_text(c, x + 13, y + ty, title, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    if (sub != NULL && sub[0] != '\0') {
        ui_line(c, tx + 6, y + 15, tx + 11, y + 4, UI_EDGE2, 255);
        ui_text(c, tx + 15, y + ty, sub, UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
    }
    if (right != NULL && right[0] != '\0') {
        ui_text(c, x + w - ui_text_w(right, UI_FONT_LARGE) - 8, y + ty, right,
                UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
    }
}

/*
 * The key a hint names, as the player's device calls it.  Recipes write
 * the DS's names ("A", "START", "L R", the arrows); the interface layer
 * hands the kit the names of the keys the player last used
 * (ui_set_key_names: the keyboard's bound keys, or the pad's buttons), and
 * every key cap shows those.
 */
static const char *g_key_names[12];

void ui_set_key_names(const char *const names[12])
{
    int i;

    for (i = 0; i < 12; i++) {
        g_key_names[i] = names != NULL ? names[i] : NULL;
    }
}

const char *ui_key_label(const char *ds)
{
    static const char *const ds_names[12] = {
        "A", "B", "SELECT", "START", "RIGHT", "LEFT", "UP", "DOWN", "R", "L", "X", "Y"
    };
    static char pair[48];
    int i;

    if (ds == NULL) {
        return "";
    }
    if (strcmp(ds, "L R") == 0 && g_key_names[9] != NULL && g_key_names[8] != NULL) {
        snprintf(pair, sizeof(pair), "%s %s", g_key_names[9], g_key_names[8]);
        return pair;
    }
    /* a device's key name is the device's ("Tab", "Shift"): drawn as it
     * is; a DS name is the interface's word ("UP" is "HAUT" in French) */
    for (i = 0; i < 12; i++) {
        if (strcmp(ds, ds_names[i]) == 0) {
            return g_key_names[i] != NULL ? g_key_names[i] : ui_tr(ds);
        }
    }
    return ui_tr(ds);           /* arrows and anything else as written */
}

/*
 * A gamepad's control in a key name: UI_PAD_TOKEN and then 'A' plus the
 * control (padglyph.h), drawn as that control's glyph in the family the
 * interface layer set (ui_set_pad_family).  "L R" becomes two of them.
 */
static int g_pad_family;

void ui_set_pad_family(int family)
{
    g_pad_family = family;
}

int ui_pad_family(void)
{
    return g_pad_family;
}

/* The glyphs of a run of tokens: their width, and drawn when c is set. */
static int pad_tokens(EidosUiCtx *c, int x, int y, const char *s)
{
    int w = 0;

    for (; *s != '\0'; s++) {
        if (*s == UI_PAD_TOKEN && s[1] != '\0') {
            int ctl = s[1] - 'A';

            if (w > 0) {
                w += 2;
            }
            w += c != NULL ? ui_pad_glyph(c, x + w, y, g_pad_family, ctl)
                           : ui_pad_glyph_w(g_pad_family, ctl);
            s++;
        }
    }
    return w;
}

int ui_keycap_w(const char *label)
{
    int tw;

    label = ui_key_label(label);
    if (label[0] == UI_PAD_TOKEN) {
        return pad_tokens(NULL, 0, 0, label);
    }
    tw = ui_text_w(label, UI_FONT_SMALL);
    return tw + 8 > 13 ? tw + 8 : 13;
}

int ui_def_keycap(EidosUiCtx *c, int x, int y, const char *label)
{
    int tw;

    label = ui_key_label(label);
    if (label[0] == UI_PAD_TOKEN) {
        return pad_tokens(c, x, y, label);
    }
    tw = ui_text_w(label, UI_FONT_SMALL);
    int w = tw + 8 > 13 ? tw + 8 : 13;

    ui_panel(c, x, y, w, 13, CUT_DEF, 2, UI_BODY, UI_EDGE2, 255);
    ui_text(c, x + (w - tw) / 2, y + ui_text_y(13, UI_FONT_SMALL) + 1, label, UI_WHITE,
            UI_EDGE, UI_FONT_SMALL, 1);
    return w;
}

extern int eidos_ui_touch_bars(void) __attribute__((weak));     /* core/input.c (not in the kit's own tests) */

static int touch_bars(void)
{
    return eidos_ui_touch_bars != NULL && eidos_ui_touch_bars();
}

static int touch_bar_extra(void)
{
    return touch_bars() ? 10 : 0;
}

int ui_top_bar_h(void)
{
    return touch_bars() ? 20 : 16;
}

int ui_bar_h(const EidosUiCtx *c)
{
    return 17 + touch_bar_extra() + c->safe_b;
}

int ui_bottom_bar(const EidosUiCtx *c, int y, int h, int *bh)
{
    int extra = h == 17 ? touch_bar_extra() : 0;
    int th = h + extra;

    if (c->safe_b > 0 && c->oy + y + th + c->safe_b >= c->canvas->h) {
        *bh = th + c->safe_b;
        return c->canvas->h - c->oy - *bh;
    }
    if (extra > 0 && c->oy + y + th >= c->canvas->h) {
        *bh = th;
        return c->canvas->h - c->oy - *bh;
    }
    *bh = th;
    return y;
}

int ui_safe_left(const EidosUiCtx *c)
{
    return c->ox <= 0 ? c->safe_l : 0;
}

int ui_hints_gap(const char *const *pairs, int n, int room)
{
    int i, total = 0, gap = 10;

    for (i = 0; i < n; i++) {
        const int kw = ui_keycap_w(pairs[2 * i]);

        total += (kw < 13 ? 13 : kw) + 4 + ui_text_w(pairs[2 * i + 1], UI_FONT_SMALL);
    }
    if (n > 1 && total + gap * (n - 1) > room) {
        gap = (room - total) / (n - 1);
        gap = gap < 3 ? 3 : gap;
    }
    return gap;
}

int ui_def_hints(EidosUiCtx *c, int y, int w, const char *const *pairs, int n,
             const u32 *keys)
{
    int bh, top = ui_bottom_bar(c, y, 17, &bh), lift = bh - 17, i, x = 6 + ui_safe_left(c);
    const int gap = ui_hints_gap(pairs, n, w - x - 2);

    /* On a phone the bar sits on the bottom edge, taller by what the
     * system covers there, with the keys in its middle and the whole
     * height to touch. */
    y = top + lift / 2;
    if (lift > 0) {
        c->bar_top = c->oy + top;
    }
    ui_fill(c, 0, top, w, bh, UI_BODY2, 235);
    ui_fill(c, 0, top, w, 1, UI_EDGE, 255);
    for (i = 0; i < n; i++) {
        const char *key = pairs[2 * i], *what = pairs[2 * i + 1];
        int kw = ui_keycap_w(key);
        int aw = ui_text_w(what, UI_FONT_SMALL);
        EidosUiRect r;
        int state;

        if (kw < 13) {
            kw = 13;
        }
        r.x = x - 2;            /* eidos_ui_hit adds the origin */
        r.y = top;
        r.w = kw + 4 + aw + 4;
        r.h = bh;
        state = eidos_ui_hit(r);
        if (state & EIDOS_UI_HOVER) {
            ui_fill(c, x - 2, top + 1, r.w, bh - 2, UI_EDGE, 255);
        }
        if ((state & EIDOS_UI_CLICK) && keys != NULL && keys[i] != 0) {
            eidos_ui_hint_press(keys[i]);
        }
        ui_keycap(c, x, y + 2, key);
        x += kw + 4;
        /* the small font's letters sit a pixel above its cell's middle */
        x = ui_text(c, x, y + 3 + ui_text_y(13, UI_FONT_SMALL), what, UI_LIGHT,
                    UI_EDGE, UI_FONT_SMALL, 1) + gap;
    }
    return 17 + lift;
}

void ui_def_bar(EidosUiCtx *c, int x, int y, int w, int h, int num, int den)
{
    u32 col, hi;
    int fw, r, g, b;

    ui_fill(c, x, y, w, h, UI_INK, 255);
    ui_fill(c, x + 1, y + 1, w - 2, h - 2, 0x313131u, 255);
    if (den <= 0 || num <= 0) {
        return;
    }
    if (num > den) {
        num = den;
    }
    fw = (int)(((long)(w - 2) * num) / den);
    col = num * 2 > den ? UI_HP_G : num * 5 > den ? UI_HP_Y : UI_HP_R;
    if (fw <= 0) {
        return;
    }
    r = (int)((col >> 16) & 255) + 60;
    g = (int)((col >> 8) & 255) + 60;
    b = (int)(col & 255) + 60;
    hi = ((u32)(r > 255 ? 255 : r) << 16) | ((u32)(g > 255 ? 255 : g) << 8) |
         (u32)(b > 255 ? 255 : b);
    ui_fill(c, x + 1, y + 1, fw, h - 2, col, 255);
    ui_fill(c, x + 1, y + 1, fw, 1, hi, 255);
}

/* Black and White's own type numbers (17 types, Fire = 9), then the
 * unknown mark (UI_TYPE_UNKNOWN). */
static const char *const k_type_name[18] = {
    "NORMAL", "FIGHTING", "FLYING", "POISON", "GROUND", "ROCK", "BUG", "GHOST",
    "STEEL", "FIRE", "WATER", "GRASS", "ELECTRIC", "PSYCHIC", "ICE",
    "DRAGON", "DARK", "???"
};

/* NORMAL and FIRE are sampled from the game's move screen; the rest are
 * the usual type colours until the game's own type palette is read. */
static const u32 k_type_color[18] = {
    0xACA494u, 0xC03028u, 0xA890F0u, 0xA040A0u, 0xE0C068u, 0xB8A038u, 0xA8B820u,
    0x705898u, 0xB8B8D0u, 0xF65231u, 0x6890F0u, 0x78C850u, 0xF8D030u,
    0xF85888u, 0x98D8D8u, 0x7038F8u, 0x705848u, 0x525252u
};

/* Move names the one-screen layout spells as later games do: Black and
 * White fit every name in 12 letters (DragonBreath, Hi Jump Kick); from X
 * and Y on they read in full.  Indexed by the game's move number. */
static const struct { u16 id; const char *name; } k_modern_moves[] = {
    { 3, "Double Slap" },    { 9, "Thunder Punch" },   { 11, "Vice Grip" },
    { 28, "Sand Attack" },   { 49, "Sonic Boom" },     { 61, "Bubble Beam" },
    { 76, "Solar Beam" },    { 77, "Poison Powder" },  { 84, "Thunder Shock" },
    { 108, "Smokescreen" },  { 120, "Self-Destruct" }, { 135, "Soft-Boiled" },
    { 136, "High Jump Kick" }, { 185, "Feint Attack" }, { 223, "Dynamic Punch" },
    { 225, "Dragon Breath" }, { 245, "Extreme Speed" }, { 246, "Ancient Power" },
    { 265, "Smelling Salts" }, { 297, "Feather Dance" }, { 320, "Grass Whistle" },
};

/* The game's spellings that are more than the modern ones squeezed. */
static const struct { u16 id; const char *old; } k_old_moves[] = {
    { 136, "Hi Jump Kick" }, { 185, "Faint Attack" }, { 265, "SmellingSalt" },
};

/* a and b the same letters, spaces, hyphens and capitals aside */
static int same_squeezed(const char *a, const char *b)
{
    for (;;) {
        while (*a == ' ' || *a == '-') a++;
        while (*b == ' ' || *b == '-') b++;
        if (*a == '\0' || *b == '\0') {
            return *a == *b;
        }
        if (tolower((unsigned char)*a) != tolower((unsigned char)*b)) {
            return 0;
        }
        a++;
        b++;
    }
}

const char *ui_move_name_modern(int id, const char *game_name)
{
    size_t i, k;

    if (game_name == NULL) {
        return NULL;
    }
    for (i = 0; i < sizeof(k_modern_moves) / sizeof(k_modern_moves[0]); i++) {
        if (k_modern_moves[i].id != id) {
            continue;
        }
        /* only over the English cartridge's own word: another language's
         * name, or a translation mod's, stays the game's */
        if (same_squeezed(game_name, k_modern_moves[i].name)) {
            return k_modern_moves[i].name;
        }
        for (k = 0; k < sizeof(k_old_moves) / sizeof(k_old_moves[0]); k++) {
            if (k_old_moves[k].id == id && strcmp(game_name, k_old_moves[k].old) == 0) {
                return k_modern_moves[i].name;
            }
        }
        return NULL;
    }
    return NULL;
}

/* (weak: the interface's tests link this file without the dex recipe) */
extern int ui_type_game_name(int type, char *out, int cap) __attribute__((weak));

const char *ui_type_name(int type)
{
    /* a type a mod adds (17 to 30): its name in the game's text, in
     * capitals as the game's own are here */
    static char added[14][24];
    int i;

    if (type >= 0 && type < 17) {
        return ui_tr(k_type_name[type]);
    }
    if (type >= 17 && type <= 30 && ui_type_game_name != NULL &&
        ui_type_game_name(type, added[type - 17], (int)sizeof added[0]) > 0) {
        for (i = 0; added[type - 17][i] != '\0'; i++) {
            added[type - 17][i] = (char)toupper((unsigned char)added[type - 17][i]);
        }
        return added[type - 17];
    }
    return "???";
}

u32 ui_type_color(int type)
{
    u32 rgb;

    if (type >= 0 && type < 17) {
        return k_type_color[type];
    }
    if (type == UI_TYPE_UNKNOWN) {
        return k_type_color[17];
    }
    return type >= 17 && bw_type_ui_color((u32)type, &rgb) ? rgb : UI_EDGE2;
}

void ui_def_type_tag(EidosUiCtx *c, int x, int y, int w, int type)
{
    u32 col = ui_type_color(type);
    u32 dark = ((col >> 17) & 0x7F) << 16 | ((col >> 9) & 0x7F) << 8 | ((col >> 1) & 0x7F);
    const char *name = ui_type_name(type);

    ui_tag(c, x, y, w, 13, 3, col);
    ui_text(c, x + (w - ui_text_w(name, UI_FONT_SMALL)) / 2,
            y + ui_text_y(13, UI_FONT_SMALL), name, UI_WHITE, (s32)dark,
            UI_FONT_SMALL, 1);
}

static const char *const k_status_name[7] = { "PSN", "PAR", "BRN", "SLP", "FRZ", "FNT", "PKRS" };
static const u32 k_status_color[7] = {
    0xA040A0u, 0xE6BE1Eu, 0xE65A28u, 0x8C8C8Cu, 0x5AC8E6u, 0x961428u, 0xC83CC8u
};

void ui_def_status_badge(EidosUiCtx *c, int x, int y, int status)
{
    u32 col, dark;
    const char *name;
    int tw, w;

    if (status < 0 || status > 6) {
        return;
    }
    col = k_status_color[status];
    dark = ((col >> 17) & 0x7F) << 16 | ((col >> 9) & 0x7F) << 8 | ((col >> 1) & 0x7F);
    name = ui_tr(k_status_name[status]);
    tw = ui_text_w(name, UI_FONT_SMALL);
    w = tw + 8 > 24 ? tw + 8 : 24;
    ui_tag(c, x, y, w, 11, 2, col);
    ui_text(c, x + (w - tw) / 2, y + ui_text_y(11, UI_FONT_SMALL), name, UI_WHITE,
            (s32)dark, UI_FONT_SMALL, 1);
}

void ui_def_scrollbar(EidosUiCtx *c, int x, int y, int h, int first, int shown,
                  int total, u32 accent)
{
    int th, ty, track = h - 2;

    ui_fill(c, x, y, 5, h, UI_INK, 255);
    ui_fill(c, x + 1, y + 1, 3, track, UI_BODY2, 255);
    if (total <= 0 || shown >= total) {
        th = track;
        ty = 0;
    } else {
        th = (int)((long)track * shown / total);
        if (th < 6) {
            th = 6;
        }
        if (th > track) {
            th = track;
        }
        ty = (int)((long)(track - th) * first / (total - shown));
        if (ty < 0) {
            ty = 0;
        }
        if (ty > track - th) {
            ty = track - th;
        }
    }
    ui_fill(c, x + 1, y + 1 + ty, 3, th, accent, 255);
}

/* ------------------------------------------------------------------ */
/* Rows, message, toast                                                */
/* ------------------------------------------------------------------ */

void ui_def_row(EidosUiCtx *c, int x, int y, int w, int h, int selected, int hover,
            const UiTheme *t)
{
    u32 fill = t->fill, edge = t->edge;

    if (selected) {
        fill = t->accent2;
        edge = t->accent;
    } else if (hover) {
        fill = t->accent2;      /* the selected look without the outline */
    }
    ui_panel(c, x, y, w, h, CUT_DEF, 4, fill, edge, 255);
}

int ui_def_row_label(EidosUiCtx *c, int x, int y, const char *label, int lit, int enabled, int font)
{
    (void)lit;
    return ui_text(c, x + 7, y, label, enabled ? UI_WHITE : UI_EDGE2, UI_EDGE, font, 1);
}

void ui_def_message(EidosUiCtx *c, int x, int y, int w, const char *utf8)
{
    ui_panel(c, x, y, w, 30, CUT_DEF, 6, UI_BODY, UI_EDGE, 215);
    ui_text(c, x + 10, y + ui_text_y(30, UI_FONT_LARGE), utf8, UI_WHITE, UI_EDGE,
            UI_FONT_LARGE, 1);
}

int ui_ff_glyph(EidosUiCtx *c, int x, int y, int h, u32 color, int a)
{
    int half = h / 2, i, k;

    for (k = 0; k < 2; k++) {
        for (i = 0; i < h; i++) {
            int len = half + 1 - (i < half ? half - i : i - half);

            ui_fill(c, x + k * (half + 1), y + i, len, 1, color, a);
        }
    }
    return 2 * (half + 1);
}

void ui_speed_label(char *out, int cap, int factor)
{
    if (factor <= 0) {
        snprintf(out, (size_t)cap, "MAX");
    } else {
        snprintf(out, (size_t)cap, "x%d", factor);
    }
}

/* Kosmos: the toast's dark panel with cut corners, its cyan edge, a cyan
 * fast-forward sign and the factor in white. */
void ui_def_speed_badge(EidosUiCtx *c, int x, int y, int centred, int factor)
{
    char label[8];
    int h = 20, tw, w;

    if (factor < 0) {
        /* off: the phone's button, the sign alone */
        w = 10 + 10 + 10;
        x -= centred ? w / 2 : w;
        ui_panel(c, x, y, w, h, CUT_DEF, 5, UI_BODY, UI_EDGE2, 165);
        ui_ff_glyph(c, x + 10, y + (h - 9) / 2, 9, UI_GREY, 255);
        return;
    }
    ui_speed_label(label, sizeof label, factor);
    tw = ui_text_w(label, UI_FONT_LARGE);
    w = 8 + 10 + 5 + tw + 9;
    x -= centred ? w / 2 : w;
    ui_panel(c, x, y, w, h, CUT_DEF, 5, UI_BODY, UI_CYAN, 235);
    ui_ff_glyph(c, x + 8, y + (h - 9) / 2, 9, UI_CYAN, 255);
    ui_text(c, x + 8 + 10 + 5, y + ui_text_y(h, UI_FONT_LARGE), label, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
}

void ui_def_toast(EidosUiCtx *c, int x, int y, const char *utf8, const UiImage *icon)
{
    int h = 22, tx = 8, w;

    if (icon != NULL && icon->h + 6 > h) {
        h = icon->h + 6;
    }
    w = ui_text_w(utf8, UI_FONT_LARGE) + 20 + (icon != NULL ? icon->w + 4 : 0);
    ui_panel(c, x, y, w, h, CUT_DEF, 5, UI_BODY, UI_CYAN, 235);
    if (icon != NULL) {
        ui_image(c, x + tx, y + (h - icon->h) / 2, icon, 1);
        tx += icon->w + 4;
    }
    ui_text(c, x + tx, y + ui_text_y(h, UI_FONT_LARGE), utf8, UI_WHITE, UI_EDGE,
            UI_FONT_LARGE, 1);
}

/* The pop-up's box: the two lines' widths and the sides (a style whose
 * box leans adds its lean: popup_w), one row per line that has text. */
int ui_def_popup_w(const char *title, const char *text)
{
    int a = title != NULL && title[0] != '\0' ? ui_text_w(title, UI_FONT_LARGE) : 0;
    int b = text != NULL && text[0] != '\0' ? ui_text_w(text, UI_FONT_LARGE) : 0;

    return (a > b ? a : b) + 28;
}

int ui_popup_h(const char *title, const char *text)
{
    int rows = (title != NULL && title[0] != '\0') + (text != NULL && text[0] != '\0');

    return 8 + 15 * (rows > 0 ? rows : 1);
}

void ui_def_popup(EidosUiCtx *c, int x, int y, int w, const char *title, const char *text)
{
    int h = ui_popup_h(title, text), ty = y + 4;

    ui_panel(c, x, y, w, h, UI_CUT_TL, 5, UI_BODY, UI_CYAN, 240);
    if (title != NULL && title[0] != '\0') {
        ui_text(c, x + 12, ty, title, UI_CYAN, UI_EDGE, UI_FONT_LARGE, 1);
        ty += 15;
    }
    if (text != NULL && text[0] != '\0') {
        ui_text(c, x + 12, ty, text, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    }
}

void ui_def_cursor_corners(EidosUiCtx *c, int x, int y, int w, int h, u32 color)
{
    const int arm = 5;
    int i;

    for (i = 0; i < 2; i++) {
        /* two passes: a black shadow one pixel out, then the colour */
        u32 col = i == 0 ? UI_INK : color;
        int o = i == 0 ? 1 : 0;

        ui_fill(c, x - o, y - o, arm + o, 2 + o, col, 255);                 /* TL */
        ui_fill(c, x - o, y - o, 2 + o, arm + o, col, 255);
        ui_fill(c, x + w - arm, y - o, arm + o, 2 + o, col, 255);           /* TR */
        ui_fill(c, x + w - 2, y - o, 2 + o, arm + o, col, 255);
        ui_fill(c, x + w - arm, y + h - 2, arm + o, 2 + o, col, 255);       /* BR */
        ui_fill(c, x + w - 2, y + h - arm, 2 + o, arm + o, col, 255);
        ui_fill(c, x - o, y + h - 2, arm + o, 2 + o, col, 255);             /* BL */
        ui_fill(c, x - o, y + h - arm, 2 + o, arm + o, col, 255);
    }
}

/* ------------------------------------------------------------------ */
/* Tabs and form controls                                              */
/* ------------------------------------------------------------------ */

int ui_def_tab(EidosUiCtx *c, int x, int y, const char *label, int selected,
           u32 accent, u32 accent2)
{
    int w = ui_text_w(label, UI_FONT_SMALL) + 16;

    ui_panel(c, x, y, w, 14, CUT_DEF, 4, selected ? accent2 : UI_BODY2,
             selected ? accent : UI_EDGE, 255);
    ui_text(c, x + 8, y + ui_text_y(14, UI_FONT_SMALL), label,
            selected ? UI_WHITE : UI_GREY, selected ? -1 : (s32)UI_EDGE,
            UI_FONT_SMALL, 1);
    return w;
}

void ui_def_pocket_tab(EidosUiCtx *c, int x, int y, int w, const char *label, int selected)
{
    ui_panel(c, x, y, w, 18, CUT_DEF, 4, selected ? UI_PINK : 0x3C0A1Au,
             selected ? UI_WHITE : UI_RED, 255);
    ui_text(c, x + 6, y + ui_text_y(18, UI_FONT_LARGE), label, UI_WHITE,
            selected ? (s32)UI_PINK2 : (s32)UI_RED2, UI_FONT_LARGE, 1);
}

void ui_def_toggle(EidosUiCtx *c, int x, int y, int on, u32 accent)
{
    ui_panel(c, x, y, 26, 12, CUT_DEF, 3, on ? UI_CYAN2 : UI_BODY2,
             on ? accent : UI_EDGE, 255);
    ui_fill(c, x + (on ? 15 : 3), y + 3, 8, 6, on ? UI_WHITE : UI_EDGE2, 255);
}

void ui_def_slider(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent)
{
    int fx, i, yy;

    if (den <= 0) {
        den = 1;
    }
    if (num < 0) {
        num = 0;
    }
    if (num > den) {
        num = den;
    }
    fx = (int)((long)(w - 2) * num / den);
    if (fx < 3) {
        fx = 3;
    }
    if (fx > w - 4) {
        fx = w - 4;
    }
    ui_fill(c, x, y + 3, w, 3, UI_INK, 255);
    ui_fill(c, x + 1, y + 4, w - 2, 1, UI_EDGE, 255);
    ui_fill(c, x + 1, y + 4, fx, 1, accent, 255);
    /* the knob: a box with a pointed bottom, white with a black outline */
    for (yy = 0; yy < 9; yy++) {
        int half = yy <= 6 ? 3 : (yy == 7 ? 1 : 0);

        for (i = -half; i <= half; i++) {
            int edge = yy == 0 || yy >= 7 || i == -half || i == half || yy == 6;
            put(c, x + fx + i, y + yy, tc(edge ? UI_INK : UI_WHITE), 255);
        }
    }
}

void ui_def_stepper(EidosUiCtx *c, int x, int y, int w, const char *value, u32 accent)
{
    int ty = ui_text_y(15, UI_FONT_LARGE);

    ui_panel(c, x, y, w, 15, CUT_DEF, 3, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 4, y + ty, "\xE2\x86\x90", accent, -1, UI_FONT_LARGE, 1);
    ui_text(c, x + w - 12, y + ty, "\xE2\x86\x92", accent, -1, UI_FONT_LARGE, 1);
    ui_text(c, x + (w - ui_text_w(value, UI_FONT_LARGE)) / 2, y + ty, value, UI_WHITE,
            UI_EDGE, UI_FONT_LARGE, 1);
}

void ui_def_field(EidosUiCtx *c, int x, int y, int w, const char *text, int room, u32 accent)
{
    int i, ty = ui_text_y(18, UI_FONT_LARGE), tx;

    ui_panel(c, x, y, w, 18, CUT_DEF, 4, UI_BODY, accent, 255);
    tx = ui_text(c, x + 6, y + ty, text, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    ui_fill(c, tx + 1, y + 3, 1, 11, accent, 255);
    for (i = 0; i < room; i++) {
        ui_line(c, tx + 5 + i * 7, y + 13, tx + 9 + i * 7, y + 13, UI_EDGE2, 255);
    }
}

void ui_def_key(EidosUiCtx *c, int x, int y, int w, const char *label, int selected, u32 accent)
{
    int tw = ui_text_w(label, UI_FONT_LARGE);

    if (w <= 0) {
        w = tw + 8 > 16 ? tw + 8 : 16;
    }
    ui_panel(c, x, y, w, 16, CUT_DEF, 3, selected ? UI_CYAN2 : UI_BODY2,
             selected ? accent : UI_EDGE, 255);
    ui_text(c, x + (w - tw) / 2, y + ui_text_y(16, UI_FONT_LARGE), label, UI_WHITE,
            selected ? (s32)SHADOW_SEL : (s32)UI_EDGE, UI_FONT_LARGE, 1);
}

typedef struct DialogLines {
    EidosUiCtx *c;
    int x, y, n;
} DialogLines;

static void dialog_line(void *user, const char *s, int len)
{
    DialogLines *d = (DialogLines *)user;

    text_n(d->c, d->x, d->y + d->n * 15 + 7, s, len, UI_WHITE, UI_EDGE, UI_FONT_LARGE);
    d->n++;
}

int ui_def_dialog(EidosUiCtx *c, int x, int y, int w, const char *msg,
              const char *const *choices, int n, int cur, u32 accent)
{
    int lines = ui_wrap(msg, w - 20, UI_FONT_LARGE, NULL, NULL);
    int h = 14 + 15 * lines + 26;
    const int cw = ui_dialog_choice_w(choices, n, 56);
    int i, bx;
    DialogLines d;

    ui_panel(c, x, y, w, h, CUT_DEF, 8, UI_BODY, UI_EDGE2, 255);
    d.c = c;
    d.x = x + 10;
    d.y = y;
    d.n = 0;
    ui_wrap(msg, w - 20, UI_FONT_LARGE, dialog_line, &d);
    bx = x + w - 10;
    for (i = n - 1; i >= 0; i--) {
        int sel = i == cur;

        bx -= cw;
        ui_dialog_box(i, bx, y + h - 24, cw, 18);
        ui_panel(c, bx, y + h - 24, cw, 18, CUT_DEF, 4, sel ? UI_CYAN2 : UI_BODY2,
                 sel ? accent : UI_EDGE, 255);
        ui_text(c, bx + (cw - ui_text_w(choices[i], UI_FONT_LARGE)) / 2,
                y + h - 24 + ui_text_y(18, UI_FONT_LARGE), choices[i], UI_WHITE,
                sel ? (s32)SHADOW_SEL : (s32)UI_EDGE, UI_FONT_LARGE, 1);
        bx -= 6;
    }
    return h;
}

void ui_def_progress(EidosUiCtx *c, int x, int y, int w, int num, int den, u32 accent)
{
    int fw, i;

    ui_fill(c, x, y, w, 6, UI_INK, 255);
    ui_fill(c, x + 1, y + 1, w - 2, 4, UI_BODY2, 255);
    if (den <= 0 || num <= 0) {
        return;
    }
    if (num > den) {
        num = den;
    }
    fw = (int)((long)(w - 2) * num / den);
    for (i = 1; i < fw; i++) {
        ui_fill(c, x + i, y + 1, 1, 4, ((i / 3) & 1) == 0 ? accent : UI_CYAN2, 255);
    }
}

void ui_def_spinner(EidosUiCtx *c, int x, int y, int frame, u32 accent)
{
    static const int dx[8] = { 4, 3, 0, -3, -4, -3, 0, 3 };
    static const int dy[8] = { 0, 3, 4, 3, 0, -3, -4, -3 };
    int i;

    for (i = 0; i < 8; i++) {
        u32 col = ((i - frame) & 7) < 3 ? accent : UI_EDGE;

        ui_fill(c, x + 6 + dx[i] - 1, y + 6 + dy[i] - 1, 2, 2, col, 255);
    }
}

void ui_def_page_dots(EidosUiCtx *c, int x, int y, int n, int cur, u32 accent)
{
    int i;

    for (i = 0; i < n; i++) {
        int px = x + i * 8;

        if (i == cur) {
            ui_fill(c, px, y, 6, 6, UI_INK, 255);
            ui_fill(c, px + 1, y + 1, 4, 4, accent, 255);
        } else {
            ui_fill(c, px + 1, y + 1, 4, 4, UI_INK, 255);
            ui_fill(c, px + 2, y + 2, 2, 2, UI_EDGE2, 255);
        }
    }
}

/* A small filled shape given as one [left, right] span per row, with a
 * 1 pixel outline (a pixel with an empty 4-neighbour). */
static void span_shape(EidosUiCtx *c, int x, int y, int rows, const int *l,
                       const int *r, u32 fill, u32 outline)
{
    int yy, xx;

    for (yy = 0; yy < rows; yy++) {
        for (xx = l[yy]; xx <= r[yy]; xx++) {
            int edge = xx == l[yy] || xx == r[yy] || yy == 0 || yy == rows - 1 ||
                       xx < l[yy - 1] || xx > r[yy - 1] || xx < l[yy + 1] ||
                       xx > r[yy + 1];

            put(c, x + xx, y + yy, tc(edge ? outline : fill), 255);
        }
    }
}

void ui_def_target_chevron(EidosUiCtx *c, int x, int y, u32 color)
{
    static const int l[7] = { 0, 1, 2, 3, 3, 4, 5 };
    int r[7], i;

    for (i = 0; i < 7; i++) {
        r[i] = 10 - l[i];
    }
    span_shape(c, x, y, 7, l, r, color, UI_INK);
}

void ui_def_party_balls(EidosUiCtx *c, int x, int y, const u8 *states, int n)
{
    int i;

    for (i = 0; i < n; i++) {
        int bx = x + i * 10, xx, yy;
        u32 top;

        if (states[i] == 3) {
            ui_ellipse(c, bx + 1, y + 1, 7, 7, UI_NONE, UI_EDGE2, 255);
            continue;
        }
        top = states[i] == 0 ? 0xE6283Cu : states[i] == 1 ? 0xE6BE1Eu : 0x525252u;
        for (yy = 0; yy < 9; yy++) {
            for (xx = 0; xx < 9; xx++) {
                u32 col;

                if (!in_ellipse(xx, yy, 9, 9)) {
                    continue;
                }
                if (!in_ellipse(xx - 1, yy, 9, 9) || !in_ellipse(xx + 1, yy, 9, 9) ||
                    !in_ellipse(xx, yy - 1, 9, 9) || !in_ellipse(xx, yy + 1, 9, 9) ||
                    yy == 4) {
                    col = UI_INK;
                } else {
                    col = yy < 4 ? top : UI_WHITE;
                }
                put(c, bx + xx, y + yy, tc(col), 255);
            }
        }
        put(c, bx + 4, y + 4, tc(UI_WHITE), 255);
    }
}

int ui_def_name_tag(EidosUiCtx *c, int x, int y, const char *name, u32 accent)
{
    int w = ui_text_w(name, UI_FONT_SMALL) + 12, i;

    ui_panel(c, x, y, w, 12, CUT_DEF, 3, UI_BODY, accent, 220);
    ui_text(c, x + 6, y + ui_text_y(12, UI_FONT_SMALL), name, UI_WHITE, -1,
            UI_FONT_SMALL, 1);
    for (i = 0; i < 4; i++) {
        ui_fill(c, x + (w - 7) / 2 + i, y + 12 + i, 7 - 2 * i, 1, accent, 255);
    }
    return w;
}

void ui_def_category_icon(EidosUiCtx *c, int x, int y, int kind)
{
    /* Stand-ins until the game's own three icons are read from its data. */
    u32 base = kind == 0 ? 0xC83C1Eu : kind == 1 ? 0x2846A0u : 0x6E6E6Eu;

    ui_fill(c, x, y, 16, 11, UI_INK, 255);
    ui_fill(c, x + 1, y + 1, 14, 9, base, 255);
    if (kind == 0) {
        static const int l[7] = { 6, 6, 4, 2, 4, 6, 6 };
        static const int r[7] = { 8, 8, 10, 12, 10, 8, 8 };
        int yy, xx;

        for (yy = 0; yy < 7; yy++) {
            for (xx = l[yy]; xx <= r[yy]; xx++) {
                put(c, x + xx + 1, y + yy + 2, tc(0xFFC83Cu), 255);
            }
        }
    } else if (kind == 1) {
        ui_ellipse(c, x + 3, y + 1, 10, 9, UI_NONE, 0x8CBEFFu, 255);
        ui_fill(c, x + 6, y + 4, 4, 3, 0xC8E6FFu, 255);
    } else {
        ui_ellipse(c, x + 4, y + 2, 8, 7, UI_NONE, UI_WHITE, 255);
        ui_fill(c, x + 4, y + 5, 8, 1, UI_WHITE, 255);
    }
}

void ui_def_stat_row(EidosUiCtx *c, int x, int y, int w, const char *name, int value,
                 int num, int den, u32 accent)
{
    char v[16];
    int bw = w - 92, fw, n = value, i = 0, j;
    char tmp[16];
    int ty = ui_text_y(15, UI_FONT_MEDIUM);

    ui_panel(c, x, y, w, 15, CUT_DEF, 3, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 6, y + ty, name, UI_GREY, UI_EDGE, UI_FONT_MEDIUM, 1);
    if (n < 0) {
        n = 0;
    }
    do {
        tmp[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n > 0 && i < 12);
    for (j = 0; j < i; j++) {
        v[j] = tmp[i - 1 - j];
    }
    v[i] = '\0';
    ui_text(c, x + 74 - ui_text_w(v, UI_FONT_MEDIUM), y + ty, v, UI_WHITE, UI_EDGE,
            UI_FONT_MEDIUM, 1);
    if (bw < 4) {
        return;
    }
    ui_fill(c, x + 84, y + 5, bw, 5, UI_INK, 255);
    if (den > 0 && num > 0) {
        fw = (int)((long)(bw - 2) * (num > den ? den : num) / den);
        if (fw < 1) {
            fw = 1;
        }
        ui_fill(c, x + 85, y + 6, fw, 3, accent, 255);
    }
}

void ui_def_icon_well(EidosUiCtx *c, int x, int y, int size, const UiImage *icon, int selected)
{
    ui_ellipse(c, x, y, size, size, UI_INK, UI_NONE, 255);
    ui_ellipse(c, x + 1, y + 1, size - 2, size - 2, selected ? UI_CYAN_EDGE : UI_EDGE2,
               UI_NONE, 255);
    ui_ellipse(c, x + 2, y + 2, size - 4, size - 4, UI_BODY, UI_NONE, 255);
    if (icon != NULL) {
        ui_image(c, x + (size - icon->w) / 2, y + (size - icon->h) / 2, icon, 1);
    }
}

void ui_def_gender(EidosUiCtx *c, int x, int y, int gender, int font)
{
    if (gender == 0) {
        ui_text(c, x, y, "\xE2\x99\x82", UI_MALE, SHADOW_DARK, font, 1);
    } else if (gender == 1) {
        ui_text(c, x, y, "\xE2\x99\x80", UI_FEMALE, SHADOW_DARK, font, 1);
    }
}

/* ------------------------------------------------------------------ */
/* Rows with content                                                   */
/* ------------------------------------------------------------------ */

void ui_def_menu_row(EidosUiCtx *c, int x, int y, int w, const char *label,
                 const UiImage *icon, int selected, int hover)
{
    const int h = 26;
    int sel = selected || hover;
    int ty = ui_text_y(h, UI_FONT_LARGE);

    if (sel) {
        panel_split(c, x, y, w, h, UI_CUT_TL | UI_CUT_BL, 6, UI_CYAN,
                    selected ? UI_CYAN_EDGE : UI_CYAN2, 255, UI_CYAN2, w / 2);
    } else {
        panel_split(c, x, y, w, h, UI_CUT_TL | UI_CUT_BL, 6, UI_BODY, UI_EDGE, 235,
                    0x1E1E1Eu, w / 2);
    }
    ui_icon_well(c, x + 6, y + 2, 22, icon, sel);
    ui_text(c, x + 34, y + ty, label, UI_WHITE, sel ? (s32)SHADOW_DARK : (s32)UI_EDGE,
            UI_FONT_LARGE, 1);
}

extern u32 FILE_UTIL_IsMailItem(u16 itemId) __attribute__((weak));

int ui_held_kind(u32 item)
{
    if (item == 0) {
        return 0;
    }
    if (FILE_UTIL_IsMailItem != NULL) {
        return FILE_UTIL_IsMailItem((u16)item) ? 2 : 1;
    }
    return item >= 137 && item <= 148 ? 2 : 1;
}

/* The game's party plate: the mark's cell 14 across and 21 down from the
 * icon's corner (ov091's plist_plate.c). */
void ui_held_mark_swap(EidosUiCtx *c, int icon_x, int icon_y, int kind, const u32 *swap)
{
    const UiImage *im = ui_held_icon(kind, swap);

    if (im != NULL) {
        ui_image(c, icon_x + 14, icon_y + 21, im, 1);
    }
}

/* The game's own colours. */
void ui_held_mark_game(EidosUiCtx *c, int icon_x, int icon_y, int kind)
{
    ui_held_mark_swap(c, icon_x, icon_y, kind, NULL);
}

/* Kosmos's: the jar's body in its teal (the lit buttons'), a navy edge, a
 * pale blue on the cap's side. */
void ui_held_mark(EidosUiCtx *c, int icon_x, int icon_y, int kind)
{
    static const u32 kosmos[4] = { 0x04182Cu, 0x9CD8F0u, UI_CYAN, UI_CYAN2 };

    ui_held_mark_swap(c, icon_x, icon_y, kind, kosmos);
}

void ui_def_party_row(EidosUiCtx *c, int x, int y, int w, int slot, const char *name,
                  int gender, int level, int hp, int maxhp, const UiImage *icon,
                  int selected)
{
    const int h = 30;
    char num[16], lv[48], hpn[24];
    int tw, hw, nx;

    num[0] = (char)('1' + slot);
    num[1] = '\0';
    if (name == NULL) {
        ui_panel(c, x, y, w, h, CUT_DEF, 5, 0x06182Cu, UI_NAVY, 200);
        ui_text(c, x + 10, y + ui_text_y(h, UI_FONT_LARGE), num, UI_EDGE2, -1, UI_FONT_LARGE, 1);
        ui_text(c, x + 40, y + ui_text_y(h, UI_FONT_LARGE), ui_tr("Empty"), UI_EDGE2, -1,
                UI_FONT_LARGE, 1);
        return;
    }
    ui_panel(c, x, y, w, h, CUT_DEF, 5, selected ? UI_NAVY2 : UI_NAVY,
             selected ? UI_SKY : 0x084A73u, 235);
    ui_fill(c, x + 2, y + 2, 13, h - 4, 0x04182Cu, 255);                  /* index strip */
    ui_text(c, x + 5, y + ui_text_y(h, UI_FONT_LARGE), num, UI_LIGHT, UI_EDGE,
            UI_FONT_LARGE, 1);
    if (icon != NULL) {
        ui_image(c, x + 16 + (22 - icon->w) / 2, y + (h - icon->h) / 2, icon, 1);
        /* what it holds, on the icon's feet (ui_party_row_held) */
        ui_held_mark(c, x + 16 + (22 - icon->w) / 2, y + (h - icon->h) / 2, ui_party_row_take_held());
    }
    {
        /* a long name in a narrow row (a tablet's canvas) would run into
         * the level: the small letters then, and cut before the level */
        int font = UI_FONT_LARGE, room = w - 40 - 9 - 2 - 8;
        EidosUiRect saved;

        if (level > 0) {
            room -= ui_text_w(ui_tr("Lv."), UI_FONT_SMALL) +
                    ui_text_w(level >= 100 ? "100" : level >= 10 ? "50" : "5", UI_FONT_SMALL);
        }
        if (ui_text_w(name, UI_FONT_LARGE) > room) {
            font = UI_FONT_SMALL;
        }
        ui_push(c, 0, 0, &saved);
        ui_clip(c, x + 40, y, room + 8, h);
        nx = ui_text(c, x + 40, y + (font == UI_FONT_LARGE ? 1 : 3), name, UI_WHITE, SHADOW_DARK, font, 1);
        ui_gender(c, nx + 3, y + (font == UI_FONT_LARGE ? 1 : 3), gender, font);
        ui_pop(c, 0, 0, &saved);
    }
    if (level <= 0) {
        return;                         /* an Egg: no level and no HP      */
    }
    {
        /* "Lv." in the game's language, then the level */
        snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), level);
    }
    tw = ui_text_w(lv, UI_FONT_SMALL);
    ui_text(c, x + w - 9 - tw, y + 3, lv, UI_LIGHT, SHADOW_DARK, UI_FONT_SMALL, 1);
    {
        int a = hp, b = maxhp, i = 0, j;
        char t[12];

        do {
            t[i++] = (char)('0' + a % 10);
            a /= 10;
        } while (a > 0 && i < 8);
        for (j = 0; j < i; j++) {
            hpn[j] = t[i - 1 - j];
        }
        hpn[i++] = '/';
        j = i;
        i = 0;
        do {
            t[i++] = (char)('0' + b % 10);
            b /= 10;
        } while (b > 0 && i < 8);
        for (; i > 0; i--) {
            hpn[j++] = t[i - 1];
        }
        hpn[j] = '\0';
    }
    hw = ui_text_w(hpn, UI_FONT_SMALL);
    ui_bar(c, x + 40, y + 19, w - 52 - hw, 4, hp, maxhp);
    ui_text(c, x + w - 9 - hw, y + 16, hpn, UI_LIGHT, SHADOW_DARK, UI_FONT_SMALL, 1);
}

static const int *g_plate_balls;
static u32 g_plate_balls_t;

void ui_plate_set_balls(const int *kinds, u32 t)
{
    g_plate_balls = kinds;
    g_plate_balls_t = t;
}

static int g_plate_caught;

void ui_plate_set_caught(int on)
{
    g_plate_caught = on != 0;
}

int ui_plate_caught(void)
{
    return g_plate_caught;
}

/* A plate's six balls from (x, y), 5 pixels each: red over white; yellow
 * for a status problem; greys for a fainted Pokemon; a dim dot for no
 * Pokemon.  Yours run right to left (the first at the right), as the game
 * lays its bars; each comes a moment after the one before. */
static void plate_balls(EidosUiCtx *c, int x, int y, int player)
{
    int i;

    for (i = 0; i < 6 && g_plate_balls != NULL; i++) {
        int kind = g_plate_balls[player ? 5 - i : i], bx = x + i * 7;
        u32 top = kind == 3 ? 0xF0B030u : kind == 2 ? 0x5A5E66u : 0xE8403Au;
        u32 bot = kind == 2 ? 0x8A9099u : 0xF4F4F4u;

        if (g_plate_balls_t < (u32)(4 + i * 3)) {
            continue;
        }
        if (kind == 0) {
            ui_fill(c, bx + 1, y + 1, 3, 3, UI_EDGE2, 255);
            continue;
        }
        ui_fill(c, bx + 1, y, 3, 1, top, 255);
        ui_fill(c, bx, y + 1, 5, 1, top, 255);
        ui_fill(c, bx, y + 2, 5, 1, UI_INK, 255);
        ui_fill(c, bx + 2, y + 2, 1, 1, bot, 255);
        ui_fill(c, bx, y + 3, 5, 1, bot, 255);
        ui_fill(c, bx + 1, y + 4, 3, 1, bot, 255);
    }
}

void ui_def_plate(EidosUiCtx *c, int x, int y, int w, const char *name, int gender,
              int level, int hp, int maxhp, int exp_num, int exp_den)
{
    int player = exp_den > 0;
    int h = player ? 32 : 24, nx, tw, i, j;
    /* the foe's balls stand at the end of its HP row, which gives them room */
    int room = !player && g_plate_balls != NULL ? 46 : 0;
    char lv[48], t[12];

    ui_panel(c, x, y, w, h, UI_CUT_TR | UI_CUT_BL, 6, UI_BODY, UI_EDGE, 225);
    nx = ui_text(c, x + 8, y + 1, name, UI_WHITE, SHADOW_DARK, UI_FONT_LARGE, 1);
    ui_gender(c, nx + 3, y + 1, gender, UI_FONT_LARGE);
    if (g_plate_caught) {
        /* already caught: the ball the Pokedex rows mark it with */
        u8 st = 0;

        ui_party_balls(c, nx + 3 + (gender == 0 || gender == 1 ? 10 : 0) + 3, y + 2, &st, 1);
    }
    /* "Lv." in the game's language ("N." in French), then the level */
    snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), level);
    tw = ui_text_w(lv, UI_FONT_SMALL);
    ui_text(c, x + w - 10 - tw, y + 2, lv, UI_LIGHT, SHADOW_DARK, UI_FONT_SMALL, 1);
    ui_text(c, x + 8, y + 14, ui_tr("HP"), UI_LIME, SHADOW_DARK, UI_FONT_SMALL, 1);
    if (!player) {
        ui_bar(c, x + 24, y + 16, w - 36 - room, 4, hp, maxhp);
        plate_balls(c, x + w - 12 - 41, y + 15, 0);
    } else {
        char hpn[24];
        int a = hp, b = maxhp, k;

        i = 0;
        do {
            t[i++] = (char)('0' + a % 10);
            a /= 10;
        } while (a > 0 && i < 8);
        for (j = 0; j < i; j++) {
            hpn[j] = t[i - 1 - j];
        }
        hpn[i] = '/';
        k = i + 1;
        i = 0;
        do {
            t[i++] = (char)('0' + b % 10);
            b /= 10;
        } while (b > 0 && i < 8);
        for (; i > 0; i--) {
            hpn[k++] = t[i - 1];
        }
        hpn[k] = '\0';
        /* the numbers after the bar, on its row; the EXP line along the
         * bottom, inside the cut corners */
        {
            int nw = ui_text_w(hpn, UI_FONT_SMALL), bw = w - 24 - nw - 8 - 12;
            int ex = x + 10, ew0 = w - 16, ew;

            ui_bar(c, x + 24, y + 16, bw, 4, hp, maxhp);
            ui_text(c, x + 24 + bw + 5, y + 14, hpn, UI_WHITE, SHADOW_DARK, UI_FONT_SMALL, 1);
            /* your balls under the bar, above the EXP line */
            plate_balls(c, x + 24, y + 21, 1);
            ui_fill(c, ex, y + h - 6, ew0, 2, UI_INK, 255);
            if (exp_num > 0) {
                ew = (int)((long)ew0 * (exp_num > exp_den ? exp_den : exp_num) / exp_den);
                ui_fill(c, ex, y + h - 6, ew, 1, UI_SKY, 255);
            }
        }
    }
}

/* A plate's condition badge, left of its level (ui_plate's first row);
 * badge as ui_status_badge counts (-1: none). */
void ui_def_plate_status(EidosUiCtx *c, int x, int y, int w, int level, int badge)
{
    char lv[48];
    int tw, bw;

    if (badge < 0) {
        return;
    }
    snprintf(lv, sizeof lv, "%s%d", ui_tr("Lv."), level);
    tw = ui_text_w(lv, UI_FONT_SMALL);
    bw = ui_text_w(k_status_name[badge], UI_FONT_SMALL) + 8;
    if (bw < 24) {
        bw = 24;
    }
    ui_status_badge(c, x + w - 10 - tw - 4 - bw, y + 3, badge);
}

void ui_def_cmd_button(EidosUiCtx *c, int x, int y, int w, int h, const char *label,
                   u32 color, int selected)
{
    u32 dark = ((color >> 16) / 3) << 16 | (((color >> 8) & 255) / 3) << 8 | ((color & 255) / 3);
    int tw = ui_text_w(label, UI_FONT_LARGE);

    ui_panel(c, x, y, w, h, CUT_DEF, 6, UI_BODY, selected ? UI_CURSOR : UI_EDGE, 235);
    {
        /* the colour strip, following the cut top-left corner: a row's
         * strip starts where the panel's inside starts on that row */
        int r;

        for (r = 3; r < h - 3; r++) {
            int left = 3 + (r < 8 ? 8 - r : 0);

            if (left < 8) {
                ui_fill(c, x + left, y + r, 8 - left, 1, color, 255);
            }
        }
    }
    ui_text(c, x + (w - tw) / 2 + 3, y + ui_text_y(h, UI_FONT_LARGE), label, color,
            (s32)dark, UI_FONT_LARGE, 1);
}

void ui_def_move_row(EidosUiCtx *c, int x, int y, int w, int type, const char *name,
                 int pp, int maxpp, int selected)
{
    const int h = 22;
    char s[24], cut[48];
    int i = 0, j, n, font;
    char t[12];

    if (name == NULL) {
        ui_panel(c, x, y, w, h, CUT_DEF, 6, UI_BODY2, UI_EDGE, 160);
        ui_text(c, x + 52, y + ui_text_y(h, UI_FONT_LARGE), "-", UI_EDGE2, -1, UI_FONT_LARGE, 1);
        return;
    }
    ui_panel(c, x, y, w, h, CUT_DEF, 6, UI_BODY, selected ? UI_CURSOR : UI_EDGE, 235);
    ui_type_tag(c, x + 5, y + (h - 13) / 2, 42, type);
    s[0] = 'P';
    s[1] = 'P';
    s[2] = ' ';
    j = 3;
    n = pp;
    do {
        t[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n > 0 && i < 8);
    for (; i > 0; i--) {
        s[j++] = t[i - 1];
    }
    s[j++] = '/';
    n = maxpp;
    i = 0;
    do {
        t[i++] = (char)('0' + n % 10);
        n /= 10;
    } while (n > 0 && i < 8);
    for (; i > 0; i--) {
        s[j++] = t[i - 1];
    }
    s[j] = '\0';
    name = ui_name_fit(cut, sizeof cut, name, w - 52 - 14 - ui_text_w(s, UI_FONT_SMALL), &font);
    ui_text(c, x + 52, y + ui_text_y(h, font), name, UI_WHITE, UI_EDGE, font, 1);
    ui_text(c, x + w - 10 - ui_text_w(s, UI_FONT_SMALL), y + ui_text_y(h, UI_FONT_SMALL), s,
            UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
}

int ui_def_item_row(EidosUiCtx *c, int x, int y, int w, const UiImage *icon,
                const char *name, int count, int selected)
{
    int h = 20, tx = 6;
    int ty;

    if (icon != NULL && icon->h + 6 > h) {
        h = icon->h + 6;
    }
    ty = ui_text_y(h, UI_FONT_LARGE);
    ui_panel(c, x, y, w, h, CUT_DEF, 4, selected ? UI_PINK2 : 0x3C0A1Au,
             selected ? UI_WHITE : UI_RED, 255);
    if (icon != NULL) {
        ui_image(c, x + 4, y + (h - icon->h) / 2, icon, 1);
        tx = 4 + icon->w + 3;
    }
    ui_text(c, x + tx, y + ty, name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
    if (count > 0) {
        char s[16], t[12];
        int i = 0, j = 0, n = count;

        s[j++] = '\xC3';
        s[j++] = '\x97';
        do {
            t[i++] = (char)('0' + n % 10);
            n /= 10;
        } while (n > 0 && i < 8);
        for (; i > 0; i--) {
            s[j++] = t[i - 1];
        }
        s[j] = '\0';
        ui_text(c, x + w - 8 - ui_text_w(s, UI_FONT_LARGE), y + ty, s, UI_WHITE, UI_RED2,
                UI_FONT_LARGE, 1);
    }
    return h;
}

void ui_def_dex_row(EidosUiCtx *c, int x, int y, int w, int number, const char *name,
                int state, int selected)
{
    char s[8];
    int ty = ui_text_y(18, UI_FONT_LARGE);

    ui_panel(c, x, y, w, 18, CUT_DEF, 4, selected ? 0x285014u : UI_BODY2,
             selected ? UI_LIME : UI_EDGE, 255);
    if (state == 2) {
        u8 st = 0;

        ui_party_balls(c, x + 7, y + 4, &st, 1);
    } else if (state == 1) {
        ui_ellipse(c, x + 6, y + 4, 10, 10, UI_NONE, UI_LIGHT, 255);
    }
    s[0] = (char)('0' + (number / 100) % 10);
    s[1] = (char)('0' + (number / 10) % 10);
    s[2] = (char)('0' + number % 10);
    s[3] = '\0';
    ui_text(c, x + 24, y + ty, s, selected ? UI_LIME : UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
    if (name != NULL && state != 0) {
        ui_text(c, x + 50, y + ty, name, UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
    } else {
        ui_text(c, x + 50, y + ty, "?????", UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
    }
}

void ui_def_info_row(EidosUiCtx *c, int x, int y, int w, const char *label, const char *value)
{
    int room = w - 12 - 6, vf = UI_FONT_LARGE, lf = UI_FONT_LARGE;

    /* side by side: a value too long for the row takes the small letters,
     * then the label too */
    if (ui_text_w(label, lf) + ui_text_w(value, vf) > room) {
        vf = UI_FONT_SMALL;
    }
    if (ui_text_w(label, lf) + ui_text_w(value, vf) > room) {
        lf = UI_FONT_SMALL;
    }

    ui_panel(c, x, y, w, 15, CUT_DEF, 3, UI_BODY2, UI_EDGE, 255);
    ui_text(c, x + 6, y + ui_text_y(15, lf), label, UI_GREY, UI_EDGE, lf, 1);
    ui_text(c, x + w - 6 - ui_text_w(value, vf), y + ui_text_y(15, vf), value, UI_WHITE,
            UI_EDGE, vf, 1);
}
