/*
 * Map blocks built from parts of the game's own (#70, sdk/map_edges.c).
 *
 * A wide screen sees cells of the overworld's grid that hold no block.
 * Where none of the game's blocks is what the place needs there (the sand
 * of Route 4 going on, a hill that ends), a block is built from a recipe:
 * rectangles of tiles copied out of one real block, each put at another
 * place, and placed objects (fences, rocks) set down as the game sets its
 * own.  Nothing is stretched: a copy keeps its triangles, its materials,
 * its colours and its texture, and its texture goes on where it left off
 * (the copy's texture coordinates move with it along its own plane, so
 * sand next to sand shows no seam).
 *
 * A block (a/0/0/8 member) is a header of section offsets ("WB", the
 * section count), then the BMD0 model, the tile planes (walk grid: u16 32,
 * u16 32, then 8 bytes a tile, the attribute word at +4, bit 16 blocked)
 * and the placed objects (u32 count, then 16 bytes each: fx32 x, y, z,
 * u16 turns, u16 model id with its bytes swapped).  The model is one MDL0
 * of one model; its shapes' display lists come last in it.  A built block
 * keeps the source's model as it is up to the first display list and
 * writes new display lists after it.  Every tile of a built block is
 * blocked: no new ground can be walked on.
 *
 * Recipes (one string a block, `;` between parts):
 *   g SRC X0 Z0 X1 Z1 DX DZ [DY [ROT]]
 *                                  the tiles [X0, X1) x [Z0, Z1) of block SRC, put with their corner at tile
 *                                  (DX, DZ) of the new block, DY map units higher, turned ROT quarter turns
 *                                  clockwise seen from above (a turned copy's texture turns with it); ROT 4
 *                                  to 7: flipped west to east first, then turned ROT - 4 quarter turns.  The first
 *                                  g's SRC gives the new block its materials; a part of another block goes
 *                                  into the shape drawn with the same texture (and as see-through, where the
 *                                  sea's bed and surface share one), and is left out where there is none
 *                                  (EIDOS_MAP_BLOCKS_LOG=1 lists each source's shapes and textures).
 *   G ...                          as g, but the tiles keep their texture exactly as the source shows them
 *                                  (a shadow, a picture that does not repeat)
 *   c CX CZ                        the source block sits CX, CZ cells from the new one on the grid (east and
 *                                  south are +): the copies' texture then goes on from the source's in the
 *                                  world, so a part laid against the source shows no seam.  Before the g parts.
 *   f [TEX | !TEX]                 the parts after it copy only the shapes drawn with texture TEX (the sea's
 *                                  water without the sea floor under it), or all but those (!TEX); "f" alone
 *                                  copies all of them again
 *   o MODEL X Y Z [TURNS]          a placed object of building model MODEL at the block's own (X, Y, Z) map
 *                                  units from its middle, as the block files hold them
 *   O SRC N DX DZ                  object N of block SRC, moved DX, DZ tiles
 *
 * A patch is the other kind of recipe: one of the game's blocks kept whole, with triangles of its model taken
 * out and put in (build_patch).  It starts with "p SRC", and its parts are:
 *   x TEX  X Y Z S T  (3 corners)          the triangle with these corners goes from the shape drawn with texture
 *                                          TEX (places in map units from the model's origin, texture
 *                                          coordinates in texels)
 *   t TEX  X Y Z S T CMD:WORD  (3 corners) a triangle comes to that shape; CMD:WORD is the corner's normal (21)
 *                                          or colour (20) command and its word, in hex
 *                                          TEX#1 is the second shape with that texture, TEX#2 the third (x too)
 *   o MODEL X Y Z [TURNS]                  as above: one more placed object after the block's own
 *   n TEX NEW                              what is drawn with texture TEX takes texture NEW and its palette (NEW_pl).
 *                                          A block seen from another place's zone finds that place's textures only:
 *                                          one of those in place of the block's own, which would stay white
 *   d TEX                                  the shapes drawn with texture TEX are not drawn at all
 *   B X Y Z W H D                          the model's box (the game draws a block only when its box is in view)
 *   c, f, g, G                             as above: copies of tiles, which the block then draws besides its own, also
 *                                          past its 32 x 32 tiles (the game's blocks do that too).  A shape that gets
 *                                          some keeps its display list and has theirs after it, and the box grows to
 *                                          hold them.  The tiles' ground stays the game's
 * A patch takes a block of no tiles too ("NG": a place walked on rails).
 *
 * "P ARC MEMBER" in place of "p SRC" patches a model that is no block: a BMD0 with its own textures, member MEMBER of
 * archive ARC (a scene of the 3D demo player that is a copy of a place).  Its parts are x, t, c, f, g, G and B, the
 * tiles again from the blocks, and the rectangles count from the model's own middle.  What comes out is that file.
 */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "port.h"
#include "vfs.h"

#define HALF 256.0f                     /* a block is 32 tiles of 16 map units, centred on its middle */

/* A recipe that cannot be built stops here; EIDOS_MAP_BLOCKS_LOG=1 says at which line of this file. */
#define FAIL                                                                                      \
    do {                                                                                          \
        if (getenv("EIDOS_MAP_BLOCKS_LOG") != NULL) {                                             \
            fprintf(stderr, "map blocks: the recipe stops at sdk/map_blocks.c:%d\n", __LINE__);  \
        }                                                                                         \
        goto done;                                                                                \
    } while (0)
#define TILE 16.0f
#define MAX_SHAPES 64u
#define RENAMES 16u                     /* parts "n" of one patch */

typedef struct {
    float p[3];                         /* map units from the block's middle */
    int s, t;                           /* texture coordinates, as TEXCOORD holds them (12.4) */
    unsigned acmd;                      /* 0x20 COLOR, 0x21 NORMAL, or 0 */
    u32 aval;
} BVtx;

typedef struct {
    BVtx *v;                            /* three a triangle */
    unsigned n, cap;                    /* vertices */
} BTris;

typedef struct {
    u8 *p;
    u32 n, cap;
} BBuf;

static u32 rd32(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24; }
static u32 rd16(const u8 *p) { return (u32)p[0] | (u32)p[1] << 8; }
static void wr32(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); p[2] = (u8)(v >> 16); p[3] = (u8)(v >> 24); }
static void wr16(u8 *p, u32 v) { p[0] = (u8)v; p[1] = (u8)(v >> 8); }

static int buf_put(BBuf *b, const void *d, u32 n)
{
    if (b->n + n > b->cap) {
        u32 c = b->cap ? b->cap * 2u : 4096u;
        u8 *q;

        while (c < b->n + n) {
            c *= 2u;
        }
        if ((q = (u8 *)realloc(b->p, c)) == NULL) {
            return -1;
        }
        b->p = q;
        b->cap = c;
    }
    memcpy(b->p + b->n, d, n);
    b->n += n;
    return 0;
}

static int buf_u32(BBuf *b, u32 v)
{
    u8 w[4];

    wr32(w, v);
    return buf_put(b, w, 4);
}

static int tris_add(BTris *t, const BVtx *v)
{
    if (t->n == t->cap) {
        unsigned c = t->cap ? t->cap * 2u : 96u;
        BVtx *q = (BVtx *)realloc(t->v, c * sizeof *q);

        if (q == NULL) {
            return -1;
        }
        t->v = q;
        t->cap = c;
    }
    t->v[t->n++] = *v;
    return 0;
}

