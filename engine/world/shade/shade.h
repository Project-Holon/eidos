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
#include "sun_shade.h"

#define SHADE_W 256
#define SHADE_H 128
#define SHADE_TEXELS (SHADE_W * SHADE_H)
#define SHADE_DIRS 64           /* 4 heights of the light x 16 turns round the sprite */
#define SHADE_ANY_DIR (-2)      /* the direction of a record that has only a flame */

/* A sprite's files (members of a/0/0/4, a/0/7/2 or a/0/7/3), as they are in the archive. */
enum { SHADE_SHEET, SHADE_CELL_ANIM, SHADE_MULTI_CELL, SHADE_MULTI_ANIM, SHADE_HEADER, SHADE_FIGURE, SHADE_PALETTE = SHADE_FIGURE,
       SHADE_FILES };

typedef struct ShadeFiles {
    struct { u8 *p; u32 n; } f[SHADE_FILES];
} ShadeFiles;

#define SHADE_FORMS 650u        /* a/0/0/4: from this block on the other forms of a Pokemon */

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
    u8 glow[SHADE_TEXELS];      /* ... how much of its light gets to each texel, 255: the flame itself */
    u8 way[SHADE_TEXELS];       /* ... and from where, 256 to the full turn: 0 from the right, 64 from above */
    /* A Pokemon's (sun_sheet.h): each texel's pen, SUN_NONE where there is none.  The pens above say of it only which
     * texels shine themselves. */
    const SunPen *sun_pen;      /* NULL: a trainer, the pens above are its light and shade */
    u8 sun_tone[SUN_NONE];      /* of each pen */
    u8 sun[SHADE_TEXELS];
    u8 lamp[SHADE_TEXELS];      /* the flame's light on each texel as it faces it, 0 to 255 */
} ShadeSheet;

/* What the reader and the builder know a sheet by: its 16384 bytes as the DS's video memory holds them. */
u64 shade_key(const u8 *texels);

/* The direction (0 to 63) nearest to `d`, a unit vector towards the light in the battle's space. */
int shade_dir(const float d[3]);

/* ---- making (make.c) ---- */

enum { SHADE_NO_RECIPE = 1, SHADE_CHANGED, SHADE_NO_MEMORY, SHADE_STOPPED, SHADE_NO_MOVES };

/* The packed record of a sheet for the direction `dir`, or for all of them (-1), in *rec (free it).  0, or one of the
 * above: SHADE_CHANGED when the files fit no recipe (shade_fits: another game's or a mod's sprite).  *stop, when set by
 * another thread, ends the work early.  Works on any thread, and on several sheets at once. */
int shade_make(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u8 **rec, u32 *n);
/* The record of a Pokemon with a flame, good for every direction: how its light goes, and nothing of the sun's. */
int shade_make_flame(const ShadeWho *who, const ShadeFiles *files, const volatile int *stop, u8 **rec, u32 *n);
/* The same as shade_make with no look at the sum, in `space` bytes; *used: what it took of them (tools/shade_sums.c). */
int shade_make_in(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, u32 space, u32 *used,
                  u8 **rec, u32 *n);
/* 1 when the recipe of these very files has a flame or a lamp. */
int shade_glows(const ShadeWho *who, const ShadeFiles *files);
/* A sheet with no light, shade or flame of its own. */
void shade_blank(ShadeSheet *s, int dir);
/* How the files fit the recipes: one was drawn for this very picture; the picture is another one in the same colours, and
 * the sheet is made by the plain rule, with nothing that was noted for places on the old one; or not at all. */
enum { SHADE_FITS_NOT, SHADE_FITS_COLOURS, SHADE_FITS };
int shade_fits(const ShadeWho *who, const ShadeFiles *files);
u32 shade_colours_sum(const ShadeFiles *f);
/* 1 when there is a recipe for it, whatever its files hold, or when only they can tell (a Pokemon's other form). */
int shade_has_recipe(const ShadeWho *who);
/* The recipes, one after the other; 0 past the last. */
int shade_recipe_at(unsigned i, ShadeWho *who);
/* The sum over a sprite's files. */
u64 shade_files_sum(const ShadeFiles *files);
/* 1 when the shade of its sheet is the same in every pose. */
int shade_is_still(const ShadeWho *who);
/* Bytes of work space a recipe takes. */
u32 shade_recipe_space(const ShadeWho *who);

/* The sheet's texels as the DS's video memory holds them (SHADE_TEXELS / 2 bytes); 0, or -1 with no memory. */
int shade_texels(const ShadeFiles *files, u8 *out);
/* The same in the game's mosaic of that level (1 to 15); header: the sprite's file of that name, n bytes.  from[i]: the
 * texel that i now shows (mosaic.c). */
void shade_mosaic(const u8 *texels, const u8 *header, u32 n, int level, u8 *out, u16 *from);

/* ---- the figure in motion (poses.c) ---- */

/* The shading of a sheet in the poses of its animations, for one direction: what differs from the resting pose. */
typedef struct ShadeMoves {
    u32 keys;                   /* what the figure can stand in */
    u64 *key;                   /* ... each by shade_pose_key */
    u32 *to;                    /* ... and its pose: those that hardly differ share one */
    u32 n;                      /* poses */
    u32 *at;                    /* ... its texels: from at[i] to before at[i + 1] in texel and pen */
    u16 *texel;
    ShadePen *pen;
    u32 *like;                  /* ... the first pose that looks the same */
    u32 least;                  /* the fewest texels a pose of the first animation changes: there the sheet can go over */
    u32 left_out;               /* keys that got the nearest pose or none, there being no room */
    /* Only of a figure that has more ways to stand than were gone through, for shade_moves_near: */
    u32 nodes;                  /* the most that one of its pictures is put together from; 0: all ways are known */
    u32 *of;                    /* of each key: the sequence, and its frame in the low 16 bits */
    u16 *way;                   /* ... and of each node the frame it shows, by its place in `place` */
    float *place;               /* of each frame: 6 numbers for where its picture lies, 1 for which it is, and its number in its sequence */
} ShadeMoves;

/* Which of its sequences the figure is in, and which frame it and each of its nodes shows. */
u64 shade_pose_key(u32 seq, u32 top, const u16 *node, u32 n);
/* As shade_make for one direction, in shade_recipe_space bytes and some more; *out is one block (free it).  SHADE_NO_MOVES:
 * its shade is told at rest and stays with the body (every Pokemon). */
int shade_moves(const ShadeWho *who, const ShadeFiles *files, int dir, const volatile int *stop, ShadeMoves **out);
/* The pose with that key, -1: not known. */
int shade_moves_find(const ShadeMoves *m, u64 key);
/* The pose of the known way to stand that comes nearest to this unknown one, -1: there is none in that frame. */
int shade_moves_near(const ShadeMoves *m, u32 seq, u32 top, const u16 *node, u32 n);
/* The sheet `rest` in pose i. */
void shade_moves_put(const ShadeMoves *m, int i, const ShadeSheet *rest, ShadeSheet *out);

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
