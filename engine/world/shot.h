/*
 * engine/world/shot.h -- a built map as a frame for the renderer (engine/g3d/picture.h), with no game behind it: a place
 * as the field shows it, its polygons marked as the field's own are (G3D_TAG_*), or a battle there, the map behind the
 * polygons (G3dBackdrop) as sdk/battle_view.c hands it over.  So the light and the shadows are the game's.
 */
#ifndef EIDOS_ENGINE_WORLD_SHOT_H
#define EIDOS_ENGINE_WORLD_SHOT_H

#include "../g3d/hw3d.h"
#include "bmap.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct Shot {
    G3dSnapshot snap;
    float eye[3], r[3], u[3], f[3];     /* the camera: its place, its right hand, up and ahead */
    float mx, my;                       /* the picture's half width and height are 1 at 1 / mx and 1 / my ahead */
    int bad;                            /* no memory for a part of it */
} Shot;

/* tan_half: of half the camera's angle up and down; aspect: the picture's width over its height.  NULL: no memory. */
Shot *shot_new(const float eye[3], const float at[3], float tan_half, float aspect);
void shot_free(Shot *q);
/* p in the camera's axes: right, up, ahead. */
void shot_point(const Shot *q, const float p[3], float o[3]);
/* A battle at the placed scene: behind the polygons, without what a battle there leaves out. */
void shot_battle(Shot *q, const BmapScene *s);
/* One more sprite of that battle, at its place: its polygons are the ones that have `key`. */
void shot_stands(Shot *q, const float at[3], const u32 key[2]);
/* The map of an unplaced scene as polygons. */
void shot_field(Shot *q, const BmapScene *s);
/* After the light is set: the field's painted shadows give way to it, as the game's do (thin_painted, engine/g3d/hw3d.c). */
void shot_painted(Shot *q);
/* A picture on four corners (map or battle units): top left, bottom left, bottom right, top right.  near_: before
 * everything.  rgba stays the caller's. */
void shot_quad(Shot *q, const float at[4][3], const u8 *rgba, u32 w, u32 h, u32 alpha, u32 id, const u32 key[2], u32 tag, int near_);
/* The rows that take the frame back to the map (G3dSun.world). */
void shot_world(const Shot *q, float world[3][4]);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_WORLD_SHOT_H */