/* A member of an archive, read whole. */
static u8 *read_member(const char *rel, u32 member, u32 *size)
{
    BwArcFile arc;
    long n;
    u8 *buf = NULL;

    *size = 0;
    if (bw_arc_open(&arc, rel) != 0) {
        return NULL;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (buf = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = n > 0 ? (u32)n : 0u;
    return buf;
}

/*
 * A model with its own textures ("P"), in the shape of a block: the header of section offsets, the BMD0 with only
 * its model counted, then the textures as the section after it.  scene_file makes the file again.
 */
#define SCENE 0xFFFFFFFFu               /* the member's number while such a model is patched */
#define SCENE_HEAD 16u
static char g_scene_arc[18];
static u32 g_scene_member;

static u8 *read_scene(u32 *size)
{
    u32 n = 0, tex;
    u8 *f = read_member(g_scene_arc, g_scene_member, &n), *b = NULL;

    *size = 0;
    if (f != NULL && n > 0x18u && memcmp(f, "BMD0", 4) == 0 && rd16(f + 0x0E) == 2u) {
        tex = rd32(f + 0x14);
        if (tex < n - 8u && memcmp(f + tex, "TEX0", 4) == 0 && (b = (u8 *)malloc(SCENE_HEAD + n)) != NULL) {
            b[0] = 'N';
            b[1] = 'G';
            wr16(b + 2, 2u);
            wr32(b + 4, SCENE_HEAD);
            wr32(b + 8, SCENE_HEAD + tex);
            wr32(b + 12, SCENE_HEAD + n);
            memcpy(b + SCENE_HEAD, f, n);
            wr16(b + SCENE_HEAD + 0x0E, 1u);
            *size = SCENE_HEAD + n;
        }
    }
    free(f);
    return b;
}

/* The patched model as the archive holds it: one file of the model and its textures. */
static void scene_file(u8 *b, u32 *size)
{
    const u32 tex = rd32(b + 8) - SCENE_HEAD, n = *size - SCENE_HEAD;

    memmove(b, b + SCENE_HEAD, n);
    wr32(b + 8, n);
    wr16(b + 0x0E, 2u);
    wr32(b + 0x14, tex);
    *size = n;
}

/* The parts of a block the builder needs. */
typedef struct {
    u8 *b;
    u32 size;
    u32 nsec, sec[8];                   /* section offsets; sec[nsec] is the end */
    u32 bmd;                            /* the BMD0 */
    u32 model;                          /* the model, from the BMD0's start */
    float scale;                        /* the model's position scale */
    u32 nshapes;
    u32 rec[MAX_SHAPES];                /* each shape's record, from the BMD0's start */
    char tex[MAX_SHAPES][17];           /* the texture each shape is drawn with ("" when none or not known) */
    u8 rep[MAX_SHAPES];                 /* which way that texture repeats: bit 0 along s, bit 1 along t (3 when
                                           not known) */
    u8 alpha[MAX_SHAPES];               /* its material's alpha, 31 solid: the sea's bed and its surface are drawn
                                           with one texture, and only this tells them apart */
} BSrc;

/* A NNS dictionary at `at`: its count, its records' start and size, and its names' start. */
static unsigned dict_at(const u8 *p, u32 at, u32 *rec, u32 *esize, u32 *names)
{
    u32 hdr = at + rd16(p + at + 6);

    *esize = rd16(p + hdr);
    *rec = hdr + 4u;
    *names = hdr + rd16(p + hdr + 2);
    return p[at + 1];
}

/* Each shape's texture: the render commands say which material draws it (opcode 4 binds a material, 5
 * draws a shape), the materials' texture pairing names the texture each material uses. */
static void shape_textures(BSrc *s)
{
    const u8 *m = s->b + s->bmd + s->model;
    u32 mb = rd32(m + 8), rec, esize, names, i, at, guard = 0;
    unsigned n, k, mat = 0;
    char mat_tex[256][17];
    u8 shape_mat[MAX_SHAPES], mat_rep[256], mat_alpha[256];

    memset(mat_tex, 0, sizeof mat_tex);
    memset(shape_mat, 0xFF, sizeof shape_mat);
    memset(mat_rep, 3, sizeof mat_rep);
    memset(mat_alpha, 31, sizeof mat_alpha);
    memset(s->rep, 3, sizeof s->rep);
    memset(s->alpha, 31, sizeof s->alpha);
    /* each material's TEXIMAGE_PARAM (its record + 0x14): bit 16 the texture repeats along s, bit 17 along t;
     * its POLYGON_ATTR (+ 0x0C): bits 16 to 20 the alpha */
    n = dict_at(m + mb, 4u, &rec, &esize, &names);
    for (i = 0; i < n && i < 256u; i++) {
        const u32 at_mat = mb + rd32(m + mb + rec + i * esize);

        if (s->bmd + s->model + at_mat + 0x18u <= s->size) {
            mat_rep[i] = (u8)(rd32(m + at_mat + 0x14u) >> 16 & 3u);
            mat_alpha[i] = (u8)(rd32(m + at_mat + 0x0Cu) >> 16 & 31u);
        }
    }
    n = dict_at(m + mb, rd16(m + mb), &rec, &esize, &names);
    for (i = 0; i < n; i++) {
        const u8 *r = m + mb + rec + i * esize;
        u32 list = rd16(r);
        unsigned cnt = r[2];

        for (k = 0; k < cnt; k++) {
            unsigned id = m[mb + list + k];

            memcpy(mat_tex[id], m + mb + names + 16u * i, 16);
            mat_tex[id][16] = '\0';
        }
    }
    at = rd32(m + 4);
    while (guard++ < 100000u) {
        unsigned cmd = m[at], op = cmd & 0x1Fu, len;

        if (op == 0x01u) {
            break;
        }
        switch (op) {
        case 0x00: case 0x0B: len = 0; break;
        case 0x02: len = 2; break;
        case 0x03: case 0x07: case 0x08: len = 1; break;
        case 0x04: mat = m[at + 1]; len = 1; break;
        case 0x05:
            if (m[at + 1] < MAX_SHAPES) {
                shape_mat[m[at + 1]] = (u8)mat;
            }
            len = 1;
            break;
        case 0x06: len = 3u + ((cmd & 0x20u) != 0u) + ((cmd & 0x40u) != 0u); break;
        case 0x09: len = 2u + 3u * m[at + 2]; break;
        case 0x0A: len = 12; break;
        case 0x0C: case 0x0D: len = 2; break;
        default: return;                /* (a command not known: the textures stay unknown) */
        }
        at += 1u + len;
    }
    for (i = 0; i < s->nshapes; i++) {
        if (shape_mat[i] != 0xFFu) {
            memcpy(s->tex[i], mat_tex[shape_mat[i]], 17);
            s->rep[i] = mat_rep[shape_mat[i]];
            s->alpha[i] = mat_alpha[shape_mat[i]];
        }
    }
}

static int src_open(BSrc *s, unsigned member, int patch)
{
    u32 i, mdl, dict, hdr, shp;
    const u8 *m;

    memset(s, 0, sizeof *s);
    /* "WB": one tile plane; "GC": two (a bridge over a path), the same layout with one more section; "NG": none
     * (a place walked on rails: the model, then the placed objects), which only a patch takes */
    s->b = member == SCENE ? read_scene(&s->size) : read_member("a/0/0/8", member, &s->size);
    if (s->b == NULL || s->size < 0x40u ||
        !((s->b[0] == 'W' && s->b[1] == 'B') || (s->b[0] == 'G' && s->b[1] == 'C') ||
          (patch && s->b[0] == 'N' && s->b[1] == 'G'))) {
        return -1;
    }
    s->nsec = rd16(s->b + 2);
    if (s->nsec < (patch ? 2u : 3u) || s->nsec > 6u || 4u + 4u * (s->nsec + 1u) > s->size) {
        return -1;
    }
    for (i = 0; i <= s->nsec; i++) {
        s->sec[i] = rd32(s->b + 4u + 4u * i);
        if (s->sec[i] > s->size) {
            return -1;
        }
    }
    s->bmd = s->sec[0];
    m = s->b + s->bmd;
    if (memcmp(m, "BMD0", 4) != 0 || rd16(m + 0x0E) != 1u) {
        return -1;                      /* (a model with textures of its own, or more blocks: not built) */
    }
    mdl = rd32(m + 0x10);
    if (memcmp(m + mdl, "MDL0", 4) != 0 || m[mdl + 9] != 1u) {
        return -1;                      /* one model a block */
    }
    dict = mdl + 8u;
    hdr = dict + rd16(m + dict + 6);
    s->model = mdl + rd32(m + hdr + 4);
    s->scale = (float)(int)rd32(m + s->model + 0x1C) / 4096.0f;
    shp = s->model + rd32(m + s->model + 12);
    s->nshapes = m[shp + 1];
    if (s->nshapes == 0u || s->nshapes > MAX_SHAPES) {
        return -1;
    }
    hdr = shp + rd16(m + shp + 6);
    for (i = 0; i < s->nshapes; i++) {
        s->rec[i] = shp + rd32(m + hdr + 4u + i * rd16(m + hdr));
    }
    shape_textures(s);
    if (getenv("EIDOS_MAP_BLOCKS_LOG") != NULL) {
        for (i = 0; i < s->nshapes; i++) {
            fprintf(stderr, "map blocks: block %u shape %u: texture \"%s\", alpha %u\n", member, (unsigned)i, s->tex[i],
                    s->alpha[i]);
        }
    }
    return 0;
}

static void src_close(BSrc *s)
{
    free(s->b);
    s->b = NULL;
}

/* The GX commands' parameter counts (0xFF: not one a map model uses). */
static unsigned gx_params(unsigned c)
{
    static const u8 lo[0x35] = {
        0, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF,
        1, 0, 1, 1, 1, 0, 16, 12, 16, 12, 9, 3, 3, 0xFF, 0xFF, 0xFF,
        1, 1, 1, 2, 1, 1, 1, 1, 1, 1, 1, 1, 0xFF, 0xFF, 0xFF, 0xFF,
        1, 1, 1, 1, 32,
    };

    if (c < 0x35u) {
        return lo[c];
    }
    return c == 0x40u || c == 0x50u || c == 0x60u ? 1u : c == 0x41u ? 0u : 0xFFu;
}

static float s16f(u32 v) { return (float)(short)(unsigned short)v; }
static float s10f(u32 v) { v &= 0x3FFu; return (float)(v >= 512u ? (int)v - 1024 : (int)v); }

/* One shape's display list as triangles (map units), and the state commands before its first BEGIN_VTXS. */
static int decode_dl(const u8 *dl, u32 n, float scale, BTris *out, BBuf *prefix)
{
    u32 i = 0;
    int prim = -1, began = 0;
    unsigned nv = 0;                    /* vertices since BEGIN_VTXS */
    BVtx cur, ring[4];

    memset(&cur, 0, sizeof cur);
    memset(ring, 0, sizeof ring);
    while (i + 4u <= n) {
        u32 word = rd32(dl + i);
        unsigned k;

        i += 4u;
        for (k = 0; k < 4u; k++) {
            unsigned c = (word >> (8u * k)) & 0xFFu, np = gx_params(c), j;
            u32 p[2] = { 0, 0 };

            if (c == 0u) {
                continue;
            }
            if (np == 0xFFu || i + 4u * np > n) {
                return -1;
            }
            for (j = 0; j < np && j < 2u; j++) {
                p[j] = rd32(dl + i + 4u * j);
            }
            if (!began && c != 0x40u && prefix != NULL) {
                u32 w = c;

                if (buf_put(prefix, &w, 4) != 0 || buf_put(prefix, dl + i, 4u * np) != 0) {
                    return -1;
                }
            }
            i += 4u * np;
            if (c == 0x40u) {
                began = 1;
                prim = (int)(p[0] & 3u);
                nv = 0;
            } else if (c == 0x41u) {
                prim = -1;
            } else if (c == 0x22u) {
                cur.s = (short)(unsigned short)(p[0] & 0xFFFFu);
                cur.t = (short)(unsigned short)(p[0] >> 16);
            } else if (c == 0x20u || c == 0x21u) {
                cur.acmd = c;
                cur.aval = p[0];
            } else if (c >= 0x23u && c <= 0x28u) {
                float x = cur.p[0] / scale, y = cur.p[1] / scale, z = cur.p[2] / scale;

                if (c == 0x23u) {
                    x = s16f(p[0]) / 4096.0f;
                    y = s16f(p[0] >> 16) / 4096.0f;
                    z = s16f(p[1]) / 4096.0f;
                } else if (c == 0x24u) {
                    x = s10f(p[0]) / 64.0f;
                    y = s10f(p[0] >> 10) / 64.0f;
                    z = s10f(p[0] >> 20) / 64.0f;
                } else if (c == 0x25u) {
                    x = s16f(p[0]) / 4096.0f;
                    y = s16f(p[0] >> 16) / 4096.0f;
                } else if (c == 0x26u) {
                    x = s16f(p[0]) / 4096.0f;
                    z = s16f(p[0] >> 16) / 4096.0f;
                } else if (c == 0x27u) {
                    y = s16f(p[0]) / 4096.0f;
                    z = s16f(p[0] >> 16) / 4096.0f;
                } else {
                    x += s10f(p[0]) / 4096.0f;
                    y += s10f(p[0] >> 10) / 4096.0f;
                    z += s10f(p[0] >> 20) / 4096.0f;
                }
                cur.p[0] = x * scale;
                cur.p[1] = y * scale;
                cur.p[2] = z * scale;
                if (prim < 0) {
                    continue;
                }
                ring[nv & 3u] = cur;
                nv++;
                if (prim == 0 && nv % 3u == 0u) {
                    if (tris_add(out, &ring[(nv - 3u) & 3u]) || tris_add(out, &ring[(nv - 2u) & 3u]) ||
                        tris_add(out, &ring[(nv - 1u) & 3u])) {
                        return -1;
                    }
                } else if (prim == 1 && nv % 4u == 0u) {
                    const BVtx *a = &ring[0], *b = &ring[1], *cc = &ring[2], *d = &ring[3];

                    if (tris_add(out, a) || tris_add(out, b) || tris_add(out, cc) || tris_add(out, a) ||
                        tris_add(out, cc) || tris_add(out, d)) {
                        return -1;
                    }
                } else if (prim == 2 && nv >= 3u) {
                    const BVtx *a = &ring[(nv - 3u) & 3u], *b = &ring[(nv - 2u) & 3u], *cc = &ring[(nv - 1u) & 3u];

                    if ((nv & 1u) == 1u ? (tris_add(out, a) || tris_add(out, b) || tris_add(out, cc))
                                        : (tris_add(out, b) || tris_add(out, a) || tris_add(out, cc))) {
                        return -1;
                    }
                } else if (prim == 3 && nv >= 4u && nv % 2u == 0u) {
                    const BVtx *a = &ring[(nv - 4u) & 3u], *b = &ring[(nv - 3u) & 3u];
                    const BVtx *cc = &ring[(nv - 2u) & 3u], *d = &ring[(nv - 1u) & 3u];

                    if (tris_add(out, a) || tris_add(out, b) || tris_add(out, d) || tris_add(out, a) ||
                        tris_add(out, d) || tris_add(out, cc)) {
                        return -1;
                    }
                }
            }
        }
    }
    return 0;
}

static BVtx lerp(const BVtx *a, const BVtx *b, float f)
{
    BVtx r = *a;
    int k;

    for (k = 0; k < 3; k++) {
        r.p[k] = a->p[k] + (b->p[k] - a->p[k]) * f;
    }
    r.s = a->s + (int)lroundf((float)(b->s - a->s) * f);
    r.t = a->t + (int)lroundf((float)(b->t - a->t) * f);
    if (a->acmd == 0x20u && b->acmd == 0x20u) {
        u32 v = 0;

        for (k = 0; k < 15; k += 5) {
            float ca = (float)((a->aval >> k) & 31u), cb = (float)((b->aval >> k) & 31u);

            v |= (u32)lroundf(ca + (cb - ca) * f) << k;
        }
        r.aval = v;
    }
    return r;
}

/* Sutherland-Hodgman: the polygon `in` (n vertices) cut by one side of the rectangle: keep where
 * sign * (p[axis] - at) >= 0.  Returns the new count. */
static unsigned clip_side(const BVtx *in, unsigned n, BVtx *out, int axis, float at, float sign)
{
    unsigned i, m = 0;

    for (i = 0; i < n; i++) {
        const BVtx *a = &in[i], *b = &in[(i + 1u) % n];
        float da = sign * (a->p[axis] - at), db = sign * (b->p[axis] - at);

        if (da >= 0.0f) {
            out[m++] = *a;
        }
        if ((da >= 0.0f) != (db >= 0.0f)) {
            out[m++] = lerp(a, b, da / (da - db));
        }
    }
    return m;
}

/* How far the texture moves when the triangle moves by d along its own plane. */
static void uv_shift(const BVtx *v, const float d[3], int *ds, int *dt)
{
    float e1[3], e2[3], n[3], dp[3], nn, nd, a11, a12, a22, b1, b2, det, a, b;
    int k;

    for (k = 0; k < 3; k++) {
        e1[k] = v[1].p[k] - v[0].p[k];
        e2[k] = v[2].p[k] - v[0].p[k];
    }
    n[0] = e1[1] * e2[2] - e1[2] * e2[1];
    n[1] = e1[2] * e2[0] - e1[0] * e2[2];
    n[2] = e1[0] * e2[1] - e1[1] * e2[0];
    nn = n[0] * n[0] + n[1] * n[1] + n[2] * n[2];
    *ds = *dt = 0;
    if (nn <= 1e-6f) {
        return;
    }
    nd = (n[0] * d[0] + n[1] * d[1] + n[2] * d[2]) / nn;
    for (k = 0; k < 3; k++) {
        dp[k] = d[k] - n[k] * nd;
    }
    a11 = e1[0] * e1[0] + e1[1] * e1[1] + e1[2] * e1[2];
    a12 = e1[0] * e2[0] + e1[1] * e2[1] + e1[2] * e2[2];
    a22 = e2[0] * e2[0] + e2[1] * e2[1] + e2[2] * e2[2];
    b1 = e1[0] * dp[0] + e1[1] * dp[1] + e1[2] * dp[2];
    b2 = e2[0] * dp[0] + e2[1] * dp[1] + e2[2] * dp[2];
    det = a11 * a22 - a12 * a12;
    if (fabsf(det) <= 1e-6f) {
        return;
    }
    a = (b1 * a22 - b2 * a12) / det;
    b = (a11 * b2 - a12 * b1) / det;
    *ds = (int)lroundf(a * (float)(v[1].s - v[0].s) + b * (float)(v[2].s - v[0].s));
    *dt = (int)lroundf(a * (float)(v[1].t - v[0].t) + b * (float)(v[2].t - v[0].t));
}

/* A texture coordinate kept inside TEXCOORD's 16 bits: whole turns of the largest texture a repeat or a
 * flipped repeat can have (512 texels) change nothing on screen. */
static int uv_fold(int v)
{
    while (v > 32767) {
        v -= 8192;
    }
    while (v < -32768) {
        v += 8192;
    }
    return v;
}

/* GX commands packed four to a word, each followed by its parameters in the word's order. */
typedef struct {
    BBuf *out;
    u8 cmd[4];
    u32 par[4][2];
    unsigned np[4], n;
} GxPack;

static int gx_flush(GxPack *g)
{
    u32 w = 0;
    unsigned k, j;

    if (g->n == 0u) {
        return 0;
    }
    for (k = 0; k < g->n; k++) {
        w |= (u32)g->cmd[k] << (8u * k);
    }
    if (buf_u32(g->out, w) != 0) {
        return -1;
    }
    for (k = 0; k < g->n; k++) {
        for (j = 0; j < g->np[k]; j++) {
            if (buf_u32(g->out, g->par[k][j]) != 0) {
                return -1;
            }
        }
    }
    g->n = 0;
    return 0;
}

static int gx_cmd(GxPack *g, unsigned c, unsigned np, u32 p0, u32 p1)
{
    g->cmd[g->n] = (u8)c;
    g->np[g->n] = np;
    g->par[g->n][0] = p0;
    g->par[g->n][1] = p1;
    if (++g->n == 4u) {
        return gx_flush(g);
    }
    return 0;
}

static u32 to_fx16(float v)
{
    long q = lroundf(v * 4096.0f);

    if (q > 32767) {
        q = 32767;
    } else if (q < -32768) {
        q = -32768;
    }
    return (u32)(unsigned short)(short)q;
}

/* Where the recipe's source block sits on the grid, in cells from the new block (its part `c`): a copy's
 * texture goes on from where the source's is in the world, so a copy laid right against the source shows no
 * seam. */
static int g_src_cx, g_src_cz;

/* The recipe's texture filter (its part `f`): "" copies every shape. */
static char g_only[18];

/* Does the filter let the shape drawn with `tex` through?  "f TEX": only that texture; "f !TEX": all but it. */
static int wanted(const char *tex)
{
    if (g_only[0] == '\0') {
        return 1;
    }
    if (g_only[0] == '!') {
        return strcmp(g_only + 1, tex) != 0;
    }
    return strcmp(g_only, tex) == 0;
}

/* A triangle with no width: narrower than half a step of the model's corners (a sixteenth of a map unit).  Cutting at
 * a tile's edge leaves such ones on the edge.  They draw nothing, but a battle takes them for ground that is not
 * level, and left the whole shore of Route 13 where it was because of twelve of them. */
static int is_sliver(const BVtx *a, const BVtx *b, const BVtx *c)
{
    float u[3], v[3], w[3], x, y, z, len = 0.0f;
    int k;

    for (k = 0; k < 3; k++) {
        u[k] = b->p[k] - a->p[k];
        v[k] = c->p[k] - a->p[k];
        w[k] = c->p[k] - b->p[k];
    }
    x = u[1] * v[2] - u[2] * v[1];
    y = u[2] * v[0] - u[0] * v[2];
    z = u[0] * v[1] - u[1] * v[0];
    len = fmaxf(u[0] * u[0] + u[1] * u[1] + u[2] * u[2],
                fmaxf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2], w[0] * w[0] + w[1] * w[1] + w[2] * w[2]));
    return x * x + y * y + z * z <= len / (32.0f * 32.0f);
}

