/*
 * engine/platform/plat_sdlgpu3d.c -- the DS 3D engine on the SDL3 GPU
 * backend: plat_gl3d.c's renderer on SDL's GPU API, rule for rule (its
 * file comment has the rules: the polygons, edge marking, fog, the battle
 * backdrop).
 *
 * What differs from the OpenGL renderer, and why:
 *
 *   - the polygon ID target is R8 UNORM (the ID over 255), not R8UI: an
 *     integer target's clear colour is not portable across SDL's drivers,
 *     and a UNORM one multisamples and samples everywhere;
 *   - the depth the edge and fog passes read is a copy the shaders write
 *     into an R32 float target beside the depth buffer (the target's write
 *     mask follows the depth write): a depth-stencil texture cannot be
 *     sampled on every driver (Metal has no D24);
 *   - clip z is taken from GL's -w..w to 0..w in the vertex shaders, so the
 *     depth values are GL's, and the w-buffer's w comes from a perspective-
 *     corrected varying rather than the fragment position's w, whose
 *     meaning differs between the drivers;
 *   - the frames are top-down (row 0 at the top), so a read needs no flip
 *     and the presenter's shaders sample them as they are;
 *   - anti-aliasing (DISP3DCNT bit 4) is the 2x render the OpenGL renderer
 *     uses where integer targets cannot multisample (Apple), everywhere;
 *   - each OpenGL state the draws switch between (the depth test and write,
 *     the stencil rule, the ID write, the culling, the blending) is one
 *     pipeline, made the first time it is needed and kept (pipe_get).
 */
#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_sdlgpu_int.h"
#include "shaders/shaders_gen.h"
#ifdef far
#undef far /* the windows headers define it; BmapDraw has a member of that name */
#endif
#include "bmap.h"
#include "bmap_mips.h"
#include "bmap_leaf.h"
#ifdef EIDOS_PS4
#include "settings.h"
#endif
#include "bmap_place.h"
#include "g3d.h"
#include "hw3d.h"
#include "prof.h"
#include "plat_thread.h"

/* A step of the GPU 3D path failed: said once a place (the caller falls
 * back to the software rasteriser, which costs about 10 ms a frame). */
static int sg_fail(int line)
{
    static unsigned char said[4096];

    if (line >= 0 && line < (int)sizeof said && !said[line]) {
        said[line] = 1;
        fprintf(stderr, "eidos: GPU 3D failed at plat_sdlgpu3d.c:%d (%s)\n", line, SDL_GetError());
    }
    return -1;
}
#define SG_FAIL() sg_fail(__LINE__)

#define FLOATS_PER_VERTEX 9u
#define STENCIL_GAME 0x80u
#define STENCIL_IDS 0x7Fu
#define ATTR_DEFAULT (((u32)1 << 6) | ((u32)1 << 7) | ((u32)31 << 16))
#define AA_MAX_PIXELS (2048 * 1536)
#define BD_CORE_CUT 0.99f
#define BD_SOFT_ONLY(d) ((d)->alpha >= 31u)

enum {
    SG3D_ENV_ANIM_HOLD = 0, SG3D_ENV_EDGE = 1, SG3D_ENV_EDGE_WIDTH = 2, SG3D_ENV_HIDE_SPRITES = 3,
    SG3D_ENV_GL_ES = 4
};
/* A test switch's value, read from the environment once (the 3D passes ask
 * every frame and for every sprite polygon; the switches are set before the
 * program starts). */
static const char *sg3d_env(int which)
{
    static const char *const names[5] = {
        "EIDOS_ANIM_HOLD", "EIDOS_EDGE", "EIDOS_EDGE_WIDTH", "EIDOS_HIDE_SPRITES", "EIDOS_GL_ES"
    };
    static const char *val[5];
    static unsigned char done[5];

    if (!done[which]) {
        val[which] = getenv(names[which]);
        done[which] = 1;
    }
    return val[which];
}

static u8 c5to8(u32 v)
{
    v &= 31u;
    return (u8)((v << 3) | (v >> 2));
}

/* The uniforms, laid out as the shaders' cbuffers (16-byte rows). */
typedef struct G3dUniforms {
    int a[4];           /* mode, alpha5, textured, pass */
    int b[4];           /* texture w, h, alpha ref, ID  */
    int wrap[4];
    int c[4];           /* toon, highlight, front, back */
    int d[4];           /* w-buffer                     */
    float e[4];         /* a sprite's depth (0: its own) */
    float toon[32][4];
    float sfog[4];      /* a battle sprite under the map's fog (Extras > Weather haze): the colour, and how much */
    float cap[4];       /* a texture read from the display capture: its first texel's place in the capture (x, y),
                           the horizontal factor (G3dSnapshot.cap_sx), 1 to read it from the wide picture */
    float capmap[4];    /* a capture pixel to the wide picture's coordinates (SdlGpu.wide_map) */
} G3dUniforms;

typedef struct EdgeUniforms {
    int p0[4];          /* step, variant, clear ID */
    float p1[4];        /* clear depth             */
    float edge[8][4];
} EdgeUniforms;

typedef struct FogUniforms {
    float fogc[4];
    float p0[4];        /* offset, step, alpha only */
    float clearc[4];
    float table[32][4];
} FogUniforms;

typedef struct BdVertexUniforms {
    float r[4][4];
    float eye[4];
    float pivot[4];
    int bb[4];
    float uv0[4];
    float uv1[4];
} BdVertexUniforms;

typedef struct BdFragmentUniforms {
    float eye[4];
    float fog[4];
    float fogc[4];
    int flags[4];       /* textured, front pass, Pokemon count */
    float cut[4];       /* alpha, cut, cut_hi                  */
    float poke[32][4];
    float clr[32][4];   /* the camera's clearance (flags[3] of them) */
    float sky[4];       /* the sky pass: on, the layer's height, (unused), the horizon's bend */
    float skyu[4];      /* ... the picture's u of a layer point (x, z, 1) (bmap_sky_uv) */
    float skyv[4];      /* ... and its v                                              */
    float fog2[4];      /* a weather's fog: the second measure (bmap_fog_k2); zeros: none */
} BdFragmentUniforms;

/* ------------------------------------------------------------------ */
/* Pipelines                                                           */
/* ------------------------------------------------------------------ */

/* A pipeline's key: what it is (PK_*), then its state bits. */
#define PK_GAME   0x01000000u   /* the game's polygons                      */
#define PK_BD     0x02000000u   /* the backdrop                             */
/* the game's: */
#define PKG_XLU   0x1u          /* the translucent stencil rule, no ID write */
#define PKG_DEQ   0x2u          /* the depth test passes equal              */
#define PKG_DW    0x4u          /* the depth is written                     */
/* the backdrop's: */
#define PKB_CULL  0x3u          /* 0 none, 1 back, 2 front                  */
#define PKB_BLEND 0x4u          /* the see-through pass                     */
#define PKB_STEN  0x8u          /* only where the game drew                 */
#define PKB_NOCOL 0x10u         /* no colour (only the front pass shows)    */

static void target3(SDL_GPUColorTargetDescription ct[3], SDL_GPUColorComponentFlags id_mask,
                    SDL_GPUColorComponentFlags depth_mask, int blend, int color)
{
    memset(ct, 0, 3 * sizeof *ct);
    ct[0].format = SG_RGBA;
    ct[0].blend_state.enable_color_write_mask = true;
    ct[0].blend_state.color_write_mask = color ? 0xF : 0;
    if (blend) {
        /* premultiplied colour over what is there */
        ct[0].blend_state.enable_blend = true;
        ct[0].blend_state.src_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        ct[0].blend_state.dst_color_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct[0].blend_state.color_blend_op = SDL_GPU_BLENDOP_ADD;
        ct[0].blend_state.src_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE;
        ct[0].blend_state.dst_alpha_blendfactor = SDL_GPU_BLENDFACTOR_ONE_MINUS_SRC_ALPHA;
        ct[0].blend_state.alpha_blend_op = SDL_GPU_BLENDOP_ADD;
    }
    ct[1].format = SG_ID;
    ct[1].blend_state.enable_color_write_mask = true;
    ct[1].blend_state.color_write_mask = id_mask;
    ct[2].format = SG_DEPTHCOPY;
    ct[2].blend_state.enable_color_write_mask = true;
    ct[2].blend_state.color_write_mask = depth_mask;
}

