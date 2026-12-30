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
#include "settings.h"
#include "bmap_place.h"
#include "g3d.h"
#include "hw3d.h"
#include "plat_esr.h"
#include "plat_g3d.h"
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
#define AA_MAX_PIXELS (2048 * 1536)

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

typedef struct G3dEsrUniforms {
    G3dUniforms base;
    int esr_ctl[4];     /* x: esr_on (0 off, 1 albedo+normal, 2 shiny vanilla albedo+normal) */
    float esr_lcal[4];
    float esr_ldyn[4];
    float esr_params[4]; /* w_match, ao_weight, dir_light_str, bloom_gain */
    float esr_light[4];
    float esr_shadow[4];
    float esr_deep[4];
    float esr_rim[4];
    float esr_key[4];
} G3dEsrUniforms;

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
    float eye[4];       /* the last: how steep a face must be for the camera's clearance (BMAP_STEEP) */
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
    float dark[4];      /* a dark cave's light (BmapScene.dark) */
    float least[4];     /* ... and dark_least */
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
#define PKG_OWN   0x8u          /* the shader writes none (gpu_own_depth)   */
#define PKG_ESR   0x10u         /* MasterUnima V5 remastered sprite shader  */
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
    if ((k & PKG_ESR) != 0) {
        ci.fragment_shader = (k & PKG_OWN) && s->fs_g3d_own_esr != NULL ? s->fs_g3d_own_esr : s->fs_g3d_esr;
    } else {
        ci.fragment_shader = (k & PKG_OWN) && s->fs_g3d_own != NULL ? s->fs_g3d_own : s->fs_g3d;
    }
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

typedef struct SgBd {
    const void *scene;
    unsigned gen;
    SDL_GPUTexture **tex;
    unsigned char *wrap;        /* per texture: repeat s, t, flip s, t bits */
    unsigned n_tex, tex_gen;
    SDL_GPUSampler *smp[16];    /* by wrap bits                              */
    BdPieces pieces;            /* the draws' bounds and the see-through parts */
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
    bd_pieces_free(&b->pieces);
    b->scene = NULL;
    b->up_scene = NULL;
}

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

/*
 * A new scene to the GPU: its textures (unless the same build's), its bounds, its see-through pieces, its vertices.
 * `gen` is the scene's generation.  Returns 1 when the scene is all there (b->scene is it), 0 when more is to come.
 *
 * budget_ns 0: all of it now (the scene is on show).  Else a part a call: first the vertices with the bounds and
 * the pieces (the one part that cannot be split: about 25 ms for a grassy route's 78 MB), then textures, as many a
 * call as the time allows.  A scene that is not shown yet goes up this way, over the blank frames before it shows
 * (G3dBackdrop.warm).  The whole of it in one frame
 * took 0.15 to 0.2 s, and the sound's queue holds 70 ms (engine/boot/, AUDIO_LATENCY_FRAMES): the battle's
 * music would have had a gap.  What is sent is the same either way.
 */
#define BD_WARM_NS 14000000u            /* a frame's share of an upload ahead: 14 ms (a route's 304 textures take
                                           about 130 ms, and about ten blank frames come before the map shows) */