/* The part being copied is a 'G': its texture is kept as the source shows it, not carried on. */
static int g_keep;

/* One ground part: the source's triangles in the rectangle, moved, each added to the new block's shape
 * map[] names for its source shape (-1: left out). */
static int copy_part(BTris *shapes, const int *map, unsigned nshapes, BTris *src, const u8 *rep, int x0, int z0,
                     int x1, int z1, int dx, int dz, float dy, int rot)
{
    float rx0 = -HALF + TILE * (float)x0, rx1 = -HALF + TILE * (float)x1;
    float rz0 = -HALF + TILE * (float)z0, rz1 = -HALF + TILE * (float)z1;
    float d[3];
    unsigned sh, i;

    float w = rx1 - rx0, h = rz1 - rz0, dw[3];
    int mirror = (rot & 4) != 0;        /* (ROT 4..7: flipped west to east first, then turned) */

    rot &= 3;
    d[0] = TILE * (float)(dx - x0);
    d[1] = dy;
    d[2] = TILE * (float)(dz - z0);
    /* how far the copy moves in the world: the source block sits g_src_cx, g_src_cz cells from the new one */
    dw[0] = d[0] - 2.0f * HALF * (float)g_src_cx;
    dw[1] = d[1];
    dw[2] = d[2] - 2.0f * HALF * (float)g_src_cz;
    for (sh = 0; sh < nshapes; sh++) {
        BTris *to = map[sh] >= 0 ? &shapes[map[sh]] : NULL;

        for (i = 0; to != NULL && i + 3u <= src[sh].n; i += 3u) {
            BVtx a[12], b[12];
            unsigned n = 3, k;
            int ds = 0, dt = 0;

            memcpy(a, &src[sh].v[i], 3u * sizeof *a);
            if (rot == 0 && !mirror && !g_keep) {
                uv_shift(a, dw, &ds, &dt);  /* (a turned or flipped copy keeps its texture: it turns with it) */
                /* (a texture is carried on only the way it repeats: a cliff face's picture repeats along the
                 * cliff and runs once from its lip to its foot, so it goes with the piece that way.  Slid up
                 * or down it left the picture, and the face showed the picture's last row drawn out in
                 * stripes, or its see-through part) */
                if (!(rep[sh] & 1u)) {
                    ds = 0;
                }
                if (!(rep[sh] & 2u)) {
                    dt = 0;
                }
            }
            n = clip_side(a, n, b, 0, rx0, 1.0f);
            n = clip_side(b, n, a, 0, rx1, -1.0f);
            n = clip_side(a, n, b, 2, rz0, 1.0f);
            n = clip_side(b, n, a, 2, rz1, -1.0f);
            if (n < 3u) {
                continue;
            }
            for (k = 0; k < n; k++) {
                float lx = a[k].p[0] - rx0, lz = a[k].p[2] - rz0, tx, tz;

                if (mirror) {
                    lx = w - lx;
                    if (a[k].acmd == 0x21u) {
                        int nx = (int)s10f(a[k].aval);

                        a[k].aval = (a[k].aval & ~0x3FFu) | ((u32)-nx & 0x3FFu);
                    }
                }
                tx = lx;
                tz = lz;
                /* a quarter turn at a time, clockwise seen from above: (x, z) -> (-z, x), kept in the
                 * rectangle's turned place */
                if (rot == 1) {
                    tx = h - lz;
                    tz = lx;
                } else if (rot == 2) {
                    tx = w - lx;
                    tz = h - lz;
                } else if (rot == 3) {
                    tx = lz;
                    tz = w - lx;
                }
                a[k].p[0] = -HALF + TILE * (float)dx + tx;
                a[k].p[1] += dy;
                a[k].p[2] = -HALF + TILE * (float)dz + tz;
                if (rot != 0 && a[k].acmd == 0x21u) {   /* (a flipped one's normal is flipped above) */
                    int nx = (int)s10f(a[k].aval), ny = (int)s10f(a[k].aval >> 10), nz = (int)s10f(a[k].aval >> 20);
                    int ux = nx, uz = nz;

                    if (rot == 1) {
                        ux = -nz;
                        uz = nx;
                    } else if (rot == 2) {
                        ux = -nx;
                        uz = -nz;
                    } else {
                        ux = nz;
                        uz = -nx;
                    }
                    a[k].aval = ((u32)ux & 0x3FFu) | ((u32)ny & 0x3FFu) << 10 | ((u32)uz & 0x3FFu) << 20;
                }
                a[k].s = uv_fold(a[k].s + ds);
                a[k].t = uv_fold(a[k].t + dt);
            }
            for (k = 1; k + 1u < n; k++) {
                /* (a flipped copy's corners go the other way round, so its faces still face out) */
                const BVtx *p1 = mirror ? &a[k + 1u] : &a[k], *p2 = mirror ? &a[k] : &a[k + 1u];

                if (is_sliver(&a[0], p1, p2)) {
                    continue;
                }
                if (tris_add(to, &a[0]) || tris_add(to, p1) || tris_add(to, p2)) {
                    return -1;
                }
            }
        }
    }
    return 0;
}