static SDL_GPUGraphicsPipeline *make_game(SdlGpu *s, Uint32 k)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct[3];
    SDL_GPUVertexBufferDescription vb;
    SDL_GPUVertexAttribute at[3];
    int xlu = (k & PKG_XLU) != 0, dw = (k & PKG_DW) != 0;

    memset(&ci, 0, sizeof ci);
    target3(ct, xlu ? 0 : SDL_GPU_COLORCOMPONENT_R, dw ? SDL_GPU_COLORCOMPONENT_R : 0, 1, 1);
    memset(&vb, 0, sizeof vb);
    vb.pitch = FLOATS_PER_VERTEX * sizeof(float);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    memset(at, 0, sizeof at);
    at[0].location = 0; at[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4; at[0].offset = 0;
    at[1].location = 1; at[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2; at[1].offset = 16;
    at[2].location = 2; at[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3; at[2].offset = 24;
    ci.vertex_shader = s->vs_g3d;
    ci.fragment_shader = s->fs_g3d;
    ci.vertex_input_state.vertex_buffer_descriptions = &vb;
    ci.vertex_input_state.num_vertex_buffers = 1;
    ci.vertex_input_state.vertex_attributes = at;
    ci.vertex_input_state.num_vertex_attributes = 3;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;   /* the shader culls */
    ci.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    ci.depth_stencil_state.enable_depth_test = true;
    ci.depth_stencil_state.enable_depth_write = dw;
    ci.depth_stencil_state.compare_op = (k & PKG_DEQ) ? SDL_GPU_COMPAREOP_LESS_OR_EQUAL
                                                      : SDL_GPU_COMPAREOP_LESS;
    /* The stencil holds 0x40 | the polygon ID of the translucent pixel last
     * drawn (0: none, or an opaque pixel since) and bit 7 for every pixel the
     * game drew: the hardware does not draw a translucent pixel over one of
     * the same ID.  The reference is set per draw. */
    ci.depth_stencil_state.enable_stencil_test = true;
    ci.depth_stencil_state.front_stencil_state.fail_op = SDL_GPU_STENCILOP_KEEP;
    ci.depth_stencil_state.front_stencil_state.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
    ci.depth_stencil_state.front_stencil_state.pass_op = SDL_GPU_STENCILOP_REPLACE;
    ci.depth_stencil_state.front_stencil_state.compare_op = xlu ? SDL_GPU_COMPAREOP_NOT_EQUAL
                                                                : SDL_GPU_COMPAREOP_ALWAYS;
    ci.depth_stencil_state.back_stencil_state = ci.depth_stencil_state.front_stencil_state;
    ci.depth_stencil_state.compare_mask = xlu ? (Uint8)STENCIL_IDS : 0xFF;
    ci.depth_stencil_state.write_mask = 0xFF;
    ci.target_info.color_target_descriptions = ct;
    ci.target_info.num_color_targets = 3;
    ci.target_info.depth_stencil_format = s->ds_format;
    ci.target_info.has_depth_stencil_target = true;
    return SDL_CreateGPUGraphicsPipeline(s->dev, &ci);
}

static SDL_GPUGraphicsPipeline *make_bd(SdlGpu *s, Uint32 k)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct[3];
    SDL_GPUVertexBufferDescription vb;
    SDL_GPUVertexAttribute at[3];
    int blend = (k & PKB_BLEND) != 0;

    memset(&ci, 0, sizeof ci);
    target3(ct, 0, blend ? 0 : SDL_GPU_COLORCOMPONENT_R, blend, !(k & PKB_NOCOL));
    memset(&vb, 0, sizeof vb);
    vb.pitch = sizeof(BmapVertex);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    memset(at, 0, sizeof at);
    at[0].location = 0; at[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    at[0].offset = (Uint32)offsetof(BmapVertex, x);
    at[1].location = 1; at[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    at[1].offset = (Uint32)offsetof(BmapVertex, u);
    at[2].location = 2; at[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
    at[2].offset = (Uint32)offsetof(BmapVertex, r);
    ci.vertex_shader = s->vs_bd;
    ci.fragment_shader = s->fs_bd;
    ci.vertex_input_state.vertex_buffer_descriptions = &vb;
    ci.vertex_input_state.num_vertex_buffers = 1;
    ci.vertex_input_state.vertex_attributes = at;
    ci.vertex_input_state.num_vertex_attributes = 3;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = (k & PKB_CULL) == 1 ? SDL_GPU_CULLMODE_BACK
                                  : (k & PKB_CULL) == 2 ? SDL_GPU_CULLMODE_FRONT
                                                        : SDL_GPU_CULLMODE_NONE;
    ci.rasterizer_state.front_face = SDL_GPU_FRONTFACE_COUNTER_CLOCKWISE;
    /* no slope term: it pushed far, grazing triangles over the near map */
    ci.rasterizer_state.enable_depth_bias = true;
    ci.rasterizer_state.depth_bias_constant_factor = 1.0f;
    ci.depth_stencil_state.enable_depth_test = true;
    ci.depth_stencil_state.enable_depth_write = !blend;
    ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    if (k & PKB_STEN) {
        /* only where the game drew: the map in front of a sprite covers the
         * sprite and nothing else */
        ci.depth_stencil_state.enable_stencil_test = true;
        ci.depth_stencil_state.front_stencil_state.fail_op = SDL_GPU_STENCILOP_KEEP;
        ci.depth_stencil_state.front_stencil_state.depth_fail_op = SDL_GPU_STENCILOP_KEEP;
        ci.depth_stencil_state.front_stencil_state.pass_op = SDL_GPU_STENCILOP_KEEP;
        ci.depth_stencil_state.front_stencil_state.compare_op = SDL_GPU_COMPAREOP_EQUAL;
        ci.depth_stencil_state.back_stencil_state = ci.depth_stencil_state.front_stencil_state;
        ci.depth_stencil_state.compare_mask = (Uint8)STENCIL_GAME;
        ci.depth_stencil_state.write_mask = 0;
    }
    ci.target_info.color_target_descriptions = ct;
    ci.target_info.num_color_targets = 3;
    ci.target_info.depth_stencil_format = s->ds_format;
    ci.target_info.has_depth_stencil_target = true;
    return SDL_CreateGPUGraphicsPipeline(s->dev, &ci);
}

/* The pipeline of a key, made the first time it is asked for. */
static SDL_GPUGraphicsPipeline *pipe_get(SdlGpu *s, Uint32 k)
{
    int i;
    SDL_GPUGraphicsPipeline *p;

    for (i = 0; i < s->n_pipe; i++) {
        if (s->pipe_key[i] == k) {
            return s->pipe[i];
        }
    }
    p = (k & PK_GAME) ? make_game(s, k) : make_bd(s, k);
    if (p != NULL && s->n_pipe < SG_PIPES) {
        s->pipe_key[s->n_pipe] = k;
        s->pipe[s->n_pipe++] = p;
    }
    return p;
}

/* A pipeline drawing a full-screen triangle (edge.hlsl's vertex shader) into
 * one RGBA8 target. */
static SDL_GPUGraphicsPipeline *make_post(SdlGpu *s, SDL_GPUShader *fs)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct;

    memset(&ci, 0, sizeof ci);
    memset(&ct, 0, sizeof ct);
    ct.format = SG_RGBA;
    ci.vertex_shader = s->vs_edge;
    ci.fragment_shader = fs;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.target_info.color_target_descriptions = &ct;
    ci.target_info.num_color_targets = 1;
    return SDL_CreateGPUGraphicsPipeline(s->dev, &ci);
}

/* The depth set over a rectangle, nothing else written (depthclear.hlsl). */
static SDL_GPUGraphicsPipeline *make_dclear(SdlGpu *s)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct[3];

    memset(&ci, 0, sizeof ci);
    target3(ct, 0, SDL_GPU_COLORCOMPONENT_R, 0, 0);
    ci.vertex_shader = s->vs;
    ci.fragment_shader = s->fs_dclear;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLESTRIP;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.depth_stencil_state.enable_depth_test = true;
    ci.depth_stencil_state.enable_depth_write = true;
    ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_ALWAYS;
    ci.target_info.color_target_descriptions = ct;
    ci.target_info.num_color_targets = 3;
    ci.target_info.depth_stencil_format = s->ds_format;
    ci.target_info.has_depth_stencil_target = true;
    return SDL_CreateGPUGraphicsPipeline(s->dev, &ci);
}

/* ------------------------------------------------------------------ */
/* Buffers and targets                                                 */
/* ------------------------------------------------------------------ */

/* Make room for `size` bytes in a GPU buffer and its transfer buffer. */
static int buf_reserve(SdlGpu *s, SgBuf *b, SDL_GPUBufferUsageFlags usage, Uint32 size)
{
    SDL_GPUBufferCreateInfo bi;
    SDL_GPUTransferBufferCreateInfo ti;
    Uint32 n;

    if (b->buf != NULL && b->size >= size) {
        return 0;
    }
    if (b->buf != NULL) SDL_ReleaseGPUBuffer(s->dev, b->buf);
    if (b->up != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, b->up);
    for (n = 4096; n < size; n *= 2) {
    }
    memset(&bi, 0, sizeof bi);
    bi.usage = usage;
    bi.size = n;
    b->buf = SDL_CreateGPUBuffer(s->dev, &bi);
    memset(&ti, 0, sizeof ti);
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = n;
    b->up = SDL_CreateGPUTransferBuffer(s->dev, &ti);
    b->size = b->buf != NULL && b->up != NULL ? n : 0;
    return b->size >= size ? 0 : -1;
}

/* `bytes` from `src` into the buffer, in the copy pass. */
static void buf_upload(SdlGpu *s, SDL_GPUCopyPass *cp, SgBuf *b, const void *src, Uint32 bytes)
{
    SDL_GPUTransferBufferLocation from;
    SDL_GPUBufferRegion to;
    void *dst = SDL_MapGPUTransferBuffer(s->dev, b->up, true);

    if (dst == NULL) {
        fprintf(stderr, "eidos: GPU: %u bytes not sent, the transfer buffer cannot be mapped: %s\n", (unsigned)bytes,
                SDL_GetError());
        return;
    }
    memcpy(dst, src, bytes);
    SDL_UnmapGPUTransferBuffer(s->dev, b->up);
    memset(&from, 0, sizeof from);
    memset(&to, 0, sizeof to);
    from.transfer_buffer = b->up;
    to.buffer = b->buf;
    to.size = bytes;
    SDL_UploadToGPUBuffer(cp, &from, &to, true);
}

static void buf_free(SdlGpu *s, SgBuf *b)
{
    if (b->buf != NULL) SDL_ReleaseGPUBuffer(s->dev, b->buf);
    if (b->up != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, b->up);
    memset(b, 0, sizeof *b);
}

static void fb_free(SdlGpu *s, SgFb *f)
{
    if (f->color != NULL) SDL_ReleaseGPUTexture(s->dev, f->color);
    if (f->color2 != NULL) SDL_ReleaseGPUTexture(s->dev, f->color2);
    if (f->id != NULL) SDL_ReleaseGPUTexture(s->dev, f->id);
    if (f->depth != NULL) SDL_ReleaseGPUTexture(s->dev, f->depth);
    if (f->ds != NULL) SDL_ReleaseGPUTexture(s->dev, f->ds);
    memset(f, 0, sizeof *f);
}

static int fb_resize(SdlGpu *s, SgFb *f, int w, int h)
{
    if (f->w == w && f->h == h && f->color != NULL) {
        return 0;
    }
    fb_free(s, f);
    f->color = sg_texture(s, SG_RGBA, w, h, 1, 1);
    f->color2 = sg_texture(s, SG_RGBA, w, h, 1, 1);
    f->id = sg_texture(s, SG_ID, w, h, 1, 1);
    f->depth = sg_texture(s, SG_DEPTHCOPY, w, h, 1, 1);
    {
        SDL_GPUTextureCreateInfo ci;

        memset(&ci, 0, sizeof ci);
        ci.type = SDL_GPU_TEXTURETYPE_2D;
        ci.format = s->ds_format;
        ci.usage = SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET;
        ci.width = (Uint32)w;
        ci.height = (Uint32)h;
        ci.layer_count_or_depth = 1;
        ci.num_levels = 1;
        f->ds = SDL_CreateGPUTexture(s->dev, &ci);
    }
    if (f->color == NULL || f->color2 == NULL || f->id == NULL || f->depth == NULL || f->ds == NULL) {
        static int said_w, said_h;

        if (said_w != w || said_h != h) {
            /* said once a size: the caller falls back, at a cost */
            fprintf(stderr, "eidos: 3D target %dx%d not made (colour %d %d id %d depth %d stencil %d): %s\n", w, h,
                    f->color != NULL, f->color2 != NULL, f->id != NULL, f->depth != NULL, f->ds != NULL, SDL_GetError());
            said_w = w;
            said_h = h;
        }
        fb_free(s, f);
        return SG_FAIL();
    }
    f->w = w;
    f->h = h;
    return 0;
}

/* ------------------------------------------------------------------ */
/* The battle backdrop (plat_gl3d.c's, on SDL's GPU)                    */
/* ------------------------------------------------------------------ */

typedef struct BdPiece {
    unsigned draw, first, count;
    float mid[3];
} BdPiece;

typedef struct BdBound {
    float c[3], r;
} BdBound;

typedef struct SgBd {
    const void *scene;
    unsigned gen;
    SDL_GPUTexture **tex;
    unsigned char *wrap;        /* per texture: repeat s, t, flip s, t bits */
    unsigned n_tex, tex_gen;
    SDL_GPUSampler *smp[16];    /* by wrap bits                              */
    BdPiece *piece;
    unsigned n_piece;
    unsigned *order;
    float *dist;
#ifdef EIDOS_PS4
    Uint32 *sort_tmp;           /* pieces_far_first's, three a piece         */
#endif
    Uint32 *idx;
    unsigned n_idx;
    unsigned *at;
    float idx_eye[3];
    int idx_ok, idx_dirty;
    BdBound *bound;
    SgBuf vbuf, ibuf;
    int vdirty;                 /* the scene's vertices wait to go up        */
    const void *up_scene;       /* a scene on its way up (bd_upload), or NULL */
    unsigned up_gen, up_tex;    /* ... its generation; its pictures done      */
    int up_verts;               /* ... its vertices are up                    */
} SgBd;

static SgBd *bd_of(SdlGpu *s)
{
    if (s->bdrop == NULL) {
        s->bdrop = calloc(1, sizeof(SgBd));
    }
    return (SgBd *)s->bdrop;
}

static void bd_free_tex(SdlGpu *s, SgBd *b)
{
    unsigned i;

    for (i = 0; i < b->n_tex; i++) {
        if (b->tex[i] != NULL) SDL_ReleaseGPUTexture(s->dev, b->tex[i]);
    }
    free(b->tex);
    free(b->wrap);
    b->tex = NULL;
    b->wrap = NULL;
    b->n_tex = 0;
    b->tex_gen = 0;
}

static void bd_free_scene(SdlGpu *s, SgBd *b, int keep_tex)
{
    if (!keep_tex) {
        bd_free_tex(s, b);
    }
    free(b->piece);
    free(b->order);
    free(b->dist);
#ifdef EIDOS_PS4
    free(b->sort_tmp);
    b->sort_tmp = NULL;
#endif
    free(b->idx);
    free(b->at);
    free(b->bound);
    b->piece = NULL;
    b->order = NULL;
    b->dist = NULL;
    b->idx = NULL;
    b->at = NULL;
    b->bound = NULL;
    b->idx_ok = 0;
    b->n_piece = 0;
    b->scene = NULL;
    b->up_scene = NULL;
}

static void bd_pieces(SgBd *b, const BmapScene *sc)
{
    unsigned i, n = 0, cap = 0;

    for (i = 0; i < sc->nd; i++) {
        const BmapDraw *d = &sc->d[i];
        unsigned a, e;

        if (!d->translucent || d->count == 0 || d->first + d->count > sc->nv) {
            continue;
        }
        for (a = d->first; a < d->first + d->count; a = e) {
            BdPiece *pc;
            unsigned j;

            e = BD_SOFT_ONLY(d) ? d->first + d->count / 3u * 3u : a + 3;
            if (e > d->first + d->count || e == a) {
                break;
            }
            if (n == cap) {
                unsigned ncap = cap ? cap * 2 : 64;
                BdPiece *np = (BdPiece *)realloc(b->piece, ncap * sizeof *np);

                if (np == NULL) {
                    break;
                }
                b->piece = np;
                cap = ncap;
            }
            pc = &b->piece[n++];
            pc->draw = i;
            pc->first = a;
            pc->count = e - a;
            pc->mid[0] = pc->mid[1] = pc->mid[2] = 0.0f;
            for (j = a; j < e; j++) {
                pc->mid[0] += sc->v[j].x / (float)(e - a);
                pc->mid[1] += sc->v[j].y / (float)(e - a);
                pc->mid[2] += sc->v[j].z / (float)(e - a);
            }
        }
    }
    b->n_piece = n;
    b->order = (unsigned *)malloc((n > 0 ? n : 1) * sizeof *b->order);
    b->dist = (float *)malloc((n > 0 ? n : 1) * sizeof *b->dist);
#ifdef EIDOS_PS4
    b->sort_tmp = (Uint32 *)malloc((n > 0 ? n : 1) * 3u * sizeof *b->sort_tmp);
#endif
    {
        unsigned k, verts = 0;

        for (k = 0; k < n; k++) {
            verts += b->piece[k].count;
        }
        b->idx = (Uint32 *)malloc((verts > 0 ? verts : 1) * sizeof *b->idx);
    }
    b->at = (unsigned *)malloc((n > 0 ? n : 1) * sizeof *b->at);
    b->idx_ok = 0;
#ifdef EIDOS_PS4
    if (b->sort_tmp == NULL) {
        b->n_piece = 0;
    }
#endif
    if (b->order == NULL || b->dist == NULL || b->idx == NULL || b->at == NULL) {
        b->n_piece = 0;
    }
}

#ifdef EIDOS_PS4
/*
 * The pieces' order, far to near: `order` filled with 0..n-1 by `dist`, largest first (equal ones in the scene's
 * order).  A radix sort in three passes of 11 bits over the floats' own bits, which for distances (never negative)
 * are in the floats' order.  The camera's every move sorts them all again, and the C library's qsort, a compare
 * call at a time, took most of a slow machine's frame.  `tmp` holds 3n.
 */
static void pieces_far_first(unsigned *order, const float *dist, unsigned n, Uint32 *tmp)
{
    static Uint32 count[3][2048];
    Uint32 *key = tmp, *from = tmp + n, *to = tmp + 2u * (size_t)n;
    unsigned i, p;

    memset(count, 0, sizeof count);
    for (i = 0; i < n; i++) {
        Uint32 k;

        memcpy(&k, &dist[i], sizeof k);
        k = ~k;                         /* (largest first) */
        key[i] = k;
        count[0][k & 2047u]++;
        count[1][(k >> 11) & 2047u]++;
        count[2][k >> 22]++;
        from[i] = i;
    }
    for (p = 0; p < 3u; p++) {
        const unsigned shift = p * 11u;
        Uint32 at = 0, *t;

        for (i = 0; i < 2048u; i++) {
            const Uint32 c = count[p][i];

            count[p][i] = at;
            at += c;
        }
        for (i = 0; i < n; i++) {
            const Uint32 e = from[i];

            to[count[p][(key[e] >> shift) & 2047u]++] = e;
        }
        t = from;
        from = to;
        to = t;
    }
    memcpy(order, from, n * sizeof *order);
}
#else
static const float *g_sort_dist;

static int piece_far_first(const void *a, const void *b)
{
    float da = g_sort_dist[*(const unsigned *)a], db = g_sort_dist[*(const unsigned *)b];

    return da < db ? 1 : da > db ? -1 : 0;
}
#endif

/*
 * The backdrop's pictures go to the GPU through one transfer buffer: every level of every picture is laid in
 * one block of memory first (bd_stage_add), and the block is sent once (bd_stage_send).
 *
 * Each level had a transfer buffer of its own: about 2,000 of them for a route's 304 pictures (3.9 MB of texels
 * in all).  Making them took 0.43 s of the frame the map first showed, and the graphics layer freed them in the
 * next frame's submit, another 0.22 s (measured 2026-11-21, Direct3D 12, Route 1).
 *
 * The layout is the one Direct3D 12 takes as it is: a row every 256 bytes (64 texels; SDL copies a level whose
 * rows are not on that pitch into a buffer of its own first, a resource a level again), a level every 512 bytes.
 * The other backends take any pitch.  The texels sent are the same.
 */
typedef struct BdLevel {
    SDL_GPUTexture *tex;
    unsigned lvl, w, h, row;        /* row: texels from one row to the next */
    size_t off;
} BdLevel;

typedef struct BdStage {
    unsigned char *p;
    size_t n, cap;
    BdLevel *lv;
    unsigned nl, lcap;
    int fail;
} BdStage;

static void bd_stage_add(BdStage *st, SDL_GPUTexture *tex, int lvl, int w, int h, const unsigned char *px)
{
    const unsigned row = ((unsigned)w + 63u) & ~63u;
    const size_t off = (st->n + 511u) & ~(size_t)511u, end = off + (size_t)row * 4u * (size_t)h;
    BdLevel *l;
    int y;

    if (st->fail) {
        return;
    }
    if (end > st->cap) {
        size_t nc = st->cap ? st->cap * 2u : (size_t)1 << 22;
        unsigned char *np;

        while (nc < end) {
            nc *= 2u;
        }
        np = (unsigned char *)realloc(st->p, nc);
        if (np == NULL) {
            st->fail = 1;
            return;
        }
        st->p = np;
        st->cap = nc;
    }
    if (st->nl == st->lcap) {
        const unsigned nc = st->lcap ? st->lcap * 2u : 1024u;
        BdLevel *nl = (BdLevel *)realloc(st->lv, nc * sizeof *nl);

        if (nl == NULL) {
            st->fail = 1;
            return;
        }
        st->lv = nl;
        st->lcap = nc;
    }
    memset(st->p + st->n, 0, off - st->n);
    for (y = 0; y < h; y++) {
        unsigned char *d = st->p + off + (size_t)y * row * 4u;

        memcpy(d, px + (size_t)y * (size_t)w * 4u, (size_t)w * 4u);
        memset(d + (size_t)w * 4u, 0, (size_t)(row - (unsigned)w) * 4u);
    }
    l = &st->lv[st->nl++];
    l->tex = tex;
    l->lvl = (unsigned)lvl;
    l->w = (unsigned)w;
    l->h = (unsigned)h;
    l->row = row;
    l->off = off;
    st->n = end;
}

static void bd_stage_send(SdlGpu *s, SDL_GPUCopyPass *cp, BdStage *st)
{
    if (!st->fail && st->n > 0) {
        SDL_GPUTransferBufferCreateInfo ti;
        SDL_GPUTransferBuffer *tb;
        void *dst;
        unsigned k;

        memset(&ti, 0, sizeof ti);
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
        ti.size = (Uint32)st->n;
        tb = SDL_CreateGPUTransferBuffer(s->dev, &ti);
        dst = tb != NULL ? SDL_MapGPUTransferBuffer(s->dev, tb, false) : NULL;
        if (dst == NULL) {
            fprintf(stderr, "eidos: backdrop: %u texture levels (%u bytes) not sent, no transfer buffer: %s\n", st->nl,
                    (unsigned)st->n, SDL_GetError());
        }
        if (dst != NULL) {
            memcpy(dst, st->p, st->n);
            SDL_UnmapGPUTransferBuffer(s->dev, tb);
            for (k = 0; k < st->nl; k++) {
                const BdLevel *l = &st->lv[k];
                SDL_GPUTextureTransferInfo from;
                SDL_GPUTextureRegion to;

                memset(&from, 0, sizeof from);
                memset(&to, 0, sizeof to);
                from.transfer_buffer = tb;
                from.offset = (Uint32)l->off;
                from.pixels_per_row = l->row;
                from.rows_per_layer = l->h;
                to.texture = l->tex;
                to.mip_level = l->lvl;
                to.w = l->w;
                to.h = l->h;
                to.d = 1;
                SDL_UploadToGPUTexture(cp, &from, &to, false);
            }
        }
        if (tb != NULL) {
            SDL_ReleaseGPUTransferBuffer(s->dev, tb);   /* freed once the pass is done */
        }
    } else if (st->fail) {
        fprintf(stderr, "eidos: backdrop: %u texture levels not sent, no memory for their %u bytes\n", st->nl,
                (unsigned)st->n);
    }
    free(st->p);
    free(st->lv);
    memset(st, 0, sizeof *st);
}

/* A picture and its mip levels (bmap_mips.h), each laid in the staging block (bd_stage_add). */
static SDL_GPUTexture *bd_mips(SdlGpu *s, BdStage *st, const BmapScene *sc, unsigned i)
{
    const BmapTexture *t = &sc->t[i];
    int w = t->w, h = t->h, lvl = 0;
    size_t bytes;
    const int levels = 1 + bmap_mips_levels(w, h, &bytes);
    SDL_GPUTexture *tex = sg_texture(s, SG_RGBA, w, h, levels, 0);
    unsigned char *own;
    const unsigned char *lv, *cur = t->rgba;

    if (tex == NULL) {
        fprintf(stderr, "eidos: backdrop: the picture %s (%dx%d) is not sent: %s\n", t->name, w, h, SDL_GetError());
        return tex;
    }
    lv = bmap_scene_mips_of(sc, i, &own);
    for (;;) {
        bd_stage_add(st, tex, lvl, w, h, cur);
        if (lv == NULL || (w == 1 && h == 1)) {
            break;
        }
        cur = lvl == 0 ? lv : cur + (size_t)w * (size_t)h * 4u;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        lvl++;
    }
    free(own);
    return tex;
}

/* research (EIDOS_SLOW_LOG=1): a step that took over 2 ms, by name */
static void slow_log(const char *what, Uint64 *t)
{
    static int on = -1;
    const Uint64 now = bw_clock_ns();

    if (on < 0) {
        on = getenv("EIDOS_SLOW_LOG") != NULL;
    }
    if (on && now - *t > 2000000u) {
        fprintf(stderr, "slow: %s %.1f ms\n", what, (double)(now - *t) / 1e6);
    }
    *t = now;
}

/*
 * A new scene to the GPU: its textures (unless the same build's), its bounds, its see-through pieces, its vertices.
 * `gen` is the scene's generation.  Returns 1 when the scene is all there (b->scene is it), 0 when more is to come.
 *
 * budget_ns 0: all of it now (the scene is on show).  Else a part a call: first the vertices with the bounds and
 * the pieces (the one part that cannot be split: about 25 ms for a grassy route's 78 MB), then textures, as many a
 * call as the time allows.  A scene that is not shown yet goes up this way, over the blank frames before it shows
 * (G3dBackdrop.warm).  The whole of it in one frame
 * took 0.15 to 0.2 s, and the sound's queue holds 70 ms (demo/eidos_boot.c, AUDIO_LATENCY_FRAMES): the battle's
 * music would have had a gap.  What is sent is the same either way.
 */
#define BD_WARM_NS 14000000u            /* a frame's share of an upload ahead: 14 ms (a route's 304 textures take
                                           about 130 ms, and about ten blank frames come before the map shows) */

static int bd_upload(SdlGpu *s, SgBd *b, SDL_GPUCopyPass *cp, const BmapScene *sc, unsigned gen, Uint64 budget_ns)
{
    const Uint64 t0 = bw_clock_ns();
    Uint64 t_slow = t0;

    if (b->up_scene != sc || b->up_gen != gen) {
        /* it begins */
        const int keep = sc->tex_gen != 0 && sc->tex_gen == b->tex_gen && sc->nt == b->n_tex && b->tex != NULL;

        bd_free_scene(s, b, keep);
        if (!keep && sc->nt > 0) {
            b->tex = (SDL_GPUTexture **)calloc(sc->nt, sizeof *b->tex);
            b->wrap = (unsigned char *)calloc(sc->nt, 1);
            if (b->tex == NULL || b->wrap == NULL) {
                fprintf(stderr, "eidos: backdrop: no memory for the list of %u pictures\n", sc->nt);
                return 0;
            }
            b->n_tex = sc->nt;
            b->tex_gen = sc->tex_gen;
        }
        b->up_scene = sc;
        b->up_gen = gen;
        b->up_tex = keep ? sc->nt : 0u;
        b->up_verts = 0;
    }
    if (!b->up_verts) {
        b->bound = sc->nd > 0 ? (BdBound *)malloc(sc->nd * sizeof *b->bound) : NULL;
        if (b->bound != NULL) {
            /* (BdBound is four floats: the scene's own when its placing made them, bmap.h) */
            if (sc->bound != NULL && sc->n_bound == sc->nd) {
                memcpy(b->bound, sc->bound, sc->nd * sizeof *b->bound);
            } else {
                bmap_draw_bounds(sc, (float (*)[4])b->bound);
            }
        }
        slow_log("backdrop upload: the draws' bounds", &t_slow);
        bd_pieces(b, sc);
        slow_log("backdrop upload: the see-through pieces", &t_slow);
        if (buf_reserve(s, &b->vbuf, SDL_GPU_BUFFERUSAGE_VERTEX,
                        (Uint32)((size_t)sc->nv * sizeof(BmapVertex))) == 0) {
            slow_log("backdrop upload: the vertex buffer made", &t_slow);
            buf_upload(s, cp, &b->vbuf, sc->v, (Uint32)((size_t)sc->nv * sizeof(BmapVertex)));
        } else {
            fprintf(stderr, "eidos: backdrop: no vertex buffer of %u bytes, the map cannot be drawn: %s\n",
                    (unsigned)((size_t)sc->nv * sizeof(BmapVertex)), SDL_GetError());
        }
        slow_log("backdrop upload: the vertices sent", &t_slow);
        b->up_verts = 1;
        if (budget_ns != 0 && b->up_tex < sc->nt) {
            return 0;                   /* (the textures in the calls after this one) */
        }
    }
    if (b->up_tex < sc->nt) {
        BdStage st;
        const unsigned first = b->up_tex;

        memset(&st, 0, sizeof st);
        while (b->up_tex < sc->nt && (budget_ns == 0 || b->up_tex == first || bw_clock_ns() - t0 < budget_ns)) {
            const BmapTexture *t = &sc->t[b->up_tex];

            b->tex[b->up_tex] = bd_mips(s, &st, sc, b->up_tex);
            b->wrap[b->up_tex] = (unsigned char)((t->repeat_s ? 1 : 0) | (t->repeat_t ? 2 : 0) |
                                                 (t->flip_s ? 4 : 0) | (t->flip_t ? 8 : 0));
            b->up_tex++;
        }
        slow_log("backdrop upload: textures made, their levels laid out", &t_slow);
        bd_stage_send(s, cp, &st);
        slow_log("backdrop upload: the pictures sent", &t_slow);
        if (b->up_tex < sc->nt) {
            return 0;                   /* (more textures in the next call) */
        }
    }
    b->scene = sc;
    b->gen = gen;
    b->up_scene = NULL;
    return 1;
}

static SDL_GPUSampler *bd_sampler(SdlGpu *s, SgBd *b, unsigned wrap)
{
    if (b->smp[wrap & 15u] == NULL) {
        SDL_GPUSamplerCreateInfo ci;

        memset(&ci, 0, sizeof ci);
        ci.min_filter = SDL_GPU_FILTER_NEAREST;
        ci.mag_filter = SDL_GPU_FILTER_NEAREST;
        ci.mipmap_mode = SDL_GPU_SAMPLERMIPMAPMODE_LINEAR;
        ci.address_mode_u = !(wrap & 1) ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
                          : (wrap & 4) ? SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT
                                       : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        ci.address_mode_v = !(wrap & 2) ? SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE
                          : (wrap & 8) ? SDL_GPU_SAMPLERADDRESSMODE_MIRRORED_REPEAT
                                       : SDL_GPU_SAMPLERADDRESSMODE_REPEAT;
        ci.address_mode_w = SDL_GPU_SAMPLERADDRESSMODE_CLAMP_TO_EDGE;
        ci.max_lod = 1000.0f;
        b->smp[wrap & 15u] = SDL_CreateGPUSampler(s->dev, &ci);
    }
    return b->smp[wrap & 15u];
}

static void vcross(const float *a, const float *b, float *o)
{
    o[0] = a[1] * b[2] - a[2] * b[1];
    o[1] = a[2] * b[0] - a[0] * b[2];
    o[2] = a[0] * b[1] - a[1] * b[0];
}

static float vdot(const float *a, const float *b) { return a[0] * b[0] + a[1] * b[1] + a[2] * b[2]; }

static void vnorm(float *v)
{
    float l = sqrtf(vdot(v, v));

    if (l > 1e-6f) {
        v[0] /= l; v[1] /= l; v[2] /= l;
    }
}

/* clip = the game's perspective times its look-at, x and y scaled by the
 * view scale (plat_gl3d.c backdrop_matrix). */
static void bd_matrix(const G3dBackdrop *b, float r[4][4])
{
    float f[3], rt[3], u[3], t, m0, m5, a, c, ex, ey, ef, kx, ky;
    fx32 kxf, kyf;
    int i;

    g3d_mtx_view_scale(&kxf, &kyf);
    kx = (float)kxf / 4096.0f;
    ky = (float)kyf / 4096.0f;
    for (i = 0; i < 3; i++) {
        f[i] = b->target[i] - b->eye[i];
    }
    vnorm(f);
    vcross(f, b->up, rt);
    vnorm(rt);
    vcross(rt, f, u);
    t = b->fovy_sin / b->fovy_cos;
    m5 = 1.0f / t;
    m0 = m5 / b->aspect;
    a = -(b->zfar + b->znear) / (b->zfar - b->znear);
    c = -2.0f * b->zfar * b->znear / (b->zfar - b->znear);
    ex = vdot(rt, b->eye);
    ey = vdot(u, b->eye);
    ef = vdot(f, b->eye);
    for (i = 0; i < 3; i++) {
        r[0][i] = m0 * kx * rt[i];
        r[1][i] = m5 * ky * u[i];
        r[2][i] = -a * f[i];
        r[3][i] = f[i];
    }
    r[0][3] = -m0 * kx * ex;
    r[1][3] = -m5 * ky * ey;
    r[2][3] = a * ef + c;
    r[3][3] = -ef;
}

/* The see-through pieces far to near from this camera, as one index buffer
 * (the back and the front pass share it), up in the copy pass. */
static void bd_sort(SdlGpu *s, SgBd *b, SDL_GPUCopyPass *cp, const G3dBackdrop *g)
{
    unsigned i;

    if (b->n_piece == 0 || (b->idx_ok && b->idx_eye[0] == g->eye[0] && b->idx_eye[1] == g->eye[1] &&
                            b->idx_eye[2] == g->eye[2])) {
        return;
    }
    for (i = 0; i < b->n_piece; i++) {
        const float *m = b->piece[i].mid;
        float dx = m[0] - g->eye[0], dy = m[1] - g->eye[1], dz = m[2] - g->eye[2];

        b->order[i] = i;
        b->dist[i] = dx * dx + dy * dy + dz * dz;
    }
#ifdef EIDOS_PS4
    pieces_far_first(b->order, b->dist, b->n_piece, b->sort_tmp);
#else
    g_sort_dist = b->dist;
    qsort(b->order, b->n_piece, sizeof *b->order, piece_far_first);
#endif
    b->n_idx = 0;
    for (i = 0; i < b->n_piece; i++) {
        const BdPiece *pc = &b->piece[b->order[i]];
        unsigned k;

        b->at[i] = b->n_idx;
        for (k = 0; k < pc->count; k++) {
            b->idx[b->n_idx++] = pc->first + k;
        }
    }
    if (b->n_idx > 0 &&
        buf_reserve(s, &b->ibuf, SDL_GPU_BUFFERUSAGE_INDEX, b->n_idx * (Uint32)sizeof(Uint32)) == 0) {
        buf_upload(s, cp, &b->ibuf, b->idx, b->n_idx * (Uint32)sizeof(Uint32));
    }
    memcpy(b->idx_eye, g->eye, sizeof b->idx_eye);
    b->idx_ok = 1;
}

/* The battle backdrop's sprites (G3dBackdrop.key): the depth each one's
 * polygons write, the depth of its place along the camera's line of sight
 * (0.3 units nearer, so the ground at its feet stays behind it), the near
 * plane for one with a negative height (the player's own trainer: nothing of
 * the map in front of it).  `r` is the backdrop's matrix; the depth is the
 * depth buffer's (0..1 from GL's -1..1). */
static void sprite_depths(const G3dBackdrop *b, const float r[4][4], float out[G3D_BACKDROP_SPRITES])
{
    float fwd[3], l;
    unsigned i, k;

    for (k = 0; k < 3; k++) {
        fwd[k] = b->target[k] - b->eye[k];
    }
    l = sqrtf(fwd[0] * fwd[0] + fwd[1] * fwd[1] + fwd[2] * fwd[2]);
    for (i = 0; i < G3D_BACKDROP_SPRITES; i++) {
        float d, p[3], c[4];

        out[i] = 0.0f;
        if (i >= b->n_poke || l < 1e-6f || b->key[i][0] == 0xFFFFFFFFu) {
            continue;
        }
        if (b->poke[i][3] < 0.0f) {
            out[i] = 1e-6f;
            continue;
        }
        d = ((b->poke[i][0] - b->eye[0]) * fwd[0] + (b->poke[i][1] - b->eye[1]) * fwd[1] +
             (b->poke[i][2] - b->eye[2]) * fwd[2]) / l - 0.3f;
        if (d < b->znear * 1.01f) {
            out[i] = 1e-6f;
            continue;
        }
        for (k = 0; k < 3; k++) {
            p[k] = b->eye[k] + fwd[k] / l * d;
        }
        for (k = 0; k < 4; k++) {
            c[k] = r[k][0] * p[0] + r[k][1] * p[1] + r[k][2] * p[2] + r[k][3];
        }
        out[i] = c[3] > 1e-6f ? 0.5f * (c[2] / c[3]) + 0.5f : 1e-6f;
        out[i] = out[i] < 1e-6f ? 1e-6f : out[i] > 1.0f ? 1.0f : out[i];
    }
}

/* The sprite a game polygon is (its texture and palette, as the battle lists
 * them: bw_battle_view's snapshot_hook), or -1. */
static int sprite_of(const G3dBackdrop *b, const G3dPoly *p)
{
    unsigned i;

    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const u32 tex = b->key[i][0], pl = b->key[i][1];

        if (tex != 0xFFFFFFFFu && (p->teximage & 0xFFFFu) == ((tex >> 3) & 0xFFFFu) &&
            (p->pltt_base == (pl >> 4) || p->pltt_base == (pl >> 3))) {
            return (int)i;
        }
    }
    return -1;
}

