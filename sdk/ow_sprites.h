/*
 * sdk/ow_sprites.h -- the field's overworld sprites a mod gives as PNG
 * pictures (docs/game-tables.md, "overworld.txt").
 *
 * The field draws each person and Pokemon by object code: a row of a/0/4/8's
 * parameter table (drawing, shadow, size, walk) and a sprite file of a/0/4/9
 * (a BTX0 of 32x32 or 64x64 frames, 16 colours).  A mod's
 * eidos/tables/overworld.txt gives a code a sprite from a PNG file, of a
 * game code, of a code a mod added as a row of its own, or of a new code
 * 0x3000 to 0x3EFF:
 *
 *     0x1001 = sprites/youngster.png
 *     0x3100 = sprites/guard.png like 0x0D
 *
 * The game finds a row by its code's range; the codes mods add have rows
 * past the game's 799, found here by the code each row holds (its first
 * u16): the rows a mod's own a/0/4/8 appends and the ones these lines add.
 *
 * Each line's sprite is made from its template's file (the code's own, or
 * the `like` code's) with the PNG's frames and colours, and added past
 * a/0/4/9's last member; the code's row points at it (a new code gets a
 * copy of the template's row).  Both archives are made again at each run's
 * start (the mod list is final then) and when the run goes to the other
 * game: this file owns the two archives' members in the port's own layer
 * (sdk/vfs.h, root ""), and the other players' figures
 * (engine/avatar/avatar_field.c) add their rows after these.
 */

#ifndef BW_PORT_OW_SPRITES_H
#define BW_PORT_OW_SPRITES_H

#include "game_numbers.h"
#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/* The codes mods add (by an overworld.txt line or a row a mod appends to
 * a/0/4/8 itself, as kenon does): under 0x4000, which scripts read as a
 * variable.  0x3F00 and up are the port's own (the other players). */
#define BW_OW_MOD_CODE_FIRST 0x3000u
#define BW_OW_MOD_CODE_LAST  0x3EFFu
#define BW_OW_GAME_ROWS      (GAME_OBJCODE_END_0 + (GAME_OBJCODE_END_1000 - 0x1000u) + (GAME_OBJCODE_END_2000 - 0x2000u))

/* Make the two archives again from the game's and the mods' (the run's
 * start).  EIDOS_OW_EXPORT=DIR also writes each code's sprite as a PNG. */
void bw_ow_sprites_apply(void);

/* A picture another table of a mod names (followers.txt: `table`, and the
 * line's number there): a new code, copied from `like`, the last ones first.
 * bw_ow_sprites_apply writes the code to *code when it makes the two archives;
 * it stays 0 when the line is left out, with a message that says why.  Only
 * while bw_ow_sprites_apply asks for them (bw_follow_read). */
void bw_ow_sprites_add(u32 mod, u32 line, const char *table, const char *png, u32 like, u16 *code);

/* bw_ow_sprites_apply when the run went to the other game since the last
 * one (or there was none). */
void bw_ow_sprites_ready(void);

/* How many times the archives were made: a caller that adds its own rows
 * adds them again when this changes. */
u32 bw_ow_sprites_builds(void);

/* The drawn part of a Pokemon's walking picture in texels, for each way it faces (up, down, left, right): how far it
 * goes from the middle to each side, and from the ground to its top and to its lowest point; and how far its feet, the
 * lowest rows of it, go to each side, in half texels (the middle of its two steps). */
typedef struct {
    int left[4], right[4], top[4], low[4];
    int foot_left[4], foot_right[4];
} BwOwSize;

/* 0, or -1 for a code without such a picture. */
int bw_ow_sprite_size(u32 code, BwOwSize *s);

/* Its feet, in map units (docs/footprints.md): from the middle to the one that is down (0: the picture does not show it),
 * how wide it stands, and how deep from the side. */
int bw_ow_sprite_feet(u32 code, float *foot, float *wide, float *deep);

/* The table row of a code a mod adds (0x3000..0x3EFF), or 0xFFFFFFFF. */
u32 bw_ow_mod_row(u32 code);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_OW_SPRITES_H */
