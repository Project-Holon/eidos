#ifndef EIDOS_SHADE_FIGURE_H
#define EIDOS_SHADE_FIGURE_H
#include <stddef.h>
#include "types.h"
#include "shade.h"
#include "num.h"

/* The work space of one sheet: one block, taken once and given back whole. */
typedef struct Arena {
    char *base;
    size_t at, cap, most, over;
    struct Arena *more;
    const volatile int *stop;
} Arena;

#define STOPPED(M) ((M)->a->stop != NULL && *(M)->a->stop)
#define AW 256
#define AHMAX 256
#define NTEX (AW * AHMAX)
#define FW 192
#define FH 160
#define FCX 96
#define FCY 128
#define NFIG (FW * FH)

typedef struct {
    int ix, rot, sx, sy, x, y, n;
} Fr;

typedef struct {
    Fr *fr;
    int n, loop, mode;
} Seq;

typedef struct {
    int sq, x, y;
} Node;

typedef struct {
    Node *n;
    int cnt;
} Multi;

typedef struct {
    int ah;
    u8 atlas[NTEX];
    Seq *cells, *top;
    int ncells, ntop;
    Multi *multi;
    int nmulti;
    int (*head)[12];
    int nhead;
} Side;

#define MAXR 16

typedef struct {
    int l, s, ln, hi, deep, mid;
} Ramp;

typedef struct {
    int x0, y0, x1, y1;
    u32 mask;
    int kind, mat, step;
} Fix;

typedef struct {
    int n;
    int c[64];
} List;

typedef struct {
    List p, only, m;
    int has_inside, has_e;
    double in[5], e[5];
    int tube;
    double tuck, crease, flat, more, cast, egg;
    int npuff;
    double (*puff)[3];
    int has_teeth;
    double teeth[2];
} Shape;

typedef struct {
    int arc;
    int na[2];
    int (*pt[2])[2];
    double turn, e[5];
    int col, nold, old[8][2];
    u32 on;
    List p;
    double n, lng;
    u32 clear;
    int gap;
    double rim;
    int has_x;
    double x[2];
    int has_low;
    double low;
    int nslot;
    int (*slot)[2];
    int has_whole;
    u32 whole;
    double nn;
    int one; /* one: it stays in one piece on one part while the parts move (recipe: first number 2; 31: and in no
                picture may anything slide over it) */
} Shine;

typedef struct {
    char key[16];
    int back, block, female, engine, old, gmat, gidx;
    double A[3];
    double fade;
    int nr;
    Ramp r[MAXR];
    u32 lines, marks;
    int nfix;
    Fix *fix;
    int nglow;
    Fix *glow;
    int nforms;
    List *forms;
    int njoin;
    List *join;
    int nsplit;
    int (*split)[2];
    int nshape;
    Shape *shape;
    int nshine;
    Shine *shine;
    struct People *who; /* a trainer, NULL for a Pokemon */
    const char *notes; /* engine 7: the words at the end of the line (soft.c) */
} Recipe;

void *shade_arena_get(Arena **a, size_t n);
Arena *shade_arena_new(size_t size, const volatile int *stop);
void shade_arena_free(Arena *a);
int shade_recipe_read(const char **p, Recipe *r, Arena **a); /* one line of recipes.txt; 0 at the end */
void shade_recipe_plain(Recipe *r); /* only what it says of the colours */
void shade_side_read(Side *s, const ShadeFiles *f, Arena **a);
void shade_side_colours(const ShadeFiles *f, double (*pal)[3], Arena **a);
#include "people.h"

enum { LINE = 1, MARKL, KEEP, GLOW, GLOSS, GROOVE };

typedef struct {
    double m[6];
} Mat3;

typedef struct {
    int c;
    Mat3 T;
} Quad;

typedef struct {
    double b[6], e[6];
    int has_e, x0, y0, x1, y1;
} Rect;

typedef struct {
    int g, k, c, rest;
    Mat3 T;
} NodeAt;

typedef struct {
    NodeAt *n;
    int *t, layer;
} Rest;

typedef struct {
    int cell[64], ncell;
    int *ts, nt, n, small, rest, npuff;
    double (*xy)[2], (*p)[2];
    float (*P)[2];
    u8 *cnt, *under;
    int kind, disc, axis, bent, face;
    double wall[4];
    double nx, ny, up, over; /* people: 1 limb 2 face 3 flat 4 skirt */
    double rad, at[2], tuck, crease, flat, more, cast, egg;
    double bow;
    const double *teeth;
    double (*puff)[3];
} Form;