/* The depth reset to the clear plane's over the Pokemon's boxes, before the
 * front pass (plat_gl3d.c front_depth_clear: a scissored clear there). */
static void bd_front_clear(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                           const G3dBackdrop *b, const float r[4][4], int w, int h, float cdepth, float *box)
{
    float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f, rect[4], u[4];
    unsigned i, c;

    if (box != NULL) {              /* (`box`: the rectangle cleared, a little wider, for bmap_view_misses; empty: none) */
        box[0] = box[1] = 2.0f;
        box[2] = box[3] = -2.0f;
    }
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        float d[3], L, n[3], side[3], sl;

        for (c = 0; c < 3; c++) {
            d[c] = b->poke[i][c] - b->eye[c];
        }
        L = sqrtf(d[0] * d[0] + d[1] * d[1] + d[2] * d[2]);
        if (L < 1e-3f) {
            continue;
        }
        for (c = 0; c < 3; c++) {
            n[c] = d[c] / L;
        }
        side[0] = -n[2];
        side[1] = 0.0f;
        side[2] = n[0];
        sl = sqrtf(side[0] * side[0] + side[2] * side[2]);
        if (sl < 1e-3f) {
            continue;
        }
        side[0] /= sl;
        side[2] /= sl;
        for (c = 0; c < 4; c++) {
            float p[3], cl[4];
            int k;
            float hgt = fabsf(b->poke[i][3]);
            float sx = (c & 1) ? 0.47f * hgt : -0.47f * hgt, uy = (c & 2) ? hgt : -1.0f;

            p[0] = b->poke[i][0] + side[0] * sx;
            p[1] = b->poke[i][1] + uy;
            p[2] = b->poke[i][2] + side[2] * sx;
            for (k = 0; k < 4; k++) {
                cl[k] = r[k][0] * p[0] + r[k][1] * p[1] + r[k][2] * p[2] + r[k][3];
            }
            if (cl[3] < 0.05f) {
                x0 = y0 = -1e9f;
                x1 = y1 = 1e9f;
                continue;
            }
            x0 = fminf(x0, cl[0] / cl[3]);
            x1 = fmaxf(x1, cl[0] / cl[3]);
            y0 = fminf(y0, cl[1] / cl[3]);
            y1 = fmaxf(y1, cl[1] / cl[3]);
        }
    }
    if (x1 < x0) {
        return;
    }
    /* two pixels more, as the scissor's rounding gave */
    x0 = fmaxf(x0, -1.0f);
    y0 = fmaxf(y0, -1.0f);
    x1 = fminf(x1 + 4.0f / (float)w, 1.0f);
    y1 = fminf(y1 + 4.0f / (float)h, 1.0f);
    if (x1 <= x0 || y1 <= y0 || s->p_dclear == NULL) {
        return;
    }
    rect[0] = x0;
    rect[1] = y0;
    rect[2] = x1;
    rect[3] = y1;
    if (box != NULL) {
        box[0] = x0 - 8.0f / (float)w;
        box[1] = y0 - 8.0f / (float)h;
        box[2] = x1 + 8.0f / (float)w;
        box[3] = y1 + 8.0f / (float)h;
    }
    memset(u, 0, sizeof u);
    u[0] = cdepth;
    SDL_BindGPUGraphicsPipeline(pass, s->p_dclear);
    SDL_PushGPUVertexUniformData(cmd, 0, rect, sizeof rect);
    SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof u);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

