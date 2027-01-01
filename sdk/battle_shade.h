/*
 * sdk/battle_shade.h -- light and shade on the battle's sprites: which sheets, when they are made, and the light
 * (docs/sprite-shading.md).  sdk/battle_view.c calls it, on the game's thread.
 */
#ifndef BW_PORT_BATTLE_SHADE_H
#define BW_PORT_BATTLE_SHADE_H

#include <stdint.h>

#include "types.h"

/* The folder the finished sheets are kept in. */
void eidos_shade_store(const char *dir);

/* A battle is about to begin (the encounter, and again its first frame): its sheets are wanted.  setup: the game's
 * BattleSetupParam. */
void eidos_shade_battle(uintptr_t setup);

/* In the field: the sheets a battle here would need, made ahead.  Any frame. */
void eidos_shade_field(uintptr_t gd, unsigned zone);

/* The light of this frame of the battle.  dir: towards it, in the battle's space, NULL: none (indoors, the game's own
 * shadows).  The first after eidos_shade_battle stays for the battle.  hour: bmap_hour's.  shown: the battle is seen. */
void eidos_shade_light(const float *dir, float strength, float hour[2][3], int shown);

/* A Pokemon's figure (w x h, RGBA, drawn plainly; a front, or a back), `tick` frames into its idle animation, in that light, for a picture that is not the
 * battle's (engine/world/card.c).  dir, strength, hour: as above; glow: one of EIDOS_OPT_GLOW, below 0 the setting.  0, or
 * -1 and it stays as it was.  Off the game's thread, and nothing of the battle's light is touched. */
int eidos_shade_picture(unsigned species, int back, int female, unsigned tick, const float dir[3], float strength, float hour[2][3], int glow,
                        const volatile int *stop, int w, int h, u8 *rgba);

/* The game has loaded the files of `add` into the sprite `work` of the MCSS system `sys` (sdk/mcss_pages.c, after
 * MCSS_Add and MCSS_ReloadResource). */
void bw_mcss_loaded(void *sys, void *work, const void *add);

/* Once each frame of the game.  wanted: this setting and renderer draw it at all.  busy: a battle is on or a map is being
 * made, so nothing is made ahead. */
void eidos_shade_frame(int wanted, int battle, int busy);

/* The Prepare Battle Assets screen: the sheets beside the models, with every core but one.  _begin; then each frame, with
 * over 1 from when the models are done: 1 while the screen should stay for them (3 seconds at the most). */
void eidos_shade_prepare_begin(void);
int eidos_shade_prepare_frame(int over);
void eidos_shade_prepare_end(void);

/* What is being made ahead stops at its next step, unfinished: the program is about to wait for its threads. */
void eidos_shade_stop(void);

/* Test switch EIDOS_SHADE_SLOW=N: the machine is N times slower for work beside the game that began at `since`
 * (bw_clock_ns). */
void eidos_shade_slow(unsigned long long since);

/* The setting Glow as a switch. */
int  eidos_shade_glow(void);
void eidos_shade_glow_set(int on);

#endif
