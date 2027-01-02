/*
 * engine/world/map/map.h -- what the files of engine/world/map/ share.
 *
 * They build the map of a battle (bmap_build, ../bmap.h) from the game's own
 * files.  docs/battle-map.md tells the whole path; scene.c runs it.  Nothing
 * outside this folder includes this header.
 */

#ifndef EIDOS_ENGINE_WORLD_MAP_H
#define EIDOS_ENGINE_WORLD_MAP_H

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../bmap.h"
#include "../clouds.h"
#include "../bmap_gimmick.h"
#include "../bmap_grass.h"
#include "../bmap_remade.h"
#include "port.h"
#include "types.h"

#define TILE        16.0f
#define CELL_UNITS  512.0f
#if defined(__vita__) || defined(EIDOS_TEST_VITA_FAST)
#define REACH       768.0f   /* (the Vita's: some 25 cells, not 121: their triangles and their reading) */
#else
#define REACH       2560.0f  /* cells within this distance of the player load */
#endif
#define NEAR_REACH  640.0f   /* cells beyond this are far (BmapDraw.far, no ground index) */
#define MAX_STEP    64.0f    /* ground higher than this above the lowest is a roof */
#define NO_CHUNK    0xFFFFFFFFu
#ifndef AREA_RECORDS            /* (Black 2 has 409: games/bw2/build.cmake) */
#define AREA_RECORDS 282
#endif

/* ------------------------------------------------------------------ */
/* Bytes                                                               */
/* ------------------------------------------------------------------ */

typedef struct { const u8 *p; size_t n; } Buf;

static inline u32 rd16(Buf b, size_t at)
{
    return at + 2u <= b.n ? (u32)b.p[at] | ((u32)b.p[at + 1] << 8) : 0u;
}

static inline u32 rd32(Buf b, size_t at)
{
    return at + 4u <= b.n ? (u32)b.p[at] | ((u32)b.p[at + 1] << 8) |
                            ((u32)b.p[at + 2] << 16) | ((u32)b.p[at + 3] << 24)
                          : 0u;
}

static inline int rds16(Buf b, size_t at) { return (int)(short)rd16(b, at); }

static inline int rds32(Buf b, size_t at) { return (int)rd32(b, at); }

static inline Buf sub(Buf b, size_t off)
{
    Buf r;

    r.p = off <= b.n ? b.p + off : b.p + b.n;
    r.n = off <= b.n ? b.n - off : 0u;
    return r;
}

static inline void *grow(void *p, size_t *cap, size_t n, size_t esz)
{
    if (n + 1u > *cap) {
        /* (a quarter more once it is over 1 MB: a grassy route's vertices are 16 MB, and twice the room asked a
         * console for 28 MB in one piece, with the old list beside it) */
        size_t c = *cap == 0u ? 1024u : *cap * esz < 1048576u ? *cap * 2u : *cap + *cap / 4u;
        void *q = realloc(p, c * esz);

        if (q == NULL) {
            return NULL;
        }
        *cap = c;
        return q;
    }
    return p;
}

/* ------------------------------------------------------------------ */
/* Affine transforms, row vectors: v' = v.x r[0] + v.y r[1] + v.z r[2] + t */
/* ------------------------------------------------------------------ */

typedef struct { float r[3][3]; float t[3]; } Aff;

static inline Aff aff_identity(void)
{
    Aff a;

    memset(&a, 0, sizeof a);
    a.r[0][0] = a.r[1][1] = a.r[2][2] = 1.0f;
    return a;
}

static inline void aff_apply(const Aff *a, const float v[3], float o[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        o[k] = a->t[k] + v[0] * a->r[0][k] + v[1] * a->r[1][k] + v[2] * a->r[2][k];
    }
}