/* (research, BMAP_GRASS_LEAFRULE) The hand-made grass is laid over a sprite leaf by leaf (bmap_leaf.h), not by the
 * flat cut at the sprite's depth: whether this frame's backdrop takes the rule. */
static int bd_leaf_rule(const G3dBackdrop *bk)
{
    const BmapScene *sc = (const BmapScene *)bk->scene;

    return bmap_leaf_rule() && !bk->front_only && bk->n_poke > 0 && sc != NULL && sc->n_leaf > 0u && sc->leaf != NULL;
}

/* The leaves the rule moves in depth for this frame's camera and sprites (bmap_leaf_plan). */
static const BmapLeafItem *bd_leaf_items(const G3dBackdrop *bk, const float r[4][4], unsigned *n)
{
    BmapLeafView v;
    unsigned i;

    memset(&v, 0, sizeof v);
    memcpy(v.eye, bk->eye, sizeof v.eye);
    memcpy(v.target, bk->target, sizeof v.target);
    v.znear = bk->znear;
    v.np = bk->n_poke < G3D_BACKDROP_SPRITES ? bk->n_poke : G3D_BACKDROP_SPRITES;
    v.np = v.np < BMAP_LEAF_SPRITES ? v.np : BMAP_LEAF_SPRITES;
    for (i = 0; i < v.np; i++) {
        memcpy(v.poke[i], bk->poke[i], sizeof v.poke[i]);
        v.covered[i] = bk->key[i][0] != 0xFFFFFFFFu;
    }
    return bmap_leaf_plan((const BmapScene *)bk->scene, bk->scene_gen, &v, r, n);
}

/* One draw of hand-made grass in the depth passes round the game's sprites (bd_draw, front 4 and 5): its vertices
 * `first`..`first + count`, the pipeline and the uniforms bound.  Front 4: the draw at its own depth, but a leaf
 * the rule lays under a sprite whole at that depth alone, and a leaf it lays over a sprite a second time whole at
 * that depth.  `back` (front 5, after the sprites): only the leaves laid under a sprite, at their own depth again:
 * what the game draws after its sprites (their shadows) is hidden under them as under any leaf. */
static void bd_leaf_draws(SDL_GPURenderPass *pass, const BmapScene *sc, const BmapDraw *d, unsigned first, unsigned count,
                          const BmapLeafItem *it, unsigned n_it, int w, int h, int back)
{
    const unsigned l1 = d->leaf0 + d->nleaf;
    unsigned k = it != NULL ? bmap_leaf_seek(it, n_it, d->leaf0) : 0u, run0 = first;
    SDL_GPUViewport vp;

    memset(&vp, 0, sizeof vp);
    vp.w = (float)w;
    vp.h = (float)h;
    vp.max_depth = 1.0f;
    for (; it != NULL && k < n_it && it[k].leaf < l1; k++) {
        const BmapLeaf *lf = &sc->leaf[it[k].leaf];

        if (lf->count == 0u || lf->first < run0 || lf->first + lf->count > first + count) {
            continue;
        }
        if (it[k].under) {
            if (back) {
                SDL_DrawGPUPrimitives(pass, lf->count, 1, lf->first, 0);
                continue;
            }
            if (lf->first > run0) {
                SDL_DrawGPUPrimitives(pass, lf->first - run0, 1, run0, 0);
            }
            run0 = lf->first + lf->count;
        } else if (back) {
            continue;
        }
        vp.min_depth = vp.max_depth = it[k].at;
        SDL_SetGPUViewport(pass, &vp);
        SDL_DrawGPUPrimitives(pass, lf->count, 1, lf->first, 0);
        vp.min_depth = 0.0f;
        vp.max_depth = 1.0f;
        SDL_SetGPUViewport(pass, &vp);
    }
    if (!back && first + count > run0) {
        SDL_DrawGPUPrimitives(pass, first + count - run0, 1, run0, 0);
    }
}

static SDL_GPUTexture *g_dummy;   /* a 1x1 texture for an untextured draw */

