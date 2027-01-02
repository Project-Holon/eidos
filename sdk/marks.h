/*
 * sdk/marks.h -- the marks the Pokemon behind the player leaves on the ground,
 * as numbers (footprints.txt, docs/footprints.md).
 *
 * Lengths are map units: a cell is 16, the player's own print 3 x 6.  Times
 * are frames of the field, 30 a second: the player walks a cell in 8.
 */
#ifndef BW_PORT_MARKS_H
#define BW_PORT_MARKS_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

enum { BW_MARKS_NONE, BW_MARKS_STEPS, BW_MARKS_SLITHER, BW_MARKS_DRAG, BW_MARKS_ROLL, BW_MARKS_HOP };

#define BW_MARKS_LANDINGS 16        /* of a pattern, before it repeats */
#define BW_MARKS_FEET     12        /* of one landing */

enum { BW_MARKS_SAND = 1, BW_MARKS_SNOW = 2, BW_MARKS_MUD = 4, BW_MARKS_PUDDLE = 8, BW_MARKS_GROUNDS = 15 };

typedef struct BwMarksFoot {
    float side, ahead;              /* from its middle: to its right, and the way it goes */
    float turn;                     /* degrees, to the right */
} BwMarksFoot;

typedef struct BwMarks {
    int   style;
    int   feet;                     /* STEPS: how many it has */
    float cadence;                  /* frames from one landing to the next ... */
    float stride;                   /* ... or map units, when it is not 0 */
    int   legs;                     /* 1: the sprite's legs move with the landings; 0: at the game's own pace */
    float size;                     /* a print's length; a trail's width; a dent's width */
    float width;                    /* between the left and the right feet */
    float length;                   /* between the hindmost and the foremost */
    float turn;                     /* each foot's toes, outwards */
    float side, ahead;              /* all of it moved */
    float corner;                   /* a trail: the radius it turns in, 0 sharp, 8 the widest a cell has room for */
    float wave, wavelength;         /* SLITHER: how far to each side, and how long a wave is */
    int   strength;                 /* 1 to 31 */
    int   stay, fade;               /* frames it is whole, and goes */
    int   grounds;
    u32   print;                    /* the species whose footprint it is, 0: a plain oval */
    char  png[128];                 /* or a mod's picture */
    int   landings;                 /* the pattern, repeated */
    int   at[BW_MARKS_LANDINGS];    /* how many feet come down in each */
    BwMarksFoot foot[BW_MARKS_LANDINGS][BW_MARKS_FEET];
    int   turns;                    /* `order`: how many turns it has, 0: pairs across, as a trot */
    u8    turn_feet[BW_MARKS_LANDINGS], turn_foot[BW_MARKS_LANDINGS][BW_MARKS_FEET];        /* the feet by their numbers */
    int   own_pattern;              /* a line gave it: feet, width and length do not make it */
} BwMarks;

/* What the game's files say of a species, and its walking picture. */
typedef struct BwMarksBody {
    u32   species;
    u32   form;                     /* the body form of the Pokedex search, 0 to 13 (a/0/9/8, file 2) */
    int   has_print;
    int   in_air;                   /* its picture flies, it is a Flying type, or it can have Levitate */
    float foot;                     /* from the sprite's middle to the foot that is down, 0: the picture does not show it */
    float wide;                     /* of its lowest 5 rows, from the front */
    float deep;                     /* of its lowest 4 rows, from the side */
} BwMarksBody;

/* The marks a species has when no mod says anything. */
void bw_marks_default(BwMarks *m, const BwMarksBody *b);

/* One line's settings (what stands after the `=`) put over `m`.  0; 1 when it has a setting this eidos does not know, which
 * is passed over (`why` names it: a mod made for a later one); -1 when the line is left out, with the reason. */
int  bw_marks_apply(BwMarks *m, const BwMarksBody *b, const char *settings, char *why, int why_size);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_MARKS_H */