/* `a` first, then `b`. */
static inline Aff aff_then(const Aff *a, const Aff *b)
{
    Aff o;
    int i, k;

    for (i = 0; i < 3; i++) {
        for (k = 0; k < 3; k++) {
            o.r[i][k] = a->r[i][0] * b->r[0][k] + a->r[i][1] * b->r[1][k] +
                        a->r[i][2] * b->r[2][k];
        }
    }
    aff_apply(b, a->t, o.t);
    return o;
}

static inline Aff aff_yaw(float turns, const float t[3])
{
    float s = sinf(turns * 6.2831853f), c = cosf(turns * 6.2831853f);
    Aff a = aff_identity();

    a.r[0][0] = c;  a.r[0][2] = -s;
    a.r[2][0] = s;  a.r[2][2] = c;
    memcpy(a.t, t, sizeof a.t);
    return a;
}

typedef struct {
    Buf b;
    size_t base;
    unsigned count;
    size_t entry, rec, names;
} Dict;

static inline u32 dict_off(const Dict *d, unsigned i)
{
    return d->entry >= 4u ? rd32(d->b, d->rec + i * d->entry) : 0u;
}

static inline void dict_name(const Dict *d, unsigned i, char out[17])
{
    memcpy(out, d->b.p + d->names + i * 16u, 16u);
    out[16] = 0;
}

/* ------------------------------------------------------------------ */
/* Textures                                                            */
/* ------------------------------------------------------------------ */

typedef struct {
    int w, h;
    u8 *rgba;
    int partial, cutout;
} Image;

/* ------------------------------------------------------------------ */
/* BMD0 models                                                         */
/* ------------------------------------------------------------------ */

typedef struct {
    char name[17];
    char tex[17], pal[17];
    int has_tex, has_pal;
    unsigned alpha, cullbits;
    unsigned polymode;      /* the hardware's polygon mode: 3 is a shadow volume, not a surface */
    int vertex_color;
    int repeat[2], flip[2];
    float diffuse[3], ambient[3], emission[3];
    unsigned light_mask;
    u32 poly;               /* the material's polygon attributes as the model holds them */
} Mat;

typedef struct { u32 off, size; } Shape;

typedef struct { int shape, mat, node, bb; } DrawCmd;

/* A node's own translation, rotation and scale (what a joint animation replaces). */
typedef struct { float t[3], rot[9], sc[3]; } NodeSrt;

typedef struct {
    Buf m;                  /* the model record, offsets inside it are from here */
    float pos_scale;
    Aff *world;
    NodeSrt *srt;           /* per node, for bmap_model_pose */
    int *parent;            /* per node, -1: none       */
    unsigned nnodes;
    Mat *mats;
    unsigned nmats;
    Shape *shapes;
    unsigned nshapes;
    DrawCmd *draws;
    unsigned ndraws;
} Model;

static inline void model_free(Model *md)
{
    free(md->world);
    free(md->srt);
    free(md->parent);
    free(md->mats);
    free(md->shapes);
    free(md->draws);
    memset(md, 0, sizeof *md);
}

static inline void rgb555(u32 c, float o[3])
{
    o[0] = (float)(c & 31u) / 31.0f;
    o[1] = (float)((c >> 5) & 31u) / 31.0f;
    o[2] = (float)((c >> 10) & 31u) / 31.0f;
}

/* ------------------------------------------------------------------ */
/* Display lists to triangles                                          */
/* ------------------------------------------------------------------ */

typedef struct { float pos[3], uv[2], col[3], nrm[3]; } Vtx;

typedef struct { Vtx *v; size_t n, cap; } TriList;

/* ------------------------------------------------------------------ */
/* Light                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    float dir[4][3], col[4][3];
    u8 clear[3], fog[3];
    int game;                           /* the lights are a table's of the game: the DS's own sum */
    double hour[2][3][2];               /* the light on this build's surfaces, and in plain daylight (bmap_hour) */
} Lights;

