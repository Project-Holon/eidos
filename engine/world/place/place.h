/*
 * engine/world/place/place.h -- what the files of engine/world/place/ share.
 *
 * They stand a built map (../bmap.h) under a battle: where on the map the
 * battle goes, and the map turned and moved there (bmap_place_spec,
 * ../bmap_place.h).  docs/battle-map.md tells the whole path; place.c runs
 * it.  Nothing outside this folder includes this header.
 */

#ifndef EIDOS_ENGINE_WORLD_PLACE_H
#define EIDOS_ENGINE_WORLD_PLACE_H

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "../bmap_place.h"
#include "../bmap_grass.h"

/* fminf and fmaxf as the C library answers them (a NaN gives the other number; of a zero and a negative zero the
 * least is the negative one), with the comparison in place: in the 64-bit build each library call is a call out of
 * the compiled code, millions of them in one placement. */
static inline float place_minf(float a, float b)
{
    if (a != a) {
        return b;
    }
    if (b != b) {
        return a;
    }
    return a < b ? a : b < a ? b : signbit(a) ? a : b;
}

static inline float place_maxf(float a, float b)
{
    if (a != a) {
        return b;
    }
    if (b != b) {
        return a;
    }
    return a > b ? a : b > a ? b : signbit(a) ? b : a;
}

#define PLACE_SX 0.0f
#define PLACE_SZ BMAP_SLOT_Z
#define GROUND_Y 0.4f
#define GROUND_LIFT 0.02f

/* Tall grass: the field draws it as a stack of flat leafy sheets a little
 * above the ground, made for its high camera; from the battle's low camera
 * the sheets float.  In battle the sheets are replaced by upright tufts: on
 * every grass tile the same three crossed tufts of the sheet's own texture,
 * standing on the ground.  A grass sheet is a flat, cut-out or translucent
 * draw less than GRASS_MAX_H map units above the ground. */
#define GRASS_MAX_H 20.0f

/* the single battle's foe slot; the ground is levelled between it and the
 * own slot so a slope or a step puts neither one far in or above the ground */
#define FOE_SX 0.3f
#define FOE_SZ_GAME -10.0f
#define FOE_SZ g_bmap_foe_z

static inline int name_in(const BmapScene *s, const BmapDraw *g, const char *const *names, unsigned n)
{
    unsigned i;

    if (g->tex < 0 || (unsigned)g->tex >= s->nt || s->t[g->tex].name[0] == '\0') {
        return 0;
    }
    for (i = 0; i < n; i++) {
        if (strcmp(s->t[g->tex].name, names[i]) == 0) {
            return 1;
        }
    }
    return 0;
}
#define NAMED(s, g, table) name_in(s, g, table, (unsigned)(sizeof table / sizeof table[0]))

/* A draw whose picture does not move: no texture animation, or one held at a single frame (a live object's, as the
 * field had it: a switch's pad). */
static inline int still_pic(const BmapScene *s, const BmapDraw *d)
{
    return d->uvanim == 0 || (d->uvanim <= s->nuva && s->uva[d->uvanim - 1].frames <= 1u);
}

#define DECAL_LIFT  0.3f

static inline int level_tri(const BmapVertex *v)
{
    float a = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].x - v[0].x);

    return fabsf(v[1].y - v[0].y) < 0.01f && fabsf(v[2].y - v[0].y) < 0.01f && fabsf(a) > 1e-3f;
}