static int bd_upload(SdlGpu *s, SgBd *b, SDL_GPUCopyPass *cp, const BmapScene *sc, unsigned gen, Uint64 budget_ns)
{
    const Uint64 t0 = bw_clock_ns();
    unsigned long long t_slow = t0;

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
        bd_pieces_make(&b->pieces, sc);
        gpu_slow("backdrop upload: the see-through pieces", &t_slow);
        if (buf_reserve(s, &b->vbuf, SDL_GPU_BUFFERUSAGE_VERTEX,
                        (Uint32)((size_t)sc->nv * sizeof(BmapVertex))) == 0) {
            gpu_slow("backdrop upload: the vertex buffer made", &t_slow);
            buf_upload(s, cp, &b->vbuf, sc->v, (Uint32)((size_t)sc->nv * sizeof(BmapVertex)));
        } else {
            fprintf(stderr, "eidos: backdrop: no vertex buffer of %u bytes, the map cannot be drawn: %s\n",
                    (unsigned)((size_t)sc->nv * sizeof(BmapVertex)), SDL_GetError());
        }
        gpu_slow("backdrop upload: the vertices sent", &t_slow);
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
        gpu_slow("backdrop upload: textures made, their levels laid out", &t_slow);
        bd_stage_send(s, cp, &st);
        gpu_slow("backdrop upload: the pictures sent", &t_slow);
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

/* The see-through pieces far to near from this camera, as one index buffer
 * (the back and the front pass share it), up in the copy pass. */
static void bd_sort(SdlGpu *s, SgBd *b, SDL_GPUCopyPass *cp, const G3dBackdrop *g)
{
    BdPieces *p = &b->pieces;

    if (!bd_pieces_sort(p, g->eye) || p->n_idx == 0) {
        return;
    }
    if (buf_reserve(s, &b->ibuf, SDL_GPU_BUFFERUSAGE_INDEX, p->n_idx * (Uint32)sizeof *p->idx) == 0) {
        buf_upload(s, cp, &b->ibuf, p->idx, p->n_idx * (Uint32)sizeof *p->idx);
    } else {
        p->ok = 0;              /* (no buffer for them: drawn in the scene's order, tried again next frame) */
    }
}

/* The depth reset to the clear plane's over the Pokemon's boxes
 * (bd_front_box; plat_gl3d.c does it with a scissored clear, whose rounding
 * gave two pixels more). */
static void bd_front_clear(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, BdView *v, int w, int h,
                           float cdepth)
{
    float rect[4], u[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

    if (!bd_front_box(v, w, h, rect) || s->p_dclear == NULL) {
        return;
    }
    rect[2] = fminf(rect[2] + 4.0f / (float)w, 1.0f);
    rect[3] = fminf(rect[3] + 4.0f / (float)h, 1.0f);
    u[0] = cdepth;
    SDL_BindGPUGraphicsPipeline(pass, s->p_dclear);
    SDL_PushGPUVertexUniformData(cmd, 0, rect, sizeof rect);
    SDL_PushGPUFragmentUniformData(cmd, 0, u, sizeof u);
    SDL_DrawGPUPrimitives(pass, 4, 1, 0, 0);
}

/* A range of a leaf pass's draw (bd_leaves), at its own depth or whole at one. */
typedef struct LeafTo {
    SDL_GPURenderPass *pass;
    float w, h;
} LeafTo;

static void bd_leaf_range(void *ctx, unsigned first, unsigned count, float at)
{
    const LeafTo *to = (const LeafTo *)ctx;
    SDL_GPUViewport vp;

    if (at < 0.0f) {
        SDL_DrawGPUPrimitives(to->pass, count, 1, first, 0);
        return;
    }
    memset(&vp, 0, sizeof vp);
    vp.w = to->w;
    vp.h = to->h;
    vp.min_depth = vp.max_depth = at;
    SDL_SetGPUViewport(to->pass, &vp);
    SDL_DrawGPUPrimitives(to->pass, count, 1, first, 0);
    vp.min_depth = 0.0f;
    vp.max_depth = 1.0f;
    SDL_SetGPUViewport(to->pass, &vp);
}

static SDL_GPUTexture *g_dummy;   /* a 1x1 texture for an untextured draw */

/* One pass over the map (plat_g3d.h's BD_ passes). */
static void bd_draw(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                    const G3dBackdrop *bk, int what, int w, int h, float cdepth)
{
    SgBd *b = bd_of(s);
    const BmapScene *sc = (const BmapScene *)bk->scene;
    BdView v;
    BdWalk walk;
    BdStep st;
    float alpha;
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
    /* research (EIDOS_BD_LOG=1): what the map's first pass sent, every 120th frame (a battle that showed the fog's
     * colour in place of its map, 2026-11-23) */
    static int bd_log = -1;
    static unsigned bd_log_n;
    unsigned n_sent = 0, n_behind = 0, n_beside = 0, n_other = 0;
    int logging;

    if (bd_log < 0) {
        bd_log = getenv("EIDOS_BD_LOG") != NULL;
    }
    logging = bd_log && what == BD_BACK && (bd_log_n++ % 120u) == 0u;
    if (b == NULL || sc == NULL || sc->nv == 0 || b->scene != sc || b->vbuf.buf == NULL) {
        if (logging) {
            fprintf(stderr, "backdrop log: not drawn: scene %p (%u vertices), the one sent %p, on its way %p (%u of %u "
                    "pictures, vertices %d), vertex buffer %p\n", (const void *)sc, sc != NULL ? sc->nv : 0u,
                    b != NULL ? b->scene : NULL, b != NULL ? b->up_scene : NULL, b != NULL ? b->up_tex : 0u,
                    sc != NULL ? sc->nt : 0u, b != NULL ? b->up_verts : 0, b != NULL ? (void *)b->vbuf.buf : NULL);
        }
        return;
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        bd_view(&v, bk, &b->pieces, what, SDL_GetTicks());
        gpu_slow("backdrop: the view and the leaves' plan", &t_slow);
    }
    memset(&vu, 0, sizeof vu);
    memset(&fu, 0, sizeof fu);
    memcpy(vu.r, v.r, sizeof vu.r);
    memcpy(vu.eye, bk->eye, 3 * sizeof(float));
    memcpy(fu.eye, bk->eye, 3 * sizeof(float));
    fu.eye[3] = BMAP_STEEP((const BmapScene *)bk->scene);
    fu.flags[1] = v.front;
    fu.flags[2] = (int)(bk->n_poke > G3D_BACKDROP_SPRITES ? G3D_BACKDROP_SPRITES : bk->n_poke);
    fu.flags[3] = (int)(bk->n_clear > 32u ? 32u : bk->n_clear);
    memcpy(fu.clr, bk->clear, sizeof fu.clr);
    memcpy(fu.poke, bk->poke, sizeof fu.poke);
    bd_fog(&v, fu.fog, fu.fog2, fu.fogc);
    memcpy(fu.dark, ((const BmapScene *)bk->scene)->dark, sizeof fu.dark);
    fu.least[0] = ((const BmapScene *)bk->scene)->dark_least;
    if (v.front == 1 || what == BD_LEAVES) {
        bd_front_clear(s, cmd, pass, &v, w, h, cdepth);
    }
    if (v.front == 3) {
        /* the game's sprites wrote the depth of their places (bd_sprite_depths): the map nearer than a sprite
         * hid it in the ordinary test; this pass lays the see-through map again where it is nearer than what
         * the game drew, over the game's pixels only */
        base |= PKB_STEN;
        SDL_SetGPUStencilReference(pass, (Uint8)STENCIL_GAME);
    }
    if (v.leaf_fix || (bk->front_only && !v.front)) {
        base |= PKB_NOCOL;
    }
    vb.buffer = b->vbuf.buf;
    vb.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    if (bd_sky(&v, fu.skyu, fu.skyv, fu.sky, &alpha)) {
        SDL_GPUGraphicsPipeline *p = b->tex[sc->sky_tex] != NULL ? pipe_get(s, base | PKB_BLEND) : NULL;

        if (p != NULL) {
            SDL_GPUTextureSamplerBinding tb;

            SDL_BindGPUGraphicsPipeline(pass, p);
            tb.texture = b->tex[sc->sky_tex];
            tb.sampler = bd_sampler(s, b, b->wrap[sc->sky_tex]);
            SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
            vu.uv0[0] = 1.0f;
            vu.uv1[1] = 1.0f;
            fu.flags[0] = 1;
            fu.cut[0] = alpha;
            fu.cut[2] = 2.0f;
            SDL_PushGPUVertexUniformData(cmd, 0, &vu, sizeof vu);
            SDL_PushGPUFragmentUniformData(cmd, 0, &fu, sizeof fu);
            SDL_DrawGPUPrimitives(pass, sc->sky_count, 1, sc->sky_first, 0);
        }
        fu.sky[0] = 0.0f;
    }
    if (b->pieces.ok && b->ibuf.buf != NULL) {
        SDL_GPUBufferBinding ib;

        ib.buffer = b->ibuf.buf;
        ib.offset = 0;
        SDL_BindGPUIndexBuffer(pass, &ib, SDL_GPU_INDEXELEMENTSIZE_32BIT);
    }
    memset(&walk, 0, sizeof walk);
    for (walk.pass = bd_first_pass(&v); walk.pass <= bd_last_pass(&v); walk.pass++) {
        for (walk.i = 0; bd_next(&v, &walk, &st);) {
            SDL_GPUGraphicsPipeline *p = pipe_get(s, base | (walk.pass == 1 ? PKB_BLEND : 0u) | (Uint32)st.cull);
            SDL_GPUTextureSamplerBinding tb;

            if (p == NULL) {
                n_other++;
                continue;
            }
            n_sent++;
            if (p != sent_p) {
                SDL_BindGPUGraphicsPipeline(pass, p);
                sent_p = p;
                have_tb = have_vu = have_fu = 0;
            }
            fu.flags[0] = st.tex >= 0 && b->tex[st.tex] != NULL;
            tb.texture = fu.flags[0] ? b->tex[st.tex] : g_dummy;
            tb.sampler = fu.flags[0] ? bd_sampler(s, b, b->wrap[st.tex]) : s->nearest;
            if (!have_tb || tb.texture != sent_tb.texture || tb.sampler != sent_tb.sampler) {
                SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
                sent_tb = tb;
                have_tb = 1;
            }
            memcpy(vu.uv0, st.uv, 3 * sizeof(float));
            memcpy(vu.uv1, st.uv + 3, 3 * sizeof(float));
            vu.bb[0] = st.billboard;
            memcpy(vu.pivot, st.d->pivot, 3 * sizeof(float));
            vu.pivot[3] = st.lift;
            fu.cut[0] = st.alpha;
            fu.cut[1] = st.cut;
            fu.cut[2] = st.cut_hi;
            fu.cut[3] = st.d->grass ? 1.0f : 0.0f;  /* (tall grass: no camera clearance) */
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
            if (st.leaves) {
                LeafTo to;

                to.pass = pass;
                to.w = (float)w;
                to.h = (float)h;
                bd_leaves(&v, &st, bd_leaf_range, &to);
            } else if (st.sorted) {
                SDL_DrawGPUIndexedPrimitives(pass, st.count, 1, st.first, 0, 0);
            } else {
                SDL_DrawGPUPrimitives(pass, st.count, 1, st.first, 0);
            }
        }
    }
    n_behind = walk.behind;
    n_beside = walk.beside;
    if (logging) {
        fprintf(stderr, "backdrop log: %u draws sent of %u (%u behind the camera, %u beside the view, %u with no "
                "pipeline); eye %.1f %.1f %.1f, target %.1f %.1f %.1f; fog %g %g %g %g colour's fourth %g; view %dx%d, "
                "%u pictures, front only %d\n", n_sent, sc->nd, n_behind, n_beside, n_other, (double)bk->eye[0],
                (double)bk->eye[1], (double)bk->eye[2], (double)bk->target[0], (double)bk->target[1],
                (double)bk->target[2], (double)fu.fog[0], (double)fu.fog[1], (double)fu.fog[2], (double)fu.fog[3],
                (double)fu.fogc[3], w, h, b->n_tex, bk->front_only);
    }
}

/* ------------------------------------------------------------------ */
/* MasterUnima V5 remastered sprite SDL3 GPU binding (plat_esr.h)      */
/* ------------------------------------------------------------------ */

typedef struct SgEsrMeta {
    EsrPack *pack;
    u32 gen;
    int shiny;
} SgEsrMeta;

static SgEsrMeta *g_sg_esr_meta;
static unsigned g_sg_esr_meta_cap;
static int g_sg_esr_last_en;
static EsrLightUniforms g_sg_esr_light;

static void esr_sg_evict(EsrPack *p, void *ctx)
{
    SdlGpu *s = (SdlGpu *)ctx;
    unsigned k;

    if (p->sg_ready && s != NULL && s->dev != NULL) {
        if (p->sg_alb != NULL) SDL_ReleaseGPUTexture(s->dev, (SDL_GPUTexture *)p->sg_alb);
        if (p->sg_nrm != NULL) SDL_ReleaseGPUTexture(s->dev, (SDL_GPUTexture *)p->sg_nrm);
        if (p->sg_spill != NULL) SDL_ReleaseGPUTexture(s->dev, (SDL_GPUTexture *)p->sg_spill);
    }
    p->sg_alb = p->sg_nrm = p->sg_spill = NULL;
    p->sg_ready = 0;
    for (k = 0; k < g_sg_esr_meta_cap; k++) {
        if (g_sg_esr_meta[k].pack == p) {
            g_sg_esr_meta[k].pack = NULL;
            g_sg_esr_meta[k].gen = 0;
            g_sg_esr_meta[k].shiny = 0;
        }
    }
}

static void esr_ensure_sg(SdlGpu *s, SDL_GPUCopyPass *cp, EsrPack *p)
{
    SDL_GPUTexture *alb, *nrm, *spill = NULL;
    int has_spill;
    Uint32 stride = (ESR_ATLAS_BYTES + 511u) & ~511u;
    Uint32 total;
    SDL_GPUTransferBufferCreateInfo ti;
    SDL_GPUTransferBuffer *tb;
    unsigned char *dst;

    if (p->sg_ready || !p->loaded || p->albedo == NULL || p->nrm_ao == NULL) {
        return;
    }
    has_spill = p->has_spill && p->spill != NULL;
    alb = sg_texture(s, SG_RGBA, (int)ESR_ATLAS_W, (int)ESR_ATLAS_H, 1, 0);
    nrm = sg_texture(s, SG_RGBA, (int)ESR_ATLAS_W, (int)ESR_ATLAS_H, 1, 0);
    if (has_spill) {
        spill = sg_texture(s, SG_RGBA, (int)ESR_ATLAS_W, (int)ESR_ATLAS_H, 1, 0);
    }
    if (alb == NULL || nrm == NULL || (has_spill && spill == NULL)) {
        if (alb != NULL) SDL_ReleaseGPUTexture(s->dev, alb);
        if (nrm != NULL) SDL_ReleaseGPUTexture(s->dev, nrm);
        if (spill != NULL) SDL_ReleaseGPUTexture(s->dev, spill);
        return;
    }
    total = stride * (has_spill ? 3u : 2u);
    memset(&ti, 0, sizeof ti);
    ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_UPLOAD;
    ti.size = total;
    tb = SDL_CreateGPUTransferBuffer(s->dev, &ti);
    dst = tb != NULL ? (unsigned char *)SDL_MapGPUTransferBuffer(s->dev, tb, false) : NULL;
    if (dst == NULL) {
        if (tb != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, tb);
        SDL_ReleaseGPUTexture(s->dev, alb);
        SDL_ReleaseGPUTexture(s->dev, nrm);
        if (spill != NULL) SDL_ReleaseGPUTexture(s->dev, spill);
        return;
    }
    memcpy(dst, p->albedo, ESR_ATLAS_BYTES);
    memcpy(dst + stride, p->nrm_ao, ESR_ATLAS_BYTES);
    if (has_spill) {
        memcpy(dst + stride * 2u, p->spill, ESR_ATLAS_BYTES);
    }
    SDL_UnmapGPUTransferBuffer(s->dev, tb);
    {
        SDL_GPUTexture *texs[3] = { alb, nrm, spill };
        unsigned count = has_spill ? 3u : 2u, k;

        for (k = 0; k < count; k++) {
            SDL_GPUTextureTransferInfo from;
            SDL_GPUTextureRegion to;

            memset(&from, 0, sizeof from);
            memset(&to, 0, sizeof to);
            from.transfer_buffer = tb;
            from.offset = stride * k;
            from.pixels_per_row = ESR_ATLAS_W;
            from.rows_per_layer = ESR_ATLAS_H;
            to.texture = texs[k];
            to.w = ESR_ATLAS_W;
            to.h = ESR_ATLAS_H;
            to.d = 1;
            SDL_UploadToGPUTexture(cp, &from, &to, false);
        }
    }
    SDL_ReleaseGPUTransferBuffer(s->dev, tb);
    p->sg_alb = alb;
    p->sg_nrm = nrm;
    p->sg_spill = spill;
    p->sg_ready = 1;
}

static int esr_meta_ensure(unsigned n)
{
    if (n <= g_sg_esr_meta_cap) {
        return 0;
    }
    {
        unsigned c = g_sg_esr_meta_cap ? g_sg_esr_meta_cap * 2u : 16u;
        SgEsrMeta *m;

        while (c < n) {
            c *= 2u;
        }
        m = (SgEsrMeta *)realloc(g_sg_esr_meta, c * sizeof *m);
        if (m == NULL) {
            return -1;
        }
        memset(m + g_sg_esr_meta_cap, 0, (c - g_sg_esr_meta_cap) * sizeof *m);
        g_sg_esr_meta = m;
        g_sg_esr_meta_cap = c;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The frame                                                           */
/* ------------------------------------------------------------------ */

/* The snapshot's textures that changed, up in the copy pass through one
 * staging buffer (offsets kept 512-aligned for Direct3D 12). */
static int upload_textures(SdlGpu *s, SDL_GPUCopyPass *cp, const G3dSnapshot *snap)
{
    unsigned i;
    Uint32 total = 0, at = 0;
    unsigned char *dst;
    int any = 0;
    int esr_en = esr_indexed_count() > 0 && eidos_settings_get(EIDOS_OPT_REMASTER_SPRITES) != 0
                 && s->fs_g3d_esr != NULL;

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
    if (esr_meta_ensure(s->n_gtex) != 0) {
        return SG_FAIL();
    }
    if (esr_en && !g_sg_esr_last_en) {
        esr_set_evict_cb(esr_sg_evict, s);
        for (i = 0; i < snap->n_tex && i < g_sg_esr_meta_cap; i++) {
            const G3dSnapTex *t = &snap->tex[i];

            if (g_sg_esr_meta[i].pack == NULL && t->w == ESR_ATLAS_W && t->h == ESR_ATLAS_H
                && t->rgba != NULL && !t->cap) {
                int shiny = 0;
                EsrPack *ep = esr_lookup(esr_hash_alpha_256x128(t->rgba), t->rgba, &shiny);

                if (ep != NULL) {
                    esr_ensure_sg(s, cp, ep);
                    if (ep->sg_ready) {
                        g_sg_esr_meta[i].pack = ep;
                        g_sg_esr_meta[i].gen = ep->generation;
                        g_sg_esr_meta[i].shiny = shiny;
                    }
                }
            }
        }
    }
    g_sg_esr_last_en = esr_en;
    if (s->tex_serial_valid && s->tex_serial == snap->serial) {
        return 0;
    }
    for (i = 0; i < snap->n_tex; i++) {
        unsigned from;

        if (s->gtex_key[i] != gpu_tex_key(&snap->tex[i]) &&
            (from = gpu_tex_find(s->gtex_key, s->n_gtex, snap, i)) < s->n_gtex) {
            SDL_GPUTexture *tex = s->gtex[i];
            const unsigned key = s->gtex_key[i];
            const int tw = s->gtex_w[i], th = s->gtex_h[i];
            const SgEsrMeta em = g_sg_esr_meta[i];

            s->gtex[i] = s->gtex[from];
            s->gtex_key[i] = s->gtex_key[from];
            s->gtex_w[i] = s->gtex_w[from];
            s->gtex_h[i] = s->gtex_h[from];
            g_sg_esr_meta[i] = g_sg_esr_meta[from];
            s->gtex[from] = tex;
            s->gtex_key[from] = key;
            s->gtex_w[from] = tw;
            s->gtex_h[from] = th;
            g_sg_esr_meta[from] = em;
        }
    }
    for (i = 0; i < snap->n_tex; i++) {
        unsigned key = gpu_tex_key(&snap->tex[i]);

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
            unsigned key = gpu_tex_key(t);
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
            SDL_UploadToGPUTexture(cp, &from, &to, true);
            any = 1;
            g_sg_esr_meta[i].pack = NULL;
            g_sg_esr_meta[i].gen = 0;
            g_sg_esr_meta[i].shiny = 0;
            if (esr_en && snap->tex[i].w == ESR_ATLAS_W && snap->tex[i].h == ESR_ATLAS_H
                && snap->tex[i].rgba != NULL && !snap->tex[i].cap) {
                int shiny = 0;
                EsrPack *ep;

                esr_set_evict_cb(esr_sg_evict, s);
                ep = esr_lookup(esr_hash_alpha_256x128(snap->tex[i].rgba), snap->tex[i].rgba, &shiny);
                if (ep != NULL) {
                    esr_ensure_sg(s, cp, ep);
                    if (ep->sg_ready) {
                        g_sg_esr_meta[i].pack = ep;
                        g_sg_esr_meta[i].gen = ep->generation;
                        g_sg_esr_meta[i].shiny = shiny;
                    }
                }
            }
        }
        free(where);
    }
    (void)any;
    s->tex_serial = snap->serial;
    s->tex_serial_valid = 1;
    return 0;
}

typedef struct RunState {
    SDL_GPUGraphicsPipeline *pipe;
    SDL_GPUTexture *tex0, *tex1;
    int esr_on;
    const EsrPack *esr_pack;
    int stencil;
} RunState;

static void draw_run(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                     const G3dSnapshot *snap, const GpuRun *d, unsigned first, unsigned verts,
                     G3dEsrUniforms *eu, int esr_frame_on, Uint32 own, RunState *st)
{
    G3dUniforms *u = &eu->base;
    Uint8 xid = (Uint8)(0x40 | d->id);
    int uid = 0x80 | (d->fog ? 0x40 : 0) | d->id;
    SDL_GPUTextureSamplerBinding tb[5];
    Uint32 deq = (d->deq ? PKG_DEQ : 0u) | own;     /* (own: PKG_OWN or 0, the same for the whole frame) */
    int capon = 0;
    int run_e_mode = 0;
    const EsrPack *run_ep = NULL;
    Uint32 esr_bit = 0u;
    Uint32 usize = (Uint32)sizeof(G3dUniforms);

    u->a[0] = d->mode;
    u->a[1] = d->a5;
    u->c[0] = d->toon;
    u->c[2] = d->front;
    u->c[3] = d->back;
    u->b[3] = uid;
    u->e[0] = d->zo;
    u->e[1] = d->zref;
    u->sfog[3] = d->sfog;
    if (snap->backdrop.scene != NULL) {
        const BmapScene *sc = (const BmapScene *)snap->backdrop.scene;

        u->sfog[0] = (float)sc->fog[0] / 255.0f;
        u->sfog[1] = (float)sc->fog[1] / 255.0f;
        u->sfog[2] = (float)sc->fog[2] / 255.0f;
    }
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
        if (esr_frame_on && !capon && (unsigned)d->slot < g_sg_esr_meta_cap) {
            const SgEsrMeta *em = &g_sg_esr_meta[d->slot];

            if (em->pack != NULL && em->pack->loaded && em->pack->sg_ready
                && em->pack->generation == em->gen) {
                run_ep = em->pack;
                run_e_mode = em->shiny ? 2 : 1;
            }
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
    if (run_e_mode > 0 && run_ep != NULL) {
        float bl_gain = run_ep->has_spill
            ? (run_ep->bloom_strength * ESR_DEFAULT_BLOOM_SCALE * g_sg_esr_light.bloom_mult)
            : 0.0f;

        esr_bit = PKG_ESR;
        usize = (Uint32)sizeof(G3dEsrUniforms);
        eu->esr_ctl[0] = run_e_mode;
        eu->esr_lcal[0] = run_ep->l_cal[0];
        eu->esr_lcal[1] = run_ep->l_cal[1];
        eu->esr_lcal[2] = run_ep->l_cal[2];
        eu->esr_params[3] = bl_gain;
        tb[2].texture = (SDL_GPUTexture *)run_ep->sg_alb;
        tb[2].sampler = s->nearest;
        tb[3].texture = (SDL_GPUTexture *)run_ep->sg_nrm;
        tb[3].sampler = s->nearest;
        tb[4].texture = (bl_gain > 0.001f && run_ep->sg_spill != NULL)
            ? (SDL_GPUTexture *)run_ep->sg_spill : g_dummy;
        tb[4].sampler = s->nearest;
        if (st->tex0 != tb[0].texture || st->tex1 != tb[1].texture
            || st->esr_on != run_e_mode || st->esr_pack != run_ep) {
            SDL_BindGPUFragmentSamplers(pass, 0, tb, 5);
            st->tex0 = tb[0].texture;
            st->tex1 = tb[1].texture;
            st->esr_on = run_e_mode;
            st->esr_pack = run_ep;
        }
    } else if (st->tex0 != tb[0].texture || st->tex1 != tb[1].texture || st->esr_on != 0) {
        SDL_BindGPUFragmentSamplers(pass, 0, tb, 2);
        st->tex0 = tb[0].texture;
        st->tex1 = tb[1].texture;
        st->esr_on = 0;
        st->esr_pack = NULL;
    }
    if (d->two_pass) {
        /* an opaque polygon whose texture has partly transparent texels:
         * the opaque texels write depth and the ID, the translucent ones
         * keep the ID beneath them (plat_gl3d.c draw_run) */
        SDL_GPUGraphicsPipeline *p1 = pipe_get(s, PK_GAME | deq | esr_bit | PKG_DW);
        SDL_GPUGraphicsPipeline *p2 = pipe_get(s, PK_GAME | deq | esr_bit | PKG_XLU |
                                                  (d->xlu_depth ? PKG_DW : 0u));

        if (p1 != NULL) {
            u->a[3] = 1;
            if (st->pipe != p1) {
                SDL_BindGPUGraphicsPipeline(pass, p1);
                st->pipe = p1;
            }
            if (st->stencil != STENCIL_GAME) {
                SDL_SetGPUStencilReference(pass, (Uint8)STENCIL_GAME);
                st->stencil = STENCIL_GAME;
            }
            SDL_PushGPUFragmentUniformData(cmd, 0, eu, usize);
            SDL_DrawGPUPrimitives(pass, verts, 1, first, 0);
        }
        if (p2 != NULL) {
            int sref = (int)(xid | STENCIL_GAME);

            u->a[3] = 2;
            if (st->pipe != p2) {
                SDL_BindGPUGraphicsPipeline(pass, p2);
                st->pipe = p2;
            }
            if (st->stencil != sref) {
                SDL_SetGPUStencilReference(pass, (Uint8)sref);
                st->stencil = sref;
            }
            SDL_PushGPUFragmentUniformData(cmd, 0, eu, usize);
            SDL_DrawGPUPrimitives(pass, verts, 1, first, 0);
        }
        u->a[3] = 0;
        return;
    }
    {
        int opaque = d->a5 >= 31;
        int sref = opaque ? STENCIL_GAME : (int)(xid | STENCIL_GAME);
        SDL_GPUGraphicsPipeline *p = pipe_get(s, PK_GAME | deq | esr_bit | (opaque ? 0u : PKG_XLU) |
                                                 (d->mask ? PKG_DW : 0u));

        if (p == NULL) {
            return;
        }
        u->a[3] = 0;
        if (st->pipe != p) {
            SDL_BindGPUGraphicsPipeline(pass, p);
            st->pipe = p;
        }
        if (st->stencil != sref) {
            SDL_SetGPUStencilReference(pass, (Uint8)sref);
            st->stencil = sref;
        }
        SDL_PushGPUFragmentUniformData(cmd, 0, eu, usize);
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
    ct.cycle = true;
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
    GpuClear clear;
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
        unsigned long long t_slow = bw_clock_ns();

        if (fb_resize(s, fb, w, h) != 0) {
            return SG_FAIL();
        }
        gpu_slow("3D targets made at the frame's size", &t_slow);
    }
    t_dr = eidos_prof_begin();
    unsigned long long t_slow_v = bw_clock_ns();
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

    gpu_slow("3D vertices built", &t_slow_v);
    /* the copy pass: textures, vertices, the backdrop's scene and order */
    cp = SDL_BeginGPUCopyPass(cmd);
    if (upload_textures(s, cp, snap) != 0) {
        SDL_EndGPUCopyPass(cp);
        return SG_FAIL();
    }
    gpu_slow("3D textures sent", &t_slow_v);
    if (nv > 0 && buf_reserve(s, &s->vbuf, SDL_GPU_BUFFERUSAGE_VERTEX,
                              (Uint32)(nv * FLOATS_PER_VERTEX * sizeof(float))) == 0) {
        buf_upload(s, cp, &s->vbuf, s->vtx, (Uint32)(nv * FLOATS_PER_VERTEX * sizeof(float)));
    } else if (nv > 0) {
        nv = 0;
    }
    if (backdrop && snap->backdrop.scene != NULL) {
        const BmapScene *sc = (const BmapScene *)snap->backdrop.scene;

        unsigned long long t_slow = bw_clock_ns();

        if (bd->scene != sc || bd->gen != snap->backdrop.scene_gen) {
            (void)bd_upload(s, bd, cp, sc, snap->backdrop.scene_gen, 0);
        }
        gpu_slow("backdrop upload, what was left of it", &t_slow);
        bd_sort(s, bd, cp, &snap->backdrop);
        gpu_slow("backdrop: the see-through pieces sorted", &t_slow);
    } else if (backdrop && snap->backdrop.warm != NULL) {
        /* the battle's scene is not shown yet (the game's dark before the intro's first view): sent now, so
         * the frame it first shows only draws it */
        const BmapScene *sc = (const BmapScene *)snap->backdrop.warm;
        unsigned long long t_slow = bw_clock_ns();

        if (bd->scene != sc || bd->gen != snap->backdrop.warm_gen) {
            (void)bd_upload(s, bd, cp, sc, snap->backdrop.warm_gen, BD_WARM_NS);
        }
        gpu_slow("backdrop upload ahead of its first view, a frame's share", &t_slow);
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        SDL_EndGPUCopyPass(cp);
        gpu_slow("the copy pass ended", &t_slow);
    }

    edges = (snap->disp3dcnt & 0x20u) != 0 && s->p_edge != NULL && s->edge_mode != 0 &&
            !(gpu_env(GPU_ENV_EDGE) != NULL && gpu_env(GPU_ENV_EDGE)[0] == '0');
    fog = (snap->disp3dcnt & 0x80u) != 0 && s->p_fog != NULL;

    gpu_clear_of(snap, backdrop, &clear);
    cdepth = (float)clear.depth;
    memset(ct, 0, sizeof ct);
    ct[0].texture = fb->color;
    ct[0].clear_color.r = clear.rgba[0];
    ct[0].clear_color.g = clear.rgba[1];
    ct[0].clear_color.b = clear.rgba[2];
    ct[0].clear_color.a = clear.rgba[3];
    ct[1].texture = fb->id;
    ct[1].clear_color.r = (float)clear.id / 255.f;
    ct[2].texture = fb->depth;
    ct[2].clear_color.r = cdepth;
    for (i = 0; i < 3; i++) {
        ct[i].load_op = SDL_GPU_LOADOP_CLEAR;
        ct[i].cycle = true;
    }
    ct[0].store_op = SDL_GPU_STOREOP_STORE;
    ct[1].store_op = (edges || fog) ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    ct[2].store_op = (edges || fog) ? SDL_GPU_STOREOP_STORE : SDL_GPU_STOREOP_DONT_CARE;
    memset(&dt, 0, sizeof dt);
    dt.texture = fb->ds;
    dt.clear_depth = cdepth;
    dt.load_op = SDL_GPU_LOADOP_CLEAR;
    dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_CLEAR;
    dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.clear_stencil = 0;
    dt.cycle = true;
    {
        unsigned long long t_slow = bw_clock_ns();

        pass = SDL_BeginGPURenderPass(cmd, ct, 3, &dt);
        gpu_slow("3D pass begun", &t_slow);
        if (pass == NULL) {
            return SG_FAIL();
        }
        if (backdrop) {
            bd_draw(s, cmd, pass, &snap->backdrop, BD_BACK, w, h, cdepth);
        }
        gpu_slow("3D pass: the backdrop's first draw", &t_slow);
    }
    if (nv > 0) {
        G3dEsrUniforms eu;
        G3dUniforms *u = &eu.base;
        SDL_GPUBufferBinding vb;
        GpuRuns runs;
        int kind;
        int esr_frame_on = esr_indexed_count() > 0
                           && eidos_settings_get(EIDOS_OPT_REMASTER_SPRITES) != 0
                           && s->fs_g3d_esr != NULL;

        memset(&eu, 0, sizeof eu);
        for (i = 0; i < 32u; i++) {
            u->toon[i][0] = (float)snap->toon[i * 3 + 0];
            u->toon[i][1] = (float)snap->toon[i * 3 + 1];
            u->toon[i][2] = (float)snap->toon[i * 3 + 2];
        }
        u->b[2] = (int)snap->alpha_ref;
        u->c[1] = (int)snap->highlight;
        u->d[0] = (int)snap->wbuffer;
        u->cap[2] = (float)snap->cap_sx / 4096.0f;
        for (i = 0; i < 4u; i++) {
            u->capmap[i] = s->wide_map[i];
        }
        if (esr_frame_on) {
            int pid = esr_resolve_preset(eidos_settings_get(EIDOS_OPT_REMASTER_LIGHT), &snap->sun);

            esr_preset_params(pid, &g_sg_esr_light);
            eu.esr_ldyn[0] = g_sg_esr_light.l_dyn[0];
            eu.esr_ldyn[1] = g_sg_esr_light.l_dyn[1];
            eu.esr_ldyn[2] = g_sg_esr_light.l_dyn[2];
            eu.esr_params[0] = g_sg_esr_light.w_match;
            eu.esr_params[1] = g_sg_esr_light.ao_weight;
            eu.esr_params[2] = g_sg_esr_light.dir_light_str;
            eu.esr_light[0] = g_sg_esr_light.light[0];
            eu.esr_light[1] = g_sg_esr_light.light[1];
            eu.esr_light[2] = g_sg_esr_light.light[2];
            eu.esr_shadow[0] = g_sg_esr_light.shadow[0];
            eu.esr_shadow[1] = g_sg_esr_light.shadow[1];
            eu.esr_shadow[2] = g_sg_esr_light.shadow[2];
            eu.esr_deep[0] = g_sg_esr_light.deep[0];
            eu.esr_deep[1] = g_sg_esr_light.deep[1];
            eu.esr_deep[2] = g_sg_esr_light.deep[2];
            eu.esr_rim[0] = g_sg_esr_light.rim[0];
            eu.esr_rim[1] = g_sg_esr_light.rim[1];
            eu.esr_rim[2] = g_sg_esr_light.rim[2];
            eu.esr_rim[3] = g_sg_esr_light.rim_str;
            eu.esr_key[0] = g_sg_esr_light.key[0];
            eu.esr_key[1] = g_sg_esr_light.key[1];
            eu.esr_key[2] = g_sg_esr_light.key[2];
        }
        vb.buffer = s->vbuf.buf;
        vb.offset = 0;
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        const Uint32 own = gpu_own_depth(snap, backdrop) ? PKG_OWN : 0u;
        RunState rst = { NULL, NULL, NULL, 0, NULL, -1 };

        gpu_runs_begin(&runs, snap, backdrop, NULL, 0);
        while ((kind = gpu_runs_next(&runs)) != GPU_RUNS_END) {
            if (kind == GPU_RUNS_LEAVES) {
                bd_draw(s, cmd, pass, &snap->backdrop, runs.pass, w, h, cdepth);
                SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
                rst.pipe = NULL;
                rst.tex0 = NULL;
                rst.tex1 = NULL;
                rst.esr_on = 0;
                rst.esr_pack = NULL;
                rst.stencil = -1;
            } else {
                draw_run(s, cmd, pass, snap, &runs.run, runs.first, runs.verts, &eu, esr_frame_on, own, &rst);
            }
        }
        gpu_slow("3D pass: the game's polygons", &t_slow_v);
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        if (backdrop && snap->backdrop.n_poke > 0) {
            bd_draw(s, cmd, pass, &snap->backdrop, BD_FRONT, w, h, cdepth);
        }
        gpu_slow("3D pass: the backdrop's front draw", &t_slow);
        SDL_EndGPURenderPass(pass);
        gpu_slow("3D pass ended", &t_slow);
    }

    if (edges) {
        EdgeUniforms eu;
        int k;

        memset(&eu, 0, sizeof eu);
        gpu_edge_of(w, s->edge_mode, &eu.p0[0], &eu.p0[1]);
        eu.p0[2] = (int)((snap->clear_color >> 24) & 0x3Fu);
        eu.p1[0] = cdepth;
        for (k = 0; k < 8; k++) {
            u32 c = snap->edge[k];

            eu.edge[k][0] = (float)gpu_c5to8(c) / 255.f;
            eu.edge[k][1] = (float)gpu_c5to8(c >> 5) / 255.f;
            eu.edge[k][2] = (float)gpu_c5to8(c >> 10) / 255.f;
        }
        post_pass(s, cmd, fb, s->p_edge, &eu, sizeof eu);
    }
    if (fog) {
        FogUniforms fu;
        u32 fc = snap->fog_color, ccl = snap->clear_color;
        int k;

        memset(&fu, 0, sizeof fu);
        fu.fogc[0] = (float)gpu_c5to8(fc) / 255.f;
        fu.fogc[1] = (float)gpu_c5to8(fc >> 5) / 255.f;
        fu.fogc[2] = (float)gpu_c5to8(fc >> 10) / 255.f;
        fu.fogc[3] = (float)((fc >> 16) & 0x1Fu) / 31.f;
        gpu_fog_of(snap, &fu.p0[0], &fu.p0[1]);
        fu.p0[2] = (snap->disp3dcnt & 0x40u) != 0 ? 1.f : 0.f;
        fu.clearc[0] = (float)gpu_c5to8(ccl) / 255.f;
        fu.clearc[1] = (float)gpu_c5to8(ccl >> 5) / 255.f;
        fu.clearc[2] = (float)gpu_c5to8(ccl >> 10) / 255.f;
        for (k = 0; k < 32; k++) {
            fu.table[k][0] = (float)snap->fog_table[k];
        }
        post_pass(s, cmd, fb, s->p_fog, &fu, sizeof fu);
    }
    gpu_slow("3D pass ended, outlines and fog drawn", &t_slow_v);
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

static int sg3d_esr_key(void)
{
    return (eidos_settings_get(EIDOS_OPT_REMASTER_SPRITES) != 0 ? 1 : 0)
         | (eidos_settings_get(EIDOS_OPT_REMASTER_LIGHT) << 1);
}

static int sg3d_fb0_cached(const SdlGpu *s, const G3dSnapshot *snap, int w, int h)
{
    return s->have3d && s->fb0_valid && snap != NULL && snap->serial != 0u
        && s->fb0_serial == snap->serial && s->fb0_w == w && s->fb0_h == h
        && s->fb0_edge == s->edge_mode && s->fb0_esr == sg3d_esr_key()
        && s->fb[0].color != NULL && s->fb[0].w == w && s->fb[0].h == h
        && !snap->backdrop.valid
        && !(snap->cap_serial != 0u && snap->cap_serial != s->wide_serial);
}

/* With DISP3DCNT bit 4 (the hardware's edge anti-aliasing): the frame at
 * twice the size, then shrunk (plat_gl3d.c render_with_aa's way for the
 * drivers that cannot multisample their ID target).  Not on a phone, where
 * four times its pixels cost more than a frame's time. */
int sg3d_render(SdlGpu *s, SDL_GPUCommandBuffer *cmd, int fbi, const G3dSnapshot *snap, int w, int h)
{
    SgFb *fb = &s->fb[fbi];
    int rc;

    /* (a capture texture is drawn from the wide picture of the field: the
     * effects over a capture may widen themselves, g3d_hw_wide_capture) */
    g3d_hw_set_wide_capture(s->have3d);
    if (fbi == 0 && sg3d_fb0_cached(s, snap, w, h)) {
        return 0;
    }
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
        gpu_env(GPU_ENV_GL_ES) == NULL && !(w == aa_fail_w && h == aa_fail_h)) {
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
            rc = render_into(s, cmd, fb, snap, w, h);
        } else if (fb_resize(s, fb, w, h) != 0) {
            rc = SG_FAIL();
        } else {
            memset(&bi, 0, sizeof bi);
            bi.source.texture = s->fb[2].color;
            bi.source.w = (Uint32)(w * 2);
            bi.source.h = (Uint32)(h * 2);
            bi.destination.texture = fb->color;
            bi.destination.w = (Uint32)w;
            bi.destination.h = (Uint32)h;
            bi.load_op = SDL_GPU_LOADOP_DONT_CARE;
            bi.filter = SDL_GPU_FILTER_LINEAR;
            bi.cycle = true;
            SDL_BlitGPUTexture(cmd, &bi);
            rc = 0;
        }
    } else {
        rc = render_into(s, cmd, fb, snap, w, h);
    }
    if (fbi == 0) {
        if (rc == 0 && snap != NULL && snap->serial != 0u && !snap->backdrop.valid) {
            s->fb0_valid = 1;
            s->fb0_serial = snap->serial;
            s->fb0_w = w;
            s->fb0_h = h;
            s->fb0_edge = s->edge_mode;
            s->fb0_esr = sg3d_esr_key();
        } else {
            s->fb0_valid = 0;
        }
    }
    return rc;
}

int sg3d_render3d(SdlGpu *s, const G3dSnapshot *snap, int w, int h)
{
    unsigned long long t_acq;
    SDL_GPUCommandBuffer *cmd;
    int rc;

    /* 30 fps scenes (field, Pokemon Center) present the same 3D snapshot on
     * two consecutive vblanks: reuse fb[0] without acquiring a command buffer
     * or rebuilding/re-rasterising identical geometry. */
    if (sg3d_fb0_cached(s, snap, w, h)) {
        g3d_hw_set_wide_capture(s->have3d);
        return 0;
    }
    t_acq = bw_clock_ns();
    cmd = SDL_AcquireGPUCommandBuffer(s->dev);

    gpu_slow("3D command buffer acquired (a wait for the GPU)", &t_acq);
    if (cmd == NULL) {
        return SG_FAIL();
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        rc = sg3d_render(s, cmd, 0, snap, w, h);
        gpu_slow("3D render (sg3d_render3d)", &t_slow);
        SDL_SubmitGPUCommandBuffer(cmd);
        gpu_slow("3D commands submitted", &t_slow);
    }
    return rc;
}

/* ------------------------------------------------------------------ */
/* Reading a frame back                                                */
/* ------------------------------------------------------------------ */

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
    gpu_unpremultiply(raw, out, w, h, 0);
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
    s->fs_g3d_own = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_own_fs, G3D_OWN_FS);
    s->fs_g3d_esr = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_esr_fs, G3D_ESR_FS);
    s->fs_g3d_own_esr = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_own_esr_fs, G3D_OWN_ESR_FS);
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
         * 16 (translucent, depth equal, depth written, the shader's
         * depth or its own) and the battle map's 24 (cull, see-through, stencil, no colour). */
        Uint32 k;

        for (k = 1u; k < 16u; k++) {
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
    esr_init();
    g_sg_esr_last_en = 0;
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
    esr_set_evict_cb(esr_sg_evict, s);
    esr_shutdown();
    free(g_sg_esr_meta);
    g_sg_esr_meta = NULL;
    g_sg_esr_meta_cap = 0;
    g_sg_esr_last_en = 0;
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
    if (s->fs_g3d_own != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_g3d_own);
    if (s->fs_g3d_esr != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_g3d_esr);
    if (s->fs_g3d_own_esr != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_g3d_own_esr);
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
