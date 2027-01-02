/*
 * games/bw2/themes/plasma/pc_parts.h -- the measures and pieces that the PC
 * page (pc.c) and what opens over it (pc_open.c) share.
 */
#ifndef BW2_THEMES_PLASMA_PC_PARTS_H
#define BW2_THEMES_PLASMA_PC_PARTS_H

#include "plasma.h"

#define PC_RED 0xE83840u        /* the chosen one's strip and frame        */
#define PC_BLUE 0x3088F0u
#define PC_GOLD 0xF0B400u
#define PC_FULL 0xE04848u       /* a box with no place left                */
#define PC_BOX_RGB 0x3C78D0u    /* the field when no Pokemon is shown      */
#define PC_DARK 0x06080Cu

#define PC_COLS 6
#define PC_ROWS 5

/* Everything stands between copies of the page's line: Horos has the box, the party and the field side by side, Helix the
 * field, the box and a lane for the ways to pick up, with the party as the box's foot row. */
typedef struct PcPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiPcPage *m;
    PlLine line;
    float w, foot;              /* the page's right end and the row it ends at */
    float x0, cw, ch;           /* the first column, a place               */
    float xl, xr, low;          /* the box: from, to, its foot             */
    float d;                    /* Horos: where the field begins           */
} PcPage;

/* A place's middle; for a row of its own height as well. */
float pc_cell_x(const PcPage *p, int i, float y);
/* A Pokemon's icon with what it holds, its middle at (x, y); dark: it is not meant. */
void pc_icon(const PcPage *p, const UiImage *icon, int held, float x, float y, int thirds, int dark);
/* The part of a box's wallpaper from row a to b between two copies of the line; the picture fills the box. */
void pc_wall(const PcPage *p, const UiImage *wall, u32 hue, float x0, float x1, float top, float low, float a, float b, float l, float r);
/* The frame of the chosen place. */
void pc_frame(const PcPage *p, float l, float r, float a, float b, u32 rgb);
/* The line between two rows or columns of a list. */
void pc_grid_lines(const PcPage *p, float x0, float w, int cols, float top, float h, int rows);
void pc_words(const PcPage *p, float x, float y, const char *s, int on, int thirds);

/* What is open over the box (pc_open.c). */
void pc_menu(const PcPage *p);
void pc_box_list(const PcPage *p);
void pc_wallpapers(const PcPage *p);
/* How many wallpapers a page shows; which page is open, of how many. */
int pc_wall_page(const PcPage *p, int *at, int *pages);
/* The filter's conditions in the field's place, and the choices of one in the box's. */
void pc_filter(const PcPage *p);
void pc_choices(const PcPage *p);

#endif
