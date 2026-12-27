/*
 * engine/world/shade/shade.h -- light and shade on the battle's sprites (docs/sprite-shading.md).
 *
 * A sheet's shading says, for each texel, which slots of the sprite's own palette it takes in the light and in the
 * shade and how they are mixed, for one direction of the light.  It holds no colours.  This header is for the rest of the
 * port; figure.h and people.h are the builder's own.
 */
#ifndef EIDOS_SHADE_H
#define EIDOS_SHADE_H

#include <stddef.h>

#include "types.h"

#define SHADE_W 256
#define SHADE_H 128
#define SHADE_TEXELS (SHADE_W * SHADE_H)
#define SHADE_DIRS 64           /* 4 heights of the light x 16 turns round the sprite */

/* A sprite's files (members of a/0/0/4, a/0/7/2 or a/0/7/3), as they are in the archive. */
enum { SHADE_SHEET, SHADE_CELL_ANIM, SHADE_MULTI_CELL, SHADE_MULTI_ANIM, SHADE_HEADER, SHADE_FIGURE, SHADE_PALETTE = SHADE_FIGURE,
       SHADE_FILES };

typedef struct ShadeFiles {
    struct { u8 *p; u32 n; } f[SHADE_FILES];
} ShadeFiles;

/* Which recipe: kind 0 a Pokemon of a/0/0/4 (num: its block of 20 members), 1 a trainer (num: its block of 8). */
typedef struct ShadeWho {
    u8 kind, back, female;
    u16 num;
} ShadeWho;

/* How a texel's two slots are mixed (a pen's `how`), and what light falls on it (`light`). */
enum { SHADE_LIT, SHADE_HALF, SHADE_DARK, SHADE_DEEP, SHADE_LINE };
enum { SHADE_IN_LIGHT, SHADE_IN_SHADE, SHADE_OF_ITS_OWN };
typedef struct ShadePen { u8 lit, dark, how, light; } ShadePen;

/* A sheet's shading for one direction, ready for the reader. */
typedef struct ShadeSheet {
    u64 key;                    /* shade_key of the texels it was made for */
    int dir;
    u32 n_pens;
    ShadePen pen[256];
    u8 at[SHADE_TEXELS];        /* each texel's pen */
    u32 glow_most;              /* texels of its flames and lamps in the picture with the most of them; 0: it has none */
    float hue[3];               /* ... their colour, the largest part 1 */
    u8 glow[SHADE_TEXELS];      /* ... how near each texel is: 0 none, 255 the flame itself */
} ShadeSheet;

/* What the reader and the builder know a sheet by: its 16384 bytes as the DS's video memory holds them. */
u64 shade_key(const u8 *texels);

/* The direction (0 to 63) nearest to `d`, a unit vector towards the light in the battle's space. */
int shade_dir(const float d[3]);

/* ---- making (make.c) ---- */

enum { SHADE_NO_RECIPE = 1, SHADE_CHANGED, SHADE_NO_MEMORY, SHADE_STOPPED };

/* The packed record of a sheet for the direction `dir`, or for all of them (-1), in *rec (free it).  0, or one of the
 * above: SHADE_CHANGED when the files are not those the recipe was drawn for (a mod's sprite).  *stop, when set by
 * another thread, ends the work early.  Works on any thread, and on several sheets at once. */
int shade_make(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u8 **rec, u32 *n);
/* The same with no look at the sum, in `space` bytes; *used: what it took of them (tools/shade_sums.c). */
int shade_make_in(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u32 space, u32 *used,
                  u8 **rec, u32 *n);
/* 1 when there is a recipe for it, whatever its files hold. */
int shade_has_recipe(const ShadeWho *who);
/* The recipes, one after the other; 0 past the last. */
int shade_recipe_at(unsigned i, ShadeWho *who);
/* The sum over a sprite's files, and the one its recipe was drawn for (0: none). */
u64 shade_files_sum(const ShadeFiles *files);
u64 shade_recipe_sum(const ShadeWho *who);
/* Bytes of work space a recipe takes. */
u32 shade_recipe_space(const ShadeWho *who);

/* The sheet's texels as the DS's video memory holds them (SHADE_TEXELS / 2 bytes); 0, or -1 with no memory. */
int shade_texels(const ShadeFiles *files, u8 *out);
/* The same in the game's mosaic of that level (1 to 15); header: the sprite's file of that name, n bytes.  from[i]: the
 * texel that i now shows (mosaic.c). */
void shade_mosaic(const u8 *texels, const u8 *header, u32 n, int level, u8 *out, u16 *from);

/* ---- the record (record.c) ---- */

/* One direction out of a record; 0, or -1 when it is no whole record or lacks that direction. */
int shade_open(const u8 *rec, u32 n, int dir, ShadeSheet *out);
/* 1 when the record was made by this builder from the recipes and files with this sum, for all directions. */
int shade_current(const u8 *rec, u32 n, u64 files_sum);
u64 shade_stamp(void);

/* ---- drawing (reader.c) ---- */

/* The light on the sprites of the battle on show.  on 0: they keep their own drawing. */
typedef struct ShadeLight {
    int on;
    float strength;             /* of the shadows, 0 to 1 (G3dSun.strength) */
    float hour[2][3];           /* what the hour makes of a colour in the light and in the shade */
    float dark;                 /* how much light the hour lacks, 0 to 1 */
    float glow;                 /* the setting: 0 off, 1 gentle, 1.8 stronger */
} ShadeLight;
#define SHADE_ROWS 8u
/* How much of its flame a picture shows, in quarters of the most it ever does. */
unsigned shade_flame_level(const ShadeSheet *s, u32 flame);
/* A sheet's texels (4 bits each) and palette (16 colours, BGR555) to RGBA.  row: NULL, or for each texel which row of
 * 16 colours of `pal` it takes (a player's look, engine/avatar; at most SHADE_ROWS).  flame: texels of its flame in the picture drawn now. */
void shade_paint(const ShadeSheet *s, const ShadeLight *l, const u8 *texels, const u16 *pal, const u8 *row, u32 flame, u8 *rgba);

#endif
