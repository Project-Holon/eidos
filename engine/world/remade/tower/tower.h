/*
 * engine/world/remade/tower/tower.h -- what the files of remade/tower/ share.
 *
 * tower.c runs the settings in their order; each is one function that takes the
 * model (Tower) and the setting's numbers.
 */

#ifndef EIDOS_WORLD_REMADE_TOWER_H
#define EIDOS_WORLD_REMADE_TOWER_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../remade.h"

typedef struct {
    const RmTri *t;
    const RmBatch *b;
    double n[3];
} Ft;

/* One model being completed: its faces, where what is made goes, and the settings several passes read. */
typedef struct {
    Ft *f;                              /* the model's triangles */
    unsigned nf;
    const RmTex *tex;
    unsigned ntex;
    const char *opt;
    RmOut *out;
    double corner;                      /* `corner` */
    int twofirst, mirror_lit, wall_lit; /* `twofirst`, `mirrorlit`, `walllit` */
    int lean;                           /* `mirrorlean=Y0:Y1:A:B`, set */
    double leans[4];
    char keep[1024];                    /* `edgekeep` */
    int got;                            /* how many numbers the piece of the setting gave */
} Tower;

/* how a face's texture runs by z (a) and y (b) */
typedef struct { double u0, v0, ua, ub, va, vb, a0, b0; } Map;

static inline void map_at(const Map *m, double z, double y, double uv[2])
{
    uv[0] = m->u0 + m->ua * (z - m->a0) + m->ub * (y - m->b0);
    uv[1] = m->v0 + m->va * (z - m->a0) + m->vb * (y - m->b0);
}

/* faces.c */
void tower_two(const Tower *tw, const double bx[4]);
void tower_two_first(const Tower *tw, const double bx[4]);
void tower_two_later(const Tower *tw, const double bx[4]);
void tower_retex(const Tower *tw, const double r[9]);
void tower_cutx(const Tower *tw, const double c[4]);
void tower_clip(const Tower *tw, const double v[3]);
void tower_uclamp(const Tower *tw, const double uc[7]);
void tower_picin(const Tower *tw, const double v[2]);
void tower_hide(const Tower *tw, const double h[7]);
void tower_twoback(const Tower *tw, const double z[1]);

/* geometry.c */
void tw_normal_of(const RmTri *t, double n[3]);
void tw_lit_as(RmOut *out, unsigned first, const RmTri *src);
int tw_on_face_tol(const Ft *f, unsigned nf, const double p[3], const double n[3], double tol);
int tw_on_face(const Ft *f, unsigned nf, const double p[3], const double n[3]);
int tw_map_of(const RmTri *t, Map *m);
void tw_emit_clipx(RmOut *out, unsigned id, int cull, const unsigned char rgb[3], const double p[3][3],
                       const double uv[3][2], double xlo, double xhi);
void tw_quad(RmOut *o, unsigned src, const unsigned char rgb[3], const double p[4][3], const double t[4][2],
                 const double outn[3]);
void tw_corners_as(RmOut *out, unsigned first, const RmTri *src, const double p[3][3]);

/* copies.c */
void tower_halfturn(const Tower *tw, const double h[13]);
void tower_mirror(const Tower *tw, const double bx[10]);
void tower_reside(const Tower *tw, const double r[4]);

/* walls.c */
void tower_wall(const Tower *tw, const double w[6]);
void tower_panel(const Tower *tw, const double v[9]);
void tower_panelx(const Tower *tw, const double p[9]);
void tower_panelz(const Tower *tw, const double v[11]);

/* cliff.c */
void tower_stepsx(const Tower *tw, const double p[16]);
void tower_bankdown(const Tower *tw, const double v[6]);
void tower_backof(const Tower *tw, const double v[3]);

/* closes.c */
void tower_shell(const Tower *tw, const double s[8]);
void tower_pane(const Tower *tw, const double v[2]);
void tower_backz(const Tower *tw, const double b[5]);
void tower_under(const Tower *tw, const double v[5]);

/* bands.c */
void tower_lid(const Tower *tw, const double d[7]);
void tower_bandx(const Tower *tw, const double v[12]);
void tower_darkz(const Tower *tw, const double d[5]);
void tower_darky(const Tower *tw, const double d[5]);
void tower_band(const Tower *tw, const double d[11], int axis);
void tower_decal(const Tower *tw, const double d[10]);

/* foot.c */
void tower_foot(const Tower *tw, const double v[1]);

/* thick.c */
void tower_thick(const Tower *tw, const double v[2]);

/* room.c */
typedef struct { double a, b; } TwSpan;     /* a stretch of an edge, from its first corner */
#define TW_SPANS 16                         /* the most tw_edge_left gives */
int tw_edge_left(const RmOut *out, const double p0[3], const double ed[3], double len, const double look[3], double y0,
                 double y1, TwSpan *left);
int tw_draw_is_floor(const Ft *f, unsigned nf, const RmBatch *b);
const Ft *tw_near_wall(const Ft *f, unsigned nf, const double mid[3], double ym);
const unsigned char *tw_wall_rgb(const Ft *f, unsigned nf, const Ft *pic);
void tower_blockwalls(const Tower *tw, double y0);
void tower_edgewalls(const Tower *tw, const double v[2]);
void tower_rimwalls(const Tower *tw, const double r[5]);

/* props.c */
void tower_props(const Tower *tw, const double v[3]);

#endif /* EIDOS_WORLD_REMADE_TOWER_H */
