/* engine/world/sunk/effects.h -- the water, snow and sand round a battle's Pokemon (effects.c). */
#ifndef EIDOS_SUNK_EFFECTS_H
#define EIDOS_SUNK_EFFECTS_H
#include "sunk.h"

typedef struct {
    int pos, water, snow, sinks, swims;
    float at[3], unit;                  /* where it stands on the surface; a texel, battle units */
    float mid, wide, arc;               /* the body where the surface cuts it, texels */
    int n_span;                         /* ... each piece of it (two legs are two) */
    float span[SUNK_SPANS][2];
    const signed char *edge;            /* SunkLine.edge, or NULL */
    int feet, n_foot;                   /* shallow water: as in SunkLine */
    float foot[SUNK_FEET][8];
    float cut;                          /* a texel of its picture as drawn now, battle units */
    float over;                         /* how high it hovers, texels; 0: it stands in it */
    float nearer;                       /* how far before it its foam lies in depth, battle units */
    float wave, clock;                  /* the uneven edge of snow and sand (sunk_heap) */
    float high;                         /* how far the heap covers the body, texels */
    float top[3];                       /* the heap's light tone */
    float shade[3];                     /* ... and the ground's own dark tone */
    float colour[3], light[3];          /* the ground's own colour there, and the light on it */
} FxBody;
int sunk_on_ground(int pos, const float at[3]);    /* (sunk.c) the same ground as where it stands is at `at` */
int sunk_body_at(int pos, const float at[3], const float right[3], const float up[3], float unit, float x, float y);   /* (sunk.c) what is over the water of it is there */
float sunk_there(int pos);          /* (sunk.c) how much of it is there: 0 once it fainted or was called back */
void fx_camera(const float eye[3], const float target[3]);
void fx_body(const FxBody *b, unsigned clock, float stir);
void fx_foam(SunkFrame *f, const FxBody *b, unsigned clock, float stir);
void fx_burst(const FxBody *b, float strength);
void fx_draw(SunkFrame *f, int step);
void fx_clear(void);
#endif