static void bd_draw(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                    const G3dBackdrop *bk, int front, int w, int h, float cdepth)
{
    SgBd *b = bd_of(s);
    const BmapScene *sc = (const BmapScene *)bk->scene;
    float r[4][4], fwd[3];
    unsigned pass_i, i;
    /* (test switch EIDOS_ANIM_HOLD: the map's animations stand still, for captures that must be equal) */
    const Uint64 ticks = sg3d_env(SG3D_ENV_ANIM_HOLD) != NULL ? 0u : SDL_GetTicks();
    unsigned uv_frame = (unsigned)(ticks * 60u / 1000u);
    BdVertexUniforms vu, sent_vu;
    BdFragmentUniforms fu, sent_fu;
    /* What the map's draws last bound and pushed: a pipeline, texture or
     * uniform block that stays is not sent again (a battle map has hundreds
     * of draws a pass, most like the one before).  Pushed uniforms hold for
     * the draws after them in the command buffer; after a pipeline bind all
     * three are sent again.  0: not sent yet. */
    SDL_GPUGraphicsPipeline *sent_p = NULL;
    SDL_GPUTextureSamplerBinding sent_tb;
    int have_tb = 0, have_vu = 0, have_fu = 0;
    SDL_GPUBufferBinding vb;
    Uint32 base = PK_BD;
    /* (research, BMAP_GRASS_LEAFRULE) front 4: the depth over the sprites' boxes laid again after the map, the
     * hand-made grass leaf by leaf (bd_leaf_draws); no colour, the first pass's draws and state */
    const int leaf_back = front == 5;       /* (... and front 5: the leaves under a sprite back at their own depth) */
    const int leaf_fix = front == 4 || leaf_back;
    const BmapLeafItem *leaf_it = NULL;
    unsigned n_leaf_it = 0;
    /* (the part of the screen a draw must reach to be sent: all of it; in front 4 the rectangle cleared) */
    float view_box[4] = { -1.0f, -1.0f, 1.0f, 1.0f };
    /* research (EIDOS_BD_LOG=1): what the map's first pass sent, every 120th frame (a battle that showed the fog's
     * colour in place of its map, 2026-11-23) */
    static int bd_log = -1;
    static unsigned bd_log_n;
    unsigned n_sent = 0, n_behind = 0, n_missed = 0, n_other = 0;
    int logging;

    if (bd_log < 0) {
        bd_log = getenv("EIDOS_BD_LOG") != NULL;
    }
    logging = bd_log && front == 0 && (bd_log_n++ % 120u) == 0u;
    if (leaf_fix) {
        front = 0;
    }
    if (b == NULL || sc == NULL || sc->nv == 0 || b->scene != sc || b->vbuf.buf == NULL) {
        if (logging) {
            fprintf(stderr, "backdrop log: not drawn: scene %p (%u vertices), the one sent %p, on its way %p (%u of %u "
                    "pictures, vertices %d), vertex buffer %p\n", (const void *)sc, sc != NULL ? sc->nv : 0u,
                    b != NULL ? b->scene : NULL, b != NULL ? b->up_scene : NULL, b != NULL ? b->up_tex : 0u,
                    sc != NULL ? sc->nt : 0u, b != NULL ? b->up_verts : 0, b != NULL ? (void *)b->vbuf.buf : NULL);
        }
        return;
    }
    bd_matrix(bk, r);
    for (i = 0; i < 3; i++) {
        fwd[i] = bk->target[i] - bk->eye[i];
    }
    vnorm(fwd);
    memset(&vu, 0, sizeof vu);
    memset(&fu, 0, sizeof fu);
    memcpy(vu.r, r, sizeof vu.r);
    for (i = 0; i < 3; i++) {
        vu.eye[i] = bk->eye[i];
        fu.eye[i] = bk->eye[i];
    }
    fu.flags[1] = front;
    fu.flags[2] = (int)(bk->n_poke > G3D_BACKDROP_SPRITES ? G3D_BACKDROP_SPRITES : bk->n_poke);
    fu.flags[3] = (int)(bk->n_clear > 32u ? 32u : bk->n_clear);
    memcpy(fu.clr, bk->clear, sizeof fu.clr);
    memcpy(fu.poke, bk->poke, sizeof fu.poke);
    /* the zone's fog, or the weather's: by the depth along the field camera's line of sight past the battle's place
     * (BmapScene.fog_k, bmap_place); the colour's fourth: 0 off, 1 even, else 1 + the fog's curve (BmapScene.fog_curve) */
    if (sc->fog_on && sc->fog_end > sc->fog_start
        && (sc->fog_k[0] != 0.0f || sc->fog_k[1] != 0.0f || sc->fog_k[2] != 0.0f)) {
        bmap_fog_k(sc, bk->eye, fwd, fu.fog);
        bmap_fog_k2(sc, bk->eye, fwd, fu.fog2);
        fu.fogc[0] = (float)sc->fog[0] / 255.0f;
        fu.fogc[1] = (float)sc->fog[1] / 255.0f;
        fu.fogc[2] = (float)sc->fog[2] / 255.0f;
        fu.fogc[3] = sc->fog_curve > 0.0f ? 1.0f + sc->fog_curve : 1.0f;
    }
    if (front && !bk->front_only) {
        /* the game's sprites wrote the depth of their places (sprite_depths): the map nearer than a sprite
         * hid it in the ordinary test; this pass lays the see-through map again where it is nearer than what
         * the game drew, over the game's pixels only */
        fu.flags[1] = 3;
        base |= PKB_STEN;
        SDL_SetGPUStencilReference(pass, (Uint8)STENCIL_GAME);
    } else if (front) {
        bd_front_clear(s, cmd, pass, bk, (const float (*)[4])r, w, h, cdepth, NULL);
        if (!bk->front_only) {
            base |= PKB_STEN;
            SDL_SetGPUStencilReference(pass, (Uint8)STENCIL_GAME);
        }
    }
    if (bk->front_only && !front) {
        base |= PKB_NOCOL;
    }
    if (leaf_fix) {
        if (!leaf_back) {
            bd_front_clear(s, cmd, pass, bk, (const float (*)[4])r, w, h, cdepth, view_box);
        }
        base |= PKB_NOCOL;
        {
            Uint64 t_slow = bw_clock_ns();

            leaf_it = bd_leaf_items(bk, (const float (*)[4])r, &n_leaf_it);
            slow_log("backdrop: the leaves' plan", &t_slow);
        }
    }
    vb.buffer = b->vbuf.buf;
    vb.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    if (!front && !leaf_fix && !bk->front_only && sc->sky_count > 0u && sc->sky_first + sc->sky_count <= sc->nv
        && sc->sky_tex >= 0 && (unsigned)sc->sky_tex < b->n_tex && b->tex[sc->sky_tex] != NULL) {
        /* the sky pass (plat_gl3d.c's): the cloud dome first, blended over the clear colour, writing no depth */
        SDL_GPUGraphicsPipeline *p = pipe_get(s, base | PKB_BLEND);
        const float k = sc->place_k > 0.0f ? sc->place_k : BMAP_PLACE_K;

        if (p != NULL) {
            SDL_GPUTextureSamplerBinding tb;

            SDL_BindGPUGraphicsPipeline(pass, p);
            tb.texture = b->tex[sc->sky_tex];
            tb.sampler = bd_sampler(s, b, b->wrap[sc->sky_tex]);
            SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
            vu.uv0[0] = 1.0f; vu.uv0[1] = 0.0f; vu.uv0[2] = 0.0f;
            vu.uv1[0] = 0.0f; vu.uv1[1] = 1.0f; vu.uv1[2] = 0.0f;
            bmap_sky_uv(sc, fu.skyu, fu.skyv);
            if (sg3d_env(SG3D_ENV_ANIM_HOLD) != NULL) {     /* (the clouds' drift by the clock stands still too) */
                fu.skyu[2] = sc->sky_u[2] - floorf(sc->sky_u[2]);
            }
            vu.bb[0] = 0;
            fu.flags[0] = 1;
            fu.cut[0] = 26.0f / 31.0f;
            fu.cut[1] = 0.0f;
            fu.cut[2] = 2.0f;
            fu.cut[3] = 0.0f;
            fu.sky[0] = 1.0f;
            fu.sky[1] = sc->sky_h * k;
            fu.sky[2] = 0.0f;
            fu.sky[3] = sc->sky_tilt;
            SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
            SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
            SDL_DrawGPUPrimitives(pass, sc->sky_count, 1, sc->sky_first, 0);
            fu.sky[0] = 0.0f;
        }
    }
    for (pass_i = fu.flags[1] == 3 ? 1u : 0u; pass_i < (leaf_fix ? 1u : 2u); pass_i++) {
        unsigned n = pass_i == 1 && b->n_piece > 0 ? b->n_piece : sc->nd;
        int sorted = pass_i == 1 && b->n_piece > 0 && b->ibuf.buf != NULL && b->idx_ok;

        if (sorted) {
            SDL_GPUBufferBinding ib;

            ib.buffer = b->ibuf.buf;
            ib.offset = 0;
            SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
        }
        for (i = 0; i < n; i++) {
            const BmapDraw *d;
            unsigned first, count, run = 1, di;
            SDL_GPUGraphicsPipeline *p;
            SDL_GPUTextureSamplerBinding tb;

            if (sorted) {
                const BdPiece *pc = &b->piece[b->order[i]];

                di = pc->draw;
                d = &sc->d[di];
                first = pc->first;
                count = pc->count;
                while (i + run < n && b->piece[b->order[i + run]].draw == pc->draw) {
                    run++;
                }
            } else {
                di = i;
                d = &sc->d[i];
                first = d->first;
                count = d->count;
            }
            if (b->bound != NULL && di < sc->nd) {
                const BdBound *bb = &b->bound[di];
                float depth = fwd[0] * (bb->c[0] - bk->eye[0]) + fwd[1] * (bb->c[1] - bk->eye[1])
                              + fwd[2] * (bb->c[2] - bk->eye[2]);

                if (depth < -bb->r || (!d->bob && bmap_view_misses((const float (*)[4])r, view_box, bb->c, bb->r))) {
                    if (depth < -bb->r) {
                        n_behind++;
                    } else {
                        n_missed++;
                    }
                    i += run - 1;
                    continue;
                }
            }
            if (((d->translucent != 0) != (pass_i == 1) &&
                 !(pass_i == 0 && d->translucent && BD_SOFT_ONLY(d)))
                || count == 0 || d->alpha == 0 || first + count > sc->nv
                || (d->mount && bmap_mount_hidden())) {     /* (the surf mount while its Pokemon is out) */
                i += run - 1;
                continue;
            }
            p = pipe_get(s, base | (pass_i == 1 ? PKB_BLEND : 0u) |
                                (d->cull == 0 ? 0u : d->cull == 1 ? 1u : 2u));
            if (p == NULL) {
                n_other++;
                i += run - 1;
                continue;
            }
            n_sent++;
            if (p != sent_p) {
                SDL_BindGPUGraphicsPipeline(pass, p);
                sent_p = p;
                have_tb = have_vu = have_fu = 0;
            }
            if (d->tex >= 0 && (unsigned)d->tex < b->n_tex && b->tex[d->tex] != NULL) {
                tb.texture = b->tex[d->tex];
                tb.sampler = bd_sampler(s, b, b->wrap[d->tex]);
                fu.flags[0] = 1;
            } else {
                tb.texture = g_dummy;
                tb.sampler = s->nearest;
                fu.flags[0] = 0;
            }
            if (!have_tb || tb.texture != sent_tb.texture || tb.sampler != sent_tb.sampler) {
                SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
                sent_tb = tb;
                have_tb = 1;
            }
            if (d->uvanim != 0 && d->uvanim <= sc->nuva && sc->uva[d->uvanim - 1].frames > 0) {
                const BmapUvAnim *ua = &sc->uva[d->uvanim - 1];
                const float *m = ua->m + (size_t)(uv_frame % ua->frames) * 6u;

                memcpy(vu.uv0, m, 3 * sizeof(float));
                memcpy(vu.uv1, m + 3, 3 * sizeof(float));
            } else {
                vu.uv0[0] = 1.0f; vu.uv0[1] = 0.0f; vu.uv0[2] = 0.0f;
                vu.uv1[0] = 0.0f; vu.uv1[1] = 1.0f; vu.uv1[2] = 0.0f;
            }
            vu.bb[0] = d->billboard == 3 ? 0 : d->billboard;    /* (3: placed as one, never turned) */
            memcpy(vu.pivot, d->pivot, 3 * sizeof(float));
            /* (the fourth: a moving object's rise this frame, as its animation in the field: 30 frames a second) */
            vu.pivot[3] = d->bob && sc->bob_n > 0u ? sc->place_k * sc->bob_y[(ticks * 30u / 1000u) % sc->bob_n] : 0.0f;
            fu.cut[0] = (float)d->alpha / 31.0f;
            fu.cut[3] = d->grass ? 1.0f : 0.0f;     /* (tall grass: no camera clearance) */
            if (pass_i == 0) {
                fu.cut[1] = d->translucent ? BD_CORE_CUT : 0.5f;
                fu.cut[2] = 2.0f;
            } else {
                fu.cut[1] = 0.02f;
                fu.cut[2] = BD_SOFT_ONLY(d) ? BD_CORE_CUT : 2.0f;
            }
            if (!have_vu || memcmp(&vu, &sent_vu, sizeof vu) != 0) {
                SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
                sent_vu = vu;
                have_vu = 1;
            }
            if (!have_fu || memcmp(&fu, &sent_fu, sizeof fu) != 0) {
                SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
                sent_fu = fu;
                have_fu = 1;
            }
            if (sorted) {
                unsigned end = i + run < b->n_piece ? b->at[i + run] : b->n_idx;

                SDL_DrawGPUIndexedPrimitives(pass, end - b->at[i], 1, b->at[i], 0, 0);
                i += run - 1;
            } else if (leaf_fix && d->leafy) {
                bd_leaf_draws(pass, sc, d, first, count, leaf_it, n_leaf_it, w, h, leaf_back);
            } else if (leaf_back) {
                /* (only the leaves) */
            } else {
                SDL_DrawGPUPrimitives(pass, count, 1, first, 0);
            }
        }
    }
    if (logging) {
        fprintf(stderr, "backdrop log: %u draws sent of %u (%u behind the camera, %u beside the view, %u with no "
                "pipeline); eye %.1f %.1f %.1f, target %.1f %.1f %.1f; fog %g %g %g %g colour's fourth %g; view %dx%d, "
                "%u pictures, front only %d\n", n_sent, sc->nd, n_behind, n_missed, n_other, (double)bk->eye[0],
                (double)bk->eye[1], (double)bk->eye[2], (double)bk->target[0], (double)bk->target[1],
                (double)bk->target[2], (double)fu.fog[0], (double)fu.fog[1], (double)fu.fog[2], (double)fu.fog[3],
                (double)fu.fogc[3], w, h, b->n_tex, bk->front_only);
    }
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

/* What a snapshot texture holds (plat_gl3d.c tex_key: FNV-1a). */
static unsigned tex_key(const G3dSnapTex *t)
{
    unsigned h = 2166136261u;
    size_t i, n = (size_t)t->w * t->h * 4u;
    const u32 *w = (const u32 *)t->rgba;

    h = (h ^ t->w) * 16777619u;
    h = (h ^ t->h) * 16777619u;
    if (t->content != 0) {
        h = (h ^ (unsigned)t->content) * 16777619u;
        h = (h ^ (unsigned)(t->content >> 32)) * 16777619u;
        return h != 0 ? h : 1u;
    }
    for (i = 0; t->rgba != NULL && i < n / 4u; i++) {
        h = (h ^ w[i]) * 16777619u;
    }
    return h != 0 ? h : 1u;
}

/* The snapshot's textures that changed, up in the copy pass through one
 * staging buffer (offsets kept 512-aligned for Direct3D 12). */
static int upload_textures(SdlGpu *s, SDL_GPUCopyPass *cp, const G3dSnapshot *snap)
{
    unsigned i;
    Uint32 total = 0, at = 0;
    unsigned char *dst;
    int any = 0;

    while (s->n_gtex < snap->n_tex) {
        if (s->n_gtex == s->cap_gtex) {
            unsigned c = s->cap_gtex ? s->cap_gtex * 2u : 16u;
            void *a = realloc(s->gtex, c * sizeof *s->gtex);
            void *k, *w, *h;

            if (a == NULL) return SG_FAIL();
            s->gtex = (SDL_GPUTexture **)a;
            k = realloc(s->gtex_key, c * sizeof *s->gtex_key);
            if (k == NULL) return SG_FAIL();
            s->gtex_key = (unsigned *)k;
            w = realloc(s->gtex_w, c * sizeof *s->gtex_w);
            if (w == NULL) return SG_FAIL();
            s->gtex_w = (int *)w;
            h = realloc(s->gtex_h, c * sizeof *s->gtex_h);
            if (h == NULL) return SG_FAIL();
            s->gtex_h = (int *)h;
            s->cap_gtex = c;
        }
        s->gtex[s->n_gtex] = NULL;
        s->gtex_key[s->n_gtex] = 0;
        s->gtex_w[s->n_gtex] = s->gtex_h[s->n_gtex] = 0;
        s->n_gtex++;
    }
    if (s->tex_serial_valid && s->tex_serial == snap->serial) {
        return 0;
    }
    for (i = 0; i < snap->n_tex; i++) {
        unsigned key = tex_key(&snap->tex[i]);

        if (s->gtex_key[i] == key && key != 0 && s->gtex[i] != NULL) {
            continue;
        }
        if (snap->tex[i].rgba == NULL || snap->tex[i].w == 0 || snap->tex[i].h == 0) {
            continue;
        }
        total += ((Uint32)(snap->tex[i].w * snap->tex[i].h * 4u) + 511u) & ~511u;
    }
    if (total > 0) {
        if (s->stage == NULL || s->stage_size < total) {
            SDL_GPUTransferBufferCreateInfo ti;

            if (s->stage != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, s->stage);
            memset(&ti, 0, sizeof ti);
            ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
            ti.size = total;
            s->stage = SDL_CreateGPUTransferBuffer(s->dev, &ti);
            s->stage_size = s->stage != NULL ? total : 0;
            if (s->stage == NULL) return SG_FAIL();
        }
        /* first the texels into the staging buffer (where each goes kept),
         * then, unmapped, the uploads */
        Uint32 *where = (Uint32 *)malloc(snap->n_tex * sizeof *where);

        if (where == NULL) return SG_FAIL();
        dst = (unsigned char *)SDL_MapGPUTransferBuffer(s->dev, s->stage, true);
        if (dst == NULL) {
            free(where);
            return SG_FAIL();
        }
        for (i = 0; i < snap->n_tex; i++) {
            const G3dSnapTex *t = &snap->tex[i];
            unsigned key = tex_key(t);
            Uint32 bytes;

            where[i] = 0xFFFFFFFFu;
            if ((s->gtex_key[i] == key && key != 0 && s->gtex[i] != NULL) || t->rgba == NULL ||
                t->w == 0 || t->h == 0) {
                continue;
            }
            if (s->gtex[i] == NULL || s->gtex_w[i] != (int)t->w || s->gtex_h[i] != (int)t->h) {
                if (s->gtex[i] != NULL) SDL_ReleaseGPUTexture(s->dev, s->gtex[i]);
                s->gtex[i] = sg_texture(s, SG_RGBA, (int)t->w, (int)t->h, 1, 0);
                s->gtex_w[i] = (int)t->w;
                s->gtex_h[i] = (int)t->h;
            }
            if (s->gtex[i] == NULL) {
                continue;
            }
            bytes = t->w * t->h * 4u;
            memcpy(dst + at, t->rgba, bytes);
            where[i] = at;
            s->gtex_key[i] = key;
            at += (bytes + 511u) & ~511u;
        }
        SDL_UnmapGPUTransferBuffer(s->dev, s->stage);
        for (i = 0; i < snap->n_tex; i++) {
            SDL_GPUTextureTransferInfo from;
            SDL_GPUTextureRegion to;

            if (where[i] == 0xFFFFFFFFu) {
                continue;
            }
            memset(&from, 0, sizeof from);
            memset(&to, 0, sizeof to);
            from.transfer_buffer = s->stage;
            from.offset = where[i];
            from.pixels_per_row = snap->tex[i].w;
            from.rows_per_layer = snap->tex[i].h;
            to.texture = s->gtex[i];
            to.w = snap->tex[i].w;
            to.h = snap->tex[i].h;
            to.d = 1;
            SDL_UploadToGPUTexture(cp, &from, &to, false);
            any = 1;
        }
        free(where);
    }
    (void)any;
    s->tex_serial = snap->serial;
    s->tex_serial_valid = 1;
    return 0;
}

/* One run of polygons that share their state (plat_gl3d.c Gl3dRun). */
typedef struct Run {
    int deq, mask, xlu_depth, mode, toon, a5, front, back;
    int textured, slot, wrap, id, two_pass, fog;
    float zo;           /* a backdrop sprite's depth (sprite_depths), 0: the polygon's own */
    float zref;         /* ... and the own depth of that sprite's first cell */
    float sfog;         /* the map's fog at the sprite's place (BmapScene.fog_sprites) */
} Run;

static void draw_run(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                     const G3dSnapshot *snap, const Run *d, unsigned first, unsigned verts,
                     G3dUniforms *u)
{
    Uint8 xid = (Uint8)(0x40 | d->id);
    int uid = 0x80 | (d->fog ? 0x40 : 0) | d->id;
    SDL_GPUTextureSamplerBinding tb[2];
    Uint32 deq = d->deq ? PKG_DEQ : 0u;
    int capon = 0;

    u->a[0] = d->mode;
    u->a[1] = d->a5;
    u->c[0] = d->toon;
    u->c[2] = d->front;
    u->c[3] = d->back;
    u->b[3] = uid;
    u->e[0] = d->zo;
    u->e[1] = d->zref;
    u->sfog[3] = d->sfog;
    if (d->textured && d->slot >= 0 && (unsigned)d->slot < s->n_gtex && s->gtex[d->slot] != NULL) {
        const G3dSnapTex *t = &snap->tex[d->slot];

        tb[0].texture = s->gtex[d->slot];
        u->a[2] = 1;
        /* a texture read from the display capture: its texels come from
         * the wide picture of the field (sg_wide_take), where a texel past
         * the capture's edges is the window's side */
        capon = t->cap && s->wide_ok && s->wide != NULL && s->wide_serial == snap->cap_serial;
        if (capon) {
            u->cap[0] = (float)t->cap_x;
            u->cap[1] = (float)t->cap_y;
        }
        u->b[0] = (int)snap->tex[d->slot].w;
        u->b[1] = (int)snap->tex[d->slot].h;
        u->wrap[0] = d->wrap & 1;
        u->wrap[1] = (d->wrap >> 1) & 1;
        u->wrap[2] = (d->wrap >> 2) & 1;
        u->wrap[3] = (d->wrap >> 3) & 1;
    } else {
        tb[0].texture = g_dummy;
        u->a[2] = 0;
    }
    u->cap[3] = capon ? 1.0f : 0.0f;
    tb[0].sampler = s->nearest;
    tb[1].texture = capon ? s->wide : g_dummy;
    tb[1].sampler = s->linear;
    SDL_BindGPUFragmentSamplers(pass, 0, tb, 2);
    if (d->two_pass) {
        /* an opaque polygon whose texture has partly transparent texels:
         * the opaque texels write depth and the ID, the translucent ones
         * keep the ID beneath them (plat_gl3d.c draw_run) */
        SDL_GPUGraphicsPipeline *p1 = pipe_get(s, PK_GAME | deq | PKG_DW);
        SDL_GPUGraphicsPipeline *p2 = pipe_get(s, PK_GAME | deq | PKG_XLU |
                                                  (d->xlu_depth ? PKG_DW : 0u));

        if (p1 != NULL) {
            u->a[3] = 1;
            SDL_BindGPUGraphicsPipeline(pass, p1);
            SDL_SetGPUStencilReference(pass, (Uint8)STENCIL_GAME);
            SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof *u);
            SDL_DrawGPUPrimitives(pass, verts, 1, first, 0);
        }
        if (p2 != NULL) {
            u->a[3] = 2;
            SDL_BindGPUGraphicsPipeline(pass, p2);
            SDL_SetGPUStencilReference(pass, (Uint8)(xid | STENCIL_GAME));
            SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof *u);
            SDL_DrawGPUPrimitives(pass, verts, 1, first, 0);
        }
        u->a[3] = 0;
        return;
    }
    {
        int opaque = d->a5 >= 31;
        SDL_GPUGraphicsPipeline *p = pipe_get(s, PK_GAME | deq | (opaque ? 0u : PKG_XLU) |
                                                 (d->mask ? PKG_DW : 0u));

        if (p == NULL) {
            return;
        }
        u->a[3] = 0;
        SDL_BindGPUGraphicsPipeline(pass, p);
        SDL_SetGPUStencilReference(pass, opaque ? (Uint8)STENCIL_GAME : (Uint8)(xid | STENCIL_GAME));
        SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof *u);
        SDL_DrawGPUPrimitives(pass, verts, 1, first, 0);
    }
}

