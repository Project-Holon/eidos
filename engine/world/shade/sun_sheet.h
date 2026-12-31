/*
 * engine/world/shade/sun_sheet.h -- a Pokemon's sheet under any light, out of assets/battle-sun.dat (sun_shade.h).
 */
#ifndef EIDOS_SHADE_SUN_SHEET_H
#define EIDOS_SHADE_SUN_SHEET_H

#include "shade.h"

typedef struct ShadeSun ShadeSun;

/* Where the numbers come from: n bytes of the file from `at` on into out, 0; or -1.  Called on any thread. */
typedef int (*ShadeSunRead)(u32 at, void *out, u32 n);
void shade_sun_source(ShadeSunRead read);

/* The numbers of the sprite with these files; texels: its sheet as shade_texels gives it.  NULL: there are none for it. */
ShadeSun *shade_sun_new(const ShadeFiles *files, const u8 *texels);
void shade_sun_free(ShadeSun *s);

/* 1 when some dots have other numbers in some poses: then shade_sun_light takes the key of the pose (shade_pose_key). */
int shade_sun_poses(const ShadeSun *s);

/* Which way each texel faces (sun_facing). */
void shade_sun_facing(const ShadeSun *s, float (*face)[3]);

/* The light from d (a direction in the battle's space) on it: sheet->sun and sheet->sun_pen.  They stay good as long as s. */
void shade_sun_light(ShadeSun *s, const float d[3], u64 pose, ShadeSheet *sheet);

#endif
