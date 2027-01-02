/*
 * engine/platform/plat_g3d.h -- what the two 3D presenters share.
 *
 * plat_gl3d.c (OpenGL, the Vita) and plat_sdlgpu3d.c (Direct3D, Metal,
 * Vulkan) draw the same frame: a G3dSnapshot (engine/g3d/hw3d.h) with, in a
 * battle on the real map, the map behind it (G3dBackdrop, BmapScene).  What
 * a frame holds and in which order it is drawn is decided here, once; each
 * presenter only hands the steps to its own API:
 *
 *   BdView, bd_next     the map's draws, pass by pass, with their state
 *   BdPieces            the map's see-through parts, far to near
 *   GpuRuns, gpu_runs_next
 *                       the game's polygons, joined into runs of one state
 *   gpu_clear_of, gpu_edge_of, gpu_fog_of
 *                       the clear plane, the outlines and the fog
 *
 * The shaders are the presenters' own (GLSL here, HLSL there): a change to
 * what a pixel shows is made in both.
 */
#ifndef EIDOS_PLAT_G3D_H
#define EIDOS_PLAT_G3D_H

#include "bmap.h"
#include "bmap_leaf.h"
#include "hw3d.h"
#include "plat_sun.h"
#include "../world/sunk/sunk.h"
#include "types.h"

/* The stencil while the game's polygons draw: the low bits hold 0x40 | the
 * polygon ID of the last see-through pixel (0: none, or an opaque pixel
 * since; the hardware does not draw one over another of the same ID), the top
 * bit marks every pixel the game drew, for the map's front pass. */
#define STENCIL_GAME 0x80u
/* ... for a see-through draw d: a battle's sprite that fades (the player's trainer after the throw) has no depth of its
 * own there, and is not marked: the map's see-through parts, a glass floor behind it, were laid over it. */
#define STENCIL_XLU(d) ((d)->zo > 0.0f ? 0u : STENCIL_GAME)
#define STENCIL_IDS 0x7Fu

/* A test switch's value, read from the environment once (the 3D passes ask
 * every frame and for every sprite polygon; the switches are set before the
 * program starts). */
enum {
    GPU_ENV_ANIM_HOLD, GPU_ENV_FRONT_TINT, GPU_ENV_EDGE, GPU_ENV_EDGE_WIDTH, GPU_ENV_HIDE_SPRITES, GPU_ENV_GL_ES,
    GPU_ENV_COUNT
};
const char *gpu_env(int which);

/* research (EIDOS_SLOW_LOG=1): a step that took over 2 ms, by name; *t is now. */
void gpu_slow(const char *what, unsigned long long *t);

u8 gpu_c5to8(u32 v);

/* What a snapshot texture holds, for the upload cache: FNV-1a over its size
 * and texels (0 is kept for "nothing uploaded"). */
unsigned gpu_tex_key(const G3dSnapTex *t);
/* The slot whose texture on the GPU is snapshot texture i's (its key is not slot i's), or n: the renderers swap the
 * two.  A frame's textures are in the order they are first drawn, so one that comes or goes (a person walking into
 * view) moves all the ones after it by a slot, and each was sent again.  Every texture that is on the GPU is moved
 * to its slot before a new one is sent: sent at once, the new one would take the place of one still wanted.  A slot
 * past the frame's own still holds an older texture, which is found here when it comes back. */
unsigned gpu_tex_find(const unsigned *keys, unsigned n, const G3dSnapshot *s, unsigned i);

/* ------------------------------------------------------------------ */
/* The map's see-through parts                                         */
/* ------------------------------------------------------------------ */

/* One see-through part: a triangle of a draw, or the whole draw when only
 * its soft edges blend.  They are drawn far to near, each blended over what
 * lies behind it (one object, a gym's stage with the glow behind it, can lie
 * both before and behind another part of itself). */
typedef struct BdPiece {
    unsigned draw, first, count;
    float mid[3];
} BdPiece;

/* A see-through draw whose material is opaque (alpha 31: the texture alone
 * has soft or cut-out texels): its solid texels draw in the depth pass with
 * the opaque map, so only its soft edges are blended, and they need no
 * triangle order of their own. */
#define BD_CORE_CUT 0.99f
#define BD_SOFT_ONLY(d) ((d)->alpha >= 31u)

/* A sphere around one draw's triangles (for a billboard, around its pivot,
 * so it holds the triangles whichever way they turn) */
