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
 *     pipeline, made the first time it is needed and kept (pipe_get);
 *   - the light's depth pictures (plat_sun.h) are R32 float colour targets
 *     with a depth buffer beside them, for the same reason as the depth
 *     copy, and what stands outside the light's box is moved onto its end in
 *     the vertex shader (no GPU feature needed: a phone's or a console's may
 *     have no depth clamp).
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
#ifdef EIDOS_PS4
#include "settings.h"
#endif
#include "bmap_place.h"
#include "g3d.h"
#include "hw3d.h"
#include "plat_g3d.h"
#include "plat_sun.h"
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
    float least[4];     /* ... and dark_least; with the light how the draw is shaded, what is left of a painted shadow */
} BdFragmentUniforms;

/* The light (g3d_light.hlsli, backdrop_sunmap.hlsli). */
typedef struct LightUniforms {
    float shade[4], lit[4], unit[4], edge[4];
    float mapx[4], mapz[4];
    float faint[4];     /* faint (2), painted */
} LightUniforms;

typedef struct BdLightUniforms {
    float box[SUN_BOXES * 3][4];
    float unit[SUN_BOXES][4], mapx[SUN_BOXES][4], mapz[SUN_BOXES][4];
    float tomap[2][4];
    float way[4], shade[4], lit[4], edge[4], faint[4];
    float ballst[2][4], ballends[4], ballhow[4];
} BdLightUniforms;

/* A sunk sprite (g3d_sunk.hlsli). */
typedef struct SunkUniforms {
    float sunk[4], sunk2[4];
    float sunk3[4];     /* wave, clock, the feet's lines, the screen's rows */
    float cast[4];      /* the fourth: the slope */
    float loose[4][4];
    float foot[2 * SUNK_FEET][4];
    float deep[SUNK_CELLS / 16][4];
    float over[24][4];
    float deeper[2][4];
    float edge[32][4];
} SunkUniforms;

/* The light's side of the renderer: its depth pictures and what fills them. */
typedef struct SgSun {
    SunFrame frame;
    SgBuf cast, recv;           /* the frame's casters, and its polygons' places in the light's view */
    int sent;                   /* ... both on the GPU, for frame.serial */
    SDL_GPUTexture *map, *depth;    /* the field's picture; the depth buffer of one that size, */
    SDL_GPUTexture *wide;           /* ... and of one twice as wide */
    SDL_GPUTexture *near_, *far_, *own;     /* a battle's (plat_gl3d.c): the near box, the other two side by side, the Pokemon alone */
    int tried;                  /* a battle's were asked for */
    GpuSunCast drawn;           /* what near_ and far_ hold */
    float reach[6];
    unsigned reach_gen;
    /* the effects of the sunk sprites */
    float *fx;                  /* under the sprites, then over them */
    SgBuf fxbuf;
    int fx_first[2], fx_count[2];
    SDL_GPUTexture *pic[GPU_SUNK_PICS];
    GpuSunk sunk[G3D_BACKDROP_SPRITES];
    unsigned n_sunk;
} SgSun;

