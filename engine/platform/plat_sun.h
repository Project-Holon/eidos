/*
 * engine/platform/plat_sun.h -- what a frame's sun or moon shadows are made of.
 *
 * The frame carries a light (G3dSnapshot.sun, sdk/field_sun.c).  From its polygons this file makes the two things a
 * presenter needs: the triangles that cast, seen from the light, and for each vertex of the frame its place in that
 * view and how much it can be shaded.  The presenter draws the first into a depth picture (once a frame, however many
 * times the frame is drawn) and looks each pixel up in it.
 *
 * In a battle on the real map (sun_battle_frame) the map is not in the frame's polygons: the presenter draws the scene
 * itself into the light's view, and shades it.  Here the Pokemon and the trainers are made to cast and to be shaded.
 * The light sees three boxes round the battle, each wider than the one before; they stand still with the map, whatever
 * the camera does.  All lengths are in the map's units, as in the field.
 */
#ifndef EIDOS_PLAT_SUN_H
#define EIDOS_PLAT_SUN_H

#include "hw3d.h"

/* A console's GPU (EIDOS_LIGHT_SHADOWS): a smaller depth picture and fewer reads of it a pixel, nearly the same shadows. */
int sun_light(void);
#define SUN_MAP_SIZE (sun_light() ? 1024u : 2048u)  /* the depth picture, texels a side */
#define SUN_CAST_FLOATS 9u          /* x, y, z (-1..1), s, t, the polygon's range of s and t (4) */
#define SUN_RECV_FLOATS 6u          /* u, v, depth (0..1), how much it can be shaded (0..1), 2 more: level, 4 more: ROOTED, 8 more: a battle sprite,
                                     * the map's x and z */

typedef struct SunRun {
    s32 slot;                       /* the snapshot's texture, -1: none */
    int wrap;                       /* as GpuRun.wrap */
    unsigned alpha;                 /* 31: whole; under it, that much of its shadow */
    unsigned first, count;          /* vertices */
} SunRun;

/* What the light sees of a battle's map: a place (battle space, 1) by the three rows is u, v and depth, 0..1. */
#define SUN_BOXES 3u
typedef struct SunBox {
    float row[3][4];
    float unit[4];                  /* as SunFrame.unit */
    float map[2][3];                /* as SunFrame.map */
} SunBox;

/* A battle's thrown ball casts beside the depth picture, straight from its own picture: it is too small for the squares of
 * the map or for the edge of the others' shadows, so its shadow has the grain of that picture. */
typedef struct SunBall {
    int on;
    s32 slot;                       /* the snapshot's texture */
    float st[2][3];                 /* a place in the near box (u, v, 1) by the two rows is the texel over it */
    float ends[4];                  /* the picture's part that is the ball's polygon: s, t, s, t, in texels */
    float how[4];                   /* its depth, how much of it there is (0..1), half the width of its edge in units (0:
                                     * none), texels a unit */
} SunBall;

/* The ground under a place, looked for again only when the place or the scene is another: its x, height and z, and how much
 * lower the ground is drawn; scene_gen 0: none looked for. */
typedef struct SunGround {
    u32 scene_gen;
    float at[3], drop;
} SunGround;

/* A piece of the frame's ground, on the map. */
typedef struct SunFloor {
    float at[4][3], nrm[3];
    float lo[2], hi[2];             /* its ends along x and z */
    unsigned count;
} SunFloor;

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
    SunFloor *floor;                /* what people can stand on, found at the frame's first person */
    unsigned n_floor, cap_floor;
    int floors;
    float shade[4];                 /* what a whole shadow leaves of each colour, and how much of it there is */
    float lit[4];                   /* what the light makes of each colour (the fourth: 0) */
    float painted;                  /* what is left of a painted shadow */
    float unit[4];                  /* a unit in u, v and depth, and the height of the light (sine) */
    float edge[4];                  /* the edge's half width at the caster, its growth with each unit away from it, its
                                     * most, in units; the side of the map's squares it is made of, 0: smooth */
    float faint[2];                 /* what is left of the shadow far from its caster, and how far */
    float map[2][3];                /* a unit along the map's x, and z, in u, v and depth */
    /* a battle's: */
    float dir[3];                   /* toward the light */
    float scale;                    /* a unit of the map in the battle's space */
    SunBox box[SUN_BOXES];
    float to_map[2][3];             /* a place's x and z on the map: rows for (x, z, 1) */
    SunGround ground[G3D_BACKDROP_SPRITES], home[G3D_BACKDROP_SPRITES]; /* under each sprite, and under its slot */
    float ball;                     /* how far from the camera the thrown ball was as a particle, 0: none this throw */
    SunBall thrown;
} SunFrame;

/* Fills `f` for the snapshot; 1 when it is a new frame, whose depth picture is still to be drawn. */
int sun_frame(SunFrame *f, const G3dSnapshot *s);
/* The same for a battle's: `bound` holds a sphere a draw of the scene (or NULL), `reach` the scene's ends (x0, y0, z0, x1,
 * y1, z1), battle space. */
int sun_battle_frame(SunFrame *f, const G3dSnapshot *s, const float (*bound)[4], const float reach[6]);
void sun_frame_free(SunFrame *f);

#endif /* EIDOS_PLAT_SUN_H */