/* A part of another block than the one that gives the materials (v: the numbers of the recipe's `g`): each of its
 * shapes goes into the shape of `src` drawn with the same texture and as solid, else with the same texture; one with
 * no such shape is left out. */
static int copy_other(BTris *dst, const BSrc *src, const float *v)
{
    BSrc o;
    BTris *ot;
    int map[MAX_SHAPES], bad = 0;
    unsigned j, sh;

    if (src_open(&o, (unsigned)v[0], 0) != 0 || (ot = (BTris *)calloc(o.nshapes, sizeof *ot)) == NULL) {
        src_close(&o);
        return -1;
    }
    for (sh = 0; sh < o.nshapes && !bad; sh++) {
        const u8 *r = o.b + o.bmd + o.rec[sh];

        map[sh] = -1;
        for (j = 0; o.tex[sh][0] != '\0' && j < src->nshapes && wanted(o.tex[sh]); j++) {
            if (strcmp(o.tex[sh], src->tex[j]) == 0 && (map[sh] < 0 || o.alpha[sh] == src->alpha[j])) {
                map[sh] = (int)j;
                if (o.alpha[sh] == src->alpha[j]) {
                    break;
                }
            }
        }
        bad = decode_dl(r + rd32(r + 8), rd32(r + 12), o.scale, &ot[sh], NULL) != 0;
    }
    if (!bad) {
        bad = copy_part(dst, map, o.nshapes, ot, o.rep, (int)v[1], (int)v[2], (int)v[3], (int)v[4], (int)v[5],
                        (int)v[6], v[7], (int)v[8]) != 0;
    }
    for (sh = 0; sh < o.nshapes; sh++) {
        free(ot[sh].v);
    }
    free(ot);
    src_close(&o);
    return bad ? -1 : 0;
}