static inline void vnorm(float v[3])
{
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (l < 1e-9f) {
        l = 1e-9f;
    }
    v[0] /= l; v[1] /= l; v[2] /= l;
}

static inline void lights_fixed(Lights *l)
{
    memset(l, 0, sizeof *l);
    l->dir[0][0] = -0.47f; l->dir[0][1] = -0.87f; l->dir[0][2] = -0.07f;
    vnorm(l->dir[0]);
    l->dir[1][2] = 1.0f;
    l->col[0][0] = 0.75f; l->col[0][1] = 0.75f; l->col[0][2] = 0.65f;
    l->col[1][0] = l->col[1][1] = l->col[1][2] = 0.2f;
    l->clear[0] = 150; l->clear[1] = 190; l->clear[2] = 235;
    memcpy(l->fog, l->clear, 3u);
}

/* ------------------------------------------------------------------ */
/* Files                                                               */
/* ------------------------------------------------------------------ */

typedef struct { char path[24]; BwArcFile f; } ArcSlot;

typedef struct { u8 *p; size_t n; } Blob;

static inline void blob_free(Blob *b)
{
    free(b->p);
    b->p = NULL;
    b->n = 0;
}

/* A building's looping texture animations (BTA0 files, up to four).  fixed[i] >= 0: file i held at that frame (a
 * live object's, at the frame the field had it on), one frame long; -1 (or a building's, fixed unset): looping. */
typedef struct {
    Buf bta[4];
    unsigned n;
    int fixed[4];
    unsigned has_fixed;
    Buf btp[4];                 /* the looping pattern animations (BTP0 files) */
    unsigned nbtp;
    Buf itp;                    /* the ground's own pattern animations (a member of a/0/7/0) */
} BldAnim;

/* The pictures a material shows in turn, and which of them at each frame (pattern.c). */
#define PAT_PICS 8
typedef struct {
    unsigned frames, rate, npic;
    char tex[PAT_PICS][17], pal[PAT_PICS][17];
    Buf set;                    /* where the pictures are; p NULL: the model's own texture set */
    char setkey[24];
    u8 at[512];
} PatPlay;

typedef struct Area {
    unsigned id;
    int loaded, indoor;
    unsigned texset, light_type;
    Blob btex;                  /* building texture set (BTX0) */
    Blob bfile;                 /* building member */
    Model *bmodels;
    unsigned *bids;
    BldAnim *banims;
    unsigned *bsub;             /* the building's sub-model (its door): a building id, 0xFFFF none */
    float (*boff)[3];           /* ... placed this far from the building (map units x, y, z; not turned) */
    unsigned nb;
    Blob ita_file;              /* the area's ground animation (a/0/6/9, the record's itaAnime) */
    Blob itp_file;              /* ... and its pattern animation (a/0/7/0, the record's itpAnime) */
    BldAnim ita;                /* ... both as the ground chunks' looping animations: the water */
} Area;

typedef struct {
    int w, h;
    u8 *rgba;
    int partial, cutout;
    float foot;                 /* a cliff's rock with a ragged see-through foot (ragged_foot): where the foot
                                 * begins, as a part of the picture's height; 0: no such picture */
    u8 foot_band;               /* ... and that foot is an empty band, no teeth (foot_is_band): the wall ends
                                 * over the floor */
    char key[96];
} TexEnt;

typedef struct { int ent; u8 flags; } TexRef;

/* water: a see-through sheet; placed: a placed model's (a building, a gym's
 * platform), floor only where the player's height is known (bmap_set_ref) */
/* (made: a face a builder made in place of the map's own, a repaired counter's top: a placed model is set down
 * onto it as onto the map's own (drop_to_floor, stack_down); it is not ground for the battle (bmap_build_ground)) */
typedef struct { float p[3][3]; u8 water, placed, made; } GTri;

