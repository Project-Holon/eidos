/*
 * sdk/mp_trainer.h -- the player's own trainer in a game of the Multiplayer
 * screen: the new game's intro takes the multiplayer name and the avatar's
 * body instead of asking (docs/multiplayer.md, "The intro").
 *
 * The intro is two overlays: the title's new-game proc (ov088,
 * STARTMENU_NewGameIntroMain, stubs/ov/patch_ov088_STARTMENU_NewGameIntroMain.c) and
 * the professor's scenes (ov204, INTRO_CMD_GetScenarioRow,
 * stubs/ov/patch_ov204_intro_cmd.c).  The proc decides once, when the intro
 * starts, and both ask the decision here, so they always agree.
 */
#ifndef BW_PORT_MP_TRAINER_H
#define BW_PORT_MP_TRAINER_H

#include "types.h"
#include "mp.h"                     /* AVATAR_LOOK_BYTES */

#ifdef __cplusplus
extern "C" {
#endif

/* The hook's switch (sdk/mod_hooks.h, docs/hooks.md). */
#define BW_HOOK_MP_INTRO "mp_intro"

/* The intro starts (the new-game proc's first step): decide whether it
 * skips the two questions.  It does in the one-screen layout, in a game of
 * the Multiplayer screen (the avatar shows the player's own look there),
 * when the player has a multiplayer name.  Answers the decision. */
int bw_mp_trainer_intro_begin(void);

/* The decision bw_mp_trainer_intro_begin took (0 until it ran, and after
 * bw_mp_trainer_intro_end). */
int bw_mp_trainer_intro_skips(void);

/* A scenario of the professor's scenes is read (the intro's pace log,
 * EIDOS_INTRO_LOG=1). */
void bw_mp_trainer_scene_seen(u32 scenario);

/* The look of the player of this session the console is linked with now (a
 * link battle, a trade, a Union Room greeting): 1, or 0 when there is none. */
int bw_mp_linked_look(u8 out[AVATAR_LOOK_BYTES]);

/* The intro is over. */
void bw_mp_trainer_intro_end(void);

/* The trainer's sex the intro writes: 0 Hilbert, 1 Hilda (the avatar's
 * body). */
int bw_mp_trainer_sex(void);

/* The multiplayer name as the game's characters, at most `max` of them,
 * ended with the game's end code 0xFFFF (out holds max + 1).  The count of
 * characters, 0 when there is no name. */
int bw_mp_trainer_name(u16 *out, int max);

/* The Trainer Card opens on this card (ov111's card profile:
 * stubs/ov/patch_ov111_viewer_main.c): the player's own card shows the
 * player's look; another player's card of this multiplayer game shows that
 * player's look; any other card the game's own colours
 * (engine/avatar/avatar.h, avatar_card_owner). */
void bw_mp_trainer_card_shown(const u8 *info);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_MP_TRAINER_H */