/* A shape's new display list: its state commands, then its triangles. */
static int encode_dl(BBuf *out, const BBuf *prefix, const BTris *t, float scale)
{
    GxPack g;
    u32 i = 0;
    unsigned k, last = 0xFFFFFFFFu;
    u32 lastval = 0, last_st = 0;

    memset(&g, 0, sizeof g);
    g.out = out;
    while (i + 4u <= prefix->n) {        /* (prefix: a command word, then its parameters) */
        unsigned c = rd32(prefix->p + i), np = gx_params(c);

        if (np > 2u) {
            /* (a matrix or a table: its own word, then all its parameters) */
            if (gx_flush(&g) != 0 || buf_u32(out, c) != 0 || buf_put(out, prefix->p + i + 4u, 4u * np) != 0) {
                return -1;
            }
        } else if (gx_cmd(&g, c, np, np > 0u ? rd32(prefix->p + i + 4u) : 0u,
                          np > 1u ? rd32(prefix->p + i + 8u) : 0u) != 0) {
            return -1;
        }
        i += 4u + 4u * np;
    }
    if (t->n >= 3u) {
        if (gx_cmd(&g, 0x40u, 1u, 0u, 0u) != 0) {
            return -1;
        }
        for (k = 0; k < t->n; k++) {
            const BVtx *v = &t->v[k];

            if (v->acmd != 0u && (v->acmd != last || v->aval != lastval)) {
                if (gx_cmd(&g, v->acmd, 1u, v->aval, 0u) != 0) {
                    return -1;
                }
                last = v->acmd;
                lastval = v->aval;
            }
            {
                u32 st = (u32)(unsigned short)(short)v->s | (u32)(unsigned short)(short)v->t << 16;
                long q[3];
                int j, exact = 1;

                /* the texture coordinate only when it changes */
                if ((k == 0u || st != last_st) && gx_cmd(&g, 0x22u, 1u, st, 0u) != 0) {
                    return -1;
                }
                last_st = st;
                /* VTX_10 (one word, 1/64 of a model unit) when the corner sits exactly on its grid, as most
                 * map corners do; VTX_16 (two words, 1/4096) otherwise: the same place either way */
                for (j = 0; j < 3; j++) {
                    float f = v->p[j] / scale * 64.0f;

                    q[j] = lroundf(f);
                    if (fabsf(f - (float)q[j]) > 1e-3f || q[j] < -512 || q[j] > 511) {
                        exact = 0;
                    }
                }
                if (exact) {
                    if (gx_cmd(&g, 0x24u, 1u, ((u32)q[0] & 0x3FFu) | ((u32)q[1] & 0x3FFu) << 10 |
                                              ((u32)q[2] & 0x3FFu) << 20, 0u) != 0) {
                        return -1;
                    }
                } else if (gx_cmd(&g, 0x23u, 2u, to_fx16(v->p[0] / scale) | to_fx16(v->p[1] / scale) << 16,
                                  to_fx16(v->p[2] / scale)) != 0) {
                    return -1;
                }
            }
        }
        if (gx_cmd(&g, 0x41u, 0u, 0u, 0u) != 0) {
            return -1;
        }
    }
    if (gx_flush(&g) != 0) {
        return -1;
    }
    if (out->n == 0u) {
        return buf_u32(out, 0u);        /* (a shape with nothing: one word of no commands) */
    }
    return 0;
}

/* The next whitespace-separated number of a recipe part. */
static int next_num(const char **s, float *v)
{
    char *end;

    while (**s == ' ' || **s == '\t') {
        (*s)++;
    }
    *v = strtof(*s, &end);
    if (end == *s) {
        return -1;
    }
    *s = end;
    return 0;
}

/* The next word of a recipe part (a texture's name, 16 characters at most). */
static int next_word(const char **s, char *out)
{
    size_t n = 0;

    while (**s == ' ' || **s == '\t') {
        (*s)++;
    }
    while ((*s)[n] != '\0' && (*s)[n] != ';' && (*s)[n] != ' ' && n < 17u) {
        n++;
    }
    if (n == 0u || n > 16u) {
        return -1;
    }
    memcpy(out, *s, n);
    out[n] = '\0';
    *s += n;
    return 0;
}

/* A corner of a patch's triangle: "X Y Z S T", and "CMD:WORD" (hex) after it when `attr`. */
static int next_corner(const char **s, BVtx *v, int attr)
{
    float f[5];
    int k;

    memset(v, 0, sizeof *v);
    for (k = 0; k < 5; k++) {
        if (next_num(s, &f[k]) != 0) {
            return -1;
        }
    }
    v->p[0] = f[0];
    v->p[1] = f[1];
    v->p[2] = f[2];
    v->s = (int)lroundf(f[3] * 16.0f);
    v->t = (int)lroundf(f[4] * 16.0f);
    if (attr) {
        char *end;

        v->acmd = (unsigned)strtoul(*s, &end, 16);
        if (end == *s || *end != ':' || (v->acmd != 0x20u && v->acmd != 0x21u)) {
            return -1;
        }
        *s = end + 1;
        v->aval = (u32)strtoul(*s, &end, 16);
        if (end == *s) {
            return -1;
        }
        *s = end;
    }
    return 0;
}

/* The same place and the same texture coordinates (a sixteenth of a map unit is the model's own step). */
static int same_corner(const BVtx *a, const BVtx *b)
{
    return fabsf(a->p[0] - b->p[0]) < 0.04f && fabsf(a->p[1] - b->p[1]) < 0.04f && fabsf(a->p[2] - b->p[2]) < 0.04f &&
           a->s == b->s && a->t == b->t;
}

/* The parts a patch copies onto its block ("g", "G"): their triangles, by the block's shapes. */
typedef struct {
    BTris *add;                         /* one a shape */
    BTris *own;                         /* the block's own, read for the first part copied from it */
} PatchCopy;

