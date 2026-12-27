/*
 * engine/g2d/sheet_pages.h -- a Pokemon's battle sheet of more than one page
 * (engine/g2d/sheet_pages.c).
 */

#ifndef EIDOS_G2D_SHEET_PAGES_H
#define EIDOS_G2D_SHEET_PAGES_H

#include "types.h"

#define G2D_PAGE_W      256u
#define G2D_PAGE_H      128u
#define G2D_PAGE_PITCH  128u            /* bytes a row, 4 bits a pixel       */
#define G2D_PAGE_BYTES  0x4000u
#define G2D_PAGES_MAX   256u
#define G2D_NCEC_HEAD   12u             /* the cell file (NCEC): its header  */
#define G2D_NCEC_CELL   48u             /* ... and one cell                  */

typedef struct G2dPages {
    const u8 *px;                       /* page 0, inside the sheet's bytes  */
    u32       count;
} G2dPages;

/* One picture: its place in the sheet, and its corner from the sprite's own
 * place (y down).  w 0: an empty cell. */
typedef struct G2dPageRect {
    u16 page, s, t, w, h;
    s16 x, y;
} G2dPageRect;

/*
 * What a sheet (a decompressed NCGR) is: 0 for one that fits a page, which is
 * none of this file's business; the number of pages; or -1 for a longer one
 * that cannot be used, with the reason in *why.
 */
int g2d_pages_open(G2dPages *p, const u8 *ncgr, u32 size, const char **why);

/* The picture of one 48-byte cell of the NCEC, in a sheet of `pages` pages.
 * Returns 0, or -1 with the reason in *why. */
int g2d_pages_cell(const u8 *cell, u32 pages, G2dPageRect *out, const char **why);

/* The mosaic of arm9 mcss.c MCSS_ApplyMosaic over one picture of a page
 * (`mosaic` 1..15: blocks of mosaic + 1 pixels). */
void g2d_page_mosaic(u8 *page, const G2dPageRect *r, u32 mosaic);

#endif
