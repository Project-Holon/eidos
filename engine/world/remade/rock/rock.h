/*
 * engine/world/remade/rock/rock.h -- the working record of the rock builder
 * (rock.c), shared by the files of this folder, and the hand-drawn faces.
 */

#ifndef EIDOS_ENGINE_WORLD_REMADE_ROCK_H
#define EIDOS_ENGINE_WORLD_REMADE_ROCK_H

#include "../remade.h"

#define PI 3.14159265358979323846
#define MAXPX 64                /* the largest picture                          */
#define AW 512                  /* the texture's width                          */
#define GUT 2                   /* the gap between two layers in it             */

/* What a cell is: a face of one of the six directions, the shadow, the ripple. */
enum { SOUTH, NORTH, EAST, WEST, TOP, UNDER, SHADOW, RING };

typedef struct Cell { unsigned char kind; short plane, a, b, pi, pj; } Cell;
struct Layer;

typedef struct Rk {
    const RmBatch *bt;          /* the card                                     */
    const RmTex *tx;
    const char *opt;            /* its settings (rock.c's head)                 */
    RmOut *out;
    unsigned src;               /* the triangle whose material the body takes   */

    /* the picture (picture.c): columns left to right, rows top to bottom */
    int W, H, HH;               /* its size; HH: its rows with the faces under it */
    int pat_h;                  /* the rows of the pictures in pat (H grows later for the part under water) */
    unsigned char *pic;         /* HH * W * 4 */
    unsigned npat;              /* the pictures of its pattern animation, H * W * 4 each (the first is `pic`) */
    unsigned char *pat[8];
    unsigned char mask[MAXPX][MAXPX], mmask[MAXPX][MAXPX];      /* the thing's pixels: the body's side; with the mouth */
    unsigned char hmask[MAXPX][MAXPX];  /* `handle`: the handle's pixels        */
    int handle_c;
    unsigned keys[8], nkey;
    int has[MAXPX], sa[MAXPX], se[MAXPX];       /* a row's kept pixels: columns sa .. se - 1 */
    int jtop, jlast, rowlast;
    int topskip;                /* the picture's first rows that are its outline alone (2; `top`) */
    int mouth_n, mouth_j0;      /* `mouth`: its rows                            */
    int lip_n, lip_px[MAXPX][2], nlip;  /* `lip`: its rows and colours          */
    double foot[3], width, stand;       /* where the card stands, its width, how much of its length it stands high */
    double s, sv;               /* a block's edge and height, map units         */

    /* the body (body.c): H rows, D blocks north to south, W west to east */
    int R, D, rmax;             /* the middle, the depth, the widest row        */
    unsigned char *vox;         /* a block is there                             */
    short *colp;                /* its pixel: column, row                       */
    double cen[MAXPX], rbase[MAXPX], rcap;      /* a row's middle and half width; the widest without a boss */
    double dfac[MAXPX], doff[MAXPX];    /* `depth`                              */
    int lathe;                  /* wrap=lathe                                   */
    unsigned boss[8], nboss;
    double per, reach, bump;
    int has_reach, has_bump, fat;
    int face_row[4];            /* the first row of each side's picture         */
    int water_row;              /* the first row under the water; 0: none        */
    double sink;                /* how deep it stands in the ground             */

    /* its faces (layers.c) */
    int top_j0, top_j1;         /* `toppic`                                     */
    int planes[6][MAXPX * 2 + 8], nplane[6];
    Cell *cell;
    unsigned ncell, ccell;
    struct Layer *lay;
    int nlay, shadow_layer, ring_layer;
    double shc;                 /* the shadow's middle column                   */
    int AH;                     /* the texture's height                         */
    unsigned char *atlas, *filled;
    int fail;
} Rk;

#define VOX(jj, kk, ii) r->vox[((size_t)(jj) * (size_t)r->D + (size_t)(kk)) * (size_t)r->W + (size_t)(ii)]
#define FILLED(jj, kk, ii) \
    ((jj) >= 0 && (jj) < r->H && (kk) >= 0 && (kk) < r->D && (ii) >= 0 && (ii) < r->W && VOX(jj, kk, ii))
/* map units from the body's blocks */
#define X_OF(ii) (r->foot[0] + ((ii) - r->W / 2.0) * r->s)
#define Y_OF(jj) (r->foot[1] + (r->jlast + 1 - (jj)) * r->sv - r->sink)         /* the top of row jj */
#define Z_OF(kk) (r->foot[2] + ((kk) - r->R) * r->s)                            /* +z is south */

static inline const unsigned char *pp(const Rk *r, int c, int j)
{
    return r->pic + ((size_t)j * (size_t)r->W + (size_t)c) * 4u;
}

static inline unsigned rgb_of(const unsigned char *p)
{
    return ((unsigned)p[0] << 16) | ((unsigned)p[1] << 8) | p[2];
}

int rk_picture(Rk *r);          /* picture.c */
int rk_body(Rk *r);             /* body.c */
int rk_layers(Rk *r);           /* layers.c */
void rk_free(Rk *r);

/* --- drawn.c --- */

/* Each: lines "[east]", "[north]", "[west]" and rows "ROW FIRST LETTERS", then NULL. */
extern const char *const k_rock_faces_cave[];
extern const char *const k_rock_faces_open[];
extern const char *const k_rock_faces_water[];
extern const char *const k_rock_faces_plant[];

/* The side of a rock in water from its widest row down (body.c, go_under). */
#define ROCK_SIDE_ROWS 15
extern const char *const k_rock_side_water[4][ROCK_SIDE_ROWS];

/* A bloom of a bunch of flowers, set on the body: `angle` degrees round it (0 south, 90 east), at the picture's row
 * `row`, `out` of the body's radius there from its middle (1: on its side; less: on its top); its kind ('O' orange,
 * 'Y' yellow, 'P' peach) and its size in pixels.  The list ends with kind 0. */
typedef struct RockBloom {
    short angle;
    float row, out;
    char kind;
    float rad;
} RockBloom;

extern const RockBloom k_bunch_flowers[];

#endif /* EIDOS_ENGINE_WORLD_REMADE_ROCK_H */