static int patch_copy(PatchCopy *pc, const BSrc *src, unsigned member, const float *v)
{
    int map[MAX_SHAPES];
    unsigned sh;

    if (pc->add == NULL && (pc->add = (BTris *)calloc(src->nshapes, sizeof *pc->add)) == NULL) {
        return -1;
    }
    if ((unsigned)v[0] != member) {
        return copy_other(pc->add, src, v);
    }
    if (pc->own == NULL) {
        if ((pc->own = (BTris *)calloc(src->nshapes, sizeof *pc->own)) == NULL) {
            return -1;
        }
        for (sh = 0; sh < src->nshapes; sh++) {
            const u8 *r = src->b + src->bmd + src->rec[sh];

            if (decode_dl(r + rd32(r + 8), rd32(r + 12), src->scale, &pc->own[sh], NULL) != 0) {
                return -1;
            }
        }
    }
    for (sh = 0; sh < src->nshapes; sh++) {
        map[sh] = wanted(src->tex[sh]) ? (int)sh : -1;
    }
    return copy_part(pc->add, map, src->nshapes, pc->own, src->rep, (int)v[1], (int)v[2], (int)v[3], (int)v[4],
                     (int)v[5], (int)v[6], v[7], (int)v[8]);
}

/* The model's box (x y z, width height depth, in map units) made to hold the copied triangles. */
static void patch_box(const PatchCopy *pc, const BSrc *src, float *box)
{
    unsigned sh, i;
    int k;

    for (sh = 0; pc->add != NULL && sh < src->nshapes; sh++) {
        for (i = 0; i < pc->add[sh].n; i++) {
            for (k = 0; k < 3; k++) {
                const float at = pc->add[sh].v[i].p[k], hi = fmaxf(box[k] + box[k + 3], at);

                box[k] = fminf(box[k], at);
                box[k + 3] = hi - box[k];
            }
        }
    }
}

static void patch_free(PatchCopy *pc, unsigned nshapes)
{
    unsigned sh;

    for (sh = 0; sh < nshapes; sh++) {
        if (pc->add != NULL) {
            free(pc->add[sh].v);
        }
        if (pc->own != NULL) {
            free(pc->own[sh].v);
        }
    }
    free(pc->add);
    free(pc->own);
}

/* A patch's part "n": texture `from` is `to` in the model at m, and its palette from_pl to_pl.  The game binds the
 * textures of a map by these names.  0, or -1 when the model has no such texture. */
static int rename_texture(u8 *m, const char *from, const char *to)
{
    const u32 mb = rd32(m + 8);
    int found = 0, pltt;

    for (pltt = 0; pltt < 2; pltt++) {
        char old[24], now[24];
        u32 rec, esize, names;
        unsigned n = dict_at(m + mb, rd16(m + mb + 2u * (u32)pltt), &rec, &esize, &names), i;

        snprintf(old, sizeof old, "%.17s%s", from, pltt ? "_pl" : "");
        snprintf(now, sizeof now, "%.17s%s", to, pltt ? "_pl" : "");
        if (strlen(old) > 16u || strlen(now) > 16u) {
            return -1;
        }
        for (i = 0; i < n; i++) {
            char *name = (char *)m + mb + names + 16u * i;

            if (strncmp(name, old, 16) == 0) {
                memset(name, 0, 16);
                memcpy(name, now, strlen(now));
                found |= 1 << pltt;
            }
        }
    }
    return found == 3 ? 0 : -1;
}

/* The 16 bytes of a placed object: model, place, turns. */
static void object_record(u8 *rec, const float *v)
{
    const u32 m = (u32)v[0];

    wr32(rec, (u32)(int)lroundf(v[1] * 4096.0f));
    wr32(rec + 4, (u32)(int)lroundf(v[2] * 4096.0f));
    wr32(rec + 8, (u32)(int)lroundf(v[3] * 4096.0f));
    wr16(rec + 12, (u32)v[4]);
    wr16(rec + 14, ((m & 0xFFu) << 8) | (m >> 8));
}

/*
 * A patch ("p SRC;..."): block SRC as the game has it, with triangles of its model taken out and put in.  Its
 * tiles and its placed objects stay as they are, so what can be walked on does not change.  A shape no part
 * names keeps its display list byte for byte.  A triangle to take out that the block does not hold stops the
 * patch (the block is not the one the patch was written for), and the cell keeps the game's block.
 */
