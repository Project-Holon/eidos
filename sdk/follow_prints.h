/*
 * sdk/follow_prints.h -- the marks of the Pokemon behind the player on the ground (docs/footprints.md): which ones it has,
 * their pictures, and the ones that lie there.
 */
#ifndef BW_PORT_FOLLOW_PRINTS_H
#define BW_PORT_FOLLOW_PRINTS_H

#include "marks.h"

struct FieldMap;

/* ---- which (sdk/follow_table.c) ---- */

/* Reads every mod's footprints.txt (bw_follow_load). */
void bw_prints_load(void);
/* A line of it, for the mod check: 1 blank, 0 taken, 2 taken but for a setting this eidos does not know, -1 left out
 * (`why` for both). */
int  bw_prints_check_line(const char *line, char *why, int why_size);
/* The marks of a species' form with the walking picture `code`; `print`: its footprint, 16 x 16, not 0 where pressed. */
void bw_prints_of(u32 species, u32 form, u32 code, BwMarks *m, u8 print[256]);

/* ---- on the ground (sdk/follow_prints.c) ---- */

enum { BW_PRINTS_EARTH, BW_PRINTS_SNOW, BW_PRINTS_SAND, BW_PRINTS_NOWHERE };

/* What it does in this frame of the field. */
typedef struct BwPrintsStep {
    int walks;                      /* it is on its way from one cell to the next */
    int dir;                        /* 0 up, 1 down, 2 left, 3 right */
    int next;                       /* the way it goes on from the cell it comes to, -1: not known yet */
    int x, y, z;                    /* where its feet are, fx32 */
    int way_x, way_z;               /* where it is on its way from cell to cell: it is drawn a little behind that */
    int ground;                     /* BW_PRINTS_* there */
    int kind;                       /* the BW_MARKS_SAND ... bit of it */
} BwPrintsStep;

/* A frame: marks fade, and new ones come.  The sprite's legs as they should stand: 0 or 1, and how high it is in its
 * step (0: on the ground); -1 when they stay the game's. */
int  bw_prints_frame(const BwMarks *m, const u8 print[256], const BwPrintsStep *s, int *phase);
/* Other marks from now on, or none: what lies there stays and fades. */
void bw_prints_changed(void);

/* The field's effects are made, and go (stubs/ov/patch_ov021_fldeff_footmark.c). */
void eidos_prints_ready(void *sys, void *arc, void *effects, const u16 *pictures);
void eidos_prints_gone(void);

#endif /* BW_PORT_FOLLOW_PRINTS_H */
