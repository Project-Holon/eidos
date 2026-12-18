/*
 * engine/world/bmap_data.c -- the overworld map as a lit, textured mesh in
 * world space (engine/world/bmap.h).
 *
 * The data path, from the game's own files:
 *
 *   zone header  a/0/1/2 member 0, 48 bytes per zone: u16 areaId at +2,
 *                u16 matrixId at +4
 *   matrix       a/0/0/9 member matrixId: u16 mode at 0, width at 4, height
 *                at 6, u32 chunk id per cell at +8 (0xFFFFFFFF = empty);
 *                mode 1 adds a u32 zone id per cell after the chunk ids
 *   area record  a/0/1/3 flat file, 10 bytes each, index areaId + season
 *                for 2 <= areaId < 0xD2: u16 modelSetId, u16 texSetId,
 *                u8 itaAnime, u8 itpAnime, u8 indoor, u8 lightType
 *   ground       a/0/0/8 member = chunk id: BMD0 at the u32 offset at +4,
 *                placed objects in the last section (u32 count, then 16
 *                bytes each: fx32 x, y, -z, u16 turns, u16 model id with
 *                its bytes swapped); textures: a/0/1/4 member texSetId
 *   buildings    a/2/3/0 (outdoor) or a/2/2/9 (indoor), member m from the
 *                area id; textures in a/1/7/7 or a/1/7/6, same member
 *   light        a/0/6/1 member lightType: 0x34-byte keyframes, the first
 *                whose time lies after "now" (FIELD_LIGHT_Create)
 *   sub-model    a building's definition holds at +4 a building id (0xFFFF: none) and at +6, +8, +10 its
 *                place from the building's (s16 x, y, z): the house's door, which the field adds beside every
 *                copy of the building (FIELD_BUILDMODEL_RegisterObjects, FIELD_BUILDMODEL_GetPlacementPosition)
 *   animations   a building's definition (the member's first table) holds
 *                its animations at +0x10: u8 kind, then four s32 offsets
 *                from there (-1: none).  Kind 1 plays every one, looping
 *                (FIELD_BUILDMODEL_InitAnimSetAll); a BTA0 among them moves
 *                its materials' texture coordinates (BmapUvAnim)
 *
 * The BMD0 reader is its own (engine/g3d/nsbmd.c guesses materials and
 * palettes; this one reads the material, texture pairing and palette
 * pairing records the model holds).  A chunk model is centred on its cell.
 * A tile is 16 map units, a cell 32 tiles.
 *
 * Lighting is baked: vertex colour = material emission + sum over the
 * lights its polygon attribute enables of ambient * light + diffuse * light
 * * max(0, -(direction . normal)).  Billboard shapes (trees, grass) are
 * built facing +z and get their own draw with the pivot, so the placer can
 * turn them to the camera.
 */

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#ifdef _WIN32
#include <direct.h>
#endif

#include "bmap.h"
#include "bmap_grass.h"
#include "bmap_gimmick.h"
#include "bmap_remade.h"
#include "remade_stamp.h"     /* (made by the build: cmake/remade_stamp.cmake) */
#include "port.h"
#include "types.h"

#define TILE        16.0f
#define CELL_UNITS  512.0f
#define REACH       2560.0f  /* cells within this distance of the player load */
#define NEAR_REACH  640.0f   /* cells beyond this are far (BmapDraw.far, no ground index) */
#define MAX_STEP    64.0f    /* ground higher than this above the lowest is a roof */
#define NO_CHUNK    0xFFFFFFFFu
#define AREA_RECORDS 282

/* ------------------------------------------------------------------ */
/* Bytes                                                               */
/* ------------------------------------------------------------------ */

typedef struct { const u8 *p; size_t n; } Buf;

static u32 rd16(Buf b, size_t at)
{
    return at + 2u <= b.n ? (u32)b.p[at] | ((u32)b.p[at + 1] << 8) : 0u;
}

static u32 rd32(Buf b, size_t at)
{
    return at + 4u <= b.n ? (u32)b.p[at] | ((u32)b.p[at + 1] << 8) |
                            ((u32)b.p[at + 2] << 16) | ((u32)b.p[at + 3] << 24)
                          : 0u;
}

static int rds16(Buf b, size_t at) { return (int)(short)rd16(b, at); }
static int rds32(Buf b, size_t at) { return (int)rd32(b, at); }

static Buf sub(Buf b, size_t off)
{
    Buf r;

    r.p = off <= b.n ? b.p + off : b.p + b.n;
    r.n = off <= b.n ? b.n - off : 0u;
    return r;
}

static void *grow(void *p, size_t *cap, size_t n, size_t esz)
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

static Aff aff_identity(void)
{
    Aff a;

    memset(&a, 0, sizeof a);
    a.r[0][0] = a.r[1][1] = a.r[2][2] = 1.0f;
    return a;
}

static void aff_apply(const Aff *a, const float v[3], float o[3])
{
    int k;

    for (k = 0; k < 3; k++) {
        o[k] = a->t[k] + v[0] * a->r[0][k] + v[1] * a->r[1][k] + v[2] * a->r[2][k];
    }
}

/* `a` first, then `b`. */
static Aff aff_then(const Aff *a, const Aff *b)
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

static Aff aff_yaw(float turns, const float t[3])
{
    float s = sinf(turns * 6.2831853f), c = cosf(turns * 6.2831853f);
    Aff a = aff_identity();

    a.r[0][0] = c;  a.r[0][2] = -s;
    a.r[2][0] = s;  a.r[2][2] = c;
    memcpy(a.t, t, sizeof a.t);
    return a;
}

/* ------------------------------------------------------------------ */
/* G3D containers and dictionaries                                     */
/* ------------------------------------------------------------------ */

static int container_block(Buf d, const char *magic, Buf *out)
{
    u32 count = rd16(d, 0x0E), i;

    for (i = 0; i < count; i++) {
        u32 off = rd32(d, 0x10u + i * 4u), size;
        Buf b = sub(d, off);

        if (b.n >= 8u && memcmp(b.p, magic, 4) == 0) {
            size = rd32(b, 4);
            out->p = b.p;
            out->n = (size == 0u || size > b.n) ? b.n : size;
            return 0;
        }
    }
    return -1;
}

typedef struct {
    Buf b;
    size_t base;
    unsigned count;
    size_t entry, rec, names;
} Dict;

static int dict_parse(Buf b, size_t off, Dict *d)
{
    unsigned count;
    size_t size, subh;

    if (off + 8u > b.n || b.p[off] != 0) {
        return -1;
    }
    count = b.p[off + 1];
    size = rd16(b, off + 2);
    if (rd16(b, off + 4) != 8u || rd16(b, off + 6) != 8u + (count + 1u) * 4u ||
        size < count * 16u) {
        return -1;
    }
    subh = off + 8u + (count + 1u) * 4u;
    d->b = b;
    d->base = off;
    d->count = count;
    d->entry = rd16(b, subh);
    d->rec = subh + 4u;
    d->names = off + size - count * 16u;
    if (d->rec + count * d->entry > b.n || d->names + count * 16u > b.n) {
        return -1;
    }
    return 0;
}

static u32 dict_off(const Dict *d, unsigned i)
{
    return d->entry >= 4u ? rd32(d->b, d->rec + i * d->entry) : 0u;
}

static void dict_name(const Dict *d, unsigned i, char out[17])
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

static const int k_fmt_colors[8] = { 256, 32, 4, 16, 256, 256, 8, 256 };

static size_t fmt_bytes(int fmt, int w, int h)
{
    size_t n = (size_t)w * (size_t)h;

    switch (fmt) {
    case 2: return n / 4u;
    case 3: return n / 2u;
    case 1: case 4: case 6: return n;
    case 7: return n * 2u;
    default: return 0u;
    }
}

static void pal_color(Buf pal, unsigned i, u8 o[3])
{
    if (i * 2u + 2u <= pal.n) {
        u32 c = rd16(pal, i * 2u);

        o[0] = (u8)((c & 31u) * 255u / 31u);
        o[1] = (u8)(((c >> 5) & 31u) * 255u / 31u);
        o[2] = (u8)(((c >> 10) & 31u) * 255u / 31u);
    } else {
        o[0] = 255; o[1] = 0; o[2] = 255;
    }
}

static unsigned max_index(int fmt, int w, int h, Buf tx)
{
    size_t n = (size_t)w * (size_t)h, i;
    unsigned m = 0u, v;

    for (i = 0; i < n; i++) {
        switch (fmt) {
        case 2: v = (tx.p[i / 4u] >> ((i % 4u) * 2u)) & 3u; break;
        case 3: v = (tx.p[i / 2u] >> ((i % 2u) * 4u)) & 15u; break;
        case 4: v = tx.p[i]; break;
        case 1: v = tx.p[i] & 0x1Fu; break;
        case 6: v = tx.p[i] & 7u; break;
        default: v = 0u; break;
        }
        if (v > m) {
            m = v;
        }
    }
    return m;
}

/* Finds texture `name` in a BTX0/BMD0 file, decodes it with palette
 * `palname` (the model's pairing), else `<name>_pl`, else the palette that
 * covers every index it uses. */
static int decode_block(Buf blk, const char *name, const char *palname, Image *img)
{
    Dict td, pd;
    u32 tex_off = rd32(blk, 0x14), pal_off = rd32(blk, 0x24);
    unsigned i, ti = 0xFFFFu, pi = 0xFFFFu;
    char nm[17], want[40];
    size_t rec;
    u32 params, off;
    int w, h, fmt, c0, need;
    Buf tx, pal;
    size_t px, npx;

    if (tex_off > pal_off || pal_off > blk.n || dict_parse(blk, 0x3C, &td) != 0) {
        return -1;
    }
    if (dict_parse(blk, 0x3C + rd16(blk, 0x3C + 2), &pd) != 0 || td.entry != 8u) {
        return -1;
    }
    for (i = 0; i < td.count; i++) {
        dict_name(&td, i, nm);
        if (strcmp(nm, name) == 0) {
            ti = i;
            break;
        }
    }
    if (ti == 0xFFFFu) {
        return 1;                               /* not in this block */
    }
    rec = td.rec + ti * 8u;
    off = rd16(blk, rec) * 8u;
    params = rd16(blk, rec + 2);
    w = 8 << ((params >> 4) & 7u);
    h = 8 << ((params >> 7) & 7u);
    fmt = (int)((params >> 10) & 7u);
    c0 = (int)((params >> 13) & 1u);
    npx = (size_t)w * (size_t)h;
    if (fmt == 0 || fmt == 5) {
        return -1;                              /* none, and 4x4 (unused here) */
    }
    tx = sub(blk, tex_off + off);
    if (tx.n < fmt_bytes(fmt, w, h) || tex_off + off + fmt_bytes(fmt, w, h) > pal_off) {
        return -1;
    }
    memset(&pal, 0, sizeof pal);
    if (fmt != 7) {
        need = k_fmt_colors[fmt] * 2;
        if (palname != NULL && palname[0]) {
            for (i = 0; i < pd.count && pi == 0xFFFFu; i++) {
                dict_name(&pd, i, nm);
                if (strcmp(nm, palname) == 0) {
                    pi = i;
                }
            }
        }
        if (pi == 0xFFFFu) {
            snprintf(want, sizeof want, "%s_pl", name);
            for (i = 0; i < pd.count && pi == 0xFFFFu; i++) {
                dict_name(&pd, i, nm);
                if (strcmp(nm, want) == 0) {
                    pi = i;
                }
            }
        }
        if (pi == 0xFFFFu) {
            unsigned used = max_index(fmt, w, h, tx), best = 0xFFFFu;
            int bestd = 0x7FFFFFFF;

            for (i = 0; i < pd.count; i++) {
                size_t po = pal_off + rd16(blk, pd.rec + i * 4u) * 8u;
                size_t avail = po < blk.n ? blk.n - po : 0u;
                int cols = (int)((avail < (size_t)need ? avail : (size_t)need) / 2u);
                int dd = abs(cols - k_fmt_colors[fmt]);

                if ((unsigned)cols > used && dd < bestd) {
                    bestd = dd;
                    best = i;
                }
            }
            pi = best != 0xFFFFu ? best : 0u;
        }
        if (pd.count > 0u) {
            pal = sub(blk, pal_off + rd16(blk, pd.rec + pi * 4u) * 8u);
            if (pal.n > (size_t)need) {
                pal.n = (size_t)need;
            }
        }
    }
    img->w = w;
    img->h = h;
    img->rgba = (u8 *)malloc(npx * 4u);
    if (img->rgba == NULL) {
        return -1;
    }
    for (px = 0; px < npx; px++) {
        u8 c[3] = { 0, 0, 0 }, a = 255;
        unsigned idx;

        switch (fmt) {
        case 7: {
            u32 v = rd16(tx, px * 2u);

            c[0] = (u8)((v & 31u) * 255u / 31u);
            c[1] = (u8)(((v >> 5) & 31u) * 255u / 31u);
            c[2] = (u8)(((v >> 10) & 31u) * 255u / 31u);
            a = (v & 0x8000u) ? 255 : 0;
            break;
        }
        case 1:
            idx = tx.p[px] & 0x1Fu;
            a = (u8)((tx.p[px] >> 5) * 255u / 7u);
            pal_color(pal, idx, c);
            break;
        case 6:
            idx = tx.p[px] & 7u;
            a = (u8)((tx.p[px] >> 3) * 255u / 31u);
            pal_color(pal, idx, c);
            break;
        default: {
            unsigned bits = fmt == 2 ? 2u : fmt == 3 ? 4u : 8u, per = 8u / bits;

            idx = (tx.p[px / per] >> ((px % per) * bits)) & ((1u << bits) - 1u);
            a = (c0 && idx == 0u) ? 0 : 255;
            pal_color(pal, idx, c);
            break;
        }
        }
        img->rgba[px * 4u] = c[0];
        img->rgba[px * 4u + 1u] = c[1];
        img->rgba[px * 4u + 2u] = c[2];
        img->rgba[px * 4u + 3u] = a;
        if (a == 0) {
            img->cutout = 1;
        } else if (a != 255) {
            img->partial = 1;
        }
    }
    return 0;
}

/* Every TEX0 block in a file (a BTX0 or BMD0 container, possibly embedded). */
static int decode_in(Buf data, const char *name, const char *palname, Image *img)
{
    size_t at = 0;

    while (at + 16u <= data.n) {
        if ((memcmp(data.p + at, "BTX0", 4) == 0 || memcmp(data.p + at, "BMD0", 4) == 0) &&
            rd16(data, at + 4) == 0xFEFFu) {
            Buf blk, c = sub(data, at);
            u32 size = rd32(data, at + 8);

            if (container_block(c, "TEX0", &blk) == 0) {
                int r = decode_block(blk, name, palname, img);

                if (r <= 0) {
                    return r;
                }
            }
            at += size > 16u ? size : 16u;
            continue;
        }
        at += 4u;
    }
    return -1;
}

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
    NodeSrt *srt;           /* per node, for model_pose */
    int *parent;            /* per node, -1: none       */
    unsigned nnodes;
    Mat *mats;
    unsigned nmats;
    Shape *shapes;
    unsigned nshapes;
    DrawCmd *draws;
    unsigned ndraws;
} Model;

static void model_free(Model *md)
{
    free(md->world);
    free(md->srt);
    free(md->parent);
    free(md->mats);
    free(md->shapes);
    free(md->draws);
    memset(md, 0, sizeof *md);
}

static void rgb555(u32 c, float o[3])
{
    o[0] = (float)(c & 31u) / 31.0f;
    o[1] = (float)((c >> 5) & 31u) / 31.0f;
    o[2] = (float)((c >> 10) & 31u) / 31.0f;
}

static int parse_nodes(Model *md)
{
    Buf m = md->m;
    Dict d;
    unsigned i;
    Aff *local;
    int *parent;

    if (dict_parse(m, 0x40, &d) != 0) {
        return -1;
    }
    md->nnodes = d.count;
    md->world = (Aff *)calloc(d.count ? d.count : 1u, sizeof(Aff));
    local = (Aff *)calloc(d.count ? d.count : 1u, sizeof(Aff));
    parent = (int *)malloc((d.count ? d.count : 1u) * sizeof(int));
    md->srt = (NodeSrt *)calloc(d.count ? d.count : 1u, sizeof(NodeSrt));
    if (md->world == NULL || md->srt == NULL || local == NULL || parent == NULL) {
        free(local);
        free(parent);
        return -1;
    }
    for (i = 0; i < d.count; i++) {
        size_t a = d.base + dict_off(&d, i), o;
        u32 flags = rd16(m, a);
        int first = rds16(m, a + 2), k;
        float t[3] = { 0, 0, 0 }, sc[3] = { 1, 1, 1 };
        Aff r = aff_identity();

        o = a + 4u;
        if ((flags & 1u) == 0u) {
            for (k = 0; k < 3; k++) {
                t[k] = (float)rds32(m, o + (size_t)k * 4u) / 4096.0f;
            }
            o += 12u;
        }
        if ((flags & 2u) == 0u) {
            float e[9] = { 0 };

            if ((flags & 8u) == 0u) {
                e[0] = (float)first / 4096.0f;
                for (k = 1; k < 9; k++) {
                    e[k] = (float)rds16(m, o + (size_t)(k - 1) * 2u) / 4096.0f;
                }
                o += 16u;
            } else {
                unsigned pivot = (flags >> 4) & 15u;
                float av = (float)rds16(m, o) / 4096.0f;
                float bv = (float)rds16(m, o + 2u) / 4096.0f;

                if (pivot < 9u) {
                    unsigned pr = pivot / 3u, pc = pivot % 3u, n = 0u, q;
                    float vals[4], cv = (flags & 0x200u) ? -bv : bv;
                    float dv = (flags & 0x400u) ? -av : av;

                    vals[0] = av; vals[1] = bv; vals[2] = cv; vals[3] = dv;
                    e[pivot] = (flags & 0x100u) ? -1.0f : 1.0f;
                    for (q = 0; q < 9u; q++) {
                        if (q / 3u != pr && q % 3u != pc) {
                            e[q] = vals[n++];
                        }
                    }
                }
                o += 4u;
            }
            for (k = 0; k < 9; k++) {
                r.r[k / 3][k % 3] = e[k];
            }
        }
        if ((flags & 4u) == 0u) {
            for (k = 0; k < 3; k++) {
                sc[k] = (float)rds32(m, o + (size_t)k * 4u) / 4096.0f;
            }
        }
        memcpy(md->srt[i].t, t, sizeof t);
        memcpy(md->srt[i].sc, sc, sizeof sc);
        for (k = 0; k < 9; k++) {
            md->srt[i].rot[k] = r.r[k / 3][k % 3];
        }
        for (k = 0; k < 3; k++) {
            int j;

            for (j = 0; j < 3; j++) {
                r.r[k][j] *= sc[k];
            }
        }
        memcpy(r.t, t, sizeof t);
        local[i] = r;
        parent[i] = -1;
    }
    /* the render commands name the parents and the draws */
    for (i = 0; i < d.count; i++) {
        md->world[i] = local[i];
    }
    free(local);
    {
        Buf mm = md->m;
        size_t at = rd32(mm, 0x04);
        int node = 0, material = 0, visible = 1, bb = 0;
        unsigned cap = 0, guard = 0;

        md->draws = NULL;
        md->ndraws = 0;
        while (at < mm.n && guard++ < 100000u) {
            u32 cmd = mm.p[at], op = cmd & 0x1Fu;
            size_t len;

            if (op == 0x01u) {
                break;
            }
            switch (op) {
            case 0x00: case 0x0B: len = 0; break;
            case 0x02:
                node = mm.p[at + 1];
                visible = mm.p[at + 2] != 0;
                bb = 0;
                len = 2;
                break;
            case 0x07: bb = 1; len = 1; break;
            case 0x08: bb = 2; len = 1; break;
            case 0x03: len = 1; break;
            case 0x04: material = mm.p[at + 1]; len = 1; break;
            case 0x05: {
                int shape = mm.p[at + 1];

                if (visible && (unsigned)shape < md->nshapes && (unsigned)material < md->nmats &&
                    (unsigned)node < md->nnodes) {
                    size_t cc = cap;
                    DrawCmd *nd = (DrawCmd *)grow(md->draws, &cc, md->ndraws, sizeof *nd);

                    if (nd == NULL) {
                        free(parent);
                        return -1;
                    }
                    md->draws = nd;
                    cap = (unsigned)cc;
                    nd[md->ndraws].shape = shape;
                    nd[md->ndraws].mat = material;
                    nd[md->ndraws].node = node;
                    nd[md->ndraws].bb = bb;
                    md->ndraws++;
                }
                len = 1;
                break;
            }
            case 0x06: {
                unsigned n = mm.p[at + 1], par = mm.p[at + 2];

                if (n < md->nnodes && par < md->nnodes && n != par) {
                    parent[n] = (int)par;
                }
                len = 3u + ((cmd & 0x20u) != 0u) + ((cmd & 0x40u) != 0u);
                break;
            }
            case 0x09: len = 2u + 3u * mm.p[at + 2]; break;
            case 0x0A: len = 12; break;
            case 0x0C: case 0x0D: len = 2; break;
            default: len = (size_t)-1; break;
            }
            if (len == (size_t)-1) {
                break;
            }
            at += 1u + len;
        }
    }
    {
        unsigned pass, n = d.count < 8u ? d.count : 8u;
        Aff *loc = (Aff *)malloc((d.count ? d.count : 1u) * sizeof(Aff));

        if (loc == NULL) {
            free(parent);
            return -1;
        }
        memcpy(loc, md->world, d.count * sizeof(Aff));
        for (pass = 0; pass < n; pass++) {
            for (i = 0; i < d.count; i++) {
                if (parent[i] >= 0) {
                    md->world[i] = aff_then(&loc[i], &md->world[parent[i]]);
                }
            }
        }
        free(loc);
    }
    md->parent = parent;
    return 0;
}

/* Pairing dictionary: names -> the material ids that use them. */
static void apply_pairs(Buf b, size_t dict_at, Mat *mats, unsigned nmats, int pal)
{
    Dict d;
    unsigned i, k;

    if (dict_parse(b, dict_at, &d) != 0 || d.entry < 3u) {
        return;
    }
    for (i = 0; i < d.count; i++) {
        size_t r = d.rec + i * d.entry;
        u32 list = rd16(b, r);
        unsigned count = r + 2u < b.n ? b.p[r + 2] : 0u;
        char nm[17];

        dict_name(&d, i, nm);
        for (k = 0; k < count; k++) {
            unsigned id = list + k < b.n ? b.p[list + k] : 0xFFFFu;

            if (id < nmats) {
                if (pal) {
                    memcpy(mats[id].pal, nm, 17u);
                    mats[id].has_pal = 1;
                } else {
                    memcpy(mats[id].tex, nm, 17u);
                    mats[id].has_tex = 1;
                }
            }
        }
    }
}

static int parse_materials(Model *md)
{
    Buf m = md->m;
    Buf b = sub(m, rd32(m, 0x08));
    Dict d;
    unsigned i;

    if (dict_parse(b, 4, &d) != 0) {
        return -1;
    }
    md->nmats = d.count;
    md->mats = (Mat *)calloc(d.count ? d.count : 1u, sizeof(Mat));
    if (md->mats == NULL) {
        return -1;
    }
    apply_pairs(b, rd16(b, 0), md->mats, d.count, 0);
    apply_pairs(b, rd16(b, 2), md->mats, d.count, 1);
    for (i = 0; i < d.count; i++) {
        size_t a = dict_off(&d, i);
        u32 diff_amb = rd32(b, a + 4), spec_emi = rd32(b, a + 8);
        u32 poly = rd32(b, a + 0x0C), tex = rd32(b, a + 0x14);
        Mat *mt = &md->mats[i];

        dict_name(&d, i, mt->name);
        mt->cullbits = (poly >> 6) & 3u;
        mt->alpha = (poly >> 16) & 31u;
        mt->polymode = (poly >> 4) & 3u;
        mt->vertex_color = (diff_amb & 0x8000u) != 0u;
        mt->repeat[0] = (tex & 0x10000u) != 0u;
        mt->repeat[1] = (tex & 0x20000u) != 0u;
        mt->flip[0] = (tex & 0x40000u) != 0u;
        mt->flip[1] = (tex & 0x80000u) != 0u;
        rgb555(diff_amb, mt->diffuse);
        rgb555(diff_amb >> 16, mt->ambient);
        rgb555(spec_emi >> 16, mt->emission);
        mt->light_mask = poly & 15u;
        mt->poly = poly;
    }
    return 0;
}

static int parse_shapes(Model *md)
{
    Buf m = md->m;
    size_t base = rd32(m, 0x0C);
    Dict d;
    unsigned i;

    if (dict_parse(m, base, &d) != 0) {
        return -1;
    }
    md->nshapes = d.count;
    md->shapes = (Shape *)calloc(d.count ? d.count : 1u, sizeof(Shape));
    if (md->shapes == NULL) {
        return -1;
    }
    for (i = 0; i < d.count; i++) {
        size_t a = base + dict_off(&d, i);

        md->shapes[i].off = (u32)(a + rd32(m, a + 8));
        md->shapes[i].size = rd32(m, a + 12);
    }
    return 0;
}

/* Parses the first model of a BMD0 file (bytes of the whole file). */
static int model_parse(Buf data, Model *md)
{
    Buf mdl;
    Dict models;

    memset(md, 0, sizeof *md);
    if (data.n < 16u || memcmp(data.p, "BMD0", 4) != 0 ||
        container_block(data, "MDL0", &mdl) != 0 || dict_parse(mdl, 8, &models) != 0 ||
        models.count == 0u) {
        return -1;
    }
    md->m = sub(mdl, dict_off(&models, 0));
    md->pos_scale = (float)rds32(md->m, 0x1C) / 4096.0f;
    /* nodes need shapes and materials counted first (render commands) */
    if (parse_materials(md) != 0 || parse_shapes(md) != 0 || parse_nodes(md) != 0) {
        model_free(md);
        return -1;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* Display lists to triangles                                          */
/* ------------------------------------------------------------------ */

typedef struct { float pos[3], uv[2], col[3], nrm[3]; } Vtx;

static int gx_words(unsigned op)
{
    switch (op) {
    case 0x00: case 0x11: case 0x15: case 0x41: return 0;
    case 0x10: case 0x12: case 0x13: case 0x14: return 1;
    case 0x16: case 0x18: return 16;
    case 0x17: case 0x19: return 12;
    case 0x1A: return 9;
    case 0x1B: case 0x1C: return 3;
    case 0x23: return 2;
    case 0x34: return 32;
    case 0x70: return 3;
    case 0x71: return 2;
    case 0x40: case 0x50: case 0x60: case 0x72: return 1;
    default:
        if ((op >= 0x20 && op <= 0x22) || (op >= 0x24 && op <= 0x2B) ||
            (op >= 0x30 && op <= 0x33)) {
            return 1;
        }
        return -1;
    }
}

static float sext10(u32 v)
{
    return (float)((int)((v & 0x3FFu) << 22) >> 22);
}

static float s16f(u32 v, int hi)
{
    return (float)(short)(hi ? (v >> 16) : v);
}

typedef struct { Vtx *v; size_t n, cap; } TriList;

static int tri_push(TriList *l, const Vtx *a, const Vtx *b, const Vtx *c)
{
    Vtx *nv = (Vtx *)grow(l->v, &l->cap, l->n + 2u, sizeof(Vtx));

    if (nv == NULL) {
        return -1;
    }
    l->v = nv;
    l->v[l->n++] = *a;
    l->v[l->n++] = *b;
    l->v[l->n++] = *c;
    return 0;
}

static int decode_list(Buf dl, TriList *out)
{
    size_t at = 0, n = 0, rcap = 0;
    Vtx cur, *run = NULL;
    u32 mode = 0;
    int ok = 0;

    memset(&cur, 0, sizeof cur);
    cur.col[0] = cur.col[1] = cur.col[2] = 1.0f;
    while (at + 4u <= dl.n) {
        u32 cmds = rd32(dl, at);
        int k;

        at += 4u;
        for (k = 0; k < 4; k++) {
            unsigned op = (cmds >> (k * 8)) & 0xFFu;
            int nw = gx_words(op), vertex = 0, i;
            u32 args[32];

            if (nw < 0) {
                goto done;
            }
            if (at + (size_t)nw * 4u > dl.n) {
                goto done;
            }
            for (i = 0; i < nw; i++) {
                args[i] = rd32(dl, at + (size_t)i * 4u);
            }
            at += (size_t)nw * 4u;
            switch (op) {
            case 0x20: rgb555(args[0], cur.col); break;
            case 0x21:
                cur.nrm[0] = sext10(args[0]) / 512.0f;
                cur.nrm[1] = sext10(args[0] >> 10) / 512.0f;
                cur.nrm[2] = sext10(args[0] >> 20) / 512.0f;
                break;
            case 0x22:
                cur.uv[0] = s16f(args[0], 0) / 16.0f;
                cur.uv[1] = s16f(args[0], 1) / 16.0f;
                break;
            case 0x23:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[1] = s16f(args[0], 1) / 4096.0f;
                cur.pos[2] = s16f(args[1], 0) / 4096.0f;
                vertex = 1;
                break;
            case 0x24:
                cur.pos[0] = sext10(args[0]) / 64.0f;
                cur.pos[1] = sext10(args[0] >> 10) / 64.0f;
                cur.pos[2] = sext10(args[0] >> 20) / 64.0f;
                vertex = 1;
                break;
            case 0x25:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[1] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x26:
                cur.pos[0] = s16f(args[0], 0) / 4096.0f;
                cur.pos[2] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x27:
                cur.pos[1] = s16f(args[0], 0) / 4096.0f;
                cur.pos[2] = s16f(args[0], 1) / 4096.0f;
                vertex = 1;
                break;
            case 0x28:
                cur.pos[0] += sext10(args[0]) / 4096.0f;
                cur.pos[1] += sext10(args[0] >> 10) / 4096.0f;
                cur.pos[2] += sext10(args[0] >> 20) / 4096.0f;
                vertex = 1;
                break;
            case 0x40: mode = args[0] & 3u; n = 0; break;
            case 0x41: n = 0; break;
            default: break;
            }
            if (vertex) {
                Vtx *nr = (Vtx *)grow(run, &rcap, n, sizeof(Vtx));

                if (nr == NULL) {
                    ok = -1;
                    goto done;
                }
                run = nr;
                run[n++] = cur;
                switch (mode) {
                case 0:
                    if (n % 3u == 0u && tri_push(out, &run[n - 3], &run[n - 2], &run[n - 1])) {
                        ok = -1;
                        goto done;
                    }
                    break;
                case 1:
                    if (n % 4u == 0u &&
                        (tri_push(out, &run[n - 4], &run[n - 3], &run[n - 2]) ||
                         tri_push(out, &run[n - 4], &run[n - 2], &run[n - 1]))) {
                        ok = -1;
                        goto done;
                    }
                    break;
                case 2:
                    if (n >= 3u) {
                        int r = (n % 2u == 1u)
                                    ? tri_push(out, &run[n - 3], &run[n - 2], &run[n - 1])
                                    : tri_push(out, &run[n - 2], &run[n - 3], &run[n - 1]);

                        if (r) {
                            ok = -1;
                            goto done;
                        }
                    }
                    break;
                default:
                    if (n >= 4u && n % 2u == 0u &&
                        (tri_push(out, &run[n - 4], &run[n - 3], &run[n - 1]) ||
                         tri_push(out, &run[n - 4], &run[n - 1], &run[n - 2]))) {
                        ok = -1;
                        goto done;
                    }
                    break;
                }
            }
        }
    }
done:
    free(run);
    return ok;
}

/* ------------------------------------------------------------------ */
/* Light                                                               */
/* ------------------------------------------------------------------ */

typedef struct {
    float dir[4][3], col[4][3];
    u8 clear[3], fog[3];
} Lights;

static void vnorm(float v[3])
{
    float l = sqrtf(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);

    if (l < 1e-9f) {
        l = 1e-9f;
    }
    v[0] /= l; v[1] /= l; v[2] /= l;
}

static void lights_fixed(Lights *l)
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

static float shade_dot(const float a[3], const float b[3])
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

static void shade(const Lights *l, const Mat *m, const float n[3], float out[3])
{
    int i, k;

    for (k = 0; k < 3; k++) {
        out[k] = m->emission[k];
    }
    for (i = 0; i < 4; i++) {
        float d;

        if (((m->light_mask >> i) & 1u) == 0u) {
            continue;
        }
        d = -shade_dot(l->dir[i], n);
        if (d < 0.0f) {
            d = 0.0f;
        }
        for (k = 0; k < 3; k++) {
            out[k] += m->diffuse[k] * l->col[i][k] * d + m->ambient[k] * l->col[i][k];
        }
    }
    for (k = 0; k < 3; k++) {
        out[k] = out[k] < 0.0f ? 0.0f : out[k] > 1.0f ? 1.0f : out[k];
    }
}

/* _TimeZoneLightTable: the hour each of 5 time zones starts, per season. */
static int zone_hour(int season, unsigned tz)
{
    static const u8 k_fallback[4][5] = {
        { 5, 10, 17, 20, 0 }, { 4, 9, 19, 21, 0 }, { 6, 10, 17, 20, 0 }, { 7, 11, 17, 19, 0 }
    };
    const u8 *t = (const u8 *)bw_arm9_rodata(0x0209DF10u, 20u);

    if (tz >= 5u) {
        return 0;
    }
    return t != NULL ? t[(season & 3) * 5 + (int)tz] : k_fallback[season & 3][tz];
}

/* ------------------------------------------------------------------ */
/* Files                                                               */
/* ------------------------------------------------------------------ */

typedef struct { char path[24]; BwArcFile f; } ArcSlot;

typedef struct { u8 *p; size_t n; } Blob;

static void blob_free(Blob *b)
{
    free(b->p);
    b->p = NULL;
    b->n = 0;
}

/* A building's looping texture animations (BTA0 files, up to four).  fixed[i] >= 0: file i held at that frame (a
 * live object's, at the frame the field had it on), one frame long; -1 (or a building's, fixed unset): looping. */
typedef struct { Buf bta[4]; unsigned n; int fixed[4]; unsigned has_fixed; } BldAnim;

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
    BldAnim ita;                /* ... as the ground chunks' looping texture animation: the water */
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
 * onto it as onto the map's own (drop_to_floor, stack_down); it is not ground for the battle (build_ground)) */
typedef struct { float p[3][3]; u8 water, placed, made; } GTri;

#define GROUND_MESH        1    /* add_tri's `ground`: a triangle of the map's own mesh ... */
#define GROUND_PLACED      2    /* ... of a placed model ...                             */
#define GROUND_MESH_MADE   3    /* ... a builder's, in the map's mesh ...                */
#define GROUND_PLACED_MADE 4    /* ... a builder's, in a placed model                    */

/* One chunk's walk grid (bmap_tile): a class per tile, BMAP_TILE_*; and the height the game gives each tile's
 * middle in each of its (one or two) plane sections (bmap_tile_height), TILE_NO_Y where it has none. */
#define TILE_NO_Y (-1.0e30f)
typedef struct { int cx, cz; u8 cls[32 * 32]; float y[2][32 * 32]; u8 enc[2][32 * 32]; } WalkChunk;

typedef struct { int tex; u8 alpha, cull, translucent; int bb; float pivot[3]; u8 far; unsigned short uvanim; u8 bob; u8 mount; u8 keep; } TriTag;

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
    unsigned obj;           /* the object add_model is adding (0: ground)  */
    u8 cur_bob;             /* the triangles being added rise and fall (a live object) */
    u8 cur_mount;           /* the triangles being added are the surf mount (a live object) */
    int has_mount;          /* the surf mount was among the live objects: its place and heading */
    float mount_t[3], mount_fwd[2];
    float bob_y[BMAP_BOB_MAX];
    unsigned bob_n;
    BmapUvAnim *uva;        /* the texture animations, and what each is of */
    const u8 **uva_key;
    size_t nuva, uva_cap;
    /* research (BMAP_JOIN): other zones' maps laid beside this one (see add_tri_research) */
    struct {
        unsigned zone;
        float a[3], b[2], cs, sn;   /* the joined map's point b lies on this map's point a, turned about it */
        float l[2], n[2], width;    /* the line between the two (a point, the joined map's side), the strip's half width (0: no limit) */
    } joins[8];
    int njoin, join_mode;           /* what both maps draw: 0 cut at the line, 1 whole objects go, 2 nothing goes */
    int join_cur;                   /* -1: this map's own triangles; >= 0: that join's; -2: neither (added after) */
} Ctx;

static ArcSlot *arc_get(Ctx *c, const char *path)
{
    unsigned i;

    for (i = 0; i < c->narcs; i++) {
        if (strcmp(c->arcs[i].path, path) == 0) {
            return &c->arcs[i];
        }
    }
    if (c->narcs >= 16u) {
        return NULL;
    }
    snprintf(c->arcs[c->narcs].path, sizeof c->arcs[0].path, "%s", path);
    if (bw_arc_open(&c->arcs[c->narcs].f, path) != 0) {
        return NULL;
    }
    return &c->arcs[c->narcs++];
}

static int arc_load(Ctx *c, const char *path, u32 idx, Blob *out)
{
    ArcSlot *a = arc_get(c, path);
    long n;

    out->p = NULL;
    out->n = 0;
    if (a == NULL) {
        return -1;
    }
    n = bw_arc_member_size(&a->f, idx);
    if (n <= 0) {
        return -1;
    }
    out->p = (u8 *)malloc((size_t)n);
    if (out->p == NULL) {
        return -1;
    }
    if (bw_arc_read_member(&a->f, idx, out->p, (u32)n) != n) {
        blob_free(out);
        return -1;
    }
    out->n = (size_t)n;
    return 0;
}

static int read_flat(const char *rel, Blob *out)
{
    char path[512];
    FILE *f;
    long n;

    out->p = NULL;
    out->n = 0;
    if (bw_data_path(path, sizeof path, rel) != 0 || (f = fopen(path, "rb")) == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    n = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (n <= 0 || (out->p = (u8 *)malloc((size_t)n)) == NULL ||
        fread(out->p, 1u, (size_t)n, f) != (size_t)n) {
        blob_free(out);
        fclose(f);
        return -1;
    }
    out->n = (size_t)n;
    fclose(f);
    return 0;
}

static Buf bb_of(const Blob *b)
{
    Buf r;

    r.p = b->p;
    r.n = b->n;
    return r;
}

/* ------------------------------------------------------------------ */
/* Areas and light                                                     */
/* ------------------------------------------------------------------ */

static int area_record(Ctx *c, unsigned area, unsigned *texset, int *indoor, unsigned *light)
{
    unsigned index = (area >= 2u && area < 0xD2u) ? area + (unsigned)(c->season & 3) : area;
    Buf f = bb_of(&c->area_file);

    if (index >= AREA_RECORDS) {
        index = 0;
    }
    if ((size_t)(index + 1u) * 10u > f.n) {
        return -1;
    }
    *texset = rd16(f, index * 10u + 2u);
    *indoor = f.p[index * 10u + 6u] != 0u;
    *light = f.p[index * 10u + 7u];
    return 0;
}

/* The light of one table (a member of 0x34-byte keyframes) at hour:minute; 0 when it was read, -1 (and the light
 * left as it was) when the member is not there. */
static int load_light_table(Ctx *c, const char *arc, unsigned member, int hour, int minute)
{
    Blob t;
    unsigned keys, k, pick = 0u;
    int seconds = hour * 3600 + minute * 60, found = 0;

    if (arc_load(c, arc, member, &t) != 0) {
        return -1;
    }
    keys = (unsigned)(t.n / 0x34u);
    for (k = 0; k < keys && !found; k++) {
        Buf r = sub(bb_of(&t), k * 0x34u);
        int when = zone_hour(c->season, rd16(r, 0)) * 3600 + rds16(r, 2) * 60;

        if (when > seconds) {
            pick = k;
            found = 1;
        }
    }
    if (keys > 0u) {
        Buf r = sub(bb_of(&t), pick * 0x34u);
        int i, k2;
        float tmp[3];

        memset(&c->lights, 0, sizeof c->lights);
        rgb555(rd16(r, 0x32), tmp);
        for (k2 = 0; k2 < 3; k2++) {
            c->lights.clear[k2] = (u8)(tmp[k2] * 255.0f);
        }
        rgb555(rd16(r, 0x30), tmp);
        for (k2 = 0; k2 < 3; k2++) {
            c->lights.fog[k2] = (u8)(tmp[k2] * 255.0f);
        }
        for (i = 0; i < 4; i++) {
            if (r.p[4 + i] == 0) {
                continue;
            }
            for (k2 = 0; k2 < 3; k2++) {
                c->lights.dir[i][k2] = (float)rds16(r, 16u + (size_t)i * 6u + (size_t)k2 * 2u) / 4096.0f;
            }
            vnorm(c->lights.dir[i]);
            rgb555(rd16(r, 8u + (size_t)i * 2u), c->lights.col[i]);
        }
    }
    blob_free(&t);
    return keys > 0u ? 0 : -1;
}

/* The area's light (a/0/6/1 member lightType). */
static void load_lights(Ctx *c, unsigned light_type, int hour, int minute)
{
    lights_fixed(&c->lights);
    (void)load_light_table(c, "a/0/6/1", light_type, hour, minute);
}

/* ---- the weather (bmap_set_weather) ---- */

static int g_weather_next = -1;

void bmap_set_weather(int weather_id)
{
    g_weather_next = weather_id;
}

/* What a weather kind sets when it begins at once (aletheia src/game, the kinds' BeginPlain stages): its fog's
 * slope and offset (WEATHER_TASK_InitFog) and the index of its light table (ZONEDATA_GetLightTableMember).
 *   1 snow, 2 rain, 3 and 12 the sandstorm, 4 blizzard, 5 downpour, 6 thunderstorm, 7 storm, 8 diamond dust:
 *     ov025/weather_snow_blizzard_downpour_diamond_dust.c, ov026/weather_rain_thunderstorm_storm.c,
 *     ov027/weather_sandstorm.c;
 *   9 the fog of a fixed depth, 10 11 13 14 the fogs whose depth is the camera setting's: ov028/weather_fog.c
 *     (gFogSlopeByCameraState 0x021EEA80, bytes; gFogOffsetByCameraState 0x021EEAA4, ints; overlay 28 loads at
 *     0x021EE740).
 * Returns 0 for a weather that sets none (clear, an id not known, a table that cannot be read). */
static int weather_look(int id, unsigned setting, unsigned *slope, unsigned *offset, unsigned *light)
{
    static const struct { unsigned char id, slope, light; unsigned short offset; } k[] = {
        { 1, 8, 1, 0x7F5F }, { 2, 8, 2, 0x7F5F }, { 3, 8, 3, 0x7F5E }, { 12, 8, 3, 0x7F5E }, { 4, 4, 4, 0x7B18 },
        { 5, 9, 5, 0x7F80 }, { 6, 9, 6, 0x7F80 }, { 7, 9, 7, 0x7F80 }, { 8, 8, 8, 0x7F57 }, { 9, 9, 9, 0x7F78 },
    };
    unsigned i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].id == id) {
            *slope = k[i].slope;
            *offset = k[i].offset;
            *light = k[i].light;
            return 1;
        }
    }
    if (id == 10 || id == 11 || id == 13 || id == 14) {
        static const char *const dirs[] = { "overlays_dec", "overlays" };
        const unsigned at_slope = 0x021EEA80u - 0x021EE740u, at_offset = 0x021EEAA4u - 0x021EE740u;
        int d, ok = 0;

        for (d = 0; d < 2 && !ok; d++) {
            char path[1024];
            unsigned char b[4];
            FILE *f;

            snprintf(path, sizeof path, "%s/../%s/y9_0028.bin", bw_data_root(), dirs[d]);
            f = fopen(path, "rb");
            if (f == NULL) {
                continue;
            }
            /* (the slope table is one byte a camera setting, up to the offset table: 36 settings) */
            if (setting < at_offset - at_slope && fseek(f, (long)(at_slope + setting), SEEK_SET) == 0 && fread(b, 1, 1, f) == 1) {
                *slope = b[0];
                if (fseek(f, (long)(at_offset + setting * 4u), SEEK_SET) == 0 && fread(b, 1, 4, f) == 4) {
                    *offset = (unsigned)b[0] | ((unsigned)b[1] << 8) | ((unsigned)b[2] << 16) | ((unsigned)b[3] << 24);
                    ok = 1;
                }
            }
            fclose(f);
        }
        *light = (unsigned)id;
        return ok;
    }
    return 0;
}

/* The weather's light: its table's member (the arm9 table of ZONEDATA_GetLightTableMember, 0x0209E054, a word an
 * index) of archive 0x3E (a/0/6/2), at the scene's time.  The area's light stays when it cannot be read. */
static void load_weather_lights(Ctx *c, unsigned light, int hour, int minute)
{
    const u8 *t = (const u8 *)bw_arm9_rodata(0x0209E054u, 16u * 4u);

    if (t != NULL && light < 16u) {
        const unsigned member = (unsigned)t[light * 4u] | ((unsigned)t[light * 4u + 1u] << 8)
                                | ((unsigned)t[light * 4u + 2u] << 16) | ((unsigned)t[light * 4u + 3u] << 24);

        (void)load_light_table(c, "a/0/6/2", member, hour, minute);
    }
}

/* A scene whose walls the map's model paints dark (their vertex colours, no light on them), seen from a battle's
 * low camera.  The field's steep camera, under the zone's fog, never shows them so; a battle beside them does: a
 * wall running from the lit rock's colour to black across one face.  For such a scene the painted colour of the
 * ground mesh's vertices in a box is never under `floor` (each channel), so the wall is the same rock all round.
 *   97  Driftveil Gym's pit, above its lowest walkway: the north wall is painted (222, 173, 115); the west and
 *       east walls fade from a third of that to black.  The floor is six tenths of the north wall's colour.  The
 *       box is the pit's rim (outside the walkways' and lifts' own place), so the grey metal is not touched. */
static void scene_wall_colours(unsigned zone, BmapScene *s)
{
    static const struct { unsigned zone; float in[4], y0; unsigned char floor[3]; } k[] = {
        { 97u, { 130.0f, 366.0f, 302.0f, 522.0f }, 400.0f, { 133, 104, 69 } },
    };
    unsigned i, j;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        if (k[i].zone != zone) {
            continue;
        }
        for (j = 0; j < s->nv; j++) {
            BmapVertex *v = &s->v[j];

            /* the ground mesh and what was built onto it (the top bit), outside the inner box */
            if ((v->obj & 0x7FFFFFFFu) != 0u || v->y < k[i].y0
                || (v->x > k[i].in[0] && v->x < k[i].in[1] && v->z > k[i].in[2] && v->z < k[i].in[3])) {
                continue;
            }
            v->r = v->r < k[i].floor[0] ? k[i].floor[0] : v->r;
            v->g = v->g < k[i].floor[1] ? k[i].floor[1] : v->g;
            v->b = v->b < k[i].floor[2] ? k[i].floor[2] : v->b;
        }
    }
}

/* The zone's own fog (a/0/8/1: member 13 maps zone -> record of offset and
 * slope in depth-buffer units).  The game fogs by depth relative to the field
 * camera, so the depths turn into distances from the camera, then into
 * distances from the player (the camera looks at the player from `distance`). */
/* A fog of the DS's (offset and slope in depth-buffer units) as the zone's field camera shows it: the scene's fog
 * distances from the player.  weather: the weather's fog, which may begin in front of the player (the zone's own
 * never did here: its start is held at the player) and keeps the bend the depth buffer gives it (fog_curve). */
static void fog_set(Ctx *c, unsigned zone, Buf headers, BmapScene *s, unsigned offset, unsigned slope, int weather)
{
    Blob cam;
    const unsigned setting = rd16(headers, zone * 48u + 0x1Cu) >> 9;

    if (offset < 0x7FFFu && arc_load(c, "a/0/6/0", 0u, &cam) == 0) {
        Buf cb = bb_of(&cam);

        if ((setting + 1u) * 0x2Cu <= cb.n) {
            Buf rec = sub(cb, setting * 0x2Cu);
            float dist = (float)rds32(rec, 0);
            float n = (float)rds32(rec, 0x14) / 4096.0f;
            float f = (float)rds32(rec, 0x18) / 4096.0f;
            float step = (float)(0x400u >> (slope > 10u ? 10u : slope));
            float k1, base, sl, zs, ze;

            if (n < 0.5f) {
                n = 0.5f;
            }
            if (f < n + 1.0f) {
                f = n + 1.0f;
            }
            k1 = (f + n) / (f - n);
            base = 16383.0f * (1.0f + k1);
            sl = 16383.0f * 2.0f * f * n / (f - n);
            zs = sl / (base - (float)offset);
            ze = sl / (base - (float)offset - 32.0f * step);
            if (rec.p[0x11] != 0u) {            /* W buffer: depth is 8 * distance */
                zs = (float)offset / 8.0f;
                ze = ((float)offset + 32.0f * step) / 8.0f;
            }
            if (rec.p[0x11] == 0u && (base - (float)offset - 32.0f * step <= 0.0f || ze < zs)) {
                ze = f;
            }
            s->fog_start = zs - dist;
            s->fog_end = ze - dist;
            s->fog_dist = dist;
            /* (the camera's own pitch and yaw: the fog lies along its line of sight, bmap_place) */
            s->fog_pitch = (float)(rd32(rec, 4) & 0xFFFFu) * 6.2831853f / 65536.0f;
            s->fog_yaw = (float)(rd32(rec, 8) & 0xFFFFu) * 6.2831853f / 65536.0f;
            s->fog_curve = 0.0f;
            if (weather) {
                /* The fog table rises evenly over the depth BUFFER's values (FIELD_FOG_InitFogTable: 32
                 * even steps of the slope), and a Z buffer's value is base - sl / distance: the fog at the
                 * distance z is (sl / (32 * step)) * (1/zs - 1/z).  With t = (z - zs) / zs that is
                 * (sl / (32 * step) / zs) * t / (1 + t); it need not reach 1 before the far plane (the
                 * blizzard's stops near 0.6).  (A W buffer's value is the distance itself: even.) */
                if (rec.p[0x11] == 0u && zs > 0.0f) {
                    s->fog_end = s->fog_start + zs;
                    s->fog_curve = sl / (32.0f * step) / zs;
                }
            } else if (s->fog_start < 0.0f) {
                s->fog_start = 0.0f;
            }
            if (s->fog_end < s->fog_start + 1.0f) {
                s->fog_end = s->fog_start + 1.0f;
            }
            s->fog_on = 1;
        }
        blob_free(&cam);
    }
}

static void load_fog(Ctx *c, unsigned zone, Buf headers, BmapScene *s)
{
    Blob t, r;
    unsigned i;

    s->fog_on = 0;
    s->fog_curve = 0.0f;
    if (arc_load(c, "a/0/8/1", 13u, &t) != 0) {
        return;
    }
    for (i = 0; i + 4u <= t.n; i += 4u) {
        Buf tb = bb_of(&t);

        if (rd16(tb, i) == zone && arc_load(c, "a/0/8/1", rd16(tb, i + 2u), &r) == 0) {
            Buf rb = bb_of(&r);

            fog_set(c, zone, headers, s, rd32(rb, 0), rd32(rb, 4), 0);
            blob_free(&r);
            break;
        }
    }
    blob_free(&t);
}

static Blob *ground_set(Ctx *c, unsigned texset)
{
    unsigned i;

    for (i = 0; i < c->ntsets; i++) {
        if (c->tset_id[i] == texset) {
            return &c->tsets[i];
        }
    }
    if (c->ntsets >= 64u) {
        return NULL;
    }
    c->tset_id[c->ntsets] = texset;
    memset(&c->tsets[c->ntsets], 0, sizeof c->tsets[0]);
    arc_load(c, "a/0/1/4", texset, &c->tsets[c->ntsets]);
    return &c->tsets[c->ntsets++];
}

static unsigned building_member(unsigned area, unsigned count)
{
    unsigned m = area >= 0xD2u ? area - 0xD2u : area >= 2u ? (area - 2u) / 4u : 0u;

    return m < count ? m : 0u;
}

static Area *area_get(Ctx *c, unsigned area)
{
    unsigned i, n, k;
    Area *a;
    const char *arc, *tarc;
    ArcSlot *s;
    unsigned member;
    Buf m;

    for (i = 0; i < c->nareas; i++) {
        if (c->areas[i].id == area) {
            return &c->areas[i];
        }
    }
    if (c->nareas >= 64u) {
        return NULL;
    }
    a = &c->areas[c->nareas++];
    memset(a, 0, sizeof *a);
    a->id = area;
    if (area_record(c, area, &a->texset, &a->indoor, &a->light_type) != 0) {
        return a;
    }
    {
        /* the ground's own animation, as the field plays it (FIELD_GROUND_ANIME_AnmSetInit: the record's
         * itaAnime names a member of a/0/6/9, whose BTA0 the field binds to every ground chunk): the water's,
         * the river's and the shore's moving textures */
        unsigned index = (area >= 2u && area < 0xD2u) ? area + (unsigned)(c->season & 3) : area;
        Buf f = bb_of(&c->area_file);

        if (index < AREA_RECORDS && (size_t)(index + 1u) * 10u <= f.n && f.p[index * 10u + 4u] != 0xFFu &&
            arc_load(c, "a/0/6/9", f.p[index * 10u + 4u], &a->ita_file) == 0 && a->ita_file.n >= 4u &&
            memcmp(a->ita_file.p, "BTA0", 4) == 0) {
            a->ita.bta[0] = bb_of(&a->ita_file);
            a->ita.n = 1u;
        }
    }
    arc = a->indoor ? "a/2/2/9" : "a/2/3/0";
    tarc = a->indoor ? "a/1/7/6" : "a/1/7/7";
    s = arc_get(c, arc);
    if (s == NULL) {
        return a;
    }
    member = building_member(area, s->f.count);
    if (arc_load(c, arc, member, &a->bfile) != 0) {
        return a;
    }
    arc_load(c, tarc, member, &a->btex);
    m = bb_of(&a->bfile);
    n = m.n > 2u ? m.p[2] / 2u : 0u;
    a->bmodels = (Model *)calloc(n ? n : 1u, sizeof(Model));
    a->bids = (unsigned *)calloc(n ? n : 1u, sizeof(unsigned));
    a->banims = (BldAnim *)calloc(n ? n : 1u, sizeof(BldAnim));
    a->bsub = (unsigned *)calloc(n ? n : 1u, sizeof(unsigned));
    a->boff = (float (*)[3])calloc(n ? n : 1u, sizeof *a->boff);
    if (a->bmodels == NULL || a->bids == NULL || a->banims == NULL || a->bsub == NULL || a->boff == NULL) {
        return a;
    }
    for (k = 0; k < n; k++) {
        u32 def = rd32(m, 4u + k * 4u), file = rd32(m, 4u + (n + k) * 4u);
        Model md;

        if (file < m.n && model_parse(sub(m, file), &md) == 0) {
            BldAnim *an = &a->banims[a->nb];
            size_t at = def + 0x10u;
            unsigned j;

            a->bmodels[a->nb] = md;
            a->bids[a->nb] = rd16(m, def);
            a->bsub[a->nb] = def + 12u <= m.n ? rd16(m, def + 4u) : 0xFFFFu;
            if (a->bsub[a->nb] != 0xFFFFu) {
                a->boff[a->nb][0] = (float)rds16(m, def + 6u);
                a->boff[a->nb][1] = (float)rds16(m, def + 8u);
                a->boff[a->nb][2] = (float)rds16(m, def + 10u);
            }
            if (at < m.n && m.p[at] == 1u) {        /* kind 1: every one, looping */
                for (j = 0; j < 4u; j++) {
                    int off = rds32(m, at + 4u + j * 4u);

                    if (off != -1 && at + (size_t)off + 4u <= m.n &&
                        memcmp(m.p + at + off, "BTA0", 4) == 0) {
                        an->bta[an->n++] = sub(m, at + (size_t)off);
                    }
                }
            }
            a->nb++;
        }
    }
    return a;
}

static void area_free(Area *a)
{
    unsigned i;

    for (i = 0; i < a->nb; i++) {
        model_free(&a->bmodels[i]);
    }
    free(a->bmodels);
    free(a->bids);
    free(a->banims);
    free(a->bsub);
    free(a->boff);
    blob_free(&a->btex);
    blob_free(&a->bfile);
    blob_free(&a->ita_file);
}

/* ------------------------------------------------------------------ */
/* Scene assembly                                                      */
/* ------------------------------------------------------------------ */

/*
 * A rock wall's picture with a ragged foot: solid rows over a see-through
 * edge of teeth, on a wall that stands on the ground.  The pictures are named:
 * each was seen in a battle with the holes along its foot and with them
 * closed (back_cliff_feet).
 *
 *   gake01a     the rock wall of 212 of the 282 ground texture sets
 *   ga_s01a     the Desert Resort's rock
 *   d0gake_001  the caves' rock (a black slit along the foot of every wall)
 *
 * The shape of the picture is no rule.  28 pictures of the ground sets have
 * their see-through pixels in their last rows only, and most are no wall on
 * the ground: a bench's open space under its seat (nagaisu), the notches of a
 * single rock (iwa01), a wall's corner (t02_kabe02), a table, a curtain, the
 * teeth of rock that hang under Chargestone Cave's bridges (d6gake_06, to be
 * seen through), Liberty Garden's rock (out22_gake: its edge lies over grass
 * that shows anyway), Driftveil Gym's rock walls (in27_sou07, in27_sou08: no
 * hole shows at their foot in the dark, and the floor's light colour behind
 * the teeth looks like loose shapes on the wall).  A face behind those fills
 * what the makers left open or adds a fault where there was none.
 * Not seen in any battle, so not named: yana (the Dreamyard), c8_gake01w
 * (blocks 200 to 203, in no map grid of this version).
 *
 * Returns where the foot begins, as a part of the picture's height, or 0.
 */
static float ragged_foot(const Image *img, const char *name)
{
    static const char *const k_rock[] = { "gake01a", "ga_s01a", "d0gake_001" };
    size_t k;
    int x, y, first = -1;

    for (k = 0; k < sizeof k_rock / sizeof k_rock[0] && strcmp(name, k_rock[k]) != 0; k++) {
    }
    if (k == sizeof k_rock / sizeof k_rock[0] || img->rgba == NULL || (!img->cutout && !img->partial)) {
        return 0.0f;
    }
    for (y = 0; y < img->h && first < 0; y++) {
        for (x = 0; x < img->w; x++) {
            if (img->rgba[((size_t)y * (size_t)img->w + (size_t)x) * 4u + 3u] != 255u) {
                first = y;
                break;
            }
        }
    }
    if (first <= 0) {
        return 0.0f;                    /* (no solid rock over it) */
    }
    return (float)first / (float)img->h;
}

/*
 * A rock picture whose foot is an empty band and no row of teeth: the caves'
 * d0gake_001 (32 x 16: its last row is see-through from end to end, the row
 * over it has 9 see-through pixels, the next one 1).  A wall drawn with it
 * ends over the floor, and the floor goes on under it, so the face behind
 * its foot shows the nearest ground under the foot at any depth
 * (back_cliff_feet).
 */
static int foot_is_band(const char *name)
{
    return strcmp(name, "d0gake_001") == 0;
}

/* A decoded texture, cached by (set, name, palette). */
static int tex_ent(Ctx *c, const char *setkey, Buf set, const Mat *mt)
{
    char key[96];
    size_t i;
    Image img;
    float foot = 0.0f;
    int r;

    snprintf(key, sizeof key, "%s|%s|%s", setkey, mt->tex, mt->has_pal ? mt->pal : "");
    for (i = 0; i < c->nents; i++) {
        if (strcmp(c->ents[i].key, key) == 0) {
            return c->ents[i].rgba != NULL ? (int)i : -1;
        }
    }
    {
        TexEnt *ne = (TexEnt *)grow(c->ents, &c->ent_cap, c->nents, sizeof *ne);

        if (ne == NULL) {
            return -1;
        }
        c->ents = ne;
    }
    memset(&img, 0, sizeof img);
    r = decode_in(set, mt->tex, mt->has_pal ? mt->pal : NULL, &img);
    if (r == 0 && setkey[0] == 'g') {
        /* (a ground texture set, key "g<id>": the map's own pictures, on the map's chunks and on their remade forms
         * alike; the other sets' keys start with b, L, m, n, r or s) */
        foot = ragged_foot(&img, mt->tex);
    }
    memset(&c->ents[c->nents], 0, sizeof c->ents[0]);
    snprintf(c->ents[c->nents].key, sizeof c->ents[0].key, "%s", key);
    if (r == 0) {
        c->ents[c->nents].w = img.w;
        c->ents[c->nents].h = img.h;
        c->ents[c->nents].rgba = img.rgba;
        c->ents[c->nents].partial = img.partial;
        c->ents[c->nents].cutout = img.cutout;
        c->ents[c->nents].foot = foot;
        c->ents[c->nents].foot_band = (u8)(foot > 0.0f && foot_is_band(mt->tex));
    }
    c->nents++;
    return r == 0 ? (int)(c->nents - 1u) : -1;
}

/* The scene texture for (entry, wrap flags). */
static int tex_ref(Ctx *c, int ent, const Mat *mt)
{
    u8 flags = (u8)((mt->repeat[0] ? 1 : 0) | (mt->repeat[1] ? 2 : 0) |
                    (mt->flip[0] ? 4 : 0) | (mt->flip[1] ? 8 : 0));
    size_t i;
    BmapTexture *nt;
    TexRef *nr;
    TexEnt *e = &c->ents[ent];

    for (i = 0; i < c->ntex; i++) {
        if (c->texrefs[i].ent == ent && c->texrefs[i].flags == flags) {
            return (int)i;
        }
    }
    {
        size_t cap1 = c->tex_cap, cap2 = c->tex_cap;

        nt = (BmapTexture *)grow(c->tex, &cap1, c->ntex, sizeof *nt);
        if (nt == NULL) {
            return -1;
        }
        c->tex = nt;
        nr = (TexRef *)grow(c->texrefs, &cap2, c->ntex, sizeof *nr);
        if (nr == NULL) {
            return -1;
        }
        c->texrefs = nr;
        c->tex_cap = cap1;
    }
    c->tex[c->ntex].w = e->w;
    c->tex[c->ntex].h = e->h;
    c->tex[c->ntex].rgba = (u8 *)malloc((size_t)e->w * (size_t)e->h * 4u);
    if (c->tex[c->ntex].rgba == NULL) {
        return -1;
    }
    memcpy(c->tex[c->ntex].rgba, e->rgba, (size_t)e->w * (size_t)e->h * 4u);
    c->tex[c->ntex].repeat_s = (u8)mt->repeat[0];
    c->tex[c->ntex].repeat_t = (u8)mt->repeat[1];
    c->tex[c->ntex].flip_s = (u8)mt->flip[0];
    c->tex[c->ntex].flip_t = (u8)mt->flip[1];
    snprintf(c->tex[c->ntex].name, sizeof c->tex[0].name, "%s", mt->tex);
    c->texrefs[c->ntex].ent = ent;
    c->texrefs[c->ntex].flags = flags;
    return (int)c->ntex++;
}

/* A texture SRT track at a whole frame (NNSi_G3dAnmGetTexSRTScalarData,
 * NNSi_G3dAnmGetTexSRTRotData): bit 29 an inline value, bits 31:30 every
 * key, every second or every fourth frame (the frames between the mean of
 * two keys or a 3:1 blend, up to the last interpolated frame in bits 15:0),
 * bit 28 s16 keys.  The keys lie at `off` from the animation.  A rotation
 * key is a (sin, cos) pair of s16 in one word; `rot` takes those. */
static void srt_keys(Buf a, u32 info, u32 off, unsigned f, int rot, int *k0, int *k1, int *w)
{
    unsigned last = info & 0xFFFFu, q;

    (void)a;
    (void)off;
    (void)rot;
    *w = 4;
    *k0 = *k1 = (int)f;
    if ((info & 0xC0000000u) == 0u) {
        return;
    }
    if (info & 0x40000000u) {                   /* every second */
        if ((f & 1u) == 0u) {
            *k0 = *k1 = (int)(f >> 1);
        } else if (f > last) {
            *k0 = *k1 = (int)((last >> 1) + 1u);
        } else {
            *k0 = (int)(f >> 1);
            *k1 = *k0 + 1;
            *w = 2;
        }
        return;
    }
    q = f & 3u;                                 /* every fourth */
    if (q == 0u) {
        *k0 = *k1 = (int)(f >> 2);
    } else if (f > last) {
        *k0 = *k1 = (int)(q + (last >> 2));
    } else if (q == 2u) {
        *k0 = (int)(f >> 2);
        *k1 = *k0 + 1;
        *w = 2;
    } else if (q == 1u) {
        *k0 = (int)(f >> 2);
        *k1 = *k0 + 1;
        *w = 3;                                 /* 3:1 toward the first */
    } else {
        *k0 = (int)(f >> 2) + 1;
        *k1 = (int)(f >> 2);
        *w = 3;                                 /* 3:1 toward the next */
    }
}

static int srt_blend(int v0, int v1, int w)
{
    return w == 4 ? v0 : w == 2 ? (v0 + v1) >> 1 : (v0 * 3 + v1) >> 2;
}

static float srt_scalar(Buf a, u32 info, u32 off, unsigned f)
{
    int k0, k1, w;

    if (info & 0x20000000u) {
        return (float)(int)off / 4096.0f;
    }
    srt_keys(a, info, off, f, 0, &k0, &k1, &w);
    if (info & 0x10000000u) {
        return (float)srt_blend(rds16(a, off + (size_t)k0 * 2u), rds16(a, off + (size_t)k1 * 2u), w) / 4096.0f;
    }
    return (float)srt_blend(rds32(a, off + (size_t)k0 * 4u), rds32(a, off + (size_t)k1 * 4u), w) / 4096.0f;
}

static void srt_rot(Buf a, u32 info, u32 off, unsigned f, float *sn, float *cs)
{
    int k0, k1, w;

    if (info & 0x20000000u) {
        *sn = (float)(short)(off & 0xFFFFu) / 4096.0f;
        *cs = (float)(short)(off >> 16) / 4096.0f;
        return;
    }
    srt_keys(a, info, off, f, 1, &k0, &k1, &w);
    *sn = (float)srt_blend(rds16(a, off + (size_t)k0 * 4u), rds16(a, off + (size_t)k1 * 4u), w) / 4096.0f;
    *cs = (float)srt_blend(rds16(a, off + (size_t)k0 * 4u + 2u), rds16(a, off + (size_t)k1 * 4u + 2u), w) / 4096.0f;
}

/* The texture animation of material `name` in a building's BTA0 files, as
 * 1 + its index in c->uva (made once per material and file), or 0.  The
 * matrix is the one the hardware gets (NNSi_G3dTexMtxScaleRotTrans4x4 and
 * its cheaper siblings, which are the same formula with a term left out),
 * in coordinates over the texture's size, which is what the vertices hold. */
static unsigned short uv_anim(Ctx *c, const BldAnim *an, const char *name)
{
    unsigned bi;

    for (bi = 0; an != NULL && bi < an->n; bi++) {
        Buf f = an->bta[bi];
        size_t blk = rd32(f, 16);
        Dict anims, mats;
        unsigned ai, mi;

        if (blk + 8u > f.n || memcmp(f.p + blk, "SRT0", 4) != 0 || dict_parse(f, blk + 8u, &anims) != 0) {
            continue;
        }
        for (ai = 0; ai < anims.count; ai++) {
            Buf a = sub(f, blk + dict_off(&anims, ai));
            unsigned frames = rd16(a, 4);

            if (frames == 0u || dict_parse(a, 8, &mats) != 0 || mats.entry < 40u) {
                continue;
            }
            for (mi = 0; mi < mats.count; mi++) {
                char nm[17];
                size_t r = mats.rec + (size_t)mi * mats.entry, k;
                BmapUvAnim *ua;
                float *m;
                unsigned fr;

                dict_name(&mats, mi, nm);
                if (strcmp(nm, name) != 0) {
                    continue;
                }
                for (k = 0; k < c->nuva && !(an->has_fixed && an->fixed[bi] >= 0); k++) {
                    if (c->uva_key[k] == a.p + r) {
                        return (unsigned short)(k + 1u);
                    }
                }
                if (c->nuva >= 0xFFFEu) {
                    return 0;
                }
                if (c->nuva == c->uva_cap) {
                    size_t cap = c->uva_cap ? c->uva_cap * 2u : 8u;
                    BmapUvAnim *nu = (BmapUvAnim *)realloc(c->uva, cap * sizeof *nu);
                    const u8 **nk;

                    if (nu == NULL) {
                        return 0;
                    }
                    c->uva = nu;
                    nk = (const u8 **)realloc((void *)c->uva_key, cap * sizeof *nk);
                    if (nk == NULL) {
                        return 0;
                    }
                    c->uva_key = nk;
                    c->uva_cap = cap;
                }
                {
                    /* (held: one frame, the field's) */
                    const int held = an->has_fixed && an->fixed[bi] >= 0;
                    const unsigned slots = held ? 1u : frames;

                    m = (float *)malloc((size_t)slots * 6u * sizeof *m);
                    if (m == NULL) {
                        return 0;
                    }
                    if (held) {
                        frames = 1u;
                    }
                }
                for (fr = 0; fr < frames; fr++) {
                    if (an->has_fixed && an->fixed[bi] >= 0) {
                        const unsigned hold = (unsigned)an->fixed[bi] % rd16(a, 4);
                        float ss = srt_scalar(a, rd32(a, r + 0), rd32(a, r + 4), hold);
                        float st = srt_scalar(a, rd32(a, r + 8), rd32(a, r + 12), hold);
                        float ts = srt_scalar(a, rd32(a, r + 24), rd32(a, r + 28), hold);
                        float tt = srt_scalar(a, rd32(a, r + 32), rd32(a, r + 36), hold);
                        float sn, cs;
                        float *o = m + (size_t)fr * 6u;

                        srt_rot(a, rd32(a, r + 16), rd32(a, r + 20), hold, &sn, &cs);
                        o[0] = ss * cs;
                        o[1] = ss * sn;
                        o[2] = ss * (1.0f - sn - cs) * 0.5f - ss * ts;
                        o[3] = -st * sn;
                        o[4] = st * cs;
                        o[5] = (2.0f + st * sn - st * cs - st) * 0.5f + st * tt;
                        continue;
                    }
                    float ss = srt_scalar(a, rd32(a, r + 0), rd32(a, r + 4), fr);
                    float st = srt_scalar(a, rd32(a, r + 8), rd32(a, r + 12), fr);
                    float ts = srt_scalar(a, rd32(a, r + 24), rd32(a, r + 28), fr);
                    float tt = srt_scalar(a, rd32(a, r + 32), rd32(a, r + 36), fr);
                    float sn, cs;
                    float *o = m + (size_t)fr * 6u;

                    srt_rot(a, rd32(a, r + 16), rd32(a, r + 20), fr, &sn, &cs);
                    o[0] = ss * cs;
                    o[1] = ss * sn;
                    o[2] = ss * (1.0f - sn - cs) * 0.5f - ss * ts;
                    o[3] = -st * sn;
                    o[4] = st * cs;
                    o[5] = (2.0f + st * sn - st * cs - st) * 0.5f + st * tt;
                }
                ua = &c->uva[c->nuva];
                ua->frames = frames;
                ua->m = m;
                c->uva_key[c->nuva++] = a.p + r;
                return (unsigned short)c->nuva;
            }
        }
    }
    return 0;
}

static int add_tri_raw(Ctx *c, const BmapVertex t[3], const TriTag *tag, const float pos[3][3], int ground, int level_ok);

/*
 * Research (BMAP_JOIN): the map a door leads to, laid beside this one.
 *
 * Both maps draw the ground round the door, each in its own way (a street's
 * map goes on past its door with a stub of road and a picture of a skyline;
 * the plaza's map has a thin passage where the street is).  What happens to
 * that doubled part is BMAP_JOIN_MODE:
 *   line    both maps are cut at the door's line: this map ends there, the
 *           joined one begins there (inside the strip's width, when it has one)
 *   whole   nothing is cut through: an object (a building, a tree) goes or
 *           stays as a whole, by its middle; only the ground is cut at the line
 *   none    nothing goes: both maps as they are
 */
static float jn_d(const Ctx *c, int j, float x, float z)        /* over 0: the joined map's side of the line */
{
    return (x - c->joins[j].l[0]) * c->joins[j].n[0] + (z - c->joins[j].l[1]) * c->joins[j].n[1];
}

static float jn_l(const Ctx *c, int j, float x, float z)        /* along the line, from its point */
{
    return -(x - c->joins[j].l[0]) * c->joins[j].n[1] + (z - c->joins[j].l[1]) * c->joins[j].n[0];
}

/* Does this map's own point lie where a joined map takes over? */
static int jn_base_gone(const Ctx *c, float x, float z)
{
    int j;

    for (j = 0; j < c->njoin; j++) {
        if (jn_d(c, j, x, z) > 0.0f && (c->joins[j].width <= 0.0f || fabsf(jn_l(c, j, x, z)) < c->joins[j].width)) {
            return 1;
        }
    }
    return 0;
}

/* Does a joined map's point (in this map's frame) lie in its own part? */
static int jn_join_kept(const Ctx *c, int j, float x, float z)
{
    return jn_d(c, j, x, z) >= 0.0f && (c->joins[j].width <= 0.0f || fabsf(jn_l(c, j, x, z)) <= c->joins[j].width);
}

/* The part of a polygon where ax * x + az * z + k >= 0 (at most one corner more). */
static int jn_clip(const BmapVertex *in, int n, BmapVertex *out, float ax, float az, float k0)
{
    int i, m = 0;

    for (i = 0; i < n; i++) {
        const BmapVertex *p = &in[i], *q = &in[(i + 1) % n];
        float dp = ax * p->x + az * p->z + k0, dq = ax * q->x + az * q->z + k0;

        if (dp >= 0.0f) {
            out[m++] = *p;
        }
        if ((dp >= 0.0f) != (dq >= 0.0f)) {
            float f = dp / (dp - dq);
            BmapVertex v = *p;

            v.x += f * (q->x - p->x); v.y += f * (q->y - p->y); v.z += f * (q->z - p->z);
            v.u += f * (q->u - p->u); v.v += f * (q->v - p->v);
            v.r = (u8)(p->r + f * ((float)q->r - (float)p->r) + 0.5f);
            v.g = (u8)(p->g + f * ((float)q->g - (float)p->g) + 0.5f);
            v.b = (u8)(p->b + f * ((float)q->b - (float)p->b) + 0.5f);
            out[m++] = v;
        }
    }
    return m;
}

static int jn_emit(Ctx *c, const BmapVertex *p, int n, const TriTag *tag, int ground, int level_ok)
{
    int i, k;

    for (i = 1; i + 1 < n; i++) {
        BmapVertex t[3];
        float wp[3][3];

        t[0] = p[0]; t[1] = p[i]; t[2] = p[i + 1];
        for (k = 0; k < 3; k++) {
            wp[k][0] = t[k].x; wp[k][1] = t[k].y; wp[k][2] = t[k].z;
        }
        if (add_tri_raw(c, t, tag, (const float (*)[3])wp, ground, level_ok) != 0) {
            return -1;
        }
    }
    return 0;
}

#define JN_CORNERS 16
#define JN_PIECES 48

static int add_tri_research(Ctx *c, const BmapVertex t[3], const TriTag *tag, int ground, int level_ok)
{
    BmapVertex v[3];
    TriTag tg = *tag;
    int k, j = c->join_cur;

    memcpy(v, t, sizeof v);
    if (j >= 0) {
        /* a joined map's triangle: to its place in this map's frame */
        for (k = 0; k < 3; k++) {
            float dx = t[k].x - c->joins[j].b[0], dz = t[k].z - c->joins[j].b[1];

            v[k].x = c->joins[j].a[0] + c->joins[j].cs * dx - c->joins[j].sn * dz;
            v[k].y = t[k].y + c->joins[j].a[1];
            v[k].z = c->joins[j].a[2] + c->joins[j].sn * dx + c->joins[j].cs * dz;
        }
        if (tg.bb != 0) {
            float dx = tg.pivot[0] - c->joins[j].b[0], dz = tg.pivot[2] - c->joins[j].b[1];

            tg.pivot[0] = c->joins[j].a[0] + c->joins[j].cs * dx - c->joins[j].sn * dz;
            tg.pivot[1] += c->joins[j].a[1];
            tg.pivot[2] = c->joins[j].a[2] + c->joins[j].sn * dx + c->joins[j].cs * dz;
        }
        tg.far = 1;
        ground = 0;
        level_ok = 0;
        if (c->join_mode == 2 || (c->join_mode == 1 && v[0].obj != 0u && tg.bb == 0)) {
            return jn_emit(c, v, 3, &tg, 0, 0);     /* (whole: its object is judged when the map is in) */
        }
        if (tg.bb != 0) {
            return jn_join_kept(c, j, tg.pivot[0], tg.pivot[2]) ? jn_emit(c, v, 3, &tg, 0, 0) : 0;
        }
        {
            BmapVertex a[JN_CORNERS], b[JN_CORNERS];
            const float *n = c->joins[j].n, *l = c->joins[j].l;
            float w = c->joins[j].width;
            int m = jn_clip(v, 3, a, n[0], n[1], -(l[0] * n[0] + l[1] * n[1]));

            if (m >= 3 && w > 0.0f) {
                /* inside the strip: -w <= along <= w, along = -(x - lx) nz + (z - lz) nx */
                float k0 = l[0] * n[1] - l[1] * n[0];

                m = jn_clip(a, m, b, -n[1], n[0], k0 + w);
                m = m >= 3 ? jn_clip(b, m, a, n[1], -n[0], -k0 + w) : 0;
            }
            return m >= 3 ? jn_emit(c, a, m, &tg, 0, 0) : 0;
        }
    }
    /* this map's own triangle */
    if (c->join_mode == 2 || (c->join_mode == 1 && v[0].obj != 0u && tg.bb == 0)) {
        return jn_emit(c, v, 3, &tg, ground, level_ok);
    }
    if (tg.bb != 0) {
        return jn_base_gone(c, tg.pivot[0], tg.pivot[2]) ? 0 : jn_emit(c, v, 3, &tg, ground, level_ok);
    }
    {
        /* what is left of it outside every join's part: pieces, cut join by join */
        static BmapVertex pc[2][JN_PIECES][JN_CORNERS];
        int cnt[2][JN_PIECES], np[2] = { 1, 0 }, cur = 0, q;

        memcpy(pc[0][0], v, sizeof v);
        cnt[0][0] = 3;
        for (j = 0; j < c->njoin; j++) {
            const float *n = c->joins[j].n, *l = c->joins[j].l;
            float w = c->joins[j].width, kd = -(l[0] * n[0] + l[1] * n[1]), ka = l[0] * n[1] - l[1] * n[0];
            int nx = 1 - cur;

            np[nx] = 0;
            for (q = 0; q < np[cur]; q++) {
                BmapVertex rest[JN_CORNERS];
                int m, mr;

                /* this map's side of the line stays */
                if (np[nx] < JN_PIECES && (m = jn_clip(pc[cur][q], cnt[cur][q], pc[nx][np[nx]], -n[0], -n[1], -kd)) >= 3) {
                    cnt[nx][np[nx]++] = m;
                }
                if (w <= 0.0f) {
                    continue;
                }
                /* past the line, what lies beside the strip stays too */
                mr = jn_clip(pc[cur][q], cnt[cur][q], rest, n[0], n[1], kd);
                if (mr >= 3 && np[nx] < JN_PIECES && (m = jn_clip(rest, mr, pc[nx][np[nx]], -n[1], n[0], ka - w)) >= 3) {
                    cnt[nx][np[nx]++] = m;
                }
                if (mr >= 3 && np[nx] < JN_PIECES && (m = jn_clip(rest, mr, pc[nx][np[nx]], n[1], -n[0], -ka - w)) >= 3) {
                    cnt[nx][np[nx]++] = m;
                }
            }
            cur = nx;
        }
        for (q = 0; q < np[cur]; q++) {
            if (jn_emit(c, pc[cur][q], cnt[cur][q], &tg, ground, level_ok) != 0) {
                return -1;
            }
        }
    }
    return 0;
}

/* BMAP_JOIN_MODE whole: the objects among the triangles from `first` on go or stay as a whole, by the middle of
 * their corners (which < 0: this map's own objects; else that join's). */
static void jn_drop_whole(Ctx *c, size_t first, int which)
{
    size_t i = first, out = first, n = c->ntag;

    while (i < n) {
        size_t e = i, k;
        unsigned obj = c->v[i * 3u].obj;
        double sx = 0.0, sz = 0.0;
        int keep = 1;

        while (e < n && c->v[e * 3u].obj == obj && (c->tag[e].bb != 0) == (c->tag[i].bb != 0)) {
            e++;
        }
        if (obj != 0u && c->tag[i].bb == 0) {
            for (k = i * 3u; k < e * 3u; k++) {
                sx += c->v[k].x;
                sz += c->v[k].z;
            }
            sx /= (double)((e - i) * 3u);
            sz /= (double)((e - i) * 3u);
            keep = which < 0 ? !jn_base_gone(c, (float)sx, (float)sz) : jn_join_kept(c, which, (float)sx, (float)sz);
        }
        if (keep) {
            if (out != i) {
                memmove(&c->v[out * 3u], &c->v[i * 3u], (e - i) * 3u * sizeof *c->v);
                memmove(&c->tag[out], &c->tag[i], (e - i) * sizeof *c->tag);
            }
            out += e - i;
        }
        i = e;
    }
    c->ntag = out;
    c->nv = out * 3u;
}

static int add_tri(Ctx *c, const BmapVertex t[3], const TriTag *tag, const float pos[3][3], int ground, int level_ok)
{
    if (c->njoin > 0 && c->join_cur != -2) {
        return add_tri_research(c, t, tag, ground, level_ok);
    }
    return add_tri_raw(c, t, tag, pos, ground, level_ok);
}

static int add_tri_raw(Ctx *c, const BmapVertex t[3], const TriTag *tag, const float pos[3][3], int ground, int level_ok)
{
    BmapVertex *nv;
    TriTag *ng;
    size_t cap1 = c->vcap, cap2 = c->tcap;

    nv = (BmapVertex *)grow(c->v, &cap1, c->nv + 3u, sizeof *nv);
    if (nv == NULL) {
        return -1;
    }
    c->v = nv;
    c->vcap = cap1;
    ng = (TriTag *)grow(c->tag, &cap2, c->ntag, sizeof *ng);
    if (ng == NULL) {
        return -1;
    }
    c->tag = ng;
    c->tcap = cap2;
    memcpy(&c->v[c->nv], t, 3u * sizeof *t);
    c->nv += 3u;
    c->tag[c->ntag] = *tag;
    c->tag[c->ntag].mount = c->cur_mount;
    c->tag[c->ntag++].bob = c->cur_bob;
    if (ground && level_ok && !tag->far) {
        GTri *g = (GTri *)grow(c->gt, &c->gcap, c->ngt, sizeof *g);

        if (g == NULL) {
            return -1;
        }
        c->gt = g;
        memcpy(g[c->ngt].p, pos, sizeof g[0].p);
        g[c->ngt].water = tag->translucent;
        g[c->ngt].placed = (u8)(ground == GROUND_PLACED || ground == GROUND_PLACED_MADE);
        g[c->ngt].made = (u8)(ground == GROUND_MESH_MADE || ground == GROUND_PLACED_MADE);
        c->ngt++;
    }
    return 0;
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

static Done g_dones[512];
static unsigned g_ndones;
static const Done *g_done;      /* the completion of the model add_model is adding */
static int g_research_ids;      /* the models dump: a vertex's object number is its triangle's name */

static int remade_make(struct Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set);
static int store_load(struct Done *d, const BmapRemade *e, const Model *md);
static void store_save(const struct Done *d, const BmapRemade *e, const Model *md);
/* research (BMAP_BUILD_TIME=1): where a build's time goes, in clock ticks: 0 remade models made, 1 near chunks,
 * 2 far chunks, 3 joined zones, 4 the sea, 5 finish, 6 files read */
static clock_t g_bt[8];
static unsigned g_bt_n[8];

/* ---- the remade models' store (bmap.h, bmap_set_remade_store) ---- */
static char g_store_dir[600];
static unsigned long long g_store_stamp;

static unsigned long long store_fnv(unsigned long long h, const void *p, size_t n)
{
    const unsigned char *b = (const unsigned char *)p;
    size_t i;

    for (i = 0; i < n; i++) {
        h = (h ^ b[i]) * 1099511628211ull;
    }
    return h;
}

void bmap_set_remade_store(const char *dir, const char *stamp)
{
    if (getenv("EIDOS_REMADE_STORE") != NULL) {
        dir = getenv("EIDOS_REMADE_STORE");     /* (tests: one folder for runs with a profile each) */
    }
    snprintf(g_store_dir, sizeof g_store_dir, "%s", dir != NULL && getenv("EIDOS_NO_REMADE_STORE") == NULL ? dir : "");
    g_store_stamp = store_fnv(1469598103934665603ull, stamp != NULL ? stamp : "", stamp != NULL ? strlen(stamp) : 0u);
    /* (the code that makes the models is part of the stamp, not the program's file: a 64-bit build's and a console's
     * program cannot read its own file, and models of an older program were kept there for good) */
    g_store_stamp = store_fnv(g_store_stamp, EIDOS_REMADE_STAMP, sizeof EIDOS_REMADE_STAMP);
    if (g_store_dir[0] != '\0') {
#ifdef _WIN32
        (void)_mkdir(g_store_dir);
#else
        (void)mkdir(g_store_dir, 0755);
#endif
    }
}

static int done_has(const u32 *a, u32 n, u32 id)
{
    u32 lo = 0, hi = n;

    while (lo < hi) {
        u32 mid = (lo + hi) / 2u;

        if (a[mid] < id) lo = mid + 1u; else hi = mid;
    }
    return lo < n && a[lo] == id;
}

/*
 * The remade form of building model `id` of pack `pack`, or NULL: a flat
 * picture of the map (a rock, a seat, a bottle, a gate) as a body for the
 * battle's cameras (bmap_remade.h).  Made once, by the model's builder, from
 * the model `md` standing alone with its textures (`setkey`, `set`), and
 * kept for every copy and every later scene.  EIDOS_NO_REMADE=1 leaves
 * every model as the map has it.
 */
static const Done *done_get_key(const void *owner, const char *key, Model *md, const char *setkey, Buf set);
static const Done *done_get_posed(const void *owner, const char *key, u32 pose, Model *md, const char *setkey, Buf set);

static const Done *done_get(const void *owner, int pack, unsigned id, Model *md, const char *setkey, Buf set)
{
    char key[24];

    snprintf(key, sizeof key, "b%d_%05u", pack, id);
    return done_get_key(owner, key, md, setkey, set);
}

/* The same for any key: "b0_00123" a building model, "m00505" the mesh of map chunk 505 (a room's own furniture and
 * walls, made for the field's camera). */
static const Done *done_get_key(const void *owner, const char *key, Model *md, const char *setkey, Buf set)
{
    return done_get_posed(owner, key, 0u, md, setkey, set);
}

/* Does the mesh of a map chunk (key "m...") use a picture that is remade wherever it is (bmap_remade_picture_at:
 * the towns' bench)?  Then the chunk is remade with no table row of its own, or after its row's builder. */
static int remade_pictured(const char *key, const Model *md)
{
    const BmapRemade *p;
    unsigned i, k;

    if (key[0] != 'm') {
        return 0;
    }
    for (k = 0; (p = bmap_remade_picture_at(k)) != NULL; k++) {
        for (i = 0; i < md->nmats; i++) {
            if (md->mats[i].has_tex && strcmp(md->mats[i].tex, p->name) == 0) {
                return 1;
            }
        }
    }
    return 0;
}

/* The records kept in memory, freed. */
static void dones_drop(void)
{
    unsigned i;

    for (i = 0; i < g_ndones; i++) {
        int t;

        for (t = 0; t < g_dones[i].ntex; t++) {
            free(g_dones[i].tex[t].rgba);
        }
        free(g_dones[i].two);
        free(g_dones[i].drop);
        free(g_dones[i].turn);
        free(g_dones[i].tri);
    }
    memset(g_dones, 0, sizeof g_dones);
    g_ndones = 0;
    g_done = NULL;
}

/* The same, for a model in a pose of its own (`pose`: its animations' frames, hashed): made and kept for that pose. */
static const Done *done_get_posed(const void *owner, const char *key, u32 pose, Model *md, const char *setkey, Buf set)
{
    static u32 seen;
    unsigned i;
    Done *d = NULL;

    if (getenv("EIDOS_NO_REMADE") != NULL) {
        return NULL;
    }
    if (seen != bw_data_generation()) {
        /* The run went to the other version of the game (sdk/port.h,
         * bw_data_generation).  A record is found by its model's name, and
         * the other game's model of that name need not be the same model,
         * so none is kept: each is made again, or read from the store,
         * which does compare the model (store_sum). */
        seen = bw_data_generation();
        dones_drop();
    }
    for (i = 0; i < g_ndones && d == NULL; i++) {
        if (strcmp(g_dones[i].key, key) == 0 && g_dones[i].pose == pose) {
            d = &g_dones[i];
        }
    }
    if (d == NULL) {
        const BmapRemade *e = bmap_remade_find(key);

        if ((e == NULL && !remade_pictured(key, md)) || g_ndones >= 512u) {
            return NULL;                /* (not remade: nothing is kept for it) */
        }
        d = &g_dones[g_ndones++];
        memset(d, 0, sizeof *d);
        snprintf(d->key, sizeof d->key, "%s", key);
        d->pose = pose;
        if (!store_load(d, e, md)) {
            const clock_t t0 = clock();

            d->state = remade_make(d, e, md, setkey, set) ? 1 : -1;
            g_bt[0] += clock() - t0;
            g_bt_n[0]++;
            store_save(d, e, md);
        }
    }
    if (d->state != 1) {
        return NULL;
    }
    if (d->owner != owner) {            /* a new build: its textures are not in this scene yet */
        int t;

        d->owner = owner;
        for (t = 0; t < d->ntex; t++) {
            d->tex[t].scene = -1;
        }
    }
    return d;
}

/* What a stored model must match to be used: the program that made it, the model's settings and the model itself
 * (the game's own model record: another version of the game, a mod's model). */
static unsigned long long store_sum(const BmapRemade *e, const Model *md)
{
    unsigned long long h = g_store_stamp;

    /* (e NULL: a chunk remade for a picture of its mesh only; that table's part of the stamp) */
    h = store_fnv(h, e != NULL && e->opt != NULL ? e->opt : "", e != NULL && e->opt != NULL ? strlen(e->opt) : 0u);
    h = store_fnv(h, md->m.p, md->m.n);
    return h;
}

static void store_path(const Done *d, char *path, size_t n)
{
    snprintf(path, n, "%s/%s_%08x.rmc", g_store_dir, d->key, (unsigned)d->pose);
}

/* The stored form of the model into d (its state set: made, or "the builder made nothing"); 0 when there is none
 * that matches. */
static int store_load(Done *d, const BmapRemade *e, const Model *md)
{
    char path[720];
    unsigned long long sum = 0;
    u32 head[8];
    FILE *f;
    int t, ok = 0;

    if (g_store_dir[0] == '\0') {
        return 0;
    }
    store_path(d, path, sizeof path);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    if (getenv("BMAP_STORE_LOG") != NULL) {
        unsigned long long s2 = 0;
        u32 h2[8];
        long at = ftell(f);

        if (fread(h2, 4, 8, f) == 8 && fread(&s2, 8, 1, f) == 1) {
            fprintf(stderr, "store: %s file sum %llx want %llx (stamp %llx, model %u bytes) counts %u %u %u %u %u\n", d->key, s2,
                    store_sum(e, md), g_store_stamp, (unsigned)md->m.n, h2[2], h2[3], h2[4], h2[5], h2[6]);
        }
        fseek(f, at, SEEK_SET);
    }
    if (fread(head, 4, 8, f) != 8 || memcmp(head, "RMC1", 4) != 0 || fread(&sum, 8, 1, f) != 1
        || sum != store_sum(e, md) || head[2] > 8u || head[3] > 4000000u || head[4] > 4000000u || head[5] > 4000000u
        || head[6] > 4000000u) {
        fclose(f);
        return 0;
    }
    if (head[1] != 1u) {                /* (the builder made nothing: kept, so it is not run again) */
        fclose(f);
        d->state = -1;
        return 1;
    }
    d->ntex = (int)head[2];
    d->ntwo = head[3];
    d->ndrop = head[4];
    d->nturn = head[5];
    d->ntri = head[6];
    d->flags = head[7];
    d->two = (u32 *)calloc(d->ntwo + 1u, sizeof(u32));
    d->drop = (u32 *)calloc(d->ndrop + 1u, sizeof(u32));
    d->turn = (DoneTurn *)calloc(d->nturn + 1u, sizeof(DoneTurn));
    d->tri = (DoneTri *)calloc(d->ntri + 1u, sizeof(DoneTri));
    ok = d->two != NULL && d->drop != NULL && d->turn != NULL && d->tri != NULL;
    for (t = 0; ok && t < d->ntex; t++) {
        int wh[2];

        ok = fread(wh, 4, 2, f) == 2 && wh[0] > 0 && wh[1] > 0 && wh[0] <= 4096 && wh[1] <= 4096;
        if (ok) {
            d->tex[t].w = wh[0];
            d->tex[t].h = wh[1];
            d->tex[t].scene = -1;
            d->tex[t].rgba = (u8 *)malloc((size_t)wh[0] * (size_t)wh[1] * 4u);
            ok = d->tex[t].rgba != NULL
                 && fread(d->tex[t].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f) == (size_t)wh[0] * (size_t)wh[1];
        }
    }
    ok = ok && fread(d->two, 4, d->ntwo, f) == d->ntwo && fread(d->drop, 4, d->ndrop, f) == d->ndrop
         && fread(d->turn, sizeof(DoneTurn), d->nturn, f) == d->nturn
         && fread(d->tri, sizeof(DoneTri), d->ntri, f) == d->ntri;
    fclose(f);
    if (!ok) {
        /* (a cut-off file: nothing of it is kept, the model is made) */
        for (t = 0; t < 8; t++) {
            free(d->tex[t].rgba);
            d->tex[t].rgba = NULL;
        }
        free(d->two); free(d->drop); free(d->turn); free(d->tri);
        d->two = d->drop = NULL;
        d->turn = NULL;
        d->tri = NULL;
        d->ntex = 0;
        d->ntwo = d->ndrop = d->nturn = d->ntri = d->flags = 0;
        return 0;
    }
    d->state = 1;
    return 1;
}

/* The model just made, written for the next session (to a file of another name first: a write cut off leaves no
 * half file under the real name). */
static void store_save(const Done *d, const BmapRemade *e, const Model *md)
{
    char path[720], tmp[736];
    const unsigned long long sum = store_sum(e, md);
    u32 head[8];
    FILE *f;
    int t, ok;

    if (g_store_dir[0] == '\0') {
        return;
    }
    store_path(d, path, sizeof path);
    snprintf(tmp, sizeof tmp, "%s.part", path);
    f = fopen(tmp, "wb");
    if (f == NULL) {
        return;
    }
    memcpy(head, "RMC1", 4);
    head[1] = d->state == 1 ? 1u : 0u;
    head[2] = d->state == 1 ? (u32)d->ntex : 0u;
    head[3] = d->state == 1 ? d->ntwo : 0u;
    head[4] = d->state == 1 ? d->ndrop : 0u;
    head[5] = d->state == 1 ? d->nturn : 0u;
    head[6] = d->state == 1 ? d->ntri : 0u;
    head[7] = d->flags;
    ok = fwrite(head, 4, 8, f) == 8 && fwrite(&sum, 8, 1, f) == 1;
    for (t = 0; ok && d->state == 1 && t < d->ntex; t++) {
        const int wh[2] = { d->tex[t].w, d->tex[t].h };

        ok = fwrite(wh, 4, 2, f) == 2
             && fwrite(d->tex[t].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f) == (size_t)wh[0] * (size_t)wh[1];
    }
    if (ok && d->state == 1) {
        ok = fwrite(d->two, 4, d->ntwo, f) == d->ntwo && fwrite(d->drop, 4, d->ndrop, f) == d->ndrop
             && fwrite(d->turn, sizeof(DoneTurn), d->nturn, f) == d->nturn
             && fwrite(d->tri, sizeof(DoneTri), d->ntri, f) == d->ntri;
    }
    ok = fclose(f) == 0 && ok;
    if (ok) {
        remove(path);
        ok = rename(tmp, path) == 0;
    }
    if (!ok) {
        remove(tmp);
    }
}

/* A remade model's own texture as a scene texture. */
static int done_tex(Ctx *c, Done *d, int t)
{
    size_t cap1 = c->tex_cap, cap2 = c->tex_cap;
    BmapTexture *nt;
    TexRef *nr;

    if (t < 0 || t >= d->ntex) {
        return -1;
    }
    if (d->tex[t].scene >= 0) {
        return d->tex[t].scene;
    }
    nt = (BmapTexture *)grow(c->tex, &cap1, c->ntex, sizeof *nt);
    if (nt == NULL) {
        return -1;
    }
    c->tex = nt;
    nr = (TexRef *)grow(c->texrefs, &cap2, c->ntex, sizeof *nr);
    if (nr == NULL) {
        return -1;
    }
    c->texrefs = nr;
    c->tex_cap = cap1;
    memset(&c->tex[c->ntex], 0, sizeof c->tex[0]);
    c->tex[c->ntex].w = d->tex[t].w;
    c->tex[c->ntex].h = d->tex[t].h;
    c->tex[c->ntex].rgba = (u8 *)malloc((size_t)d->tex[t].w * (size_t)d->tex[t].h * 4u);
    if (c->tex[c->ntex].rgba == NULL) {
        return -1;
    }
    memcpy(c->tex[c->ntex].rgba, d->tex[t].rgba, (size_t)d->tex[t].w * (size_t)d->tex[t].h * 4u);
    c->tex[c->ntex].repeat_s = d->tex[t].rs;
    c->tex[c->ntex].repeat_t = d->tex[t].rt;
    c->texrefs[c->ntex].ent = -1;
    c->texrefs[c->ntex].flags = 0;
    d->tex[t].scene = (int)c->ntex;
    return (int)c->ntex++;
}

/* A picture with clear pixels is no floor (leaf cards, grass tufts, a fence's top), except a grating the player
 * walks on: Tubeline Bridge's deck (texture h03_02 of the bridge's set g46, 45% clear between its bars; without
 * it the battle stood on the girders 146 under the deck); and Route 7's plank walkway over the long grass (texture
 * gura_hasi01 of the route's set g38: the planks share their picture with the posts' cut-out feet; without it a
 * battle against a trainer on the walkway stood on the ground 32 under the planks, which then cut across it). */
static int walked_grating(const char *key)
{
    return strncmp(key, "g46|h03_02|", 11) == 0 || strncmp(key, "g38|gura_hasi01|", 16) == 0;
}

static int add_model(Ctx *c, Model *md, const char *setkey, Buf set, const Aff *base, int ground,
                     const BldAnim *anim)
{
    unsigned di;
    Done *dn = (Done *)g_done;


    for (di = 0; di < md->ndraws; di++) {
        const DrawCmd *dc = &md->draws[di];
        const Mat *mt = &md->mats[dc->mat];
        Aff node;
        TriList tl;
        size_t ti;
        int ent = -1, tex = -1;
        int translucent, lit, draw_shaded = 0;      /* (draw_shaded: a vertex of this draw was lit by its normal) */
        TriTag tag;
        Buf dl;

        if (mt->alpha == 0u || mt->cullbits == 0u) {
            continue;
        }
        if (mt->polymode == 3u) {
            continue;                   /* a shadow volume (a dark cave's mask round the player): not a surface */
        }
        if (mt->has_tex) {
            ent = tex_ent(c, setkey, set, mt);
            if (ent >= 0) {
                tex = tex_ref(c, ent, mt);
            }
        }
        if (getenv("BMAP_MAT_LOG") != NULL && !c->cur_far) {    /* research: the names the map's makers gave */
            fprintf(stderr, "bmap: mat set %s material %s texture %s palette %s scene texture %d polygon attributes %08X\n", setkey,
                    mt->name, mt->has_tex ? mt->tex : "-", mt->has_pal ? mt->pal : "-", tex, (unsigned)mt->poly);
        }
        translucent = mt->alpha < 31u || (ent >= 0 && c->ents[ent].partial);
        node = aff_then(&md->world[dc->node], base);
        lit = mt->light_mask != 0u && dc->bb == 0;
        memset(&tag, 0, sizeof tag);
        tag.tex = tex;
        tag.alpha = (u8)mt->alpha;
        tag.cull = (u8)(mt->cullbits == 3u ? 0 : mt->cullbits == 2u ? 1 : 2);
        tag.translucent = (u8)translucent;
        tag.bb = dc->bb;
        tag.far = c->cur_far;
        tag.uvanim = anim != NULL ? uv_anim(c, anim, mt->name) : 0;
        if (dc->bb) {
            static const float zero[3] = { 0, 0, 0 };

            int ax, ay;

            aff_apply(&node, zero, tag.pivot);
            /* A billboard replaces the node's rotation by the camera's: keep
             * the translation (the pivot) and the scale only, so the card's
             * offsets from the pivot carry no stale rotation. */
            for (ax = 0; ax < 3; ax++) {
                float sc = sqrtf(node.r[ax][0] * node.r[ax][0] + node.r[ax][1] * node.r[ax][1] +
                                 node.r[ax][2] * node.r[ax][2]);

                for (ay = 0; ay < 3; ay++) {
                    node.r[ax][ay] = ax == ay ? sc : 0.0f;
                }
            }
        }
        dl = sub(md->m, md->shapes[dc->shape].off);
        if (dl.n > md->shapes[dc->shape].size) {
            dl.n = md->shapes[dc->shape].size;
        }
        memset(&tl, 0, sizeof tl);
        if (decode_list(dl, &tl) != 0) {
            free(tl.v);
            return -1;
        }
        for (ti = 0; ti + 3u <= tl.n; ti += 3u) {
            BmapVertex bv[3];
            float wp[3][3];
            int k, shaded_all = 1;
            u32 tri_id = ((u32)(di + 1u) << 16) | (u32)(ti / 3u);
            TriTag tag1 = tag;

            if (dn != NULL && done_has(dn->drop, dn->ndrop, tri_id)) {
                continue;
            }
            if (dn != NULL && done_has(dn->two, dn->ntwo, tri_id)) {
                tag1.cull = 0;
            }
            if (dn != NULL && dn->nturn > 0 && dc->bb == 0) {
                /* its turned copy: the same corners turned half round in the model's
                 * space, the normals with them, lit the same way */
                u32 lo = 0, hi = dn->nturn;

                while (lo < hi) {
                    u32 mid = (lo + hi) / 2u;

                    if (dn->turn[mid].id < tri_id) lo = mid + 1u; else hi = mid;
                }
                if (lo < dn->nturn && dn->turn[lo].id == tri_id) {
                    const Aff *nw = &md->world[dc->node];
                    BmapVertex tv[3];
                    float tp[3][3];
                    int tw = tex >= 0 ? c->tex[tex].w : 1, th = tex >= 0 ? c->tex[tex].h : 1;

                    for (k = 0; k < 3; k++) {
                        const Vtx *v = &tl.v[ti + (size_t)k];
                        float lp[3], mp[3], col[3], mn[3], n[3];
                        int q, shaded = 0;

                        lp[0] = v->pos[0] * md->pos_scale;
                        lp[1] = v->pos[1] * md->pos_scale;
                        lp[2] = v->pos[2] * md->pos_scale;
                        aff_apply(nw, lp, mp);
                        mp[0] = 2.0f * dn->turn[lo].cx - mp[0];
                        mp[2] = 2.0f * dn->turn[lo].cz - mp[2];
                        aff_apply(base, mp, tp[k]);
                        col[0] = v->col[0]; col[1] = v->col[1]; col[2] = v->col[2];
                        if (lit && (v->nrm[0] != 0.0f || v->nrm[1] != 0.0f || v->nrm[2] != 0.0f)) {
                            for (q = 0; q < 3; q++) {
                                mn[q] = v->nrm[0] * nw->r[0][q] + v->nrm[1] * nw->r[1][q] + v->nrm[2] * nw->r[2][q];
                            }
                            mn[0] = -mn[0];
                            mn[2] = -mn[2];
                            for (q = 0; q < 3; q++) {
                                n[q] = mn[0] * base->r[0][q] + mn[1] * base->r[1][q] + mn[2] * base->r[2][q];
                            }
                            vnorm(n);
                            shade(&c->lights, mt, n, col);
                            shaded = 1;
                        }
                        tv[k].x = tp[k][0]; tv[k].y = tp[k][1]; tv[k].z = tp[k][2];
                        tv[k].u = v->uv[0] / (float)tw;
                        tv[k].v = v->uv[1] / (float)th;
                        if (mt->vertex_color || shaded) {
                            for (q = 0; q < 3; q++) {
                                (&tv[k].r)[q] = (u8)(col[q] * 255.0f + 0.5f);
                            }
                        } else {
                            tv[k].r = tv[k].g = tv[k].b = 255;
                        }
                        tv[k].a = (u8)(mt->alpha * 255u / 31u);
                        tv[k].obj = ground == 1 ? 0u : c->obj;
                        if ((dn->flags & 1u) && !g_research_ids && ground != 1) {
                            tv[k].obj |= 0xC0000000u;   /* (it rests on the floor with the model) */
                        }
                    }
                    if (add_tri(c, tv, &tag, (const float (*)[3])tp, 0, 0) != 0) {
                        free(tl.v);
                        return -1;
                    }
                }
            }

            for (k = 0; k < 3; k++) {
                const Vtx *v = &tl.v[ti + (size_t)k];
                float lp[3], col[3];
                int shaded = 0, q;
                int tw = tex >= 0 ? c->tex[tex].w : 1, th = tex >= 0 ? c->tex[tex].h : 1;

                lp[0] = v->pos[0] * md->pos_scale;
                lp[1] = v->pos[1] * md->pos_scale;
                lp[2] = v->pos[2] * md->pos_scale;
                aff_apply(&node, lp, wp[k]);
                col[0] = v->col[0]; col[1] = v->col[1]; col[2] = v->col[2];
                if (lit && (v->nrm[0] != 0.0f || v->nrm[1] != 0.0f || v->nrm[2] != 0.0f)) {
                    float n[3];

                    for (q = 0; q < 3; q++) {
                        n[q] = v->nrm[0] * node.r[0][q] + v->nrm[1] * node.r[1][q] +
                               v->nrm[2] * node.r[2][q];
                    }
                    vnorm(n);
                    shade(&c->lights, mt, n, col);
                    shaded = 1;
                    draw_shaded = 1;
                }
                if (!shaded) {
                    shaded_all = 0;
                }
                bv[k].x = wp[k][0];
                bv[k].y = wp[k][1];
                bv[k].z = wp[k][2];
                bv[k].u = v->uv[0] / (float)tw;
                bv[k].v = v->uv[1] / (float)th;
                if (mt->vertex_color || shaded) {
                    for (q = 0; q < 3; q++) {
                        (&bv[k].r)[q] = (u8)(col[q] * 255.0f + 0.5f);
                    }
                } else {
                    bv[k].r = bv[k].g = bv[k].b = 255;
                }
                bv[k].a = (u8)(mt->alpha * 255u / 31u);
                bv[k].obj = g_research_ids ? tri_id : ground == 1 ? 0u : c->obj;   /* 2: a placed model, its own number */
                if (dn != NULL && (dn->flags & 1u) && !g_research_ids && ground != 1) {
                    bv[k].obj |= 0xC0000000u;   /* research: the whole model rests on the floor (rest_bodies) */
                }
            }
            (void)shaded_all;
            {
                float e1[3], e2[3], nn[3], len;
                int level_ok = 0;

                for (k = 0; k < 3; k++) {
                    e1[k] = wp[1][k] - wp[0][k];
                    e2[k] = wp[2][k] - wp[0][k];
                }
                nn[0] = e1[1] * e2[2] - e1[2] * e2[1];
                nn[1] = e1[2] * e2[0] - e1[0] * e2[2];
                nn[2] = e1[0] * e2[1] - e1[1] * e2[0];
                len = sqrtf(nn[0] * nn[0] + nn[1] * nn[1] + nn[2] * nn[2]);
                level_ok = len > 0.0f && fabsf(nn[1]) >= 0.5f * len && dc->bb == 0 &&
                           !(ent >= 0 && c->ents[ent].cutout && !walked_grating(c->ents[ent].key));
                if (add_tri(c, bv, &tag1, (const float (*)[3])wp, ground, level_ok) != 0) {
                    free(tl.v);
                    return -1;
                }
            }
        }
        free(tl.v);
        if (dn != NULL) {
            /* the completion's new triangles that take this draw command's material */
            u32 xi;

            for (xi = 0; xi < dn->ntri; xi++) {
                const DoneTri *x = &dn->tri[xi];
                BmapVertex bv[3];
                float wp[3][3], n[3], col[3];
                TriTag xt = tag;
                int k, q, by_light;

                if ((x->src >> 16) != di + 1u) {
                    continue;
                }
                xt.bb = 0;
                xt.cull = x->cull;
                /* (a held animation, one frame: the source's state as the field had it, kept) */
                xt.uvanim = x->tex < 0 && tag.uvanim != 0 && tag.uvanim <= c->nuva && c->uva[tag.uvanim - 1].frames <= 1u
                            ? tag.uvanim : 0;
                if (x->kind == 1) {
                    /* a piece that keeps the battle's own directions (a shadow that falls the way the
                     * Pokemon's shadows fall, toward the foe's side): placed about the object's place with
                     * its own axes as the battle's, as a camera-facing picture is, but never turned
                     * (billboard kind 3: bmap_place_spec scales its offsets, the renderers leave it) */
                    static const float zero[3] = { 0, 0, 0 };

                    xt.bb = 3;
                    aff_apply(base, zero, xt.pivot);
                }
                if (x->tex >= 0) {
                    xt.tex = done_tex(c, dn, x->tex);
                    xt.translucent = 0;
                }
                if (x->alpha != 0) {
                    /* a see-through piece (a shadow, as the game draws a Pokemon's: half see-through) */
                    xt.alpha = x->alpha;
                    xt.translucent = 1;
                }
                for (q = 0; q < 3; q++) {
                    n[q] = x->n[0] * base->r[0][q] + x->n[1] * base->r[1][q] + x->n[2] * base->r[2][q];
                }
                vnorm(n);
                col[0] = x->rgb[0] / 255.0f; col[1] = x->rgb[1] / 255.0f; col[2] = x->rgb[2] / 255.0f;
                by_light = x->lit && mt->light_mask != 0u && draw_shaded;
                if (by_light) {
                    /* (lit as its source is: by the light when the draw's own faces are, else its source's
                     * vertex colour, as the builder gave it) */
                    shade(&c->lights, mt, n, col);
                }
                for (k = 0; k < 3; k++) {
                    aff_apply(base, x->p[k], wp[k]);
                    if (x->kind == 1) {
                        for (q = 0; q < 3; q++) {
                            wp[k][q] = xt.pivot[q] + x->p[k][q];
                        }
                    }
                    bv[k].x = wp[k][0]; bv[k].y = wp[k][1]; bv[k].z = wp[k][2];
                    bv[k].u = x->uv[k][0];
                    bv[k].v = x->uv[k][1];
                    for (q = 0; q < 3; q++) {
                        /* (a copy that carries its source's colour corner by corner: a wall's shade runs on across
                         * its two triangles, as on the map's own face; one colour a triangle shows the diagonal.
                         * Not a copy the light shades: that one has its own side's light, one colour a face) */
                        (&bv[k].r)[q] = x->corners && !by_light ? x->crgb[k][q] : (u8)(col[q] * 255.0f + 0.5f);
                    }
                    bv[k].a = x->alpha != 0 ? (u8)(x->alpha * 255u / 31u) : 255;
                    /* (the top bit: a completion's own triangles, which the battle's search for flat
                     * cut-out cards passes over: they are a body, and there are thousands) */
                    /* (a room's mesh remade: its new parts are bodies too, object 0 with the top bit: the
                     * battle's search for floor pictures must not lay a seat's top on the floor) */
                    bv[k].obj = ground == 1 ? 0x80000000u : (c->obj | 0x80000000u);
                    if ((x->kind == 2 || (dn->flags & 1u)) && ground != 1) {
                        bv[k].obj |= 0x40000000u;   /* a body that rests on the floor under it (rest_bodies) */
                    }
                }
                {
                    /* A level face a builder made that looks up is a surface for the placed models over it, as the
                     * map's own face it stands for was (a counter's top set down with its base: the cash register
                     * placed on it found nothing under it and stayed in the air).  Looks up: by its corners' order,
                     * or either way when it is drawn from both sides.  Not a piece that turns with the battle (kind
                     * 1), a picture that faces the camera, or a cut-out picture, as for the map's own faces. */
                    float e1[3], e2[3], ny, len;
                    int surf;

                    for (q = 0; q < 3; q++) {
                        e1[q] = wp[1][q] - wp[0][q];
                        e2[q] = wp[2][q] - wp[0][q];
                    }
                    ny = e1[2] * e2[0] - e1[0] * e2[2];
                    len = sqrtf((e1[1] * e2[2] - e1[2] * e2[1]) * (e1[1] * e2[2] - e1[2] * e2[1]) + ny * ny +
                                (e1[0] * e2[1] - e1[1] * e2[0]) * (e1[0] * e2[1] - e1[1] * e2[0]));
                    surf = (ground == GROUND_MESH || ground == GROUND_PLACED) && x->kind != 1 && x->alpha == 0 && dc->bb == 0 && len > 0.0f &&
                           (x->cull == 0 ? fabsf(ny) : ny) >= 0.5f * len &&
                           !(ent >= 0 && c->ents[ent].cutout && !walked_grating(c->ents[ent].key));
                    if (add_tri(c, bv, &xt, (const float (*)[3])wp,
                                ground == GROUND_MESH ? GROUND_MESH_MADE : ground == GROUND_PLACED ? GROUND_PLACED_MADE : 0, surf) != 0) {
                        return -1;
                    }
                }
            }
        }
    }
    return 0;
}

/* The chunk's walk grid: the game's own collision tiles (a/0/0/8 plane
 * sections, from offset 8; field_g3d_tile_plane.c): u16 width, u16 height,
 * then 8 bytes a tile, the attribute word at +4 (terrain id in bits 0..15,
 * bit 16 blocked, bit 18 wild encounters: field_encount.c).  A tile open in
 * either plane of a two-plane chunk (a bridge over a path) is open. */
static int water_terrain(u32 t)
{
    return t == 0x14u || t == 0x17u || t == 0x1Cu || (t >= 0x3Du && t <= 0x3Fu) || t == 0x42u || t == 0x43u;
}

/* Overlay 21's two tables the game's tile planes index (field_g3d_tile_plane.c: gTileNormalTable at 0x021DB9A0,
 * s16 triples; gTilePlaneDistTable at 0x021DC158, fx32), read once from the extract beside the data root (the
 * overlay loads at 0x02187F00).  NULL where there is no extract: the heights are then not known. */
#define OV21_BASE 0x02187F00u
#define OV21_NORMALS (0x021DB9A0u - OV21_BASE)
#define OV21_DISTS (0x021DC158u - OV21_BASE)
static const u8 *tile_tables(size_t *len)
{
    static u8 *ov;
    static size_t n;
    static int tried;
    static u32 seen;

    if (seen != bw_data_generation()) {
        seen = bw_data_generation();    /* the other version's data: its own overlay file */
        free(ov);
        ov = NULL;
        n = 0;
        tried = 0;
    }
    if (!tried) {
        static const char *const dirs[] = { "overlays_dec", "overlays" };
        int i;

        tried = 1;
        for (i = 0; i < 2 && ov == NULL; i++) {
            char path[1024];
            FILE *f;
            long sz;

            snprintf(path, sizeof path, "%s/../%s/y9_0021.bin", bw_data_root(), dirs[i]);
            f = fopen(path, "rb");
            if (f == NULL) {
                continue;
            }
            fseek(f, 0, SEEK_END);
            sz = ftell(f);
            fseek(f, 0, SEEK_SET);
            if (sz > (long)OV21_DISTS && (ov = (u8 *)malloc((size_t)sz)) != NULL) {
                if (fread(ov, 1, (size_t)sz, f) != (size_t)sz) {
                    free(ov);
                    ov = NULL;
                } else {
                    n = (size_t)sz;
                }
            }
            fclose(f);
        }
    }
    *len = n;
    return ov;
}

/* The height of the plane (normal index ni, distance index di) at the block's own (x, z), as the game solves it:
 * -(dist + nx x + nz z) / ny, the table's z negated.  0 when the tables do not hold it. */
static int tile_plane_y(const u8 *ov, size_t n, unsigned ni, unsigned di, float x, float z, float *y)
{
    Buf b;
    float nx, ny, nz, dist;

    b.p = ov;
    b.n = n;
    if (ov == NULL || (size_t)OV21_NORMALS + (size_t)ni * 6u + 6u > (size_t)OV21_DISTS || (size_t)OV21_DISTS + (size_t)di * 4u + 4u > n) {
        return 0;
    }
    nx = (float)rds16(b, OV21_NORMALS + ni * 6u) / 4096.0f;
    ny = (float)rds16(b, OV21_NORMALS + ni * 6u + 2u) / 4096.0f;
    nz = -(float)rds16(b, OV21_NORMALS + ni * 6u + 4u) / 4096.0f;
    dist = (float)rds32(b, OV21_DISTS + di * 4u) / 4096.0f;
    if (fabsf(ny) < 1e-6f) {
        return 0;
    }
    *y = -(dist + nx * x + nz * z) / ny;
    return 1;
}

static void add_walk(Ctx *c, Buf bb, unsigned planes, int cx, int cz)
{
    WalkChunk *w = (WalkChunk *)grow(c->walk, &c->walk_cap, c->nwalk + 1u, sizeof *w);
    unsigned pl, i;
    size_t ovn = 0;
    const u8 *ov = tile_tables(&ovn);

    if (w == NULL) {
        return;
    }
    c->walk = w;
    w = &c->walk[c->nwalk];
    w->cx = cx;
    w->cz = cz;
    memset(w->cls, BMAP_TILE_NONE, sizeof w->cls);
    memset(w->enc, 0, sizeof w->enc);
    for (i = 0; i < 32u * 32u; i++) {
        w->y[0][i] = w->y[1][i] = TILE_NO_Y;
    }
    for (pl = 0; pl < planes; pl++) {
        u32 at = rd32(bb, 8u + 4u * pl);

        if ((size_t)at + 4u + 32u * 32u * 8u > bb.n || rd16(bb, at) != 32u || rd16(bb, at + 2u) != 32u) {
            continue;
        }
        for (i = 0; i < 32u * 32u; i++) {
            u32 attr = rd32(bb, at + 8u + i * 8u) & 0x7FFFFFFFu, t = attr & 0xFFFFu;
            u8 k = water_terrain(t) ? BMAP_TILE_WATER
                 : (attr >> 16) & 1u ? BMAP_TILE_BLOCKED : BMAP_TILE_OPEN;
            u8 enc = (attr >> 16) & 4u ? BMAP_TILE_ENCOUNTER : 0u;

            if ((w->cls[i] & 3u) == BMAP_TILE_NONE || k > (w->cls[i] & 3u)) {
                w->cls[i] = (u8)((w->cls[i] & BMAP_TILE_ENCOUNTER) | k);
            }
            w->cls[i] |= enc;
            if (pl < 2u) {
                /* the tile's own plane at its middle (PackedTile: type in bits 0..1 of the first halfword, the
                 * normal's index above them, then the distance's index; type 2: a split record after the tiles,
                 * a plane a triangle, the middle's by the game's own test; another type: flat at 0) */
                const unsigned h0 = rd16(bb, at + 4u + i * 8u), type = h0 & 3u, di = rd16(bb, at + 6u + i * 8u);
                const float lx = ((float)(i % 32u) + 0.5f) * 16.0f - 256.0f, lz = ((float)(i / 32u) + 0.5f) * 16.0f - 256.0f;
                float y = 0.0f;
                int ok = 1;

                if (type == 0u) {
                    ok = tile_plane_y(ov, ovn, h0 >> 2, di, lx, lz, &y);
                } else if (type == 2u) {
                    const u32 sp = at + 4u + 32u * 32u * 8u + di * 8u;

                    /* (the middle: fracX + fracZ is not under a tile, fracX is not over fracZ: the B triangle either way) */
                    ok = (size_t)sp + 8u <= bb.n && tile_plane_y(ov, ovn, rd16(bb, sp + 2u), rd16(bb, sp + 6u), lx, lz, &y);
                }
                if (ok) {
                    w->y[pl][i] = y;
                    w->enc[pl][i] = enc != 0u;
                }
            }
        }
    }
    c->nwalk++;
}

/* A building's sub-model (its door, Area.bsub), beside the copy of building `mi` placed at `t` turned `turn`:
 * at t plus the sub-model's offset (not turned) and turned as the building is, as FIELD_BUILDMODEL_RegisterObjects
 * adds it.  Its animations (a door's opening) are not played: the door stands as the field shows it, shut.
 * Returns add_model's result, 0 when there is none to add. */
static int add_sub_model(Ctx *c, const Area *ar, unsigned mi, const char *bkey, const float t[3], float turn)
{
    unsigned si;
    float st[3];
    Aff place;
    int rc;

    if (ar->bsub == NULL || ar->bsub[mi] == 0xFFFFu) {
        return 0;
    }
    for (si = 0; si < ar->nb && ar->bids[si] != ar->bsub[mi]; si++) {
    }
    if (si >= ar->nb) {
        return 0;
    }
    st[0] = t[0] + ar->boff[mi][0];
    st[1] = t[1] + ar->boff[mi][1];
    st[2] = t[2] + ar->boff[mi][2];
    place = aff_yaw(turn, st);
    /* (no number of its own: the door is its building's object, so the camera's clearance takes or leaves the two
     * together, bmap_place.c find_objects; a building left out had left its door standing alone) */
    if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
        fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f y %.0f (the sub-model of b%d_%05u)\n", ar->indoor, ar->bids[si],
                (double)st[0], (double)st[2], (double)st[1], ar->indoor, ar->bids[mi]);
    }
    g_done = done_get(c, ar->indoor, ar->bids[si], &ar->bmodels[si], bkey, bb_of(&ar->btex));
    rc = add_model(c, &ar->bmodels[si], bkey, bb_of(&ar->btex), &place, 2, NULL);
    g_done = NULL;
    return rc;
}

/* A placed model stands on the room's own floor.  The game places furniture at the placement's height, and the map
 * mesh often lays the room's floor 2 to 4 units lower (a plant, a stool, an office chair): the field's steep camera
 * hides the gap, a battle's low one shows the thing hovering over its shadow.  The model added from vertex v0 and
 * ground triangle g0 on is lowered onto the highest floor of the chunk's own mesh (ground triangles gm0..gm1) under
 * its middle, when that floor lies at most DROP_MAX under its foot.  Only placed models move; the room stays.
 * The mesh's faces are the map's own and the ones a builder made in their place (a repaired counter's top, where
 * the builder set it down). */
#define DROP_MAX 6.0f

static float drop_to_floor(Ctx *c, size_t v0, size_t g0, size_t gm0, size_t gm1)
{
    float foot = 1e30f, lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f, x, z, floor_y = -1e30f, gap;
    const char *e = getenv("BMAP_DROP");
    size_t i;
    int on_made = 0;

    if ((e != NULL && e[0] == '0') || c->nv <= v0) {
        return 0.0f;
    }
    for (i = v0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        foot = v->y < foot ? v->y : foot;
        lx = v->x < lx ? v->x : lx;
        hx = v->x > hx ? v->x : hx;
        lz = v->z < lz ? v->z : lz;
        hz = v->z > hz ? v->z : hz;
    }
    x = (lx + hx) * 0.5f;
    z = (lz + hz) * 0.5f;
    for (i = gm0; i < gm1 && i < c->ngt; i++) {
        const GTri *t = &c->gt[i];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]), w0, w1, w2, h;

        if (area == 0.0f || t->water || t->placed) {
            continue;
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
            continue;
        }
        h = w0 * a[1] + w1 * b[1] + w2 * cc[1];
        if (h <= foot + 0.05f && h > floor_y) {
            floor_y = h;
            on_made = t->made;
        }
    }
    gap = foot - floor_y;
    if (gap <= 0.05f || gap > DROP_MAX) {
        return 0.0f;
    }
    for (i = v0; i < c->nv; i++) {
        c->v[i].y -= gap;
    }
    for (i = g0; i < c->ngt; i++) {
        c->gt[i].p[0][1] -= gap;
        c->gt[i].p[1][1] -= gap;
        c->gt[i].p[2][1] -= gap;
    }
    if (getenv("BMAP_MODEL_LOG") != NULL) {
        fprintf(stderr, "bmap: dropped %.1f onto the floor at %.0f %.0f%s\n", (double)gap, (double)x, (double)z,
                on_made ? " (a builder's face)" : "");
    }
    return gap;
}

/* One placed model of a chunk, for stack_down: its vertices [v0, v1), its ground triangles [g0, g1), its foot and
 * middle as placed, and how far it has been set down. */
typedef struct { size_t v0, v1, g0, g1; float foot, x, z, drop; } Placed;

static int placed_foot_cmp(const void *a, const void *b)
{
    const float x = ((const Placed *)a)->foot, y = ((const Placed *)b)->foot;

    return x < y ? -1 : x > y;
}

/* Placed models stacked on placed models (Cold Storage's ice blocks: 11 high, stacked every 16 units, each standing
 * 2 over its placement): the game leaves a gap between each and the one under it, which the field's steep camera
 * hides.  The lowest first, each model is set down onto the top of a placed model under its middle when that top, as
 * it was placed, lay at most DROP_MAX under its foot; it goes down as far as that model went plus the gap, so the
 * stack touches.  The floor's own drop (drop_to_floor) has already been made. */
static void stack_down(Ctx *c, Placed *pl, unsigned n)
{
    unsigned j, k;
    size_t i;

    qsort(pl, n, sizeof *pl, placed_foot_cmp);
    for (j = 0; j < n; j++) {
        float best = -1e30f, bdrop = 0.0f, shift;
        const float foot0 = pl[j].foot;     /* (as placed: drop_to_floor's drop is already in pl[j].drop) */
        int on_made = 0;

        for (k = 0; k < j; k++) {
            for (i = pl[k].g0; i < pl[k].g1 && i < c->ngt; i++) {
                const GTri *t = &c->gt[i];
                const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
                const float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
                float w0, w1, w2, h;

                if (area == 0.0f || t->water) {
                    continue;
                }
                w0 = ((b[0] - pl[j].x) * (cc[2] - pl[j].z) - (b[2] - pl[j].z) * (cc[0] - pl[j].x)) / area;
                w1 = ((cc[0] - pl[j].x) * (a[2] - pl[j].z) - (cc[2] - pl[j].z) * (a[0] - pl[j].x)) / area;
                w2 = 1.0f - w0 - w1;
                if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
                    continue;
                }
                h = w0 * a[1] + w1 * b[1] + w2 * cc[1] + pl[k].drop;    /* (its top as it was placed) */
                if (h <= foot0 + 0.05f && h > best) {
                    best = h;
                    bdrop = pl[k].drop;
                    on_made = t->made;
                }
            }
        }
        if (best < -1e29f || foot0 - best <= 0.05f || foot0 - best > DROP_MAX) {
            continue;
        }
        shift = (foot0 - best) + bdrop - pl[j].drop;    /* (onto that top where it now is) */
        if (shift <= 0.0f) {
            continue;
        }
        for (i = pl[j].v0; i < pl[j].v1; i++) {
            c->v[i].y -= shift;
        }
        for (i = pl[j].g0; i < pl[j].g1 && i < c->ngt; i++) {
            c->gt[i].p[0][1] -= shift;
            c->gt[i].p[1][1] -= shift;
            c->gt[i].p[2][1] -= shift;
        }
        pl[j].drop += shift;
        if (getenv("BMAP_MODEL_LOG") != NULL) {
            fprintf(stderr, "bmap: stacked %.1f down onto the model under it at %.0f %.0f%s\n", (double)shift, (double)pl[j].x,
                    (double)pl[j].z, on_made ? " (a builder's face)" : "");
        }
    }
}

/* Cell chunk: ground model and its placed objects. */
/* Placements the map's data puts at the wrong height, set right for battles (the field's steep camera hides them).
 * Village Bridge (chunk 193): two of its four hedge planters (model 69) stand 8 over the street, the other two and
 * the 18 elsewhere stand on it.  Each entry: the chunk, the model, the placement's x and z as stored, its height. */
static const struct { unsigned chunk, id; s32 x, z; float y; } g_place_fix[] = {
    { 193u, 69u, -96 * 4096, -104 * 4096, 0.0f },
    { 193u, 69u, -104 * 4096, -56 * 4096, 0.0f },
};

static float placed_height(unsigned chunk, unsigned id, s32 x, s32 z, float y)
{
    size_t i;

    for (i = 0; i < sizeof g_place_fix / sizeof g_place_fix[0]; i++) {
        if (g_place_fix[i].chunk == chunk && g_place_fix[i].id == id && g_place_fix[i].x == x && g_place_fix[i].z == z) {
            return g_place_fix[i].y;
        }
    }
    return y;
}

static int add_chunk(Ctx *c, Area *ar, unsigned chunk, int cx, int cz)
{
    Blob b;
    Buf bb;
    Model md;
    float center[3];
    Aff base;
    char setkey[24];
    Blob *gs;
    u32 bmd, from, to, a, e;
    unsigned count, k;
    size_t gm0, gm1, v0, g0;
    int rc = 0;
    Placed *pl = NULL;
    unsigned npl = 0;

    if (arc_load(c, "a/0/0/8", chunk, &b) != 0) {
        return 0;
    }
    bb = bb_of(&b);
    center[0] = (float)cx * CELL_UNITS + CELL_UNITS / 2.0f;
    center[1] = 0.0f;
    center[2] = (float)cz * CELL_UNITS + CELL_UNITS / 2.0f;
    base = aff_identity();
    memcpy(base.t, center, sizeof center);
    gs = ground_set(c, ar->texset);
    snprintf(setkey, sizeof setkey, "g%u", ar->texset);
    bmd = rd32(bb, 4);
    gm0 = c->ngt;
    if (bmd < bb.n && gs != NULL && model_parse(sub(bb, bmd), &md) == 0) {
        char mkey[24];

        /* (a chunk's mesh can be remade too: "m" and the chunk's number) */
        snprintf(mkey, sizeof mkey, "m%05u", chunk);
        g_done = done_get_key(c, mkey, &md, setkey, bb_of(gs));
        if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
            fprintf(stderr, "bmap: mesh %s at %.0f %.0f%s\n", mkey, (double)center[0], (double)center[2],
                    g_done != NULL ? " completed" : "");
        }
        rc = add_model(c, &md, setkey, bb_of(gs), &base, 1, ar->ita.n > 0u ? &ar->ita : NULL);
        g_done = NULL;
        model_free(&md);
    }
    gm1 = c->ngt;
    if (rc != 0) {
        blob_free(&b);
        return rc;
    }
    if (bb.n >= 2u && bb.p[0] == 'N' && bb.p[1] == 'G') {
        from = 8; to = 12;
    } else if (bb.n >= 2u && bb.p[0] == 'G' && bb.p[1] == 'C') {
        from = 16; to = 20;
    } else {
        from = 12; to = 16;
    }
    if (!c->cur_far && from > 8u) {
        if (c->join_cur < 0) {      /* (research: a joined zone is scenery, not ground to walk on) */
            add_walk(c, bb, from == 16u ? 2u : 1u, cx, cz);
        }
    }
    a = rd32(bb, from);
    e = rd32(bb, to);
    if (e > a && e <= bb.n && ar->nb > 0u) {
        char bkey[40];

        snprintf(bkey, sizeof bkey, "b%d_%u", ar->indoor, ar->id);
        count = rd32(bb, a);
        pl = (Placed *)calloc(count ? count : 1u, sizeof *pl);
        for (k = 0; k < count && k < (e - a) / 16u; k++) {
            size_t at = a + 4u + (size_t)k * 16u;
            u32 id = rd16(bb, at + 14);
            unsigned mi;
            float t[3];
            Aff place;

            id = ((id & 0xFFu) << 8) | (id >> 8);
            for (mi = 0; mi < ar->nb && ar->bids[mi] != id; mi++) {
            }
            if (mi >= ar->nb) {
                if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {    /* research: a placement the area's set lacks */
                    fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f NOT IN THE AREA'S SET\n", ar->indoor, (unsigned)id,
                            (double)(center[0] + (float)rds32(bb, at) / 4096.0f), (double)(center[2] - (float)rds32(bb, at + 8) / 4096.0f));
                }
                continue;
            }
            t[0] = center[0] + (float)rds32(bb, at) / 4096.0f;
            t[1] = placed_height(chunk, id, rds32(bb, at), rds32(bb, at + 8), (float)rds32(bb, at + 4) / 4096.0f);
            t[2] = center[2] - (float)rds32(bb, at + 8) / 4096.0f;
            place = aff_yaw((float)rd16(bb, at + 12) / 65536.0f, t);
            c->obj++;
            /* (far chunks keep the picture: 40 tiles away it is a few pixels) */
            g_done = done_get(c, ar->indoor, (unsigned)id, &ar->bmodels[mi], bkey, bb_of(&ar->btex));
            if (getenv("BMAP_MODEL_LOG") != NULL && (!c->cur_far || strcmp(getenv("BMAP_MODEL_LOG"), "all") == 0)) {
                /* ("all": the far ones too: a census of what a zone places) */
                fprintf(stderr, "bmap: model b%d_%05u at %.0f %.0f y %.0f turn %u%s\n", ar->indoor, (unsigned)id, (double)t[0],
                        (double)t[2], (double)t[1], (unsigned)rd16(bb, at + 12), g_done != NULL ? " completed" : "");
            }
            v0 = c->nv;
            g0 = c->ngt;
            rc = add_model(c, &ar->bmodels[mi], bkey, bb_of(&ar->btex), &place, 2,
                           &ar->banims[mi]);   /* placed */
            g_done = NULL;
            if (rc == 0) {
                const float dropped = drop_to_floor(c, v0, g0, gm0, gm1);

                if (pl != NULL && c->nv > v0) {
                    Placed *q = &pl[npl++];
                    float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f, foot = 1e30f;
                    size_t i;

                    for (i = v0; i < c->nv; i++) {
                        foot = c->v[i].y < foot ? c->v[i].y : foot;
                        lx = c->v[i].x < lx ? c->v[i].x : lx;
                        hx = c->v[i].x > hx ? c->v[i].x : hx;
                        lz = c->v[i].z < lz ? c->v[i].z : lz;
                        hz = c->v[i].z > hz ? c->v[i].z : hz;
                    }
                    q->v0 = v0;
                    q->v1 = c->nv;
                    q->g0 = g0;
                    q->g1 = c->ngt;
                    q->foot = foot + dropped;       /* (as placed) */
                    q->x = (lx + hx) * 0.5f;
                    q->z = (lz + hz) * 0.5f;
                    q->drop = dropped;
                }
            }
            if (rc == 0) {
                rc = add_sub_model(c, ar, mi, bkey, t, (float)rd16(bb, at + 12) / 65536.0f);
            }
            if (rc != 0) {
                break;
            }
        }
    }
    if (rc == 0 && pl != NULL && npl > 1u && !c->cur_far) {
        stack_down(c, pl, npl);
    }
    free(pl);
    blob_free(&b);
    return rc;
}

/* ------------------------------------------------------------------ */
/* The cloud layer (outdoor battles)                                   */
/* ------------------------------------------------------------------ */

#define CLOUD_TEX 64            /* cells a side of the cloud picture (one texel a cell)       */
#define CLOUD_CELL 24.0f        /* map units a cell                                          */
#define CLOUD_UP 220.0f         /* the layer's height over the battle camera (map units)     */
#define CLOUD_TILT 0.17f        /* its horizon about 10 degrees under the camera's level      */
#define CLOUD_COVER 0.50f       /* the noise over which a cell is cloud: about two fifths of the sky */
#define CLOUD_DRIFT 120.0f      /* seconds for the clouds to drift one picture's width         */

static unsigned cloud_hash(unsigned x, unsigned y)
{
    unsigned h = x * 374761393u + y * 668265263u;

    h = (h ^ (h >> 13)) * 1274126177u;
    return h ^ (h >> 16);
}

/* Smooth noise on a 64-cell ring (tiles), 0..1, from a lattice `step` cells apart; `seed` picks the pattern. */
static float cloud_noise(int x, int y, int step, unsigned seed)
{
    const int n = CLOUD_TEX / step;
    const int gx = x / step, gy = y / step;
    const float fx = (float)(x % step) / (float)step, fy = (float)(y % step) / (float)step;
    float v[4];
    int k;

    for (k = 0; k < 4; k++) {
        const unsigned cx = (unsigned)((gx + (k & 1)) % n), cy = (unsigned)((gy + (k >> 1)) % n);

        v[k] = (float)(cloud_hash(cx + 17u * (unsigned)step + 7919u * seed, cy + 104729u * seed) & 0xFFFFu) / 65535.0f;
    }
    {
        const float sx = fx * fx * (3.0f - 2.0f * fx), sy = fy * fy * (3.0f - 2.0f * fy);
        const float a = v[0] + (v[1] - v[0]) * sx, b = v[2] + (v[3] - v[2]) * sx;

        return a + (b - a) * sy;
    }
}

/* The clouds over an outdoor battle: a picture of square cells (white where there is cloud, clear elsewhere), the
 * zone's own pattern, lit by the zone's light at the battle's hour (white at noon, warm at dusk, dim at night).  It
 * is held by a dome round the battle that no draw holds (BmapScene.sky_*): the renderers draw the dome first, each
 * of its pixels reading the picture where its line of sight meets a layer CLOUD_UP over the camera, at that
 * point's place on the map (bmap_sky_uv).  Returns the picture's texture, -1 on a failure, -2 with no ground. */
static int add_clouds(Ctx *c, float px, float pz, unsigned zone)
{
    BmapTexture *nt;
    TexRef *nr;
    float top = -1e30f, tint[3];
    unsigned i, x, y;
    int tex;
    u8 *px8;

    for (i = 0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        if (fabsf(v->x - px) < 256.0f && fabsf(v->z - pz) < 256.0f && v->y > top) {
            top = v->y;
        }
    }
    if (top < -1e29f) {
        return -2;
    }
    /* the picture */
    {
        size_t cap1 = c->tex_cap, cap2 = c->tex_cap;

        nt = (BmapTexture *)grow(c->tex, &cap1, c->ntex, sizeof *nt);
        if (nt == NULL) {
            return -1;
        }
        c->tex = nt;
        nr = (TexRef *)grow(c->texrefs, &cap2, c->ntex, sizeof *nr);
        if (nr == NULL) {
            return -1;
        }
        c->texrefs = nr;
        c->tex_cap = cap1;
    }
    px8 = (u8 *)malloc(CLOUD_TEX * CLOUD_TEX * 4u);
    if (px8 == NULL) {
        return -1;
    }
    for (y = 0; y < CLOUD_TEX; y++) {
        for (x = 0; x < CLOUD_TEX; x++) {
            /* two octaves: big banks of cloud with ragged edges */
            const float n = 0.7f * cloud_noise((int)x, (int)y, 16, zone + 1u)
                            + 0.3f * cloud_noise((int)x, (int)y, 4, zone + 1u);
            u8 *o = px8 + ((size_t)y * CLOUD_TEX + x) * 4u;

            o[0] = o[1] = o[2] = 255;
            o[3] = n > CLOUD_COVER ? 255 : 0;
        }
    }
    tex = (int)c->ntex;
    memset(&c->tex[tex], 0, sizeof c->tex[0]);
    c->tex[tex].w = CLOUD_TEX;
    c->tex[tex].h = CLOUD_TEX;
    c->tex[tex].rgba = px8;
    c->tex[tex].repeat_s = 1;
    c->tex[tex].repeat_t = 1;
    c->texrefs[tex].ent = -1;
    c->texrefs[tex].flags = 0;
    c->ntex++;
    /* the light: the zone's sun and sky at the battle's hour, never darker than a quarter */
    for (i = 0; i < 3u; i++) {
        float l = c->lights.col[0][i] + 0.35f + 0.25f * (float)c->lights.clear[i] / 255.0f;

        tint[i] = l < 0.25f ? 0.25f : l > 1.0f ? 1.0f : l;
    }
    {
        /* the dome: a ball of 12 by 8 faces (its size and place: bmap_place's, round the battle) */
        TriTag tag;
        int a, b, k, q;

        memset(&tag, 0, sizeof tag);
        tag.tex = tex;
        tag.alpha = 26;
        tag.cull = 0;
        tag.translucent = 1;
        tag.far = 1;
        c->obj++;
        for (b = 0; b < 8; b++) {
            for (a = 0; a < 12; a++) {
                float p[4][3];

                for (k = 0; k < 4; k++) {
                    const double lat = (double)(b + (k >> 1)) * 3.14159265358979 / 8.0;
                    const double lon = (double)(a + (k & 1)) * 3.14159265358979 / 6.0;

                    p[k][0] = px + 1000.0f * (float)(sin(lat) * cos(lon));
                    p[k][1] = top + 1000.0f * (float)cos(lat);
                    p[k][2] = pz + 1000.0f * (float)(sin(lat) * sin(lon));
                }
                for (k = 0; k < 2; k++) {
                    static const int tri[2][3] = { { 0, 1, 3 }, { 0, 3, 2 } };
                    BmapVertex bv[3];
                    float wp[3][3];

                    for (q = 0; q < 3; q++) {
                        const float *s = p[tri[k][q]];

                        memset(&bv[q], 0, sizeof bv[q]);
                        bv[q].x = s[0];
                        bv[q].y = s[1];
                        bv[q].z = s[2];
                        bv[q].r = (u8)(255.0f * tint[0]);
                        bv[q].g = (u8)(255.0f * tint[1]);
                        bv[q].b = (u8)(255.0f * tint[2]);
                        bv[q].a = (u8)(26u * 255u / 31u);
                        bv[q].obj = c->obj;
                        wp[q][0] = s[0];
                        wp[q][1] = s[1];
                        wp[q][2] = s[2];
                    }
                    if (add_tri_raw(c, bv, &tag, (const float (*)[3])wp, 0, 0) != 0) {
                        return -1;
                    }
                }
            }
        }
    }
    return tex;
}

/* ------------------------------------------------------------------ */
/* Black City and White Forest blocks                                  */
/* ------------------------------------------------------------------ */

static BmapWfbc g_wfbc;
static int g_wfbc_set;

void bmap_set_wfbc(const BmapWfbc *w)
{
    g_wfbc_set = w != NULL;
    if (w != NULL) {
        g_wfbc = *w;
    }
}

/* The field's own matrix (bmap_set_field_matrix): after the game's map replacement */
static BmapFieldMatrix g_fmat;
static int g_fmat_set;

void bmap_set_field_matrix(const BmapFieldMatrix *m)
{
    g_fmat_set = m != NULL;
    if (m != NULL) {
        g_fmat = *m;
    }
}

/* A whole archive member, malloc'd (NULL when missing). */
static u8 *wfbc_member(const char *path, u32 id, long *size)
{
    BwArcFile arc;
    long n;
    u8 *buf;

    *size = 0;
    if (bw_arc_open(&arc, path) != 0) {
        return NULL;
    }
    n = bw_arc_member_size(&arc, id);
    buf = n > 0 ? (u8 *)malloc((size_t)n) : NULL;
    if (buf != NULL && bw_arc_read_member(&arc, id, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = buf != NULL ? n : 0;
    return buf;
}

/* MATH_Rand32 (NitroSDK): the 64-bit linear congruence, the top word scaled
 * to max */
static u32 wfbc_rand(unsigned long long *x, u32 max)
{
    *x = 0x5D588B656C078965ULL * *x + 0x269EC3ULL;
    return max != 0u ? (u32)(((*x >> 32) * (unsigned long long)max) >> 32) : (u32)(*x >> 32);
}

int bmap_wfbc_grid(unsigned zone, const unsigned char *npc_ids, int n, unsigned player_id, BmapWfbc *out)
{
    long tsize = 0, rsize;
    u8 *table, *rec;
    u32 range = 1, id_sum = 0, rec_sum = 0;
    unsigned long long x;
    int i, gx, gz;

    if (zone != 0u && zone != 424u) {
        return -1;
    }
    /* the block table (sBlockTableMemberIds: 30 Black City, 31 White Forest):
     * an 8x8 layout of 2-byte cells (offsets, type), then u32 ids[type][16] */
    table = wfbc_member("a/1/5/4", zone == 0u ? 30u : 31u, &tsize);
    if (table == NULL || tsize < 128 + 64) {
        free(table);
        return -1;
    }
    /* FIELD_WFBC_BLOCK_InitRand */
    for (i = 0; i < n; i++) {
        rec = wfbc_member("a/1/5/4", npc_ids[i], &rsize);
        if (rec != NULL && rsize >= 0x30) {
            rec_sum += rd16((Buf){ rec, (size_t)rsize }, 0x2E);
        }
        free(rec);
        id_sum += npc_ids[i];
    }
    if (n > 0) {
        range = rec_sum + 2u;
    }
    x = player_id;
    memset(out, 0, sizeof *out);
    /* FIELD_WFBC_BLOCK_BuildGrid */
    for (gz = 0; gz < 8; gz++) {
        for (gx = 0; gx < 8; gx++) {
            u8 pos = table[(gz * 8 + gx) * 2], type = table[(gz * 8 + gx) * 2 + 1];
            int ox = pos & 15, oz = pos >> 4;

            out->type[gz][gx] = type;
            out->ox[gz][gx] = (unsigned char)ox;
            out->oz[gz][gx] = (unsigned char)oz;
            if (type == 0xFFu) {
                continue;
            }
            if (ox != 0 || oz != 0) {
                out->block[gz][gx] = out->block[gz - oz][gx - ox];
            } else {
                u32 variant = (u32)(u8)((u8)id_sum + (u8)(gx + gz)) / (u32)((gx + 3) + (gz + 1)) % 2u;
                u32 index = (u32)(n * 8) / 10u + wfbc_rand(&x, range);
                size_t at = 128u + ((size_t)type * 16u + (index >= 8u ? 7u : index) + variant * 8u) * 4u;

                out->block[gz][gx] = at + 4u <= (size_t)tsize ? (unsigned short)rd32((Buf){ table, (size_t)tsize }, at)
                                                              : 0u;
            }
        }
    }
    free(table);
    return 0;
}

int bmap_wfbc_full(unsigned zone, BmapWfbc *out)
{
    unsigned char ids[10];
    int i;

    for (i = 0; i < 10; i++) {
        ids[i] = (unsigned char)((zone == 0u ? 0 : 15) + i);
    }
    return bmap_wfbc_grid(zone, ids, 10, 0u, out);
}

/* The blocks on the grid cells of matrix cell (cx, cz): each block's walk
 * tiles over the cell's (LAND_DATA_PATCH_OverwriteAttr: a tile's word at
 * +0x14 of its 0x18 bytes), and at a block's origin its buildings
 * (LAND_DATA_PATCH_AddBuildModels: 16-byte entries as a chunk's, moved by
 * the cell's place in the chunk). */
static int add_wfbc(Ctx *c, Area *ar, const BmapWfbc *g, int cx, int cz)
{
    float center[2] = { (float)cx * CELL_UNITS + CELL_UNITS / 2.0f, (float)cz * CELL_UNITS + CELL_UNITS / 2.0f };
    WalkChunk *w = NULL;
    char bkey[40];
    unsigned i;
    int gx, gz, rc = 0;

    for (i = 0; i < c->nwalk; i++) {
        if (c->walk[i].cx == cx && c->walk[i].cz == cz) {
            w = &c->walk[i];
        }
    }
    snprintf(bkey, sizeof bkey, "b%d_%u", ar->indoor, ar->id);
    for (gz = cz * 4; gz < cz * 4 + 4 && gz < 8 && rc == 0; gz++) {
        for (gx = cx * 4; gx < cx * 4 + 4 && gx < 8 && rc == 0; gx++) {
            Blob b;
            Buf bb;
            u32 attr, bm, pw, tx, tz, k, count;
            int dx = (gx * 8) & 31, dz = (gz * 8) & 31;

            if (g->type[gz][gx] == 0xFFu || arc_load(c, "a/1/5/6", g->block[gz][gx], &b) != 0) {
                continue;
            }
            bb = bb_of(&b);
            attr = rd16(bb, 0);
            bm = rd16(bb, 2);
            pw = attr + 2u <= bb.n ? rd16(bb, attr) : 0u;
            for (tz = 0; w != NULL && pw != 0u && tz < 8u; tz++) {
                for (tx = 0; tx < 8u; tx++) {
                    size_t at = attr + 4u + ((g->ox[gz][gx] * 8u + tx) + (g->oz[gz][gx] * 8u + tz) * pw) * 0x18u + 0x14u;
                    u32 a, t;
                    u8 cls;

                    if (at + 4u > bb.n) {
                        continue;
                    }
                    a = rd32(bb, at) & 0x7FFFFFFFu;
                    t = a & 0xFFFFu;
                    cls = water_terrain(t) ? BMAP_TILE_WATER : (a >> 16) & 1u ? BMAP_TILE_BLOCKED : BMAP_TILE_OPEN;
                    w->cls[(dz + (int)tz) * 32 + dx + (int)tx] = (u8)(cls | ((a >> 16) & 4u ? BMAP_TILE_ENCOUNTER : 0u));
                }
            }
            if (g->ox[gz][gx] == 0u && g->oz[gz][gx] == 0u && bm + 4u <= bb.n && ar->nb > 0u) {
                count = rd32(bb, bm);
                for (k = 0; k < count && bm + 4u + (k + 1u) * 16u <= bb.n; k++) {
                    size_t at = bm + 4u + (size_t)k * 16u;
                    u32 id = rd16(bb, at + 14);
                    unsigned mi;
                    float t[3];
                    Aff place;

                    id = ((id & 0xFFu) << 8) | (id >> 8);
                    for (mi = 0; mi < ar->nb && ar->bids[mi] != id; mi++) {
                    }
                    if (mi >= ar->nb) {
                        continue;
                    }
                    t[0] = center[0] + (float)rds32(bb, at) / 4096.0f + (float)dx * TILE;
                    t[1] = (float)rds32(bb, at + 4) / 4096.0f;
                    t[2] = center[1] - (float)rds32(bb, at + 8) / 4096.0f + (float)dz * TILE;
                    place = aff_yaw((float)rd16(bb, at + 12) / 65536.0f, t);
                    c->obj++;
                    g_done = done_get(c, ar->indoor, (unsigned)ar->bids[mi], &ar->bmodels[mi], bkey, bb_of(&ar->btex));
                    rc = add_model(c, &ar->bmodels[mi], bkey, bb_of(&ar->btex), &place, 2, &ar->banims[mi]);
                    g_done = NULL;
                    if (rc == 0) {
                        rc = add_sub_model(c, ar, mi, bkey, t, (float)rd16(bb, at + 12) / 65536.0f);
                    }
                    if (rc != 0) {
                        break;
                    }
                }
            }
            blob_free(&b);
        }
    }
    return rc;
}

/* ------------------------------------------------------------------ */
/* Gym gimmick models                                                  */
/* ------------------------------------------------------------------ */

/* A joint animation (BCA0, as NNSi_G3dAnmCalcJntAnmNode reads it): the pose
 * at a whole frame, without interpolation between frames.  A key array holds
 * every frame, every second or every fourth; the frames between are the
 * mean of two keys or a 3:1 blend, up to the animation's last interpolated
 * frame, and the key after it past that. */
static void bca_pick(u32 info, unsigned frame, unsigned *k0, unsigned *k1, unsigned *w0)
{
    unsigned last = (info & 0x1FFF0000u) >> 16, rem;

    *w0 = 4u;
    if ((info & 0xC0000000u) == 0u) {
        *k0 = *k1 = frame;
    } else if (info & 0x40000000u) {
        if ((frame & 1u) == 0u) {
            *k0 = *k1 = frame >> 1;
        } else if (frame > last) {
            *k0 = *k1 = (last >> 1) + 1u;
        } else {
            *k0 = frame >> 1;
            *k1 = *k0 + 1u;
            *w0 = 2u;
        }
    } else if ((rem = frame & 3u) == 0u) {
        *k0 = *k1 = frame >> 2;
    } else if (frame > last) {
        *k0 = *k1 = (last >> 2) + rem;
    } else if (frame & 1u) {
        *k0 = (frame & 2u) ? (frame >> 2) + 1u : frame >> 2;
        *k1 = (frame & 2u) ? frame >> 2 : *k0 + 1u;
        *w0 = 3u;
    } else {
        *k0 = frame >> 2;
        *k1 = *k0 + 1u;
        *w0 = 2u;
    }
}

/* Translation or scale key `k`: s16 or fx32 by bit 29 of the info word;
 * `per` values a key (a scale key holds the scale and its inverse). */
static float bca_val(Buf a, u32 info, u32 off, unsigned k, unsigned per)
{
    return (info & 0x20000000u) ? (float)rds16(a, off + (size_t)k * per * 2u)
                                : (float)rds32(a, off + (size_t)k * per * 4u);
}

static float bca_track(Buf a, u32 info, u32 off, unsigned frame, unsigned per)
{
    unsigned k0, k1, w0;

    bca_pick(info, frame, &k0, &k1, &w0);
    return ((float)w0 * bca_val(a, info, off, k0, per) + (float)(4u - w0) * bca_val(a, info, off, k1, per)) /
           4.0f / 4096.0f;
}

/* One rotation key into a row-major 3x3.  Returns 1 when only two rows are
 * stored (the third is their cross product). */
static int bca_rot_key(Buf an, u32 rot3, u32 rot9, u32 data, float e[9])
{
    int k;

    memset(e, 0, 9u * sizeof(float));
    if (data & 0x8000u) {
        size_t at = (size_t)rot3 + (size_t)(data & 0x7FFFu) * 6u;
        unsigned head = rd16(an, at), pivot = head & 15u, pr, pc, n = 0u, q;
        float u = (float)rds16(an, at + 2u), v = (float)rds16(an, at + 4u);
        float vals[4];

        if (pivot >= 9u) {
            return 0;
        }
        pr = pivot / 3u;
        pc = pivot % 3u;
        vals[0] = u;
        vals[1] = v;
        vals[2] = (head & 0x20u) ? -v : v;
        vals[3] = (head & 0x40u) ? -u : u;
        e[pivot] = (head & 0x10u) ? -4096.0f : 4096.0f;
        for (q = 0; q < 9u; q++) {
            if (q / 3u != pr && q % 3u != pc) {
                e[q] = vals[n++];
            }
        }
        for (k = 0; k < 9; k++) {
            e[k] /= 4096.0f;
        }
        return 0;
    } else {
        size_t at = (size_t)rot9 + (size_t)(data & 0x7FFFu) * 10u;
        int q[5], packed;

        for (k = 0; k < 5; k++) {
            q[k] = rds16(an, at + (size_t)k * 2u);
        }
        for (k = 0; k < 5; k++) {
            e[k] = (float)(q[k] >> 3) / 4096.0f;
        }
        packed = q[4] & 7;
        packed = (q[0] & 7) | (packed << 3);
        packed = (q[1] & 7) | (packed << 3);
        packed = (q[2] & 7) | (packed << 3);
        packed = (q[3] & 7) | (packed << 3);
        e[5] = (float)((int)((unsigned)packed << 19) >> 19) / 4096.0f;
        return 1;
    }
}

static void rot_row_norm(float *r)
{
    float l = sqrtf(r[0] * r[0] + r[1] * r[1] + r[2] * r[2]);

    if (l > 0.0f) {
        r[0] /= l;
        r[1] /= l;
        r[2] /= l;
    }
}

static void rot_cross(float e[9])
{
    e[6] = e[1] * e[5] - e[2] * e[4];
    e[7] = e[2] * e[3] - e[0] * e[5];
    e[8] = e[0] * e[4] - e[1] * e[3];
}

/* The rotation at `frame` for a rotation track (info, off) or a constant key. */
static void bca_rot(Buf an, u32 rot3, u32 rot9, int constant, u32 info, u32 off, unsigned frame, float e[9])
{
    unsigned k0, k1, w0;
    float f[9];
    int c0, c1, k;

    if (constant) {
        if (bca_rot_key(an, rot3, rot9, info, e)) {
            rot_cross(e);
        }
        return;
    }
    bca_pick(info, frame, &k0, &k1, &w0);
    c0 = bca_rot_key(an, rot3, rot9, rd16(an, off + (size_t)k0 * 2u), e);
    if (w0 == 4u) {
        if (c0) {
            rot_cross(e);
        }
        return;
    }
    c1 = bca_rot_key(an, rot3, rot9, rd16(an, off + (size_t)k1 * 2u), f);
    for (k = 0; k < 9; k++) {
        e[k] = ((float)w0 * e[k] + (float)(4u - w0) * f[k]) / 4.0f;
    }
    rot_row_norm(e);
    rot_row_norm(e + 3);
    if (c0 || c1) {
        rot_cross(e);
    } else {
        rot_row_norm(e + 6);
    }
}

/* Poses the model's nodes from animation 0 of the BCA0 file `bca`, at
 * `frame` (-1: the last frame), and rebuilds the node world matrices.  A node
 * the animation does not list, or lists as unchanged, keeps its own value. */
static int model_pose(Model *md, Buf bca, int frame)
{
    Buf jnt, an;
    Dict d;
    unsigned nframes, nnode, k, i, pass, n;
    u32 rot3, rot9;
    Aff *loc;
    NodeSrt *srt;

    if (md->srt == NULL || md->parent == NULL || container_block(bca, "JNT0", &jnt) != 0 ||
        dict_parse(jnt, 8, &d) != 0 || d.count == 0u) {
        return -1;
    }
    an = sub(jnt, dict_off(&d, 0));
    nframes = rd16(an, 4);
    nnode = rd16(an, 6);
    rot3 = rd32(an, 12);
    rot9 = rd32(an, 16);
    if (nframes == 0u) {
        return -1;
    }
    if (frame < 0 || (unsigned)frame >= nframes) {
        frame = (int)nframes - 1;
    }
    srt = (NodeSrt *)malloc((md->nnodes ? md->nnodes : 1u) * sizeof *srt);
    loc = (Aff *)malloc((md->nnodes ? md->nnodes : 1u) * sizeof *loc);
    if (srt == NULL || loc == NULL) {
        free(srt);
        free(loc);
        return -1;
    }
    memcpy(srt, md->srt, md->nnodes * sizeof *srt);
    for (k = 0; k < nnode; k++) {
        size_t rec = rd16(an, 20u + (size_t)k * 2u), p = rec + 4u;
        u32 w = rd32(an, rec), fl = w & 0xFFFFFFu;
        unsigned node = w >> 24, ax;
        NodeSrt *s;

        if (node >= md->nnodes) {
            continue;
        }
        s = &srt[node];
        if (fl & 1u) {
            memset(s->t, 0, sizeof s->t);
            memset(s->rot, 0, sizeof s->rot);
            s->rot[0] = s->rot[4] = s->rot[8] = 1.0f;
            s->sc[0] = s->sc[1] = s->sc[2] = 1.0f;
            continue;
        }
        if ((fl & 6u) == 0u) {
            static const u32 cbit[3] = { 8u, 0x10u, 0x20u };

            for (ax = 0; ax < 3u; ax++) {
                if (fl & cbit[ax]) {
                    s->t[ax] = (float)rds32(an, p) / 4096.0f;
                    p += 4u;
                } else {
                    s->t[ax] = bca_track(an, rd32(an, p), rd32(an, p + 4u), (unsigned)frame, 1u);
                    p += 8u;
                }
            }
        } else if (fl & 2u) {
            memset(s->t, 0, sizeof s->t);
        }
        if ((fl & 0xC0u) == 0u) {
            if (fl & 0x100u) {
                bca_rot(an, rot3, rot9, 1, rd32(an, p), 0u, 0u, s->rot);
                p += 4u;
            } else {
                bca_rot(an, rot3, rot9, 0, rd32(an, p), rd32(an, p + 4u), (unsigned)frame, s->rot);
                p += 8u;
            }
        } else if (fl & 0x40u) {
            memset(s->rot, 0, sizeof s->rot);
            s->rot[0] = s->rot[4] = s->rot[8] = 1.0f;
        }
        if ((fl & 0x600u) == 0u) {
            static const u32 sbit[3] = { 0x800u, 0x1000u, 0x2000u };

            for (ax = 0; ax < 3u; ax++) {
                size_t q = p + (size_t)ax * 8u;

                s->sc[ax] = (fl & sbit[ax]) ? (float)rds32(an, q) / 4096.0f
                                            : bca_track(an, rd32(an, q), rd32(an, q + 4u), (unsigned)frame, 2u);
            }
        } else if (fl & 0x200u) {
            s->sc[0] = s->sc[1] = s->sc[2] = 1.0f;
        }
    }
    for (i = 0; i < md->nnodes; i++) {
        Aff r = aff_identity();
        int a, b;

        for (a = 0; a < 3; a++) {
            for (b = 0; b < 3; b++) {
                r.r[a][b] = srt[i].rot[a * 3 + b] * srt[i].sc[a];
            }
        }
        memcpy(r.t, srt[i].t, sizeof r.t);
        loc[i] = r;
        md->world[i] = r;
    }
    n = md->nnodes < 8u ? md->nnodes : 8u;
    for (pass = 0; pass < n; pass++) {
        for (i = 0; i < md->nnodes; i++) {
            if (md->parent[i] >= 0) {
                md->world[i] = aff_then(&loc[i], &md->world[md->parent[i]]);
            }
        }
    }
    free(srt);
    free(loc);
    return 0;
}

/* The models a gym's field gimmick adds on top of the map (bmap_gimmick.c:
 * curtains, doors, ...), in their initial state.  Each is a BMD0 from the
 * gimmick's archive, placed at its world position like a building. */
/* The field's 3D objects as they were when the battle began (bmap_live_set). */
#define LIVE_MAX 160
static BmapLive g_live[LIVE_MAX];
static unsigned g_live_n, g_live_zone = 0xFFFFFFFFu;

void bmap_live_set(unsigned zone, const BmapLive *list, unsigned n)
{
    n = n > LIVE_MAX ? LIVE_MAX : n;
    if (n > 0) {
        memcpy(g_live, list, n * sizeof *list);
    }
    g_live_zone = zone;
    g_live_n = n;
}

static volatile int g_mount_hidden;

void bmap_set_mount_hidden(int hidden)
{
    g_mount_hidden = hidden != 0;
}

int bmap_mount_hidden(void)
{
    return g_mount_hidden;
}

static int live_has(unsigned zone)
{
    return g_live_zone == zone && g_live_n > 0u;
}

/* The name of a model file's first model ("" when it has none). */
static void live_model_name(Buf f, char out[20])
{
    Buf mdl;
    Dict d;

    out[0] = '\0';
    if (container_block(f, "MDL0", &mdl) == 0 && dict_parse(mdl, 8, &d) == 0 && d.count != 0u) {
        char nm[17];

        dict_name(&d, 0, nm);
        memcpy(out, nm, 17);
    }
}

/* Models made for the field's steep camera, by name.  Such a model is not over its place: it lies to the north
 * of it and low, and the field's camera shows it over its place, hovering.  The battle's camera is low and
 * turns, so the model goes where the field's camera shows it (over its own place, up by its offset times the
 * tangent of that camera's pitch), and rises and falls as its first animation moves it.
 *   d6_ishi_big01   Chargestone Cave's floating stone (aletheia ov021 fldeff_d06denki.c) */
static int live_field_camera_model(const char *name)
{
    return strcmp(name, "d6_ishi_big01") == 0;
}

/* The marks the field draws over a character's head (aletheia ov021 fldeff_gyoe.c: the effect takes the character
 * and follows it), by name: the four models of that effect in the field effect archive (a/0/7/5, members 50 to 53).
 * The battle's map shows no characters, so it does not show a mark drawn for one: the "!" of the cutscene before a
 * battle (the rival in the player's bedroom, a trainer who has seen the player) hung in the room's air, as large as
 * a window.
 *   sisen_ef    "!"
 *   mark_hate   "?"
 *   mark_onpu   the note
 *   mark_ten    "..." */
static int live_character_mark(const char *name)
{
    return strcmp(name, "sisen_ef") == 0 || strcmp(name, "mark_hate") == 0 || strcmp(name, "mark_onpu") == 0 ||
           strcmp(name, "mark_ten") == 0;
}

/* They stand in the battle's map where the field drew them. */
static int add_live(Ctx *c, unsigned zone, float px, float pz)
{
    static BmapLive live[LIVE_MAX];
    unsigned n = live_has(zone) ? g_live_n : 0u, i, shown = 0;

    memcpy(live, g_live, sizeof live);
    for (i = 0; i < n; i++) {
        Buf mb = { live[i].mdl, live[i].mdl_n }, tb = { live[i].tex, live[i].tex_n };
        Model md;
        char setkey[40], name[20];
        Aff place = aff_identity();
        int rc, fieldcam;
        unsigned a;
        u32 pose;
        size_t v0, k;

        if (mb.p == NULL || model_parse(mb, &md) != 0) {
            continue;
        }
        live_model_name(mb, name);
        if (live_character_mark(name)) {
            if (getenv("BMAP_PLACE_LOG") != NULL) {
                fprintf(stderr, "bmap: live %s is a character's mark: not shown\n", name);
            }
            continue;
        }
        fieldcam = live_field_camera_model(name) && live[i].field_tan > 0.0f;
        if (fieldcam && c->bob_n == 0u && live[i].nanim > 0u && live[i].anim[0].n >= 4u && memcmp(live[i].anim[0].p, "BCA0", 4) == 0) {
            /* its first animation's rise, a value a frame: the model is posed at each frame and built aside;
             * how much higher its lowest corner lies than at frame 0 is that frame's rise */
            Buf ab = { live[i].anim[0].p, live[i].anim[0].n }, jnt;
            unsigned nf = 0, f;
            float y0 = 0.0f;

            if (container_block(ab, "JNT0", &jnt) == 0) {
                Dict dj;

                if (dict_parse(jnt, 8, &dj) == 0 && dj.count != 0u) {
                    nf = rd16(sub(jnt, dict_off(&dj, 0)), 4);
                }
            }
            nf = nf > BMAP_BOB_MAX ? BMAP_BOB_MAX : nf;
            for (f = 0; f < nf; f++) {
                size_t sv = c->nv, st = c->ntag, sg = c->ngt;
                float lo = 1e30f;
                Aff at = aff_identity();

                model_pose(&md, ab, (int)f);
                if (add_model(c, &md, "Lbob", tb.p != NULL ? tb : mb, &at, 0, NULL) != 0) {
                    break;
                }
                for (k = sv; k < c->nv; k++) {
                    lo = fminf(lo, c->v[k].y);
                }
                c->nv = sv;
                c->ntag = st;
                c->ngt = sg;
                if (f == 0u) {
                    y0 = lo;
                }
                c->bob_y[f] = lo - y0;
            }
            c->bob_n = f;
        }
        /* the pose: each joint animation at the frame the field had it on (a model that rises and falls by
         * itself here starts from its animation's first frame) */
        pose = 0u;
        for (a = 0; a < live[i].nanim; a++) {
            Buf ab = { live[i].anim[a].p, live[i].anim[a].n };

            if (ab.p != NULL && ab.n >= 4u && memcmp(ab.p, "BCA0", 4) == 0) {
                const int fr = fieldcam && a == 0u ? 0 : live[i].anim[a].frame;

                model_pose(&md, ab, fr);
                pose = (pose ^ (u32)(a + 1u) ^ ((u32)fr << 8)) * 16777619u;   /* (which animation at which frame) */
            }
        }
        memcpy(place.t, live[i].t, sizeof place.t);
        memcpy(place.r, live[i].r, sizeof place.r);
        snprintf(setkey, sizeof setkey, "L%p", (const void *)(tb.p != NULL ? tb.p : mb.p));
        c->cur_far = (u8)(fabsf(live[i].t[0] - px) > NEAR_REACH || fabsf(live[i].t[2] - pz) > NEAR_REACH);
        c->obj++;
        v0 = c->nv;
        c->cur_bob = (u8)(fieldcam && c->bob_n > 1u);
        /* the Pokemon the player surfs on (fldeff_namipoke.c: a/0/7/5 member 0x31 "sea_ride", its wake
         * 0x36 "shibuki01"): drawn where the field had it, under the player; bmap_place moves it under the
         * player's own Pokemon, and the renderers leave it out while that Pokemon is the one surfed on */
        c->cur_mount = (u8)(strcmp(name, "sea_ride") == 0 || strcmp(name, "shibuki01") == 0);
        if (strcmp(name, "sea_ride") == 0) {
            c->has_mount = 1;
            memcpy(c->mount_t, live[i].t, sizeof c->mount_t);
            c->mount_fwd[0] = live[i].r[2][0];    /* where the model's +z (its front) goes */
            c->mount_fwd[1] = live[i].r[2][2];
        }
        /* remade by its own name (a gym gimmick's curtain or door: add_gimmicks does the same); the key names the
         * model, not its pose, so its entry must hold for every pose the field may have it in */
        {
            char okey[24];

            snprintf(okey, sizeof okey, "o%s", name);
            g_done = name[0] == '\0' ? NULL : done_get_posed(c, okey, pose, &md, setkey, tb.p != NULL ? tb : mb);
        }
        {
            /* its texture animations at the frames the field had them on (a switch's pad, a rail's lit branch) */
            BldAnim ba;

            memset(&ba, 0, sizeof ba);
            ba.has_fixed = 1u;
            for (a = 0; a < live[i].nanim && ba.n < 4u; a++) {
                if (live[i].anim[a].p != NULL && live[i].anim[a].n >= 4u && memcmp(live[i].anim[a].p, "BTA0", 4) == 0) {
                    ba.bta[ba.n].p = live[i].anim[a].p;
                    ba.bta[ba.n].n = live[i].anim[a].n;
                    ba.fixed[ba.n] = live[i].anim[a].frame;
                    ba.n++;
                }
            }
            rc = add_model(c, &md, setkey, tb.p != NULL ? tb : mb, &place, 2, ba.n > 0u ? &ba : NULL);
        }
        g_done = NULL;
        c->cur_bob = 0;
        c->cur_mount = 0;
        if (rc == 0 && fieldcam && c->nv > v0) {
            float z0 = 1e30f, z1 = -1e30f, d;

            for (k = v0; k < c->nv; k++) {
                z0 = fminf(z0, c->v[k].z);
                z1 = fmaxf(z1, c->v[k].z);
            }
            d = live[i].t[2] - 0.5f * (z0 + z1);
            for (k = v0; k < c->nv; k++) {
                c->v[k].z += d;
                c->v[k].y += d * live[i].field_tan;
            }
        }
        model_free(&md);
        if (rc != 0) {
            return rc;
        }
        shown++;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            float lo[3] = { 1e30f, 1e30f, 1e30f }, hi[3] = { -1e30f, -1e30f, -1e30f };

            for (k = v0; k < c->nv; k++) {
                lo[0] = fminf(lo[0], c->v[k].x); hi[0] = fmaxf(hi[0], c->v[k].x);
                lo[1] = fminf(lo[1], c->v[k].y); hi[1] = fmaxf(hi[1], c->v[k].y);
                lo[2] = fminf(lo[2], c->v[k].z); hi[2] = fmaxf(hi[2], c->v[k].z);
            }
            fprintf(stderr, "bmap: live %s at %.0f %.0f %.0f, %u animations (first at frame %d)%s\n", name, (double)live[i].t[0],
                    (double)live[i].t[1], (double)live[i].t[2], live[i].nanim, live[i].nanim ? live[i].anim[0].frame : -1,
                    fieldcam ? ", made for the field's camera" : "");
            fprintf(stderr, "bmap: live %s: %u triangles, x %.1f to %.1f, y %.1f to %.1f, z %.1f to %.1f\n", name,
                    (unsigned)((c->nv - v0) / 3u), (double)lo[0], (double)hi[0], (double)lo[1], (double)hi[1], (double)lo[2], (double)hi[2]);
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: live objects: %u of %u shown in zone %u (noted for zone %u)\n", shown, n, zone, g_live_zone);
    }
    return 0;
}

/* The player's own place and height (bmap_set_rider): the lift under it stands at that height. */
static struct { float x, z, y; int has; } g_rider;

void bmap_set_rider(float x, float z, float y, int has)
{
    g_rider.x = x;
    g_rider.z = z;
    g_rider.y = y;
    g_rider.has = has;
}

static int add_gimmicks(Ctx *c, unsigned zone, float px, float pz)
{
    const BmapGimmickModel *gm;
    unsigned n = bmap_gimmick_models(zone, &gm), i;
    BmapGimmickFloor fl[24];
    const unsigned nfl = bmap_gimmick_floors(zone, fl, 24);

    for (i = 0; i < n; i++) {
        Blob mb, tb, ab, lb;
        Model md;
        char setkey[40], name[20], okey[24];
        float t[3];
        Aff place;
        int rc, lift_anim = -1;
        BldAnim ba;

        memset(&tb, 0, sizeof tb);
        if (arc_load(c, gm[i].arc, gm[i].model, &mb) != 0) {
            continue;
        }
        if (model_parse(bb_of(&mb), &md) != 0) {
            blob_free(&mb);
            continue;
        }
        if (gm[i].tex >= 0) {
            arc_load(c, gm[i].arc, (u32)gm[i].tex, &tb);
        }
        if (gm[i].anim >= 0 && arc_load(c, gm[i].arc, (u32)gm[i].anim, &ab) == 0) {
            model_pose(&md, bb_of(&ab), gm[i].frame);
            blob_free(&ab);
        }
        snprintf(setkey, sizeof setkey, "m%s_%d", gm[i].arc, gm[i].tex >= 0 ? gm[i].tex : (int)gm[i].model);
        t[0] = gm[i].x;
        t[1] = gm[i].y;
        t[2] = gm[i].z;
        {
            /* the lift the player rides: at the player's height (bmap_set_rider) */
            unsigned q;

            for (q = 0; q < nfl; q++) {
                const BmapGimmickFloor *f = &fl[q];
                const float x0 = (float)f->tx * 16.0f, x1 = x0 + (float)f->w * 16.0f;
                const float z0 = (float)f->tz * 16.0f, z1 = z0 + (float)f->d * 16.0f;

                if (f->lift && g_rider.has && gm[i].x >= x0 && gm[i].x < x1 && gm[i].z >= z0 && gm[i].z < z1
                    && g_rider.x >= x0 && g_rider.x < x1 && g_rider.z >= z0 && g_rider.z < z1
                    && (fabsf(f->y[0] - gm[i].y) < 1.0f || fabsf(f->y[1] - gm[i].y) < 1.0f)
                    && (fabsf(f->y[0] - g_rider.y) < 1.0f || fabsf(f->y[1] - g_rider.y) < 1.0f)) {
                    t[1] = fabsf(f->y[0] - g_rider.y) < 1.0f ? f->y[0] : f->y[1];
                }
            }
        }
        {
            /* a lift: the texture animation of its state (which of its arrow signs is lit), held at its first frame
             * as the gimmick holds it (bmap_gimmick_lift_anim) */
            unsigned q, li = 0;

            for (q = 0; q < nfl; q++) {
                const BmapGimmickFloor *f = &fl[q];
                const float x0 = (float)f->tx * 16.0f, x1 = x0 + (float)f->w * 16.0f;
                const float z0 = (float)f->tz * 16.0f, z1 = z0 + (float)f->d * 16.0f;

                if (!f->lift) {
                    continue;
                }
                if (gm[i].x >= x0 && gm[i].x < x1 && gm[i].z >= z0 && gm[i].z < z1
                    && (fabsf(f->y[0] - t[1]) < 1.0f || fabsf(f->y[1] - t[1]) < 1.0f)) {
                    lift_anim = bmap_gimmick_lift_anim(zone, li, gm[i].model, fabsf(f->y[0] - t[1]) >= 1.0f);
                }
                li++;
            }
        }
        memset(&ba, 0, sizeof ba);
        memset(&lb, 0, sizeof lb);
        if (lift_anim >= 0 && arc_load(c, gm[i].arc, (u32)lift_anim, &lb) == 0 && lb.n >= 4u && memcmp(lb.p, "BTA0", 4) == 0) {
            ba.has_fixed = 1u;
            ba.bta[0] = bb_of(&lb);
            ba.fixed[0] = 0;
            ba.n = 1u;
        }
        place = aff_yaw(gm[i].turns, t);
        c->cur_far = (u8)(fabsf(gm[i].x - px) > NEAR_REACH || fabsf(gm[i].z - pz) > NEAR_REACH);
        c->obj++;
        /* (remade by its own name, as the field's live object of the same model is: live_remade) */
        live_model_name(bb_of(&mb), name);
        snprintf(okey, sizeof okey, "o%s", name);
        g_done = done_get_key(c, okey, &md, setkey, bb_of(tb.p != NULL ? &tb : &mb));
        if (getenv("BMAP_MODEL_LOG") != NULL && !c->cur_far) {
            fprintf(stderr, "bmap: gimmick %s (%s %u) at %.0f %.0f%s\n", okey, gm[i].arc, (unsigned)gm[i].model, (double)t[0],
                    (double)t[2], g_done != NULL ? " completed" : "");
        }
        /* The textures are the model's own unless a separate set is named. */
        rc = add_model(c, &md, setkey, bb_of(tb.p != NULL ? &tb : &mb), &place, 2, ba.n > 0u ? &ba : NULL);   /* placed */
        g_done = NULL;
        model_free(&md);
        blob_free(&tb);
        blob_free(&mb);
        blob_free(&lb);
        if (rc != 0) {
            return rc;
        }
    }
    return 0;
}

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
    u8 *wenc[2];                /* ... and whether wild Pokemon appear on it there */
} Priv;

/* Water over the ground: a Pokemon stands on the water, never under it.  A
 * pond's surface is a see-through sheet over a solid one well below it
 * (the plane the water's sky reflection is drawn on: 48 units under
 * Striaton's, 120 under Icirrus's). */
#define WATER_MAX 160.0f

static float ground_at(const Priv *g, float x, float z, int *hit)
{
    int cx = (int)floorf(x / TILE) - g->gx0, cz = (int)floorf(z / TILE) - g->gz0;
    float lowest = 1e30f, found[64], wet[16], best;
    unsigned nf = 0, nw = 0, i, j;

    *hit = 0;
    if (cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh) {
        return 0.0f;
    }
    j = (unsigned)(cz * g->gw + cx);
    for (i = g->start[j]; i < g->start[j + 1u]; i++) {
        const GTri *t = &g->tri[g->idx[i]];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
        float w0, w1, w2;

        if (area == 0.0f || (t->placed && !g->has_ref)) {
            continue;                   /* a table top is no floor without a height to go by */
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 >= -1e-4f && w1 >= -1e-4f && w2 >= -1e-4f && nf < 64u) {
            float h = w0 * a[1] + w1 * b[1] + w2 * cc[1];

            if (t->water) {
                if (nw < 16u) {
                    wet[nw++] = h;
                }
                continue;
            }
            found[nf++] = h;
            if (h < lowest) {
                lowest = h;
            }
        }
    }
    best = -1e30f;
    if (g->has_ref) {
        /* the surface nearest the player's own height: a room's floor, not
         * the wall tops or a walkway above it */
        float bd = 1e30f;

        for (i = 0; i < nf; i++) {
            float dd = fabsf(found[i] - g->ref);

            if (dd < bd - 0.01f || (dd < bd + 0.01f && found[i] > best)) {
                bd = dd;
                best = found[i];
            }
        }
    } else {
        for (i = 0; i < nf; i++) {
            if (found[i] <= lowest + MAX_STEP && found[i] > best) {
                best = found[i];
            }
        }
    }
    if (nf == 0u && nw == 0u) {
        return 0.0f;
    }
    {
        /* the water over it, the highest within WATER_MAX (or the water
         * alone, nothing solid under it in the map) */
        float top = nf > 0u ? best : -1e30f;

        for (i = 0; i < nw; i++) {
            if (wet[i] > top && (nf == 0u || wet[i] - best <= WATER_MAX)) {
                top = wet[i];
            }
        }
        best = top;
    }
    *hit = 1;
    return best;
}

static void build_walk(Ctx *c, Priv *g)
{
    int x0 = 1 << 30, z0 = 1 << 30, x1 = -(1 << 30), z1 = -(1 << 30);
    size_t i;

    for (i = 0; i < c->nwalk; i++) {
        x0 = c->walk[i].cx < x0 ? c->walk[i].cx : x0;
        z0 = c->walk[i].cz < z0 ? c->walk[i].cz : z0;
        x1 = c->walk[i].cx > x1 ? c->walk[i].cx : x1;
        z1 = c->walk[i].cz > z1 ? c->walk[i].cz : z1;
    }
    if (c->nwalk == 0u) {
        return;
    }
    g->wx0 = x0 * 32;
    g->wz0 = z0 * 32;
    g->ww = (x1 - x0 + 1) * 32;
    g->wh = (z1 - z0 + 1) * 32;
    g->walk = (u8 *)calloc((size_t)g->ww * (size_t)g->wh, 1);    /* BMAP_TILE_NONE */
    if (g->walk == NULL) {
        return;
    }
    {
        int pl;
        size_t q;

        for (pl = 0; pl < 2; pl++) {
            g->wy[pl] = (float *)malloc((size_t)g->ww * (size_t)g->wh * sizeof(float));
            g->wenc[pl] = (u8 *)calloc((size_t)g->ww * (size_t)g->wh, 1);
            for (q = 0; g->wy[pl] != NULL && q < (size_t)g->ww * (size_t)g->wh; q++) {
                g->wy[pl][q] = TILE_NO_Y;
            }
        }
    }
    for (i = 0; i < c->nwalk; i++) {
        const WalkChunk *w = &c->walk[i];
        int r, pl;

        for (r = 0; r < 32; r++) {
            const size_t to = (size_t)((w->cz - z0) * 32 + r) * (size_t)g->ww + (size_t)((w->cx - x0) * 32);

            memcpy(&g->walk[to], &w->cls[r * 32], 32);
            for (pl = 0; pl < 2; pl++) {
                if (g->wy[pl] != NULL && g->wenc[pl] != NULL) {
                    memcpy(&g->wy[pl][to], &w->y[pl][r * 32], 32 * sizeof(float));
                    memcpy(&g->wenc[pl][to], &w->enc[pl][r * 32], 32);
                }
            }
        }
    }
}

static void build_ground(Ctx *c, BmapScene *s, float px, float pz)
{
    Priv *g = (Priv *)calloc(1, sizeof *g);
    float mnx = 1e30f, mnz = 1e30f, mxx = -1e30f, mxz = -1e30f;
    unsigned i, k, cells;
    unsigned *fill;
    int hit;

    if (g == NULL) {
        return;
    }
    s->priv = g;
    {
        /* (a builder's faces were surfaces for the placed models only: the battle's ground is the map's own, as it
         * was before they were kept) */
        size_t w = 0, r;

        for (r = 0; r < c->ngt; r++) {
            if (!c->gt[r].made) {
                c->gt[w++] = c->gt[r];
            }
        }
        c->ngt = w;
    }
    if (c->ngt > 0u) {
        GTri *t = (GTri *)realloc(c->gt, c->ngt * sizeof *t);     /* (the room it has left is given back) */

        c->gt = t != NULL ? t : c->gt;
    }
    g->tri = c->gt;                      /* ownership moves to the scene */
    g->ntri = (unsigned)c->ngt;
    c->gt = NULL;
    for (i = 0; i < g->ntri; i++) {
        for (k = 0; k < 3u; k++) {
            const float *p = g->tri[i].p[k];

            mnx = p[0] < mnx ? p[0] : mnx;
            mxx = p[0] > mxx ? p[0] : mxx;
            mnz = p[2] < mnz ? p[2] : mnz;
            mxz = p[2] > mxz ? p[2] : mxz;
        }
    }
    if (g->ntri == 0u) {
        return;
    }
    g->gx0 = (int)floorf(mnx / TILE);
    g->gz0 = (int)floorf(mnz / TILE);
    g->gw = (int)floorf(mxx / TILE) - g->gx0 + 1;
    g->gh = (int)floorf(mxz / TILE) - g->gz0 + 1;
    cells = (unsigned)(g->gw * g->gh);
    g->start = (unsigned *)calloc(cells + 1u, sizeof(unsigned));
    fill = (unsigned *)calloc(cells + 1u, sizeof(unsigned));
    if (g->start == NULL || fill == NULL) {
        free(fill);
        free(g->start);
        g->start = NULL;
        g->ntri = 0;
        return;
    }
    for (k = 0; k < 2u; k++) {
        unsigned total = 0;

        if (k == 1u) {
            unsigned acc = 0;

            for (i = 0; i < cells; i++) {
                unsigned n = g->start[i];

                g->start[i] = acc;
                acc += n;
            }
            g->start[cells] = acc;
            g->idx = (unsigned *)malloc((acc ? acc : 1u) * sizeof(unsigned));
            if (g->idx == NULL) {
                free(fill);
                free(g->start);
                g->start = NULL;
                g->ntri = 0;
                return;
            }
        }
        for (i = 0; i < g->ntri; i++) {
            const GTri *t = &g->tri[i];
            float lx = 1e30f, hx = -1e30f, lz = 1e30f, hz = -1e30f;
            int x0, x1, z0, z1, x, z;

            for (total = 0; total < 3u; total++) {
                lx = t->p[total][0] < lx ? t->p[total][0] : lx;
                hx = t->p[total][0] > hx ? t->p[total][0] : hx;
                lz = t->p[total][2] < lz ? t->p[total][2] : lz;
                hz = t->p[total][2] > hz ? t->p[total][2] : hz;
            }
            x0 = (int)floorf(lx / TILE) - g->gx0;
            x1 = (int)floorf(hx / TILE) - g->gx0;
            z0 = (int)floorf(lz / TILE) - g->gz0;
            z1 = (int)floorf(hz / TILE) - g->gz0;
            for (z = z0; z <= z1; z++) {
                for (x = x0; x <= x1; x++) {
                    unsigned j = (unsigned)(z * g->gw + x);

                    if (k == 0u) {
                        g->start[j]++;
                    } else {
                        g->idx[g->start[j] + fill[j]++] = i;
                    }
                }
            }
        }
    }
    free(fill);
    g->fallback = ground_at(g, px, pz, &hit);
    build_walk(c, g);
}

float bmap_ground_y(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int hit;
    float h;

    if (g == NULL || g->start == NULL) {
        return 0.0f;
    }
    h = ground_at(g, x, z, &hit);
    return hit ? h : g->fallback;
}

void bmap_set_ref(BmapScene *s, float y)
{
    Priv *g = (Priv *)s->priv;

    if (g != NULL) {
        g->has_ref = 1;
        g->ref = y;
    }
}

static float surface_below(const BmapScene *s, float x, float z, float y, int placed, int *hit)
{
    const Priv *g = (const Priv *)s->priv;
    float best = -1e30f;
    int cx, cz;
    unsigned i, j;

    *hit = 0;
    if (g == NULL || g->start == NULL) {
        return 0.0f;
    }
    cx = (int)floorf(x / TILE) - g->gx0;
    cz = (int)floorf(z / TILE) - g->gz0;
    if (cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh) {
        return 0.0f;
    }
    j = (unsigned)(cz * g->gw + cx);
    for (i = g->start[j]; i < g->start[j + 1u]; i++) {
        const GTri *t = &g->tri[g->idx[i]];
        const float *a = t->p[0], *b = t->p[1], *cc = t->p[2];
        float area = (b[0] - a[0]) * (cc[2] - a[2]) - (b[2] - a[2]) * (cc[0] - a[0]);
        float w0, w1, w2, h;

        if (area == 0.0f || t->water || (t->placed && !placed)) {
            continue;
        }
        w0 = ((b[0] - x) * (cc[2] - z) - (b[2] - z) * (cc[0] - x)) / area;
        w1 = ((cc[0] - x) * (a[2] - z) - (cc[2] - z) * (a[0] - x)) / area;
        w2 = 1.0f - w0 - w1;
        if (w0 < -1e-4f || w1 < -1e-4f || w2 < -1e-4f) {
            continue;
        }
        h = w0 * a[1] + w1 * b[1] + w2 * cc[1];
        if (h <= y + 0.5f && h > best) {
            best = h;
        }
    }
    if (best < -1e29f) {
        return 0.0f;
    }
    *hit = 1;
    return best;
}

float bmap_ground_below(const BmapScene *s, float x, float z, float y, int *hit)
{
    return surface_below(s, x, z, y, 0, hit);
}

float bmap_floor_below(const BmapScene *s, float x, float z, float y, int *hit)
{
    return surface_below(s, x, z, y, 1, hit);
}

void bmap_clear_ref(BmapScene *s)
{
    Priv *g = (Priv *)s->priv;

    if (g != NULL) {
        g->has_ref = 0;
    }
}

int bmap_tile(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int tx, tz;

    if (g == NULL || g->walk == NULL) {
        return BMAP_TILE_NONE;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return BMAP_TILE_NONE;
    }
    return g->walk[(size_t)tz * (size_t)g->ww + (size_t)tx] & 3;
}

int bmap_tile_height(const BmapScene *s, float x, float z, float *y)
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, pick = -1;
    size_t at;

    if (g == NULL || g->walk == NULL || g->wy[0] == NULL || g->wy[1] == NULL || g->wenc[0] == NULL || g->wenc[1] == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f && (pick < 0 || (g->wenc[pl][at] && !g->wenc[pick][at]))) {
            pick = pl;
        }
    }
    if (pick < 0) {
        return 0;
    }
    *y = g->wy[pick][at];
    return 1;
}

int bmap_tile_planes(const BmapScene *s, float x, float z, float y[2])
{
    const Priv *g = s != NULL ? (const Priv *)s->priv : NULL;
    int tx, tz, pl, n = 0;
    size_t at;

    if (g == NULL || g->walk == NULL || g->wy[0] == NULL || g->wy[1] == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    at = (size_t)tz * (size_t)g->ww + (size_t)tx;
    for (pl = 0; pl < 2; pl++) {
        if (g->wy[pl][at] > TILE_NO_Y * 0.5f) {
            y[n++] = g->wy[pl][at];
        }
    }
    return n;
}

int bmap_tile_encounter(const BmapScene *s, float x, float z)
{
    const Priv *g = (const Priv *)s->priv;
    int tx, tz;

    if (g == NULL || g->walk == NULL) {
        return 0;
    }
    tx = (int)floorf(x / TILE) - g->wx0;
    tz = (int)floorf(z / TILE) - g->wz0;
    if (tx < 0 || tz < 0 || tx >= g->ww || tz >= g->wh) {
        return 0;
    }
    return (g->walk[(size_t)tz * (size_t)g->ww + (size_t)tx] & BMAP_TILE_ENCOUNTER) != 0;
}

/* ------------------------------------------------------------------ */
/* Build                                                               */
/* ------------------------------------------------------------------ */

static const TriTag *g_sort_tags;

/* Orders by draw key; 0 when two triangles belong to the same draw. */
static int key_cmp(const TriTag *x, const TriTag *y)
{
    if (x->translucent != y->translucent) return (int)x->translucent - (int)y->translucent;
    if (x->tex != y->tex) return x->tex < y->tex ? -1 : 1;
    if (x->alpha != y->alpha) return (int)x->alpha - (int)y->alpha;
    if (x->cull != y->cull) return (int)x->cull - (int)y->cull;
    if (x->keep != y->keep) return (int)x->keep - (int)y->keep;
    if (x->far != y->far) return (int)x->far - (int)y->far;
    if (x->bb != y->bb) return x->bb - y->bb;
    if (x->uvanim != y->uvanim) return (int)x->uvanim - (int)y->uvanim;
    if (x->bob != y->bob) return (int)x->bob - (int)y->bob;
    if (x->mount != y->mount) return (int)x->mount - (int)y->mount;
    if (x->bb) {
        int k;

        for (k = 0; k < 3; k++) {
            if (x->pivot[k] != y->pivot[k]) return x->pivot[k] < y->pivot[k] ? -1 : 1;
        }
    }
    return 0;
}

static int cmp_tri(const void *pa, const void *pb)
{
    unsigned a = *(const unsigned *)pa, b = *(const unsigned *)pb;
    int r = key_cmp(&g_sort_tags[a], &g_sort_tags[b]);

    return r ? r : a < b ? -1 : a > b ? 1 : 0;
}

/* The triangles' numbers in draw order: a merge sort by key_cmp that keeps triangles of equal keys in their own
 * order.  cmp_tri is key_cmp with the triangle's number after it, a total order, so qsort with it had exactly one
 * answer, and it is this one.  qsort called cmp_tri through a pointer for each of its millions of comparisons,
 * which in the 64-bit build is a checked call: a third of a grassy route's build. */
static void sort_tris(unsigned *order, size_t n, const TriTag *tags)
{
    unsigned *tmp = (unsigned *)malloc((n ? n : 1u) * sizeof *tmp);
    unsigned *src = order, *dst = tmp;
    size_t w, i;

    if (tmp == NULL) {
        g_sort_tags = tags;
        qsort(order, n, sizeof(unsigned), cmp_tri);
        return;
    }
    /* runs of 16 by insertion (a later triangle moves only past greater keys) */
    for (i = 0; i < n; i += 16u) {
        const size_t e = i + 16u < n ? i + 16u : n;
        size_t k;

        for (k = i + 1u; k < e; k++) {
            const unsigned x = order[k];
            size_t m = k;

            while (m > i && key_cmp(&tags[order[m - 1u]], &tags[x]) > 0) {
                order[m] = order[m - 1u];
                m--;
            }
            order[m] = x;
        }
    }
    for (w = 16u; w < n; w *= 2u) {
        unsigned *t;

        for (i = 0; i < n; i += 2u * w) {
            const size_t mid = i + w < n ? i + w : n, end = i + 2u * w < n ? i + 2u * w : n;
            size_t a = i, b = mid, o = i;

            while (a < mid && b < end) {
                /* (the left run's triangle first unless the right one's key is smaller: equal keys keep their order) */
                dst[o++] = key_cmp(&tags[src[b]], &tags[src[a]]) < 0 ? src[b++] : src[a++];
            }
            while (a < mid) {
                dst[o++] = src[a++];
            }
            while (b < end) {
                dst[o++] = src[b++];
            }
        }
        t = src;
        src = dst;
        dst = t;
    }
    if (src != order) {
        memcpy(order, src, n * sizeof *order);
    }
    free(tmp);
}

/* The triangles of the builder to a scene's: sorted by draw, in the builder's own list (it becomes the scene's;
 * nothing is held twice), and their draws. */
static int finish(Ctx *c, BmapScene *s)
{
    size_t nt = c->ntag, i, nd = 0;
    unsigned *order = (unsigned *)malloc((nt ? nt : 1u) * sizeof(unsigned));
    BmapVertex *out;

    if (order == NULL) {
        return -1;
    }
    for (i = 0; i < nt; i++) {
        order[i] = (unsigned)i;
    }
    sort_tris(order, nt, c->tag);
    for (i = 0; i < nt; i++) {
        nd += i == 0u || key_cmp(&c->tag[order[i - 1u]], &c->tag[order[i]]) != 0;
    }
    if (c->v == NULL) {
        c->v = (BmapVertex *)malloc(sizeof *c->v);
    }
    s->d = (BmapDraw *)calloc(nd ? nd : 1u, sizeof(BmapDraw));
    if (c->v == NULL || s->d == NULL) {
        free(order);
        return -1;
    }
    s->nd = 0;
    for (i = 0; i < nt; i++) {
        const TriTag *t = &c->tag[order[i]];
        BmapDraw *d = s->nd ? &s->d[s->nd - 1u] : NULL;

        if (d == NULL || key_cmp(&c->tag[order[i - 1u]], t) != 0) {
            d = &s->d[s->nd++];
            d->tex = t->tex;
            d->first = (unsigned)(i * 3u);
            d->count = 0;
            d->alpha = t->alpha;
            d->cull = t->cull;
            d->translucent = t->translucent;
            d->billboard = (unsigned char)t->bb;
            d->far = t->far;
            d->uvanim = t->uvanim;
            d->bob = t->bob;
            d->mount = t->mount;
            d->keep = t->keep;
            memcpy(d->pivot, t->pivot, sizeof d->pivot);
        }
        d->count += 3u;
    }
    /* each triangle to its place, one ring of moves after the other (order[i] == i: in place) */
    for (i = 0; i < nt; i++) {
        BmapVertex first[3];
        size_t k = i;

        if (order[i] == i) {
            continue;
        }
        memcpy(first, &c->v[i * 3u], sizeof first);
        while (order[k] != i) {
            const size_t from = order[k];

            memcpy(&c->v[k * 3u], &c->v[from * 3u], sizeof first);
            order[k] = (unsigned)k;
            k = from;
        }
        memcpy(&c->v[k * 3u], first, sizeof first);
        order[k] = (unsigned)k;
    }
    free(order);
    out = (BmapVertex *)realloc(c->v, (nt ? nt * 3u : 1u) * sizeof *out);     /* (the room it has left is given back) */
    s->v = out != NULL ? out : c->v;
    c->v = NULL;
    s->nv = (unsigned)(nt * 3u);
    return 0;
}

static int u32_cmp(const void *a, const void *b)
{
    u32 x = *(const u32 *)a, y = *(const u32 *)b;

    return x < y ? -1 : x > y;
}

/*
 * Builds model `md`'s remade form into `d` (bmap_remade.h).  The model is
 * made as the map makes it, standing alone at its own place under the fixed
 * light, each triangle named ((draw command + 1) << 16) | its place in the
 * command's list; the builder gets its draws and its textures and says which
 * triangles it leaves out and which it adds.  Returns 1 when the builder
 * changed the model.  Research: BMAP_REMADE_DUMP=dir writes what it made as
 * dir/<name>.bmc (the record a comparison with an earlier build reads).
 */
static int remade_make(Done *d, const BmapRemade *e, Model *md, const char *setkey, Buf set)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    const Done *keep = g_done;
    Aff base = aff_identity();
    BmapScene t;
    RmBatch *bt = NULL;
    RmTri *tri = NULL;
    RmTex *tx = NULL;
    RmOut o;
    unsigned i, j, nb = 0;
    int rc, ok = 0;

    memset(&t, 0, sizeof t);
    memset(&o, 0, sizeof o);
    if (c == NULL) {
        return 0;
    }
    lights_fixed(&c->lights);
    c->obj = 1;
    g_done = NULL;
    g_research_ids = 1;
    rc = add_model(c, md, setkey, set, &base, 2, NULL);
    g_research_ids = 0;
    g_done = keep;
    if (rc != 0 || c->ntag == 0 || finish(c, &t) != 0) {
        goto out;
    }
    bt = (RmBatch *)calloc(t.nd ? t.nd : 1u, sizeof *bt);
    tri = (RmTri *)calloc(t.nv / 3u + 1u, sizeof *tri);
    tx = (RmTex *)calloc(c->ntex ? c->ntex : 1u, sizeof *tx);
    if (bt == NULL || tri == NULL || tx == NULL) {
        goto out;
    }
    for (i = 0; i < c->ntex; i++) {
        tx[i].w = c->tex[i].w;
        tx[i].h = c->tex[i].h;
        tx[i].rgba = c->tex[i].rgba;
    }
    for (i = 0; i < t.nd; i++) {
        const BmapDraw *dr = &t.d[i];
        unsigned n = dr->count / 3u * 3u;
        double sum[3] = { 0.0, 0.0, 0.0 };
        RmBatch *x;

        if (n == 0 || dr->first + n > t.nv) {
            continue;
        }
        x = &bt[nb++];
        x->tri = &tri[dr->first / 3u];
        x->n = n / 3u;
        x->tex = dr->tex;
        x->cull = dr->cull;
        x->bb = dr->billboard;
        memcpy(x->pivot, dr->pivot, sizeof x->pivot);
        for (j = 0; j < n; j++) {
            const BmapVertex *v = &t.v[dr->first + j];
            RmTri *q = &tri[(dr->first + j) / 3u];
            unsigned k = j % 3u;

            q->p[k][0] = v->x; q->p[k][1] = v->y; q->p[k][2] = v->z;
            q->uv[k][0] = v->u; q->uv[k][1] = v->v;
            q->crgb[k][0] = v->r; q->crgb[k][1] = v->g; q->crgb[k][2] = v->b;
            if (k == 0) {
                q->id = v->obj;
            }
            if (k == 2) {
                q->rgb[0] = (u8)(((unsigned)v[-2].r + v[-1].r + v->r) / 3u);
                q->rgb[1] = (u8)(((unsigned)v[-2].g + v[-1].g + v->g) / 3u);
                q->rgb[2] = (u8)(((unsigned)v[-2].b + v[-1].b + v->b) / 3u);
            }
            sum[0] += v->r; sum[1] += v->g; sum[2] += v->b;
        }
        for (j = 0; j < 3; j++) {
            x->rgb[j] = (u8)(sum[j] / (double)n);
        }
    }
    /* (research: BMAP_REMADE_IN=dir writes what the builder gets, dir/<name>.rmi, so a small tool can run the
     * builders on it alone in a second, without the game: tools/rmrun.c) */
    if (getenv("BMAP_REMADE_IN") != NULL) {
        char path[600];
        FILE *f;

        snprintf(path, sizeof path, "%s/%s.rmi", getenv("BMAP_REMADE_IN"), d->key);
        f = fopen(path, "wb");
        if (f != NULL) {
            u32 n2[2] = { nb, (u32)c->ntex };

            fwrite("RMI1", 1, 4, f);
            fwrite(n2, 4, 2, f);
            for (i = 0; i < (unsigned)c->ntex; i++) {
                int wh[2] = { tx[i].w, tx[i].h }, has = tx[i].rgba != NULL;

                fwrite(wh, 4, 2, f);
                fwrite(&has, 4, 1, f);
                if (has) {
                    fwrite(tx[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
                }
            }
            for (i = 0; i < nb; i++) {
                const RmBatch *x = &bt[i];
                u8 f8[8] = { x->cull, x->bb, x->rgb[0], x->rgb[1], x->rgb[2], 0, 0, 0 };

                fwrite(&x->n, 4, 1, f);
                fwrite(&x->tex, 4, 1, f);
                fwrite(f8, 1, 8, f);
                fwrite(x->pivot, 4, 3, f);
                for (j = 0; j < x->n; j++) {
                    const RmTri *q = &x->tri[j];
                    u8 c4[4] = { q->rgb[0], q->rgb[1], q->rgb[2], 0 };

                    fwrite(q->p, 4, 9, f);
                    fwrite(q->uv, 4, 6, f);
                    fwrite(&q->id, 4, 1, f);
                    fwrite(c4, 1, 4, f);
                }
            }
            fclose(f);
        }
    }
    if (e != NULL) {
        e->build(bt, nb, tx, (unsigned)c->ntex, e->opt, &o);
    }
    if (d->key[0] == 'm') {
        /* the things remade by their picture, wherever a chunk's mesh has it: each builder on its picture's draws */
        RmBatch *pb = (RmBatch *)calloc(nb ? nb : 1u, sizeof *pb);
        const BmapRemade *p;
        unsigned k;

        for (k = 0; pb != NULL && (p = bmap_remade_picture_at(k)) != NULL; k++) {
            const size_t len = strlen(p->name);
            unsigned npb = 0;

            for (i = 0; i < nb; i++) {
                const int ti = bt[i].tex;
                const int ent = ti >= 0 && (size_t)ti < c->ntex ? c->texrefs[ti].ent : -1;
                const char *bar = ent >= 0 && (size_t)ent < c->nents ? strchr(c->ents[ent].key, '|') : NULL;

                /* (the entry's key: "set|picture|palette") */
                if (bar != NULL && strncmp(bar + 1, p->name, len) == 0 && bar[1u + len] == '|') {
                    pb[npb++] = bt[i];
                }
            }
            if (npb != 0u) {
                p->build(pb, npb, tx, (unsigned)c->ntex, p->opt, &o);
            }
        }
        free(pb);
    }
    if (getenv("BMAP_REMADE_DUMP") != NULL) {
        fprintf(stderr, "bmap: remade %s: %u new, %u left out, %u turned, %u both sides, flags %u%s\n", d->key, o.ntri, o.ndrop,
                o.nturn, o.ntwo, o.flags, o.fail ? ", FAILED" : "");
    }
    if (o.fail || (o.ntri == 0 && o.ndrop == 0 && o.ntwo == 0 && o.nturn == 0 && o.flags == 0)) {
        goto out;
    }
    qsort(o.drop, o.ndrop, sizeof *o.drop, u32_cmp);
    qsort(o.two, o.ntwo, sizeof *o.two, u32_cmp);
    qsort(o.turn, o.nturn, sizeof *o.turn, u32_cmp);      /* (by the triangle's name, its first member) */
    d->flags = o.flags;
    d->ndrop = o.ndrop;
    d->drop = o.drop != NULL ? o.drop : (u32 *)calloc(1, sizeof(u32));
    d->ntri = o.ntri;
    d->tri = o.tri != NULL ? o.tri : (DoneTri *)calloc(1, sizeof(DoneTri));
    d->ntwo = o.ntwo;
    d->two = o.two != NULL ? o.two : (u32 *)calloc(1, sizeof(u32));
    d->nturn = o.nturn;
    d->turn = o.turn != NULL ? o.turn : (DoneTurn *)calloc(1, sizeof(DoneTurn));
    d->ntex = o.ntex;
    for (i = 0; i < (unsigned)o.ntex; i++) {
        d->tex[i].w = o.tex[i].w;
        d->tex[i].h = o.tex[i].h;
        d->tex[i].rgba = o.tex[i].rgba;
    }
    memset(&o, 0, sizeof o);            /* (its lists are the record's now) */
    ok = d->drop != NULL && d->tri != NULL && d->two != NULL && d->turn != NULL;
    if (ok && getenv("BMAP_REMADE_DUMP") != NULL) {
        char path[600];
        FILE *f;

        snprintf(path, sizeof path, "%s/%s.bmc", getenv("BMAP_REMADE_DUMP"), d->key);
        f = fopen(path, "wb");
        if (f != NULL) {
            u32 n5[5] = { (u32)d->ntex, d->ntwo, d->ndrop, d->nturn, d->ntri };

            fwrite("BMC2", 1, 4, f);
            fwrite(&d->flags, 4, 1, f);
            fwrite(n5, 4, 5, f);
            for (i = 0; i < (unsigned)d->ntex; i++) {
                int wh[2] = { d->tex[i].w, d->tex[i].h };
                u8 fl[4] = { 0, 0, 0, 0 };

                fwrite(wh, 4, 2, f);
                fwrite(fl, 1, 4, f);
                fwrite(d->tex[i].rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
            }
            fwrite(d->two, 4, d->ntwo, f);
            fwrite(d->drop, 4, d->ndrop, f);
            fwrite(d->turn, sizeof(DoneTurn), d->nturn, f);
            for (i = 0; i < d->ntri; i++) {
                const DoneTri *x = &d->tri[i];
                u8 f8[8] = { x->cull, x->lit, x->rgb[0], x->rgb[1], x->rgb[2], x->kind, x->alpha, 0 };

                fwrite(&x->src, 4, 1, f);
                fwrite(&x->tex, 4, 1, f);
                fwrite(f8, 1, 8, f);
                fwrite(x->p, 4, 9, f);
                fwrite(x->uv, 4, 6, f);
                fwrite(x->n, 4, 3, f);
            }
            fclose(f);
        }
    }
out:
    free(o.drop);
    free(o.two);
    free(o.turn);
    free(o.tri);
    for (i = 0; i < 8u; i++) {
        free(o.tex[i].rgba);
    }
    free(bt);
    free(tri);
    free(tx);
    free(t.v);
    free(t.d);
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    if (c->tex != NULL) {
        for (i = 0; i < c->ntex; i++) {
            free(c->tex[i].rgba);
        }
    }
    for (i = 0; i < c->narcs; i++) {
        bw_arc_close(&c->arcs[i].f);
    }
    free(c->ents);
    free(c->tex);
    free(c->texrefs);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->walk);
    for (i = 0; i < c->nuva; i++) {
        free(c->uva[i].m);
    }
    free(c->uva);
    free((void *)c->uva_key);
    free(c);
    return ok;
}

/* Research (BMAP_MODELS_DUMP=dir): every building model of the game, each
 * once, as the map builder makes it (its own place and facing, the fixed
 * light): the area packs of the open air (a/2/3/0, textures a/1/7/7) and of
 * the insides (a/2/2/9, a/1/7/6).  One file a model, b<inside>_<id>.bmd, in
 * the scene dump's format (bmap_place.c scene_dump), and a line a model in
 * models.tsv (inside, id, the first pack that holds it, how many packs do). */
static void research_models(const char *dir)
{
    int indoor;
    char path[600];
    FILE *list;

    snprintf(path, sizeof path, "%s/models.tsv", dir);
    list = fopen(path, "w");
    for (indoor = 0; indoor < 2; indoor++) {
        const char *arc = indoor ? "a/2/2/9" : "a/2/3/0", *tarc = indoor ? "a/1/7/6" : "a/1/7/7";
        Ctx *c0 = (Ctx *)calloc(1, sizeof *c0);
        ArcSlot *slot = c0 != NULL ? arc_get(c0, arc) : NULL;
        static unsigned short packs[65536];
        static unsigned short first[65536];
        unsigned member, count = slot != NULL ? slot->f.count : 0u, id;

        memset(packs, 0, sizeof packs);
        for (member = 0; member < count; member++) {
            Blob bfile, btex;
            Buf m;
            unsigned n, k;

            memset(&bfile, 0, sizeof bfile);
            memset(&btex, 0, sizeof btex);
            if (arc_load(c0, arc, member, &bfile) != 0) {
                continue;
            }
            arc_load(c0, tarc, member, &btex);
            m = bb_of(&bfile);
            n = m.n > 2u ? m.p[2] / 2u : 0u;
            for (k = 0; k < n; k++) {
                u32 def = rd32(m, 4u + k * 4u), file = rd32(m, 4u + (n + k) * 4u);
                Model md;
                Ctx *c;
                BmapScene t;
                Aff base = aff_identity();
                char key[32];
                FILE *f;
                unsigned i;

                if (file >= m.n || def + 2u > m.n) {
                    continue;
                }
                id = rd16(m, def);
                if (packs[id]++ != 0) {
                    continue;                       /* dumped from an earlier pack */
                }
                first[id] = (unsigned short)member;
                if (model_parse(sub(m, file), &md) != 0) {
                    continue;
                }
                c = (Ctx *)calloc(1, sizeof *c);
                if (c == NULL) {
                    continue;
                }
                lights_fixed(&c->lights);
                c->obj = 1;
                memset(&t, 0, sizeof t);
                snprintf(key, sizeof key, "r%d_%u", indoor, member);
                g_research_ids = 1;
                if (add_model(c, &md, key, bb_of(&btex), &base, 2, NULL) != 0 || c->ntag == 0 || finish(c, &t) != 0) {
                    g_research_ids = 0;
                    continue;
                }
                g_research_ids = 0;
                snprintf(path, sizeof path, "%s/b%d_%05u.bmd", dir, indoor, id);
                f = fopen(path, "wb");
                if (f != NULL) {
                    float hdr[6] = { 0 }, fog[2] = { 0 };
                    unsigned nt = (unsigned)c->ntex;
                    unsigned char pad[8] = { 0 };
                    int t0[2] = { 0, 0 };
                    static unsigned char grid[128 * 128];

                    fwrite("BMD1", 1, 4, f);
                    fwrite(hdr, sizeof(float), 6, f);
                    fwrite(&t.nv, 4, 1, f);
                    fwrite(&t.nd, 4, 1, f);
                    fwrite(&nt, 4, 1, f);
                    fwrite(pad, 1, 8, f);           /* clear, fog, fog_on, pad */
                    fwrite(fog, sizeof(float), 2, f);
                    for (i = 0; i < t.nv; i++) {
                        fwrite(&t.v[i].x, sizeof(float), 5, f);
                        fwrite(&t.v[i].r, 1, 4, f);
                        fwrite(&t.v[i].obj, 4, 1, f);
                    }
                    for (i = 0; i < t.nd; i++) {
                        const BmapDraw *d = &t.d[i];
                        unsigned char b[8] = { d->alpha, d->cull, d->translucent, d->billboard, d->far, d->grass, 0, 0 };

                        fwrite(&d->tex, 4, 1, f);
                        fwrite(&d->first, 4, 1, f);
                        fwrite(&d->count, 4, 1, f);
                        fwrite(b, 1, 8, f);
                        fwrite(d->pivot, sizeof(float), 3, f);
                    }
                    for (i = 0; i < nt; i++) {
                        const BmapTexture *x = &c->tex[i];
                        int wh[2] = { x->rgba != NULL ? x->w : 0, x->rgba != NULL ? x->h : 0 };
                        unsigned char b[4] = { x->repeat_s, x->repeat_t, x->flip_s, x->flip_t };

                        fwrite(wh, 4, 2, f);
                        fwrite(b, 1, 4, f);
                        if (wh[0] > 0 && wh[1] > 0) {
                            fwrite(x->rgba, 4, (size_t)wh[0] * (size_t)wh[1], f);
                        }
                    }
                    fwrite(t0, sizeof(int), 2, f);
                    fwrite(grid, 1, sizeof grid, f);
                    fclose(f);
                }
            }
        }
        for (id = 0; list != NULL && id < 65536u; id++) {
            if (packs[id] != 0) {
                fprintf(list, "%d\t%u\t%u\t%u\n", indoor, id, first[id], packs[id]);
            }
        }
    }
    if (list != NULL) {
        fclose(list);
    }
}

/*
 * The far coast closed.
 *
 * The map is a grid of cells 32 tiles (512 units) wide.  A cell of open sea is one sheet of water over its bed; a
 * cell of forest between places is one square of ground with trees on it; some cells hold nothing at all.  The
 * field's steep camera never looks across them.  A battle's low camera on an island does: it sees the sea end at a
 * cell's border, the sky through the cell that holds nothing, and beyond it a square of forest that hangs in the
 * air, 27 units over the water, with no side.  So, for a scene with a sea (the level see-through water that covers
 * the most ground, and the bed that covers the most under it):
 *   - where a sheet of water (and its bed) ends on the whole side of a cell and the next cell holds no level
 *     ground or water at all, the same sheet goes on over that cell, laid on as extend_sea lays it, cell after cell;
 *   - where far ground (TriTag.far: beyond the battle's own reach) over the sea's height has an edge on a cell's
 *     border and nothing level lies beside it across the border within 2 units of its height, it gets a cliff: from
 *     the edge down, in the map's own cliff pictures (the rim gake1_1 on the top 4 units, the rock gake01a under
 *     it in rows 12 high, of the picture's solid rows only: its last rows are a ragged see-through edge), 0.86
 *     as bright as the ground, seen from both sides.  The land keeps its levels: with lower solid ground beside
 *     it the cliff is that step's own, ends on that ground and stands upright on the border (the lower level's
 *     trees stand to the border: a leaning cliff would bury them); with the sea or nothing beside it the cliff
 *     goes down to the sea's bed and leans out as the map's own cliffs do (the rim 8 out, the rock 0.8 out a
 *     unit down), and where such a stretch ends it is closed: a mitre at an outer corner of the ground, else a
 *     face under the corner.  A map without those two pictures gets none.  Only the ground itself gets one,
 *     and only ground counts beside it: a level sheet whose picture is a cut-out (a tree's flat layers of
 *     leaves, a patch laid on the ground) is not ground, nor is a see-through one that is no water (a shadow).
 * Only the map's own mesh (object 0) counts and changes.  BMAP_NO_COAST: the scene as the map has it.
 */
#define COAST_CELL 512.0f
#define COAST_RIM 4.0f              /* a cliff's rim: the top of the side, map units */
#define COAST_RIM_OUT 8.0f          /* ... and how far it leans out (the map's own rims: 4 down, 8 out) */
#define COAST_ROW 12.0f             /* a row of the cliff's rock, map units down */
#define COAST_LEAN 0.8f             /* the rock leans out this far a unit down (the map's own: 10 down, 8 out) */

/* A stretch of far ground's edge that hangs open: along z at x = c (along_z) or along x at z = c, from t0 to t1,
 * at the height y; out: the way out of the ground, +1 or -1 along the other axis. */
typedef struct {
    int along_z;
    float c, t0, t1, y, out;
    float bottom;               /* where its cliff ends: the lower ground beside it, or the sea's bed */
    int upright;                /* a step down to lower ground: the cliff stands on the border */
    BmapVertex ref;
    TriTag tag;
} CoastSide;

typedef struct {
    int gx0, gz0, gw, gh;
    unsigned char *cov;         /* a cell holds level ground or water                */
    unsigned char *fill;        /* this step's sea in it: 1 the water, 2 the bed     */
    unsigned *start, *idx;      /* a cell's level triangles                          */
} CoastGrid;

static int coast_cell(const CoastGrid *g, float x, float z)
{
    const int cx = (int)floorf(x / COAST_CELL) - g->gx0, cz = (int)floorf(z / COAST_CELL) - g->gz0;

    return cx < 0 || cz < 0 || cx >= g->gw || cz >= g->gh ? -1 : cz * g->gw + cx;
}

static int coast_level(const Ctx *c, size_t i)
{
    const BmapVertex *v = &c->v[i * 3u];

    return c->tag[i].bb == 0 && v[0].obj == 0u && fabsf(v[1].y - v[0].y) <= 0.01f && fabsf(v[2].y - v[0].y) <= 0.01f
           && fabsf((v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z)) > 1e-3f;
}

static int coast_on_border(float t)
{
    return fabsf(t / COAST_CELL - roundf(t / COAST_CELL)) * COAST_CELL < 0.5f;
}

/* The ground of cell `cell` under (x, z): its highest solid level surface no higher than y + 2.  A level sheet whose
 * picture is a cut-out (`cut`: a tree's flat layers of leaves, a patch laid on the ground) is no ground; nor is a
 * see-through picture that is no water (a tree's shadow).  *water: water (a see-through sheet with a material alpha
 * under 31, as the loader tells water) lies over that ground there, or there is water and no ground (*found is then
 * the water's height).  0: nothing there. */
static int coast_below(const Ctx *c, const CoastGrid *g, const unsigned char *cut, int cell, float x, float z, float y, float *found,
                       int *water)
{
    unsigned k;
    int solid = 0, wet = 0;
    float sy = 0.0f, wy = 0.0f;

    for (k = g->start[cell]; k < g->start[cell + 1]; k++) {
        const size_t i = g->idx[k];
        const BmapVertex *v = &c->v[i * 3u];
        const float d = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
        const float w1 = ((x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (z - v[0].z)) / d;
        const float w2 = ((v[1].x - v[0].x) * (z - v[0].z) - (x - v[0].x) * (v[1].z - v[0].z)) / d;

        if (w1 < -1e-4f || w2 < -1e-4f || w1 + w2 > 1.0001f || v[0].y > y + 2.0f) {
            continue;
        }
        if (c->tag[i].translucent) {
            if (c->tag[i].alpha < 31u && (!wet || v[0].y > wy)) {
                wy = v[0].y;
                wet = 1;
            }
        } else if (!(c->tag[i].tex >= 0 && (size_t)c->tag[i].tex < (size_t)c->ntex && cut[c->tag[i].tex]) && (!solid || v[0].y > sy)) {
            sy = v[0].y;
            solid = 1;
        }
    }
    *found = solid ? sy : wy;
    *water = wet && (!solid || wy > sy);
    return solid || wet;
}

static int close_coast(Ctx *c)
{
    const size_t ntri0 = c->ntag;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, sea_y = 0.0f, bed_y = 0.0f, best;
    float *hy = NULL, *ha = NULL;
    size_t i, nh = 0, k, made_sea = 0, made_side = 0;
    CoastGrid g;
    int pass, rc = 0, cells, any, rock = -1, rim = -1;
    CoastSide *sd = NULL;
    unsigned char *cut = NULL;
    size_t nsd = 0, sdcap = 0;
    float rock_v = 0.0f;

    memset(&g, 0, sizeof g);
    if (getenv("BMAP_NO_COAST") != NULL) {
        return 0;
    }
    /* the sea and its bed: the level water that covers the most ground, the solid level ground that covers the most
     * under it */
    hy = (float *)malloc(64u * sizeof *hy);
    ha = (float *)calloc(64u, sizeof *ha);
    if (hy == NULL || ha == NULL) {
        goto out;
    }
    for (pass = 0; pass < 2; pass++) {
        nh = 0;
        memset(ha, 0, 64u * sizeof *ha);
        for (i = 0; i < ntri0; i++) {
            const BmapVertex *v = &c->v[i * 3u];
            const TriTag *t = &c->tag[i];
            const int water = t->translucent && t->alpha < 31u;
            float area;

            if (!coast_level(c, i) || (pass == 0 ? !water : (t->translucent || v[0].y >= sea_y - 0.01f || sea_y - v[0].y > WATER_MAX))) {
                continue;
            }
            area = 0.5f * fabsf((v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z));
            for (k = 0; k < nh && fabsf(hy[k] - v[0].y) > 0.01f; k++) {
            }
            if (k == nh && nh < 64u) {
                hy[nh++] = v[0].y;
            }
            if (k < nh) {
                ha[k] += area;
            }
            if (pass == 0) {
                for (k = 0; k < 3; k++) {
                    lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                    lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
                }
            }
        }
        for (best = 0.0f, k = 0; k < nh; k++) {
            if (ha[k] > best) {
                best = ha[k];
                *(pass == 0 ? &sea_y : &bed_y) = hy[k];
            }
        }
        if (best <= 0.0f) {
            if (pass == 0) {
                goto out;               /* (no sea: nothing to close) */
            }
            bed_y = sea_y;
        }
    }
    /* the grid, over everything level of the map's own mesh */
    for (i = 0; i < ntri0; i++) {
        if (coast_level(c, i)) {
            const BmapVertex *v = &c->v[i * 3u];

            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
            }
        }
    }
    g.gx0 = (int)floorf(lo[0] / COAST_CELL);
    g.gz0 = (int)floorf(lo[1] / COAST_CELL);
    g.gw = (int)ceilf(hi[0] / COAST_CELL) - g.gx0;
    g.gh = (int)ceilf(hi[1] / COAST_CELL) - g.gz0;
    cells = g.gw * g.gh;
    if (g.gw <= 0 || g.gh <= 0 || cells > 16384) {
        goto out;
    }
    g.cov = (unsigned char *)calloc((size_t)cells, 1);
    g.fill = (unsigned char *)calloc((size_t)cells, 1);
    g.start = (unsigned *)calloc((size_t)cells + 2u, sizeof *g.start);
    if (g.cov == NULL || g.fill == NULL || g.start == NULL) {
        rc = -1;
        goto out;
    }
    for (pass = 0; pass < 2; pass++) {          /* count, then fill: a level triangle in every cell its box touches */
        for (i = 0; i < ntri0; i++) {
            const BmapVertex *v = &c->v[i * 3u];
            int x0, x1, z0, z1, x, z;

            if (!coast_level(c, i)) {
                continue;
            }
            x0 = (int)floorf((fminf(v[0].x, fminf(v[1].x, v[2].x)) + 1.0f) / COAST_CELL) - g.gx0;
            x1 = (int)floorf((fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) - 1.0f) / COAST_CELL) - g.gx0;
            z0 = (int)floorf((fminf(v[0].z, fminf(v[1].z, v[2].z)) + 1.0f) / COAST_CELL) - g.gz0;
            z1 = (int)floorf((fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) - 1.0f) / COAST_CELL) - g.gz0;
            for (z = z0 < 0 ? 0 : z0; z <= z1 && z < g.gh; z++) {
                for (x = x0 < 0 ? 0 : x0; x <= x1 && x < g.gw; x++) {
                    const int cell = z * g.gw + x;

                    g.cov[cell] = 1;
                    if (pass == 0) {
                        g.start[cell + 1]++;
                    } else {
                        g.idx[g.start[cell]++] = (unsigned)i;
                    }
                }
            }
        }
        if (pass == 0) {
            for (k = 0; k < (size_t)cells; k++) {
                g.start[k + 1] += g.start[k];
            }
            g.idx = (unsigned *)malloc(((size_t)g.start[cells] + 1u) * sizeof *g.idx);
            if (g.idx == NULL) {
                rc = -1;
                goto out;
            }
        } else {
            for (k = (size_t)cells; k > 0; k--) {       /* (the fill moved each start to its end) */
                g.start[k] = g.start[k - 1];
            }
            g.start[0] = 0;
        }
    }
    /* the sea into the cells that hold nothing */
    for (pass = 0, any = 1; pass < 32 && any && rc == 0; pass++) {
        const size_t n = c->ntag;

        any = 0;
        for (i = 0; i < n && rc == 0; i++) {
            TriTag tag = c->tag[i];
            BmapVertex v[3];
            int water, e;
            float det, ax, az, bx, bz, ny;

            if (!coast_level(c, i)) {
                continue;
            }
            memcpy(v, &c->v[i * 3u], sizeof v);
            water = tag.translucent && tag.alpha < 31u;
            if (water ? fabsf(v[0].y - sea_y) > 0.01f : (tag.translucent || fabsf(v[0].y - bed_y) > 0.01f || bed_y >= sea_y)) {
                continue;               /* (the sea's own sheet and its bed only) */
            }
            ax = v[1].x - v[0].x; az = v[1].z - v[0].z;
            bx = v[2].x - v[0].x; bz = v[2].z - v[0].z;
            det = ax * bz - bx * az;
            ny = az * bx - ax * bz;
            for (e = 0; e < 3 && rc == 0; e++) {
                const BmapVertex p = v[e], q = v[(e + 1) % 3], r = v[(e + 2) % 3];
                const int along_z = fabsf(p.x - q.x) < 0.01f && coast_on_border(p.x);
                const int along_x = fabsf(p.z - q.z) < 0.01f && coast_on_border(p.z);
                const float a0 = along_z ? fminf(p.z, q.z) : fminf(p.x, q.x), a1 = along_z ? fmaxf(p.z, q.z) : fmaxf(p.x, q.x);
                float out[2] = { 0.0f, 0.0f }, s0;

                if (!along_z && !along_x) {
                    continue;
                }
                out[along_z ? 0 : 1] = (along_z ? r.x < p.x : r.z < p.z) ? COAST_CELL : -COAST_CELL;
                /* (the edge cell by cell: a sheet of open sea is often one square over several cells) */
                for (s0 = floorf((a0 + 0.5f) / COAST_CELL) * COAST_CELL; s0 + COAST_CELL <= a1 + 0.5f && rc == 0; s0 += COAST_CELL) {
                    BmapVertex cn[4], bv[3];
                    float wp[3][3];
                    int cell, tri, q2;

                    if (s0 < a0 - 0.5f) {
                        continue;
                    }
                    for (q2 = 0; q2 < 4; q2++) {        /* (the cell's square: on the border, then across it) */
                        const float t = (q2 == 0 || q2 == 3) ? s0 : s0 + COAST_CELL;
                        const float o = q2 < 2 ? 0.0f : 1.0f;
                        float dx, dz, s1, s2;

                        cn[q2] = p;
                        cn[q2].x = (along_z ? p.x : t) + out[0] * o;
                        cn[q2].z = (along_z ? t : p.z) + out[1] * o;
                        dx = cn[q2].x - v[0].x;
                        dz = cn[q2].z - v[0].z;
                        s1 = (dx * bz - bx * dz) / det;
                        s2 = (ax * dz - dx * az) / det;
                        /* (the texture goes on as the triangle lays it) */
                        cn[q2].u = v[0].u + s1 * (v[1].u - v[0].u) + s2 * (v[2].u - v[0].u);
                        cn[q2].v = v[0].v + s1 * (v[1].v - v[0].v) + s2 * (v[2].v - v[0].v);
                    }
                    cell = coast_cell(&g, 0.5f * (cn[0].x + cn[2].x), 0.5f * (cn[0].z + cn[2].z));
                    if (cell < 0 || g.cov[cell] || (g.fill[cell] & (water ? 1 : 2)) != 0) {
                        continue;
                    }
                    g.fill[cell] |= (unsigned char)(water ? 1 : 2);
                    for (tri = 0; tri < 2 && rc == 0; tri++) {
                        float e1x, e1z, e2x, e2z;

                        bv[0] = cn[0];
                        bv[1] = tri == 0 ? cn[1] : cn[2];
                        bv[2] = tri == 0 ? cn[2] : cn[3];
                        e1x = bv[1].x - bv[0].x; e1z = bv[1].z - bv[0].z;
                        e2x = bv[2].x - bv[0].x; e2z = bv[2].z - bv[0].z;
                        if ((e1z * e2x - e1x * e2z) * ny < 0.0f) {      /* facing as the sheet it continues */
                            const BmapVertex sw = bv[1];

                            bv[1] = bv[2];
                            bv[2] = sw;
                        }
                        for (q2 = 0; q2 < 3; q2++) {
                            wp[q2][0] = bv[q2].x; wp[q2][1] = bv[q2].y; wp[q2][2] = bv[q2].z;
                        }
                        rc = add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0);
                        made_sea++;
                    }
                    any = 1;
                }
            }
        }
    }
    /* far ground's open edges on the cells' borders: a cliff down, where the map has the cliff's pictures */
    for (k = 0; k < (size_t)c->ntex; k++) {
        if (rock < 0 && strcmp(c->tex[k].name, "gake01a") == 0) {
            rock = (int)k;
        }
        if (rim < 0 && strcmp(c->tex[k].name, "gake1_1") == 0) {
            rim = (int)k;
        }
    }
    if (rock >= 0 && c->tex[rock].rgba != NULL && c->tex[rock].h > 0) {
        /* (the rock picture's solid rows: its last rows are a ragged, see-through edge) */
        int y, x;

        for (y = 0; y < c->tex[rock].h; y++) {
            for (x = 0; x < c->tex[rock].w && c->tex[rock].rgba[((size_t)y * (size_t)c->tex[rock].w + (size_t)x) * 4u + 3u] >= 128; x++) {
            }
            if (x < c->tex[rock].w) {
                break;
            }
        }
        rock_v = (float)y / (float)c->tex[rock].h;
    }
    /* the pictures that are cut-outs */
    cut = (unsigned char *)calloc((size_t)(c->ntex > 0 ? c->ntex : 1), 1);
    if (cut == NULL) {
        rc = -1;
    }
    for (k = 0; cut != NULL && k < (size_t)c->ntex; k++) {
        const BmapTexture *tx = &c->tex[k];
        long q;

        for (q = 0; tx->rgba != NULL && !cut[k] && q < (long)tx->w * tx->h; q++) {
            cut[k] = tx->rgba[(size_t)q * 4u + 3u] < 128;
        }
    }
    /* the open stretches, each a piece of a cell's border */
    for (i = 0; i < ntri0 && rc == 0 && rock >= 0 && rim >= 0 && rock_v > 0.2f; i++) {
        const TriTag tag = c->tag[i];
        BmapVertex v[3];
        int e;

        /* (the ground only: no cut-out picture, as coast_below tells ground) */
        if (!tag.far || tag.translucent || !coast_level(c, i) || c->v[i * 3u].y < sea_y + 2.0f
            || (tag.tex >= 0 && (size_t)tag.tex < (size_t)c->ntex && cut[tag.tex])) {
            continue;
        }
        memcpy(v, &c->v[i * 3u], sizeof v);
        for (e = 0; e < 3 && rc == 0; e++) {
            const BmapVertex p = v[e], q = v[(e + 1) % 3], r = v[(e + 2) % 3];
            const int along_z = fabsf(p.x - q.x) < 0.01f && coast_on_border(p.x);
            const int along_x = fabsf(p.z - q.z) < 0.01f && coast_on_border(p.z);
            const float a0 = along_z ? fminf(p.z, q.z) : fminf(p.x, q.x), a1 = along_z ? fmaxf(p.z, q.z) : fmaxf(p.x, q.x);
            float out[2] = { 0.0f, 0.0f }, s0;

            if (!along_z && !along_x) {
                continue;
            }
            out[along_z ? 0 : 1] = (along_z ? r.x < p.x : r.z < p.z) ? 1.0f : -1.0f;
            for (s0 = floorf((a0 + 0.5f) / COAST_CELL) * COAST_CELL; s0 < a1 - 0.5f && rc == 0; s0 += COAST_CELL) {    /* cell by cell */
                const float t0 = fmaxf(a0, s0), t1 = fminf(a1, s0 + COAST_CELL), tm = 0.5f * (t0 + t1);
                const float mx = (along_z ? p.x : tm) + out[0], mz = (along_z ? tm : p.z) + out[1];
                float found = 0.0f;
                CoastSide *ns;
                int cell, water = 0, hit, step;

                if (t1 - t0 < 1.0f) {
                    continue;
                }
                cell = coast_cell(&g, mx, mz);
                if (cell < 0) {
                    continue;           /* (the edge of everything loaded) */
                }
                hit = coast_below(c, &g, cut, cell, mx, mz, p.y, &found, &water);
                if ((hit && !water && fabsf(found - p.y) <= 2.0f) || p.y - bed_y < 2.0f) {
                    continue;           /* (the ground goes on across the border) */
                }
                /* (lower solid ground beside it: the step's own cliff, down to that ground; the sea or nothing: down
                 * to the bed) */
                step = hit && !water && found > bed_y + 0.5f;
                ns = (CoastSide *)grow(sd, &sdcap, nsd, sizeof *ns);
                if (ns == NULL) {
                    rc = -1;
                    break;
                }
                sd = ns;
                sd[nsd].along_z = along_z;
                sd[nsd].c = along_z ? p.x : p.z;
                sd[nsd].t0 = t0;
                sd[nsd].t1 = t1;
                sd[nsd].y = p.y;
                sd[nsd].out = out[along_z ? 0 : 1];
                sd[nsd].bottom = step ? found : bed_y;
                sd[nsd].upright = step;
                sd[nsd].ref = p;
                sd[nsd].tag = tag;
                nsd++;
            }
        }
    }
    /* each stretch its slope: the rim COAST_RIM down and COAST_RIM_OUT out, then the rock COAST_LEAN out a unit
     * down in rows COAST_ROW high, to the bed; its two ends closed */
    for (i = 0; i < nsd && rc == 0; i++) {
        const CoastSide *S = &sd[i];
        float dd[40], oo[40];           /* the slope's steps: how far down, how far out */
        int nstep = 0, end, j;

        dd[0] = oo[0] = 0.0f;
        dd[1] = fminf(COAST_RIM, S->y - S->bottom);
        oo[1] = S->upright ? 0.0f : COAST_RIM_OUT * dd[1] / COAST_RIM;
        nstep = 1;
        while (S->y - dd[nstep] > S->bottom + 0.25f && nstep < 38) {
            const float d = fminf(COAST_ROW, S->y - dd[nstep] - S->bottom);

            dd[nstep + 1] = dd[nstep] + d;
            oo[nstep + 1] = oo[nstep] + (S->upright ? 0.0f : COAST_LEAN * d);
            nstep++;
        }
        for (end = -1; end <= 1 && rc == 0; end++) {    /* -1 and 1: its ends (at t0, at t1); 0: the stretch itself */
            const float te = end < 0 ? S->t0 : S->t1, away = (float)end;
            int kind = 0;               /* an end: 0 a cap under the corner, 1 a mitre (an outer corner), 2 nothing */

            if (end != 0 && S->upright) {
                continue;               /* (an upright cliff has no ends to close) */
            }
            for (k = 0; end != 0 && k < nsd && kind == 0; k++) {
                const CoastSide *T = &sd[k];

                if (k == i || fabsf(T->y - S->y) > 0.01f || T->upright) {
                    continue;
                }
                if (T->along_z == S->along_z && fabsf(T->c - S->c) < 0.5f && T->out == S->out
                    && fabsf((end < 0 ? T->t1 : T->t0) - te) < 0.5f) {
                    kind = 2;           /* (the stretch goes on) */
                } else if (T->along_z != S->along_z && fabsf(T->c - te) < 0.5f && T->out == away
                           && fabsf((S->out > 0.0f ? T->t1 : T->t0) - S->c) < 0.5f) {
                    kind = 1;
                }
            }
            if (kind == 2) {
                continue;
            }
            for (j = 0; j < nstep && rc == 0; j++) {
                const float us = j == 0 ? 16.0f : 24.0f;
                TriTag st = S->tag;
                BmapVertex cn[4], bv[3];
                float wp[3][3];
                int q2, tri;

                st.tex = j == 0 ? rim : rock;
                st.alpha = 31;
                st.translucent = 0;
                st.cull = 0;
                st.uvanim = 0;
                for (q2 = 0; q2 < 4; q2++) {
                    /* the stretch: its two ends at this step, then at the next; an end: the slope's end and the
                     * point beside it (under the corner, or out along the border for a mitre), likewise */
                    const int lower = q2 >= 2, second = q2 == 1 || q2 == 2;
                    const float d = dd[j + lower], o = oo[j + lower];
                    float t, off;

                    if (end == 0) {
                        t = second ? S->t1 : S->t0;
                        off = o;
                    } else {
                        t = second && kind == 1 ? te + away * o : te;
                        off = second && kind == 0 ? 0.0f : o;
                    }
                    cn[q2] = S->ref;
                    cn[q2].x = S->along_z ? S->c + S->out * off : t;
                    cn[q2].z = S->along_z ? t : S->c + S->out * off;
                    cn[q2].y = S->y - d;
                    cn[q2].u = (end != 0 && second && kind == 0 ? te - away * o : t) / us;
                    cn[q2].v = j == 0 ? (lower ? 1.0f : 0.0f) : (lower ? rock_v * (dd[j + 1] - dd[j]) / COAST_ROW : 0.0f);
                    cn[q2].r = (unsigned char)(cn[q2].r * 0.86f);
                    cn[q2].g = (unsigned char)(cn[q2].g * 0.86f);
                    cn[q2].b = (unsigned char)(cn[q2].b * 0.86f);
                }
                for (tri = 0; tri < 2 && rc == 0; tri++) {
                    bv[0] = cn[0];
                    bv[1] = tri == 0 ? cn[1] : cn[2];
                    bv[2] = tri == 0 ? cn[2] : cn[3];
                    for (q2 = 0; q2 < 3; q2++) {
                        wp[q2][0] = bv[q2].x; wp[q2][1] = bv[q2].y; wp[q2][2] = bv[q2].z;
                    }
                    rc = add_tri(c, bv, &st, (const float (*)[3])wp, 0, 0);
                    made_side++;
                }
            }
        }
    }
    free(sd);
    free(cut);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: coast: the sea at %.1f over its bed at %.1f; %u triangles of sea into cells that hold nothing, %u of sides under far ground\n",
                (double)sea_y, (double)bed_y, (unsigned)made_sea, (unsigned)made_side);
    }
out:
    free(hy);
    free(ha);
    free(g.cov);
    free(g.fill);
    free(g.start);
    free(g.idx);
    return rc;
}


/*
 * The sea goes on past the map's edge.
 *
 * A map ends where its model ends: the pier's sea is one sheet 61 by 65
 * tiles, and beyond it there is nothing.  The field's steep camera never
 * sees that edge; the battle's low camera does.  So where water lies on the
 * edge of everything loaded (the scene's box), it is continued outward, far
 * past what a battle camera sees: the same surface at the same height, with
 * the same texture laid on as it was (so it joins without a seam and moves
 * with the map's own water), and the bed under it the same way (the
 * surface is see-through: without its bed the far sea had another colour).
 *
 * Water is what the loader already takes for water: a level see-through
 * sheet (material alpha under 31).  The bed is whatever has a level edge on
 * the same stretch of the box's side, up to WATER_MAX under the surface.
 * Land on the box's side is left as it is.  At a corner of the box with
 * water on both sides the two strips meet along the diagonal.
 */
#define SEA_REACH 8192.0f           /* map units past the edge: 512 tiles */

typedef struct { int side; float a, b, y; } SeaEdge;    /* a stretch of water on a side of the box */

/* The side of the box the edge (p, q) lies on: 0 west, 1 east, 2 north, 3 south; -1 none. */
static int sea_side(const BmapVertex *p, const BmapVertex *q, const float lo[2], const float hi[2])
{
    const float e = 0.5f;

    if (fabsf(p->x - lo[0]) < e && fabsf(q->x - lo[0]) < e) return 0;
    if (fabsf(p->x - hi[0]) < e && fabsf(q->x - hi[0]) < e) return 1;
    if (fabsf(p->z - lo[1]) < e && fabsf(q->z - lo[1]) < e) return 2;
    if (fabsf(p->z - hi[1]) < e && fabsf(q->z - hi[1]) < e) return 3;
    return -1;
}

/* Is the point t of a side under (or on: dy 0) a stretch of water of that side? */
static int sea_over(const SeaEdge *se, size_t n, int side, float t, float y, float dy)
{
    size_t i;

    for (i = 0; i < n; i++) {
        if (se[i].side == side && t >= se[i].a - 1.0f && t <= se[i].b + 1.0f && se[i].y - y >= -0.01f && se[i].y - y <= dy) {
            return 1;
        }
    }
    return 0;
}

static int extend_sea(Ctx *c)
{
    size_t ntri = c->ntag, i, nse = 0, cap = 0, made = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    SeaEdge *se = NULL;
    int e, rc = 0;

    for (i = 0; i < c->nv; i++) {
        const BmapVertex *v = &c->v[i];

        lo[0] = fminf(lo[0], v->x); hi[0] = fmaxf(hi[0], v->x);
        lo[1] = fminf(lo[1], v->z); hi[1] = fmaxf(hi[1], v->z);
    }
    /* the water on the box's sides */
    for (i = 0; i < ntri; i++) {
        const TriTag *t = &c->tag[i];
        const BmapVertex *v = &c->v[i * 3u];

        if (t->bb != 0 || !t->translucent || t->alpha >= 31u || fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f) {
            continue;
        }
        for (e = 0; e < 3; e++) {
            const BmapVertex *p = &v[e], *q = &v[(e + 1) % 3];
            int side = sea_side(p, q, lo, hi);
            SeaEdge *ns;

            if (side < 0) {
                continue;
            }
            ns = (SeaEdge *)grow(se, &cap, nse + 1u, sizeof *ns);
            if (ns == NULL) {
                free(se);
                return -1;
            }
            se = ns;
            se[nse].side = side;
            se[nse].a = side < 2 ? fminf(p->z, q->z) : fminf(p->x, q->x);
            se[nse].b = side < 2 ? fmaxf(p->z, q->z) : fmaxf(p->x, q->x);
            se[nse].y = p->y;
            nse++;
        }
    }
    /* every level edge on those stretches goes on outward: the water's own, and the bed's under it */
    for (i = 0; i < ntri && nse > 0 && rc == 0; i++) {
        TriTag tag = c->tag[i];
        BmapVertex v[3];
        int water;
        float det, ax, az, bx, bz, ny;

        memcpy(v, &c->v[i * 3u], sizeof v);
        if (tag.bb != 0) {
            continue;
        }
        water = tag.translucent && tag.alpha < 31u && fabsf(v[1].y - v[0].y) <= 0.01f && fabsf(v[2].y - v[0].y) <= 0.01f;
        if (!water && tag.translucent) {
            continue;               /* (a mist sheet, a light: not a bed) */
        }
        ax = v[1].x - v[0].x; az = v[1].z - v[0].z;
        bx = v[2].x - v[0].x; bz = v[2].z - v[0].z;
        det = ax * bz - bx * az;
        if (fabsf(det) < 1e-4f) {
            continue;               /* upright: no place on the ground to lay its texture by */
        }
        ny = az * bx - ax * bz;     /* the way it faces (its normal's height) */
        for (e = 0; e < 3 && rc == 0; e++) {
            BmapVertex p = v[e], q = v[(e + 1) % 3], bv[3], far_p, far_q;
            int side = sea_side(&p, &q, lo, hi), k, tri;
            float tp, tq, out[2] = { 0.0f, 0.0f }, wp[3][3];

            if (side < 0 || fabsf(p.y - q.y) > 0.01f) {
                continue;
            }
            tp = side < 2 ? p.z : p.x;
            tq = side < 2 ? q.z : q.x;
            if (!sea_over(se, nse, side, 0.5f * (tp + tq), p.y, water ? 0.01f : WATER_MAX)) {
                continue;
            }
            out[side < 2 ? 0 : 1] = side == 0 || side == 2 ? -SEA_REACH : SEA_REACH;
            far_p = p;
            far_q = q;
            far_p.x += out[0]; far_p.z += out[1];
            far_q.x += out[0]; far_q.z += out[1];
            /* an end at a corner of the box, with water on the other side there too: the far point goes
             * out both ways (the strip of the other side does the same and meets this one on the diagonal) */
            for (k = 0; k < 2; k++) {
                BmapVertex *end = k == 0 ? &p : &q, *far_end = k == 0 ? &far_p : &far_q;
                float t = side < 2 ? end->z : end->x;
                int lo_c = fabsf(t - lo[side < 2 ? 1 : 0]) < 0.5f, hi_c = fabsf(t - hi[side < 2 ? 1 : 0]) < 0.5f;
                int other = side < 2 ? (lo_c ? 2 : 3) : (lo_c ? 0 : 1);

                if ((lo_c || hi_c) && sea_over(se, nse, other, side < 2 ? end->x : end->z, end->y, water ? 0.01f : WATER_MAX)) {
                    if (side < 2) {
                        far_end->z += lo_c ? -SEA_REACH : SEA_REACH;
                    } else {
                        far_end->x += lo_c ? -SEA_REACH : SEA_REACH;
                    }
                }
            }
            /* the texture goes on as the triangle lays it: its place is linear over the ground */
            for (k = 0; k < 2; k++) {
                BmapVertex *f = k == 0 ? &far_p : &far_q;
                float dx = f->x - v[0].x, dz = f->z - v[0].z;
                float s1 = (dx * bz - bx * dz) / det, s2 = (ax * dz - dx * az) / det;

                f->u = v[0].u + s1 * (v[1].u - v[0].u) + s2 * (v[2].u - v[0].u);
                f->v = v[0].v + s1 * (v[1].v - v[0].v) + s2 * (v[2].v - v[0].v);
            }
            for (tri = 0; tri < 2 && rc == 0; tri++) {
                float e1x, e1z, e2x, e2z;

                if (tri == 0) {
                    bv[0] = p; bv[1] = q; bv[2] = far_q;
                } else {
                    bv[0] = p; bv[1] = far_q; bv[2] = far_p;
                }
                e1x = bv[1].x - bv[0].x; e1z = bv[1].z - bv[0].z;
                e2x = bv[2].x - bv[0].x; e2z = bv[2].z - bv[0].z;
                if ((e1z * e2x - e1x * e2z) * ny < 0.0f) {      /* facing as the triangle it continues */
                    BmapVertex sw = bv[1];

                    bv[1] = bv[2];
                    bv[2] = sw;
                }
                for (k = 0; k < 3; k++) {
                    wp[k][0] = bv[k].x; wp[k][1] = bv[k].y; wp[k][2] = bv[k].z;
                }
                rc = add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0);
                made++;
            }
        }
    }
    free(se);
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: sea: %u stretches of water on the map's edge, %u triangles added\n", (unsigned)nse, (unsigned)made);
    }
    return rc;
}

/*
 * The picture under the water goes on under the ground beside it.
 *
 * A pond is a see-through sheet over a hole in the ground, and well under it
 * (24 to 40 units in Pinwheel Forest) lies the picture of the sky it shows,
 * a level sheet as large as its part of the map: the textures the map's
 * makers named mizu_sita ("under the water").  The field's steep camera
 * always meets it.  The battle's low camera looks in under the pond's far
 * shore and past the picture's end, and the water had two colours with a
 * straight edge between them.  So the picture is continued, as it is laid,
 * into the cells beside it that the map's own floor covers, or water with
 * no ground of its own under it (another part of the pond); not where there
 * is neither, nor under water that has a bed (the sea), nor where another
 * floor lies under the picture (below a bridge, at a cliff's foot): it would
 * show there.  Where it ends for
 * good (the map's end) it stands up to just under the ground, seen from its
 * own side alone: a line of sight in under the last of the ground meets it.
 */
#define WPIC_CELL 64.0f
#define WPIC_STEPS 12               /* cells past its end: 768 map units */
#define WPIC_SAMPLE 16.0f
#define WPIC_DEEP 48.0f             /* the floor over it: at most this far up (the maps' ponds: 24 to 40) */

/* The file entry of triangle i's texture (its name is in the key); NULL: none, or a picture made here. */
static const TexEnt *tri_tex(const Ctx *c, size_t i)
{
    const int t = c->tag[i].tex;

    return t >= 0 && (size_t)t < c->ntex && c->texrefs[t].ent >= 0 && (size_t)c->texrefs[t].ent < c->nents ? &c->ents[c->texrefs[t].ent] : NULL;
}

static int tri_cutout(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return e != NULL && e->cutout;
}

static int water_picture(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return e != NULL && !c->tag[i].translucent && strstr(e->key, "|mizu_sita") != NULL && coast_level(c, i);
}

/* Is (x, z) inside the level triangle p0 p1 p2 (its corners' x and z)? */
static int level_over(float ax, float az, float bx, float bz, float cx, float cz, float x, float z)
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

static int spread_water_pictures(Ctx *c)
{
    const size_t ntri = c->ntag;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f }, *top = NULL, *wet = NULL, *low = NULL;
    int *src = NULL, *dist = NULL, *queue = NULL, gw, gh, sw, sh, n, head = 0, tail = 0, rc = 0, made = 0, k;
    size_t i, npic = 0;

    if (getenv("BMAP_NO_WATERSKY") != NULL) {
        return 0;
    }
    for (i = 0; i < ntri; i++) {
        if (water_picture(c, i)) {
            const BmapVertex *v = &c->v[i * 3u];

            npic++;
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
            }
        }
    }
    if (npic == 0u) {
        return 0;
    }
    for (k = 0; k < 2; k++) {
        lo[k] = (floorf(lo[k] / WPIC_CELL) - (float)WPIC_STEPS) * WPIC_CELL;
        hi[k] = (ceilf(hi[k] / WPIC_CELL) + (float)WPIC_STEPS) * WPIC_CELL;
    }
    gw = (int)((hi[0] - lo[0]) / WPIC_CELL + 0.5f);
    gh = (int)((hi[1] - lo[1]) / WPIC_CELL + 0.5f);
    n = gw * gh;
    sw = (int)((hi[0] - lo[0]) / WPIC_SAMPLE + 0.5f);
    sh = (int)((hi[1] - lo[1]) / WPIC_SAMPLE + 0.5f);
    if (n <= 0 || n > 1 << 20) {
        return 0;
    }
    src = (int *)malloc((size_t)n * sizeof *src);
    dist = (int *)calloc((size_t)n, sizeof *dist);
    queue = (int *)malloc((size_t)n * sizeof *queue);
    top = (float *)malloc((size_t)sw * (size_t)sh * sizeof *top);
    wet = (float *)malloc((size_t)sw * (size_t)sh * sizeof *wet);
    low = (float *)malloc((size_t)sw * (size_t)sh * sizeof *low);
    if (src == NULL || dist == NULL || queue == NULL || top == NULL || wet == NULL || low == NULL) {
        rc = -1;
        goto out;
    }
    for (k = 0; k < n; k++) {
        src[k] = -1;
    }
    for (k = 0; k < sw * sh; k++) {
        top[k] = wet[k] = -1e30f;
        low[k] = 1e30f;
    }
    /* the map's own solid ground, and water, over each place (not the pictures themselves, nor a cut-out: leaves) */
    for (i = 0; i < ntri; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        const float y = fminf(v[0].y, fminf(v[1].y, v[2].y));
        const float e1x = v[1].x - v[0].x, e1y = v[1].y - v[0].y, e1z = v[1].z - v[0].z;
        const float e2x = v[2].x - v[0].x, e2y = v[2].y - v[0].y, e2z = v[2].z - v[0].z;
        const float nx = e1y * e2z - e1z * e2y, nny = e1z * e2x - e1x * e2z, nz = e1x * e2y - e1y * e2x;
        float *over = t->translucent ? wet : top;
        int sx, sz;

        if (fabsf(nny) < 0.5f * sqrtf(nx * nx + nny * nny + nz * nz)) {     /* a wall, a cliff: no floor */
            continue;
        }
        if (t->bb != 0 || v[0].obj != 0u || water_picture(c, i) || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]
            || tri_cutout(c, i)) {
            continue;
        }
        for (sz = (int)fmaxf(0.0f, (z0 - lo[1]) / WPIC_SAMPLE - 1.0f); sz < sh && lo[1] + ((float)sz + 0.5f) * WPIC_SAMPLE <= z1; sz++) {
            for (sx = (int)fmaxf(0.0f, (x0 - lo[0]) / WPIC_SAMPLE - 1.0f); sx < sw && lo[0] + ((float)sx + 0.5f) * WPIC_SAMPLE <= x1; sx++) {
                if ((y > over[sz * sw + sx] || (!t->translucent && y < low[sz * sw + sx]))
                    && level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, lo[0] + ((float)sx + 0.5f) * WPIC_SAMPLE,
                                  lo[1] + ((float)sz + 0.5f) * WPIC_SAMPLE)) {
                    over[sz * sw + sx] = fmaxf(over[sz * sw + sx], y);
                    if (!t->translucent) {
                        low[sz * sw + sx] = fminf(low[sz * sw + sx], y);
                    }
                }
            }
        }
    }
    for (i = 0; i < ntri; i++) {
        if (water_picture(c, i)) {
            const BmapVertex *v = &c->v[i * 3u];

            for (k = 0; k < n; k++) {
                const float x = lo[0] + ((float)(k % gw) + 0.5f) * WPIC_CELL, z = lo[1] + ((float)(k / gw) + 0.5f) * WPIC_CELL;

                if ((src[k] < 0 || c->v[(size_t)src[k] * 3u].y < v[0].y)
                    && level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z)) {
                    src[k] = (int)i;
                }
            }
        }
    }
    for (k = 0; k < n; k++) {
        if (src[k] >= 0) {
            queue[tail++] = k;
        }
    }
    while (head < tail && rc == 0) {
        const int at = queue[head++];
        int d;

        for (d = 0; d < 4 && rc == 0; d++) {
            const int x = at % gw + (d == 0 ? 1 : d == 1 ? -1 : 0), z = at / gw + (d == 2 ? 1 : d == 3 ? -1 : 0), to = z * gw + x;
            BmapVertex ref[3], bv[3], q[4];
            TriTag tag;
            float wp[3][3], ax, az, bx, bz, det, ny, y, wall;
            const int in = x >= 0 && z >= 0 && x < gw && z < gh;
            int sx, sz, whole = in && dist[at] < WPIC_STEPS, e, tri;

            if (in && src[to] >= 0) {
                continue;
            }
            memcpy(ref, &c->v[(size_t)src[at] * 3u], sizeof ref);
            tag = c->tag[src[at]];
            y = ref[0].y;
            for (sz = z * 4; whole && sz < z * 4 + 4; sz++) {
                for (sx = x * 4; sx < x * 4 + 4; sx++) {
                    whole &= (top[sz * sw + sx] > y + 2.0f && low[sz * sw + sx] > y + 2.0f && top[sz * sw + sx] <= y + WPIC_DEEP)
                             || (top[sz * sw + sx] < -1e29f && wet[sz * sw + sx] > y + 2.0f && wet[sz * sw + sx] <= y + WPIC_DEEP);
                }
            }
            if (whole) {
                src[to] = src[at];
                dist[to] = dist[at] + 1;
                queue[tail++] = to;
            }
            ax = ref[1].x - ref[0].x; az = ref[1].z - ref[0].z;
            bx = ref[2].x - ref[0].x; bz = ref[2].z - ref[0].z;
            det = ax * bz - bx * az;
            ny = az * bx - ax * bz;
            if (!whole) {
                /* the wall: the lowest of the ground over this cell's side of the edge is its top (none there: no wall) */
                float up = 1e30f;
                int nothing = in;

                for (sz = z * 4; nothing && sz < z * 4 + 4; sz++) {
                    for (sx = x * 4; sx < x * 4 + 4; sx++) {
                        nothing &= top[sz * sw + sx] < -1e29f && wet[sz * sw + sx] < -1e29f;
                    }
                }
                if (!nothing) {
                    continue;               /* (the map goes on there) */
                }
                for (sz = at / gw * 4; sz < at / gw * 4 + 4; sz++) {
                    for (sx = at % gw * 4; sx < at % gw * 4 + 4; sx++) {
                        const int side = d == 0 ? sx == at % gw * 4 + 3 : d == 1 ? sx == at % gw * 4 : d == 2 ? sz == at / gw * 4 + 3 : sz == at / gw * 4;

                        if (side) {
                            const float t = top[sz * sw + sx] > -1e29f ? top[sz * sw + sx] : wet[sz * sw + sx];

                            up = fminf(up, t);
                        }
                    }
                }
                if (up < y + 2.5f || up > y + WPIC_DEEP) {
                    continue;
                }
                wall = up - 0.5f - y;
            } else {
                wall = 0.0f;
            }
            for (e = 0; e < 4; e++) {
                /* (a wall's corners: the edge's two ends on the picture, then the same two up; its picture goes on as if level) */
                const float ex = lo[0] + (float)(at % gw + (d == 0)) * WPIC_CELL, ez = lo[1] + (float)(at / gw + (d == 2)) * WPIC_CELL;
                const float px = whole ? lo[0] + (float)(x + (e == 1 || e == 2)) * WPIC_CELL : d < 2 ? ex : ex + (float)(e == 1 || e == 2) * WPIC_CELL;
                const float pz = whole ? lo[1] + (float)(z + (e >= 2)) * WPIC_CELL : d < 2 ? ez + (float)(e == 1 || e == 2) * WPIC_CELL : ez;
                const float out = !whole && e >= 2 ? wall : 0.0f;
                const float dx = px + (d == 0 ? out : d == 1 ? -out : 0.0f) - ref[0].x, dz = pz + (d == 2 ? out : d == 3 ? -out : 0.0f) - ref[0].z;
                const float s1 = (dx * bz - bx * dz) / det, s2 = (ax * dz - dx * az) / det;

                q[e] = ref[0];
                q[e].x = px;
                q[e].y = y + out;
                q[e].z = pz;
                q[e].u = ref[0].u + s1 * (ref[1].u - ref[0].u) + s2 * (ref[2].u - ref[0].u);
                q[e].v = ref[0].v + s1 * (ref[1].v - ref[0].v) + s2 * (ref[2].v - ref[0].v);
            }
            for (tri = 0; tri < 2 && rc == 0; tri++) {
                float e1x, e1z, e2x, e2z, face;

                bv[0] = q[0]; bv[1] = q[1 + tri]; bv[2] = q[2 + tri];
                e1x = bv[1].x - bv[0].x; e1z = bv[1].z - bv[0].z;
                e2x = bv[2].x - bv[0].x; e2z = bv[2].z - bv[0].z;
                if (whole) {                    /* facing as the picture it continues */
                    face = e1z * e2x - e1x * e2z;
                } else {                        /* (a wall: facing back over the picture) */
                    const float e1y = bv[1].y - bv[0].y, e2y = bv[2].y - bv[0].y;

                    face = (e1y * e2z - e1z * e2y) * (d == 0 ? -1.0f : d == 1 ? 1.0f : 0.0f)
                           + (e1x * e2y - e1y * e2x) * (d == 2 ? -1.0f : d == 3 ? 1.0f : 0.0f);
                }
                if (face * ny < 0.0f) {
                    BmapVertex t = bv[1];

                    bv[1] = bv[2];
                    bv[2] = t;
                }
                for (k = 0; k < 3; k++) {
                    wp[k][0] = bv[k].x; wp[k][1] = bv[k].y; wp[k][2] = bv[k].z;
                }
                rc = add_tri(c, bv, &tag, (const float (*)[3])wp, 0, 0);
                made++;
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: pictures under the water: %u triangles, %d added\n", (unsigned)npic, made);
    }
out:
    free(src);
    free(dist);
    free(queue);
    free(top);
    free(wet);
    free(low);
    return rc;
}

/*
 * A beach's shore strips in a battle.
 *
 * A beach ends in strips the map's makers named sea_gake ("sea cliff": the
 * wet sand's lip sea_gake01 and the foam sea_gake02 at its foot; the same
 * shape on every coast).  The lip's inland edge lies over the beach's edge, a
 * unit above the sand, and the lip slopes 10 down to the water.  The field's
 * steep camera sees a line of foam round the sand.  The battle's low camera
 * stands beside them, and three things were wrong there (#80, the Route 4
 * Fishermen):
 *
 *   - The map draws them from the sea's side alone.  A camera on the beach
 *     looked through the lip's back: the dirt hung in the air over the water
 *     with the sea showing under it.  So each strip face is its own other
 *     side too, in its own picture (as Liberty Garden's banks got theirs:
 *     engine/world/remade/tower.c backof).
 *   - The camera's clearance takes a ball out of every upright face of the
 *     map near the camera, so that no wall stands in the view, and keeps the
 *     floor.  A lip's slope is steep enough to count as upright, so the
 *     stretch of lip beside the camera went, and the sea lay straight
 *     against the sand there in a wedge: a hole in the shore.  A shore's
 *     strips are the ground's own edge, no wall: the clearance leaves them
 *     whole (TriTag.keep, BmapDraw.keep, the vertex tag 254 in bmap_place.c).
 *   - The lip's inland edge hangs a unit over the sand it lies over.  From
 *     the side it was a step along the beach's edge, and where a lip ends
 *     the camera looked in under it and saw the water: a blue spot on the
 *     sand.  Every strip corner with solid ground of the map straight under
 *     it, at most SHORE_RISE below, is set down onto that ground.
 *
 * The rest of their shape and the water's height stay the map's.  (Tried and
 * dropped: the lip's foot set down to the water, the strips laid flat on it,
 * the sea raised to the foam.  Each left the foam off the lip's wall or
 * stretched the lip into a wall of its own.)
 * BMAP_NO_SHORE_LIP: the strips as the map has them.
 */
#define SHORE_RISE 3.0f             /* a lip's inland corner lies at most this far over its beach (the map's: 1) */
#define SHORE_CELL 32.0f            /* the corners' search grid, map units */

typedef struct { float p[3], ground; } ShoreCorner;

static int shore_corner_cmp(const void *pa, const void *pb)
{
    const float *a = ((const ShoreCorner *)pa)->p, *b = ((const ShoreCorner *)pb)->p;
    int k;

    for (k = 0; k < 3; k++) {
        if (a[k] != b[k]) {
            return a[k] < b[k] ? -1 : 1;
        }
    }
    return 0;
}

static int shore_strip(const Ctx *c, size_t i)
{
    const TexEnt *e = tri_tex(c, i);

    return c->tag[i].bb == 0 && c->v[i * 3u].obj == 0u && e != NULL && strstr(e->key, "|sea_gake") != NULL;
}

/* The height of triangle v's plane over (x, z), where (x, z) lies in the triangle seen from above; 0: it does not
 * (or the triangle stands upright). */
static int shore_height(const BmapVertex *v, float x, float z, float *y)
{
    const float d = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
    float w1, w2;

    if (fabsf(d) < 1e-3f) {
        return 0;
    }
    w1 = ((x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (z - v[0].z)) / d;
    w2 = ((v[1].x - v[0].x) * (z - v[0].z) - (x - v[0].x) * (v[1].z - v[0].z)) / d;
    if (w1 < -1e-3f || w2 < -1e-3f || w1 + w2 > 1.001f) {
        return 0;
    }
    *y = v[0].y + w1 * (v[1].y - v[0].y) + w2 * (v[2].y - v[0].y);
    return 1;
}

static int lower_shore_lips(Ctx *c)
{
    ShoreCorner *co = NULL;
    unsigned *start = NULL, *idx = NULL;
    size_t i, j, nc = 0, nstrip = 0, moved = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    int k, rc = 0, gw, gh;

    if (getenv("BMAP_NO_SHORE_LIP") != NULL) {
        return 0;
    }
    for (i = 0; i < c->ntag; i++) {
        if (shore_strip(c, i)) {
            c->tag[i].cull = 0;             /* (seen from both sides) */
            c->tag[i].keep = 1;             /* (and kept by the camera's clearance) */
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], c->v[i * 3u + (size_t)k].x);
                hi[0] = fmaxf(hi[0], c->v[i * 3u + (size_t)k].x);
                lo[1] = fminf(lo[1], c->v[i * 3u + (size_t)k].z);
                hi[1] = fmaxf(hi[1], c->v[i * 3u + (size_t)k].z);
            }
            nstrip++;
        }
    }
    if (nstrip == 0u) {
        return 0;
    }
    /* the strips' corners, each place once, by cell (a counting sort) for the ground's faces to find the ones over
     * them */
    gw = (int)floorf((hi[0] - lo[0]) / SHORE_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / SHORE_CELL) + 1;
    co = (ShoreCorner *)malloc(nstrip * 3u * sizeof *co);
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    idx = (unsigned *)malloc(nstrip * 3u * sizeof *idx);
    if (co == NULL || start == NULL || idx == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < c->ntag; i++) {
        if (shore_strip(c, i)) {
            for (k = 0; k < 3; k++) {
                const BmapVertex *p = &c->v[i * 3u + (size_t)k];

                co[nc].p[0] = p->x;
                co[nc].p[1] = p->y;
                co[nc].p[2] = p->z;
                nc++;
            }
        }
    }
    qsort(co, nc, sizeof *co, shore_corner_cmp);
    for (i = 0, j = 0; i < nc; i++) {
        if (j == 0u || shore_corner_cmp(&co[j - 1u], &co[i]) != 0) {
            co[j++] = co[i];
        }
    }
    nc = j;
    for (i = 0; i < nc; i++) {
        co[i].ground = -1e30f;
        start[(int)floorf((co[i].p[2] - lo[1]) / SHORE_CELL) * gw + (int)floorf((co[i].p[0] - lo[0]) / SHORE_CELL) + 2]++;
    }
    for (i = 2; i < (size_t)gw * (size_t)gh + 2u; i++) {
        start[i] += start[i - 1u];
    }
    for (i = 0; i < nc; i++) {
        idx[start[(int)floorf((co[i].p[2] - lo[1]) / SHORE_CELL) * gw + (int)floorf((co[i].p[0] - lo[0]) / SHORE_CELL) + 1]++] = (unsigned)i;
    }
    /* the solid ground under each corner: the highest face of the map's mesh (no strip, no water, no shadow or
     * cut-out sheet) under it, at most SHORE_RISE below */
    for (i = 0; i < c->ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        int cx, cz, cx0, cx1, cz0, cz1;

        if (t->bb != 0 || v[0].obj != 0u || t->translucent || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]
            || tri_cutout(c, i) || shore_strip(c, i)) {
            continue;
        }
        cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / SHORE_CELL);
        cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / SHORE_CELL);
        cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / SHORE_CELL);
        cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / SHORE_CELL);
        for (cz = cz0; cz <= cz1; cz++) {
            for (cx = cx0; cx <= cx1; cx++) {
                unsigned q;

                for (q = start[cz * gw + cx]; q < start[cz * gw + cx + 1]; q++) {
                    ShoreCorner *s = &co[idx[q]];
                    float h;

                    if (shore_height(v, s->p[0], s->p[2], &h) && h < s->p[1] - 0.01f && h >= s->p[1] - SHORE_RISE && h > s->ground) {
                        s->ground = h;
                    }
                }
            }
        }
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        float was[3];

        if (!shore_strip(c, i)) {
            continue;
        }
        was[0] = v[0].y;
        was[1] = v[1].y;
        was[2] = v[2].y;
        for (k = 0; k < 3; k++) {
            ShoreCorner key;
            const ShoreCorner *f;

            key.p[0] = v[k].x;
            key.p[1] = v[k].y;
            key.p[2] = v[k].z;
            f = (const ShoreCorner *)bsearch(&key, co, nc, sizeof *co, shore_corner_cmp);
            if (f != NULL && f->ground > -1e29f) {
                v[k].y = f->ground;
                moved++;
            }
        }
        if (v[0].y == was[0] && v[1].y == was[1] && v[2].y == was[2]) {
            continue;
        }
        for (j = 0; j < c->ngt; j++) {      /* (the ground list's copy of it) */
            GTri *g = &c->gt[j];
            int same = !g->water && !g->placed;

            for (k = 0; k < 3; k++) {
                same &= fabsf(g->p[k][0] - v[k].x) < 0.01f && fabsf(g->p[k][1] - was[k]) < 0.01f && fabsf(g->p[k][2] - v[k].z) < 0.01f;
            }
            if (same) {
                g->p[0][1] = v[0].y;
                g->p[1][1] = v[1].y;
                g->p[2][1] = v[2].y;
            }
        }
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: shore: %u strip triangles, two-sided and kept by the camera's clearance; %u corners set down onto the beach\n",
                (unsigned)nstrip, (unsigned)moved);
    }
done:
    free(co);
    free(start);
    free(idx);
    return rc;
}

/*
 * Behind a cliff's ragged foot.
 *
 * The rock pictures of the map's cliffs and cave walls end in a ragged
 * see-through edge (ragged_foot names them: gake01a, the rock wall of 212 of
 * the 282 ground texture sets, and two more).  A row of rock is one such
 * picture high, so the edge is the foot of every row of every cliff.  The
 * field's steep camera looks down through the teeth at what the row stands
 * on: the sand or the grass at a cliff's base, the top of the row under it.
 * That is the look of the game's cliffs.  A battle's low camera looks at a
 * foot from the side or from below, and saw through the teeth to what is
 * behind the wall: the sky, the sea far off, a cave's black.  It was a line
 * of holes along the foot of each row of rock, on land and in the water
 * (#80).
 *
 * The pictures stay as the map has them.  Behind each foot (the part of a
 * wall face its picture's ragged rows cover) stands a face of the same shape,
 * FOOT_BACK behind the wall, that shows what the field's camera sees there:
 *
 *   - Where solid ground of the map lies behind the foot at the foot's
 *     height (FOOT_PROBE behind it, within FOOT_NEAR: the cliff stands on it),
 *     that ground: its picture carried on from where the ground meets the
 *     wall (the ground folded up behind the teeth), in its own lit colours.
 *   - Where there is none (a row that stands on the row under it), the rock
 *     going on: the wall's own picture from its top, as the next row of rock
 *     begins.
 *
 * A rock picture whose foot is an empty band and no teeth (foot_is_band: the
 * caves' rock) is on walls that end over the floor, which goes on under them:
 * its faces show the nearest ground under the foot at any depth.
 *
 * The faces are the map's own (vertex tag 0), so the camera's clearance cuts
 * them with their wall.  They are no ground for a battle.
 * BMAP_NO_CLIFF_FOOT: none are made.
 */
#define FOOT_BACK 0.25f             /* the face stands this far behind its wall */
#define FOOT_PROBE 1.0f             /* the ground is looked for this far behind the foot */
#define FOOT_NEAR 1.5f              /* ... and counts within this height of it */
#define FOOT_CELL 32.0f             /* the search grid, map units */

typedef struct { float p[3], u, v, c[4]; } FootPt;
typedef struct {
    FootPt q[3];
    unsigned wall;                  /* the wall's triangle */
    float n[3], nh[2];              /* the wall's front normal, and its level part (unit) */
    float m[3];                     /* the middle of the foot's line: where the picture ends */
    int band;                       /* the picture's repeat the foot lies in */
    u8 odd;                         /* ... a mirrored one */
    int ground;                     /* the ground's triangle behind the foot; -1 none */
    float gd;                       /* ... and how far its height is from the foot's */
} FootPiece;

/* The part of a polygon with v >= a (above) or v <= a. */
static int foot_clip(const FootPt *in, int n, float a, int above, FootPt *out)
{
    int i, k = 0;

    for (i = 0; i < n; i++) {
        const FootPt *p = &in[i], *q = &in[(i + 1) % n];
        const int pin = above ? p->v >= a : p->v <= a, qin = above ? q->v >= a : q->v <= a;

        if (pin) {
            out[k++] = *p;
        }
        if (pin != qin) {
            const float t = (a - p->v) / (q->v - p->v);
            FootPt r;
            int j;

            for (j = 0; j < 3; j++) {
                r.p[j] = p->p[j] + t * (q->p[j] - p->p[j]);
            }
            for (j = 0; j < 4; j++) {
                r.c[j] = p->c[j] + t * (q->c[j] - p->c[j]);
            }
            r.u = p->u + t * (q->u - p->u);
            r.v = a;
            out[k++] = r;
        }
    }
    return k;
}

static int back_cliff_feet(Ctx *c)
{
    const size_t ntag = c->ntag;
    FootPiece *pc = NULL;
    unsigned *start = NULL, *idx = NULL;
    size_t npc = 0, cap = 0, i;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    unsigned on_ground = 0, on_rock = 0, on_under = 0;
    int rc = 0, gw, gh, k;

    if (getenv("BMAP_NO_CLIFF_FOOT") != NULL) {
        return 0;
    }
    /* the feet: each wall face's part under its picture's ragged rows */
    for (i = 0; i < ntag; i++) {
        const TexEnt *e = tri_tex(c, i);
        const TriTag *t = &c->tag[i];
        const BmapVertex *v = &c->v[i * 3u];
        float n[3], len, nl, vmin, vmax;
        u8 flags;
        int b, b0, b1;

        if (e == NULL || e->foot <= 0.0f || t->bb != 0 || v[0].obj != 0u) {
            continue;
        }
        n[0] = (v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y);
        n[1] = (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z);
        n[2] = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        len = sqrtf(n[0] * n[0] + n[1] * n[1] + n[2] * n[2]);
        if (len < 1e-6f) {
            continue;
        }
        for (k = 0; k < 3; k++) {
            n[k] = (t->cull == 2u ? -n[k] : n[k]) / len;
        }
        nl = sqrtf(n[0] * n[0] + n[2] * n[2]);
        if (fabsf(n[1]) > 0.9f || nl < 1e-4f) {
            continue;                   /* (a level face: no wall) */
        }
        flags = c->texrefs[t->tex].flags;
        vmin = fminf(v[0].v, fminf(v[1].v, v[2].v));
        vmax = fmaxf(v[0].v, fmaxf(v[1].v, v[2].v));
        b0 = (int)floorf(vmin + 1e-5f);
        b1 = (int)floorf(vmax - 1e-5f);
        if (!(flags & 2u)) {
            b0 = b1 = 0;                /* (a picture that does not repeat) */
        }
        if (b1 - b0 > 8) {
            continue;
        }
        for (b = b0; b <= b1; b++) {
            const int odd = (flags & 8u) != 0u && (b & 1) != 0;
            /* (the face is twice the foot's height: a camera under the foot looks up through the teeth and past a
             * face that is only as high as they are) */
            const float from = fmaxf(2.0f * e->foot - 1.0f, 0.0f);
            const float a0 = odd ? (float)b : (float)b + from, a1 = odd ? (float)(b + 1) - from : (float)(b + 1);
            const float end = odd ? (float)b : (float)(b + 1);          /* (where the picture ends) */
            FootPt in[3], p1[8], p2[8];
            float m[3] = { 0.0f, 0.0f, 0.0f };
            int n1, n2, j, on = 0, low = 0;

            for (j = 0; j < 3; j++) {
                in[j].p[0] = v[j].x;
                in[j].p[1] = v[j].y;
                in[j].p[2] = v[j].z;
                in[j].u = v[j].u;
                in[j].v = v[j].v;
                in[j].c[0] = (float)v[j].r;
                in[j].c[1] = (float)v[j].g;
                in[j].c[2] = (float)v[j].b;
                in[j].c[3] = (float)v[j].a;
            }
            n1 = foot_clip(in, 3, a0, 1, p1);
            n2 = n1 >= 3 ? foot_clip(p1, n1, a1, 0, p2) : 0;
            if (n2 < 3) {
                continue;
            }
            for (j = 0; j < n2; j++) {
                if (fabsf(p2[j].v - end) < 1e-4f) {
                    m[0] += p2[j].p[0];
                    m[1] += p2[j].p[1];
                    m[2] += p2[j].p[2];
                    on++;
                }
                if (p2[j].p[1] < p2[low].p[1]) {
                    low = j;
                }
            }
            if (on > 0) {
                m[0] /= (float)on;
                m[1] /= (float)on;
                m[2] /= (float)on;
            } else {
                memcpy(m, p2[low].p, sizeof m);
            }
            for (j = 1; j + 1 < n2; j++) {
                FootPiece *np;

                if (npc == cap) {
                    FootPiece *g = (FootPiece *)realloc(pc, (cap ? cap * 2u : 1024u) * sizeof *pc);

                    if (g == NULL) {
                        rc = -1;
                        goto done;
                    }
                    pc = g;
                    cap = cap ? cap * 2u : 1024u;
                }
                np = &pc[npc++];
                np->q[0] = p2[0];
                np->q[1] = p2[j];
                np->q[2] = p2[j + 1];
                np->wall = (unsigned)i;
                memcpy(np->n, n, sizeof np->n);
                np->nh[0] = n[0] / nl;
                np->nh[1] = n[2] / nl;
                memcpy(np->m, m, sizeof np->m);
                np->band = b;
                np->odd = (u8)odd;
                np->ground = -1;
                np->gd = 1e30f;
                lo[0] = fminf(lo[0], m[0] - np->nh[0] * FOOT_PROBE);
                hi[0] = fmaxf(hi[0], m[0] - np->nh[0] * FOOT_PROBE);
                lo[1] = fminf(lo[1], m[2] - np->nh[1] * FOOT_PROBE);
                hi[1] = fmaxf(hi[1], m[2] - np->nh[1] * FOOT_PROBE);
            }
        }
    }
    if (npc == 0u) {
        goto done;
    }
    /* the feet's places by cell (a counting sort), for the ground's faces to find the ones over them */
    gw = (int)floorf((hi[0] - lo[0]) / FOOT_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / FOOT_CELL) + 1;
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    idx = (unsigned *)malloc(npc * sizeof *idx);
    if (start == NULL || idx == NULL) {
        rc = -1;
        goto done;
    }
#define FOOT_AT(p) ((int)floorf(((p)->m[2] - (p)->nh[1] * FOOT_PROBE - lo[1]) / FOOT_CELL) * gw \
                    + (int)floorf(((p)->m[0] - (p)->nh[0] * FOOT_PROBE - lo[0]) / FOOT_CELL))
    for (i = 0; i < npc; i++) {
        start[FOOT_AT(&pc[i]) + 2]++;
    }
    for (i = 2; i < (size_t)gw * (size_t)gh + 2u; i++) {
        start[i] += start[i - 1u];
    }
    for (i = 0; i < npc; i++) {
        idx[start[FOOT_AT(&pc[i]) + 1]++] = (unsigned)i;
    }
#undef FOOT_AT
    /*
     * The ground behind each foot: a solid face of the map's mesh that looks up (no sheet, no cut-out, no rock
     * picture with a foot of its own).  Under a row of teeth it counts at the foot's height (within FOOT_NEAR:
     * the cliff stands on it).  Under a band picture's foot it counts at any depth below, the nearest one: a
     * cave wall's foot hangs over the floor, which goes on under it (Wellspring Cave's walls end 4 over a floor
     * that reaches 16 behind them), and that floor is what the field's camera sees through the band.
     */
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const TexEnt *e = tri_tex(c, i);
        const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)), x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)), z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        const float ny = (v[1].z - v[0].z) * (v[2].x - v[0].x) - (v[1].x - v[0].x) * (v[2].z - v[0].z);
        const float nx = (v[1].y - v[0].y) * (v[2].z - v[0].z) - (v[1].z - v[0].z) * (v[2].y - v[0].y);
        const float nz = (v[1].x - v[0].x) * (v[2].y - v[0].y) - (v[1].y - v[0].y) * (v[2].x - v[0].x);
        int cx, cz, cx0, cx1, cz0, cz1;

        if (t->bb != 0 || v[0].obj != 0u || t->translucent || t->tex < 0 || e == NULL || e->cutout || e->partial || e->foot > 0.0f
            || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1] || fabsf(ny) < 0.7f * sqrtf(nx * nx + ny * ny + nz * nz)) {
            continue;
        }
        cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / FOOT_CELL);
        cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / FOOT_CELL);
        cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / FOOT_CELL);
        cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / FOOT_CELL);
        for (cz = cz0; cz <= cz1; cz++) {
            for (cx = cx0; cx <= cx1; cx++) {
                unsigned q;

                for (q = start[cz * gw + cx]; q < start[cz * gw + cx + 1]; q++) {
                    FootPiece *p = &pc[idx[q]];
                    float h;

                    if (shore_height(v, p->m[0] - p->nh[0] * FOOT_PROBE, p->m[2] - p->nh[1] * FOOT_PROBE, &h)
                        && h - p->m[1] <= FOOT_NEAR && (p->m[1] - h <= FOOT_NEAR || tri_tex(c, p->wall)->foot_band)
                        && fabsf(h - p->m[1]) < p->gd) {
                        p->ground = (int)i;
                        p->gd = fabsf(h - p->m[1]);
                    }
                }
            }
        }
    }
    /* the faces */
    for (i = 0; i < npc; i++) {
        const FootPiece *p = &pc[i];
        const float foot = tri_tex(c, p->wall)->foot;
        TriTag tag = c->tag[p->wall];
        BmapVertex g[3], t[3];
        float pos[3][3];
        float gd = 0.0f;

        if (p->ground >= 0) {
            const u8 far = tag.far, cull = tag.cull;

            memcpy(g, &c->v[(size_t)p->ground * 3u], sizeof g);
            tag = c->tag[p->ground];
            tag.far = far;
            tag.cull = cull;
            tag.keep = 0;
            gd = (g[1].x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (g[1].z - g[0].z);
        }
        for (k = 0; k < 3; k++) {
            const FootPt *q = &p->q[k];

            memset(&t[k], 0, sizeof t[k]);
            t[k].x = q->p[0] - p->n[0] * FOOT_BACK;
            t[k].y = q->p[1] - p->n[1] * FOOT_BACK;
            t[k].z = q->p[2] - p->n[2] * FOOT_BACK;
            if (p->ground >= 0 && fabsf(gd) > 1e-3f) {
                /* the ground's picture where the ground would lie, folded down behind the wall: as far in as the
                 * place is over the foot's line */
                const float up = fmaxf(q->p[1] - p->m[1], 0.0f);
                const float x = q->p[0] - p->nh[0] * up, z = q->p[2] - p->nh[1] * up;
                const float w1 = ((x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (z - g[0].z)) / gd;
                const float w2 = ((g[1].x - g[0].x) * (z - g[0].z) - (x - g[0].x) * (g[1].z - g[0].z)) / gd;
                const float c1 = fminf(fmaxf(w1, 0.0f), 1.0f), c2 = fminf(fmaxf(w2, 0.0f), 1.0f - c1);

                t[k].u = g[0].u + w1 * (g[1].u - g[0].u) + w2 * (g[2].u - g[0].u);
                t[k].v = g[0].v + w1 * (g[1].v - g[0].v) + w2 * (g[2].v - g[0].v);
                t[k].r = (u8)((float)g[0].r + c1 * (float)(g[1].r - g[0].r) + c2 * (float)(g[2].r - g[0].r) + 0.5f);
                t[k].g = (u8)((float)g[0].g + c1 * (float)(g[1].g - g[0].g) + c2 * (float)(g[2].g - g[0].g) + 0.5f);
                t[k].b = (u8)((float)g[0].b + c1 * (float)(g[1].b - g[0].b) + c2 * (float)(g[2].b - g[0].b) + 0.5f);
                t[k].a = g[0].a;
            } else {
                /* the rock going on: the wall's picture from its top */
                const float w = q->v - (float)p->band;
                const float f = fmaxf((p->odd ? 1.0f - w : w) - foot, 0.0f);

                t[k].u = q->u;
                t[k].v = (float)p->band + (p->odd ? 1.0f - f : f);
                t[k].r = (u8)(q->c[0] + 0.5f);
                t[k].g = (u8)(q->c[1] + 0.5f);
                t[k].b = (u8)(q->c[2] + 0.5f);
                t[k].a = (u8)(q->c[3] + 0.5f);
            }
            pos[k][0] = t[k].x;
            pos[k][1] = t[k].y;
            pos[k][2] = t[k].z;
        }
        if (p->ground >= 0 && fabsf(gd) > 1e-3f) {
            on_ground++;
            on_under += p->gd > FOOT_NEAR;
        } else {
            tag = c->tag[p->wall];
            on_rock++;
        }
        if (add_tri_raw(c, t, &tag, pos, 0, 0) != 0) {
            rc = -1;
            goto done;
        }
        c->tag[c->ntag - 1u] = tag;         /* (the wall's or the ground's own tag, whatever is being added now) */
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: cliff feet: %u faces behind ragged feet: %u show the ground the cliff stands on, %u the rock going on"
                " (%u of the ground ones: the floor that goes on under a band wall's foot)\n",
                (unsigned)npc, on_ground, on_rock, on_under);
    }
done:
    free(pc);
    free(start);
    free(idx);
    return rc;
}

/*
 * Ground that lies under where the game has people walk comes up to it.
 *
 * Under a see-through sheet at the ground's height (the rails in Pinwheel
 * Forest) the map has its solid ground a little lower (2 units), reaching
 * only a few units in under the grass round it.  The battle's low camera saw
 * in under the grass's edge, past that lower ground, to the sky's picture
 * under the map: a bright strip at the rails' end.  And a battle on the
 * rails stood at the lower ground's height, its trainers beside the rails
 * with their feet under the grass.  The walk grid has the height people walk
 * at there (bmap_tile_height): solid level ground up to SUNK_MAX under it,
 * under such a sheet and nothing solid at that height, is raised to just
 * under the sheet.  A patch (the level ground at one height whose triangles
 * share corners) is raised whole or not at all: a floor of which a part may
 * not come up (Shopping Mall Nine's) stays as it is, with no gap in it.
 */
#define SUNK_MAX 4.0f
#define SUNK_GAP 0.1f

/* The walk grid's tile at (x, z): its chunk, and its place there at *at; NULL where there is none. */
static const WalkChunk *walk_tile(const Ctx *c, float x, float z, int *at)
{
    const int cx = (int)floorf(x / 512.0f), cz = (int)floorf(z / 512.0f);
    size_t i;

    for (i = 0; i < c->nwalk; i++) {
        if (c->walk[i].cx == cx && c->walk[i].cz == cz) {
            *at = (int)floorf((z - (float)cz * 512.0f) / 16.0f) * 32 + (int)floorf((x - (float)cx * 512.0f) / 16.0f);
            return &c->walk[i];
        }
    }
    return NULL;
}

#define SUNK_SOLID 1u       /* solid level ground at the tile's walk height ... */
#define SUNK_SHEET 2u       /* ... a see-through sheet there (in plane 1: << 2) */

typedef struct { float x, y, z; unsigned tri; } SunkCorner;

static int sunk_corner_cmp(const void *pa, const void *pb)
{
    const SunkCorner *a = (const SunkCorner *)pa, *b = (const SunkCorner *)pb;

    if (a->x != b->x) return a->x < b->x ? -1 : 1;
    if (a->z != b->z) return a->z < b->z ? -1 : 1;
    return a->y < b->y ? -1 : a->y > b->y;
}

static unsigned sunk_root(unsigned *up, unsigned i)
{
    while (up[i] != i) {
        up[i] = up[up[i]];
        i = up[i];
    }
    return i;
}

static int raise_sunk_ground(Ctx *c)
{
    u8 (*mark)[32 * 32] = NULL;
    SunkCorner *co = NULL;
    unsigned *up = NULL;
    u8 *state = NULL;           /* a triangle: 0 no level ground, 1 may come up, 2 and is open, 3 may not */
    float *to = NULL;
    size_t i, j, nc = 0;
    int k, pl, any = 0;

    if (getenv("BMAP_NO_SUNK") != NULL || c->nwalk == 0u) {
        return 0;
    }
    mark = (u8 (*)[32 * 32])calloc(c->nwalk, sizeof *mark);
    co = (SunkCorner *)malloc((c->ntag + 1u) * 3u * sizeof *co);
    up = (unsigned *)malloc((c->ntag + 1u) * sizeof *up);
    state = (u8 *)calloc(c->ntag + 1u, 1);
    to = (float *)malloc((c->ntag + 1u) * sizeof *to);
    if (mark == NULL || co == NULL || up == NULL || state == NULL || to == NULL) {
        free(mark);
        free(co);
        free(up);
        free(state);
        free(to);
        return -1;
    }
    for (i = 0; i < c->ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        float x, z, x1, z1;

        if (t->far || !coast_level(c, i) || (t->translucent ? t->alpha != 31u : tri_cutout(c, i))) {
            continue;
        }
        x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        for (z = (floorf(fminf(v[0].z, fminf(v[1].z, v[2].z)) / 16.0f) + 0.5f) * 16.0f; z < z1; z += 16.0f) {
            for (x = (floorf(fminf(v[0].x, fminf(v[1].x, v[2].x)) / 16.0f) + 0.5f) * 16.0f; x < x1; x += 16.0f) {
                int at;
                const WalkChunk *w = level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z) ? walk_tile(c, x, z, &at) : NULL;

                for (pl = 0; w != NULL && pl < 2; pl++) {
                    if (w->y[pl][at] > TILE_NO_Y * 0.5f && fabsf(w->y[pl][at] - v[0].y) <= 0.5f) {
                        mark[w - c->walk][at] |= (u8)((t->translucent ? SUNK_SHEET : SUNK_SOLID) << (2 * pl));
                    }
                }
            }
        }
    }
    for (i = 0; i < c->nwalk && !any; i++) {
        for (k = 0; k < 32 * 32; k++) {
            any |= (mark[i][k] & 3u) == SUNK_SHEET || ((mark[i][k] >> 2) & 3u) == SUNK_SHEET;
        }
    }
    if (!any) {                     /* (no tile to raise: below, a patch needs one) */
        goto done;
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        float x0, x1, z0, z1, h = 0.0f, y = v[0].y, x, z;
        int seen = 0, bad = 0, open = 0;

        up[i] = (unsigned)i;
        if (c->tag[i].translucent || c->tag[i].far || !coast_level(c, i) || water_picture(c, i) || tri_cutout(c, i)) {
            continue;
        }
        x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)); x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x));
        z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)); z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z));
        for (z = (floorf(z0 / 16.0f) + 0.5f) * 16.0f; z < z1 && !bad; z += 16.0f) {
            for (x = (floorf(x0 / 16.0f) + 0.5f) * 16.0f; x < x1 && !bad; x += 16.0f) {
                const WalkChunk *w;
                int at, found = -1;

                if (!level_over(v[0].x, v[0].z, v[1].x, v[1].z, v[2].x, v[2].z, x, z)) {
                    continue;
                }
                w = walk_tile(c, x, z, &at);
                for (pl = 0; w != NULL && (w->cls[at] & 3u) != BMAP_TILE_WATER && pl < 2 && found < 0; pl++) {
                    if (w->y[pl][at] > TILE_NO_Y * 0.5f && w->y[pl][at] - y > 0.5f && w->y[pl][at] - y <= SUNK_MAX) {
                        found = pl;
                    }
                }
                if (found < 0 || (seen && fabsf(w->y[found][at] - h) > 0.01f)) {
                    bad = 1;
                    break;
                }
                h = w->y[found][at];
                seen = 1;
                open |= ((mark[w - c->walk][at] >> (2 * found)) & 3u) == SUNK_SHEET;
            }
        }
        state[i] = bad ? 3u : !seen ? 1u : open ? 2u : 1u;
        to[i] = seen ? h : -1e30f;
        for (k = 0; k < 3; k++) {
            co[nc].x = v[k].x; co[nc].y = v[k].y; co[nc].z = v[k].z;
            co[nc++].tri = (unsigned)i;
        }
    }
    /* the patches: triangles that share a corner; one that may not come up, or two heights, hold the whole patch */
    qsort(co, nc, sizeof *co, sunk_corner_cmp);
    for (i = 1; i < nc; i++) {
        if (sunk_corner_cmp(&co[i - 1u], &co[i]) == 0) {
            const unsigned ra = sunk_root(up, co[i - 1u].tri), rb = sunk_root(up, co[i].tri);

            if (ra != rb) {
                state[ra] = state[ra] == 3u || state[rb] == 3u || (to[ra] > -1e29f && to[rb] > -1e29f && fabsf(to[ra] - to[rb]) > 0.01f) ? 3u
                          : state[ra] == 2u || state[rb] == 2u ? 2u : 1u;
                to[ra] = fmaxf(to[ra], to[rb]);
                up[rb] = ra;
            }
        }
    }
    for (i = 0; i < c->ntag; i++) {
        BmapVertex *v = &c->v[i * 3u];
        const unsigned r = state[i] != 0u ? sunk_root(up, (unsigned)i) : 0u;
        const float y = v[0].y, h = state[i] != 0u ? to[r] : 0.0f;

        if (state[i] == 0u || state[r] != 2u) {
            continue;
        }
        for (j = 0; j < c->ngt; j++) {
            GTri *g = &c->gt[j];
            int same = !g->water && !g->placed;

            for (k = 0; k < 3; k++) {
                same &= fabsf(g->p[k][0] - v[k].x) < 0.01f && fabsf(g->p[k][1] - v[k].y) < 0.01f && fabsf(g->p[k][2] - v[k].z) < 0.01f;
            }
            if (same) {
                g->p[0][1] = g->p[1][1] = g->p[2][1] = h - SUNK_GAP;
            }
        }
        v[0].y = v[1].y = v[2].y = h - SUNK_GAP;
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: sunk ground raised from %.2f to %.2f: x %.0f..%.0f z %.0f..%.0f\n", (double)y, (double)(h - SUNK_GAP),
                    (double)fminf(v[0].x, fminf(v[1].x, v[2].x)), (double)fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)),
                    (double)fminf(v[0].z, fminf(v[1].z, v[2].z)), (double)fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)));
        }
    }
done:
    free(mark);
    free(co);
    free(up);
    free(state);
    free(to);
    return 0;
}

/*
 * A ledge with no side gets one.
 *
 * The maps lay their level ground in layers a little apart: a town's paving 2 units under its grass, a path
 * under the ground beside it.  Where the higher ground ends over the lower one the map has a face between the
 * two only where the field's camera would see it.  A battle's low camera looks in under the higher ground's
 * edge from the other side: in Lacunosa Town through the 2 units between the paving and the grass behind a
 * bench, to the sea and a cliff 80 units lower.  Of the 107 places a battle was looked at in, 26 have such an
 * edge within 400 units of the battle, 0.6 to 4 units high.
 *
 * So: an edge of the map's own solid level ground gets a face from the edge straight down to the lower ground
 * where, LEDGE_OUT out from the edge,
 *   - the map's solid level ground lies LEDGE_MIN to LEDGE_MAX units lower, and none lies higher than that
 *     (the same ground going on, a layer on it, ground over it);
 *   - no face that is not level stands at the edge between the two heights: a solid one of the map or of a
 *     model (a wall, a slope down from the edge), or a cut-out one of the map's own mesh (a rock wall's
 *     picture has a ragged see-through foot).
 * The face shows the higher ground's own picture folded down over the edge, in the edge's own colours, and
 * looks out over the lower ground.  An edge is tried a stretch at a time (LEDGE_STEP), so a ledge that is
 * open on a part of its length is closed on that part.
 * A sheet the map lays over the ground is no higher ground and gets no side: ground lies under its middle (a
 * drain's grate 4 units over Lacunosa's paving: with sides it was a stone box).  It is a floor picture, and
 * the battle sets it down onto the ground (bmap_place.c, lay_decals).
 * BMAP_NO_LEDGE_SIDE=1: the map as it is.
 */
#define LEDGE_MIN 0.5f
#define LEDGE_MAX 4.0f
#define LEDGE_OUT 0.5f
#define LEDGE_STEP 2.0f
#define LEDGE_CELL 32.0f
#define LEDGE_WALL 0.6f             /* a wall counts this far from the edge */
#define LEDGE_SHEET 6.0f            /* a sheet over the ground: ground this far under its middle (DECAL_MAX_H) */

typedef struct { int ax, az, bx, bz, y; unsigned edge; } LedgeKey;
typedef struct { BmapVertex t[3]; TriTag tag; } LedgeFace;

static int ledge_key_cmp(const void *pa, const void *pb)
{
    return memcmp(pa, pb, offsetof(LedgeKey, edge));
}

/* A corner of a ledge's side: the place (x, y, z), with the ground triangle g's picture at (ux, uz) and its colour
 * at (x, z). */
static void ledge_corner(BmapVertex *o, const BmapVertex *g, float gd, float x, float y, float z, float ux, float uz)
{
    const float w1 = ((ux - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (uz - g[0].z)) / gd;
    const float w2 = ((g[1].x - g[0].x) * (uz - g[0].z) - (ux - g[0].x) * (g[1].z - g[0].z)) / gd;
    const float k1 = ((x - g[0].x) * (g[2].z - g[0].z) - (g[2].x - g[0].x) * (z - g[0].z)) / gd;
    const float k2 = ((g[1].x - g[0].x) * (z - g[0].z) - (x - g[0].x) * (g[1].z - g[0].z)) / gd;
    const float c1 = fminf(fmaxf(k1, 0.0f), 1.0f), c2 = fminf(fmaxf(k2, 0.0f), 1.0f - c1);

    memset(o, 0, sizeof *o);
    o->x = x;
    o->y = y;
    o->z = z;
    o->u = g[0].u + w1 * (g[1].u - g[0].u) + w2 * (g[2].u - g[0].u);
    o->v = g[0].v + w1 * (g[1].v - g[0].v) + w2 * (g[2].v - g[0].v);
    o->r = (u8)((float)g[0].r + c1 * (float)(g[1].r - g[0].r) + c2 * (float)(g[2].r - g[0].r) + 0.5f);
    o->g = (u8)((float)g[0].g + c1 * (float)(g[1].g - g[0].g) + c2 * (float)(g[2].g - g[0].g) + 0.5f);
    o->b = (u8)((float)g[0].b + c1 * (float)(g[1].b - g[0].b) + c2 * (float)(g[2].b - g[0].b) + 0.5f);
    o->a = g[0].a;
}

static int side_open_ledges(Ctx *c)
{
    const size_t ntag = c->ntag;
    u8 *kind = NULL;                /* a triangle: 1 the map's solid level ground, 2 another solid face */
    u8 *shared = NULL;              /* an edge (triangle * 3 + corner) that another ground triangle at its height has too */
    LedgeKey *keys = NULL;
    unsigned *start = NULL, *gend = NULL, *idx = NULL;
    LedgeFace *faces = NULL;
    size_t nkeys = 0, nfaces = 0, cap = 0, i, nground = 0;
    float lo[2] = { 1e30f, 1e30f }, hi[2] = { -1e30f, -1e30f };
    double length = 0.0;
    const clock_t t_start = clock();
    int rc = 0, gw, gh, k, pass;

    if (getenv("BMAP_NO_LEDGE_SIDE") != NULL || ntag == 0u) {
        return 0;
    }
    kind = (u8 *)calloc(ntag, 1);
    shared = (u8 *)calloc(ntag, 3);
    if (kind == NULL || shared == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const TriTag *t = &c->tag[i];
        const TexEnt *e = tri_tex(c, i);

        if (t->bb != 0 || t->translucent) {
            continue;
        }
        if (e != NULL && (e->cutout || e->partial)) {
            /* a cut-out picture: no ground; a wall where the map's own mesh stands it up (a rock wall's picture
             * with a ragged foot is one) */
            if (v[0].obj == 0u && (fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f)) {
                kind[i] = 2u;
            }
            continue;
        }
        if (e != NULL && coast_level(c, i) && !water_picture(c, i)) {
            kind[i] = 1u;
            nground++;
            for (k = 0; k < 3; k++) {
                lo[0] = fminf(lo[0], v[k].x); hi[0] = fmaxf(hi[0], v[k].x);
                lo[1] = fminf(lo[1], v[k].z); hi[1] = fmaxf(hi[1], v[k].z);
            }
        } else if (fabsf(v[1].y - v[0].y) > 0.01f || fabsf(v[2].y - v[0].y) > 0.01f) {
            kind[i] = 2u;
        }
    }
    if (nground == 0u) {
        goto done;
    }
    /* the edges two ground triangles at one height share: no ledge */
    keys = (LedgeKey *)malloc(nground * 3u * sizeof *keys);
    if (keys == NULL) {
        rc = -1;
        goto done;
    }
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];

        for (k = 0; kind[i] == 1u && k < 3; k++) {
            const BmapVertex *p = &v[k], *q = &v[(k + 1) % 3];
            const int px = (int)lroundf(p->x * 4.0f), pz = (int)lroundf(p->z * 4.0f);
            const int qx = (int)lroundf(q->x * 4.0f), qz = (int)lroundf(q->z * 4.0f);
            const int first = px < qx || (px == qx && pz <= qz);
            LedgeKey *e = &keys[nkeys++];

            memset(e, 0, sizeof *e);
            e->ax = first ? px : qx; e->az = first ? pz : qz;
            e->bx = first ? qx : px; e->bz = first ? qz : pz;
            e->y = (int)lroundf(p->y * 4.0f);
            e->edge = (unsigned)(i * 3u + (size_t)k);
        }
    }
    qsort(keys, nkeys, sizeof *keys, ledge_key_cmp);
    for (i = 1; i < nkeys; i++) {
        if (ledge_key_cmp(&keys[i - 1u], &keys[i]) == 0) {
            shared[keys[i - 1u].edge] = shared[keys[i].edge] = 1u;
        }
    }
    free(keys);
    keys = NULL;
    /* the solid faces by cell (a face is in every cell its box, LEDGE_WALL wider, touches): a cell's ground
     * first, start..gend, then its other faces, gend..the next cell's start */
    gw = (int)floorf((hi[0] - lo[0]) / LEDGE_CELL) + 1;
    gh = (int)floorf((hi[1] - lo[1]) / LEDGE_CELL) + 1;
    start = (unsigned *)calloc((size_t)gw * (size_t)gh + 2u, sizeof *start);
    gend = (unsigned *)malloc(((size_t)gw * (size_t)gh + 1u) * sizeof *gend);
    if (start == NULL || gend == NULL) {
        rc = -1;
        goto done;
    }
    for (pass = 0; pass < 3; pass++) {
        for (i = 0; i < ntag; i++) {
            const BmapVertex *v = &c->v[i * 3u];
            const float x0 = fminf(v[0].x, fminf(v[1].x, v[2].x)) - LEDGE_WALL, x1 = fmaxf(v[0].x, fmaxf(v[1].x, v[2].x)) + LEDGE_WALL;
            const float z0 = fminf(v[0].z, fminf(v[1].z, v[2].z)) - LEDGE_WALL, z1 = fmaxf(v[0].z, fmaxf(v[1].z, v[2].z)) + LEDGE_WALL;
            int cx, cz, cx0, cx1, cz0, cz1;

            if (kind[i] == 0u || (pass > 0 && kind[i] != (u8)pass) || x1 < lo[0] || x0 > hi[0] || z1 < lo[1] || z0 > hi[1]) {
                continue;
            }
            cx0 = (int)floorf((fmaxf(x0, lo[0]) - lo[0]) / LEDGE_CELL);
            cx1 = (int)floorf((fminf(x1, hi[0]) - lo[0]) / LEDGE_CELL);
            cz0 = (int)floorf((fmaxf(z0, lo[1]) - lo[1]) / LEDGE_CELL);
            cz1 = (int)floorf((fminf(z1, hi[1]) - lo[1]) / LEDGE_CELL);
            for (cz = cz0; cz <= cz1; cz++) {
                for (cx = cx0; cx <= cx1; cx++) {
                    if (pass == 0) {
                        start[cz * gw + cx + 1]++;
                    } else {
                        idx[start[cz * gw + cx]++] = (unsigned)i;
                    }
                }
            }
        }
        if (pass == 0) {
            for (k = 0; k < gw * gh; k++) {
                start[k + 1] += start[k];
            }
            idx = (unsigned *)malloc(((size_t)start[gw * gh] + 1u) * sizeof *idx);
            if (idx == NULL) {
                rc = -1;
                goto done;
            }
        } else if (pass == 1) {
            memcpy(gend, start, (size_t)gw * (size_t)gh * sizeof *gend);   /* (where each cell's ground ends) */
        } else {
            for (k = gw * gh; k > 0; k--) {         /* (the fill moved each cell's start to its end) */
                start[k] = start[k - 1];
            }
            start[0] = 0u;
        }
    }
    /* the ledges */
    for (i = 0; i < ntag; i++) {
        const BmapVertex *v = &c->v[i * 3u];
        const float y = v[0].y;
        const float gd = (v[1].x - v[0].x) * (v[2].z - v[0].z) - (v[2].x - v[0].x) * (v[1].z - v[0].z);
        int sheet = 0;

        if (kind[i] == 1u) {
            /* a sheet laid over the ground (ground under its middle: a floor picture, bmap_place.c lay_decals sets
             * it down) is no higher ground */
            const float mx = (v[0].x + v[1].x + v[2].x) / 3.0f, mz = (v[0].z + v[1].z + v[2].z) / 3.0f;
            const int cx = (int)floorf((mx - lo[0]) / LEDGE_CELL), cz = (int)floorf((mz - lo[1]) / LEDGE_CELL);
            unsigned s;

            for (s = start[cz * gw + cx]; !sheet && s < gend[cz * gw + cx]; s++) {
                const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];

                sheet = idx[s] != (unsigned)i && g[0].y < y - 0.05f && g[0].y >= y - LEDGE_SHEET
                        && level_over(g[0].x, g[0].z, g[1].x, g[1].z, g[2].x, g[2].z, mx, mz);
            }
        }
        for (k = 0; kind[i] == 1u && !sheet && k < 3; k++) {
            const BmapVertex *p = &v[k], *q = &v[(k + 1) % 3], *r = &v[(k + 2) % 3];
            const float ex = q->x - p->x, ez = q->z - p->z, len = sqrtf(ex * ex + ez * ez);
            float ox, oz, run_h = 0.0f;
            int n, j, run = -1, flip;

            if (shared[i * 3u + (size_t)k] || len < 1e-3f) {
                continue;
            }
            ox = ez / len;
            oz = -ex / len;
            flip = ox * (r->x - p->x) + oz * (r->z - p->z) > 0.0f;      /* (out: away from the triangle's third corner) */
            if (flip) {
                ox = -ox;
                oz = -oz;
            }
            n = (int)ceilf(len / LEDGE_STEP);
            for (j = 0; j <= n; j++) {
                float h = -1e30f;
                int open = 0;

                if (j < n) {
                    const float f = ((float)j + 0.5f) / (float)n;
                    const float mx = p->x + ex * f, mz = p->z + ez * f, px = mx + ox * LEDGE_OUT, pz = mz + oz * LEDGE_OUT;
                    const int cx = (int)floorf((px - lo[0]) / LEDGE_CELL), cz = (int)floorf((pz - lo[1]) / LEDGE_CELL);
                    const int wx = (int)floorf((mx - lo[0]) / LEDGE_CELL), wz = (int)floorf((mz - lo[1]) / LEDGE_CELL);
                    unsigned s;

                    open = cx >= 0 && cz >= 0 && cx < gw && cz < gh && wx >= 0 && wz >= 0 && wx < gw && wz < gh;
                    for (s = open ? start[cz * gw + cx] : 0u; open && s < gend[cz * gw + cx]; s++) {
                        const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];

                        if (idx[s] != (unsigned)i && level_over(g[0].x, g[0].z, g[1].x, g[1].z, g[2].x, g[2].z, px, pz)) {
                            if (g[0].y > y - LEDGE_MIN) {
                                open = 0;           /* (ground at the edge's own height there, or a layer, or higher) */
                            } else if (g[0].y >= y - LEDGE_MAX && g[0].y > h) {
                                h = g[0].y;
                            }
                        }
                    }
                    open = open && h > -1e29f;
                    for (s = open ? gend[wz * gw + wx] : 0u; open && s < start[wz * gw + wx + 1]; s++) {
                        const BmapVertex *g = &c->v[(size_t)idx[s] * 3u];
                        const float mid = (y + h) * 0.5f;

                        if (fminf(g[0].y, fminf(g[1].y, g[2].y)) <= mid && fmaxf(g[0].y, fmaxf(g[1].y, g[2].y)) >= mid
                            && fminf(g[0].x, fminf(g[1].x, g[2].x)) - LEDGE_WALL <= mx && fmaxf(g[0].x, fmaxf(g[1].x, g[2].x)) + LEDGE_WALL >= mx
                            && fminf(g[0].z, fminf(g[1].z, g[2].z)) - LEDGE_WALL <= mz && fmaxf(g[0].z, fmaxf(g[1].z, g[2].z)) + LEDGE_WALL >= mz) {
                            open = 0;               /* (a wall stands there) */
                        }
                    }
                }
                if (run >= 0 && (!open || fabsf(h - run_h) > 0.01f)) {
                    /* the stretch run..j of the edge's n: its side, two triangles that look out */
                    const float f0 = (float)run / (float)n, f1 = (float)j / (float)n, drop = y - run_h;
                    const float ax = p->x + ex * f0, az = p->z + ez * f0, bx = p->x + ex * f1, bz = p->z + ez * f1;
                    /* (a, b, b down) looks along (ez, -ex) when the ground's own corners turn the way that looks up */
                    const int swap = (gd > 0.0f) != (flip != 0);
                    BmapVertex a, b, ad, bd;
                    LedgeFace *f;

                    if (nfaces + 2u > cap) {
                        LedgeFace *g = (LedgeFace *)realloc(faces, (cap ? cap * 2u : 256u) * sizeof *faces);

                        if (g == NULL) {
                            rc = -1;
                            goto done;
                        }
                        faces = g;
                        cap = cap ? cap * 2u : 256u;
                    }
                    ledge_corner(&a, v, gd, ax, y, az, ax, az);
                    ledge_corner(&b, v, gd, bx, y, bz, bx, bz);
                    ledge_corner(&ad, v, gd, ax, run_h, az, ax + ox * drop, az + oz * drop);
                    ledge_corner(&bd, v, gd, bx, run_h, bz, bx + ox * drop, bz + oz * drop);
                    f = &faces[nfaces];
                    f[0].tag = f[1].tag = c->tag[i];
                    f[0].tag.keep = f[1].tag.keep = 0;
                    f[0].t[0] = swap ? b : a; f[0].t[1] = swap ? a : b; f[0].t[2] = swap ? ad : bd;
                    f[1].t[0] = swap ? b : a; f[1].t[1] = swap ? ad : bd; f[1].t[2] = swap ? bd : ad;
                    nfaces += 2u;
                    length += (double)(len * (f1 - f0));
                    run = -1;
                }
                if (open && run < 0) {
                    run = j;
                    run_h = h;
                }
            }
        }
    }
    for (i = 0; i < nfaces; i++) {
        float pos[3][3];

        for (k = 0; k < 3; k++) {
            pos[k][0] = faces[i].t[k].x;
            pos[k][1] = faces[i].t[k].y;
            pos[k][2] = faces[i].t[k].z;
        }
        if (add_tri_raw(c, faces[i].t, &faces[i].tag, pos, 0, 0) != 0) {
            rc = -1;
            goto done;
        }
        c->tag[c->ntag - 1u] = faces[i].tag;
    }
    if (getenv("BMAP_PLACE_LOG") != NULL) {
        fprintf(stderr, "bmap: ledges: %u faces down the side of %.0f units of ledge that had none (%.0f ms)\n", (unsigned)nfaces, length,
                1000.0 * (double)(clock() - t_start) / CLOCKS_PER_SEC);
    }
done:
    free(kind);
    free(shared);
    free(keys);
    free(start);
    free(gend);
    free(idx);
    free(faces);
    return rc;
}

/* The cells of the map grid that load for a battle in `zone` (1 a cell): the zone's own, the cells of other zones
 * joined to them side by side through cells of real zones (a route and the city it leads to), and the filler cells
 * (no zone: open sea, the ground between places) beside a cell that loads.  An island past open filler sea is
 * another place: Liberty Garden's grid neighbour Unity Tower, reached by its own boat, is left out.  NULL (every
 * cell loads) where the grid has no zone layer or names no cell of the zone. */
static unsigned char *grid_cells_joined(Buf mb, unsigned w, unsigned h, unsigned zone)
{
    unsigned char *keep = (unsigned char *)calloc((size_t)w * h ? (size_t)w * h : 1u, 1);
    unsigned *stack = (unsigned *)malloc(((size_t)w * h + 1u) * sizeof *stack);
    unsigned n = 0, cell, any = 0;

    if (keep == NULL || stack == NULL || 8u + (size_t)w * h * 8u > mb.n) {
        free(keep);
        free(stack);
        return NULL;
    }
#define GZ(c_) rd32(mb, 8u + w * h * 4u + (c_) * 4u)
#define GREAL(c_) (rd32(mb, 8u + (c_) * 4u) != NO_CHUNK && GZ(c_) != 0xFFFFFFFFu)
    for (cell = 0; cell < w * h; cell++) {
        if (GREAL(cell) && GZ(cell) == zone) {
            keep[cell] = 1;
            stack[n++] = cell;
            any = 1;
        }
    }
    while (n > 0) {
        const unsigned c0 = stack[--n], x = c0 % w, z = c0 / w;
        const unsigned nb[4] = { x > 0 ? c0 - 1u : c0, x + 1 < w ? c0 + 1u : c0, z > 0 ? c0 - w : c0, z + 1 < h ? c0 + w : c0 };
        int k;

        for (k = 0; k < 4; k++) {
            if (!keep[nb[k]] && GREAL(nb[k])) {
                keep[nb[k]] = 1;
                stack[n++] = nb[k];
            }
        }
    }
    for (cell = 0; cell < w * h; cell++) {
        const int x = (int)(cell % w), z = (int)(cell / w);
        int dx, dz;

        if (keep[cell] != 1 || GZ(cell) == 0xFFFFFFFFu) {
            continue;
        }
        for (dz = -1; dz <= 1; dz++) {
            for (dx = -1; dx <= 1; dx++) {
                const int xx = x + dx, zz = z + dz;
                unsigned c2;

                if (xx < 0 || zz < 0 || xx >= (int)w || zz >= (int)h) {
                    continue;
                }
                c2 = (unsigned)(zz * (int)w + xx);
                if (!keep[c2] && rd32(mb, 8u + c2 * 4u) != NO_CHUNK && GZ(c2) == 0xFFFFFFFFu) {
                    keep[c2] = 2;      /* (filler beside a cell that loads) */
                }
            }
        }
    }
#undef GZ
#undef GREAL
    free(stack);
    if (!any) {
        free(keep);
        return NULL;
    }
    return keep;
}

static void stadium_shell(BmapScene *s, unsigned zone);

int bmap_build(BmapScene *s, unsigned zone, float px, float pz, int season, int hour, int minute)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);

    if (getenv("BMAP_MODELS_DUMP") != NULL) {
        research_models(getenv("BMAP_MODELS_DUMP"));
        fprintf(stderr, "bmap: models dumped\n");
        exit(0);
    }
    Blob headers, matrix;
    Buf hb, mb;
    unsigned pcx, pcz, area, matrix_id, mode, w, h, cell;
    unsigned char *keepc = NULL;    /* (grid_cells_joined) */
    unsigned i;
    int rc = -1, wfbc_on = 0, fmat_on = 0, fmat_given = g_fmat_set, cloud_tex = -2;
    int weather = -1, weather_on = 0;
    unsigned w_slope = 0, w_offset = 0, w_light = 0;
    Area *player_area;
    BmapWfbc wfbc;

    memset(s, 0, sizeof *s);
    /* Black City and White Forest: the save's blocks (bmap_set_wfbc) or a
     * full place */
    if (zone == 0u || zone == 424u) {
        if (g_wfbc_set) {
            wfbc = g_wfbc;
            wfbc_on = 1;
        } else {
            wfbc_on = bmap_wfbc_full(zone, &wfbc) == 0;
        }
    }
    g_wfbc_set = 0;
    g_fmat_set = 0;
    weather = g_weather_next;
    g_weather_next = -1;
    if (c == NULL) {
        return -1;
    }
    {
        /* A new build: no kept remade model has its textures in this scene yet.  (They told a new build by the
         * build's own address, and a build often gets the address the last one had: the model kept the texture
         * numbers of the scene before and was drawn in whatever stood at those numbers in this one, a cave's
         * rock in a wall's picture.) */
        unsigned di;

        for (di = 0; di < g_ndones; di++) {
            g_dones[di].owner = NULL;
        }
    }
    c->season = season & 3;
    memset(&headers, 0, sizeof headers);
    memset(&matrix, 0, sizeof matrix);
    if (read_flat("a/0/1/3", &c->area_file) != 0 || arc_load(c, "a/0/1/2", 0, &headers) != 0) {
        goto out;
    }
    hb = bb_of(&headers);
    if ((size_t)(zone + 1u) * 48u > hb.n) {
        goto out;
    }
    area = rd16(hb, zone * 48u + 2u);
    matrix_id = rd16(hb, zone * 48u + 4u);
    /* the field's own matrix when it is this zone's (bmap_set_field_matrix): the maps the game's map replacement put
     * in (the version's, a story flag's: the bedroom after the first battle); it may be another member altogether */
    fmat_on = fmat_given && (g_fmat.zone == zone || g_fmat.matrix == matrix_id) && g_fmat.w * g_fmat.h <= 900u;
    if (fmat_on && g_fmat.matrix <= 0xFFFFu) {
        matrix_id = g_fmat.matrix;      /* (the file of the field's own matrix, for its zone grid) */
    }
    if (arc_load(c, "a/0/0/9", matrix_id, &matrix) != 0) {
        goto out;
    }
    mb = bb_of(&matrix);
    mode = rd16(mb, 0);
    w = rd16(mb, 4);
    h = rd16(mb, 6);
    if (w == 0u || h == 0u || 8u + (size_t)w * h * 4u > mb.n) {
        goto out;
    }
    fmat_on = fmat_on && w == g_fmat.w && h == g_fmat.h;
    player_area = area_get(c, area);
    if (player_area == NULL) {
        goto out;
    }
    load_lights(c, player_area->light_type, hour, minute);
    /* the weather the field showed: its own light in place of the area's (bmap_set_weather) */
    weather_on = weather > 0 && weather_look(weather, rd16(hb, zone * 48u + 0x1Cu) >> 9, &w_slope, &w_offset, &w_light);
    if (weather_on) {
        load_weather_lights(c, w_light, hour, minute);
    }
    {
        /* Research: BMAP_JOIN="zone ax ay az bx bz turn lx lz side width[;...]": another zone's whole map beside
         * this one: its point (bx, bz) on this map's (ax, ay, az), turned `turn` degrees about it; the line between
         * the two goes through (lx, lz), the joined map on the side `side` of it (degrees: 0 north, 90 east, 180
         * south); `width`: the strip's half width along the line (0: no limit).  BMAP_JOIN_MODE: line, whole, none. */
        const char *jn = getenv("BMAP_JOIN"), *jm = getenv("BMAP_JOIN_MODE");

        c->join_mode = jm != NULL && strcmp(jm, "whole") == 0 ? 1 : jm != NULL && strcmp(jm, "none") == 0 ? 2 : 0;
        c->join_cur = -1;
        while (jn != NULL && *jn != '\0' && c->njoin < 8) {
            unsigned jz = 0;
            float f[10];

            if (sscanf(jn, "%u %f %f %f %f %f %f %f %f %f %f", &jz, &f[0], &f[1], &f[2], &f[3], &f[4], &f[5], &f[6], &f[7], &f[8], &f[9]) == 11
                && (size_t)(jz + 1u) * 48u <= hb.n) {
                int q = c->njoin++;

                c->joins[q].zone = jz;
                c->joins[q].a[0] = f[0]; c->joins[q].a[1] = f[1]; c->joins[q].a[2] = f[2];
                c->joins[q].b[0] = f[3]; c->joins[q].b[1] = f[4];
                c->joins[q].cs = cosf(f[5] * 3.14159265f / 180.0f);
                c->joins[q].sn = sinf(f[5] * 3.14159265f / 180.0f);
                c->joins[q].l[0] = f[6]; c->joins[q].l[1] = f[7];
                c->joins[q].n[0] = sinf(f[8] * 3.14159265f / 180.0f);
                c->joins[q].n[1] = -cosf(f[8] * 3.14159265f / 180.0f);
                c->joins[q].width = f[9];
            }
            jn = strchr(jn, ';');
            if (jn != NULL) {
                jn++;
            }
        }
    }
    pcx = (unsigned)(px / CELL_UNITS);
    pcz = (unsigned)(pz / CELL_UNITS);
    (void)pcx; (void)pcz;
    keepc = mode == 1u && !fmat_on && getenv("BMAP_ALL_CELLS") == NULL ? grid_cells_joined(mb, w, h, zone) : NULL;
    for (cell = 0; cell < w * h; cell++) {
        unsigned chunk = fmat_on ? g_fmat.grid[cell] : rd32(mb, 8u + cell * 4u);
        int cx = (int)(cell % w), cz = (int)(cell / w);
        float dx, dz, x0 = (float)cx * CELL_UNITS, z0 = (float)cz * CELL_UNITS;
        unsigned cz_zone = zone, carea = area;
        Area *ar;

        if (chunk == NO_CHUNK || (keepc != NULL && !keepc[cell])) {
            continue;
        }
        dx = x0 - px > px - (x0 + CELL_UNITS) ? x0 - px : px - (x0 + CELL_UNITS);
        dz = z0 - pz > pz - (z0 + CELL_UNITS) ? z0 - pz : pz - (z0 + CELL_UNITS);
        if (dx > REACH || dz > REACH) {
            continue;
        }
        if (mode == 1u) {
            /* a cell of no zone (0xFFFFFFFF: the filler ground between
             * places, Accumula's south-west) keeps the player's area; its
             * +1 wrapped to 0 and read area 0, whose textures it lacks, so
             * the ground there was a hole */
            cz_zone = rd32(mb, 8u + w * h * 4u + cell * 4u);
            if (cz_zone != 0xFFFFFFFFu && (size_t)cz_zone * 48u + 48u <= hb.n) {
                carea = rd16(hb, cz_zone * 48u + 2u);
            }
        }
        ar = area_get(c, carea);
        if (ar == NULL) {
            continue;
        }
        c->cur_far = (u8)(dx > NEAR_REACH || dz > NEAR_REACH);
        {
            const clock_t t0 = clock();
            const int rcc = add_chunk(c, ar, chunk, cx, cz);

            g_bt[c->cur_far ? 2 : 1] += clock() - t0;
            g_bt_n[c->cur_far ? 2 : 1]++;
            if (rcc != 0) {
                goto out;
            }
        }
        if (0) {
            goto out;
        }
        if (wfbc_on && cx < 2 && cz < 2 && add_wfbc(c, ar, &wfbc, cx, cz) != 0) {
            goto out;
        }
    }
    /* the cells outside the field's grid that it shows on wide screens (a small map's, sdk/map_edges.c): no zone of
     * their own, so the player's area, as a filler cell of no zone */
    for (cell = 0; fmat_on && cell < g_fmat.nout && cell < 8u; cell++) {
        const int cx = g_fmat.out_cx[cell], cz = g_fmat.out_cz[cell];
        const float x0 = (float)cx * CELL_UNITS, z0 = (float)cz * CELL_UNITS;
        const float dx = x0 - px > px - (x0 + CELL_UNITS) ? x0 - px : px - (x0 + CELL_UNITS);
        const float dz = z0 - pz > pz - (z0 + CELL_UNITS) ? z0 - pz : pz - (z0 + CELL_UNITS);
        Area *ar = area_get(c, area);

        if (ar == NULL || g_fmat.out_block[cell] == NO_CHUNK || dx > REACH || dz > REACH) {
            continue;
        }
        c->cur_far = (u8)(dx > NEAR_REACH || dz > NEAR_REACH);
        if (add_chunk(c, ar, g_fmat.out_block[cell], cx, cz) != 0) {
            goto out;
        }
    }
    /* (the gym's devices from the game's files, in their starting state, only when the field's own objects were
     * not noted: a battle without a field before it, the spot editor) */
    if (!live_has(zone) && add_gimmicks(c, zone, px, pz) != 0) {
        goto out;
    }
    if (add_live(c, zone, px, pz) != 0) {
        goto out;
    }
    if (c->njoin > 0 && c->join_mode == 1) {
        jn_drop_whole(c, 0, -1);
    }
    {
        int q;

        for (q = 0; q < c->njoin; q++) {
            unsigned jz = c->joins[q].zone;
            Blob jm;
            Area *jar = area_get(c, rd16(hb, jz * 48u + 2u));
            size_t added = c->ntag;

            memset(&jm, 0, sizeof jm);
            if (jar != NULL && arc_load(c, "a/0/0/9", rd16(hb, jz * 48u + 4u), &jm) == 0) {
                Buf jmb = bb_of(&jm);
                unsigned jw = rd16(jmb, 4), jh = rd16(jmb, 6), jc;

                c->join_cur = q;
                for (jc = 0; jw != 0u && jh != 0u && 8u + (size_t)jw * jh * 4u <= jmb.n && jc < jw * jh; jc++) {
                    unsigned ch = rd32(jmb, 8u + jc * 4u);

                    if (ch == NO_CHUNK) {
                        continue;
                    }
                    c->cur_far = 1;
                    const clock_t t0 = clock();
                    const int rcj = add_chunk(c, jar, ch, (int)(jc % jw), (int)(jc / jw));

                    g_bt[3] += clock() - t0;
                    g_bt_n[3]++;
                    if (rcj != 0) {
                        blob_free(&jm);
                        goto out;
                    }
                }
                blob_free(&jm);
                if (c->join_mode == 1) {
                    jn_drop_whole(c, added, q);
                }
            }
            fprintf(stderr, "bmap: joined zone %u (mode %d): %u triangles\n", jz, c->join_mode, (unsigned)(c->ntag - added));
        }
    }
    c->join_cur = -2;
    {
        const clock_t t0 = clock();
        int rcs = close_coast(c) != 0 ? -1 : extend_sea(c);

        if (rcs == 0) {
            rcs = raise_sunk_ground(c);
        }
        if (rcs == 0) {
            rcs = lower_shore_lips(c);
        }
        if (rcs == 0) {
            rcs = back_cliff_feet(c);
        }
        if (rcs == 0) {
            rcs = side_open_ledges(c);
        }
        if (rcs == 0) {
            rcs = spread_water_pictures(c);
        }

        g_bt[4] += clock() - t0;
        if (rcs != 0) {
            goto out;
        }
    }
    if (0) {
        goto out;
    }
    /* the clouds: where the game counts the zone in the open air: Fly allowed (the zone header's word at 0x1E, bit
     * 13, flyEnabled) and the area an outer one (the area record's innerOuter byte, 1: the field named `indoor` here
     * holds it).  Not bit 12 (weatherEnabled): the caves have it (Wellspring Cave, Chargestone Cave, Relic Castle:
     * 71 inner zones), and had clouds under their roofs. */
    cloud_tex = -2;
    if ((((rd16(hb, zone * 48u + 0x1Eu) & 0x2000u) != 0u && player_area != NULL && player_area->indoor)
         || getenv("EIDOS_FORCE_CLOUDS") != NULL)       /* (research: clouds anywhere, to test what they change) */
        && !weather_on                                  /* (a weather's fog hides the sky: below) */
        && getenv("EIDOS_NO_CLOUDS") == NULL) {
        cloud_tex = add_clouds(c, px, pz, zone);
        if (cloud_tex == -1) {
            goto out;
        }
    }
    s->clear[0] = c->lights.clear[0]; s->clear[1] = c->lights.clear[1]; s->clear[2] = c->lights.clear[2];
    s->fog[0] = c->lights.fog[0]; s->fog[1] = c->lights.fog[1]; s->fog[2] = c->lights.fog[2];
    s->weather = weather_on ? weather : -1;
    if (weather_on) {
        /* the weather's fog in place of the zone's (only the clear weather sets the zone's own) */
        s->fog_on = 0;
        s->fog_curve = 0.0f;
        fog_set(c, zone, hb, s, w_offset, w_slope, 1);
        s->fog_sprites = getenv("BMAP_WEATHER_SPRITE_FOG") != NULL;   /* (test switch; the setting: sdk/battle_view.c) */
        s->fog_two = 1;
        if (s->fog_on) {
            /* The sky lies beyond the fog's far end, where the fog is full: it takes the fog's colour, and no
             * clouds were made (above).  (The field shows no sky; the battle's is eidos's own.) */
            memcpy(s->clear, s->fog, 3u);
        }
        if (getenv("BMAP_PLACE_LOG") != NULL) {
            fprintf(stderr, "bmap: weather %d fog slope %u offset 0x%04X light table %u: fog %s from %.1f to %.1f of the player, curve %.2f, colour %u %u %u\n",
                    weather, w_slope, w_offset, w_light, s->fog_on ? "on" : "off", (double)s->fog_start, (double)s->fog_end,
                    (double)s->fog_curve, s->fog[0], s->fog[1], s->fog[2]);
        }
    } else {
        load_fog(c, zone, hb, s);
    }
    {
        const clock_t t0 = clock();
        const int rcf = finish(c, s);


        g_bt[5] += clock() - t0;
        if (getenv("BMAP_BUILD_TIME") != NULL) {
            fprintf(stderr, "bmap build: remade %u models %ld ms; near chunks %u %ld ms; far chunks %u %ld ms; joined %u %ld ms; "
                    "sea %ld ms; finish %ld ms (the chunk times hold the remade time)\n", g_bt_n[0],
                    (long)(g_bt[0] * 1000 / CLOCKS_PER_SEC), g_bt_n[1], (long)(g_bt[1] * 1000 / CLOCKS_PER_SEC), g_bt_n[2],
                    (long)(g_bt[2] * 1000 / CLOCKS_PER_SEC), g_bt_n[3], (long)(g_bt[3] * 1000 / CLOCKS_PER_SEC),
                    (long)(g_bt[4] * 1000 / CLOCKS_PER_SEC), (long)(g_bt[5] * 1000 / CLOCKS_PER_SEC));
        }
        memset(g_bt, 0, sizeof g_bt);
        memset(g_bt_n, 0, sizeof g_bt_n);
        if (rcf != 0) {
            goto out;
        }
        free(c->tag);                   /* (the draws hold what they said) */
        c->tag = NULL;
    }
    if (0) {
        goto out;
    }
    {
        /* the cloud dome: out of the draws, for the renderers' sky pass */
        unsigned i;

        for (i = 0; i < s->nd; i++) {
            const BmapDraw *d = &s->d[i];

            if (cloud_tex >= 0 && d->tex == cloud_tex) {
                s->sky_first = d->first;
                s->sky_count = d->count;
                s->sky_tex = d->tex;
                s->sky_h = CLOUD_UP;
                s->sky_rep = (float)CLOUD_TEX * CLOUD_CELL;
                s->sky_tilt = CLOUD_TILT;
                s->sky_drift = CLOUD_DRIFT;
                memmove(&s->d[i], &s->d[i + 1u], (s->nd - i - 1u) * sizeof *s->d);
                s->nd--;
                break;
            }
        }
    }
    s->t = c->tex;
    s->nt = (unsigned)c->ntex;
    s->tex_gen = bmap_tex_gen();
    c->tex = NULL;
    if (bmap_grass_count() > 0) {
        (void)bmap_grass_atlases(s);    /* (research: the hand-made grass layers' pictures) */
    }
    memcpy(s->bob_y, c->bob_y, sizeof s->bob_y);
    scene_wall_colours(zone, s);        /* (the scene's vertices are made: finish) */
    s->bob_n = c->bob_n;
    s->has_mount = c->has_mount;
    memcpy(s->mount_t, c->mount_t, sizeof s->mount_t);
    memcpy(s->mount_fwd, c->mount_fwd, sizeof s->mount_fwd);
    s->uva = c->uva;
    s->nuva = (unsigned)c->nuva;
    c->uva = NULL;
    c->nuva = 0;
    stadium_shell(s, zone);             /* (the scene has its pictures now) */
    if (s->clear[0] < 24u && s->clear[1] < 24u && s->clear[2] < 24u) {
        /* A room or a cave has a black "sky": nothing is drawn beyond its
         * walls.  In battle the camera sees over them, so the space around
         * takes the place's own colour instead (the mean colour of what is
         * near the player, darkened), and the far haze fades into it. */
        double sum[3] = { 0.0, 0.0, 0.0 }, wsum = 0.0;
        unsigned i, j;

        for (i = 0; i < s->nd; i++) {
            const BmapDraw *d = &s->d[i];
            double tc[3] = { 1.0, 1.0, 1.0 };

            if (d->far || d->count == 0 || d->first + d->count > s->nv) {
                continue;
            }
            if (d->tex >= 0 && (unsigned)d->tex < s->nt) {
                const BmapTexture *t = &s->t[d->tex];
                double a = 0.0;
                int q;

                tc[0] = tc[1] = tc[2] = 0.0;
                for (q = 0; q < t->w * t->h; q++) {
                    double w = t->rgba[q * 4 + 3] / 255.0;

                    tc[0] += t->rgba[q * 4] * w;
                    tc[1] += t->rgba[q * 4 + 1] * w;
                    tc[2] += t->rgba[q * 4 + 2] * w;
                    a += w;
                }
                if (a <= 0.0) {
                    continue;
                }
                tc[0] /= a * 255.0; tc[1] /= a * 255.0; tc[2] /= a * 255.0;
            }
            for (j = d->first; j < d->first + d->count; j++) {
                const BmapVertex *v = &s->v[j];
                double dx = v->x - px, dz = v->z - pz;

                if (dx * dx + dz * dz > 400.0 * 400.0) {
                    continue;
                }
                sum[0] += v->r * tc[0];
                sum[1] += v->g * tc[1];
                sum[2] += v->b * tc[2];
                wsum += 1.0;
            }
        }
        if (wsum > 0.0) {
            for (i = 0; i < 3; i++) {
                s->clear[i] = (u8)(sum[i] / wsum * 0.55);
            }
        }
    }
    build_ground(c, s, px, pz);
    rc = 0;
out:
    free(keepc);
    for (i = 0; i < c->nareas; i++) {
        area_free(&c->areas[i]);
    }
    for (i = 0; i < c->ntsets; i++) {
        blob_free(&c->tsets[i]);
    }
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    if (c->tex != NULL) {
        for (i = 0; i < c->ntex; i++) {
            free(c->tex[i].rgba);
        }
    }
    for (i = 0; i < c->narcs; i++) {
        bw_arc_close(&c->arcs[i].f);
    }
    free(c->ents);
    free(c->tex);
    free(c->texrefs);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->walk);
    for (i = 0; i < c->nuva; i++) {
        free(c->uva[i].m);
    }
    free(c->uva);
    free((void *)c->uva_key);
    blob_free(&c->area_file);
    blob_free(&headers);
    blob_free(&matrix);
    free(c);
    if (rc != 0) {
        bmap_free(s);
    }
    return rc;
}

/* All the models of this stamp are in the store (bmap_prepare went through): its mark, a file beside them. */
static void prepared_path(char *path, size_t n)
{
    snprintf(path, n, "%s/prepared.txt", g_store_dir);
}

int bmap_prepared(void)
{
    char path[720];
    unsigned long long sum = 0;
    FILE *f;
    int ok;

    if (g_store_dir[0] == '\0') {
        return 0;
    }
    prepared_path(path, sizeof path);
    f = fopen(path, "rb");
    if (f == NULL) {
        return 0;
    }
    ok = fscanf(f, "%llx", &sum) == 1 && sum == g_store_stamp;
    fclose(f);
    return ok;
}

/* The place of a remade model in the table, when it was not made yet in this run of bmap_prepare; -1. */
static int prepare_want(const char *key, const unsigned char *had)
{
    const BmapRemade *e = bmap_remade_find(key);
    const ptrdiff_t at = e != NULL ? e - bmap_remade_at(0) : -1;

    return at >= 0 && at < 512 && !had[at] ? (int)at : -1;
}

int bmap_prepare(volatile int *done, volatile int *total, volatile int *stop)
{
    static unsigned char had[512], area_had[65536 / 8], chunk_had[65536 / 8];
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Blob headers, chunk, matrix;
    unsigned zone, nz, i, n = 0;
    int rc = -1;

    memset(had, 0, sizeof had);
    memset(area_had, 0, sizeof area_had);
    memset(chunk_had, 0, sizeof chunk_had);
    memset(&headers, 0, sizeof headers);
    while (bmap_remade_at(n) != NULL) {
        n++;
    }
    *done = 0;
    *total = (int)n;
    if (c == NULL || g_store_dir[0] == '\0' || read_flat("a/0/1/3", &c->area_file) != 0
        || arc_load(c, "a/0/1/2", 0, &headers) != 0) {
        goto out;
    }
    dones_drop();
    nz = (unsigned)(headers.n / 48u);
    for (zone = 0; zone < nz && !*stop; zone++) {
        const Buf hb = bb_of(&headers);
        const unsigned area = rd16(hb, zone * 48u + 2u);
        char key[24], set[40];
        Area *ar;
        Buf mb;
        unsigned w, h, k;
        Blob *gs;
        int at;

        ar = area_get(c, area);
        if (ar == NULL) {
            continue;
        }
        if (!(area_had[area >> 3] & (1u << (area & 7u)))) {
            area_had[area >> 3] |= (unsigned char)(1u << (area & 7u));
            snprintf(set, sizeof set, "b%d_%u", ar->indoor, ar->id);
            for (i = 0; i < ar->nb && !*stop; i++) {
                snprintf(key, sizeof key, "b%d_%05u", ar->indoor, ar->bids[i]);
                if ((at = prepare_want(key, had)) >= 0) {
                    (void)done_get_key(c, key, &ar->bmodels[i], set, bb_of(&ar->btex));
                    dones_drop();
                    had[at] = 1;
                    ++*done;
                }
            }
        }
        memset(&matrix, 0, sizeof matrix);
        if (arc_load(c, "a/0/0/9", rd16(hb, zone * 48u + 4u), &matrix) == 0) {
            mb = bb_of(&matrix);
            w = rd16(mb, 4);
            h = rd16(mb, 6);
            for (k = 0; 8u + (size_t)(k + 1u) * 4u <= mb.n && k < w * h && !*stop; k++) {
                const unsigned ch = rd32(mb, 8u + k * 4u);
                Model md;

                if (ch == NO_CHUNK || ch > 65535u || (chunk_had[ch >> 3] & (1u << (ch & 7u)))) {
                    continue;
                }
                chunk_had[ch >> 3] |= (unsigned char)(1u << (ch & 7u));
                snprintf(key, sizeof key, "m%05u", ch);
                if ((at = prepare_want(key, had)) < 0 || arc_load(c, "a/0/0/8", ch, &chunk) != 0) {
                    continue;
                }
                gs = ground_set(c, ar->texset);
                snprintf(set, sizeof set, "g%u", ar->texset);
                if (gs != NULL && rd32(bb_of(&chunk), 4) < chunk.n
                    && model_parse(sub(bb_of(&chunk), rd32(bb_of(&chunk), 4)), &md) == 0) {
                    (void)done_get_key(c, key, &md, set, bb_of(gs));
                    model_free(&md);
                    dones_drop();
                    had[at] = 1;
                    ++*done;
                }
                blob_free(&chunk);
            }
            blob_free(&matrix);
        }
        /* (the areas and the ground sets of this zone are not kept: the tables hold 64 of each) */
        for (i = 0; i < c->nareas; i++) {
            area_free(&c->areas[i]);
        }
        c->nareas = 0;
        for (i = 0; i < c->ntsets; i++) {
            blob_free(&c->tsets[i]);
        }
        c->ntsets = 0;
    }
    rc = *stop ? 1 : 0;
out:
    if (c != NULL) {
        for (i = 0; i < c->narcs; i++) {
            bw_arc_close(&c->arcs[i].f);
        }
        blob_free(&c->area_file);
        free(c);
    }
    blob_free(&headers);
    if (rc == 0) {
        char path[720];
        FILE *f;

        prepared_path(path, sizeof path);
        f = fopen(path, "wb");
        if (f != NULL) {
            fprintf(f, "%llx\n", g_store_stamp);
            fclose(f);
        }
        *done = *total;                 /* (a few entries name models no map holds by that name: live objects) */
    }
    return rc;
}

unsigned bmap_tex_gen(void)
{
    static unsigned gen;

    if (++gen == 0) {
        gen = 1;
    }
    return gen;
}

void bmap_only_pictures(BmapScene *s)
{
    BmapScene t = *s;

    /* (the rest is freed as a scene with no pictures) */
    s->t = NULL;
    s->nt = 0;
    s->mips = NULL;
    s->n_mips = 0;
    s->tex_key = NULL;
    bmap_free(s);
    s->t = t.t;
    s->nt = t.nt;
    s->mips = t.mips;
    s->n_mips = t.n_mips;
    s->tex_key = t.tex_key;
    s->tex_gen = t.tex_gen;
}

void bmap_free(BmapScene *s)
{
    unsigned i;
    Priv *g = (Priv *)s->priv;

    free(s->v);
    free(s->d);
    free(s->prep);
    free(s->trees);
    free(s->objs);
    free(s->leaf);
    free(s->bound);
    if (s->shared) {                    /* a copy (bmap_copy): the rest is the original's */
        memset(s, 0, sizeof *s);
        return;
    }
    for (i = 0; i < s->n_mips; i++) {
        free(s->mips[i]);
    }
    free(s->mips);
    free(s->tex_key);
    for (i = 0; i < s->nt; i++) {
        free(s->t[i].rgba);
    }
    free(s->t);
    for (i = 0; i < s->nuva; i++) {
        free(s->uva[i].m);
    }
    free(s->uva);
    if (g != NULL) {
        free(g->tri);
        free(g->start);
        free(g->idx);
        free(g->walk);
        free(g->wy[0]);
        free(g->wy[1]);
        free(g->wenc[0]);
        free(g->wenc[1]);
        free(g);
    }
    memset(s, 0, sizeof *s);
}

/* ------------------------------------------------------------------ */
/* NPC sprite cells (bmap_npc.c)                                       */
/* ------------------------------------------------------------------ */

/* One cw x ch cell of a field billboard texture file (a BTX0 in a/0/4/9).
 * The file holds one or more textures cut into cells, row by row, textures in
 * dictionary order (the game uploads them back to back and indexes cells
 * across them).  All textures use the file's first palette.  Returns 0 and a
 * malloc'd cw*ch*4 straight-alpha picture, or -1. */
int bmap_btx_cell(const unsigned char *data, size_t size, int cw, int ch,
                  unsigned cell, unsigned char **out)
{
    Buf d, blk;
    Dict td, pd;
    char pal[17], nm[17];
    unsigned ti, first = 0u;
    u8 *copy = (u8 *)malloc(size > 0u ? size : 1u);
    int rc = -1;

    if (copy == NULL) {
        return -1;
    }
    memcpy(copy, data, size);
    d.p = copy;
    d.n = size;
    if (cw <= 0 || ch <= 0 || container_block(d, "TEX0", &blk) != 0 ||
        dict_parse(blk, 0x3C, &td) != 0 ||
        dict_parse(blk, 0x3C + rd16(blk, 0x3C + 2), &pd) != 0 || pd.count == 0u) {
        free(copy);
        return -1;
    }
    /* The field draws billboards with colour 0 transparent whatever the
     * texture's own flag says, so set the flag on every texture first. */
    for (ti = 0; ti < td.count; ti++) {
        u8 *flags = copy + (size_t)(blk.p - copy) + td.rec + ti * 8u + 3u; /* params, high byte */

        *flags |= 0x20u;
    }
    dict_name(&pd, 0, pal);
    for (ti = 0; ti < td.count; ti++) {
        Image img;
        unsigned per, cols;

        dict_name(&td, ti, nm);
        memset(&img, 0, sizeof img);
        if (decode_block(blk, nm, pal, &img) != 0) {
            break;
        }
        cols = (unsigned)(img.w / cw);
        per = cols * (unsigned)(img.h / ch);
        if (per != 0u && cell < first + per) {
            unsigned c = cell - first, x0 = (c % cols) * (unsigned)cw,
                     y0 = (c / cols) * (unsigned)ch, y;
            u8 *o = (u8 *)malloc((size_t)cw * (size_t)ch * 4u);

            if (o == NULL) {
                free(img.rgba);
                break;
            }
            for (y = 0; y < (unsigned)ch; y++) {
                memcpy(o + (size_t)y * (size_t)cw * 4u,
                       img.rgba + ((size_t)(y0 + y) * (size_t)img.w + x0) * 4u,
                       (size_t)cw * 4u);
            }
            free(img.rgba);
            *out = o;
            rc = 0;
            break;
        }
        first += per;
        free(img.rgba);
    }
    free(copy);
    return rc;
}

/* A model file (BMD0) placed into a built scene: the field's 3D objects
 * (bmap_npc.c).  The model stands at (x, y, z) turned `turns` of a full
 * circle about y (0 faces +z), its textures from `btx` (a BTX0) or, when
 * that is empty, from the BMD0 itself.  It is lit by the fixed lights
 * (the zone's own light keyframe is not kept after the build).  The scene
 * must be the original of bmap_build, not a bmap_copy: its vertices, draws
 * and textures are grown in place.  New draws keep the opaque-then-
 * translucent order.  Returns 0 on success. */
int bmap_add_bmd(BmapScene *s, const unsigned char *bmd, size_t bmd_n,
                 const unsigned char *btx, size_t btx_n, const char *key,
                 float x, float y, float z, float turns)
{
    Ctx *c = (Ctx *)calloc(1, sizeof *c);
    Model md;
    Buf data, set;
    BmapScene t;
    Aff base;
    float tr[3];
    BmapVertex *nv;
    BmapDraw *nd;
    BmapTexture *nt;
    unsigned i, ot = 0, o, n, first_tr;
    int rc = -1;

    if (c == NULL || s->shared) {
        free(c);
        return -1;
    }
    data.p = bmd;
    data.n = bmd_n;
    set.p = btx_n ? btx : bmd;
    set.n = btx_n ? btx_n : bmd_n;
    memset(&t, 0, sizeof t);
    lights_fixed(&c->lights);
    if (model_parse(data, &md) != 0) {
        free(c);
        return -1;
    }
    tr[0] = x; tr[1] = y; tr[2] = z;
    base = aff_yaw(turns, tr);
    if (add_model(c, &md, key, set, &base, 0, NULL) == 0 && c->ntag > 0 && finish(c, &t) == 0) {
        nv = (BmapVertex *)realloc(s->v, (s->nv + t.nv) * sizeof *nv);
        if (nv != NULL) {
            s->v = nv;
        }
        nt = (BmapTexture *)realloc(s->t, (s->nt + c->ntex) * sizeof *nt);
        if (nt != NULL) {
            s->t = nt;
        }
        nd = (BmapDraw *)malloc((s->nd + t.nd + 1u) * sizeof *nd);
        if (nv != NULL && nt != NULL && nd != NULL) {
            memcpy(s->v + s->nv, t.v, t.nv * sizeof *nv);
            memcpy(s->t + s->nt, c->tex, c->ntex * sizeof *nt);   /* the scene owns the pixels now */
            ot = s->nt;
            for (i = 0; i < t.nd; i++) {
                t.d[i].first += s->nv;
                if (t.d[i].tex >= 0) {
                    t.d[i].tex += (int)ot;
                }
            }
            /* opaque old, opaque new, translucent old, translucent new */
            for (first_tr = 0; first_tr < s->nd && !s->d[first_tr].translucent; first_tr++) {
            }
            o = 0;
            memcpy(nd + o, s->d, first_tr * sizeof *nd);
            o += first_tr;
            for (n = 0; n < t.nd && !t.d[n].translucent; n++) {
            }
            memcpy(nd + o, t.d, n * sizeof *nd);
            o += n;
            memcpy(nd + o, s->d + first_tr, (s->nd - first_tr) * sizeof *nd);
            o += s->nd - first_tr;
            memcpy(nd + o, t.d + n, (t.nd - n) * sizeof *nd);
            o += t.nd - n;
            free(s->d);
            s->d = nd;
            s->nd = o;
            s->nv += t.nv;
            s->nt += (unsigned)c->ntex;
            s->tex_gen = bmap_tex_gen();
            c->ntex = 0;
            nd = NULL;
            rc = 0;
        } else {
            free(nd);
        }
        free(t.v);
        free(t.d);
    }
    model_free(&md);
    for (i = 0; i < c->ntex; i++) {
        free(c->tex[i].rgba);
    }
    for (i = 0; i < c->nents; i++) {
        free(c->ents[i].rgba);
    }
    free(c->tex);
    free(c->texrefs);
    free(c->ents);
    free(c->v);
    free(c->tag);
    free(c->gt);
    free(c->walk);
    free(c);
    return rc;
}

/* The inside of Nimbasa City's two sports buildings, the Big Stadium and the Small Court.
 *
 * The game draws a sports floor as the pitch or the court alone: turf, lines, goal posts, and nothing round it (the
 * field's steep camera never shows more).  A battle's low camera looks across the floor into the empty room.  So the
 * room gets the building it stands in: four walls and a roof, made of that building's own pictures (the model of the
 * city outside), three times as large as outside, which stands the wall's top over the goal posts (208 high):
 *   - the Big Stadium (model b1_00109: the football, baseball and soccer fields): a wall of its siding (the picture's
 *     left half, its drawn rows; the outside's open rows between the boards are left out) 204 high, over it its row
 *     of windows 99 high, a window every 96 units, and a roof of its dome's glass, a pane 96 by 48;
 *   - the Small Court (model b1_00110: the tennis and basketball courts): a wall of its panelled front, a panel 96
 *     wide and 192 high, and a roof in its dome's blue bands.
 * Every pixel of a wall's picture is drawn, a window's pane in the picture's own colour for it (the daylight; the
 * outside leaves the panes clear).  The roof: four slopes that rise 129 over 219, and a level middle.  A room is
 * square as its floor is; the faces look into the room only (a camera beyond a wall sees the floor).  The walls are
 * lit as the builders light a thing's sides: the north full, the east and west 0.86, the south 0.78.
 *
 * k_shell_kinds: a building: its model in the pack, its pictures (the wall, the row over it or none, the roof), the
 * wall's and the row's heights outside, and how the wall's picture goes on (0: the siding, its left half stretched
 * along the wall; else the picture's width outside, repeated).
 * k_stadium_rooms: a room's zone, its building, the box of its floor (map units) and the floor's height. */
static const struct {
    unsigned model;
    const char *wall, *row, *roof;
    float wall_h, row_h, wall_w;
} k_shell_kinds[] = {
    { 109u, "c4_bp05", "c4_bp02", "c4_bp01", 68.0f, 33.0f, 0.0f },      /* the Big Stadium */
    { 110u, "c4_tc01", NULL, "c4_tc04", 64.0f, 0.0f, 32.0f },       /* the Small Court */
};
static const struct {
    unsigned zone, kind;
    float x0, x1, z0, z1, y;
} k_stadium_rooms[] = {
    { 81u, 0u, -48.0f, 1072.0f, -48.0f, 608.0f, -6.0f },        /* the Big Stadium's football field */
    { 82u, 0u, -80.0f, 1104.0f, -96.0f, 1120.0f, -6.0f },       /* ... its baseball field (its poles reach 379, under the roof's level middle) */
    { 83u, 0u, -48.0f, 1072.0f, -48.0f, 608.0f, -6.0f },        /* ... its soccer field */
    { 86u, 1u, -64.0f, 576.0f, -1.0f, 512.0f, -6.0f },          /* the Small Court's tennis court */
    { 87u, 1u, -64.0f, 576.0f, -1.0f, 512.0f, -6.0f },          /* ... its basketball court */
};
#define SHELL_K 3.0f                    /* the outside's pictures, this many times as large */
#define SHELL_PACK 6u                   /* the pack of a/2/2/9 (and its pictures, a/1/7/6) that holds both buildings */

typedef struct {
    BmapVertex *v;
    unsigned n, cap;
    int fail;
} ShellMesh;

static void shell_quad(ShellMesh *m, const float p[4][3], const float uv[4][2], float shade)
{
    static const int ix[6] = { 0, 1, 2, 0, 2, 3 };
    const unsigned char c = (unsigned char)(255.0f * shade);
    int k;

    if (m->n + 6u > m->cap) {
        const unsigned nc = m->cap ? m->cap * 2u : 96u;
        BmapVertex *nv = (BmapVertex *)realloc(m->v, nc * sizeof *nv);

        if (nv == NULL) {
            m->fail = 1;
            return;
        }
        m->v = nv;
        m->cap = nc;
    }
    for (k = 0; k < 6; k++) {
        BmapVertex *q = &m->v[m->n++];

        memset(q, 0, sizeof *q);
        q->x = p[ix[k]][0];
        q->y = p[ix[k]][1];
        q->z = p[ix[k]][2];
        q->u = uv[ix[k]][0];
        q->v = uv[ix[k]][1];
        q->r = q->g = q->b = c;
        q->a = 255;
    }
}

/* A band of a wall from (ax, az) to (bx, bz), from y0 up to y1: it looks to the left of the way from a to b. */
static void shell_band(ShellMesh *m, float ax, float az, float bx, float bz, float y0, float y1, float u1, float shade)
{
    const float p[4][3] = { { ax, y0, az }, { bx, y0, bz }, { bx, y1, bz }, { ax, y1, az } };
    const float uv[4][2] = { { 0.0f, 1.0f }, { u1, 1.0f }, { u1, 0.0f }, { 0.0f, 0.0f } };

    shell_quad(m, p, uv, shade);
}

static void stadium_shell(BmapScene *s, unsigned zone)
{
    static const float shade[4] = { 1.0f, 0.86f, 0.78f, 0.86f };                   /* north, east, south, west */
    const float K = SHELL_K;
    const char *names[3];
    Ctx *c0, *c = NULL;
    Blob bfile, btex;
    Buf m;
    Model md;
    BmapScene t;
    Aff base = aff_identity();
    ShellMesh mesh[3];
    BmapTexture pic[3], made[3];
    BmapVertex *nv;
    BmapTexture *nt;
    BmapDraw *nd;
    unsigned room, kind, n, k, i, first_tr, o, total = 0, ndraw = 0, slot[3];
    int have = 0, parsed = 0;

    for (room = 0; room < sizeof k_stadium_rooms / sizeof k_stadium_rooms[0] && k_stadium_rooms[room].zone != zone; room++) {
    }
    if (room == sizeof k_stadium_rooms / sizeof k_stadium_rooms[0] || s->shared || getenv("BMAP_NO_SHELL") != NULL) {
        return;
    }
    kind = k_stadium_rooms[room].kind;
    names[0] = k_shell_kinds[kind].wall;
    names[1] = k_shell_kinds[kind].row;
    names[2] = k_shell_kinds[kind].roof;
    memset(mesh, 0, sizeof mesh);
    memset(pic, 0, sizeof pic);
    memset(made, 0, sizeof made);
    memset(&bfile, 0, sizeof bfile);
    memset(&btex, 0, sizeof btex);
    memset(&t, 0, sizeof t);
    c0 = (Ctx *)calloc(1, sizeof *c0);
    if (c0 == NULL) {
        return;
    }
    /* the building as the city draws it, alone: its pictures */
    if (arc_load(c0, "a/2/2/9", SHELL_PACK, &bfile) != 0 || arc_load(c0, "a/1/7/6", SHELL_PACK, &btex) != 0) {
        goto out;
    }
    m = bb_of(&bfile);
    n = m.n > 2u ? m.p[2] / 2u : 0u;
    for (k = 0; k < n && !parsed; k++) {
        const u32 def = rd32(m, 4u + k * 4u), file = rd32(m, 4u + (n + k) * 4u);

        if (file < m.n && def + 2u <= m.n && rd16(m, def) == k_shell_kinds[kind].model && model_parse(sub(m, file), &md) == 0) {
            parsed = 1;
        }
    }
    c = parsed ? (Ctx *)calloc(1, sizeof *c) : NULL;
    if (c == NULL) {
        goto out;
    }
    lights_fixed(&c->lights);
    c->obj = 1;
    if (add_model(c, &md, "shell", bb_of(&btex), &base, 2, NULL) != 0 || c->ntag == 0 || finish(c, &t) != 0) {
        goto out;
    }
    for (i = 0; i < (unsigned)c->ntex; i++) {
        if (getenv("BMAP_SHELL_LOG") != NULL) {
            fprintf(stderr, "bmap: shell: the building's picture %s, %d x %d\n", c->tex[i].name, c->tex[i].w, c->tex[i].h);
        }
        for (k = 0; k < 3u; k++) {
            if (names[k] != NULL && strcmp(c->tex[i].name, names[k]) == 0 && c->tex[i].rgba != NULL) {
                pic[k] = c->tex[i];
                have |= 1 << k;
            }
        }
    }
    if ((have | (names[1] == NULL ? 2 : 0)) != 7 || pic[0].w < 16 || pic[0].h < 16 || pic[2].w < 8 || pic[2].h < 8) {
        goto out;
    }
    /* the room's own pictures: every pixel drawn */
    for (k = 0; k < 3u; k++) {
        const int half = k == 0 && k_shell_kinds[kind].wall_w == 0.0f;       /* the siding: the left half's drawn rows */
        int rows[256], nr = 0, x, y, w;

        if (names[k] == NULL) {
            continue;
        }
        w = half ? pic[k].w / 2 : pic[k].w;
        for (y = 0; y < pic[k].h && y < 256; y++) {
            /* (a row of the siding is drawn when its pixel in column 4 is; any other picture: every row) */
            if (!half || pic[k].rgba[((size_t)y * (size_t)pic[k].w + 4u) * 4u + 3u] >= 128) {
                rows[nr++] = y;
            }
        }
        if (nr == 0) {
            goto out;
        }
        made[k].w = w;
        made[k].h = nr;
        made[k].rgba = (unsigned char *)malloc((size_t)w * (size_t)nr * 4u);
        if (made[k].rgba == NULL) {
            goto out;
        }
        for (y = 0; y < nr; y++) {
            for (x = 0; x < w; x++) {
                unsigned char *d = &made[k].rgba[((size_t)y * (size_t)w + (size_t)x) * 4u];

                memcpy(d, &pic[k].rgba[((size_t)rows[y] * (size_t)pic[k].w + (size_t)x) * 4u], 4u);
                d[3] = 255;
            }
        }
        made[k].repeat_s = made[k].repeat_t = 1;
    }
    {
        const float x0 = k_stadium_rooms[room].x0, x1 = k_stadium_rooms[room].x1, z0 = k_stadium_rooms[room].z0, z1 = k_stadium_rooms[room].z1;
        const float y0 = k_stadium_rooms[room].y, h1 = y0 + k_shell_kinds[kind].wall_h * K, h2 = h1 + k_shell_kinds[kind].row_h * K;
        const float rise = 43.0f * K, run = 73.0f * K, yr = h2 + rise, sl = sqrtf(rise * rise + run * run);
        const float ru = (float)pic[2].w * K, rv = (float)pic[2].h * K;      /* the roof's picture, once */
        const float cx[5] = { x0, x1, x1, x0, x0 }, cz[5] = { z0, z0, z1, z1, z0 };       /* the corners: the north wall first */
        const float ix[5] = { x0 + run, x1 - run, x1 - run, x0 + run, x0 + run }, iz[5] = { z0 + run, z0 + run, z1 - run, z1 - run, z0 + run };

        for (k = 0; k < 4u; k++) {
            const float len = fabsf(cx[k + 1] - cx[k]) + fabsf(cz[k + 1] - cz[k]);
            const float p[4][3] = { { cx[k], h2, cz[k] }, { cx[k + 1], h2, cz[k + 1] }, { ix[k + 1], yr, iz[k + 1] }, { ix[k], yr, iz[k] } };
            const float uv[4][2] = { { 0.0f, sl / rv }, { len / ru, sl / rv }, { (len - run) / ru, 0.0f }, { run / ru, 0.0f } };
            const float ww = k_shell_kinds[kind].wall_w;

            shell_band(&mesh[0], cx[k], cz[k], cx[k + 1], cz[k + 1], y0, h1, ww == 0.0f ? 1.0f : len / (ww * K), shade[k]);
            if (names[1] != NULL) {
                shell_band(&mesh[1], cx[k], cz[k], cx[k + 1], cz[k + 1], h1, h2, len / ((float)pic[1].w * K), shade[k]);
            }
            shell_quad(&mesh[2], p, uv, 0.92f);
        }
        {
            const float p[4][3] = { { ix[0], yr, iz[0] }, { ix[1], yr, iz[1] }, { ix[2], yr, iz[2] }, { ix[3], yr, iz[3] } };
            const float uv[4][2] = { { 0.0f, 0.0f }, { (ix[1] - ix[0]) / ru, 0.0f }, { (ix[1] - ix[0]) / ru, (iz[2] - iz[1]) / rv },
                                     { 0.0f, (iz[2] - iz[1]) / rv } };

            shell_quad(&mesh[2], p, uv, 1.0f);
        }
    }
    for (k = 0; k < 3u; k++) {
        if (mesh[k].fail) {
            goto out;
        }
        if (mesh[k].n > 0u) {
            slot[ndraw++] = k;
            total += mesh[k].n;
        }
    }
    nv = (BmapVertex *)realloc(s->v, (s->nv + total) * sizeof *nv);
    if (nv != NULL) {
        s->v = nv;
    }
    nt = (BmapTexture *)realloc(s->t, (s->nt + ndraw) * sizeof *nt);
    if (nt != NULL) {
        s->t = nt;
    }
    nd = (BmapDraw *)malloc((s->nd + ndraw) * sizeof *nd);
    if (nv == NULL || nt == NULL || nd == NULL) {
        free(nd);
        goto out;
    }
    /* the room's draws: solid, after the scene's solid ones */
    for (first_tr = 0; first_tr < s->nd && !s->d[first_tr].translucent; first_tr++) {
    }
    memcpy(nd, s->d, first_tr * sizeof *nd);
    o = s->nv;
    for (i = 0; i < ndraw; i++) {
        BmapDraw *d = &nd[first_tr + i];

        k = slot[i];
        memcpy(s->v + o, mesh[k].v, mesh[k].n * sizeof *nv);
        memset(d, 0, sizeof *d);
        d->tex = (int)(s->nt + i);
        d->first = o;
        d->count = mesh[k].n;
        d->alpha = 31;
        d->cull = 1;
        o += mesh[k].n;
        s->t[s->nt + i] = made[k];              /* the scene owns the pixels now */
        made[k].rgba = NULL;
    }
    memcpy(nd + first_tr + ndraw, s->d + first_tr, (s->nd - first_tr) * sizeof *nd);
    free(s->d);
    s->d = nd;
    s->nd += ndraw;
    s->nv += total;
    s->nt += ndraw;
    s->tex_gen = bmap_tex_gen();
out:
    for (k = 0; k < 3u; k++) {
        free(mesh[k].v);
        free(made[k].rgba);
    }
    free(t.v);
    free(t.d);
    if (parsed) {
        model_free(&md);
    }
    if (c != NULL) {
        for (i = 0; i < (unsigned)c->ntex; i++) {
            free(c->tex[i].rgba);
        }
        for (i = 0; i < (unsigned)c->nents; i++) {
            free(c->ents[i].rgba);
        }
        free(c->tex);
        free(c->texrefs);
        free(c->ents);
        free(c->v);
        free(c->tag);
        free(c->gt);
        free(c->walk);
        free(c);
    }
    for (i = 0; i < c0->narcs; i++) {
        bw_arc_close(&c0->arcs[i].f);
    }
    blob_free(&bfile);
    blob_free(&btex);
    free(c0);
}