static int build_patch(const char *s, u8 **out, u32 *out_size)
{
    const int scene = *s == 'P';
    BSrc src;
    BTris *tris = NULL;
    BBuf *prefix = NULL, file = { 0 }, objs = { 0 };
    u8 *state = NULL;                   /* a shape: 0 as it is, 1 read, 2 changed */
    float number = 0.0f, box[6];
    unsigned member;
    int rc = -1, box_set = 0;
    unsigned sh;
    PatchCopy copy = { NULL, NULL };
    char renames[RENAMES][2][18];
    unsigned nrenames = 0;

    memset(&src, 0, sizeof src);
    g_src_cx = g_src_cz = 0;
    g_only[0] = '\0';
    s++;
    if ((scene && next_word(&s, g_scene_arc) != 0) || next_num(&s, &number) != 0) {
        FAIL;
    }
    g_scene_member = (u32)number;
    member = scene ? SCENE : (unsigned)number;
    if (src_open(&src, member, 1) != 0) {
        FAIL;
    }
    tris = (BTris *)calloc(src.nshapes, sizeof *tris);
    prefix = (BBuf *)calloc(src.nshapes, sizeof *prefix);
    state = (u8 *)calloc(src.nshapes, 1);
    if (tris == NULL || prefix == NULL || state == NULL) {
        FAIL;
    }
    for (;;) {
        char op, tex[18];
        BVtx c[3];
        int k, done_part = 0;
        unsigned nth;                   /* the shapes with this texture to pass over ("TEX#1": the second) */

        while (*s == ' ' || *s == ';') {
            s++;
        }
        if (*s == '\0') {
            break;
        }
        op = *s++;
        nth = 0;
        if (op == 'B') {
            for (k = 0; k < 6; k++) {
                if (next_num(&s, &box[k]) != 0) {
                    FAIL;
                }
            }
            box_set = 1;
            continue;
        }
        if (op == 'o' && !scene) {
            float v[5] = { 0 };
            u8 rec[16];

            for (k = 0; k < 4; k++) {
                if (next_num(&s, &v[k]) != 0) {
                    FAIL;
                }
            }
            if (*s != ';' && *s != '\0') {
                next_num(&s, &v[4]);
            }
            object_record(rec, v);
            if (buf_put(&objs, rec, sizeof rec) != 0) {
                FAIL;
            }
            continue;
        }
        if (op == 'c' || op == 'g' || op == 'G') {
            const int need = op == 'c' ? 2 : 7;
            float v[9];

            for (k = 0; k < need; k++) {
                if (next_num(&s, &v[k]) != 0) {
                    FAIL;
                }
            }
            for (v[7] = v[8] = 0.0f; op != 'c' && k < 9 && *s != ';' && *s != '\0' && next_num(&s, &v[k]) == 0; k++) {
            }
            g_keep = op == 'G';
            if (op == 'c') {
                g_src_cx = (int)v[0];
                g_src_cz = (int)v[1];
            } else if (patch_copy(&copy, &src, member, v) != 0) {
                FAIL;
            }
            continue;
        }
        if (op == 'f') {
            size_t n = 0;

            while (*s == ' ') {
                s++;
            }
            while (s[n] != '\0' && s[n] != ';' && s[n] != ' ' && n < 17u) {
                n++;
            }
            memcpy(g_only, s, n);
            g_only[n] = '\0';
            s += n;
            continue;
        }
        if (op == 'n') {
            if (nrenames >= RENAMES || next_word(&s, renames[nrenames][0]) != 0 ||
                next_word(&s, renames[nrenames][1]) != 0) {
                FAIL;
            }
            nrenames++;
            continue;
        }
        if (op == 'd') {
            if (next_word(&s, tex) != 0) {
                FAIL;
            }
            for (sh = 0; sh < src.nshapes; sh++) {
                const u8 *r = src.b + src.bmd + src.rec[sh];

                if (strcmp(src.tex[sh], tex) != 0) {
                    continue;
                }
                if (state[sh] == 0u &&
                    decode_dl(r + rd32(r + 8), rd32(r + 12), src.scale, &tris[sh], &prefix[sh]) != 0) {
                    FAIL;
                }
                tris[sh].n = 0;
                state[sh] = 2;
                done_part = 1;
            }
            if (!done_part) {
                FAIL;
            }
            continue;
        }
        if ((op != 'x' && op != 't') || next_word(&s, tex) != 0) {
            FAIL;
        }
        {
            char *hash = strchr(tex, '#');

            if (hash != NULL) {
                nth = (unsigned)strtoul(hash + 1, NULL, 10);
                *hash = '\0';
            }
        }
        for (k = 0; k < 3; k++) {
            if (next_corner(&s, &c[k], op == 't') != 0) {
                FAIL;
            }
        }
        for (sh = 0; sh < src.nshapes && !done_part; sh++) {
            BTris *t = &tris[sh];
            unsigned n, rot;

            if (strcmp(src.tex[sh], tex) != 0) {
                continue;
            }
            if (nth > 0u) {
                nth--;
                continue;
            }
            if (state[sh] == 0u) {
                const u8 *r = src.b + src.bmd + src.rec[sh];

                if (decode_dl(r + rd32(r + 8), rd32(r + 12), src.scale, t, &prefix[sh]) != 0) {
                    FAIL;
                }
                state[sh] = 1;
            }
            if (op == 't') {
                if (tris_add(t, &c[0]) != 0 || tris_add(t, &c[1]) != 0 || tris_add(t, &c[2]) != 0) {
                    FAIL;
                }
                state[sh] = 2;
                done_part = 1;
                break;
            }
            for (n = 0; n + 3u <= t->n && !done_part; n += 3u) {
                for (rot = 0; rot < 3u; rot++) {
                    if (same_corner(&c[0], &t->v[n + rot]) && same_corner(&c[1], &t->v[n + (rot + 1u) % 3u]) &&
                        same_corner(&c[2], &t->v[n + (rot + 2u) % 3u])) {
                        memmove(&t->v[n], &t->v[n + 3u], (t->n - n - 3u) * sizeof t->v[0]);
                        t->n -= 3u;
                        state[sh] = 2;
                        done_part = 1;
                        break;
                    }
                }
            }
        }
        if (!done_part) {
            FAIL;                       /* (no shape with that texture, or it does not hold the triangle) */
        }
    }
    {
        const u8 *bmd = src.b + src.bmd;
        const u32 nsec = src.nsec, hdr = 4u + 4u * (nsec + 1u), bmd_at = hdr;
        u32 first = 0xFFFFFFFFu, rest_at, i;
        u8 h[4u + 4u * 8u];

        for (sh = 0; sh < src.nshapes; sh++) {
            const u8 *r = bmd + src.rec[sh];
            u32 at = src.rec[sh] + rd32(r + 8);

            first = at < first ? at : first;
        }
        if (first == 0xFFFFFFFFu || first > src.sec[1] - src.sec[0]) {
            FAIL;
        }
        memset(h, 0, sizeof h);
        if (buf_put(&file, h, hdr) != 0 || buf_put(&file, bmd, first) != 0) {
            FAIL;
        }
        for (sh = 0; sh <= src.nshapes; sh++) {     /* (the last turn: only the padding after the last list) */
            const u8 *r = bmd + src.rec[sh < src.nshapes ? sh : 0u];
            BBuf dl = { 0 };
            u32 here, size;

            while (file.n & 3u) {
                u8 z = 0;

                if (buf_put(&file, &z, 1) != 0) {
                    FAIL;
                }
            }
            if (sh == src.nshapes) {
                break;
            }
            here = file.n - bmd_at;
            if (state[sh] == 2u) {
                if (encode_dl(&dl, &prefix[sh], &tris[sh], src.scale) != 0 || buf_put(&file, dl.p, dl.n) != 0) {
                    free(dl.p);
                    FAIL;
                }
                size = dl.n;
                free(dl.p);
            } else {
                size = rd32(r + 12);
                if (src.bmd + src.rec[sh] + rd32(r + 8) + size > src.size ||
                    buf_put(&file, r + rd32(r + 8), size) != 0) {
                    FAIL;
                }
            }
            if (copy.add != NULL && copy.add[sh].n != 0u) {
                const BBuf none = { 0 };
                BBuf more = { 0 };

                if ((size & 3u) != 0u || encode_dl(&more, &none, &copy.add[sh], src.scale) != 0 ||
                    buf_put(&file, more.p, more.n) != 0) {
                    free(more.p);
                    FAIL;
                }
                size += more.n;
                free(more.p);
            }
            wr32(file.p + bmd_at + src.rec[sh] + 8, here - src.rec[sh]);
            wr32(file.p + bmd_at + src.rec[sh] + 12, size);
        }
        {
            u8 *m = file.p + bmd_at;
            u32 end = file.n - bmd_at, mdl = rd32(m + 0x10);
            unsigned q;

            for (q = 0; q < nrenames; q++) {
                if (rename_texture(m + src.model, renames[q][0], renames[q][1]) != 0) {
                    FAIL;
                }
            }

            wr32(m + 8, end);                           /* the BMD0's size */
            wr32(m + mdl + 4, end - mdl);               /* the MDL0's */
            wr32(m + src.model, end - src.model);       /* the model's */
            wr32(m + src.model + 16, end - src.model);  /* its (empty) inverse bind matrices: at its end */
            if (copy.add != NULL) {
                const float bs = (float)(int)rd32(m + src.model + 0x38) / 4096.0f;
                int k;

                for (k = 0; k < 6 && !box_set; k++) {
                    box[k] = s16f(rd16(m + src.model + 0x2C + 2 * k)) / 4096.0f * bs;
                }
                patch_box(&copy, &src, box);
                box_set = 1;
            }
            if (box_set) {
                /* the model's box (the game draws a block only when its box is in view): x y z, then its
                 * width, height and depth, in steps of the box's own scale (0x38, and one over it at 0x3C).  A box
                 * that has grown past what 16 bits hold gets a larger scale: cut short, it would miss the view
                 * where the block is still in sight. */
                float bs = (float)(int)rd32(m + src.model + 0x38) / 4096.0f;
                int k;

                for (k = 0; k < 6 && bs > 0.0f; k++) {
                    while (fabsf(box[k]) / bs * 4096.0f > 32767.0f) {
                        bs *= 2.0f;
                        wr32(m + src.model + 0x38, (u32)lroundf(bs * 4096.0f));
                        wr32(m + src.model + 0x3C, (u32)lroundf(4096.0f / bs));
                    }
                }
                for (k = 0; k < 6 && bs > 0.0f; k++) {
                    wr16(m + src.model + 0x2C + 2 * k, to_fx16(box[k] / bs));
                }
            }
        }
        /* what follows the model (the tile planes, the placed objects), as it is, and the added objects at the end */
        rest_at = file.n;
        if (buf_put(&file, src.b + src.sec[1], src.sec[nsec] - src.sec[1]) != 0) {
            FAIL;
        }
        if (objs.n > 0u) {
            const u32 at = src.sec[nsec - 1u], cnt = rd32(src.b + at);

            file.n = rest_at + (at - src.sec[1]) + 4u + 16u * cnt;
            wr32(file.p + rest_at + (at - src.sec[1]), cnt + objs.n / 16u);
            if (buf_put(&file, objs.p, objs.n) != 0) {
                FAIL;
            }
        }
        file.p[0] = src.b[0];
        file.p[1] = src.b[1];
        wr16(file.p + 2, nsec);
        wr32(file.p + 4, bmd_at);
        for (i = 1; i <= nsec; i++) {
            wr32(file.p + 4u + 4u * i, i == nsec ? file.n : rest_at + (src.sec[i] - src.sec[1]));
        }
    }
    *out = file.p;
    *out_size = file.n;
    file.p = NULL;
    if (scene) {
        scene_file(*out, out_size);
    }
    rc = 0;
done:
    for (sh = 0; sh < src.nshapes; sh++) {
        if (tris != NULL) {
            free(tris[sh].v);
        }
        if (prefix != NULL) {
            free(prefix[sh].p);
        }
    }
    free(tris);
    free(prefix);
    free(state);
    patch_free(&copy, src.nshapes);
    free(objs.p);
    free(file.p);
    src_close(&src);
    return rc;
}

/*
 * Build the block a recipe describes.  0 and the new member's bytes in *out (the caller frees them), or -1.
 */