#define GROUND_MESH        1    /* bmap_add_tri's `ground`: a triangle of the map's own mesh ... */
#define GROUND_PLACED      2    /* ... of a placed model ...                             */
#define GROUND_MESH_MADE   3    /* ... a builder's, in the map's mesh ...                */
#define GROUND_PLACED_MADE 4    /* ... a builder's, in a placed model                    */

/* One chunk's walk grid (bmap_tile): a class per tile, BMAP_TILE_*; and the height the game gives each tile's
 * middle in each of its (one or two) plane sections (bmap_tile_height), TILE_NO_Y where it has none. */
#define TILE_NO_Y (-1.0e30f)

enum { LEVEL_WILD = 1, LEVEL_WATER = 2 };     /* a level of a tile: wild Pokemon appear on it, it is water */
typedef struct { int cx, cz; u8 cls[32 * 32]; float y[2][32 * 32]; u8 enc[2][32 * 32]; } WalkChunk;

typedef struct { int tex; u8 alpha, cull, translucent; int bb; float pivot[3]; u8 far; unsigned short uvanim, patanim; u8 bob; u8 mount; u8 keep; u8 painted; u8 holes; } TriTag;

typedef struct {
    ArcSlot arcs[16];
    unsigned narcs;
    Blob area_file;
    Lights lights;
    int season;
    Area areas[64];
    unsigned nareas;
    Blob tsets[64];             /* ground texture sets by texset id (key) */
    unsigned tset_id[64];
    unsigned ntsets;
    TexEnt *ents;
    size_t nents, ent_cap;
    BmapTexture *tex;
    TexRef *texrefs;
    size_t ntex, tex_cap;
    BmapVertex *v;
    TriTag *tag;
    size_t nv, vcap, ntag, tcap;
    GTri *gt;
    size_t ngt, gcap;
    u8 cur_far;                 /* the chunk being added lies beyond NEAR_REACH */
    WalkChunk *walk;            /* the near chunks' walk grids               */
    size_t nwalk, walk_cap;
    unsigned obj;           /* the object bmap_add_model is adding (0: ground)  */
    struct Wet { size_t tri, end; float at[3]; unsigned obj; } *wet;    /* the remade rocks that stand in water: their triangles tri .. end - 1 */
    size_t nwet, wetcap;
    u8 cur_bob;             /* the triangles being added rise and fall (a live object) */
    u8 cur_mount;           /* the triangles being added are the surf mount (a live object) */
    int has_mount;          /* the surf mount was among the live objects: its place and heading */
    float mount_t[3], mount_fwd[2];
    float bob_y[BMAP_BOB_MAX];
    unsigned bob_n;
    BmapUvAnim *uva;        /* the texture animations, and what each is of */
    const u8 **uva_key;
    size_t nuva, uva_cap;
    BmapPatAnim *pat;       /* the pattern animations, and what each is of */
    char (*pat_key)[96];
    size_t npat, pat_cap;
} Ctx;

static inline Buf bb_of(const Blob *b)
{
    Buf r;

    r.p = b->p;
    r.n = b->n;
    return r;
}

/*
 * A remade model (bmap_remade.h): what its builder made of it, applied to
 * every copy the map places.  A triangle of the model is named by its draw
 * command and its place in that command's list: ((draw + 1) << 16) | triangle.
 *   two    these triangles are shown from both sides
 *   drop   these are left out (a flat picture replaced by a body)
 *   turn   a copy of this triangle turned half round about the upright
 *          through (cx, cz) in the model's own space, lit as the game lights it
 *   tri    a new triangle in the model's space, with the material of a draw
 *          command: lit by the game with its normal, or in the colour given;
 *          its texture the draw's own or one of the record's
 */
typedef RmTurn DoneTurn;        /* a turned copy (remade/remade.h) */

typedef RmNew DoneTri;          /* a new triangle (remade/remade.h) */

