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

/* Reads every mod's followers.txt and, when one turns following on, the
 * game's own list of walking pictures.  After the field's sprites and the
 * other players' figures (bw_ow_sprites_apply, avatar_field_register), before
 * a field opens the archives. */
void bw_follow_load(void);

/* 1 when a mod turned following on. */
int  bw_follow_on(void);

/* The object code of a species' walking picture, 0 when there is none: a
 * mod's first, then the game's; the form's own, then the first form's. */
u32  bw_follow_code(u32 species, u32 sex, u32 form);

/* One line of followers.txt: 1 for a blank or comment line, 0 for a line
 * taken, -1 for a line left out (`why` says why). */
int  bw_follow_parse_line(const char *line, char *why, int why_size);
void bw_follow_clear(void);

/* ---- the Pokemon in the field (sdk/follow.c) ---- */

/* Once a frame, after the game's own work. */
void bw_follow_frame(void);

/* The game writes its people into the save: this one stays out of it. */
void bw_follow_save(struct SaveControl *save);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_FOLLOW_H */