/* A full-screen pass (edge or fog) from the frame's targets into color2,
 * which then becomes the frame's colour. */
static void post_pass(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SgFb *f, SDL_GPUGraphicsPipeline *p,
                      const void *u, Uint32 usize)
{
    SDL_GPUColorTargetInfo ct;
    SDL_GPURenderPass *pass;
    SDL_GPUTextureSamplerBinding tb[3];
    SDL_GPUTexture *t;

    memset(&ct, 0, sizeof ct);
    ct.texture = f->color2;
    ct.load_op = SDL_GPU_LOADOP_DONT_CARE;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    pass = SDL_BeginGPURenderPass(cmd, &ct, 1, NULL);
    if (pass == NULL) {
        return;
    }
    tb[0].texture = f->color;
    tb[1].texture = f->id;
    tb[2].texture = f->depth;
    tb[0].sampler = tb[1].sampler = tb[2].sampler = s->nearest;
    SDL_BindGPUGraphicsPipeline(pass, p);
    SDL_BindGPUFragmentSamplers(pass, 0, tb, 3);
    SDL_PushGPUFragmentUniformData(cmd, 0, u, usize);
    SDL_DrawGPUPrimitives(pass, 3, 1, 0, 0);
    SDL_EndGPURenderPass(pass);
    t = f->color;
    f->color = f->color2;
    f->color2 = t;
}