typedef struct BdBound {
    float c[3], r;
} BdBound;

typedef struct BdPieces {
    BdPiece *piece;             /* the see-through parts,                  */
    unsigned n_piece;
    unsigned *order;            /* ... their order, far to near,           */
    float *dist;
    unsigned *tmp;              /* ... bd_pieces_sort's, three a piece,    */
    unsigned *idx;              /* ... their vertices in that order,       */
    unsigned n_idx;
    unsigned *at;               /* ... and where each piece starts in them */
    float eye[3];               /* the camera the order is for             */
    int ok;                     /* ... there is one                        */
    BdBound *bound;             /* a sphere a draw (sc->nd), or NULL       */
} BdPieces;

/* The bounds and the see-through parts of a scene. */
void bd_pieces_make(BdPieces *p, const BmapScene *sc);
void bd_pieces_free(BdPieces *p);
/* The order for this eye.  1: it is a new one, and idx (n_idx of them) goes to the GPU again. */
int bd_pieces_sort(BdPieces *p, const float eye[3]);

/* ------------------------------------------------------------------ */
/* The map                                                             */
/* ------------------------------------------------------------------ */

/* The passes a presenter asks for. */
enum {
    BD_BACK = 0,                /* the map behind the game's polygons */
    BD_FRONT = 1,               /* after them: the map nearer than a sprite */
    BD_LEAVES = 4,              /* before the game's sprites: the depth round them laid again, the hand-made grass
                                   leaf by leaf (bmap_leaf.h); no colour */
    BD_LEAVES_BACK = 5          /* after them: the leaves laid under a sprite back at their own depth; no colour */
};

typedef struct BdView {
    const G3dBackdrop *b;
    const BmapScene *sc;
    const BdPieces *p;
    /* clip = the game's perspective (NNS_G3dGlbPerspectiveW) times its look-at, x and y scaled by the view scale as
     * the geometry engine does: row i gives clip component i from (x, y, z, 1) */
    float r[4][4];
    float fwd[3];               /* the line of sight, one long */
    float box[4];               /* the part of the screen a draw must reach to be drawn (clip x0, y0, x1, y1) */
    int front;                  /* the shader's pass: 0 the map, 1 in front of the sprites' boxes (the spot editor's
                                   views, front_only), 3 in front of the sprites */
    int leaf_fix, leaf_back;    /* BD_LEAVES or BD_LEAVES_BACK; the second */
    int skip_leafy;             /* (set by the presenter) the hand-made grass is drawn apart */
    const BmapLeafItem *leaf;   /* the leaves moved in depth, for the two leaf passes */
    unsigned n_leaf;
    unsigned long long ms;      /* the animations' clock */
} BdView;

/* EIDOS_ANIM_FRAMES=1: the map's animations run by the game's frames, `frames` of them so far, not by the clock. */
void bd_anim_frames(unsigned long long frames);
void bd_matrix(const G3dBackdrop *b, float r[4][4]);
void bd_view(BdView *v, const G3dBackdrop *b, const BdPieces *p, int pass, unsigned long long ms);

/* The zone's fog, or the weather's: by the depth along the field camera's
 * line of sight past the battle's place (BmapScene.fog_k, bmap_place); the
 * colour's fourth: 0 off, 1 even, else 1 + the fog's curve (fog_curve). */
void bd_fog(const BdView *v, float k[4], float k2[4], float colour[4]);

/* The cloud dome, drawn first of all, blended over the clear colour, writing
 * no depth.  0: none.  `sky` is the shader's u_sky. */
int bd_sky(const BdView *v, float u[3], float w[3], float sky[4], float *alpha);

/* The rectangle over the sprites whose depth is cleared before BD_LEAVES and
 * the front_only views' BD_FRONT, as clip x0, y0, x1, y1; 0: none.  In
 * BD_LEAVES v->box becomes it, a little wider. */
int bd_front_box(BdView *v, int w, int h, float rect[4]);

/* The next draw of a pass over the map (pass 0 the solid parts, 1 the
 * see-through ones); begin with a zeroed BdWalk.  0: the pass is over. */
typedef struct BdWalk {
    int pass;
    unsigned i;
    unsigned behind, beside;    /* (EIDOS_BD_LOG) draws not sent: behind the camera, beside the view */
} BdWalk;

