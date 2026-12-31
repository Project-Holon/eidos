/*
 * sun_shade.h -- light and shade on the battle sprites for any place of the sun.
 *
 * battle-sun.dat holds, for each side of a sprite, one record of numbers for
 * the dots of its parts sheet: the way the surface faces, an offset, and which
 * three colours the dot has in light, between and in shade.  For a sun
 * direction each dot gets one of the three.  Nothing depends on an earlier
 * direction and there is no list of allowed ones.
 *
 * The file, little endian:
 *   "BWSUN" 0 1 0, u32 sides, u32 bytes in the file, u32 CRC-32 of all after this
 *   per side, sorted: u64 files sum, u32 colours sum, u32 place, u32 size
 *   unpacked, u32 size packed (raw deflate), u32 dots the reader holds
 * A record unpacked:
 *   u8 rows, u8 furs, u8 sets, u8 table
 *   per row, 32 bytes: three pens of 8 (a, b, w, k, three signed d, 0), two
 *     i16 limits in 1/10000, u8 fur (0: none), u8 fixed, 0, 0
 *   per fur, six i32 in 1/10000: width, depth, middle x y, radii x y
 *   per colour 1..15 of the sheet: u8 how many rows it can have, u8 each
 *   u32 coloured dots of the sheet; for each, in reading order, which of its
 *     own colour's rows, from 1 (0: a dot no pose shows, it has no number)
 *   the numbers of the dots that are not fixed
 *   per set (dots that have other numbers in some poses): u32 poses, u32 dots,
 *     u64 per pose key, places among the coloured dots, rows likewise, numbers
 *   with table 1, last: u32 suns, per sun three i16 (the direction to it, not
 *     tilted, x 32767), per coloured dot two bits for each sun, lowest first
 *     (0 light, 1 between, 2 shade), whole bytes a dot.  Such a side takes the
 *     tones of the nearest sun of its table, its
 *     directions only serve sun_facing.
 * Numbers lie in planes: the high bytes of all, then the next bytes, each plane
 * as differences.  Plain dots: direction, folded octahedron, 2 x 14 bits, and
 * offset 16 bits over -4..1.  Fur dots: x and y in 1/256 dot, offset 24 bits.
 */
#ifndef SUN_SHADE_H
#define SUN_SHADE_H

#include <stddef.h>
#include <stdint.h>

#define SUN_TEXELS 32768 /* the parts sheet, 256 x 128 */
#define SUN_NONE   255   /* this place of the sheet has no pen: leave it as it is */

#define SUN_OK      0
#define SUN_BAD    -1 /* the file or the record is damaged */
#define SUN_SMALL  -2 /* the memory given is too small */
#define SUN_OTHER  -3 /* the sheet is not the one the numbers were made for */

typedef struct SunFile {
    const uint8_t *p;
    uint32_t size, sides;
} SunFile;

/* A colour told by places in the sprite's own palette (1..15):
 * ((a * (64 - w) + b * w) * k + 4096 >> 13) + d, for each channel. */
typedef struct SunPen {
    uint8_t a, b, w, k;
    int8_t d[3];
} SunPen;

typedef struct SunSide SunSide;

/* p stays the caller's and must live as long as the file is used. */
int sun_open(SunFile *f, const uint8_t *p, size_t size);

/* The side with these sums (shade_files_sum, shade_colours_sum), or -1.  A
 * drawing whose palette file was changed is found by its first sum alone if
 * only one side has that drawing. */
int sun_find(const SunFile *f, uint64_t files_sum, uint32_t colours_sum);

/* How many bytes sun_side needs for this side; 0 if the record is damaged. */
size_t sun_side_size(const SunFile *f, int side);

/* Unpack a side into mem (aligned to 8).  texels: the parts sheet, 4 bits a dot
 * as the renderer has it, 16384 bytes. */
int sun_side(SunSide **out, const SunFile *f, int side, const uint8_t *texels, void *mem, size_t size);

/* The pose about to be drawn (shade_pose_key).  Only for sides where
 * sun_poses is not 0; the others may skip it. */
int sun_poses(const SunSide *s);
void sun_pose(SunSide *s, uint64_t key);

/* The pen of each place of the sheet for the sun at d: the direction to the
 * light, x right, y up, z towards the camera's side, not tilted, any length.
 * No allocation, no state but s. */
void sun_light(const SunSide *s, const double d[3], uint8_t pen[SUN_TEXELS]);

/* Which way each place of the sheet faces: x right, y up, z towards us, of length 1.  A dot with one colour at every sun
 * has no direction of its own: towards us. */
void sun_facing(const SunSide *s, float face[SUN_TEXELS][3]);

/* The pens, three to a row: light, between, shade. */
int sun_pens(const SunSide *s, const SunPen **pens);

/* What a pen stands for.  SUN_FIXED: a dot with one colour at every sun, such
 * as a line, an eye or a flame.  It has no surface direction, so the numbers
 * cannot tell whether it lies in the light. */
enum { SUN_LIT, SUN_BETWEEN, SUN_SHADE, SUN_FIXED };
int sun_tone(const SunSide *s, int pen);

/* The pen of the same dot in another tone (SUN_LIT, SUN_BETWEEN, SUN_SHADE). */
int sun_as(int pen, int tone);

/* A pen's colour with a palette of 8 bits a channel. */
void sun_colour(const SunPen *p, const uint8_t pal[16][3], uint8_t rgb[3]);

#endif
