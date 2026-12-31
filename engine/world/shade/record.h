/* engine/world/shade/record.h -- a finished sheet, packed (record.c). */
#ifndef EIDOS_SHADE_RECORD_H
#define EIDOS_SHADE_RECORD_H

#include "shade.h"

typedef struct ShadeDraft {
    u64 files_sum, key;
    int dir, dirs;              /* the direction it is for; or -1, and 64 of them; or SHADE_ANY_DIR, and one */
    const u8 *texels;           /* one byte each */
    const u16 *pens;            /* dirs x SHADE_TEXELS, as shade_maps_light gives them */
    u32 glow_most;
    float hue[3];
    const u8 *glow;             /* NULL: none */
} ShadeDraft;

/* *rec (free it) and its size; 0, or -1 with no memory. */
int shade_record(const ShadeDraft *d, u8 **rec, u32 *n);

#endif