static int render_into(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SgFb *fb, const G3dSnapshot *snap,
                       int w, int h)
{
    unsigned i, nv = 0;
    size_t need;
    u32 cc, alpha;
    u8 cr, cg, cb;
    int edges, fog, backdrop;
    float cdepth;
    SDL_GPUCopyPass *cp;
    SDL_GPURenderPass *pass;
    SDL_GPUColorTargetInfo ct[3];
    SDL_GPUDepthStencilTargetInfo dt;
    unsigned long long t_dr;
    SgBd *bd = bd_of(s);

    if (!s->have3d || snap == NULL || w < 1 || h < 1 || bd == NULL) {
        return SG_FAIL();
    }
    backdrop = snap->backdrop.valid && !snap->wbuffer;
    {
        Uint64 t_slow = bw_clock_ns();

        if (fb_resize(s, fb, w, h) != 0) {
            return SG_FAIL();
        }
        slow_log("3D targets made at the frame's size", &t_slow);
    }
    t_dr = eidos_prof_begin();
    Uint64 t_slow_v = bw_clock_ns();
    /* the vertices: each polygon as a fan of triangles */
    need = (size_t)snap->n_polys * 6u * FLOATS_PER_VERTEX;
    if (need > s->cap_vtx) {
        float *n = (float *)realloc(s->vtx, need * sizeof(float));

        if (n == NULL) {
            return SG_FAIL();
        }
        s->vtx = n;
        s->cap_vtx = need;
    }
    for (i = 0; i < snap->n_polys; i++) {
        const G3dPoly *p = &snap->polys[i];
        static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
        unsigned tri, ntri;

        if (p->count < 3u || p->count > 4u) {
            continue;
        }
        ntri = p->count - 2u;
        for (tri = 0; tri < ntri * 3u; tri++) {
            const G3dVertex *v = &snap->verts[snap->idx[p->first + fan[tri]]];
            float *o = s->vtx + (size_t)nv * FLOATS_PER_VERTEX;

            o[0] = (float)v->x; o[1] = (float)v->y;
            o[2] = (float)v->z; o[3] = (float)v->w;
            o[4] = (float)v->s; o[5] = (float)v->t;
            o[6] = (float)v->r; o[7] = (float)v->g; o[8] = (float)v->b;
            nv++;
        }
    }

    slow_log("3D vertices built", &t_slow_v);
    /* the copy pass: textures, vertices, the backdrop's scene and order */
    cp = SDL_BeginGPUCopyPass(cmd);
    if (upload_textures(s, cp, snap) != 0) {
        SDL_EndGPUCopyPass(cp);
        return SG_FAIL();
    }
    slow_log("3D textures sent", &t_slow_v);
    if (nv > 0 && buf_reserve(s, &s->vbuf, SDL_GPU_BUFFERUSAGE_VERTEX,
                              (Uint32)(nv * FLOATS_PER_VERTEX * sizeof(float))) == 0) {
        buf_upload(s, cp, &s->vbuf, s->vtx, (Uint32)(nv * FLOATS_PER_VERTEX * sizeof(float)));
    } else if (nv > 0) {
        nv = 0;
    }
    if (backdrop && snap->backdrop.scene != NULL) {
        const BmapScene *sc = (const BmapScene *)snap->backdrop.scene;

        Uint64 t_slow = bw_clock_ns();

        if (bd->scene != sc || bd->gen != snap->backdrop.scene_gen) {
            (void)bd_upload(s, bd, cp, sc, snap->backdrop.scene_gen, 0);
        }
        slow_log("backdrop upload, what was left of it", &t_slow);
        bd_sort(s, bd, cp, &snap->backdrop);
        slow_log("backdrop: the see-through pieces sorted", &t_slow);
    } else if (backdrop && snap->backdrop.warm != NULL) {
        /* the battle's scene is not shown yet (the game's dark before the intro's first view): sent now, so
         * the frame it first shows only draws it */
        const BmapScene *sc = (const BmapScene *)snap->backdrop.warm;
        Uint64 t_slow = bw_clock_ns();

        if (bd->scene != sc || bd->gen != snap->backdrop.warm_gen) {
            (void)bd_upload(s, bd, cp, sc, snap->backdrop.warm_gen, BD_WARM_NS);
        }
        slow_log("backdrop upload ahead of its first view, a frame's share", &t_slow);
    }
    {
        Uint64 t_slow = bw_clock_ns();

        SDL_EndGPUCopyPass(cp);
        slow_log("the copy pass ended", &t_slow);
    }

    edges = (snap->disp3dcnt & 0x20u) != 0 && s->p_edge != NULL && s->edge_mode != 0 &&
            !(sg3d_env(SG3D_ENV_EDGE) != NULL && sg3d_env(SG3D_ENV_EDGE)[0] == '0');
    fog = (snap->disp3dcnt & 0x80u) != 0 && s->p_fog != NULL;

    /* the clear plane: premultiplied colour, alpha as set */
    cc = snap->clear_color;
    alpha = ((cc >> 16) & 0x1Fu) * 255u / 31u;
    cr = c5to8(cc);
    cg = c5to8(cc >> 5);
    cb = c5to8(cc >> 10);
    if (backdrop) {
        alpha = 255u;
        cr = snap->backdrop.sky[0];
        cg = snap->backdrop.sky[1];
        cb = snap->backdrop.sky[2];
    }
    if (backdrop && snap->backdrop.front_only) {
        alpha = 0u;
    }
    cdepth = snap->wbuffer ? (float)(snap->clear_depth & 0x7FFFu) / 32768.0f
                           : ((snap->clear_depth & 0x7FFFu) == 0x7FFFu
                              ? 1.0f : (float)(snap->clear_depth & 0x7FFFu) / 32767.0f);
    memset(ct, 0, sizeof ct);
    ct[0].texture = fb->color;
    ct[0].clear_color.r = (float)cr / 255.f * (float)alpha / 255.f;
    ct[0].clear_color.g = (float)cg / 255.f * (float)alpha / 255.f;
    ct[0].clear_color.b = (float)cb / 255.f * (float)alpha / 255.f;
    ct[0].clear_color.a = (float)alpha / 255.f;
    ct[1].texture = fb->id;
    ct[1].clear_color.r = (float)(((cc >> 24) & 0x3Fu) | ((cc & 0x8000u) ? 0x40u : 0u)) / 255.f;
    ct[2].texture = fb->depth;
    ct[2].clear_color.r = cdepth;
    for (i = 0; i < 3; i++) {
        ct[i].load_op = SDL_GPU_LOADOP_CLEAR;
        ct[i].store_op = SDL_GPU_STOREOP_STORE;
    }
    memset(&dt, 0, sizeof dt);
    dt.texture = fb->ds;
    dt.clear_depth = cdepth;
    dt.load_op = SDL_GPU_LOADOP_CLEAR;
    dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
    dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.clear_stencil = 0;
    {
        Uint64 t_slow = bw_clock_ns();

        pass = SDL_BeginGPURenderPass(cmd, ct, 3, &dt);
        slow_log("3D pass begun", &t_slow);
        if (pass == NULL) {
            return SG_FAIL();
        }
        if (backdrop) {
            bd_draw(s, cmd, pass, &snap->backdrop, 0, w, h, cdepth);
        }
        slow_log("3D pass: the backdrop's first draw", &t_slow);
    }
    if (nv > 0) {
        G3dUniforms u;
        SDL_GPUBufferBinding vb;
        Run run, cur;
        unsigned run_first = 0, run_verts = 0, first = 0;
        int have = 0;
        float sz[G3D_BACKDROP_SPRITES], zr[G3D_BACKDROP_SPRITES];
        unsigned char zr_set[G3D_BACKDROP_SPRITES];
        /* (research, BMAP_GRASS_LEAFRULE) 0: the map's own depth; 1: the leaf depth pass is laid (from the game's
         * first sprite polygon on); 2: the leaves under a sprite are back at their own depth (from the first
         * polygon after the sprites on) */
        const int leaf_on = backdrop && bd_leaf_rule(&snap->backdrop);
        int leaf_state = 0;
        /* the attribute, texture parameters and texture slot of the polygon
         * last added to the run (same_ok: no backdrop sprites, whose
         * polygons take more state than these) */
        const int same_ok = !(backdrop && snap->backdrop.n_poke > 0);
        u32 same_attr = 0, same_ti = 0;
        s32 same_slot = 0;

        memset(sz, 0, sizeof sz);
        memset(zr, 0, sizeof zr);
        memset(zr_set, 0, sizeof zr_set);
        if (backdrop && snap->backdrop.n_poke > 0) {
            float br[4][4];

            bd_matrix(&snap->backdrop, br);
            sprite_depths(&snap->backdrop, (const float (*)[4])br, sz);
        }

        memset(&u, 0, sizeof u);
        for (i = 0; i < 32u; i++) {
            u.toon[i][0] = (float)snap->toon[i * 3 + 0];
            u.toon[i][1] = (float)snap->toon[i * 3 + 1];
            u.toon[i][2] = (float)snap->toon[i * 3 + 2];
        }
        u.b[2] = (int)snap->alpha_ref;
        u.c[1] = (int)snap->highlight;
        u.d[0] = (int)snap->wbuffer;
        u.cap[2] = (float)snap->cap_sx / 4096.0f;
        for (i = 0; i < 4u; i++) {
            u.capmap[i] = s->wide_map[i];
        }
        vb.buffer = s->vbuf.buf;
        vb.offset = 0;
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        memset(&run, 0, sizeof run);
        memset(&cur, 0, sizeof cur);
        for (i = 0; i < snap->n_polys; i++) {
            const G3dPoly *p = &snap->polys[i];
            u32 attr = p->attr, mode, a5, ti, verts;
            s32 slot = snap->poly_tex[i];

            if (p->count < 3u || p->count > 4u) {
                continue;
            }
            verts = (p->count - 2u) * 3u;
            if (attr == 0) {
                attr = ATTR_DEFAULT;
            }
            mode = G3D_ATTR_MODE(attr);
            a5 = G3D_ATTR_ALPHA(attr);
            if (a5 == 0 || mode == G3D_POLY_MODE_SHADOW) {
                first += verts;
                continue;
            }
            ti = p->teximage;
            if (same_ok && have && attr == same_attr && ti == same_ti && slot == same_slot
                && run_first + run_verts == first) {
                /* the state of the polygon just added to the run again: without
                 * backdrop sprites `cur` depends on these three alone, so it
                 * would equal the run's */
                run_verts += verts;
                first += verts;
                continue;
            }
            cur.deq = G3D_ATTR_DEPTH_EQ(attr) != 0;
            cur.mask = (a5 >= 31u) || G3D_ATTR_XLU_DEPTH(attr);
            cur.xlu_depth = G3D_ATTR_XLU_DEPTH(attr) != 0;
            cur.mode = mode == G3D_POLY_MODE_DECAL ? 1 : mode == G3D_POLY_MODE_TOON ? 2 : 0;
            cur.toon = mode == G3D_POLY_MODE_TOON;
            cur.a5 = (int)a5;
            cur.front = G3D_ATTR_FRONT(attr) != 0;
            cur.back = G3D_ATTR_BACK(attr) != 0;
            cur.textured = slot >= 0 && (snap->disp3dcnt & 1u);
            cur.slot = cur.textured ? slot : -1;
            cur.wrap = cur.textured ? (int)(G3D_TEX_REPEAT_S(ti) | (G3D_TEX_REPEAT_T(ti) << 1)
                                            | (G3D_TEX_FLIP_S(ti) << 2) | (G3D_TEX_FLIP_T(ti) << 3)) : 0;
            cur.id = (int)G3D_ATTR_ID(attr);
            cur.two_pass = a5 >= 31u && cur.textured && snap->tex[slot].partial;
            cur.fog = G3D_ATTR_FOG(attr) != 0;
            {
                const int k = backdrop && snap->backdrop.n_poke > 0 ? sprite_of(&snap->backdrop, p) : -1;

                if (leaf_on && ((k >= 0 && leaf_state == 0) || (k < 0 && leaf_state == 1))) {
                    if (have) {
                        draw_run(s, cmd, pass, snap, &run, run_first, run_verts, &u);
                        have = 0;
                    }
                    leaf_state++;
                    bd_draw(s, cmd, pass, &snap->backdrop, 3 + leaf_state, w, h, cdepth);
                    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
                }
                if (k >= 0 && sg3d_env(SG3D_ENV_HIDE_SPRITES) != NULL) {   /* (research: the map alone, to compare) */
                    first += verts;
                    continue;
                }
                cur.zo = k >= 0 ? sz[k] : 0.0f;
                cur.zref = 0.0f;
                cur.sfog = 0.0f;
                if (k >= 0 && snap->backdrop.scene != NULL && ((const BmapScene *)snap->backdrop.scene)->fog_sprites) {
                    const BmapScene *bsc = (const BmapScene *)snap->backdrop.scene;
                    float fw[3];

                    fw[0] = snap->backdrop.target[0] - snap->backdrop.eye[0];
                    fw[1] = snap->backdrop.target[1] - snap->backdrop.eye[1];
                    fw[2] = snap->backdrop.target[2] - snap->backdrop.eye[2];
                    vnorm(fw);
                    cur.sfog = bmap_fog_at(bsc, snap->backdrop.eye, fw, snap->backdrop.poke[k]);
                    u.sfog[0] = (float)bsc->fog[0] / 255.0f;
                    u.sfog[1] = (float)bsc->fog[1] / 255.0f;
                    u.sfog[2] = (float)bsc->fog[2] / 255.0f;
                }
                if (k >= 0) {
                    if (!zr_set[k]) {       /* (the sprite's first cell this frame: its own depth) */
                        const G3dVertex *v0 = &snap->verts[snap->idx[p->first]];

                        zr[k] = v0->w != 0 ? 0.5f * ((float)v0->z / (float)v0->w) + 0.5f : 0.0f;
                        zr_set[k] = 1;
                    }
                    cur.zref = zr[k];
                }
            }
            if (have && run_first + run_verts == first && memcmp(&run, &cur, sizeof run) == 0) {
                run_verts += verts;
            } else {
                if (have) {
                    draw_run(s, cmd, pass, snap, &run, run_first, run_verts, &u);
                }
                run = cur;
                run_first = first;
                run_verts = verts;
                have = 1;
            }
            same_attr = attr;
            same_ti = ti;
            same_slot = slot;
            first += verts;
        }
        if (have) {
            draw_run(s, cmd, pass, snap, &run, run_first, run_verts, &u);
        }
        slow_log("3D pass: the game's polygons", &t_slow_v);
    }
    {
        Uint64 t_slow = bw_clock_ns();

        if (backdrop && snap->backdrop.n_poke > 0) {
            bd_draw(s, cmd, pass, &snap->backdrop, 1, w, h, cdepth);
        }
        slow_log("3D pass: the backdrop's front draw", &t_slow);
        SDL_EndGPURenderPass(pass);
        slow_log("3D pass ended", &t_slow);
    }

    if (edges) {
        EdgeUniforms eu;
        int k, step = w / 256, variant = s->edge_mode == 1 ? 1 : 3;
        const char *e = sg3d_env(SG3D_ENV_EDGE), *ew = sg3d_env(SG3D_ENV_EDGE_WIDTH);

        if (e != NULL && e[0] >= '0' && e[0] <= '7') {
            variant = e[0] - '0';
        }
        if (variant == 5) {
            step = (step + 1) / 2;
        }
        if (ew != NULL && atoi(ew) > 0) {
            step = atoi(ew) + 1;
        }
        memset(&eu, 0, sizeof eu);
        eu.p0[0] = step < 1 ? 1 : step;
        eu.p0[1] = variant;
        eu.p0[2] = (int)((snap->clear_color >> 24) & 0x3Fu);
        eu.p1[0] = cdepth;
        for (k = 0; k < 8; k++) {
            u32 c = snap->edge[k];

            eu.edge[k][0] = (float)c5to8(c) / 255.f;
            eu.edge[k][1] = (float)c5to8(c >> 5) / 255.f;
            eu.edge[k][2] = (float)c5to8(c >> 10) / 255.f;
        }
        post_pass(s, cmd, fb, s->p_edge, &eu, sizeof eu);
    }
    if (fog) {
        FogUniforms fu;
        u32 fc = snap->fog_color, ccl = snap->clear_color;
        u32 shift = (snap->disp3dcnt >> 8) & 0xFu;
        int k;

        memset(&fu, 0, sizeof fu);
        fu.fogc[0] = (float)c5to8(fc) / 255.f;
        fu.fogc[1] = (float)c5to8(fc >> 5) / 255.f;
        fu.fogc[2] = (float)c5to8(fc >> 10) / 255.f;
        fu.fogc[3] = (float)((fc >> 16) & 0x1Fu) / 31.f;
        fu.p0[0] = (float)(snap->fog_offset & 0x7FFFu);
        fu.p0[1] = shift > 10u ? 0.f : (float)(0x400u >> shift);
        fu.p0[2] = (snap->disp3dcnt & 0x40u) != 0 ? 1.f : 0.f;
        fu.clearc[0] = (float)c5to8(ccl) / 255.f;
        fu.clearc[1] = (float)c5to8(ccl >> 5) / 255.f;
        fu.clearc[2] = (float)c5to8(ccl >> 10) / 255.f;
        for (k = 0; k < 32; k++) {
            fu.table[k][0] = (float)snap->fog_table[k];
        }
        post_pass(s, cmd, fb, s->p_fog, &fu, sizeof fu);
    }
    slow_log("3D pass ended, outlines and fog drawn", &t_slow_v);
    eidos_prof_end(EIDOS_PROF_GLDRAW, t_dr);
    return 0;
}

#ifdef EIDOS_PS4
/* Whether the player's setting leaves this frame without edge anti-aliasing (sg3d_render). */
static int aa_off(const G3dSnapshot *snap)
{
    const int aa = eidos_settings_get(EIDOS_OPT_AA);

    return aa == 2 || (aa == 0 && snap->backdrop.valid && snap->backdrop.scene != NULL);
}
#endif

/* With DISP3DCNT bit 4 (the hardware's edge anti-aliasing): the frame at
 * twice the size, then shrunk (plat_gl3d.c render_with_aa's way for the
 * drivers that cannot multisample their ID target).  Not on a phone, where
 * four times its pixels cost more than a frame's time. */