static void tell_features(const SdlGpu *s)
{
    const SgSun *l = s->sun;
    const int sun = l != NULL && l->map != NULL;
    const int battles = sun && s->fs_bd_lit != NULL && s->p_sunmap != NULL && !(l->tried && l->near_ == NULL);
    const int sunk = s->fs_g3d_sunk != NULL && s->p_fx != NULL && l != NULL && l->fx != NULL
                     && (!sun || s->fs_g3d_sunk_sun != NULL);

    g3d_hw_gpu_features((s->p_edge != NULL ? G3D_SNAP_EDGE : 0u) | (s->p_fog != NULL ? G3D_SNAP_FOG : 0u) | G3D_SNAP_WBUF
                        | G3D_SNAP_BACKDROP | (sun ? G3D_SNAP_SUN : 0u) | (battles ? G3D_SNAP_SUNMAP : 0u)
                        | (sunk ? G3D_SNAP_SUNK : 0u));
}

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
#define PKG_SUN   0x10u         /* with the shadows of the sun or the moon  */
#define PKG_SUNK  0x20u         /* with a sprite under its surface (not with PKG_OWN) */
/* the backdrop's: */
#define PKB_CULL  0x3u          /* 0 none, 1 back, 2 front                  */
#define PKB_BLEND 0x4u          /* the see-through pass                     */
#define PKB_STEN  0x8u          /* only where the game drew                 */
#define PKB_NOCOL 0x10u         /* no colour (only the front pass shows)    */
#define PKB_FLAT  0x20u         /* no depth written (bd_streaks)            */
#define PKB_SUN   0x40u         /* with the shadows of the sun or the moon  */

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
    SDL_GPUVertexBufferDescription vb[2];
    SDL_GPUVertexAttribute at[5];
    const int xlu = (k & PKG_XLU) != 0, dw = (k & PKG_DW) != 0, sun = (k & PKG_SUN) != 0;

    memset(&ci, 0, sizeof ci);
    target3(ct, xlu ? 0 : SDL_GPU_COLORCOMPONENT_R, dw ? SDL_GPU_COLORCOMPONENT_R : 0, 1, 1);
    memset(vb, 0, sizeof vb);
    vb[0].pitch = FLOATS_PER_VERTEX * sizeof(float);
    vb[0].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    vb[1].slot = 1;             /* (SunFrame.recv) */
    vb[1].pitch = SUN_RECV_FLOATS * sizeof(float);
    vb[1].input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    memset(at, 0, sizeof at);
    at[0].location = 0; at[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4; at[0].offset = 0;
    at[1].location = 1; at[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2; at[1].offset = 16;
    at[2].location = 2; at[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3; at[2].offset = 24;
    at[3].location = 3; at[3].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4; at[3].buffer_slot = 1;
    at[4].location = 4; at[4].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2; at[4].buffer_slot = 1; at[4].offset = 16;
    ci.vertex_shader = sun ? s->vs_g3d_sun : s->vs_g3d;
    ci.fragment_shader = (k & PKG_SUNK) ? (sun ? s->fs_g3d_sunk_sun : s->fs_g3d_sunk)
                       : sun ? ((k & PKG_OWN) && s->fs_g3d_sun_own != NULL ? s->fs_g3d_sun_own : s->fs_g3d_sun)
                       : (k & PKG_OWN) && s->fs_g3d_own != NULL ? s->fs_g3d_own : s->fs_g3d;
    ci.vertex_input_state.vertex_buffer_descriptions = vb;
    ci.vertex_input_state.num_vertex_buffers = sun ? 2 : 1;
    ci.vertex_input_state.vertex_attributes = at;
    ci.vertex_input_state.num_vertex_attributes = sun ? 5 : 3;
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

static void bd_vertices(SDL_GPUVertexBufferDescription *vb, SDL_GPUVertexAttribute at[3])
{
    memset(vb, 0, sizeof *vb);
    vb->pitch = sizeof(BmapVertex);
    vb->input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    memset(at, 0, 3 * sizeof *at);
    at[0].location = 0; at[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3;
    at[0].offset = (Uint32)offsetof(BmapVertex, x);
    at[1].location = 1; at[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2;
    at[1].offset = (Uint32)offsetof(BmapVertex, u);
    at[2].location = 2; at[2].format = SDL_GPU_VERTEXELEMENTFORMAT_UBYTE4_NORM;
    at[2].offset = (Uint32)offsetof(BmapVertex, r);
}

static SDL_GPUGraphicsPipeline *make_bd_with(SdlGpu *s, Uint32 k, SDL_GPUShader *fs)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct[3];
    SDL_GPUVertexBufferDescription vb;
    SDL_GPUVertexAttribute at[3];
    const int blend = (k & PKB_BLEND) != 0, flat = blend || (k & PKB_FLAT) != 0;

    memset(&ci, 0, sizeof ci);
    target3(ct, 0, flat ? 0 : SDL_GPU_COLORCOMPONENT_R, blend, !(k & PKB_NOCOL));
    bd_vertices(&vb, at);
    ci.vertex_shader = s->vs_bd;
    ci.fragment_shader = fs;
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
    ci.depth_stencil_state.enable_depth_write = !flat;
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

static SDL_GPUGraphicsPipeline *make_bd(SdlGpu *s, Uint32 k)
{
    return make_bd_with(s, k, (k & PKB_SUN) ? s->fs_bd_lit : s->fs_bd);
}

/* What draws into the light's depth pictures: the frame's polygons, or (map) a battle's map. */
static SDL_GPUGraphicsPipeline *make_caster(SdlGpu *s, int map)
{
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct;
    SDL_GPUVertexBufferDescription vb;
    SDL_GPUVertexAttribute at[3];

    memset(&ci, 0, sizeof ci);
    memset(&ct, 0, sizeof ct);
    ct.format = SG_DEPTHCOPY;
    if (map) {
        bd_vertices(&vb, at);
    } else {
        memset(&vb, 0, sizeof vb);
        vb.pitch = SUN_CAST_FLOATS * sizeof(float);
        vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
        memset(at, 0, sizeof at);
        at[0].location = 0; at[0].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT3; at[0].offset = 0;
        at[1].location = 1; at[1].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2; at[1].offset = 12;
        at[2].location = 2; at[2].format = SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4; at[2].offset = 20;
    }
    ci.vertex_shader = map ? s->vs_sunmap : s->vs_sun;
    ci.fragment_shader = map ? s->fs_sunmap : s->fs_sun;
    if (ci.vertex_shader == NULL || ci.fragment_shader == NULL) {
        return NULL;
    }
    ci.vertex_input_state.vertex_buffer_descriptions = &vb;
    ci.vertex_input_state.num_vertex_buffers = 1;
    ci.vertex_input_state.vertex_attributes = at;
    ci.vertex_input_state.num_vertex_attributes = 3;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.depth_stencil_state.enable_depth_test = true;
    ci.depth_stencil_state.enable_depth_write = true;
    ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
    ci.target_info.color_target_descriptions = &ct;
    ci.target_info.num_color_targets = 1;
    ci.target_info.depth_stencil_format = s->ds_format;
    ci.target_info.has_depth_stencil_target = true;
    return SDL_CreateGPUGraphicsPipeline(s->dev, &ci);
}

/* The effects of the sunk sprites: blended, tested against the depth, written in the colour alone. */
static SDL_GPUGraphicsPipeline *make_fx(SdlGpu *s)
{
    static const SDL_GPUVertexElementFormat format[4] = {
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT2, SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4,
        SDL_GPU_VERTEXELEMENTFORMAT_FLOAT4
    };
    static const Uint32 offset[4] = { 0, 16, 24, 40 };
    SDL_GPUGraphicsPipelineCreateInfo ci;
    SDL_GPUColorTargetDescription ct[3];
    SDL_GPUVertexBufferDescription vb;
    SDL_GPUVertexAttribute at[4];
    Uint32 i;

    if (s->vs_fx == NULL || s->fs_fx == NULL) {
        return NULL;
    }
    memset(&ci, 0, sizeof ci);
    target3(ct, 0, 0, 1, 1);
    memset(&vb, 0, sizeof vb);
    vb.pitch = 14 * sizeof(float);
    vb.input_rate = SDL_GPU_VERTEXINPUTRATE_VERTEX;
    memset(at, 0, sizeof at);
    for (i = 0; i < 4; i++) {
        at[i].location = i;
        at[i].format = format[i];
        at[i].offset = offset[i];
    }
    ci.vertex_shader = s->vs_fx;
    ci.fragment_shader = s->fs_fx;
    ci.vertex_input_state.vertex_buffer_descriptions = &vb;
    ci.vertex_input_state.num_vertex_buffers = 1;
    ci.vertex_input_state.vertex_attributes = at;
    ci.vertex_input_state.num_vertex_attributes = 4;
    ci.primitive_type = SDL_GPU_PRIMITIVETYPE_TRIANGLELIST;
    ci.rasterizer_state.fill_mode = SDL_GPU_FILLMODE_FILL;
    ci.rasterizer_state.cull_mode = SDL_GPU_CULLMODE_NONE;
    ci.depth_stencil_state.enable_depth_test = true;
    ci.depth_stencil_state.compare_op = SDL_GPU_COMPAREOP_LESS;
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
    sg_push_vs(s, cmd, rect, sizeof rect);
    sg_push_fs(s, cmd, u, sizeof u);
    sg_draw(s, pass, 4, 0);
}

/* A range of a leaf pass's draw (bd_leaves), at its own depth or whole at one. */
typedef struct LeafTo {
    SdlGpu *s;
    SDL_GPURenderPass *pass;
    float w, h;
} LeafTo;

static void bd_leaf_range(void *ctx, unsigned first, unsigned count, float at)
{
    const LeafTo *to = (const LeafTo *)ctx;
    SDL_GPUViewport vp;

    if (at < 0.0f) {
        sg_draw(to->s, to->pass, count, first);
        return;
    }
    memset(&vp, 0, sizeof vp);
    vp.w = to->w;
    vp.h = to->h;
    vp.min_depth = vp.max_depth = at;
    SDL_SetGPUViewport(to->pass, &vp);
    sg_draw(to->s, to->pass, count, first);
    vp.min_depth = 0.0f;
    vp.max_depth = 1.0f;
    SDL_SetGPUViewport(to->pass, &vp);
}

static SDL_GPUTexture *g_dummy;   /* a 1x1 texture for an untextured draw */

/* ------------------------------------------------------------------ */
/* The sun's and the moon's shadows (plat_sun.h; plat_gl3d.c's sun_*)   */
/* ------------------------------------------------------------------ */

/* A depth picture of the light, or (depth) the depth buffer beside one; `wide` of them side by side. */
static SDL_GPUTexture *sun_target(SdlGpu *s, int wide, int depth)
{
    SDL_GPUTextureCreateInfo ci;

    memset(&ci, 0, sizeof ci);
    ci.type = SDL_GPU_TEXTURETYPE_2D;
    ci.format = depth ? s->ds_format : SG_DEPTHCOPY;
    ci.usage = depth ? SDL_GPU_TEXTUREUSAGE_DEPTH_STENCIL_TARGET
                     : SDL_GPU_TEXTUREUSAGE_SAMPLER | SDL_GPU_TEXTUREUSAGE_COLOR_TARGET;
    ci.width = (Uint32)wide * SUN_MAP_SIZE;
    ci.height = SUN_MAP_SIZE;
    ci.layer_count_or_depth = 1;
    ci.num_levels = 1;
    return SDL_CreateGPUTexture(s->dev, &ci);
}

static void sun_drop(SdlGpu *s, SDL_GPUTexture **t)
{
    if (*t != NULL) {
        SDL_ReleaseGPUTexture(s->dev, *t);
        *t = NULL;
    }
}

/* A pass into one of the pictures, all of it cleared to the far end. */
static SDL_GPURenderPass *sun_begin(SDL_GPUCommandBuffer *cmd, SDL_GPUTexture *to, SDL_GPUTexture *depth)
{
    SDL_GPUColorTargetInfo ct;
    SDL_GPUDepthStencilTargetInfo dt;

    memset(&ct, 0, sizeof ct);
    ct.texture = to;
    ct.clear_color.r = 1.0f;
    ct.load_op = SDL_GPU_LOADOP_CLEAR;
    ct.store_op = SDL_GPU_STOREOP_STORE;
    ct.cycle = true;
    memset(&dt, 0, sizeof dt);
    dt.texture = depth;
    dt.clear_depth = 1.0f;
    dt.load_op = SDL_GPU_LOADOP_CLEAR;
    dt.store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.stencil_load_op = SDL_GPU_LOADOP_DONT_CARE;
    dt.stencil_store_op = SDL_GPU_STOREOP_DONT_CARE;
    dt.cycle = true;
    return SDL_BeginGPURenderPass(cmd, &ct, 1, &dt);
}

/* The frame's own casters into a picture. */
static int sun_polygons(SdlGpu *s, SDL_GPUCommandBuffer *cmd, const G3dSnapshot *snap, SDL_GPUTexture *to)
{
    const SunFrame *f = &s->sun->frame;
    SDL_GPURenderPass *pass = sun_begin(cmd, to, s->sun->depth);
    SDL_GPUBufferBinding vb;
    unsigned i;

    if (pass == NULL) {
        return 0;
    }
    SDL_BindGPUGraphicsPipeline(pass, s->p_sun);
    vb.buffer = s->sun->cast.buf;
    vb.offset = 0;
    if (f->n_run > 0) {
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    }
    for (i = 0; i < f->n_run; i++) {
        const SunRun *r = &f->run[i];
        const int textured = r->slot >= 0 && (snap->disp3dcnt & 1u) != 0u && (unsigned)r->slot < s->n_gtex
                             && s->gtex[r->slot] != NULL;
        const struct { int wrap[4]; float how[4]; } u = {
            { r->wrap & 1, (r->wrap >> 1) & 1, (r->wrap >> 2) & 1, (r->wrap >> 3) & 1 },
            { (float)textured, (float)r->alpha / 31.0f, 0.0f, 0.0f }
        };
        SDL_GPUTextureSamplerBinding tb;

        tb.texture = textured ? s->gtex[r->slot] : g_dummy;
        tb.sampler = s->nearest;
        SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
        sg_push_fs(s, cmd, &u, sizeof u);
        sg_draw(s, pass, r->count, r->first);
    }
    SDL_EndGPURenderPass(pass);
    return 1;
}

/* A battle's map into one of the light's boxes. */
static void sun_cast_map(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const BmapScene *sc, const GpuSunCast *c,
                         const SunBox *box, float scale)
{
    SgBd *b = bd_of(s);
    struct { float box[3][4], way[4], pivot[4], foot[4]; } vu;
    struct { float how[4], rise[4], clr[G3D_BACKDROP_CLEAR][4]; } fu;
    unsigned i;

    memset(&vu, 0, sizeof vu);
    memset(&fu, 0, sizeof fu);
    memcpy(vu.box, box->row, sizeof vu.box);
    memcpy(vu.way, c->dir, 3 * sizeof(float));
    vu.way[3] = scale;
    vu.foot[2] = cosf(sc->place_a);
    vu.foot[3] = sinf(sc->place_a);
    fu.how[1] = (float)c->n_out;
    fu.how[3] = 2.0f / box->unit[3] * box->unit[2];
    fu.rise[0] = scale * box->unit[2];
    memcpy(fu.clr, c->out, sizeof fu.clr);
    for (i = 0; i < sc->nd; i++) {
        const BmapDraw *d = &sc->d[i];
        const int textured = d->tex >= 0 && (unsigned)d->tex < b->n_tex && b->tex[d->tex] != NULL;
        SDL_GPUTextureSamplerBinding tb;

        if (!gpu_sun_casts(sc, d, c)) {
            continue;
        }
        memcpy(vu.pivot, d->pivot, 3 * sizeof(float));
        vu.pivot[3] = d->billboard != 0 && d->billboard != 3 ? 1.0f : 0.0f;
        vu.foot[0] = d->foot;
        vu.foot[1] = d->tall;
        fu.how[0] = (float)textured;
        fu.how[2] = d->grass || d->leafy ? 1.0f : 0.0f;
        tb.texture = textured ? b->tex[d->tex] : g_dummy;
        tb.sampler = textured ? bd_sampler(s, b, b->wrap[d->tex]) : s->nearest;
        SDL_BindGPUFragmentSamplers(pass, 0, &tb, 1);
        sg_push_vs(s, cmd, &vu, sizeof vu);
        sg_push_fs(s, cmd, &fu, sizeof fu);
        sg_draw(s, pass, d->count, d->first);
    }
}

/* The pictures a battle needs, asked for once; 0: no memory, and battles keep the game's own shadows. */
static int sun_battle_targets(SdlGpu *s)
{
    SgSun *l = s->sun;

    if (!l->tried) {
        l->tried = 1;
        l->near_ = sun_target(s, 1, 0);
        l->far_ = sun_target(s, 2, 0);
        l->own = sun_target(s, 1, 0);
        l->wide = sun_target(s, 2, 1);
        if (l->near_ == NULL || l->far_ == NULL || l->own == NULL || l->wide == NULL) {
            sun_drop(s, &l->near_);
            sun_drop(s, &l->far_);
            sun_drop(s, &l->own);
            sun_drop(s, &l->wide);
            fprintf(stderr, "eidos: no GPU memory for a battle's shadows: battles keep the game's own (%s)\n", SDL_GetError());
            tell_features(s);           /* (from the next frame on) */
        }
    }
    return l->near_ != NULL;
}

/* The map in the three boxes, when it is not what they hold already. */
static int sun_map(SdlGpu *s, SDL_GPUCommandBuffer *cmd, const G3dBackdrop *bk, const BmapScene *sc)
{
    SgSun *l = s->sun;
    const SunFrame *f = &l->frame;
    SDL_GPUBufferBinding vb;
    GpuSunCast now;
    unsigned i;

    gpu_sun_cast_now(&now, bk, f->dir);
    if (memcmp(&now, &l->drawn, sizeof now) == 0) {
        return 1;
    }
    memset(&l->drawn, 0, sizeof l->drawn);
    vb.buffer = bd_of(s)->vbuf.buf;
    vb.offset = 0;
    for (i = 0; i < 2u; i++) {
        SDL_GPURenderPass *pass = sun_begin(cmd, i == 0u ? l->near_ : l->far_, i == 0u ? l->depth : l->wide);
        unsigned k;

        if (pass == NULL) {
            return 0;
        }
        SDL_BindGPUGraphicsPipeline(pass, s->p_sunmap);
        SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
        for (k = i; k < (i == 0u ? 1u : SUN_BOXES); k++) {
            SDL_GPUViewport vp;

            memset(&vp, 0, sizeof vp);
            vp.x = k == 2u ? (float)SUN_MAP_SIZE : 0.0f;
            vp.w = vp.h = (float)SUN_MAP_SIZE;
            vp.max_depth = 1.0f;
            SDL_SetGPUViewport(pass, &vp);
            sun_cast_map(s, cmd, pass, sc, &now, &f->box[k], f->scale);
        }
        SDL_EndGPURenderPass(pass);
    }
    l->drawn = now;
    return 1;
}

/* In the frame's copy pass, after its map: what the light makes of the frame, its casters and its polygons' places sent.
 * nv: the corners the frame draws.  1: the frame has shadows. */
static int sun_prepare(SdlGpu *s, SDL_GPUCopyPass *cp, const G3dSnapshot *snap, unsigned nv)
{
    SgSun *l = s->sun;
    SunFrame *f;
    int fresh;

    if (l == NULL || l->map == NULL || !snap->sun.valid || nv == 0) {
        return 0;
    }
    f = &l->frame;
    if (snap->backdrop.valid) {
        const G3dBackdrop *bk = &snap->backdrop;
        const BmapScene *sc = (const BmapScene *)bk->scene;
        SgBd *b = bd_of(s);

        if (sc == NULL || sc->nv == 0u || s->fs_bd_lit == NULL || s->p_sunmap == NULL || bk->front_only || b->scene != sc
            || b->gen != bk->scene_gen || b->vbuf.buf == NULL || !sun_battle_targets(s)) {
            return 0;
        }
        if (f->have && f->serial == snap->serial) {
            return f->on && l->sent && f->n_recv == nv;
        }
        gpu_sun_reach(&b->pieces, sc, bk->scene_gen, l->reach, &l->reach_gen);
        fresh = sun_battle_frame(f, snap, (const float (*)[4])b->pieces.bound, l->reach);
    } else {
        fresh = sun_frame(f, snap);
    }
    if (fresh) {
        const Uint32 cast = f->n_cast * SUN_CAST_FLOATS * (Uint32)sizeof(float), recv = f->n_recv * SUN_RECV_FLOATS * (Uint32)sizeof(float);

        l->sent = f->on && recv > 0 && buf_reserve(s, &l->recv, SDL_GPU_BUFFERUSAGE_VERTEX, recv) == 0
                  && (cast == 0 || buf_reserve(s, &l->cast, SDL_GPU_BUFFERUSAGE_VERTEX, cast) == 0);
        if (l->sent) {
            buf_upload(s, cp, &l->recv, f->recv, recv);
            if (cast > 0) {
                buf_upload(s, cp, &l->cast, f->cast, cast);
            }
            l->sent = 2;                /* (its pictures are still to be drawn) */
        }
    }
    return f->on && l->sent && f->n_recv == nv;
}

/* Between the copy pass and the frame's own: the light's pictures, once for each snapshot.  0: they cannot be drawn. */
static int sun_pictures(SdlGpu *s, SDL_GPUCommandBuffer *cmd, const G3dSnapshot *snap)
{
    SgSun *l = s->sun;

    if (l->sent != 2) {
        return 1;
    }
    if (snap->backdrop.valid && !sun_map(s, cmd, &snap->backdrop, (const BmapScene *)snap->backdrop.scene)) {
        l->sent = 0;
        return 0;
    }
    l->sent = sun_polygons(s, cmd, snap, snap->backdrop.valid ? l->own : l->map);
    return l->sent;
}

/* The light for the map's shader: its pictures and its numbers. */
static void bd_light(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass)
{
    const SgSun *l = s->sun;
    const SunFrame *f = &l->frame;
    const int ball = f->thrown.on && f->thrown.slot >= 0 && (unsigned)f->thrown.slot < s->n_gtex && s->gtex[f->thrown.slot] != NULL;
    SDL_GPUTextureSamplerBinding tb[4];
    BdLightUniforms u;
    unsigned i, k;

    tb[0].texture = l->near_;
    tb[1].texture = l->far_;
    tb[2].texture = l->own;
    tb[3].texture = ball ? s->gtex[f->thrown.slot] : g_dummy;
    tb[0].sampler = tb[1].sampler = tb[2].sampler = tb[3].sampler = s->nearest;
    SDL_BindGPUFragmentSamplers(pass, 1, tb, 4);
    memset(&u, 0, sizeof u);
    for (i = 0; i < SUN_BOXES; i++) {
        memcpy(u.box[i * 3u], f->box[i].row, sizeof f->box[i].row);
        memcpy(u.unit[i], f->box[i].unit, sizeof u.unit[i]);
        memcpy(u.mapx[i], f->box[i].map[0], 3 * sizeof(float));
        memcpy(u.mapz[i], f->box[i].map[1], 3 * sizeof(float));
    }
    for (k = 0; k < 2u; k++) {
        memcpy(u.tomap[k], f->to_map[k], 3 * sizeof(float));
        memcpy(u.ballst[k], f->thrown.st[k], 3 * sizeof(float));
    }
    memcpy(u.way, f->dir, 3 * sizeof(float));
    u.way[3] = f->scale;
    memcpy(u.shade, f->shade, sizeof u.shade);
    memcpy(u.lit, f->lit, sizeof u.lit);
    memcpy(u.edge, f->edge, sizeof u.edge);
    memcpy(u.faint, f->faint, sizeof f->faint);
    memcpy(u.ballends, f->thrown.ends, sizeof u.ballends);
    if (ball) {
        memcpy(u.ballhow, f->thrown.how, sizeof u.ballhow);
    }
    sg_push_fs_at(s, cmd, 1, &u, sizeof u);
}

/* ... and for the game's polygons. */
static void g3d_light(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const G3dSnapshot *snap)
{
    const SgSun *l = s->sun;
    const SunFrame *f = &l->frame;
    SDL_GPUTextureSamplerBinding tb;
    LightUniforms u;

    tb.texture = snap->backdrop.valid ? l->near_ : l->map;
    tb.sampler = s->nearest;
    SDL_BindGPUFragmentSamplers(pass, 2, &tb, 1);
    memset(&u, 0, sizeof u);
    memcpy(u.shade, f->shade, sizeof u.shade);
    memcpy(u.lit, f->lit, sizeof u.lit);
    memcpy(u.unit, f->unit, sizeof u.unit);
    memcpy(u.edge, f->edge, sizeof u.edge);
    memcpy(u.mapx, f->map[0], 3 * sizeof(float));
    memcpy(u.mapz, f->map[1], 3 * sizeof(float));
    memcpy(u.faint, f->faint, sizeof f->faint);
    u.faint[2] = f->painted;
    sg_push_fs_at(s, cmd, 1, &u, sizeof u);
}

/* The sun or the moon, before the clouds, which lie over it, and all of the map; it writes no depth. */
static void disc_draw(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const G3dBackdrop *bk, const BdVertexUniforms *view)
{
    const BmapScene *sc = (const BmapScene *)bk->scene;
    BdVertexUniforms vu = *view;
    struct { float eye[4], dir[4], core[4], rim[4], look[4]; } u;

    if (bk->disc.cells == 0u || s->p_disc == NULL) {
        return;
    }
    memset(&u, 0, sizeof u);
    memcpy(u.eye, bk->eye, 3 * sizeof(float));
    memcpy(u.dir, bk->disc.dir, 3 * sizeof(float));
    memcpy(u.core, bk->disc.core, 3 * sizeof(float));
    u.core[3] = bk->disc.alpha;
    memcpy(u.rim, bk->disc.rim, 3 * sizeof(float));
    u.look[0] = bk->disc.cell;
    u.look[1] = (float)bk->disc.cells;
    u.look[2] = bk->disc.moon ? 1.0f : 0.0f;
    vu.uv0[0] = vu.uv1[1] = 1.0f;
    SDL_BindGPUGraphicsPipeline(pass, s->p_disc);
    sg_push_vs(s, cmd, &vu, sizeof vu);
    sg_push_fs(s, cmd, &u, sizeof u);
    sg_draw(s, pass, sc->sky_count, sc->sky_first);
}

/* ------------------------------------------------------------------ */
/* The sunk sprites (sunk.h)                                           */
/* ------------------------------------------------------------------ */

/* In the copy pass: the effects' corners, and their pictures, each once. */
static void fx_prepare(SdlGpu *s, SDL_GPUCopyPass *cp, const G3dSnapshot *snap, int w, int h, int lit)
{
    SgSun *l = s->sun;
    BdStage st;
    int under, n = 0;

    l->fx_count[0] = l->fx_count[1] = 0;
    if (s->p_fx == NULL || l->fx == NULL || snap->backdrop.scene == NULL || sunk_frame()->n_quad == 0) {
        return;
    }
    memset(&st, 0, sizeof st);
    for (under = 1; under >= 0; under--) {
        GpuSunkDraw q = { 0 };

        l->fx_first[under] = n;
        l->fx_count[under] = gpu_sunk_quads(&snap->backdrop, w, h, under, lit ? &l->frame : NULL, l->fx + (size_t)n * 14u);
        n += l->fx_count[under];
        while (gpu_sunk_next(under, &q)) {
            int pw, ph;
            const unsigned char *px;

            if (l->pic[q.pic] == NULL && (px = sunk_pic(q.pic, &pw, &ph)) != NULL
                && (l->pic[q.pic] = sg_texture(s, SG_RGBA, pw, ph, 1, 0)) != NULL) {
                bd_stage_add(&st, l->pic[q.pic], 0, pw, ph, px);
            }
        }
    }
    bd_stage_send(s, cp, &st);
    if (n == 0 || buf_reserve(s, &l->fxbuf, SDL_GPU_BUFFERUSAGE_VERTEX, (Uint32)n * 14u * (Uint32)sizeof(float)) != 0) {
        l->fx_count[0] = l->fx_count[1] = 0;
        return;
    }
    buf_upload(s, cp, &l->fxbuf, l->fx, (Uint32)n * 14u * (Uint32)sizeof(float));
}

/* `under`: those the sprites cover (drawn before them), else the others. */
static void fx_draw(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, int under, int lit)
{
    const SgSun *l = s->sun;
    struct { float unit[4], shade[4], high[4]; } u;
    SDL_GPUBufferBinding vb;
    SDL_GPUTextureSamplerBinding tb[3];
    GpuSunkDraw q = { 0 };

    if (l == NULL || l->fx_count[under] == 0) {
        return;
    }
    memset(&u, 0, sizeof u);
    u.unit[2] = 1.0f;
    if (lit) {
        memcpy(u.unit, l->frame.box[0].unit, sizeof u.unit);
        memcpy(u.shade, l->frame.shade, sizeof u.shade);
        u.high[0] = l->frame.dir[1];
    }
    SDL_BindGPUGraphicsPipeline(pass, s->p_fx);
    vb.buffer = l->fxbuf.buf;
    vb.offset = (Uint32)l->fx_first[under] * 14u * (Uint32)sizeof(float);
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    sg_push_fs(s, cmd, &u, sizeof u);
    tb[1].texture = lit ? l->near_ : g_dummy;
    tb[2].texture = lit ? l->own : g_dummy;
    tb[0].sampler = tb[1].sampler = tb[2].sampler = s->nearest;
    while (gpu_sunk_next(under, &q)) {
        if (l->pic[q.pic] == NULL) {
            continue;
        }
        tb[0].texture = l->pic[q.pic];
        SDL_BindGPUFragmentSamplers(pass, 0, tb, 3);
        sg_draw(s, pass, (Uint32)q.count, (Uint32)q.first);
    }
}

/* What a run of the game's polygons is told of the sunk sprites (plat_gl3d.c draw_run): `z` the depth it is drawn with. */
static void sunk_run(SdlGpu *s, SDL_GPUCommandBuffer *cmd, const GpuRun *d, SunkUniforms *u, const void **cells, float *z)
{
    const SgSun *l = s->sun;
    const GpuSunk *deep = NULL, *mine = NULL;
    SunkUniforms was = *u;
    const void *cells_was = *cells;
    unsigned k;

    memset(u->cast, 0, sizeof u->cast);
    memset(u->sunk, 0, sizeof u->sunk);
    u->sunk3[2] = -1.0f;
    for (k = 0; k < l->n_sunk; k++) {
        const GpuSunk *q = &l->sunk[k];

        if (d->zo <= 0.0f ? d->textured && q->slot >= 0 && q->slot == d->slot : q->zo == d->zo) {
            deep = q->slope > 0.0f ? q : deep;
            if (d->zo > 0.0f) {
                mine = q;
            } else {
                memcpy(u->cast, q->cast, sizeof q->cast);
            }
        }
    }
    if (deep != NULL) {
        u->cast[3] = deep->slope;
        if (*cells != (const void *)deep->deep) {
            gpu_sunk_cells(deep->deep, (float *)u->deep);
            *cells = deep->deep;
        }
    }
    if (mine != NULL) {
        memcpy(u->sunk, mine->v, sizeof u->sunk);
        memcpy(u->sunk2, mine->v + 4, sizeof u->sunk2);
        u->sunk3[0] = mine->v[8];
        u->sunk3[1] = mine->v[9];
        u->sunk3[2] = (float)mine->n_foot;
        memcpy(u->loose, mine->loose, sizeof u->loose);
        memcpy(u->foot, mine->foot, sizeof u->foot);
        *z = mine->v[3] > 0.0f ? d->zo : mine->z;
    }
    if (*cells != cells_was || memcmp(&was, u, sizeof was) != 0) {
        sg_push_fs_at(s, cmd, 2, u, sizeof *u);
    }
}

/* One pass over the map (plat_g3d.h's BD_ passes); lit: with the shadows of the frame's light. */
static void bd_draw(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                    const G3dBackdrop *bk, int what, int w, int h, float cdepth, int lit)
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
    lit = lit && !bk->front_only && !(base & PKB_NOCOL);
    vb.buffer = b->vbuf.buf;
    vb.offset = 0;
    SDL_BindGPUVertexBuffers(pass, 0, &vb, 1);
    if (bd_sky(&v, fu.skyu, fu.skyv, fu.sky, &alpha)) {
        SDL_GPUGraphicsPipeline *p = b->tex[sc->sky_tex] != NULL ? pipe_get(s, base | PKB_BLEND) : NULL;

        disc_draw(s, cmd, pass, bk, &vu);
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
            sg_push_vs(s, cmd, &vu, sizeof vu);
            sg_push_fs(s, cmd, &fu, sizeof fu);
            sg_draw(s, pass, sc->sky_count, sc->sky_first);
        }
        fu.sky[0] = 0.0f;
    }
    if (lit) {
        bd_light(s, cmd, pass);
        base |= PKB_SUN;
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
            SDL_GPUGraphicsPipeline *p = pipe_get(s, base | (walk.pass == 1 ? PKB_BLEND : bd_streaks(sc, st.d) ? PKB_FLAT : 0u)
                                                     | (Uint32)st.cull);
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
            if (lit) {
                const int sort = gpu_sun_sort(st.d, walk.pass);

                fu.least[1] = (float)(sort & 15);
                fu.least[2] = (sort & 16) != 0 ? s->sun->frame.painted : 1.0f;
            }
            if (!have_vu || memcmp(&vu, &sent_vu, sizeof vu) != 0) {
                sg_push_vs(s, cmd, &vu, sizeof vu);
                sent_vu = vu;
                have_vu = 1;
            }
            if (!have_fu || memcmp(&fu, &sent_fu, sizeof fu) != 0) {
                sg_push_fs(s, cmd, &fu, sizeof fu);
                sent_fu = fu;
                have_fu = 1;
            }
            if (st.leaves) {
                LeafTo to;

                to.s = s;
                to.pass = pass;
                to.w = (float)w;
                to.h = (float)h;
                bd_leaves(&v, &st, bd_leaf_range, &to);
            } else if (st.sorted) {
                sg_draw_indexed(s, pass, st.count, st.first);
            } else {
                sg_draw(s, pass, st.count, st.first);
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
        unsigned from;

        if (s->gtex_key[i] != gpu_tex_key(&snap->tex[i]) &&
            (from = gpu_tex_find(s->gtex_key, s->n_gtex, snap, i)) < s->n_gtex) {
            SDL_GPUTexture *tex = s->gtex[i];
            const unsigned key = s->gtex_key[i];
            const int tw = s->gtex_w[i], th = s->gtex_h[i];

            s->gtex[i] = s->gtex[from];
            s->gtex_key[i] = s->gtex_key[from];
            s->gtex_w[i] = s->gtex_w[from];
            s->gtex_h[i] = s->gtex_h[from];
            s->gtex[from] = tex;
            s->gtex_key[from] = key;
            s->gtex_w[from] = tw;
            s->gtex_h[from] = th;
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
        }
        free(where);
    }
    (void)any;
    s->tex_serial = snap->serial;
    s->tex_serial_valid = 1;
    return 0;
}

static void draw_run(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass,
                     const G3dSnapshot *snap, const GpuRun *d, unsigned first, unsigned verts,
                     G3dUniforms *u, Uint32 kind, SunkUniforms *su, const void **cells)
{
    Uint8 xid = (Uint8)(0x40 | d->id);
    int uid = 0x80 | (d->fog ? 0x40 : 0) | d->id;
    SDL_GPUTextureSamplerBinding tb[2];
    Uint32 deq = (d->deq ? PKG_DEQ : 0u) | kind;    /* (PKG_OWN, PKG_SUN, PKG_SUNK: the same for the whole frame) */
    int capon = 0;

    u->a[0] = d->mode;
    u->a[1] = d->a5;
    u->c[0] = d->toon;
    u->c[2] = d->front;
    u->c[3] = d->back;
    u->b[3] = uid;
    u->e[0] = d->zo;
    u->e[1] = d->zref;
    if (kind & PKG_SUNK) {
        sunk_run(s, cmd, d, su, cells, &u->e[0]);
    }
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
            sg_push_fs(s, cmd, u, sizeof *u);
            sg_draw(s, pass, verts, first);
        }
        if (p2 != NULL) {
            u->a[3] = 2;
            SDL_BindGPUGraphicsPipeline(pass, p2);
            SDL_SetGPUStencilReference(pass, (Uint8)(xid | STENCIL_GAME));
            sg_push_fs(s, cmd, u, sizeof *u);
            sg_draw(s, pass, verts, first);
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
        SDL_SetGPUStencilReference(pass, opaque ? (Uint8)STENCIL_GAME : (Uint8)(xid | STENCIL_XLU(d)));
        sg_push_fs(s, cmd, u, sizeof *u);
        sg_draw(s, pass, verts, first);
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
    sg_push_fs(s, cmd, u, usize);
    sg_draw(s, pass, 3, 0);
    SDL_EndGPURenderPass(pass);
    t = f->color;
    f->color = f->color2;
    f->color2 = t;
}

/* The game's polygons again after a draw of something else: their corners, and the light. */
static void polygons_bind(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SDL_GPURenderPass *pass, const G3dSnapshot *snap,
                          const SDL_GPUBufferBinding vb[2], int lit)
{
    SDL_BindGPUVertexBuffers(pass, 0, vb, lit ? 2 : 1);
    if (lit) {
        g3d_light(s, cmd, pass, snap);
    }
}

static int render_into(SdlGpu *s, SDL_GPUCommandBuffer *cmd, SgFb *fb, const G3dSnapshot *snap,
                       int w, int h)
{
    unsigned i, nv = 0;
    size_t need;
    GpuClear clear;
    int edges, fog, backdrop, lit, fx_under = 0, fx_over = 0;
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
    lit = sun_prepare(s, cp, snap, nv);
    if (s->sun != NULL) {
        s->sun->n_sunk = 0;
        s->sun->fx_count[0] = s->sun->fx_count[1] = 0;
        if (backdrop) {
            fx_prepare(s, cp, snap, w, h, lit);
            if (s->fs_g3d_sunk != NULL && sunk_frame()->n_line > 0) {
                s->sun->n_sunk = gpu_sunk_lines(snap, w, h, s->sun->sunk);
            }
        }
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        SDL_EndGPUCopyPass(cp);
        gpu_slow("the copy pass ended", &t_slow);
        lit = lit && sun_pictures(s, cmd, snap);
        gpu_slow("the light's pictures", &t_slow);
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
            bd_draw(s, cmd, pass, &snap->backdrop, BD_BACK, w, h, cdepth, lit);
        }
        gpu_slow("3D pass: the backdrop's first draw", &t_slow);
    }
    if (nv > 0) {
        G3dUniforms u;
        SDL_GPUBufferBinding vb[2];
        GpuRuns runs;
        SunkUniforms su;
        const void *cells = NULL;
        int kind, stood = 0;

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
        vb[0].buffer = s->vbuf.buf;
        vb[0].offset = 0;
        vb[1].buffer = lit ? s->sun->recv.buf : NULL;
        vb[1].offset = 0;
        const int sunk = backdrop && s->fs_g3d_sunk != NULL && s->sun != NULL && sunk_frame()->n_line > 0;
        const Uint32 how = (sunk ? PKG_SUNK : gpu_own_depth(snap, backdrop) ? PKG_OWN : 0u) | (lit ? PKG_SUN : 0u);

        polygons_bind(s, cmd, pass, snap, vb, lit);
        if (sunk) {
            float deeper[8];

            memset(&su, 0, sizeof su);
            su.sunk3[2] = -1.0f;
            su.sunk3[3] = (float)h;
            gpu_sunk_over(s->sun->sunk, s->sun->n_sunk, (float (*)[3][4])su.over, deeper, (float (*)[16])su.edge);
            memcpy(su.deeper, deeper, sizeof deeper);
            sg_push_fs_at(s, cmd, 2, &su, sizeof su);
        }

        gpu_runs_begin(&runs, snap, backdrop, NULL, 0);
        while ((kind = gpu_runs_next(&runs)) != GPU_RUNS_END) {
            const int sprites = kind == GPU_RUNS_DRAW && backdrop && snap->backdrop.n_poke > 0;

            /* (sunk.h: right before the sprites those they cover, right after them the others, so that a move's own
             * polygons, Surf's wave, go over them as they go over the sprites; they write no depth to tell) */
            if (sprites && !stood && !fx_under && runs.run.zo > 0.0f) {
                fx_draw(s, cmd, pass, 1, lit);
                fx_under = 1;
                polygons_bind(s, cmd, pass, snap, vb, lit);
            } else if (sprites && stood && !fx_over && runs.run.zo <= 0.0f) {
                fx_draw(s, cmd, pass, 0, lit);
                fx_over = 1;
                polygons_bind(s, cmd, pass, snap, vb, lit);
            }
            stood |= kind == GPU_RUNS_DRAW && runs.run.zo > 0.0f;
            if (kind == GPU_RUNS_LEAVES) {
                bd_draw(s, cmd, pass, &snap->backdrop, runs.pass, w, h, cdepth, 0);
                polygons_bind(s, cmd, pass, snap, vb, lit);
            } else {
                draw_run(s, cmd, pass, snap, &runs.run, runs.first, runs.verts, &u, how, &su, &cells);
            }
        }
        gpu_slow("3D pass: the game's polygons", &t_slow_v);
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        if (backdrop && snap->backdrop.n_poke > 0) {
            bd_draw(s, cmd, pass, &snap->backdrop, BD_FRONT, w, h, cdepth, lit);
            if (!fx_under) {
                fx_draw(s, cmd, pass, 1, lit);
            }
            if (!fx_over) {
                fx_draw(s, cmd, pass, 0, lit);
            }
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

static int sg3d_fb0_cached(const SdlGpu *s, const G3dSnapshot *snap, int w, int h)
{
    return s->have3d && s->fb0_valid && snap != NULL && snap->serial != 0u
        && s->fb0_serial == snap->serial && s->fb0_w == w && s->fb0_h == h
        && s->fb0_edge == s->edge_mode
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
            sg_blit(s, cmd, &bi);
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
    cmd = sg_cmd(s);

    gpu_slow("3D command buffer acquired (a wait for the GPU)", &t_acq);
    if (cmd == NULL) {
        return SG_FAIL();
    }
    {
        unsigned long long t_slow = bw_clock_ns();

        rc = sg3d_render(s, cmd, 0, snap, w, h);
        gpu_slow("3D render (sg3d_render3d)", &t_slow);
        sg_submit(s, cmd);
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
    cmd = sg_cmd(s);
    if (s->down == NULL || cmd == NULL || start_read(s, cmd, &s->fb[0], w, h) != 0) {
        if (cmd != NULL) SDL_CancelGPUCommandBuffer(cmd);
        if (s->down != NULL) SDL_ReleaseGPUTransferBuffer(s->dev, s->down);
        s->down = keep;
        return SG_FAIL();
    }
    s->down_fence = sg_submit_fence(s, cmd);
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
    cmd = sg_cmd(s);
    if (cmd == NULL || sg3d_render(s, cmd, 1, snap, 256, 192) != 0 ||
        start_read(s, cmd, &s->fb[1], 256, 192) != 0) {
        if (cmd != NULL) sg_submit(s, cmd);
        s->read_valid = 0;
        return SG_FAIL();
    }
    s->down_fence = sg_submit_fence(s, cmd);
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
/* A frame that is not the game's (engine/g3d/picture.h)               */
/* ------------------------------------------------------------------ */

#define PIC_NS 4000000u                 /* a frame's share of a map's upload: 4 ms */

/* Its own target, read buffer and set of the polygons' textures: those of the game's frames stay as they are. */
static struct {
    unsigned serial;
    int begun, drawn;
    SgFb fb;
    SDL_GPUTransferBuffer *down;
    Uint32 down_size;
    SDL_GPUFence *fence;
    SDL_GPUTexture **gtex;
    unsigned *gtex_key;
    int *gtex_w, *gtex_h;
    unsigned n_gtex, cap_gtex;
} g_pic;

#define PIC_SWAP(type, field) do { type const was_ = s->field; s->field = g_pic.field; g_pic.field = was_; } while (0)
static void pic_textures(SdlGpu *s)
{
    PIC_SWAP(SDL_GPUTexture **, gtex);
    PIC_SWAP(unsigned *, gtex_key);
    PIC_SWAP(int *, gtex_w);
    PIC_SWAP(int *, gtex_h);
    PIC_SWAP(unsigned, n_gtex);
    PIC_SWAP(unsigned, cap_gtex);
}

static void pic_wait(SdlGpu *s)
{
    if (g_pic.fence != NULL) {
        SDL_WaitForGPUFences(s->dev, true, &g_pic.fence, 1);
        SDL_ReleaseGPUFence(s->dev, g_pic.fence);
        g_pic.fence = NULL;
    }
}

/* The map a part at a time, then the frame and its download. */
static int pic_draw(SdlGpu *s, const G3dSnapshot *snap, int w, int h)
{
    const BmapScene *sc = snap->backdrop.valid ? (const BmapScene *)snap->backdrop.scene : NULL;
    SgBd *b = bd_of(s);
    SDL_GPUCommandBuffer *cmd;
    SDL_GPUCopyPass *cp;
    SDL_GPUTextureRegion from;
    SDL_GPUTextureTransferInfo to;
    const unsigned serial = s->tex_serial;
    const int valid = s->tex_serial_valid;
    int rc;

    if (b == NULL) {
        return SG_FAIL();
    }
    if (g_pic.down == NULL || g_pic.down_size != (Uint32)(w * h * 4)) {
        SDL_GPUTransferBufferCreateInfo ti;

        if (g_pic.down != NULL) {
            SDL_ReleaseGPUTransferBuffer(s->dev, g_pic.down);
        }
        memset(&ti, 0, sizeof ti);
        ti.usage = SDL_GPU_TRANSFERBUFFERUSAGE_DOWNLOAD;
        ti.size = (Uint32)(w * h * 4);
        g_pic.down = SDL_CreateGPUTransferBuffer(s->dev, &ti);
        g_pic.down_size = ti.size;
        if (g_pic.down == NULL) {
            return SG_FAIL();
        }
    }
    cmd = sg_cmd(s);
    if (cmd == NULL) {
        return SG_FAIL();
    }
    if (sc != NULL && (b->scene != sc || b->gen != snap->backdrop.scene_gen)) {
        cp = SDL_BeginGPUCopyPass(cmd);
        (void)bd_upload(s, b, cp, sc, snap->backdrop.scene_gen, PIC_NS);
        SDL_EndGPUCopyPass(cp);
        sg_submit(s, cmd);
        return 1;                       /* (it is drawn in a frame of its own) */
    }
    s->tex_serial_valid = 0;
    pic_textures(s);
    rc = render_into(s, cmd, &g_pic.fb, snap, w, h);
    pic_textures(s);
    s->tex_serial = serial;
    s->tex_serial_valid = valid;
    if (rc != 0) {
        sg_submit(s, cmd);
        return -1;
    }
    cp = SDL_BeginGPUCopyPass(cmd);
    memset(&from, 0, sizeof from);
    memset(&to, 0, sizeof to);
    from.texture = g_pic.fb.color;
    from.w = (Uint32)w;
    from.h = (Uint32)h;
    from.d = 1;
    to.transfer_buffer = g_pic.down;
    to.pixels_per_row = (Uint32)w;
    to.rows_per_layer = (Uint32)h;
    SDL_DownloadFromGPUTexture(cp, &from, &to);
    SDL_EndGPUCopyPass(cp);
    g_pic.fence = sg_submit_fence(s, cmd);
    g_pic.drawn = g_pic.fence != NULL;
    return g_pic.fence != NULL ? 1 : SG_FAIL();
}

int sg3d_picture3d(SdlGpu *s, const G3dSnapshot *snap, int w, int h, unsigned char *out)
{
    const unsigned char *raw;

    if (!s->have3d) {
        return -1;
    }
    g_pic.begun = 1;
    if (g_pic.serial != snap->serial) {
        pic_wait(s);
        g_pic.serial = snap->serial;
        g_pic.drawn = 0;
    }
    if (!g_pic.drawn) {
        return pic_draw(s, snap, w, h);
    }
    if (!SDL_QueryGPUFence(s->dev, g_pic.fence)) {
        return 1;
    }
    pic_wait(s);
    g_pic.serial = 0;
    raw = (const unsigned char *)SDL_MapGPUTransferBuffer(s->dev, g_pic.down, false);
    if (raw == NULL) {
        return SG_FAIL();
    }
    gpu_unpremultiply(raw, out, w, h, 0);
    SDL_UnmapGPUTransferBuffer(s->dev, g_pic.down);
    return 0;
}

void sg3d_picture_end(SdlGpu *s)
{
    SgBd *b = (SgBd *)s->bdrop;
    unsigned i;

    if (!g_pic.begun) {
        return;
    }
    pic_wait(s);
    if (b != NULL) {
        bd_free_scene(s, b, 0);
        b->gen = 0;
        buf_free(s, &b->vbuf);
        buf_free(s, &b->ibuf);
    }
    fb_free(s, &g_pic.fb);
    if (g_pic.down != NULL) {
        SDL_ReleaseGPUTransferBuffer(s->dev, g_pic.down);
    }
    for (i = 0; i < g_pic.n_gtex; i++) {
        if (g_pic.gtex[i] != NULL) SDL_ReleaseGPUTexture(s->dev, g_pic.gtex[i]);
    }
    free(g_pic.gtex);
    free(g_pic.gtex_key);
    free(g_pic.gtex_w);
    free(g_pic.gtex_h);
    memset(&g_pic, 0, sizeof g_pic);
}

/* ------------------------------------------------------------------ */
/* Set-up                                                              */
/* ------------------------------------------------------------------ */

/* What the light and the sunk sprites need.  What cannot be made is left out, and told so (tell_features): a frame without
 * shadows is still the GPU's. */
static void sun_init(SdlGpu *s)
{
    SgSun *l = (SgSun *)calloc(1, sizeof *l);

    s->sun = l;
    if (l == NULL) {
        return;
    }
    if (s->fs_disc != NULL && s->vs_bd != NULL) {
        s->p_disc = make_bd_with(s, PK_BD | PKB_BLEND, s->fs_disc);
    }
    s->p_fx = make_fx(s);
    if (s->p_fx != NULL) {
        l->fx = (float *)malloc(GPU_SUNK_FLOATS * sizeof(float));
    }
    s->p_sunmap = make_caster(s, 1);
    s->p_sun = make_caster(s, 0);
    if (s->p_sun != NULL && s->vs_g3d_sun != NULL && s->fs_g3d_sun != NULL) {
        l->depth = sun_target(s, 1, 1);
        l->map = l->depth != NULL ? sun_target(s, 1, 0) : NULL;
    }
    if (l->map == NULL) {
        fprintf(stderr, "eidos: no outdoor shadows on this GPU: %s\n", SDL_GetError());
    }
}

static void sun_free(SdlGpu *s)
{
    SgSun *l = s->sun;
    unsigned i;

    if (l == NULL) {
        return;
    }
    sun_drop(s, &l->map);
    sun_drop(s, &l->depth);
    sun_drop(s, &l->wide);
    sun_drop(s, &l->near_);
    sun_drop(s, &l->far_);
    sun_drop(s, &l->own);
    for (i = 0; i < GPU_SUNK_PICS; i++) {
        sun_drop(s, &l->pic[i]);
    }
    buf_free(s, &l->cast);
    buf_free(s, &l->recv);
    buf_free(s, &l->fxbuf);
    sun_frame_free(&l->frame);
    free(l->fx);
    free(l);
    s->sun = NULL;
}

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
    s->vs_edge = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, edge_vs, EDGE_VS);
    s->fs_edge = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, edge_fs, EDGE_FS);
    s->fs_fog = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, fog_fs, FOG_FS);
    s->vs_bd = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, backdrop_vs, BACKDROP_VS);
    s->fs_bd = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, backdrop_fs, BACKDROP_FS);
    s->fs_dclear = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, depthclear_fs, DEPTHCLEAR_FS);
    if (s->vs_g3d == NULL || s->fs_g3d == NULL) {
        return SG_FAIL();
    }
    s->vs_g3d_sun = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, g3d_sun_vs, G3D_SUN_VS);
    s->fs_g3d_sun = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_sun_fs, G3D_SUN_FS);
    s->fs_g3d_sun_own = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_sun_own_fs, G3D_SUN_OWN_FS);
    s->fs_g3d_sunk = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_sunk_fs, G3D_SUNK_FS);
    s->fs_g3d_sunk_sun = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, g3d_sunk_sun_fs, G3D_SUNK_SUN_FS);
    s->fs_bd_lit = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, backdrop_lit_fs, BACKDROP_LIT_FS);
    s->fs_disc = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, disc_fs, DISC_FS);
    s->vs_sun = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, sun_vs, SUN_VS);
    s->fs_sun = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, sun_fs, SUN_FS);
    s->vs_sunmap = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, sun_map_vs, SUN_MAP_VS);
    s->fs_sunmap = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, sun_map_fs, SUN_MAP_FS);
    s->vs_fx = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_VERTEX, sunk_fx_vs, SUNK_FX_VS);
    s->fs_fx = SG_SHADER(s->dev, SDL_GPU_SHADERSTAGE_FRAGMENT, sunk_fx_fs, SUNK_FX_FS);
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
         * depth or its own) and the battle map's 24 (cull, see-through, stencil, no colour),
         * and the same again with the light and with sunk sprites. */
        Uint32 k;

        sun_init(s);
        for (k = 1u; k < 0x40u; k++) {
            if ((k & PKG_SUNK) ? !(k & PKG_OWN) && s->fs_g3d_sunk != NULL : 1) {
                if (!(k & PKG_SUN) || (s->sun != NULL && s->sun->map != NULL)) {
                    (void)pipe_get(s, PK_GAME | k);
                }
            }
        }
        for (k = 0u; s->vs_bd != NULL && s->fs_bd != NULL && k < 0x80u; k++) {
            /* (without colour there is no light, and a draw that writes no depth is a solid part's) */
            if ((k & PKB_CULL) != 3u && !((k & PKB_SUN) && (k & PKB_NOCOL)) && !((k & PKB_FLAT) && (k & (PKB_BLEND | PKB_STEN | PKB_NOCOL)))
                && (!(k & PKB_SUN) || (s->fs_bd_lit != NULL && s->sun != NULL && s->sun->map != NULL))) {
                (void)pipe_get(s, PK_BD | k);
            }
        }
    }
    if (g_dummy == NULL) {
        g_dummy = sg_texture(s, SG_RGBA, 1, 1, 1, 0);
    }
    s->have3d = 1;
    tell_features(s);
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
    sg3d_picture_end(s);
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
    if (s->vs_edge != NULL) SDL_ReleaseGPUShader(s->dev, s->vs_edge);
    if (s->fs_edge != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_edge);
    if (s->fs_fog != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_fog);
    if (s->vs_bd != NULL) SDL_ReleaseGPUShader(s->dev, s->vs_bd);
    if (s->fs_bd != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_bd);
    if (s->fs_dclear != NULL) SDL_ReleaseGPUShader(s->dev, s->fs_dclear);
    {
        SDL_GPUShader *const sh[] = { s->vs_g3d_sun, s->fs_g3d_sun, s->fs_g3d_sun_own, s->fs_g3d_sunk, s->fs_g3d_sunk_sun,
                                      s->fs_bd_lit, s->fs_disc, s->vs_sun, s->fs_sun, s->vs_sunmap, s->fs_sunmap, s->vs_fx,
                                      s->fs_fx };
        SDL_GPUGraphicsPipeline *const pi[] = { s->p_sun, s->p_sunmap, s->p_disc, s->p_fx };

        for (k = 0; k < sizeof sh / sizeof *sh; k++) {
            if (sh[k] != NULL) SDL_ReleaseGPUShader(s->dev, sh[k]);
        }
        for (k = 0; k < sizeof pi / sizeof *pi; k++) {
            if (pi[k] != NULL) SDL_ReleaseGPUGraphicsPipeline(s->dev, pi[k]);
        }
    }
    sun_free(s);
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