typedef struct {
    int n, *i;
    float *w, (*p)[2], (*at)[2];
} Blend; /* what one form gives to the figure: pixel, share, place in the form; at: place in the resting figure (NULL:
            where the pixel is) */

typedef struct {
    Blend *ls;
    int x0, y0, w, h, n, nuse, *use, *z;
    u8 *on, *put, *gap;
    float *dep, **W;
} Mix;

typedef struct {
    int form, mat, n;
    double m[2], c[3], K[3][2];
    int ok;
} Spot;

typedef struct Maps {
    Arena *a;
    const Recipe *r;
    const Side *side;
    int ah, nt;
    Rect *rc;
    int tx[NFIG];
    u8 role[NTEX], step[NTEX], tone[NTEX], air[NTEX], seen[NTEX], seen0[NTEX];
    int8_t mat[NTEX], want[NTEX];
    int own[NTEX], hostc[NTEX];
    double loose[NTEX], depth[NTEX], paint[NTEX];
    NodeAt *node, **at;
    int nnode;
    Rest *rest;
    int nrest, *piece, npiece;
    int (*eye)[2], neye, (*hem)[2], nhem;
    int bx0, by0, bx1, by1, px, py, pw, ph, pn, many;
    double offx, offy, A[3];
    Form *form;
    int nform;
    Mix mix, *more;
    int nmore; /* more: a trainer's other pictures */
    Spot *spot;
    int nspot, havespot;
    struct Rest0 *rest0;
    int nrest0;
    int *jointat, *joint, *formof, *bit, *bits, nbit;
    u8 *sunlev;
    int nunder, (*cov)[2];
    u8 *bare;
    int covered;
    int (*gxy)[2];
    int gw, gh, *gtx;
    float *hid;
    u8 *laid;
    u16 pen[NTEX];
    float (*arm)[4];
    int armmat, *armn;
    float (*armart)[4];
    u8 *ua, *ub, *uc, *ud, *ue, *uf, *ug, *uh, *ui, *uj, *uk, *ul, *um, *un, *uo;
    int *ia, *ib, *ic, *id, *ie;
    double *da, *db, *dc, *dt, (*N)[3], (*pa)[2], (*pb)[2];
    struct Posed *posed; /* the figure in other poses (pose.h); NULL: only at rest */
} Maps;

/* v is at most n off either end */
static inline int wrap(int v, int n)
{
    return v < 0 ? v + n : v >= n ? v - n : v;
}

static inline int ifloor(double v)
{
    const int i = (int)v;
    return i - (v < i);
}

#define SHADE_UNIT .035 /* what the light changes over one texel of a surface */

/* A sheet at work, from its recipe and its files (make.c). */
typedef struct Made {
    Arena *a;
    char *line;
    Recipe recipe;
    Side *side; /* the sprite's own */
    const Side *sheet; /* ... a trainer's laid apart into parts */
    Maps *m;
    struct Soft *soft; /* engine 7 */
} Made;
int shade_begin(Made *o, const ShadeWho *who, const ShadeFiles *files, const volatile int *stop, u32 space);
void shade_end(Made *o);
void shade_made_light(Made *o, const double *L, u16 *pen); /* one light -> the pens of the sheet, by the recipe's engine */
void shade_seen(int dir, double out[3]); /* the direction as the sprite has it */

extern const int k_shade_dy[4], k_shade_dx[4];
double shade_ramp(double x, double a, double b);
double shade_quantile(double *v, int n, double q);
int shade_flood(const u8 *g, int w, int h, int eight, int limy, int limx, int *lab, int *st);
void shade_blur(const double *a, int sw, const u8 *on, int osw, int w, int h, double s, double *out, int outsw,
                double *tmp);
void shade_long_axis(double a, double b, double c, double *o);
Mat3 shade_place_of(const Fr *top, const Fr *p, double x, double y);
void shade_quads(const Side *s, const Quad *q, int n, int *tx, int w, int h, int cx, int cy, int eyes);
void shade_limbs_new(Maps *M);
void shade_limbs_light(Maps *M, const double *L, u8 *lev, int dark, int lit); /* limb.c */
Maps *shade_maps_new(const Recipe *r, const Side *s, Arena *a); /* NULL: stopped */
void shade_maps_light(Maps *M, const double *L, u16 *pen); /* one light -> the pens of the sheet, 128 x 256 */
void shade_maps_steps(Maps *M, const double *L, u8 *lev, double *near);
void shade_maps_slope(Maps *M, const double *L, double *out);
int shade_form_flat(const Form *F); /* it takes the light as a whole */
int shade_maps_glow(Maps *M, const Pic *pic, int npic, const double (*pal)[3], const float (*face)[3], u8 *out, double *hue);
#endif
