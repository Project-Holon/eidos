/*
 * sdk/follow.h -- a Pokemon that walks behind the player in the field.
 *
 * Off in the plain game: a mod turns it on with its eidos/tables/followers.txt
 * (docs/game-tables.md).  That file only says that it is on and which walking
 * picture a species has; how the Pokemon moves is the same for every mod.
 */
#ifndef BW_PORT_FOLLOW_H
#define BW_PORT_FOLLOW_H

#include "types.h"

struct SaveControl;

#ifdef __cplusplus
extern "C" {
#endif

/* ---- the pictures (sdk/follow_table.c) ---- */

#define BW_FOLLOW_MALE   0u
#define BW_FOLLOW_FEMALE 1u
#define BW_FOLLOW_ANY    2u

#define BW_FOLLOW_LIKE   0x101Au   /* what a picture is made like unless its line says so: Pikachu's */

/* Reads every mod's followers.txt; its pictures become object codes
 * (sdk/ow_sprites.c calls it while it makes the field's sprites). */
void bw_follow_read(void);

/* The rest, when a mod turned following on: the lines whose species or code
 * there is not are left out, and the game's own list is read.  After
 * bw_ow_sprites_apply, avatar_field_register and bw_limits_apply, before a
 * field opens the archives. */
void bw_follow_load(void);

/* 1 when a mod turned following on. */
int  bw_follow_on(void);

/* The object code of a species' walking picture, 0 when there is none or a mod
 * says so: a mod's first, then the game's; the form's own, then form 0's. */
u32  bw_follow_code(u32 species, u32 sex, u32 form, int shiny);

/* 1 when the picture `code` of a species shows it in the air: no splash, ring or footprint is its. */
int  bw_follow_flies(u32 species, u32 code);

/* One line of followers.txt: 1 for a blank or comment line, 0 for a line
 * taken, -1 for a line left out (`why` says why). */
int  bw_follow_parse_line(const char *line, char *why, int why_size);
void bw_follow_clear(void);

/* The same for the mod check, which has the mod's folder (`root`) and no game:
 * the picture is there and has the size too.  Nothing is kept. */
int  bw_follow_check_line(const char *line, const char *root, char *why, int why_size);

/* ---- the Pokemon in the field (sdk/follow.c) ---- */

/* The visible follower's destination. Picture codes are local to a game. */
typedef struct BwFollowPlace {
    u16 species;
    u8 sex, form, shiny, dir;
    s16 x, z;
} BwFollowPlace;

BwFollowPlace bw_follow_place(u16 zone);

/* Once a frame, after the game's own work. */
void bw_follow_frame(void);

/* The game writes its people into the save: this one stays out of it. */
void bw_follow_save(struct SaveControl *save);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_FOLLOW_H */
