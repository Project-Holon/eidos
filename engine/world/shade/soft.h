/* engine/world/shade/soft.h -- one light rule for a whole Pokemon (recipes of engine 7). */
#ifndef EIDOS_SHADE_SOFT_H
#define EIDOS_SHADE_SOFT_H
#include "figure.h"

typedef struct Soft Soft;
/* What the rule knows of a figure at rest; notes: the words at the end of its recipe, or NULL; pal: its sixteen
   colours, 0 to 1. */
Soft *shade_soft_new(Maps *M, const char *notes, const double (*pal)[3]);
/* The step of each texel under the light L, as the sprite has it: 0 lit, 1 shade, 2 the darker shade, -1 no surface. */
void shade_soft_steps(Soft *S, const double *L, int *k);
/* One light -> the pens of the sheet, 128 x 256. */
void shade_soft_light(Soft *S, const double *L, u16 *pen);
#endif
