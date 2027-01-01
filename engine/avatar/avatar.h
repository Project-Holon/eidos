/*
 * engine/avatar/avatar.h -- the player's look: Hilbert or Hilda with their
 * own hair, outfit colour, trousers and skin, on every picture of the
 * player the game draws.
 *
 * A look is six numbers (the body and one choice per part; 0 is the
 * game's own colours), kept in settings.ini ([avatar]) and sent to the
 * other players of a session.  In Black 2 and White 2 the player is Nate
 * or Rosa, and the visor and the shoes are a part of their own; Hilbert
 * and Hilda have no such part, there it has no choices and stays 0.
 *
 * How a look is drawn
 * -------------------
 * The player's pictures are 16-colour textures whose palettes use every
 * entry, and a few entries are shared by two parts (Hilbert's darkest hair
 * shade is also the lining of his jacket).  So a look is not a palette: it
 * is the palette with the parts' entries recoloured, plus one extra colour
 * for each shared entry, and a mask per picture that says which pixels of
 * a shared entry belong to the part (avatar_mask.c).  The engine draws a
 * picture's pixels in full colour anyway (engine/g3d decodes a texture to
 * RGBA; the interface's figures are RGBA), so the extra colours cost
 * nothing: the picture is recoloured where it is decoded.
 *
 * Nothing taken from the game is kept in eidos.  Every colour is made while
 * the game runs from the palettes on the player's own cartridge; the
 * choices' targets (a hue, a saturation and a lightness each) are eidos's
 * own.  So are the masks: Black's are rules that read the picture
 * (avatar_mask.c), Black 2's are lists made by hand, part numbers in the
 * order of the picture's dots, which say nothing without the picture
 * (games/bw2/avatar/masks.c).  A picture that has no mask, another
 * cartridge's or a mod's, keeps the game's colours whole.
 */
#ifndef EIDOS_AVATAR_H
#define EIDOS_AVATAR_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { AVATAR_PART_HAIR, AVATAR_PART_ACCENT, AVATAR_PART_PANTS, AVATAR_PART_SKIN, AVATAR_PART_VISOR, AVATAR_PARTS };

/* A look as bytes: body, hair, accent, trousers, skin, visor. */
#define AVATAR_LOOK_BYTES 6

/* the choices of each part, the game's own (0) included */
#define AVATAR_HAIR_COUNT   17
#define AVATAR_ACCENT_COUNT 16
#define AVATAR_PANTS_COUNT  13
#define AVATAR_SKIN_COUNT   11
#define AVATAR_VISOR_COUNT  AVATAR_ACCENT_COUNT     /* (Black 2 and White 2: the outfit's colours) */

typedef struct AvatarLook {
    u8 body;                    /* 0 Hilbert or Nate, 1 Hilda or Rosa       */
    u8 hair, accent, pants, skin, visor;
} AvatarLook;

/* The local player's look (settings.ini [avatar]); set saves it with the
 * settings and redraws every picture of the player. */
void avatar_look(AvatarLook *out);
void avatar_set_look(const AvatarLook *look);
/* The look the player shows now: the chosen one in a game of the
 * Multiplayer screen's (a session, a mode's new game, a save under Your
 * games); the game's own colours anywhere else (a plain save, the title's
 * Continue card).  The pictures of the player follow it. */
void avatar_look_now(AvatarLook *out);
/* 1 while the player's own look is shown (the rule avatar_look_now
 * follows): the new game's intro takes the avatar's body there
 * (sdk/mp_trainer.h). */
int avatar_own_look_shown(void);

/* The look as the AVATAR_LOOK_BYTES bytes a session sends, and back
 * (out-of-range values: the game's own). */
void avatar_look_bytes(u8 out[AVATAR_LOOK_BYTES]);
void avatar_look_from_bytes(const u8 in[AVATAR_LOOK_BYTES], AvatarLook *out);

/* A choice's name ("Blonde"; 0 is "Original") and how many a part has
 * (0: this game's player has no such part). */
const char *avatar_choice_name(int part, int id);
int avatar_choice_count(int part);
/* A swatch of a choice (0xRRGGBB) as the walking sprite shows the part:
 * the choice's colour, or for 0 the game's own shade of that body. */
u32 avatar_choice_rgb(int body, int part, int id);

/* Bumped whenever a look changes: what caches a recoloured picture keys on. */
u32 avatar_version(void);

