/*
 * games/bw2/themes/pictures.c -- the themes' pictures from the player's data
 * (pictures.h).
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "pictures.h"
#include "type_icons.h"
#include "ui.h"

enum { KIND_CELL, KIND_TILES };

static const struct Row {
    const char *name;
    u16 archive, chr, pal, row;
    u16 bank, cell;                 /* KIND_CELL */
    s16 x, y, w, h;                 /* the part (w 0: all of it), or first tile, 0, across, down */
    u8 kind;
} k_row[] = {
#define CUT(n, a, c, p, r, b, e, x, y, w, h) { n, a, c, p, r, b, e, x, y, w, h, KIND_CELL },
#define CELL(n, a, c, p, r, b, e) CUT(n, a, c, p, r, b, e, 0, 0, 0, 0)
#define TILES(n, a, c, p, r, f, w, h) { n, a, c, p, r, 0, 0, f, 0, w, h, KIND_TILES },
#include "pictures.inc"
#undef CELL
#undef CUT
#undef TILES
};

#define ROWS ((int)(sizeof k_row / sizeof k_row[0]))

static struct { const UiImage *im; int asked; } g_kept[sizeof k_row / sizeof k_row[0]];
static u32 g_kept_of;               /* the data they are from (eidos_ui_data_generation) */

/* The part of a picture; the whole is freed. */
static const UiImage *cut(const UiImage *all, const struct Row *r)
{
    UiImage *im;
    u8 *px;
    int y;

    if (all == NULL || r->w == 0) {
        return all;
    }
    im = (UiImage *)malloc(sizeof *im);
    px = (u8 *)malloc((size_t)r->w * (size_t)r->h * 4u);
    if (im == NULL || px == NULL || r->x + r->w > all->w || r->y + r->h > all->h) {
        free(im);
        free(px);
        ui_picture_free(all);
        return NULL;
    }
    for (y = 0; y < r->h; y++) {
        memcpy(px + (size_t)y * (size_t)r->w * 4u, all->rgba + ((size_t)(r->y + y) * (size_t)all->w + (size_t)r->x) * 4u,
               (size_t)r->w * 4u);
    }
    ui_picture_free(all);
    im->w = r->w;
    im->h = r->h;
    im->rgba = px;
    return im;
}

#define GAME_TYPES 17
#define ADDED_TYPES 14              /* (types 17 to 30, sdk/type_icons.c) */

/* The picture of a type a mod added: its own icon, or Normal's as the game
 * shows then. */
static const UiImage *added_type(int type)
{
    static struct { const UiImage *im; int asked; } kept[ADDED_TYPES];
    static u32 kept_of;
    u32 member;
    u16 colours[2];
    int i;

    if (kept_of != eidos_ui_data_generation()) {
        kept_of = eidos_ui_data_generation();
        for (i = 0; i < ADDED_TYPES; i++) {
            ui_picture_free(kept[i].im);
            kept[i].im = NULL;
            kept[i].asked = 0;
        }
    }
    i = type - GAME_TYPES;
    if (i >= ADDED_TYPES) {
        return NULL;
    }
    if (!kept[i].asked) {
        kept[i].asked = 1;
        if (bw_type_icon_member((u32)type, &member, colours)) {
            kept[i].im = ui_member_tiles_own("a/0/8/2", member, 33, 0, 0, 4, 2, colours, 2);
        }
    }
    return kept[i].im != NULL ? kept[i].im : bw2_picture("type-0");
}

const UiImage *bw2_picture(const char *name)
{
    int i;

    if (strncmp(name, "type-", 5) == 0 && (i = atoi(name + 5)) >= GAME_TYPES) {
        return added_type(i);
    }

    if (g_kept_of != eidos_ui_data_generation()) {
        g_kept_of = eidos_ui_data_generation();
        for (i = 0; i < ROWS; i++) {
            ui_picture_free(g_kept[i].im);
            g_kept[i].im = NULL;
            g_kept[i].asked = 0;
        }
    }
    for (i = 0; i < ROWS; i++) {
        const struct Row *r = &k_row[i];

        if (strcmp(r->name, name) != 0) {
            continue;
        }
        if (!g_kept[i].asked) {
            char path[16];

            g_kept[i].asked = 1;
            snprintf(path, sizeof path, "a/%d/%d/%d", r->archive / 100, r->archive / 10 % 10, r->archive % 10);
            g_kept[i].im = r->kind == KIND_TILES ? ui_member_tiles(path, r->chr, r->pal, r->row, (u32)r->x, r->w, r->h)
                                                 : cut(ui_member_cell(path, r->chr, r->pal, r->bank, r->cell, r->row), r);
            if (g_kept[i].im == NULL) {
                fprintf(stderr, "eidos: theme picture %s: not in the data (%s, %d)\n", name, path, r->chr);
            }
        }
        return g_kept[i].im;
    }
    {
        static char said[256];      /* the names with no row, each logged once */
        const size_t at = strlen(said);

        if (strstr(said, name) == NULL && at + strlen(name) + 2 < sizeof said) {
            snprintf(said + at, sizeof said - at, "%s ", name);
            fprintf(stderr, "eidos: theme picture %s: no row in pictures.inc\n", name);
        }
    }
    return NULL;
}
