/*
 * sdk/battle_sprites.h -- a battle's sprites in the frame's 3D picture.
 *
 * What the one-screen battle needs of them in either game, with nothing of
 * the game's memory in it: the caller (sdk/battle_view.c for Black and White,
 * games/bw2/ui/sets/battle/sprites.c for Black 2 and White 2) reads the camera,
 * the sprites' places and their textures and hands them over.
 */

#ifndef BW_PORT_BATTLE_SPRITES_H
#define BW_PORT_BATTLE_SPRITES_H

#include <stdint.h>

#include "hw3d.h"

/* The battle's camera, as the game drew the frame. */
typedef struct BwBattleLens {
    float eye[3], up[3], target[3];
    float fsin, fcos, aspect, znear, zfar;      /* the half angle's sine and cosine */
} BwBattleLens;

/* A point's clip coordinates; kx, ky: the view's widening (g3d_hw_view_scale, 1.0: none). */
void bw_battle_lens_project(const BwBattleLens *lens, const float p[3], float kx, float ky, float out[4]);

/* Where the sprite of that texture and palette (MCSS texImage.vramAddr[0],
 * plttProxy.vramAddr[0]) was drawn: left, top, right, bottom, 0 to 1 over the
 * 3D picture.  0, and the box as it was, when the frame does not show it. */
int bw_battle_sprite_box(const G3dSnapshot *s, uint32_t tex, uint32_t pltt, float box[4]);

/* One of the effects' 2D sprites, whose actor stands at (px, py) of the DS's
 * screen, as a quad of the 3D; objs is the screen's OBJs alone
 * (g2d_hw_objs_dsmem).  place: the Pokemon's and trainers' places, x, y, z
 * first.  Called from a backdrop hook only.  1 when a quad was added. */
typedef struct BwEffectSprite {
    uint32_t beside;            /* the place it stands by (an index of place) */
    float x, y;                 /* where, -1 to 1 over the 3D picture */
    float ky;                   /* the view's widening it was put there with */
    int low;                    /* its lowest row, counted from py */
} BwEffectSprite;
int bw_battle_effect_sprite(const BwBattleLens *lens, const float (*place)[4], uint32_t n, int px, int py,
                            const uint8_t *objs, BwEffectSprite *on);

#endif
