/*
 * engine/world/place/decals.h -- what the files share that lay the map's level pictures on what is under them: decals.c
 * (the floor's flat pictures), shallows.c (the shallow water and the waves on the sand) and rock_foam.c (the water round
 * the rocks).  Nothing else includes this header.
 */

#ifndef EIDOS_ENGINE_WORLD_PLACE_DECALS_H
#define EIDOS_ENGINE_WORLD_PLACE_DECALS_H

#include "place.h"

#define DECAL_MAX_H 6.0f            /* map units: how far a picture may lie over the surface it is laid on */
/* The shallows' sheet over the sea.  Our choice: under what is laid at DECAL_LIFT, and under the feet, which stand
 * GROUND_LIFT of the battle over it (0.11 at the usual scale), so a shadow there shows. */
#define SHALLOW_LIFT (DECAL_LIFT * 0.2f)

/* (a triangle whose corners turn so that its front looks up: the ground's own winding) */
static inline int up_tri(const BmapVertex *v)
{
    return (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z) > 0.0f;
}

static inline long long pos_key(const BmapVertex *v)
{
    long long qx = (long long)lroundf(v->x * 4.0f) & 0xFFFFF, qy = (long long)lroundf(v->y * 4.0f) & 0xFFFFF;
    long long qz = (long long)lroundf(v->z * 4.0f) & 0xFFFFF;

    return (qx << 40) | (qy << 20) | qz;
}

/* Some of the scene's triangles by the cells of DECAL_CELL they cover, seen from above: those of cell c are
 * idx[start[c]..start[c + 1]), in the scene's order. */
#define DECAL_CELL  32.0f

typedef struct {
    float x0, z0, x1, z1;               /* the ground they cover; x1 < x0: there is none */
    int gw, gh;
    unsigned *start, *idx;
} TriCells;

/* The cell of (x, z), a place on the ground the cells cover. */
static inline unsigned cell_at(const TriCells *g, float x, float z)
{
    return (unsigned)((int)((z - g->z0) / DECAL_CELL) * g->gw + (int)((x - g->x0) / DECAL_CELL));
}

static inline int in_cells(const TriCells *g, float x, float z)
{
    return x >= g->x0 && x <= g->x1 && z >= g->z0 && z <= g->z1;
}

/* What bmap_lay_decals knows of the scene's triangles. */
typedef struct {
    BmapScene *s;
    unsigned ntri;
    unsigned char *level;               /* by triangle: it lies level */
    unsigned char *textured;            /* 1: a picture that may be laid; 2: a moving one, only onto a water sheet; 3: the wind,
                                         * onto any ground */
    unsigned char *wsheet;              /* it is of a water sheet */
    unsigned char *cutc;                /* it wears a cut-out picture */
    long long *keys;                    /* the corners of walls and slopes, sorted */
    unsigned nk;
    TriCells at;                        /* the level triangles by cell */
    int log;                            /* BMAP_NAME_LOG */
} Lay;

/* The box round a triangle, seen from above. */
typedef struct { float x0, z0, x1, z1; } Box;

static inline Box tri_box(const BmapVertex *v)
{
    Box b;

    b.x0 = place_minf(v[0].x, place_minf(v[1].x, v[2].x));
    b.x1 = place_maxf(v[0].x, place_maxf(v[1].x, v[2].x));
    b.z0 = place_minf(v[0].z, place_minf(v[1].z, v[2].z));
    b.z1 = place_maxf(v[0].z, place_maxf(v[1].z, v[2].z));
    return b;
}

static inline int in_box(const Box *b, float x, float z)         /* (with room for tri_at's edge) */
{
    return x >= b->x0 - 0.5f && x <= b->x1 + 0.5f && z >= b->z0 - 0.5f && z <= b->z1 + 0.5f;
}

/* The place of (x, z) in triangle v seen from above: a and b, its parts of the edges to v[1] and v[2].  0: it is outside. */
static inline int tri_at(const BmapVertex *v, float x, float z, float *a, float *b)
{
    const float ax = v[1].x - v[0].x, az = v[1].z - v[0].z, bx = v[2].x - v[0].x, bz = v[2].z - v[0].z;
    const float det = ax * bz - bx * az, px = x - v[0].x, pz = z - v[0].z;

    if (fabsf(det) < 1e-3f) {
        return 0;
    }
    *a = (px * bz - bx * pz) / det;
    *b = (ax * pz - px * az) / det;
    return *a >= -1e-3f && *b >= -1e-3f && *a + *b <= 1.001f;
}

/* The sea's kinds of water (SeaWater.kind). */
enum { WATER_NONE, WATER_SEA, WATER_WAVE, WATER_SHALLOW };     /* the see-through sea; a wave on the sand; the shallows' sheet */

/* A triangle where the shallows meet the beach: a wave's, or one of the sheet's beside the waves.  sea: the height of the
 * sheet there. */
typedef struct { unsigned tri; float sea; int wave; } ShoreTri;

typedef struct {
    unsigned char *kind;                /* by triangle, for the first ntri */
    unsigned ntri;
    ShoreTri *shore;
    unsigned nshore;
    unsigned nshallow;                  /* the triangles of WATER_SHALLOW */
    unsigned room;                      /* the vertices the scene's array has room for; 0: not known */
} SeaWater;

/* decals.c */
int  bmap_cells_make(const BmapScene *s, const unsigned char *want, unsigned ntri, float room, TriCells *g);
void bmap_cells_free(TriCells *g);
void bmap_sort_keys(long long *k, size_t n);
int  bmap_keys_have(const long long *keys, unsigned nk, long long key);
int  bmap_join_corners(const BmapScene *s, const unsigned *tri, unsigned n, unsigned *par);
BmapDraw *bmap_draw_more(BmapScene *s, BmapDraw like, unsigned first);

/* shallows.c */
void bmap_lay_shallows(const Lay *l, SeaWater *w);
void bmap_floor_under_shallows(BmapScene *s, const SeaWater *w);

/* rock_foam.c */
void bmap_rock_foam(BmapScene *s, SeaWater *w);

#endif /* EIDOS_ENGINE_WORLD_PLACE_DECALS_H */