int sg3d_render(SdlGpu *s, SDL_GPUCommandBuffer *cmd, int fbi, const G3dSnapshot *snap, int w, int h)
{
    SgFb *fb = &s->fb[fbi];

    /* (a capture texture is drawn from the wide picture of the field: the
     * effects over a capture may widen themselves, g3d_hw_wide_capture) */
    g3d_hw_set_wide_capture(s->have3d);
    if (s->have3d && snap != NULL && snap->cap_serial != 0u && snap->cap_serial != s->wide_serial) {
        /* a new capture: the wide picture of the field it was taken of */
        s->wide_serial = snap->cap_serial;
        sg_wide_take(s, cmd);
    }

    /* the size whose double-size target could not be made: not asked for
     * again (the attempt alone can stall for seconds) */
    static int aa_fail_w, aa_fail_h;

    if (snap != NULL && (snap->disp3dcnt & 0x10u) != 0 && (long)w * h <= AA_MAX_PIXELS &&
#ifdef EIDOS_PS4
        !aa_off(snap) &&
#endif
        sg3d_env(SG3D_ENV_GL_ES) == NULL && !(w == aa_fail_w && h == aa_fail_h)) {
        G3dSnapshot sample = *snap;
        SDL_GPUBlitInfo bi;

        sample.disp3dcnt &= ~0x10u;
        if (render_into(s, cmd, &s->fb[2], &sample, w * 2, h * 2) != 0) {
            /* no double-size target: the frame at its own size, still on
             * the GPU (the software rasteriser is far slower) */
            fprintf(stderr, "eidos: 3D anti-aliasing off at %dx%d: the %dx%d target failed (%s)\n", w, h, w * 2, h * 2,
                    SDL_GetError());
            aa_fail_w = w;
            aa_fail_h = h;
            return render_into(s, cmd, fb, snap, w, h);
        }
        if (fb_resize(s, fb, w, h) != 0) {
            return SG_FAIL();
        }
        memset(&bi, 0, sizeof bi);
        bi.source.texture = s->fb[2].color;
        bi.source.w = (Uint32)(w * 2);
        bi.source.h = (Uint32)(h * 2);
        bi.destination.texture = fb->color;
        bi.destination.w = (Uint32)w;
        bi.destination.h = (Uint32)h;
        bi.load_op = SDL_GPU_LOADOP_DONT_CARE;
        bi.filter = SDL_GPU_FILTER_LINEAR;
        SDL_BlitGPUTexture(cmd, &bi);
        return 0;
    }
    return render_into(s, cmd, fb, snap, w, h);
}

int sg3d_render3d(SdlGpu *s, const G3dSnapshot *snap, int w, int h)
{
    Uint64 t_acq = bw_clock_ns();
    SDL_GPUCommandBuffer *cmd = SDL_AcquireGPUCommandBuffer(s->dev);
    int rc;

    slow_log("3D command buffer acquired (a wait for the GPU)", &t_acq);
    if (cmd == NULL) {
        return SG_FAIL();
    }
    {
        Uint64 t_slow = bw_clock_ns();

        rc = sg3d_render(s, cmd, 0, snap, w, h);
        slow_log("3D render (sg3d_render3d)", &t_slow);
        SDL_SubmitGPUCommandBuffer(cmd);
        slow_log("3D commands submitted", &t_slow);
    }
    return rc;
}

/* ------------------------------------------------------------------ */
/* Reading a frame back                                                */
/* ------------------------------------------------------------------ */

static unsigned char g_unpremul[256][256];
static int g_unpremul_ready;

/* Premultiplied to straight RGBA, rows as they are (top-down already). */
static void unpremultiply(const unsigned char *raw, unsigned char *out, int w, int h)
{
    int i, n = w * h;

    if (!g_unpremul_ready) {
        unsigned a, c;

        for (a = 1; a < 256u; a++) {
            for (c = 0; c < 256u; c++) {
                unsigned v = (c * 255u + a / 2u) / a;

                g_unpremul[a][c] = (unsigned char)(v > 255u ? 255u : v);
            }
        }
        g_unpremul_ready = 1;
    }
    for (i = 0; i < n; i++) {
        const unsigned char *p = raw + (size_t)i * 4u;
        unsigned char *d = out + (size_t)i * 4u;
        unsigned a = p[3];

        if (a == 255u) {
            d[0] = p[0]; d[1] = p[1]; d[2] = p[2]; d[3] = 255;
        } else if (a == 0) {
            d[0] = d[1] = d[2] = d[3] = 0;
        } else {
            d[0] = g_unpremul[a][p[0]];
            d[1] = g_unpremul[a][p[1]];
            d[2] = g_unpremul[a][p[2]];
            d[3] = (unsigned char)a;
        }
    }
}

/* The download of fb's colour into `down`, in its own copy pass. */
static int start_read(SdlGpu *s, SDL_GPUCommandBuffer *cmd, const SgFb *fb, int w, int h)
{
    SDL_GPUCopyPass *cp;
    SDL_GPUTextureRegion from;
    SDL_GPUTextureTransferInfo to;

    if (s->down == NULL) {
        SDL_GPUTransferBufferCreateInfo ti;

        memset(&ti, 0, sizeof ti);
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        ti.size = (Uint32)(w * h * 4);
        s->down = SDL_CreateGPUTransferBuffer(s->dev, &ti);
        if (s->down == NULL) {
            return SG_FAIL();
        }
    }
    cp = SDL_BeginGPUCopyPass(cmd);
    memset(&from, 0, sizeof from);
    memset(&to, 0, sizeof to);
    from.texture = fb->color;
    from.w = (Uint32)w;
    from.h = (Uint32)h;
    from.d = 1;
    to.transfer_buffer = s->down;
    to.pixels_per_row = (Uint32)w;
    to.rows_per_layer = (Uint32)h;
    SDL_DownloadFromGPUTexture(cp, &from, &to);
    SDL_EndGPUCopyPass(cp);
    return 0;
}

static int finish_read(SdlGpu *s, unsigned char *out, int w, int h)
{
    const unsigned char *raw;

    if (s->down_fence != NULL) {
        SDL_WaitForGPUFences(s->dev, true, &s->down_fence, 1);
        SDL_ReleaseGPUFence(s->dev, s->down_fence);
        s->down_fence = NULL;
    }
    raw = (const unsigned char *)SDL_MapGPUTransferBuffer(s->dev, s->down, false);
    if (raw == NULL) {
        return SG_FAIL();
    }
    unpremultiply(raw, out, w, h);
    SDL_UnmapGPUTransferBuffer(s->dev, s->down);
    return 0;
}

/* Test aid: the last 3D frame (fb[0]) read back, waiting for the GPU. */
int sg3d_read3d(SdlGpu *s, unsigned char *out, int w, int h)
{
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUTransferBufferCreateInfo ti;
    SDL_GPUTransferBuffer *keep = s->down;
    int rc;

    if (out == NULL || s->fb[0].w != w || s->fb[0].h != h || s->fb[0].color == NULL) {
        return SG_FAIL();
    }
    memset(&ti, 0, sizeof ti);
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
    ti.size = (Uint32)(w * h * 4);
    s->down = SDL_CreateGPUTransferBuffer(s->dev, &ti);
    cmd = SDL_AcquireGPUCommandBuffer(s->dev);
    if (s->down == NULL || cmd == NULL || start_read(s, cmd, &s->fb[0], w, h) != 0) {
        if (cmd != NULL) SDL_CancelGPUCommandBuffer(cmd);
        if (s->down != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, s->down);
        s->down = keep;
        return SG_FAIL();
    }
    s->down_fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    rc = finish_read(s, out, w, h);
    SDL_ReleaseGPUTransferBuffer(s->dev, s->down);
    s->down = keep;
    return rc;
}

/* The frame at DS size (plat_gl3d.c eidos_gl_read3d_1x): 1 unchanged since
 * the last call; with `async` the picture of one call ago (the first call
 * returns 1), so the CPU never waits for this frame's GPU work. */
int sg3d_read3d_1x(SdlGpu *s, const G3dSnapshot *snap, unsigned char *out, int async)
{
    SDL_GPUCommandBuffer *cmd;
    int got = 1;

    if (!s->have3d || snap == NULL || out == NULL) {
        return SG_FAIL();
    }
    if (s->read_valid && snap->serial == s->read_serial) {
        return 1;
    }
    if (async && s->down_pending) {
        got = finish_read(s, out, 256, 192) == 0 ? 0 : -1;
        s->down_pending = 0;
    }
    cmd = SDL_AcquireGPUCommandBuffer(s->dev);
    if (cmd == NULL || sg3d_render(s, cmd, 1, snap, 256, 192) != 0 ||
        start_read(s, cmd, &s->fb[1], 256, 192) != 0) {
        if (cmd != NULL) SDL_SubmitGPUCommandBuffer(cmd);
        s->read_valid = 0;
        return SG_FAIL();
    }
    s->down_fence = SDL_SubmitGPUCommandBufferAndAcquireFence(cmd);
    if (async) {
        s->down_pending = 1;
    } else {
        if (finish_read(s, out, 256, 192) != 0) {
            s->read_valid = 0;
            return SG_FAIL();
        }
        got = 0;
    }
    s->read_serial = snap->serial;
    s->read_valid = 1;
    return got;
}

/* ------------------------------------------------------------------ */
/* Set-up                                                              */
/* ------------------------------------------------------------------ */

int sg3d_init(SdlGpu *s)
{
    static const SDL_GPUTextureFormat ds[2] = {
        SDL_GPU_TEXTUREFORMAT_D24_UNORM_S8_UINT, SDL_GPU_TEXTUREFORMAT_D32_FLOAT_S8_UINT
    };
    int i;

    s->ds_format = SDL_GPU_TEXTUREFORMAT_INVALID;
    for (i = 0; i < 2; i++) {
        if (SDL_GPUTextureSupportsFormat(s->dev, ds[i], SDL_GPU_TEXTURETYPE_2D,
                                         SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET)) {
            s->ds_format = ds[i];
            break;
        }
    }
    if (s->ds_format == SDL_GPU_TEXTUREFORMAT_INVALID) {
        return SG_FAIL();
    }
    s->vs_g3d = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, g3d_vs, G3D_VS);
    s->fs_g3d = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_fs, G3D_FS);
    s->vs_edge = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, edge_vs, EDGE_VS);
    s->fs_edge = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, edge_fs, EDGE_FS);
    s->fs_fog = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, fog_fs, FOG_FS);
    s->vs_bd = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, backdrop_vs, BACKDROP_VS);
    s->fs_bd = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, backdrop_fs, BACKDROP_FS);
    s->fs_dclear = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, depthclear_fs, DEPTHCLEAR_FS);
    if (s->vs_g3d == NULL || s->fs_g3d == NULL) {
        return SG_FAIL();
    }
    if (s->vs_edge != NULL && s->fs_edge != NULL) {
        s->p_edge = make_post(s, s->fs_edge);
    }
    if (s->vs_edge != NULL && s->fs_fog != NULL) {
        s->p_fog = make_post(s, s->fs_fog);
    }
    if (s->fs_dclear != NULL) {
        s->p_dclear = make_dclear(s);
    }
    if (pipe_get(s, PK_GAME) == NULL) {
        return SG_FAIL();
    }
    {
        /* Every pipeline made now, at the start, not at its first draw:
         * made there they held the first field frame 56 to 78 ms and the
         * first battle's map 22 ms (Direct3D 12, 2026-12-05).  The game's
         * 8 (translucent, depth equal, depth written) and the battle
         * map's 24 (cull, see-through, stencil, no colour). */
        Uint32 k;

        for (k = 1u; k < 8u; k++) {
            (void)pipe_get(s, PK_GAME | k);
        }
        for (k = 0u; s->vs_bd != NULL && s->fs_bd != NULL && k < 0x20u; k++) {
            if ((k & PKB_CULL) != 3u) {
                (void)pipe_get(s, PK_BD | k);
            }
        }
    }
    if (g_dummy == NULL) {
        g_dummy = sg_texture(s, SG_RGBA, 1, 1, 1, 0);
    }
    s->have3d = 1;
    g3d_hw_gpu_features((s->p_edge != NULL ? G3D_SNAP_EDGE : 0u) |
                        (s->p_fog != NULL ? G3D_SNAP_FOG : 0u) | G3D_SNAP_WBUF | G3D_SNAP_BACKDROP);
    return 0;
}

void sg3d_destroy(SdlGpu *s)
{
    int i;
    unsigned k;
    SgBd *b = (SgBd *)s->bdrop;

    if (s->have3d) {
        g3d_hw_gpu_features(0u);
    }
    for (i = 0; i < 3; i++) {
        fb_free(s, &s->fb[i]);
    }
    for (i = 0; i < s->n_pipe; i++) {
        SDL_ReleaseGPUGraphicsPipeline(s->dev, s->pipe[i]);
    }
    s->n_pipe = 0;
    if (s->p_edge != NULL) SDL_ReleaseGPUGraphicsPipeline(s->dev, s->p_edge);
    if (s->p_fog != NULL) SDL_ReleaseGPUGraphicsPipeline(s->dev, s->p_fog);
    if (s->p_dclear != NULL) SDL_ReleaseGPUGraphicsPipeline(s->dev, s->p_dclear);
    if (s->vs_g3d != NULL) SDL_ReleaseGPUShader(s->dev, s->vs_g3d);
    if (s->fs_g3d != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_g3d);
    if (s->vs_edge != NULL) SDL_ReleaseGPUShader(s->dev, s->vs_edge);
    if (s->fs_edge != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_edge);
    if (s->fs_fog != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_fog);
    if (s->vs_bd != NULL) SDL_ReleaseGPUShader(s->dev, s->vs_bd);
    if (s->fs_bd != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_bd);
    if (s->fs_dclear != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_dclear);
    for (k = 0; k < s->n_gtex; k++) {
        if (s->gtex[k] != NULL) SDL_ReleaseGPUTexture(s->dev, s->gtex[k]);
    }
    free(s->gtex);
    free(s->gtex_key);
    free(s->gtex_w);
    free(s->gtex_h);
    free(s->vtx);
    if (s->stage != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, s->stage);
    if (s->down != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, s->down);
    if (s->down_fence != NULL) SDL_ReleaseGPUFence(s->dev, s->down_fence);
    buf_free(s, &s->vbuf);
    if (b != NULL) {
        bd_free_scene(s, b, 0);
        buf_free(s, &b->vbuf);
        buf_free(s, &b->ibuf);
        for (k = 0; k < 16; k++) {
            if (b->smp[k] != NULL) SDL_ReleaseGPUSampler(s->dev, b->smp[k]);
        }
        free(b);
        s->bdrop = NULL;
    }
    if (g_dummy != NULL) {
        SDL_ReleaseGPUTexture(s->dev, g_dummy);
        g_dummy = NULL;
    }
}
