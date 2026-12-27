/*
 * engine/g2d/sheet_pages.c -- a Pokemon's battle sheet of more than one page.
 *
 * The game's own sheet (a/0/0/4, member +2 the front's, +11 the back's) is a
 * linear picture of 256 x 128 with 16 colours: the 16 KB of texture memory a
 * sprite has.  A mod's may be N such pages, one under the other, up to 256:
 * an NCGR 32 tiles wide and 16 * N high.  Each cell is then one whole
 * picture, and the body rectangle of the cell file (NCEC, member +8 and +17)
 * says where it is, s and t in pixels over the whole sheet; the cell bank's
 * OBJ tile numbers reach only the first 1024 tiles, so nothing here reads
 * them.  No picture crosses a page, and none has an eye rectangle.
 *
 * The rules are here, without the game and without a file, for the three
 * that need them: the game's sprites (sdk/mcss_pages.c), our own screens'
 * (engine/g2d/rig.c) and the test (tests/test_sheet_pages.c).
 */

#include <string.h>

#include "g2d.h"
#include "sheet_pages.h"

int g2d_pages_open(G2dPages *p, const u8 *ncgr, u32 size, const char **why)
{
    G2dNcgr g;
    u32 bytes;

    p->px = NULL;
    p->count = 0;
    if (g2d_ncgr_parse_head(&g, ncgr, size) != 0) {
        return 0;                       /* not a sheet: the caller's own reader says so */
    }
    bytes = g.sentinel_dims ? 0u : (u32)g.tile_num_x * g.tile_num_y * g.bytes_per_tile;
    if (g.tile_data_size <= G2D_PAGE_BYTES && bytes <= G2D_PAGE_BYTES) {
        return 0;
    }
    if (g.sentinel_dims || g.tile_num_x * 8u != G2D_PAGE_W || g.pixel_fmt != G2D_NCGR_FMT_4BPP || g.char_format != 1) {
        *why = "the sheet is longer than a page and not a linear 16-colour picture 256 pixels wide";
        return -1;
    }
    if (g.tile_num_y * 8u % G2D_PAGE_H != 0) {
        *why = "the sheet's height is not whole pages of 128 pixels";
        return -1;
    }
    if (g.tile_num_y * 8u / G2D_PAGE_H > G2D_PAGES_MAX) {
        *why = "the sheet has more than 256 pages";
        return -1;
    }
    if (g.tile_data_size != bytes) {
        *why = "the sheet's pixels are not as many as its height says";
        return -1;
    }
    p->px = g.tile_data;
    p->count = g.tile_num_y * 8u / G2D_PAGE_H;
    return (int)p->count;
}

int g2d_pages_cell(const u8 *cell, u32 pages, G2dPageRect *out, const char **why)
{
    s32 v[6];
    u32 i;

    memset(out, 0, sizeof(*out));
    for (i = 0; i < 6; i++) {
        v[i] = (s32)bw_rd32(cell + i * 4u);     /* x, y, w, h, s, t in 20.12 */
    }
    if (bw_rd32(cell + 32u) != 0) {
        *why = "a picture has an eye rectangle";
        return -1;
    }
    if (v[2] == 0 || v[3] == 0) {
        return 0;
    }
    for (i = 2; i < 6; i++) {
        if (v[i] < 0 || (v[i] & 0xFFF) != 0) {
            *why = "a picture's rectangle is not in whole pixels";
            return -1;
        }
        v[i] >>= 12;
    }
    if ((u32)v[5] / G2D_PAGE_H >= pages) {
        *why = "a picture is past the sheet's end";
        return -1;
    }
    if ((u32)v[4] + (u32)v[2] > G2D_PAGE_W || (u32)v[5] % G2D_PAGE_H + (u32)v[3] > G2D_PAGE_H) {
        *why = "a picture crosses the edge of a page";
        return -1;
    }
    out->page = (u16)((u32)v[5] / G2D_PAGE_H);
    out->t = (u16)((u32)v[5] % G2D_PAGE_H);
    out->s = (u16)v[4];
    out->w = (u16)v[2];
    out->h = (u16)v[3];
    /* the corner is in the sprite's units, 16 pixels each, y up */
    out->x = (s16)((v[0] + 0x80) >> 8);
    out->y = (s16)-((v[1] + 0x80) >> 8);
    return 0;
}

/* The game's loops: each block takes the first colour in it that is not
 * transparent.  (It finds the colour with the column's own low bit, not the
 * pixel's, which reads the neighbour where a block starts on an odd pixel.
 * Kept, so that a long sheet's mosaic is the same as a short one's.) */
void g2d_page_mosaic(u8 *page, const G2dPageRect *r, u32 mosaic)
{
    const u32 size = mosaic + 1u;
    u32 bx, by, x, y;

    for (by = 0; by < r->h; by += size) {
        for (bx = 0; bx < r->w; bx += size) {
            const u32 bw = bx + size > r->w ? r->w - bx : size;
            const u32 bh = by + size > r->h ? r->h - by : size;
            u32 c = 0;

            for (y = 0; y < bh && c == 0; y++) {
                for (x = 0; x < bw && c == 0; x++) {
                    const u8 b = page[(r->t + by + y) * G2D_PAGE_PITCH + (r->s + bx + x) / 2u];

                    c = (x & 1u) != 0 ? (u32)b >> 4 : b & 15u;
                }
            }
            for (y = 0; y < bh; y++) {
                for (x = 0; x < bw; x++) {
                    const u32 at = r->s + bx + x;
                    u8 *b = &page[(r->t + by + y) * G2D_PAGE_PITCH + at / 2u];

                    *b = (at & 1u) != 0 ? (u8)((*b & 0x0Fu) | c << 4) : (u8)((*b & 0xF0u) | c);
                }
            }
        }
    }
}
