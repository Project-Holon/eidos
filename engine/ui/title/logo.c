/*
 * engine/ui/title/logo.c -- the game's logo, read from its data.
 */

#include "title.h"

u8 *g_title_logo_px;           /* LOGO_BYTES, taken at the first load (the 32-bit program's room) */
static UiImage g_logo;
int g_title_logo_have;         /* 0 not tried, 1 loaded, -1 failed */

void title_logo_load(void)
{
    BwArcFile arc;
    u8 *chr = NULL, *scr = NULL, *pal = NULL;
    u32 chr_n = 0, scr_n = 0, pal_n = 0;
    G2dNcgr ncgr;
    G2dNscr nscr;
    G2dPalette colors = { NULL, 0 };
    int have_ncgr = 0, have_nscr = 0;
    u32 tx, ty;
    static u32 gen;

    if (gen != eidos_ui_data_generation()) {
        gen = eidos_ui_data_generation();   /* the other version's logo */
        g_title_logo_have = 0;
    }
    if (g_title_logo_have != 0) {
        return;
    }
    g_title_logo_have = -1;
    if (g_title_logo_px == NULL && (g_title_logo_px = (u8 *)malloc(LOGO_BYTES)) == NULL) {
        return;
    }
    g_logo.rgba = g_title_logo_px;
    if (bw_arc_open(&arc, LOGO_ARC) != 0) {
        return;
    }
    chr = g2d_arc_member(&arc, 0, &chr_n);
    scr = g2d_arc_member(&arc, 1, &scr_n);
    pal = g2d_arc_member(&arc, 2, &pal_n);
    bw_arc_close(&arc);
    have_ncgr = chr != NULL && g2d_ncgr_parse(&ncgr, chr, chr_n) == 0;
    have_nscr = scr != NULL && g2d_nscr_parse(&nscr, scr, scr_n) == 0;
    if (have_ncgr && have_nscr && pal != NULL && g2d_palette_append_nclr(&colors, pal, pal_n) == 0
        && ncgr.bytes_per_tile == 64) {
        memset(g_title_logo_px, 0, LOGO_BYTES);
        for (ty = 0; ty < nscr.tiles_high && ty * 8 < LOGO_H; ty++) {
            for (tx = 0; tx < nscr.tiles_wide && tx * 8 < LOGO_W; tx++) {
                u16 e = nscr.entries[ty * nscr.tiles_wide + tx];
                u8 px[64];
                int i;

                g2d_bg_tile(&ncgr, G2D_SCR_TILE(e), G2D_SCR_HFLIP(e), G2D_SCR_VFLIP(e), px);
                for (i = 0; i < 64; i++) {
                    u8 *q = g_title_logo_px + ((size_t)(ty * 8 + (u32)(i / 8)) * LOGO_W
                                         + tx * 8 + (u32)(i % 8)) * 4;

                    if (px[i] != 0 && px[i] < colors.count) {
                        q[0] = colors.colors[px[i]].r;
                        q[1] = colors.colors[px[i]].g;
                        q[2] = colors.colors[px[i]].b;
                        q[3] = 255;
                    }
                }
            }
        }
        g_logo.w = LOGO_W;
        g_logo.h = LOGO_H;
        g_title_logo_have = 1;
    }
    if (have_ncgr) {
        g2d_ncgr_free(&ncgr);
    }
    if (have_nscr) {
        g2d_nscr_free(&nscr);
    }
    g2d_palette_free(&colors);
    free(chr);
    free(scr);
    free(pal);
}

/* The logo's box in the source: the rows and columns that hold pixels. */
int title_logo_bounds(int *x0, int *y0, int *x1, int *y1)
{
    int x, y, a = LOGO_W, b = LOGO_H, c = -1, d = -1;

    title_logo_load();
    if (g_title_logo_have != 1) {
        return 0;
    }
    for (y = 0; y < LOGO_H; y++) {
        for (x = 0; x < LOGO_W; x++) {
            if (g_title_logo_px[((size_t)y * LOGO_W + (size_t)x) * 4 + 3] != 0) {
                a = x < a ? x : a;
                b = y < b ? y : b;
                c = x > c ? x : c;
                d = y > d ? y : d;
            }
        }
    }
    if (c < a || d < b) {
        return 0;
    }
    *x0 = a;
    *y0 = b;
    *x1 = c + 1;
    *y1 = d + 1;
    return 1;
}

/* Draw the logo scaled to width w (a box filter, so it stays crisp), top
 * left at (x, y).  Returns the height drawn. */
int title_logo_draw(EidosUiCtx *c, int x, int y, int w, int alpha)
{
    /* (400 x 260 pixels from the heap: as a static array its 406 KB counted
     * against the 32-bit program's room below the DS memory,
     * cmake/check_image.cmake) */
    static u8 *out;
    /* what `out` holds: the logo is the same picture frame after frame, so
     * it is scaled again only when its place in the source, its size or its
     * alpha changes */
    static int c_bx0 = -1, c_by0, c_sw, c_sh, c_dw, c_dh, c_alpha;
    static u32 c_gen;       /* (or the game's data: the two versions' logos have the same box) */
    UiImage im;
    int bx0, by0, bx1, by1, sw, sh, dw, dh, ox, oy;

    if (!title_logo_bounds(&bx0, &by0, &bx1, &by1)) {
        return 0;
    }
    if (out == NULL) {
        out = (u8 *)calloc((size_t)400 * 260, 4);
        if (out == NULL) {
            return 0;
        }
    }
    sw = bx1 - bx0;
    sh = by1 - by0;
    dw = ui_clamp(w, 16, 400);
    dh = sh * dw / sw;
    if (dh > 260) {
        dh = 260;
    }
    if (c_bx0 != bx0 || c_by0 != by0 || c_sw != sw || c_sh != sh
        || c_dw != dw || c_dh != dh || c_alpha != alpha || c_gen != eidos_ui_data_generation()) {
        c_gen = eidos_ui_data_generation();
        for (oy = 0; oy < dh; oy++) {
            for (ox = 0; ox < dw; ox++) {
                int sx0 = bx0 + ox * sw / dw, sx1 = bx0 + (ox + 1) * sw / dw;
                int sy0 = by0 + oy * sh / dh, sy1 = by0 + (oy + 1) * sh / dh;
                int xx, yy, n = 0, na = 0, r = 0, g = 0, b = 0;
                u8 *q = out + ((size_t)oy * (size_t)dw + (size_t)ox) * 4;

                if (sx1 <= sx0) sx1 = sx0 + 1;
                if (sy1 <= sy0) sy1 = sy0 + 1;
                for (yy = sy0; yy < sy1; yy++) {
                    for (xx = sx0; xx < sx1; xx++) {
                        const u8 *p = g_title_logo_px + ((size_t)yy * LOGO_W + (size_t)xx) * 4;

                        n++;
                        if (p[3] != 0) {
                            na++;
                            r += p[0];
                            g += p[1];
                            b += p[2];
                        }
                    }
                }
                if (na == 0) {
                    q[0] = q[1] = q[2] = q[3] = 0;
                } else {
                    q[0] = (u8)(r / na);
                    q[1] = (u8)(g / na);
                    q[2] = (u8)(b / na);
                    q[3] = (u8)(255 * na / n * alpha / 255);
                }
            }
        }
        c_bx0 = bx0;
        c_by0 = by0;
        c_sw = sw;
        c_sh = sh;
        c_dw = dw;
        c_dh = dh;
        c_alpha = alpha;
    }
    im.w = dw;
    im.h = dh;
    im.rgba = out;
    ui_image(c, x, y, &im, 1);
    return dh;
}
