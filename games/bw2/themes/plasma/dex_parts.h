/*
 * games/bw2/themes/plasma/dex_parts.h -- what the Pokedex's pages share:
 * the list (dex.c), an entry (dex_entry.c) and the search (dex_search.c).
 */
#ifndef BW2_THEMES_PLASMA_DEX_PARTS_H
#define BW2_THEMES_PLASMA_DEX_PARTS_H

#include "plasma.h"

#define DX_RED 0xE82C3Cu        /* the page's colour                       */
#define DX_NONE 0x50545Eu       /* the field of one that was not seen      */
#define DX_FAR 150.0f

typedef struct DxPage {
    EidosUiCtx *c;
    const PlSet *s;
    UiDexPage *m;
    PlLine line;
    float x, xr;                /* the line, and the right end of what stands beside it */
    float w, end, foot;         /* the page's right end, how far the ground goes, the page's foot */
} DxPage;

UiPageMon dx_mon(int species, int form, int gender, int shiny, const UiImage *icon);
/* The shown one on its field, its feet `up` over the page's foot. */
enum { DX_PLAIN, DX_DARK, DX_EMPTY };         /* DX_DARK: only its shape, DX_EMPTY: nobody */
void dx_field(const DxPage *p, float up, int how);
/* Its number, name, kind and types over it. */
void dx_name(const DxPage *p, int ball);
void dx_centred(const DxPage *p, float mid, float y, const char *s, u32 ink, s32 shadow, int thirds);
u32 dx_shown_key(const UiDexPage *m);
/* A row of the page to its right end (Horos), or to `right` where Helix's last lane ends. */
UiSpot dx_spot(const DxPage *p, float l, float r, float y0, float y1);
void dx_ground(const DxPage *p, float l, float r, float y0, float y1);

/* An entry's pages and the new entry; the search. */
void dx_entry(const DxPage *p);
void dx_search(const DxPage *p);

#endif