typedef struct BdStep {
    const BmapDraw *d;
    int sorted;                 /* first and count are in the order's vertices (BdPieces.idx) */
    unsigned first, count;
    int cull;                   /* 0 off, 1 back, 2 front */
    int tex;                    /* -1: none */
    const float *uv;            /* the texture matrix's two rows of three */
    int billboard;
    float lift;                 /* a moving object's rise this frame */
    float alpha, cut, cut_hi;   /* the texels drawn: alpha over cut, under cut_hi */
    int leaves;                 /* by bd_leaves, not whole */
} BdStep;

int bd_first_pass(const BdView *v);
int bd_last_pass(const BdView *v);
int bd_next(const BdView *v, BdWalk *w, BdStep *s);
int bd_streaks(const BmapScene *sc, const BmapDraw *d);     /* a river's streaks while a sprite stands in it: drawn with no depth */

/* A draw of hand-made grass in the two leaf passes.  `draw` gets each range
 * of its vertices with the depth it is laid at whole, or -1: its own. */
typedef void (*BdLeafDraw)(void *ctx, unsigned first, unsigned count, float at);
void bd_leaves(const BdView *v, const BdStep *s, BdLeafDraw draw, void *ctx);

/* The depth each of the game's sprites in the battle (G3dBackdrop.key) is laid at, 0..1; and
 * the sprite a polygon is, or -1. */
void bd_sprite_depths(const G3dBackdrop *b, const float r[4][4], float out[G3D_BACKDROP_SPRITES]);
int bd_sprite_of(const G3dBackdrop *b, const G3dPoly *p);
void bd_vnorm(float *v);

/* ------------------------------------------------------------------ */
/* The game's polygons                                                 */
/* ------------------------------------------------------------------ */

#define G3D_ATTR_WHEN_0 (((u32)1 << 6) | ((u32)1 << 7) | ((u32)31 << 16))

/* 0: the polygon is not drawn (alpha 0, a shadow volume, not 3 or 4 corners). */
int gpu_poly_drawn(const G3dPoly *p);

/* The state polygons share. */
typedef struct GpuRun {
    int deq, mask, xlu_depth, mode, toon, a5, front, back;
    int textured, slot, wrap, id, two_pass;
    int fog;                    /* POLYGON_ATTR bit 15: ID buffer bit 6 */
    float zo;                   /* a backdrop sprite's depth (bd_sprite_depths), 0: the polygon's own */
    float zref;                 /* ... and the own depth of that sprite's first cell */
    float sfog;                 /* the map's fog at the sprite's place (BmapScene.fog_sprites) */
} GpuRun;

/* 1 when every polygon of the frame has its own z as its depth, so the shader
 * need not write one: no battle sprites, which stand at the depth of their
 * place, and no w-buffer.  (backdrop: the frame draws the battle's map.) */
int gpu_own_depth(const G3dSnapshot *s, int backdrop);

enum { GPU_RUNS_END, GPU_RUNS_DRAW, GPU_RUNS_LEAVES };

/* Consecutive polygons with the same state are one draw: the hardware's
 * order is the order of the vertices inside a draw as much as between draws
 * (depth, blending and the stencil test see the same sequence), so the
 * result is the same with a fraction of the calls.  A field frame has
 * thousands of polygons and a few dozen states. */
typedef struct GpuRuns {
    /* what is drawn */
    const G3dSnapshot *s;
    int backdrop;               /* with the map */
    const u8 *verts_of;         /* each polygon's vertex count, or NULL: a fan's */
    int own_depth;              /* the sprites' depth is in their vertices already */
    /* the next: gpu_runs_next's answer */
    GpuRun run;
    unsigned first, verts;
    int pass;                   /* GPU_RUNS_LEAVES: BD_LEAVES or BD_LEAVES_BACK */
    /* its own */
    unsigned i, at, cur_first, cur_verts;
    GpuRun cur;
    int leaf_moves;             /* a leaf is laid over or under a sprite this frame */
    int drew;                   /* a polygon that is no sprite was drawn */
    int have, leaf_on, leaf_state, same_ok, seen;
    u32 same_attr, same_ti;
    s32 same_slot;
    float sz[G3D_BACKDROP_SPRITES], zr[G3D_BACKDROP_SPRITES];
    unsigned char zr_set[G3D_BACKDROP_SPRITES];
} GpuRuns;

void gpu_runs_begin(GpuRuns *q, const G3dSnapshot *s, int backdrop, const u8 *verts_of, int own_depth);
int gpu_runs_next(GpuRuns *q);

