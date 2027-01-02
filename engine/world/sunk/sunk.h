/* engine/world/sunk/sunk.h -- the battle's Pokemon a little under what they stand on, and what they do to it
 * (docs/sunk-sprites.md). */
#ifndef EIDOS_SUNK_H
#define EIDOS_SUNK_H
#include <math.h>
#include <stddef.h>

int sunk_on(void);              /* the renderer ends a sprite at a surface, and the test switch EIDOS_SUNK does not say 0 */

struct BmapScene;

/* The terrain id of every tile near the battle (map/walk.c and map/ground.c hand them over). */
void sunk_tiles_note(const void *ctx, unsigned chunk, int plane, unsigned i, unsigned terrain);
void sunk_tiles_done(const void *ctx, const void *priv, unsigned n, const int (*at)[2], int ww, int wh);
int  sunk_terrain(const void *priv, int plane, int at);
int  bmap_terrain_at(const struct BmapScene *s, float x, float z, float y);      /* map/ground.c; -1: not known */

int  sunk_body(int species);             /* the Pokedex's class of its body, by form (terrain.c) */
/* A picture of the field's effects, from the player's own data (terrain.c); the caller frees *rgba. */
int  sunk_picture(unsigned member, const char *name, int *w, int *h, unsigned char **rgba);

struct SunkMon;
/* One Pokemon's sprite as the battle is about to draw it. */
typedef struct {
    int pos;
    unsigned key[2];
    const void *header;         /* its cell header: another one is another picture */
    int species, form, doll;
    float place[3];             /* where it stands now (battle space), its offsets counted in */
    float ofs[3];               /* ... of which its own offset (a move's shake) */
    float rest;                 /* the height of its slot */
    int at_slot, season;        /* (0 spring to 3 winter) */
    float unit;                 /* a texel of its picture at full size, in battle units */
    float grown;                /* its size now over its size at rest */
    int alpha, shown;
    int eye_sure;               /* its picture was looked at (0: the first frame) */
    float eye;                  /* the lowest edge of its eyes over the place, texels (0: none marked) */
    void (*about)(int species, int form, struct SunkMon *mon);      /* fills in the species' personal data (rule.h) */
    float lift;                 /* how much of world up shows on the screen (the camera's own up) */
} SunkIn;
float sunk_sprite(const struct BmapScene *s, const SunkIn *in);     /* how much lower to draw it, battle units */
void sunk_tick(const struct BmapScene *s, int counts, const float eye[3], const float target[3]);   /* once a frame, before the sprites */
void sunk_done(void);                                               /* ... and after them */
#define SUNK_SPANS 6
#define SUNK_LOOSE 4
#define SUNK_LOOSE_SIZE 12              /* a part of fewer texels goes under whole */
void sunk_loose(int line, float from, float to, float top);         /* ... on this frame's line */
void sunk_spans(int pos, int n, const float (*span)[2]);
/* The picture as the frame draws it round its line: row r is texel row r - SUNK_LOW over the surface, a column a quarter
 * of a texel, the first 128 texels left of its place.  (battle_view.c fills it for one in water, then sunk_ready once.) */
#define SUNK_ROWS 112
#define SUNK_LOW 48
#define SUNK_COLS 1024
float sunk_eye(int pos, int s, int t);  /* how much lower than its plain height the surface meets that texel of the sheet, 0 at most */
void sunk_ready(void);
#define SUNK_FEET 6

