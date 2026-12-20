/*
 * engine/world/remade/building/building.h -- the working record of the builder
 * of a building's back (building.c), shared by the files of this folder.
 */

#ifndef EIDOS_ENGINE_WORLD_REMADE_BUILDING_H
#define EIDOS_ENGINE_WORLD_REMADE_BUILDING_H

#include "../remade.h"

/* A triangle of the model, or one made here (`added`: a twin, not the model's own). */
typedef struct Tr {
    double p[3][3], n[3];
    float uv[3][2];
    unsigned id;
    unsigned char rgb[3];
    const RmBatch *bt;
    int added;
} Tr;

/* An edge, its ends in quarter units; `owner`: the first triangle that has it, `third`: that one's corner off it. */
typedef struct Edge { int a[3], b[3]; int owner, count, third; } Edge;

#define BLD_PPU 2.0             /* the back wall's picture: pixels to a map unit */

typedef struct Building {
    const RmTex *tex;
    unsigned ntex;
    const char *opt;            /* the model's settings (building.c's head)     */
    RmOut *out;

    Tr *tr;                     /* the triangles: the model's n0, then those made */
    unsigned n, n0;
    double lo[3], hi[3], ground;        /* the box they fill; its lowest height */

    /* where the back wall stands (back.c) */
    Edge *ed;
    unsigned ne;
    double setback;             /* how far it is set in from the roof's edge    */
    double wx0, wx1, wzn, wzs;  /* the side walls: west, east, north and south end */
    double (*quad)[4][3];       /* its pieces: top, top, foot, foot             */
    unsigned char *qside;       /* a piece that looks east or west              */
    unsigned nq;
    int fitted;                 /* `fit`: one piece between the side walls      */
    double ret[16][4];          /* `inset`'s return walls: x, from z, to z, height */
    unsigned nret;

    /* what it wears (picture.c) */
    int east, ax, dp;           /* the east side's picture; the axis across it, the one it is looked along */
    double xa, xb, yb;          /* the picture's left and right end and top, map units */
    int Wm, Hm;                 /* its size in pixels                           */
    unsigned char *px, *ok;     /* its pixels, and which of them the front gave */
    double plain;               /* `plain`: the plain place (1e30: none)        */
    int tx;                     /* its column, -1: none                         */
    int flatw;                  /* `flat=1`: the plain place's column all across: bands, no openings */
    double er[8][5];            /* `erase`'s places                             */
    unsigned ner;
    double sp0, sp1, spn[8][4]; /* `span`, `spans`                              */
    unsigned nspan;

    /* its triangles (wall.c) */
    unsigned src;               /* the triangle whose material it takes         */
    unsigned char white[3], dark[3];
    double qx0, qx1;            /* its west and east end                        */
    double gb[7], gd[16][3];    /* `gable`: its numbers; each set-in piece's way back out to the wall */
    unsigned gq[16], ngq;       /* and the set-in pieces                        */
} Building;

/* building.c */
char *bld_next(char *s);
void bld_add(Building *h, Tr *t, const unsigned char rgb[3]);

/* faces.c */
void bld_tri_normal(Tr *t);
double bld_ray_hit(const Tr *t, const double o[3], const double d[3]);
int bld_covered(const Tr *tr, unsigned nt, const double c[3], const double n[3]);
int bld_wall_px(const Tr *t, const RmTex *tex, unsigned ntex, double x, double y, double z, unsigned char *out4);
double bld_roof_hit(const Tr *tr, unsigned n, unsigned skip, const double o[3], const double d[3], double far);

/* roof.c */
void bld_loose_pieces(Building *h);
void bld_walls_both_sides(const Building *h);
void bld_roof_twin(Building *h);
void bld_door(const Building *h);
void bld_twin_band(const Building *h);
void bld_valley(const Building *h);
void bld_rim(const Building *h);

/* back.c */
void bld_open_edges(Building *h);
void bld_front_setback(Building *h);
void bld_side_walls(Building *h);
void bld_drainpipes(const Building *h);
void bld_back_pieces(Building *h);
void bld_fit_to_sides(Building *h);
void bld_back_plane(Building *h);

/* picture.c, wall.c */
int bld_picture(Building *h);
void bld_wall(Building *h);

#endif /* EIDOS_ENGINE_WORLD_REMADE_BUILDING_H */