/* ------------------------------------------------------------------ */
/* The shadows of a battle's map (plat_sun.h)                          */
/* ------------------------------------------------------------------ */

/* How a draw is shaded: 1 grass, 3 loose grass, 2 a picture with holes, 0 all else; 16 more: a painted shadow, which fades
 * (SunFrame.painted). */
int gpu_sun_sort(const BmapDraw *d, int pass);
/* The scene's ends (battle space) from its draws' spheres, made again when `gen` is not `*of`. */
void gpu_sun_reach(const BdPieces *p, const BmapScene *sc, unsigned gen, float reach[6], unsigned *of);

/* What the light's pictures of the map were drawn with: the same again needs no drawing. */
typedef struct GpuSunCast {
    const void *scene;
    unsigned gen;
    int mount;
    float dir[3];
    unsigned n_out;
    float out[G3D_BACKDROP_CLEAR][4];   /* the trees left out */
} GpuSunCast;
void gpu_sun_cast_now(GpuSunCast *now, const G3dBackdrop *b, const float dir[3]);
/* 1: the draw casts.  Not what is see-through, nor a painted shadow; nor a picture with holes that runs over its polygons,
 * falling leaves: they would hang still there. */
int gpu_sun_casts(const BmapScene *sc, const BmapDraw *d, const GpuSunCast *c);

/* ------------------------------------------------------------------ */
/* The sunk sprites (sunk.h)                                           */
/* ------------------------------------------------------------------ */

/* The surface of the sprite whose depth is `zo`, on the screen (pixels, the lowest row 0), and the depth `z` it is drawn
 * with: nearer by the front of its body, so that the ground there does not hide it above its line.  Its polygons' own
 * order stays. */
typedef struct GpuSunk {
    float zo, z;
    float v[10];                /* the surface's place, a texel's size there, how much nearer it is a pixel lower; then
                                 * SunkLine's mid, half, arc, clear, wave, clock */
    float loose[4][4], foot[SUNK_FEET][8];
    float cast[3];              /* where the game's own shadow of it starts: a x + b y + c, over 0 behind that line */
    float slope;
    const unsigned char *deep;
    const signed char *edge;
    int n_foot;                 /* -1: one line */
    int slot;                   /* the picture of that shadow, -1: none */
} GpuSunk;
/* The frame's, `w` by `h` pixels; how many. */
unsigned gpu_sunk_lines(const G3dSnapshot *s, int w, int h, GpuSunk out[G3D_BACKDROP_SPRITES]);
/* Those a move's level water stands higher than (the shader's over_sunk), and the cells of GpuSunk.deep, four a number. */
void gpu_sunk_over(const GpuSunk *q, unsigned n, float v[8][3][4], float deeper[8], float edge[8][16]);
void gpu_sunk_cells(const unsigned char cell[SUNK_CELLS], float v[SUNK_CELLS / 4]);

/* The effects, `under` the sprites or over them: corners of 14 numbers (clip x, y, z, w; s, t; the colour; its place in the
 * light's near box, the fourth 0: none), six a picture piece.  How many corners. */
#define GPU_SUNK_FLOATS (SUNK_QUADS * 84u)
#define GPU_SUNK_PICS 24
int gpu_sunk_quads(const G3dBackdrop *b, int w, int h, int under, const SunFrame *light, float *vtx);
/* The next of their draws, one a picture; begin with a zeroed GpuSunkDraw.  0: no more. */
typedef struct GpuSunkDraw {
    int pic, first, count;      /* (sunk_pic's picture; corners) */
    int i, of;                  /* its own */
} GpuSunkDraw;
int gpu_sunk_next(int under, GpuSunkDraw *q);

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

typedef struct GpuClear {
    float rgba[4];              /* premultiplied */
    unsigned id;                /* the clear plane's polygon ID and its fog bit */
    double depth;
} GpuClear;
void gpu_clear_of(const G3dSnapshot *s, int backdrop, GpuClear *c);

/* The outlines: how wide, and which of the shader's kinds (edge_mode: the
 * setting, 1 the DS's). */
void gpu_edge_of(int w, int edge_mode, int *step, int *variant);

/* The fog's offset and step of depth. */
void gpu_fog_of(const G3dSnapshot *s, float *offset, float *step);

/* A picture read back: premultiplied to straight RGBA (flip: the rows come bottom first). */
void gpu_unpremultiply(const unsigned char *raw, unsigned char *out, int w, int h, int flip);

#endif /* EIDOS_PLAT_G3D_H */
