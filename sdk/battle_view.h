/*
 * sdk/battle_view.h -- the one-screen layout's battle backdrop, game side.
 *
 * The game's battle scenery (two stage platforms and the field disc and sky
 * dome) is not drawn; the real map where the battle began is drawn instead,
 * with the battle's own camera (engine/platform/plat_gl3d.c draws it from
 * the G3dBackdrop the snapshot carries).  docs/battle-backdrop.md.
 */

#ifndef BW_PORT_BATTLE_VIEW_H
#define BW_PORT_BATTLE_VIEW_H

#ifdef __cplusplus
extern "C" {
#endif

/* Non-zero while a battle runs and its scenery is the real map. */
int bw_battle_view_active(void);
/* The field weather its map shows (the game's id), -1 none or no map. */
int bw_battle_view_weather(void);

/* The remade models of all the battle maps, made ahead (bmap_prepare): asked for at the title menu.
 * _offered: 1 when this build and these settings draw battles on the real map and a thread can make them beside the
 * game, and the models are not all there.  _start begins it.  _state: 0 idle, 1 at work, 2 done, 3 stopped or not possible; done of total models.
 * _stop asks it to end: the state says when the model at work is done. */
int  bw_battle_prepare_offered(void);
void bw_battle_prepare_start(void);
int  bw_battle_prepare_state(int *done, int *total);
void bw_battle_prepare_stop(void);

/* fn(arg) on the map builder's thread beside the game: work of the interface that builds a map (engine/world/card.h).
 * The builder makes one map at a time, so it takes its turn with the field's and the battle's builds, and a battle that
 * starts meanwhile waits for it.  0: not now (a build is at work: ask again), or never here (no such thread).  fn says
 * itself when it is through. */
int bw_battle_beside(void (*fn)(void *arg), void *arg);

/* Where the Pokemon at battle position `pos` (0..7, even the player's side)
 * was drawn a moment ago: box = left, top, right, bottom as shares of the
 * 3D picture (0..1, y down).  0 when it was not drawn or no battle runs. */
int bw_battle_view_mon_box(int pos, float box[4]);

#ifdef __cplusplus
}
#endif

#endif
