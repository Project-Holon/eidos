/*
 * engine/platform/plat_sun.h -- what a frame's sun or moon shadows are made of.
 *
 * The frame carries a light (G3dSnapshot.sun, sdk/field_sun.c).  From its polygons this file makes the two things a
 * presenter needs: the triangles that cast, seen from the light, and for each vertex of the frame its place in that
 * view and how much it can be shaded.  The presenter draws the first into a depth picture (once a frame, however many
 * times the frame is drawn) and looks each pixel up in it.
 */
#ifndef EIDOS_PLAT_SUN_H
#define EIDOS_PLAT_SUN_H

#include "hw3d.h"

#define SUN_MAP_SIZE 2048u          /* the depth picture, texels a side */
#define SUN_CAST_FLOATS 9u          /* x, y, z (-1..1), s, t, the polygon's range of s and t (4) */
#define SUN_RECV_FLOATS 6u          /* u, v, depth (0..1), how much it can be shaded (0..1), 2 more: level, 4 more: ROOTED,
                                     * 8 more: it can have the shadow at the foot of things;
                                     * the map's x and z */

typedef struct SunRun {
    s32 slot;                       /* the snapshot's texture, -1: none */
    int wrap;                       /* as GpuRun.wrap */
    int free;                       /* it leaves no shadow at its foot: a person, who has the round one, and a slope */
    unsigned first, count;          /* vertices */
} SunRun;

typedef struct SunFrame {
    int on;                         /* this frame has shadows to draw */
    unsigned serial;                /* the snapshot it is for */
    int have;
    float *recv;                    /* a polygon after another, as fans: the order and count of the presenter's own */
    unsigned n_recv, cap_recv;
    float *cast;
    unsigned n_cast, cap_cast;
    SunRun *run;
    unsigned n_run, cap_run;
    float shade[4];                 /* what a whole shadow leaves of each colour, and how much of it there is */
    float lit[4];                   /* what the light makes of each colour, and the share of the foot's shadow */
    float painted;                  /* what is left of a painted shadow */
    float unit[4];                  /* a unit in u, v and depth, and the height of the light (sine) */
    float edge[4];                  /* the edge's half width at the caster, its growth with each unit away from it, its
                                     * most, in units; the side of the map's squares it is made of, 0: smooth */
    float faint[2];                 /* what is left of the shadow far from its caster, and how far */
    float map[2][3];                /* a unit along the map's x, and z, in u, v and depth */
} SunFrame;

/* Fills `f` for the snapshot; 1 when it is a new frame, whose depth picture is still to be drawn. */
int sun_frame(SunFrame *f, const G3dSnapshot *s);
void sun_frame_free(SunFrame *f);

#endif /* EIDOS_PLAT_SUN_H */
