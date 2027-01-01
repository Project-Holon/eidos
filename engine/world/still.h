/*
 * engine/world/still.h -- a built map drawn into a picture by the processor:
 * for a picture that is made once, off the frame's thread (the style
 * chooser's cards, the check of the battle places).  The rules are the
 * renderers': the side a face is drawn from, clear pixels, the trees, objects
 * and walls a battle leaves out (engine/platform/plat_gl3d.c, BD_TREES_OUT
 * and the camera's clearance).  No shadow and no fog.
 */
#ifndef EIDOS_ENGINE_WORLD_STILL_H
#define EIDOS_ENGINE_WORLD_STILL_H

#include "bmap.h"

#ifdef __cplusplus
extern "C" {
#endif

#define STILL_GROUND 0.4f               /* the battle's floor (place/place.h) */
#define STILL_OUT_MAX 26u               /* (sdk/battle_view.c TREES_KEPT) */

typedef struct StillPic {
    int w, h;
    float *z;                   /* w * h depths                                */
    unsigned char *rgb;         /* w * h * 3: what stands in it stays where no surface is */
    unsigned char *hit;         /* w * h: 1 where a surface is; NULL: not asked for */
} StillPic;

typedef struct StillCam {
    float eye[3], r[3], u[3], f[3], sx, sy;
} StillCam;

/* What a battle at the placed scene leaves out. */
typedef struct StillOut {
    float out[STILL_OUT_MAX][4], eye[3], mid[3], r;
    unsigned n;
} StillOut;

/* The camera at `eye` that looks at `at`; tan_half: of half its angle up and down. */
void still_cam(StillCam *c, const StillPic *pic, const float eye[3], const float at[3], float tan_half);
/* p in the camera's axes: right, up, ahead. */
void still_point(const StillCam *c, const float p[3], float o[3]);
/* The battle of a rule (0 single, 1 double, 2 triple, 3 rotation), its camera at rest at `eye`. */
void still_out(StillOut *out, const BmapScene *s, const float eye[3], int rule);
/* out NULL: nothing is left out.  grass 0: the tall grass is, and what is see-through counts half. */
void still_draw(const BmapScene *s, const StillCam *c, const StillPic *pic, const StillOut *out, int grass);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_WORLD_STILL_H */