typedef struct Done {
    char key[24];
    u32 pose;                   /* a live object's pose (its animations' frames, hashed); 0: as the model is */
    int state;                  /* 1 made, -1 the builder made nothing */
    int ntex;
    struct { int w, h; u8 rs, rt; u8 *rgba; int scene; } tex[8];
    u32 ntwo, ndrop, nturn, ntri;
    u32 flags;                  /* 1: the model as a whole rests on the floor under it (rest_bodies) */
    u32 *two, *drop;
    DoneTurn *turn;
    DoneTri *tri;
    const void *owner;          /* the build its scene textures belong to */
} Done;

/* Where a build's time goes (BMAP_BUILD_TIME): clocks and counts. */
enum { BT_REMADE, BT_NEAR, BT_FAR, BT_REPAIR, BT_FINISH, BT_COUNT };

static inline int done_has(const u32 *a, u32 n, u32 id)
{
    u32 lo = 0, hi = n;

    while (lo < hi) {
        u32 mid = (lo + hi) / 2u;

        if (a[mid] < id) lo = mid + 1u; else hi = mid;
    }
    return lo < n && a[lo] == id;
}

/* The chunk's walk grid: the game's own collision tiles (a/0/0/8 plane
 * sections, from offset 8; field_g3d_tile_plane.c): u16 width, u16 height,
 * then 8 bytes a tile, the attribute word at +4 (terrain id in bits 0..15,
 * bit 16 blocked, bit 18 wild encounters: field_encount.c).  A tile open in
 * either plane of a two-plane chunk (a bridge over a path) is open. */
static inline int water_terrain(u32 t)
{
    return t == 0x14u || t == 0x17u || t == 0x1Cu || (t >= 0x3Du && t <= 0x3Fu) || t == 0x42u || t == 0x43u;
}

/* ------------------------------------------------------------------ */
/* The cloud layer (outdoor battles)                                   */
/* ------------------------------------------------------------------ */

#define CLOUD_UP 220.0f         /* the layer's height over the battle camera (map units)     */
#define CLOUD_TILT 0.17f        /* its horizon about 10 degrees under the camera's level      */

/* ------------------------------------------------------------------ */
/* Ground heights                                                      */
/* ------------------------------------------------------------------ */

typedef struct {
    GTri *tri;
    unsigned ntri;
    int gx0, gz0, gw, gh;
    unsigned *start, *idx;
    float fallback;
    int has_ref;
    float ref;                  /* bmap_set_ref: the player's height        */
    int wx0, wz0, ww, wh;       /* the walk grid, in tiles                   */
    u8 *walk;
    float *wy[2];               /* the game's height of each tile, a plane section each (TILE_NO_Y: none) */
    u8 *wenc[2];                /* ... and what it is there (LEVEL_*) */
    float (*shoal)[9];          /* the shallows and the waves on the sand as they are drawn (bmap_ground_shoal) */
    unsigned nshoal;
    int sx0, sz0, sw, sh;       /* ... and which of them lie over each tile (shoal_index); no table: all are asked */
    unsigned *sstart, *sidx;    /* sidx from sstart[sw * sh] on: those asked for every point, nswide of them */
    unsigned nswide;
} Priv;

void bmap_ground_shoal_free(Priv *g);

/* Water over the ground: a Pokemon stands on the water, never under it.  A
 * pond's surface is a see-through sheet over a solid one well below it
 * (the plane the water's sky reflection is drawn on: 48 units under
 * Striaton's, 120 under Icirrus's). */
#define WATER_MAX 160.0f

static inline int coast_level(const Ctx *c, size_t i)
{
    const BmapVertex *v = &c->v[i * 3u];

    return c->tag[i].bb == 0 && v[0].obj == 0u && fabsf(v[1].y - v[0].y) <= 0.01f && fabsf(v[2].y - v[0].y) <= 0.01f
           && fabsf((v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z)) > 1e-3f;
}