static inline int in_tri_xz(const BmapVertex *v, float x, float z)
{
    float d1 = (x - v[1].x) * (v[0].z - v[1].z) - (v[0].x - v[1].x) * (z - v[1].z);
    float d2 = (x - v[2].x) * (v[1].z - v[2].z) - (v[1].x - v[2].x) * (z - v[2].z);
    float d3 = (x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (z - v[0].z);
    int neg = d1 < 0.0f || d2 < 0.0f || d3 < 0.0f, pos = d1 > 0.0f || d2 > 0.0f || d3 > 0.0f;

    return !(neg && pos);
}

/* Is d a draw of the map's triangles (no billboard, no tufts)? */
static inline int mesh_draw(const BmapScene *s, const BmapDraw *d)
{
    return !(d->billboard || d->grass || d->count < 3u || d->first + d->count > s->nv);
}

/* Takes the point into the box lo..hi. */
static inline void box_take(float lo[3], float hi[3], const BmapVertex *v)
{
    lo[0] = place_minf(lo[0], v->x);
    hi[0] = place_maxf(hi[0], v->x);
    lo[1] = place_minf(lo[1], v->y);
    hi[1] = place_maxf(hi[1], v->y);
    lo[2] = place_minf(lo[2], v->z);
    hi[2] = place_maxf(hi[2], v->z);
}

/* The piece a triangle belongs to: the root of its chain, the chain made shorter on the way. */
static inline unsigned tree_root(unsigned *par, unsigned a)
{
    while (par[a] != a) {
        par[a] = par[par[a]];
        a = par[a];
    }
    return a;
}

/* A place a battle can stand at, and what it costs (the lowest wins). */
typedef struct {
    float x, z;
    double a;
    float cost;
    float dz;               /* the foe this far further back (BmapPlaceSpec.foe_dz, or what the second look chose) */
} Spot;

/* search.c */
extern float g_bmap_foe_z, g_bmap_foe_dz;    /* the foe's slot in the battle being placed, how far that is from the game's */
extern const float k_bmap_double[4][2];
extern const float k_bmap_intro_eye[3];
extern const float k_bmap_intro_target[3];
void bmap_set_eyes(const BmapPlaceSpec *sp);
Spot bmap_find_spot(BmapScene *s, const BmapPlaceSpec *sp, float k, float start[2]);

/* grass.c */
int bmap_leafy(const BmapScene *s, const BmapDraw *g);
extern const unsigned char *g_bmap_tmask;      /* the grass triangles (bmap_place_spec), by index */
extern int g_bmap_place_doubles;     /* the rule of the battle being placed (BmapPlaceSpec.doubles): 0 single, 1 double, 2 triple, 3 rotation */
void bmap_grass_grow_fixed(BmapScene *s, const unsigned char *grass, unsigned nd0, float tile);

/* camera.c */
extern const float k_bmap_cmd_eye[3];
extern const float k_bmap_cmd_target[3];

/* cards.c */
void bmap_stand_cards(BmapScene *s);
void bmap_plants_both_sides(BmapScene *s);

/* decals.c */
void bmap_lay_decals(BmapScene *s, const unsigned char *grass, unsigned ngrass);

/* drift.c */
void bmap_stand_drift(BmapScene *s);

/* rest.c */
void bmap_rest_bodies(BmapScene *s);

/* forest.c */
void bmap_drop_cave_light(BmapScene *s);
void bmap_forest_set_down(BmapScene *s);

/* trees.c */
typedef struct {
    unsigned char seen, named, cut, dark;       /* of the picture alone: a tree's name, cut out of a card, a tree's shadow */
    unsigned char met, green;                   /* of one call: a draw wears it, it is foliage */
} BmapTreePic;
void bmap_find_trees(BmapScene *s, BmapTreePic *known);

int bmap_tree_picture(const BmapScene *s, const BmapDraw *d);     /* does the draw wear a tree's picture, or its shadow's? */

/* sight.c: the Pokemon's places in the four rules, the player's side first */
extern const float k_bmap_slots[4][6][2];
extern const int k_bmap_nslots[4];
#define PIXEL 0.0024064f            /* a DS line at a depth of 1 before the battle's camera (2 tan(fov/2) / 192) */
#define FIG_CELL 12.0f              /* a cell of a Pokemon's figure (sight.c), in a DS screen's pixels */

/* level.c: does every Pokemon of a battle stand on the ground the player stands on? */
enum { FEET_HEIGHT = 1, FEET_WATER = 2, FEET_EDGE = 4, FEET_SLOPE = 8 };
/* Does a slope under the feet count as a fault (FEET_SLOPE)?  Not at first.  Then a place where a Pokemon stands more than
 * `off` map units higher or lower than the player is one too: no slope is left for a step. */
void bmap_level_flat(int on, float off);
void bmap_level_begin(const BmapScene *s, const BmapPlaceSpec *sp, float k);
/* The place x, z with the facing a, the foe as far as g_bmap_foe_dz says: 0, or what is wrong with it (FEET_).
 * most (or NULL): the most a Pokemon stands above or below the player, in map units. */
int bmap_level_wrong(float x, float z, double a, float *most);
int bmap_level_bad(float x, float z, double a);     /* is there any?  (the search asks this some ten thousand times) */

/* sight.c: what the map hides from the battle's cameras at a place not yet taken */
typedef struct {
    float still;            /* the part of each side's Pokemon hidden (0 to 1 a side, both added up): each at the worst
                               of the cameras the battle waits at */
    float intro;            /* ... from the intro's camera */
    int lens, intro_lens;   /* something right before a waiting camera, before the intro's */
    float own;              /* of `still`, the player's side's */
    float off;              /* the part of each side's width with no floor under it (0 to 1 a side, both added up) */
    float black;            /* in a room: the part of them before black or nothing at all, the same way */
    float out;              /* the part of the Pokemon past the top or a side of a waiting camera's picture, more than on level ground */
    float low;              /* the part of the foes behind the command menu's panel, more than on level ground */
    float wall;             /* the part of the menu's picture that something upright covers before your Pokemon */
    float cover;            /* the part of the foes behind the player's own Pokemon, more than at the distance the battle asks for */
    float worst;            /* the most any one Pokemon loses: its still, off, out and cover added up (the panel is gone once the menu is) */
} BmapSeen;
typedef struct BmapSight BmapSight;
/* For places up to `reach` map units from px, pz.  grass: BmapScene.prep.  NULL: no memory. */
BmapSight *bmap_sight_open(const BmapScene *s, const BmapPlaceSpec *sp, const unsigned char *grass, float k, float px,
                           float pz, float reach);
/* The place x, z (map units) with the facing a.  worth (or NULL) is asked before the slow part, which finds the trees
 * and objects the battle leaves out there: with what is hidden whatever goes, is the place still worth it?
 * 0: it was not, or no memory. */
int bmap_sight_at(BmapSight *g, float x, float z, double a, int (*worth)(const BmapSeen *least, void *arg), void *arg,
                  BmapSeen *seen);
void bmap_sight_close(BmapSight *g);

/* research.c */
void bmap_topview_dump(const BmapScene *s, unsigned nd0, int gone, const float hdr[6]);
void bmap_debug_ids(BmapScene *s);
void bmap_debug_backs(BmapScene *s);
void bmap_scene_dump(const BmapScene *s, const float hdr[6]);
void bmap_sight_log(const BmapScene *s);

#endif /* EIDOS_ENGINE_WORLD_PLACE_H */