/*
 * Recolour one picture of the player: `idx` its palette indices (w x h,
 * one byte each), `pal` its 16 colours (BGR555, as the game stores them),
 * c0_clear: index 0 is see-through.  When the palette is one of the
 * player's (the walking, cycling or other field forms of Hilbert or Hilda,
 * as this cartridge has them) and `look` changes anything, the picture is
 * written to `rgba` (w x h x 4) and 1 is answered; otherwise 0 and `rgba`
 * is untouched.  look NULL: the local player's.
 */
int avatar_recolor(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, const AvatarLook *look, u8 *rgba);

/* The same for a texture of the 3D scene, whose picture may be somebody
 * else's (avatar.c, look_of_scene): the opponent of a battle keeps the game's
 * colours, a linked player of the session has their own look. */
int avatar_recolor_scene(const u8 *idx, int w, int h, const u16 *pal, int c0_clear, u8 *rgba);

/*
 * The same look as palettes, for a drawing that takes other entries of the
 * palette than the picture does (light and shade, engine/world/shade): rows
 * of 16 colours, and for each pixel which row it takes.  0 when the picture
 * keeps the game's own colours.
 */
#define AVATAR_ROWS 7
int avatar_rows(const u8 *idx, int w, int h, const u16 *pal, u16 rows[AVATAR_ROWS * 16], u8 *row);

/*
 * One 8 x 8 tile (4bpp, 32 bytes, the OBJ's own pixel order) of a 2D picture
 * of the player drawn with `pal` (the OBJ's 16 colours, BGR555).  When the
 * palette is the battle front's and the tile is a window of one of the
 * player's OBJ pictures in that palette (the front's own 2D picture: the
 * Hall of Fame; the intro's picture), the tile's 64 colours in the player's
 * own look (avatar_recolor's rule) go to `rgb` (RGB8, row by row) and 1 is
 * answered; otherwise 0.  The Wi-Fi Club's screens draw the front picture
 * for friends: there it answers 0.  Safe to call from several threads.
 */
int avatar_recolor_tile(const u16 pal[16], const u8 tile[32], u8 rgb[64 * 3]);

/* The same for a 256-colour BG tile of the trainer card's picture: `px`
 * the tile's 64 pixels within their palette row (the low four bits), `pal`
 * that row's 16 colours. */
int avatar_recolor_tile8(const u16 pal[16], const u8 px[64], u8 rgb[64 * 3]);

/* 1 when these 16 colours are the battle front palette of Hilbert or
 * Hilda (a palette row the two calls above may recolour). */
int avatar_palette_is_player(const u16 pal[16]);

/* Whose Trainer Card the game shows (ov111 opens a card: sdk/mp_trainer.c,
 * bw_mp_trainer_card_shown): own 1, the player's own card, in the player's
 * look; else another player's, in `look_bytes` (the bytes a session sends), or NULL when that look is not known: the game's own colours.  The
 * generation counts the calls (a picture drawn from it is made again). */
void avatar_card_owner(int own, const u8 look_bytes[AVATAR_LOOK_BYTES]);
u32 avatar_card_generation(void);

/* Read the player's palettes from the cartridge once (the first recolour
 * does it too); 0, or -1 when the data is not there. */
int avatar_init(void);

/*
 * The other players' figures in the field (avatar_field.c): the private
 * object codes, each a copy of the walking sprite that draws in a look of
 * its own.  register: once at start-up, before a field opens the archives
 * (0, or -1).  code: the object code that shows this look (the bytes a
 * session sends); the game's own code when the copies are not there.
 * is_code: the code is one of them.
 */
int avatar_field_register(void);
u32 avatar_field_code(const u8 look_bytes[AVATAR_LOOK_BYTES]);
/* The same for a form of the player: `slot` 0 on foot, 1 on the bicycle, 2 on
 * the water, 3 under it, 4 on the poses (as Black 2's
 * FIELD_PLAYER_GetFormObjCode counts them); 0 when there is no figure for it. */
u32 avatar_field_code_slot(const u8 look_bytes[AVATAR_LOOK_BYTES], int slot);
int avatar_field_is_code(u32 code);
/* The game's own code a private one stands for; any other code as it is.  What
 * asks which figure a person is (one on the water has its Pokemon) asks with this. */
u32 avatar_field_game_code(u32 code);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_AVATAR_H */