/* The file entry of triangle i's texture (its name is in the key); NULL: none, or a picture made here. */
static inline const TexEnt *tri_tex(const Ctx *c, size_t i)
{
    const int t = c->tag[i].tex;

    return t >= 0 && (size_t)t < c->ntex && c->texrefs[t].ent >= 0 && (size_t)c->texrefs[t].ent < c->nents ? &c->ents[c->texrefs[t].ent] : NULL;
}

static inline int tri_cutout(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return e != NULL && e->cutout;
}

static inline int water_picture(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return e != NULL && !c->tag[i].translucent && strstr(e->key, "|mizu_sita") != NULL && coast_level(c, i);
}

/* Is (x, z) inside the level triangle p0 p1 p2 (its corners' x and z)? */
static inline int level_over(float ax, float az, float bx, float bz, float cx, float cz, float x, float z)
{
    const float d = (bx - ax) * (cz - az) - (bz - az) * (cx - ax);
    float w0, w1;

    if (fabsf(d) < 1e-6f) {
        return 0;
    }
    w0 = ((bx - x) * (cz - z) - (bz - z) * (cx - x)) / d;
    w1 = ((cx - x) * (az - z) - (cz - z) * (ax - x)) / d;
    return w0 >= -1e-4f && w1 >= -1e-4f && 1.0f - w0 - w1 >= -1e-4f;
}

/* texture.c */
int bmap_decode_block(Buf blk, const char *name, const char *palname, Image *img);
int bmap_decode_in(Buf data, const char *name, const char *palname, Image *img);

/* model.c */
int bmap_model_parse(Buf data, Model *md);
int bmap_decode_list(Buf dl, TriList *out);

/* light.c */
void bmap_shade(Lights *l, const Mat *m, const float n[3], float out[3]);
void bmap_hour(const Lights *l, float ratio[2][3]);
int bmap_area_record(Ctx *c, unsigned area, unsigned *texset, int *indoor, unsigned *light);
int bmap_load_light_table(Ctx *c, const char *arc, unsigned member, int hour, int minute);
void bmap_load_lights(Ctx *c, unsigned light_type, int hour, int minute);
extern int g_bmap_weather_next;
int bmap_weather_look(int id, unsigned setting, unsigned *slope, unsigned *offset, unsigned *light);
void bmap_load_weather_lights(Ctx *c, unsigned light, int hour, int minute);
void bmap_scene_wall_colours(unsigned zone, BmapScene *s);
void bmap_fog_set(Ctx *c, unsigned zone, Buf headers, BmapScene *s, unsigned offset, unsigned slope, int weather);
void bmap_load_fog(Ctx *c, unsigned zone, Buf headers, BmapScene *s);

/* files.c */
int bmap_container_block(Buf d, const char *magic, Buf *out);
int bmap_dict_parse(Buf b, size_t off, Dict *d);
ArcSlot *bmap_arc_get(Ctx *c, const char *path);
int bmap_arc_load(Ctx *c, const char *path, u32 idx, Blob *out);
int bmap_read_flat(const char *rel, Blob *out);

/* area.c */
Blob *bmap_ground_set(Ctx *c, unsigned texset);
Area *bmap_area_get(Ctx *c, unsigned area);
void bmap_area_free(Area *a);
int bmap_tex_ent(Ctx *c, const char *setkey, Buf set, const Mat *mt);
int bmap_tex_ref(Ctx *c, int ent, const Mat *mt);

/* anim.c */
unsigned short bmap_uv_anim(Ctx *c, const BldAnim *an, const char *name);
int bmap_model_pose(Model *md, Buf bca, int frame);

/* pattern.c */
extern const BldAnim *g_bmap_made_anim;      /* the animations of the model bmap_done_get is asked for */
int bmap_pat_play(const BldAnim *an, const Mat *mt, PatPlay *out);
void bmap_pat_hold(Model *md, Buf f, int frame);
unsigned short bmap_pat_add(Ctx *c, const char *key, const PatPlay *p, const int *tex);
unsigned short bmap_pat_anim(Ctx *c, const PatPlay *p, const Mat *mt, const char *setkey, Buf set);