/* What the renderer needs of a sunk sprite. */
typedef struct {
    int pos, water;
    float clear;                /* what is left of the part under the surface (0: it is hidden) */
    unsigned key[2];
    float at[3];                /* the surface where it stands (battle space) */
    float unit;                 /* a texel, battle units */
    float mid, half;            /* its picture's middle and half width, texels from its place */
    float arc;                  /* how much lower the line is before it than beside it, texels */
    float wave, clock;
    int n_loose;                /* small parts of the picture that would lie loose on the snow: from, to, up to (texels) */
    float loose[SUNK_LOOSE][3];
    int cast;                   /* its shadow of the game's own starts at `from`, runs along `side` across and away `back` */
    float from[3], side[3], back[3], cast_texel;
    const unsigned char *deep;  /* how far its picture's parts lie forward (depth.c), or NULL: the line has its arc */
    float slope;                /* ... and how many texels lower the surface meets them for each texel of that */
    const signed char *edge;    /* where each column of the picture meets the surface then: columns -128 to 127, a row, SUNK_NO_EDGE */
    float dip;                  /* how far the line comes down in all, texels */
    int feet, n_foot;           /* it stands in shallow water: each foot has a line of its own */
    float foot[SUNK_FEET][8];   /* its columns from, to (texels), its line's height and arc; the line's middle, half width */
} SunkLine;
/* Where the snow or the sand ends on the body, texels over the surface, `x` texels from its place: lower before it than
 * beside it, in uneven steps two texels wide.  (The sprites' shader has the same words: plat_gl3d.c.) */
static inline float sunk_heap(float high, float mid, float half, float arc, float wave, float clock, float x)
{
    const float c = 2.0f * floorf(x * 0.5f) + 1.0f, u = (c - mid) / (half > 1.0f ? half : 1.0f), uu = u * u < 1.0f ? u * u : 1.0f;

    return floorf(arc * (uu - 1.0f) + high + wave * (sinf(c * 0.55f + clock * 0.05f) + sinf(c * 0.21f - clock * 0.031f)) * 0.5f + 0.5f);
}
/* How far forward the parts of a picture lie, by the cells (8x8 texels) of its sheet of 256x128: 1 to 32, two texels
 * each, 13 the depth at which the surface has its plain height; 0: nothing is known there, it counts as 13. */
#define SUNK_CELLS 512
#define SUNK_NO_EDGE 127
int sunk_deep(int species, int form, int back, const void *header, unsigned char cell[SUNK_CELLS]);     /* depth.c; 0: not known */
static inline float sunk_forward(int level) { return level > 0 ? 2.0f * (float)level - 26.0f : 0.0f; }
/* The first row over the surface for each column of the picture (texels -128 to 127), by the level of the texel's cell. */
#define SUNK_LEVELS 33
void sunk_rows(const SunkLine *l, signed char row[256][SUNK_LEVELS]);
/* (solid: 1 and its cell's level where the picture is, else 0; row: sunk_rows of the line) */
void sunk_cut(int line, unsigned char (*solid)[SUNK_COLS], signed char row[256][SUNK_LEVELS]);
void sunk_edges(int line, unsigned char (*solid)[SUNK_COLS], signed char row[256][SUNK_LEVELS]);
/* One picture of an effect: a flat piece on the ground or one that faces the camera. */
typedef struct {
    float at[4][3], st[4][2];   /* top left, bottom left, bottom right, top right */
    float rgba[4];
    float nearer, way[3];       /* its depth: that of a point this far toward the camera (way) */
    float lie[4];               /* where it lies, for the map's shadows on it; the fourth 0: it takes none */
    int pic;
    int under;                  /* drawn before the sprites: they cover it */
} SunkQuad;
#define SUNK_QUADS 2400
typedef struct {
    int n_line, n_quad;
    SunkLine line[8];
    SunkQuad *quad;             /* SUNK_QUADS of them, or NULL */
} SunkFrame;
const SunkFrame *sunk_frame(void);
float sunk_camera(const float target[3]);     /* how much lower the camera goes that looks there */
float sunk_low(int pos);                /* how much lower the one at `pos` was drawn, the battle's units */
int sunk_in_water(void);                /* a sprite stands in water on this frame */
void sunk_shadow(int pos, const float from[3], const float side[3], const float back[3], float texel);
const SunkLine *sunk_line_of(unsigned tex, unsigned pltt);
const unsigned char *sunk_pic(int pic, int *w, int *h);
#endif
