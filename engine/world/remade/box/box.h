/*
 * engine/world/remade/box/box.h -- what the files of remade/box/ share.
 */

#ifndef EIDOS_WORLD_REMADE_BOX_H
#define EIDOS_WORLD_REMADE_BOX_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../remade.h"

typedef struct {
    RmOut *o;
    unsigned src;
    unsigned char rgb[3];
} Bx;

/* A quad a b c d (round its edge) that looks along `n`, each corner its uv. */
static inline void bx_quad(const Bx *x, const double p[4][3], const double uv[4][2], const double n[3], double shade)
{
    double e1[3], e2[3], fn[3];
    unsigned char rgb[3];
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = p[1][k] - p[0][k];
        e2[k] = p[2][k] - p[0][k];
        rgb[k] = (unsigned char)(int)(x->rgb[k] * shade);
    }
    rm_cross(e1, e2, fn);
    if (rm_dot(fn, n) >= 0.0) {
        rm_tri(x->o, x->src, -1, 1, rgb, p[0], p[1], p[2], uv[0], uv[1], uv[2], 2, 0);
        rm_tri(x->o, x->src, -1, 1, rgb, p[0], p[2], p[3], uv[0], uv[2], uv[3], 2, 0);
    } else {
        rm_tri(x->o, x->src, -1, 1, rgb, p[0], p[2], p[1], uv[0], uv[2], uv[1], 2, 0);
        rm_tri(x->o, x->src, -1, 1, rgb, p[0], p[3], p[2], uv[0], uv[3], uv[2], 2, 0);
    }
}

/* close=2: a chair's plain frame (`on`: a pixel of it found), for the faces made at its back and over its open ends;
 * `ax`, `front`: the axis the chair faces along and its front's sign (from the back rest toward the seat). */
typedef struct {
    int on, ax, front;
    double uv[2];
    unsigned char rgb[3];
} Plain;

/* A side is drawn over only while its faces cover less of it than this (close=1 `cover=C`; 0.1: only a side that is
 * missing outright, so no new face lies on a face the model has). */
#define BOX_COVER 0.9

/* flat.c */
void box_flat(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out);
void box_lie(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out);
void box_slab(const RmBatch *bt, const RmTex *tex, unsigned ntex, const char *opt, RmOut *out);

/* close.c */
void box_close_side(const RmBatch *b, unsigned nb, const double lo[3], const double hi[3], int only, double least,
                           const Plain *plain, RmOut *out);
void box_close(const RmBatch *b, unsigned nb, double least, RmOut *out);

/* chair.c */
void box_pieces(const RmBatch *b, unsigned nb, int sym, RmOut *out);

#endif /* EIDOS_WORLD_REMADE_BOX_H */