/* store.c */
extern Done g_bmap_dones[512];
extern unsigned g_bmap_ndones;
extern const Done *g_bmap_done;      /* the completion of the model bmap_add_model is adding */
extern int g_bmap_research_ids;      /* a vertex's object number is its triangle's name */
extern clock_t g_bmap_bt[BT_COUNT];
extern unsigned g_bmap_bt_n[BT_COUNT];
const Done *bmap_done_get(const void *owner, int pack, unsigned id, Model *md, const char *setkey, Buf set);
const Done *bmap_done_get_key(const void *owner, const char *key, Model *md, const char *setkey, Buf set);
const Done *bmap_done_get_posed(const void *owner, const char *key, u32 pose, Model *md, const char *setkey, Buf set);

/* make.c */
int bmap_done_tex(Ctx *c, Done *d, int t);
int bmap_remade_make(Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set);

/* scene.c */
void bmap_ctx_free(Ctx *c);

/* mesh.c */
int bmap_add_tri(Ctx *c, const BmapVertex t[3], const TriTag *tag, const float pos[3][3], int ground, int level_ok);
int bmap_add_model(Ctx *c, Model *md, const char *setkey, Buf set, const Aff *base, int ground,
                     const BldAnim *anim);

/* walk.c */
void bmap_add_walk(Ctx *c, Buf bb, unsigned planes, int cx, int cz);

/* chunk.c */
int bmap_add_sub_model(Ctx *c, const Area *ar, unsigned mi, const char *bkey, const float t[3], float turn);
int bmap_add_chunk(Ctx *c, Area *ar, unsigned chunk, int cx, int cz);

/* clouds.c */
int bmap_add_clouds(Ctx *c, float px, float pz, unsigned zone);

/* wfbc.c */
extern BmapWfbc g_bmap_wfbc;
extern int g_bmap_wfbc_set;
extern BmapFieldMatrix g_bmap_fmat;
extern int g_bmap_fmat_set;
int bmap_add_wfbc(Ctx *c, Area *ar, const BmapWfbc *g, int cx, int cz);

/* live.c */
int bmap_live_has(unsigned zone);
int bmap_add_live(Ctx *c, unsigned zone, float px, float pz);
int bmap_add_gimmicks(Ctx *c, unsigned zone, float px, float pz);

/* ground.c */
void bmap_build_ground(Ctx *c, BmapScene *s, float px, float pz);

/* finish.c */
int bmap_finish(Ctx *c, BmapScene *s);

/* research.c */
void bmap_research_models(const char *dir);

/* repair/coast.c */
int bmap_close_coast(Ctx *c);
int bmap_close_sea_bed(Ctx *c);
int bmap_extend_sea(Ctx *c);

/* repair/rock_water.c */
int bmap_rocks_to_water(Ctx *c);

/* repair/water_pictures.c */
int bmap_spread_water_pictures(Ctx *c);

/* repair/shore_lip.c */
int bmap_shore_height(const BmapVertex *v, float x, float z, float *y);
int bmap_lower_shore_lips(Ctx *c);

/* repair/cliff_foot.c */
int bmap_back_cliff_feet(Ctx *c);

/* repair/sunk_ground.c */
int bmap_raise_sunk_ground(Ctx *c);

/* repair/ledge.c */
int bmap_side_open_ledges(Ctx *c);

/* store.c: the path of a file of the store's folder; -1: there is no store */
int bmap_store_file(const char *name, char *path, size_t n);

/* repair/arena.c */
void bmap_arena_stands(BmapScene *s, unsigned zone);

/* repair/stadium.c */
void bmap_stadium_shell(BmapScene *s, unsigned zone);

#endif /* EIDOS_ENGINE_WORLD_MAP_H */