int eidos_map_blocks_build(const char *recipe, u8 **out, u32 *out_size)
{
    BSrc src;
    BTris *srctris = NULL, *dst = NULL;
    BBuf *prefix = NULL, file = { 0 }, objs = { 0 };
    const char *s = recipe;
    int src_id = -1, rc = -1;
    unsigned sh, nobj = 0;
    u32 i;

    *out = NULL;
    *out_size = 0;
    while (*s == ' ' || *s == ';') {
        s++;
    }
    if (*s == 'p' || *s == 'P') {
        return build_patch(s, out, out_size);
    }
    memset(&src, 0, sizeof src);
    g_src_cx = g_src_cz = 0;
    g_only[0] = '\0';
    if (buf_u32(&objs, 0u) != 0) {
        return -1;
    }
    while (*s != '\0') {
        char op;
        float v[10];
        int k, need;

        while (*s == ' ' || *s == ';') {
            s++;
        }
        if (*s == '\0') {
            break;
        }
        op = *s++;
        if (op == 'f') {
            /* "f TEX": the parts after it copy only the shapes drawn with texture TEX; "f !TEX": all but those;
             * "f" alone: all again */
            size_t n = 0;

            while (*s == ' ') {
                s++;
            }
            while (s[n] != '\0' && s[n] != ';' && s[n] != ' ' && n < 17u) {
                n++;
            }
            memcpy(g_only, s, n);
            g_only[n] = '\0';
            s += n;
            continue;
        }
        /* 'G': a 'g' whose tiles keep their texture exactly as the source shows it (a shadow, a picture that
         * does not repeat) */
        g_keep = op == 'G';
        if (op == 'G') {
            op = 'g';
        }
        need = op == 'g' ? 7 : op == 'o' ? 4 : op == 'O' ? 4 : op == 'c' ? 2 : -1;
        if (need < 0) {
            FAIL;
        }
        for (k = 0; k < need; k++) {
            if (next_num(&s, &v[k]) != 0) {
                FAIL;
            }
        }
        v[need] = 0.0f;
        v[need + 1] = 0.0f;
        for (k = need; k < need + 2; k++) {     /* (the optional ones: g's DY and ROT, o's TURNS) */
            while (*s == ' ') {
                s++;
            }
            if (*s == ';' || *s == '\0' || next_num(&s, &v[k]) != 0) {
                break;
            }
        }
        if (op == 'c') {
            g_src_cx = (int)v[0];
            g_src_cz = (int)v[1];
            continue;
        }
        if (op == 'g') {
            if (src_id < 0) {
                src_id = (int)v[0];
                if (src_open(&src, (unsigned)src_id, 0) != 0) {
                    FAIL;
                }
                srctris = (BTris *)calloc(src.nshapes, sizeof *srctris);
                dst = (BTris *)calloc(src.nshapes, sizeof *dst);
                prefix = (BBuf *)calloc(src.nshapes, sizeof *prefix);
                if (srctris == NULL || dst == NULL || prefix == NULL) {
                    FAIL;
                }
                for (sh = 0; sh < src.nshapes; sh++) {
                    const u8 *r = src.b + src.bmd + src.rec[sh];

                    if (decode_dl(r + rd32(r + 8), rd32(r + 12), src.scale, &srctris[sh], &prefix[sh]) != 0) {
                        FAIL;
                    }
                }
            }
            if ((int)v[0] == src_id) {
                int map[MAX_SHAPES];

                for (sh = 0; sh < src.nshapes; sh++) {
                    map[sh] = wanted(src.tex[sh]) ? (int)sh : -1;
                }
                if (copy_part(dst, map, src.nshapes, srctris, src.rep, (int)v[1], (int)v[2], (int)v[3], (int)v[4],
                              (int)v[5], (int)v[6], v[7], (int)v[8]) != 0) {
                    FAIL;
                }
            } else {
                if (copy_other(dst, &src, v) != 0) {
                    FAIL;
                }
            }
        } else {
            u8 rec[16];

            if (op == 'o') {
                object_record(rec, v);
            } else {
                BSrc o;
                u32 at, cnt;

                if (src_open(&o, (unsigned)v[0], 0) != 0) {
                    src_close(&o);
                    FAIL;
                }
                at = o.sec[o.nsec - 1u];
                cnt = rd32(o.b + at);
                if ((u32)v[1] >= cnt) {
                    src_close(&o);
                    FAIL;
                }
                memcpy(rec, o.b + at + 4u + 16u * (u32)v[1], 16);
                wr32(rec, rd32(rec) + (u32)(int)lroundf(v[2] * TILE * 4096.0f));
                wr32(rec + 8, rd32(rec + 8) + (u32)(int)lroundf(v[3] * TILE * 4096.0f));
                src_close(&o);
            }
            if (buf_put(&objs, rec, 16) != 0) {
                FAIL;
            }
            nobj++;
        }
    }
    if (src_id < 0) {
        FAIL;                      /* (a block needs ground) */
    }
    wr32(objs.p, nobj);
    {
        const u8 *bmd = src.b + src.bmd;
        u32 first = 0xFFFFFFFFu, nsec = src.nsec, hdr = 4u + 4u * (nsec + 1u), bmd_at, planes_at, objs_at;
        u8 h[4u + 4u * 8u];             /* (src_open allows up to 6 sections: 4 + 4 * 7 bytes) */

        for (sh = 0; sh < src.nshapes; sh++) {
            const u8 *r = bmd + src.rec[sh];
            u32 at = src.rec[sh] + rd32(r + 8);

            first = at < first ? at : first;
        }
        if (first == 0xFFFFFFFFu || first > src.sec[1] - src.sec[0]) {
            FAIL;
        }
        memset(h, 0, sizeof h);
        if (buf_put(&file, h, hdr) != 0 || buf_put(&file, bmd, first) != 0) {
            FAIL;
        }
        bmd_at = hdr;
        for (sh = 0; sh < src.nshapes; sh++) {
            BBuf dl = { 0 };
            u32 here;

            while (file.n & 3u) {
                u8 z = 0;

                if (buf_put(&file, &z, 1) != 0) {
                    FAIL;
                }
            }
            here = file.n - bmd_at;
            if (encode_dl(&dl, &prefix[sh], &dst[sh], src.scale) != 0 || buf_put(&file, dl.p, dl.n) != 0) {
                free(dl.p);
                FAIL;
            }
            wr32(file.p + bmd_at + src.rec[sh] + 8, here - src.rec[sh]);
            wr32(file.p + bmd_at + src.rec[sh] + 12, dl.n);
            free(dl.p);
        }
        while (file.n & 3u) {
            u8 z = 0;

            if (buf_put(&file, &z, 1) != 0) {
                FAIL;
            }
        }
        {
            u8 *m = file.p + bmd_at;
            u32 end = file.n - bmd_at, mdl = rd32(m + 0x10);

            wr32(m + 8, end);                           /* the BMD0's size */
            wr32(m + mdl + 4, end - mdl);               /* the MDL0's */
            wr32(m + src.model, end - src.model);       /* the model's */
            wr32(m + src.model + 16, end - src.model);  /* its (empty) inverse bind matrices: at its end */
        }
        /* the tile planes, every tile blocked */
        planes_at = file.n;
        if (buf_put(&file, src.b + src.sec[1], src.sec[src.nsec - 1u] - src.sec[1]) != 0) {
            FAIL;
        }
        {
            u32 pl;

            for (pl = 1; pl + 1u < src.nsec; pl++) {
                u8 *p = file.p + planes_at + (src.sec[pl] - src.sec[1]);
                u32 t;

                for (t = 0; t < 32u * 32u; t++) {
                    u8 *a = p + 4u + 8u * t + 4u;

                    wr32(a, rd32(a) | 0x10000u);
                }
            }
        }
        objs_at = file.n;
        if (buf_put(&file, objs.p, objs.n) != 0) {
            FAIL;
        }
        /* the header: as many plane sections as the source */
        file.p[0] = src.b[0];           /* (the source's kind: "WB" or "GC") */
        file.p[1] = src.b[1];
        wr16(file.p + 2, nsec);
        wr32(file.p + 4, bmd_at);
        for (i = 1; i + 1u < nsec; i++) {
            wr32(file.p + 4u + 4u * i, planes_at + (src.sec[i] - src.sec[1]));
        }
        wr32(file.p + 4u + 4u * (nsec - 1u), objs_at);
        wr32(file.p + 4u + 4u * nsec, file.n);
    }
    *out = file.p;
    *out_size = file.n;
    file.p = NULL;
    rc = 0;
done:
    if (srctris != NULL || dst != NULL || prefix != NULL) {
        for (sh = 0; sh < src.nshapes; sh++) {
            if (srctris != NULL) {
                free(srctris[sh].v);
            }
            if (dst != NULL) {
                free(dst[sh].v);
            }
            if (prefix != NULL) {
                free(prefix[sh].p);
            }
        }
    }
    free(srctris);
    free(dst);
    free(prefix);
    free(file.p);
    free(objs.p);
    src_close(&src);
    return rc;
}
