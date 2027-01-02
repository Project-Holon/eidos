/* engine/world/shade/pose.h -- the light on a figure in another pose: what light.c and poses.c share. */
#ifndef EIDOS_SHADE_POSE_H
#define EIDOS_SHADE_POSE_H
#include "figure.h"

/* The figure as it is drawn in one pose: for each of its NFIG places the texel, the part, and how far in front it lies. */
typedef struct Drawn {
    int tx[NFIG], part[NFIG];       /* -1: none; part: none for a line and for what glows, too */
    u8 line[NFIG];
    float dep[NFIG];
} Drawn;

/* How far a part has turned from the resting pose. */
typedef struct Turn {
    double c, s;                    /* in the picture, clockwise: cosine and sine */
    double down, right;             /* out of the picture, radians */
} Turn;

typedef struct Posed {
    const Mat3 *go;                 /* of each cell: what has moved it since the resting pose, */
    const u8 *gone;                 /* ... whether that is known, */
    const int *stands;              /* ... the cell at rest it is in place of, -1 */
    double *under;                  /* of each texel: how deep it lies in another part's shadow at rest, below 0 not */
    int fell;                       /* under is there */
    const Drawn *now;               /* NULL: the figure at rest */
    const Turn *turn;               /* of each part */
    Drawn rest;
    /* a value for each texel of the sheet, under the battle's light: */
    double *field, *slope;          /* at rest: above 0 in the light; the same without the artist's own shade */
    u8 *lit;                        /* ... what became of it */
    double *thrown;                 /* the shade its parts throw at rest */
    double *edge;                   /* how deep it lies in the light or the shade at rest */
    double *fold;                   /* how much sooner it falls into the shade, being beside a drawn line */
    double *a, *b, *c, *d;          /* work space */
    u8 *mark, *mark2, *mark3, *mark4;
    int *part;                      /* its part, -1 none */
    int (*next)[8];                 /* its neighbours: 4 in its part, 4 in parts it goes over into; -1 none */
    int *some, n_some;              /* the texels that have any */
    int *close;                     /* of a texel that does not show in the pose at hand: the one it goes with */
    int *rim, *stack, *slot;        /* rim: the nearest texel that shows at rest, itself when it does */
    u8 *with;                       /* parts x parts: they go over into each other with no line between them */
    double *room;                   /* dots of each part in the resting figure */
} Posed;

/* The work space for a figure's poses, one block (free it).  rest: its resting pose.  NULL with no memory. */
Posed *shade_posed_new(Maps *M);
/* After shade_maps_light has gone over the resting figure with M->posed set: what the poses start from. */
void shade_posed_rest(Maps *M, const double *L);
/* In shade_maps_steps, for M->posed->now: slope and f as there; edge: above 0 in the light. */
void shade_posed_light(Maps *M, const double *L, double *slope, double *f, double *edge);

extern int shade_walk_most;        /* how many ticks of a sequence are gone through (a test sets less) */

#endif
