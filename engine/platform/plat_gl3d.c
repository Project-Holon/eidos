/*
 * engine/platform/plat_gl3d.c -- the DS 3D engine on the GPU.
 *
 * Draws a G3dSnapshot (engine/g3d/hw3d.h) into a framebuffer at any size,
 * following engine/g3d/raster.c rule for rule: clip-space vertices (the GPU
 * clips and divides), perspective-correct vertex colour and texture
 * coordinates, nearest texel fetch with the repeat, flip and clamp modes,
 * modulate / decal / toon / highlight shading on 6-bit colour and 5-bit alpha,
 * the alpha test, the z or w depth buffer, front / back culling on the
 * projected winding.  The result is premultiplied RGBA (a translucent pixel
 * over the clear plane keeps its own alpha, as the 2D engine expects).
 *
 * Edge marking is a second pass: the draw writes each opaque pixel's
 * polygon ID beside its colour, and the pass outlines every opaque pixel
 * that is nearer than a neighbour of another ID, in the EDGE_COLOR entry of
 * its ID, as engine/g3d/raster.c g3d_target_edge_mark does, at any
 * resolution:
 *
 *   - where: a pixel is in the outline when the first pixel of another ID
 *     in one of the four directions is at most one DS pixel away (the
 *     scale, in framebuffer pixels), so the outline is one DS pixel wide
 *     and follows the polygon's own edge at the higher resolution.  The
 *     nearest such boundary decides alone: asked in all four directions, a
 *     pixel beside a stair step of the boundary got different answers and
 *     dashed a one-pixel black line along the edge.  A shape narrower than
 *     one DS pixel across (other IDs on both sides within the scale) is
 *     left unmarked: the DS hits such a sliver with a pixel here and there,
 *     and filled whole it became a long thin black spike;
 *   - whether: that boundary is an edge when the hardware's test passes
 *     for two points one DS pixel apart across it, half a DS pixel inside
 *     and half a DS pixel outside, as the DS compares the centres of two
 *     neighbouring pixels.
 *
 * The two points are placed from the boundary, not from a fixed grid, so
 * the answer moves with the object.  Tested per framebuffer pixel, one DS
 * pixel away, the outline left a gap under an object standing on the floor
 * and drew a thin line below it; tested at the nearest framebuffer
 * boundary, it drew a comb of thin lines where two surfaces meet at nearly
 * the same depth; tested at the centres of a screen-fixed grid of DS
 * pixels, its dashes flickered as the scene moved under that grid.
 *
 * Not done on the GPU (the snapshot says so in `unsupported` and the caller
 * shows the CPU frame instead): fog, the rear-plane bitmap, shadow polygons.
 * Anti-aliasing is the resolution itself.
 */

#include <math.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_gl_int.h"
#ifdef far
#undef far /* the windows headers define it; BmapDraw has a member of that name */
#endif
#include "bmap.h"
#include "bmap_mips.h"
#include "plat_thread.h"
#include "bmap_place.h"
#include "g3d.h"
#include "hw3d.h"
#include "settings.h"
#include "plat_g3d.h"
#include "plat_sun.h"
#include "plat_esr.h"
#include "prof.h"
#include "../world/sunk/sunk.h"
#if defined(__vita__)
/* The Vita's GPU (OpenGL ES 2.0's class through vitaGL): the draw's two
 * shaders in a form it compiles, one colour target, no polygon ID target and
 * so no edge-marking or fog pass, no multisampling.  The blocks marked
 * __vita__ below are where the calls differ. */
#include "plat_gl3d_es2.h"

void glGenerateMipmap(GLenum target);   /* (vitaGL's, called directly: backdrop_mips) */
static int fbo_resize(EidosGl *g, GlFb *f, int w, int h);
#endif
#include "plat_gl3d_bd_es2.h"   /* (the battle backdrop's programs for that class: the Vita's, and a test switch's) */

/* Position (4), texture coordinates (2), colour (3), then the range of
 * texture coordinates the vertex's polygon covers (4: least s, t, most s, t).
 * With several samples a pixel (msaa_target) an edge pixel whose centre is
 * outside the polygon is shaded too, with coordinates carried on past the
 * polygon's own: a character showed a row of the frame above it in its
 * texture (its feet) as a thin line over its head.  The fragment shader
 * keeps the lookup inside the range.  A frame that does not multisample has
 * no such pixels, and its vertices have no range (g_vf, vao3n, u_range).
 * The Vita's programs never have one. */
#if defined(__vita__)
#define FLOATS_PER_VERTEX 9u
#else
#define FLOATS_PER_VERTEX 13u
#endif
#define FLOATS_NO_RANGE 9u

static unsigned g_vf = FLOATS_PER_VERTEX;   /* the floats a vertex has in this frame */

static const char *k_vs3 =
    "#version 330 core\n"
    "layout(location = 0) in vec4 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "layout(location = 2) in vec3 a_rgb;\n"
    "layout(location = 3) in vec4 a_rng;\n"
    "out vec2 v_st;\n"
    "out vec3 v_rgb;\n"
    "flat out vec4 v_rng;\n"
    "#ifdef SUN\n"
    "layout(location = 4) in vec4 a_sun;\n"
    "layout(location = 5) in vec2 a_map;\n"
    "out vec4 v_sun;\n"
    "out vec2 v_map;\n"
    "#endif\n"
    "void main() {\n"
    "#ifdef SUN\n"
    "    v_sun = a_sun;\n"
    "    v_map = a_map;\n"
    "#endif\n"
    "    v_st = a_st;\n"
    "    v_rgb = a_rgb;\n"
    "    v_rng = a_rng;\n"
    "    gl_Position = a_pos;\n"
    "}\n";

/*
 * The shadows of the sun or the moon (plat_sun.h), in the programs of the frames that have them: the game's polygons
 * (k_fs3) and a battle's map (k_fsb) look a place up by this same text.  A place is looked up in the light's depth
 * picture with others around it.  How far off is what shades it says how wide the edge is and how faint the shadow:
 * whole and clear at the foot of its caster, soft and lighter far from it.  On level ground each place is a small square
 * of the map (u_edge.w), so the edge has the grain of the map's own pictures and stands still when the camera moves.
 *
 * What it needs: v_sun (u, v, depth, and the marks of plat_sun.h's recv), v_map (the place on the map), SUN_AT (the
 * depth picture), s_unit (a unit in u, v and depth; v's
 * slope of level ground), s_mapx and s_mapz (a step along the map's x and z in u, v, depth), u_edge (the least half
 * width, how much wider a unit off, the most; the square), u_faint and u_lit.
 */
#define SUN_LOOK \
    /* how much it can be shaded, and its marks: 2 level, 4 a tree's foot, 8 a battle's sprite */ \
    "float sun_w() { return v_sun.w - 2.0 * floor((v_sun.w + 0.5) / 2.0); }\n" \
    "bool sun_mark(int m) { return (int(v_sun.w + 0.5) & m) != 0; }\n" \
    /* what is over the place `at` that many units aside, in units along the light (below 0: nothing) */ \
    "float sun_over(vec3 at, vec2 d, float slope) {\n" \
    "    return (at.z - SUN_AT(at.xy + d * s_unit.xy)) / s_unit.z + d.y * slope;\n" \
    "}\n" \
    /* the middle of the place's square, the light's slope over it and the widest edge there */ \
    "vec3 sun_square(out float slope, out float most) {\n" \
    "    vec3 at = v_sun.xyz;\n" \
    "    slope = 0.0;\n" \
    "    most = min(u_edge.z, 1.2);\n" \
    "    if (sun_mark(2)) {\n" \
    "        slope = sqrt(1.0 - s_unit.w * s_unit.w) / s_unit.w;\n" \
    "        most = u_edge.z;\n" \
    "        if (SUN_SQUARES && u_edge.w > 0.0) {\n" \
    "            vec2 d = (floor(v_map / u_edge.w) + 0.5) * u_edge.w - v_map;\n" \
    "            at += s_mapx * d.x + s_mapz * d.y;\n" \
    "        }\n" \
    "    }\n" \
    "    return at;\n" \
    "}\n" \
    /* how much of a whole shadow falls there */ \
    "float sun_shadow(vec3 at, float slope, float most) {\n" \
    "    if (most <= 0.0) {\n" \
    "        float h = sun_over(at, vec2(0.0), slope);\n" \
    "        return h > 0.0 ? mix(1.0, u_faint.x, clamp(h / u_faint.y, 0.0, 1.0)) : 0.0;\n" \
    "    }\n" \
    "    float n = 0.0, off = 0.0;\n" \
    "    for (int i = 0; i < 9; i++) {\n" \
    "        float h = sun_over(at, vec2(float(i % 3) - 1.0, float(i / 3) - 1.0) * most, slope);\n" \
    "        if (h > 0.0) { n += 1.0; off += h; }\n" \
    "    }\n" \
    "    if (n <= 0.0) { return 0.0; }\n" \
    "    off /= n;\n" \
    "    float fade = mix(1.0, u_faint.x, clamp(off / u_faint.y, 0.0, 1.0));\n" \
    "    if (n >= 8.9) { return fade; }\n" \
    "    float wide = min(u_edge.x + u_edge.y * off, most);\n" \
    "    float dark = 0.0;\n" \
    "    for (int i = 0; i < 9; i++) {\n" \
    "        float h = sun_over(at, (vec2(float(i % 3), float(i / 3)) - 1.0) * wide, slope);\n" \
    "        dark += h > 0.0 ? (1.0 / 9.0) : 0.0;\n" \
    "    }\n" \
    "    return dark * fade;\n" \
    "}\n" \
    /* ... on the ground about a battle sprite's feet, half a tile each way: 3x3 over +-8 units (64% fewer fetches than 5x5) */ \
    "float sun_stood() {\n" \
    "    float n = 0.0, off = 0.0;\n" \
    "    for (int i = 0; i < 9; i++) {\n" \
    "        float h = sun_over(v_sun.xyz + s_mapx * (float(i % 3) - 1.0) * 8.0 + s_mapz * (float(i / 3) - 1.0) * 8.0, vec2(0.0), 0.0);\n" \
    "        if (h > 0.0) { n += 1.0; off += h; }\n" \
    "    }\n" \
    "    return n * (1.0 / 9.0) * mix(1.0, u_faint.x, clamp(off / max(n, 1.0) / u_faint.y, 0.0, 1.0));\n" \
    "}\n" \
    "float sun_dark() {\n" \
    "    vec2 e = min(v_sun.xy, 1.0 - v_sun.xy);\n" \
    "    float in_view = clamp(min(e.x, e.y) * 20.0, 0.0, 1.0);\n" \
    "    if (sun_w() <= 0.0 || in_view <= 0.0) { return 0.0; }\n" \
    "    if (sun_mark(8)) { return sun_stood() * in_view * sun_w(); }\n" \
    "    float slope, most;\n" \
    "    vec3 at = sun_square(slope, most);\n" \
    "    return sun_shadow(at, slope, most) * in_view * sun_w();\n" \
    "}\n"

static const char *k_fs3 =
    "#version 330 core\n"
    "in vec2 v_st;\n"
    "in vec3 v_rgb;\n"
    "flat in vec4 v_rng;\n"
    "uniform int u_range;\n"
    "layout(location = 0) out vec4 o;\n"
    "layout(location = 1) out uint o_id;\n"
    "uniform int u_id;\n"
    "uniform int u_mode;\n"          /* 0 modulate, 1 decal, 2 toon/highlight */
    "uniform int u_alpha5;\n"
    "uniform int u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform ivec2 u_texsize;\n"
    "uniform ivec4 u_wrap;\n"        /* repeat s, repeat t, flip s, flip t */
    "uniform int u_alpharef;\n"
    "uniform int u_toon;\n"
    "uniform int u_highlight;\n"
    "uniform vec3 u_toontab[32];\n"
    "uniform int u_front;\n"
    "uniform int u_back;\n"
    "uniform int u_wbuf;\n"
    "uniform int u_pass;\n"
    "uniform float u_zover;\n"
    "uniform float u_zref;\n"
    "uniform vec4 u_sfog;\n"
    "#ifdef SUNK\n"
    /* a sprite under the surface it stands on (sunk.h): the surface's place on the screen and a texel's size there; then
     * its middle and half width, how much lower the line is before it than beside it (texels), what is left of it under
     * there; then the waves' height and time */
    "uniform vec4 u_sunk;\n"
    "uniform vec4 u_sunk2;\n"
    "uniform vec2 u_sunk3;\n"
    "uniform vec4 u_sunk4[4];\n"         /* (sunk.h, loose) */
    "uniform vec4 u_foot[2 * 6];\n"      /* (sunk.h, foot: the lines of the feet in shallow water, u_sunk5 of them) */
    "uniform int u_sunk5;\n"             /* (-1: one line) */
    "uniform vec4 u_deep[32];\n"       /* (sunk.h, deep: how far forward the parts of its sheet lie, four cells of six bits a number) */
    "uniform float u_slope;\n"          /* (0: not known) */
    "uniform vec3 u_cast;\n"            /* (the game's own shadow of a sunk sprite: its line on the screen, nothing before it) */
    /* level water of a move (Surf's) and the sunk sprites it stands higher than, sunk_over: each one's place, texel and
     * depth, its middle, half width, arc and how far its line is up, its waves; how much deeper a level surface is a
     * pixel higher */
    "uniform vec4 u_over[3 * 8];\n"
    "uniform float u_deeper[8];\n"
    "uniform vec4 u_overedge[4 * 8];\n"    /* (sunk.h, edge: two columns of its picture a value, 40 more, four of six bits a number; 63: none) */
    "#endif\n"
    /* a texture read from the display capture (G3dSnapTex.cap): its texels
     * come from the wide picture of the field (eidos_gl_wide_take), where a
     * texel past the capture's edges is the window's side */
    "uniform int u_cap;\n"
    "uniform sampler2D u_captex;\n"
    "uniform vec2 u_capoff;\n"
    "uniform vec4 u_capmap;\n"
    "uniform float u_capsx;\n"
    "#ifdef ESR\n"
    "uniform int u_esr_on;\n"
    "uniform sampler2D u_esr_alb;\n"
    "uniform sampler2D u_esr_nrm;\n"
    "uniform sampler2D u_esr_spill;\n"
    "uniform vec3 u_esr_lcal;\n"
    "uniform vec3 u_esr_ldyn;\n"
    "uniform vec4 u_esr_params;\n"    /* w_match, ao_weight, dir_light_str, bloom_gain */
    "uniform vec3 u_esr_light;\n"
    "uniform vec3 u_esr_shadow;\n"
    "uniform vec3 u_esr_deep;\n"
    "uniform vec4 u_esr_rim;\n"       /* rgb, rim_str */
    "uniform vec3 u_esr_key;\n"
    "#endif\n"
    "#ifdef SUN\n"
    "in vec4 v_sun;\n"
    "in vec2 v_map;\n"
    "uniform highp sampler2D u_sunmap;\n"
    "uniform vec4 u_shade;\n"
    "uniform vec4 u_lit;\n"
    "uniform vec4 u_unit;\n"             /* a unit in u, v and depth; v's slope of level ground */
    "uniform vec4 u_edge;\n"             /* the least half width, how much wider a unit off, the most; the square */
    "uniform vec3 u_mapx;\n"             /* a step along the map's x and z in u, v, depth */
    "uniform vec3 u_mapz;\n"
    "uniform float u_painted;\n"
    "uniform vec2 u_faint;\n"
    "#define s_unit u_unit\n"
    "#define s_mapx u_mapx\n"
    "#define s_mapz u_mapz\n"
    "#define SUN_AT(q) textureLod(u_sunmap, q, 0.0).r\n"
    "#define SUN_SQUARES true\n"
    SUN_LOOK
    "#endif\n"
    "int wrapc(int v, int size, int rep, int flip) {\n"
    "    if (size <= 0) { return 0; }\n"
    "    if (rep == 0) { return clamp(v, 0, size - 1); }\n"
    "    if (flip != 0) {\n"
    "        int k = v & (size * 2 - 1);\n"
    "        if (k >= size) { k = size * 2 - 1 - k; }\n"
    "        return k;\n"
    "    }\n"
    "    return v & (size - 1);\n"
    "}\n"
    "int mod6(int a8, int b8) {\n"
    "    int a6 = a8 >> 2;\n"
    "    int b6 = b8 >> 2;\n"
    "    int r = ((a6 + 1) * (b6 + 1) - 1) >> 6;\n"
    "    r = min(r, 63);\n"
    "    return r * 255 / 63;\n"
    "}\n"
    "int mod5(int a, int b) {\n"
    "    int r = ((a + 1) * (b + 1) - 1) >> 5;\n"
    "    return min(r, 31);\n"
    "}\n"
    "#ifdef SUNK\n"
    /* A move's own level water (Surf's stands higher than the ground) would end a sunk sprite in a straight line.  What a
     * sprite shows over its own line stays whole: there the water lies just behind it, still before the ground. */
    "float over_sunk(vec2 zg) {\n"
    "    for (int i = 0; i < 8; i++) {\n"
    "        vec4 a = u_over[3 * i], b = u_over[3 * i + 1], w = u_over[3 * i + 2];\n"
    "        if (a.z <= 0.0 || gl_FragCoord.z > a.w + 0.7 * a.z * u_deeper[i] || zg.y < 0.5 * u_deeper[i] || abs(zg.x) > 0.3 * zg.y) { continue; }\n"
    "        vec2 d = floor((gl_FragCoord.xy - a.xy) / a.z) + 0.5;\n"
    "        float c = w.z > 0.0 ? d.x : 2.0 * floor(d.x * 0.5) + 1.0, x = (c - b.x) / max(b.y, 1.0);\n"
    "        float line = b.z * (min(x * x, 1.0) - 1.0) + b.w + w.x * (sin(c * 0.55 + w.y * 0.05) + sin(c * 0.21 - w.y * 0.031)) * 0.5;\n"
    "        int k = int(floor(d.x * 0.5)) + 32;\n"
    "        if (k >= 0 && k < 64) {\n"
    "            int e = int(dot(u_overedge[4 * i + (k >> 4)], vec4(equal(ivec4((k >> 2) & 3), ivec4(0, 1, 2, 3))))) >> (6 * (k & 3)) & 63;\n"
    "            line = e < 63 ? float(e - 40) : line;\n"
    "        }\n"
    "        if (d.y >= floor(line + 0.5) && abs(d.x - b.x) < b.y + 32.0) {\n"
    "            return a.w - u_deeper[i] * (max(a.y + 1.5 * a.z - gl_FragCoord.y, 0.0) - 0.7 * a.z);\n"
    "        }\n"
    "    }\n"
    "    return gl_FragCoord.z;\n"
    "}\n"
    "#endif\n"
    "void main() {\n"
    "#ifdef ESR\n"
    "    vec2 esr_dsdx = dFdx(v_st);\n"
    "    vec2 esr_dsdy = dFdy(v_st);\n"
    "#endif\n"
    "#ifdef SUNK\n"
    "    float own_z = u_zover > 0.0 ? 0.0 : over_sunk(vec2(dFdx(gl_FragCoord.z), dFdy(gl_FragCoord.z)));\n"
    /* from this pixel to the middle of its texel, on the screen (before any discard: a derivative is undefined after one):
     * snow and sand take whole texels of a turned picture, or a corner of a sunk one would show over the line */
    "    vec2 sunk_mid = vec2(0.0);\n"
    "    if (u_sunk.z > 0.0 && u_sunk2.w <= 0.0) {\n"
    "        vec2 e = (floor(v_st / 16.0) + 0.5) * 16.0 - v_st, sx = dFdx(v_st), sy = dFdy(v_st);\n"
    "        float det = sx.x * sy.y - sy.x * sx.y;\n"
    "        if (abs(det) > 1e-6) { sunk_mid = vec2(e.x * sy.y - e.y * sy.x, e.y * sx.x - e.x * sx.y) / det; }\n"
    "    }\n"
    "#endif\n"
    "    if (gl_FrontFacing) { if (u_front == 0) { discard; } }\n"
    "    else { if (u_back == 0) { discard; } }\n"
    "    ivec3 c = clamp(ivec3(floor(v_rgb + 0.001)), ivec3(0), ivec3(255));\n"
    "    ivec3 hl = ivec3(0);\n"
    "    if (u_toon == 1) {\n"
    "        ivec3 e = ivec3(u_toontab[c.r >> 3] + 0.5);\n"
    "        if (u_highlight == 1) { hl = e; c.g = c.r; c.b = c.r; }\n"
    "        else { c = e; }\n"
    "    }\n"
    "    int a5 = u_alpha5;\n"
    "    ivec3 col = c;\n"
    "#ifdef SUNK\n"
    "    float dip = 0.0;\n"              /* how much lower the surface meets this texel */
    "#endif\n"
    "    if (u_tex == 1) {\n"
    "        /* (the polygon's own range: its most s and t are its far edge, where the next texel starts) */\n"
    "        vec2 st = u_range == 1 ? clamp(v_st, v_rng.xy, max(v_rng.xy, v_rng.zw - 0.01)) : v_st;\n"
    "        ivec4 tc;\n"
    "        if (u_cap == 1) {\n"
    "            vec2 p = v_st / 16.0 + u_capoff;\n"
    "            p.x = 128.0 + (p.x - 128.0) * u_capsx;\n"
    "            tc = ivec4(texture(u_captex, u_capmap.xy + p * u_capmap.zw) * 255.0 + 0.5);\n"
    "            tc.a = 255;\n"
    "        } else {\n"
    "            int x = wrapc(int(floor(st.x / 16.0)), u_texsize.x, u_wrap.x, u_wrap.z);\n"
    "            int y = wrapc(int(floor(st.y / 16.0)), u_texsize.y, u_wrap.y, u_wrap.w);\n"
    "            tc = ivec4(texelFetch(u_texture, ivec2(x, y), 0) * 255.0 + 0.5);\n"
    "#ifdef ESR\n"
    "            if (u_esr_on > 0 && tc.a > 0) {\n"
    "                ivec2 xy = ivec2(x, y);\n"
    "                vec3 e_alb = u_esr_on == 2 ? vec3(tc.rgb) / 255.0 : texelFetch(u_esr_alb, xy, 0).rgb;\n"
    "                vec4 e_nrm = texelFetch(u_esr_nrm, xy, 0);\n"
    "                int mat_id = int(uint(e_nrm.a * 255.0 + 0.5) & 7u);\n"
    "                float nx0 = e_nrm.r * 2.0 - 1.0;\n"
    "                float ny0 = e_nrm.g * 2.0 - 1.0;\n"
    "                float nz = sqrt(max(0.0, 1.0 - nx0 * nx0 - ny0 * ny0));\n"
    "                float det = esr_dsdx.x * esr_dsdy.y - esr_dsdy.x * esr_dsdx.y;\n"
    "                float nx = nx0, ny = ny0;\n"
    "                if (abs(det) > 1e-6) {\n"
    "                    vec2 bx = vec2(esr_dsdy.y, -esr_dsdx.y) / det;\n"
    "                    vec2 by = vec2(esr_dsdy.x, -esr_dsdx.x) / det;\n"
    "                    float lbx = length(bx), lby = length(by);\n"
    "                    if (lbx > 1e-6 && lby > 1e-6) {\n"
    "                        vec2 nr = nx0 * (bx / lbx) + ny0 * (by / lby);\n"
    "                        nx = nr.x; ny = nr.y;\n"
    "                    }\n"
    "                }\n"
    "                float ao = e_nrm.b;\n"
    "                float wm = u_esr_params.x;\n"
    "                float ao_w = u_esr_params.y;\n"
    "                float dir_str = u_esr_params.z;\n"
    "                float bl_gain = u_esr_params.w;\n"
    "                vec3 l_col = u_esr_light;\n"
    "                vec3 s_col = u_esr_shadow;\n"
    "                vec3 ds_col = u_esr_deep;\n"
    "                vec3 out_c = e_alb;\n"
    "                if (mat_id == 6) {\n"
    "                    out_c = e_alb * (0.74 + 0.26 * s_col);\n"
    "                } else if (mat_id == 5) {\n"
    "                    out_c = min(e_alb * 1.05, vec3(1.0));\n"
    "                } else if (mat_id == 4) {\n"
    "                    float lid = 0.91 + 0.09 * smoothstep(-0.25, 0.45, ny);\n"
    "                    out_c = e_alb * lid * (0.80 + 0.20 * l_col);\n"
    "                } else {\n"
    "                    const vec3 LUMA = vec3(0.299, 0.587, 0.114);\n"
    "                    vec3 l_hyb = wm * u_esr_lcal + (1.0 - wm) * u_esr_ldyn;\n"
    "                    vec3 e = normalize(l_hyb);\n"
    "                    bool is_hard = (mat_id == 2 || mat_id == 3);\n"
    "                    float off = mat_id == 2 ? 0.025 : (mat_id == 3 ? 0.010 : 0.0);\n"
    "                    float t_mid = 0.20 + 0.56 * clamp(e.z, 0.15, 0.98) + off;\n"
    "                    float t_deep = max(0.04, t_mid - 0.26);\n"
    "                    float t_catch = min(0.93, t_mid + 0.20);\n"
    "                    float sh = dot(vec3(nx, ny, nz), l_hyb) * ((1.0 - ao_w) + ao_w * ao);\n"
    "                    float luma = dot(e_alb, LUMA);\n"
    "                    float dark_t = 1.0 - smoothstep(0.06, 0.38, luma);\n"
    "                    float hi_w = smoothstep(0.76, 0.96, luma);\n"
    "                    if (sh < t_mid) {\n"
    "                        bool is_deep = (sh < t_deep);\n"
    "                        vec3 base_sc = is_deep ? ds_col : s_col;\n"
    "                        float sc_luma = max(0.001, dot(base_sc, LUMA));\n"
    "                        float warm_y = smoothstep(0.08, 0.35, e_alb.r - e_alb.b) * smoothstep(0.28, 0.65, e_alb.g);\n"
    "                        vec3 s_neu = sc_luma * vec3(1.04, 0.96, 0.92);\n"
    "                        vec3 s_safe = mix(base_sc, s_neu, warm_y * 0.60);\n"
    "                        float s_min = is_deep ? (0.45 + 0.30 * dark_t) : (0.58 + 0.28 * dark_t);\n"
    "                        float sl = max(dot(s_safe, LUMA), 1e-4);\n"
    "                        vec3 s_eff = s_safe * max(1.0, s_min / sl);\n"
    "                        float sat_k = is_deep ? (mat_id == 1 ? 1.04 : (mat_id == 2 ? 1.025 : 1.00))\n"
    "                                              : (mat_id == 1 ? 1.035 : (mat_id == 2 ? 1.02 : 1.00));\n"
    "                        out_c = clamp(vec3(luma) + (e_alb - vec3(luma)) * sat_k, 0.0, 1.0) * s_eff * (1.0 - 0.06 * hi_w);\n"
    "                    } else {\n"
    "                        float l_luma = max(0.001, dot(l_col, LUMA));\n"
    "                        float l_dark_boost = max(1.0, (0.80 + 0.16 * dark_t) / l_luma);\n"
    "                        float l_scale = 1.0 + (l_dark_boost - 1.0) * dark_t * (is_hard ? 0.85 : 0.45);\n"
    "                        vec3 l_col_eff = mix(l_col * l_scale, 0.65 * l_col + 0.35 * vec3(l_luma), hi_w * 0.35);\n"
    "                        out_c = e_alb * l_col_eff * (1.0 - 0.06 * hi_w);\n"
    "                        if (sh >= t_catch) {\n"
    "                            float catch_amt = is_hard ? (0.0285 + 0.021 * dark_t + 0.011 * hi_w) : (0.013 * hi_w);\n"
    "                            out_c += catch_amt * l_col_eff;\n"
    "                        }\n"
    "                    }\n"
    "                    if (dir_str > 0.001) {\n"
    "                        float lxy = length(u_esr_ldyn.xy);\n"
    "                        vec2 ld2 = lxy > 0.08 ? u_esr_ldyn.xy / lxy : u_esr_ldyn.xy;\n"
    "                        float dir_xy = max(0.0, nx * ld2.x + ny * ld2.y);\n"
    "                        float graze = smoothstep(0.03, 0.24, 1.0 - max(0.0, nz));\n"
    "                        float ridge_rim = graze * dir_xy * (is_hard ? 1.30 : (1.05 * sqrt(dir_xy)));\n"
    "                        float rim_mask = smoothstep(0.12, 0.50, ridge_rim * smoothstep(0.38, 0.82, ao));\n"
    "                        float mat_rim = is_hard ? (1.25 + 0.35 * dark_t) : 0.55;\n"
    "                        out_c += u_esr_key * (rim_mask * dir_str * 0.78 * mat_rim) * (0.76 + 0.24 * e_alb);\n"
    "                    }\n"
    "                    float y_cur = dot(out_c, LUMA);\n"
    "                    if (y_cur > 1e-4) {\n"
    "                        float y_min = luma * (0.41 + 0.30 * dark_t);\n"
    "                        float y_max = min(1.0, luma * (1.12 - 0.18 * hi_w) + (is_hard ? 0.05 : 0.02));\n"
    "                        out_c *= clamp(y_cur, y_min, y_max) / y_cur;\n"
    "                    }\n"
    "                }\n"
    "                if (bl_gain > 0.001) {\n"
    "                    vec4 sp = texelFetch(u_esr_spill, xy, 0);\n"
    "                    out_c = clamp(out_c + sp.rgb * (bl_gain * sp.a), 0.0, 1.0);\n"
    "                }\n"
    "                tc.rgb = ivec3(clamp(out_c, 0.0, 1.0) * 255.0 + 0.5);\n"
    "            }\n"
    "#endif\n"
    "#ifdef SUNK\n"
    "            if (u_slope > 0.0 && x < 256 && y < 128) {\n"
    "                int k = (y >> 3) * 32 + (x >> 3), n = (k >> 2) & 3;\n"
    "                vec4 four = u_deep[k >> 4];\n"
    "                int v = (int(n == 0 ? four.x : n == 1 ? four.y : n == 2 ? four.z : four.w) >> (6 * (k & 3))) & 63;\n"
    "                dip = v > 0 ? u_slope * (2.0 * float(v) - 26.0) : 0.0;\n"
    "            }\n"
    "#endif\n"
    "        }\n"
    "        if (u_mode == 1) {\n"
    "            int ta = tc.a >> 3;\n"
    "            col = (tc.rgb * ta + c * (31 - ta)) / 31;\n"
    "        } else {\n"
    "            col = ivec3(mod6(tc.r, c.r), mod6(tc.g, c.g), mod6(tc.b, c.b));\n"
    "            a5 = mod5(tc.a >> 3, u_alpha5);\n"
    "        }\n"
    "    }\n"
    "    col = min(col + hl, ivec3(255));\n"
    "#ifdef SUN\n"
    "    float dark = sun_dark();\n"
    "#ifdef ESR\n"
    "    vec3 sunlit = u_esr_on > 0 ? vec3(1.0) : mix(vec3(1.0), u_lit.rgb, sun_w() * (1.0 - dark));\n"
    "#else\n"
    "    vec3 sunlit = mix(vec3(1.0), u_lit.rgb, sun_w() * (1.0 - dark));\n"
    "#endif\n"
    "    if (sun_mark(4) && a5 < 31) { a5 = int(float(a5) * u_painted + 0.5); }\n"
    "    col = min(ivec3(vec3(col) * sunlit * mix(vec3(1.0), u_shade.rgb, u_shade.a * dark) + 0.5), ivec3(255));\n"
    "#endif\n"
    "    if (u_pass == 1 && a5 < 31) { discard; }\n"
    "    if (u_pass == 2 && a5 >= 31) { discard; }\n"
    "    if (a5 == 0 || a5 <= u_alpharef) { discard; }\n"
    "    float a = float(a5) / 31.0;\n"
    "#ifdef SUNK\n"
    "    if (dot(vec3(gl_FragCoord.xy, 1.0), u_cast) < (u_cast.xy != vec2(0.0) ? max(-dip, 0.0) : 0.0)) { discard; }\n"
    "    float under = 0.0;\n"            /* (below its place it lies on the ground: as near as that is there, no nearer: a leaf before it stays before it) */
    "    if (u_sunk.z > 0.0) {\n"
    "        vec2 d = floor((gl_FragCoord.xy + sunk_mid - u_sunk.xy) / u_sunk.z) + 0.5;\n"
    "        float x = (d.x - u_sunk2.x) / max(u_sunk2.y, 1.0);\n"
    "        float line = u_slope > 0.0 ? -dip : u_sunk2.z * (min(x * x, 1.0) - 1.0);\n"
    "        line += u_sunk3.x * (sin(d.x * 0.55 + u_sunk3.y * 0.05) + sin(d.x * 0.21 - u_sunk3.y * 0.031)) * 0.5;\n"
    "        if (u_sunk2.w <= 0.0) {\n"      /* (snow and sand: sunk.h, sunk_heap) */
    "            float c = 2.0 * floor(d.x * 0.5) + 1.0;\n"
    "            x = (c - u_sunk2.x) / max(u_sunk2.y, 1.0);\n"
    "            line = (u_slope > 0.0 ? -dip : u_sunk2.z * (min(x * x, 1.0) - 1.0)) - u_sunk2.w + u_sunk3.x * (sin(c * 0.55 + u_sunk3.y * 0.05) + sin(c * 0.21 - u_sunk3.y * 0.031)) * 0.5;\n"
    "            for (int i = 0; i < 4; i++) {\n"
    "                if (d.x > u_sunk4[i].x && d.x < u_sunk4[i].y && d.y < u_sunk4[i].z) { discard; }\n"
    "            }\n"
    "            if (d.y < floor(line + 0.5) + 1.0) {\n"
    "                col = (col * 5) / 9;\n"      /* (the row it goes in at lies in its own shade) */
    "            }\n"
    "        }\n"
    "        if (u_sunk5 >= 0) {\n"
    "            line = -1e4;\n"
    "            for (int i = 0; i < u_sunk5; i++) {\n"
    "                vec4 f = u_foot[2 * i], e = u_foot[2 * i + 1];\n"
    "                if (d.x < f.x - 0.5 || d.x > f.y + 0.5) { continue; }\n"
    "                x = (d.x - e.x) / max(e.y, 1.0);\n"
    "                line = max(line, f.z + f.w * (min(x * x, 1.0) - 1.0) + u_sunk3.x * (sin(d.x * 0.55 + u_sunk3.y * 0.05) + sin(d.x * 0.21 - u_sunk3.y * 0.031)) * 0.5);\n"
    "            }\n"
    "        }\n"
    "        if (d.y < floor(line + 0.5)) {\n"
    "            a *= u_sunk2.w;\n"
    "            if (a <= 0.0) { discard; }\n"
    "        }\n"
    "        under = u_sunk.w * max(u_sunk.y + 1.5 * u_sunk.z - gl_FragCoord.y, 0.0);\n"
    "    }\n"
    "#endif\n"
    "    /* (a battle sprite under the map's fog: the fog's colour, and how much of it) */\n"
    "    o = vec4(mix(vec3(col) / 255.0, u_sfog.rgb, u_sfog.a) * a, a);\n"
    "    o_id = uint(u_id);\n"
    "#ifndef OWN_DEPTH_ONLY\n"
    "    /* (a sprite at the depth of its place: its cells keep their own order, each\n"
    "       cell's depth against the sprite's first cell's carried on at a twentieth) */\n"
    "#ifdef SUNK\n"
    "    gl_FragDepth = (u_zover > 0.0) ? clamp(u_zover + (gl_FragCoord.z - u_zref) * 0.05 - under, 0.0, 1.0)\n"
    "                 : (u_wbuf == 1) ? clamp((1.0 / gl_FragCoord.w) / 16777216.0, 0.0, 1.0)\n"
    "                                 : own_z;\n"
    "#else\n"
    "    gl_FragDepth = (u_zover > 0.0) ? clamp(u_zover + (gl_FragCoord.z - u_zref) * 0.05, 0.0, 1.0)\n"
    "                 : (u_wbuf == 1) ? clamp((1.0 / gl_FragCoord.w) / 16777216.0, 0.0, 1.0)\n"
    "                                 : gl_FragCoord.z;\n"
    "#endif\n"
    "#endif\n"
    "}\n";

/* Edge marking, over the frame just drawn (see the file comment).  A pixel
 * off the frame counts as the clear plane: its ID and depth. */
static const char *k_vse =
    "#version 330 core\n"
    "void main() {\n"
    "    vec2 p = vec2((gl_VertexID << 1) & 2, gl_VertexID & 2);\n"
    "    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";

/*
 * The outline variants (EIDOS_EDGE=n at start, for comparing them; the
 * setting picks 0 or 1, eidos_gl_set_edges 2 picks 3):
 *   0  none
 *   1  thin: a pixel touching a farther pixel of another ID, one window
 *      pixel wide (melonDS's rule at its scale 1)
 *   2  thin behind: the farther pixel of the pair, in the nearer one's
 *      colour (DeSmuME's rule)
 *   3  one DS pixel: variant 1's pixels widened by a disc inside their own
 *      polygon, as thick at every angle
 *   4  the first rule: four rays of one DS pixel (the spikes and combs)
 *   5  half a DS pixel: variant 3 at half the width
 *   6  one DS pixel behind: variant 2 widened outward by a disc
 *   7  thin, half strength (melonDS with anti-aliasing on)
 * EIDOS_EDGE_WIDTH=n sets the disc's radius in window pixels instead.
 */
static const char *k_fse =
    "#version 330 core\n"
    "uniform sampler2D u_col;\n"
    "uniform usampler2D u_id;\n"
    "uniform sampler2D u_dep;\n"
    "uniform int u_step;\n"
    "uniform int u_variant;\n"
    "uniform uint u_cid;\n"
    "uniform float u_cdep;\n"
    "uniform vec3 u_edge[8];\n"
    "out vec4 o;\n"
    "ivec2 sz;\n"
    "uint idat(ivec2 q) {\n"
    "    if (q.x >= 0 && q.y >= 0 && q.x < sz.x && q.y < sz.y) {\n"
    "        return texelFetch(u_id, q, 0).r & 0x3Fu;\n"
    "    }\n"
    "    return u_cid;\n"
    "}\n"
    "float ddat(ivec2 q) {\n"
    "    if (q.x >= 0 && q.y >= 0 && q.x < sz.x && q.y < sz.y) {\n"
    "        return texelFetch(u_dep, q, 0).r;\n"
    "    }\n"
    "    return u_cdep;\n"
    "}\n"
    "bool opaque(ivec2 q) {\n"
    "    return q.x >= 0 && q.y >= 0 && q.x < sz.x && q.y < sz.y\n"
    "           && (texelFetch(u_id, q, 0).r & 0x80u) != 0u;\n"
    "}\n"
    "const ivec2 N4[4] = ivec2[4](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1));\n"
    /* q (ID qid) touches a farther pixel of another ID */
    "bool front(ivec2 q, uint qid) {\n"
    "    float qd = ddat(q);\n"
    "    for (int k = 0; k < 4; k++) {\n"
    "        if (idat(q + N4[k]) != qid && qd < ddat(q + N4[k])) { return true; }\n"
    "    }\n"
    "    return false;\n"
    "}\n"
    /* q touches a nearer opaque pixel of another ID: that ID, else 64 */
    "uint behind(ivec2 q) {\n"
    "    uint qid = idat(q);\n"
    "    float qd = ddat(q);\n"
    "    for (int k = 0; k < 4; k++) {\n"
    "        ivec2 n = q + N4[k];\n"
    "        if (opaque(n) && idat(n) != qid && ddat(n) < qd) { return idat(n); }\n"
    "    }\n"
    "    return 64u;\n"
    "}\n"
    "bool near_other(ivec2 p, uint id, int r) {\n"
    "    for (int i = 0; i < 16; i++) {\n"
    "        vec2 d = vec2(cos(0.39269908 * float(i)), sin(0.39269908 * float(i)));\n"
    "        if (idat(p + ivec2(round(d * float(r + 1)))) != id\n"
    "            || idat(p + ivec2(round(d * 0.5 * float(r + 1)))) != id) { return true; }\n"
    "    }\n"
    "    return false;\n"
    "}\n"
    "void mark(uint id, float a) {\n"
    "    o = vec4(mix(o.rgb, u_edge[id >> 3], a), max(o.a, a));\n"
    "}\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    sz = textureSize(u_col, 0);\n"
    "    o = texelFetch(u_col, p, 0);\n"
    "    uint raw = texelFetch(u_id, p, 0).r;\n"
    "    uint id = raw & 0x3Fu;\n"
    "    int r = u_step - 1;\n"
    "    if (u_variant == 2 || u_variant == 6) {\n"
    "        uint f = behind(p);\n"
    "        if (f < 64u) { mark(f, 1.0); return; }\n"
    "        if (u_variant == 2 || r <= 0 || !near_other(p, id, r)) { return; }\n"
    "        for (int dy = -r; dy <= r; dy++) {\n"
    "            for (int dx = -r; dx <= r; dx++) {\n"
    "                ivec2 q = p + ivec2(dx, dy);\n"
    "                if (dx * dx + dy * dy > r * r || idat(q) != id) { continue; }\n"
    "                f = behind(q);\n"
    "                if (f < 64u) { mark(f, 1.0); return; }\n"
    "            }\n"
    "        }\n"
    "        return;\n"
    "    }\n"
    "    if ((raw & 0x80u) == 0u) { return; }\n"
    "    if (u_variant == 4) {\n"
    "        int half_ = u_step / 2;\n"
    "        for (int i = 0; i < 4; i++) {\n"
    "            int j = 1;\n"
    "            bool found = false;\n"
    "            for (; j <= u_step; j++) {\n"
    "                if (idat(p + N4[i] * j) != id) { found = true; break; }\n"
    "            }\n"
    "            if (!found) { continue; }\n"
    "            ivec2 bi = p + N4[i] * (j - 1);\n"
    "            ivec2 a = clamp(bi - N4[i] * half_, ivec2(0), sz - 1);\n"
    "            if (idat(a) != id) { a = bi; }\n"
    "            ivec2 b = bi + N4[i] * (u_step - half_);\n"
    "            if (idat(b) != id && ddat(a) < ddat(b)) { mark(id, 1.0); return; }\n"
    "        }\n"
    "        return;\n"
    "    }\n"
    "    if (front(p, id)) { mark(id, u_variant == 7 ? 0.5 : 1.0); return; }\n"
    "    if (u_variant == 1 || u_variant == 7 || r <= 0 || !near_other(p, id, r)) { return; }\n"
    "    for (int dy = -r; dy <= r; dy++) {\n"
    "        for (int dx = -r; dx <= r; dx++) {\n"
    "            ivec2 q = p + ivec2(dx, dy);\n"
    "            if (dx * dx + dy * dy > r * r || idat(q) != id) { continue; }\n"
    "            if (front(q, id)) { mark(id, 1.0); return; }\n"
    "        }\n"
    "    }\n"
    "}\n";

/* Fog, over the frame after the edge marking (raster.c, g3d_target_fog, is
 * the reference).  The ID buffer's bit 6 is the pixel's fog flag; the depth
 * texture holds the depth in the DS's 15-bit units times 1/32768 (z/w as
 * gl_FragCoord.z, or w / 2^24 for a w-buffered frame).  The colour target is
 * premultiplied, so the straight colour is taken back out, blended, and
 * multiplied again; a clear-plane pixel of alpha 0 blends from the clear
 * colour. */
static const char *k_fsf =
    "#version 330 core\n"
    "uniform sampler2D u_col;\n"
    "uniform usampler2D u_id;\n"
    "uniform sampler2D u_dep;\n"
    "uniform vec4 u_fog;\n"
    "uniform float u_table[32];\n"
    "uniform float u_offset;\n"
    "uniform float u_step;\n"
    "uniform int u_aonly;\n"
    "uniform vec3 u_clear;\n"
    "out vec4 o;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_FragCoord.xy);\n"
    "    vec4 c = texelFetch(u_col, p, 0);\n"
    "    uint id = texelFetch(u_id, p, 0).r;\n"
    "    o = c;\n"
    "    if ((id & 0x40u) == 0u) { return; }\n"
    "    float d = min(floor(texelFetch(u_dep, p, 0).r * 32768.0), 32767.0);\n"
    "    float den;\n"
    "    if (u_step <= 0.0) { den = d > u_offset ? u_table[31] : u_table[0]; }\n"
    "    else if (d <= u_offset + u_step) { den = u_table[0]; }\n"
    "    else if (d >= u_offset + u_step * 32.0) { den = u_table[31]; }\n"
    "    else {\n"
    "        float rel = d - u_offset - u_step;\n"
    "        int k = int(floor(rel / u_step));\n"
    "        float f = rel - float(k) * u_step;\n"
    "        den = floor((u_table[k] * (u_step - f) + u_table[k + 1] * f) / u_step);\n"
    "    }\n"
    "    if (den >= 127.0) { den = 128.0; }\n"
    "    vec3 sc = c.a > 0.0 ? c.rgb / c.a : ((id & 0x80u) == 0u ? u_clear : vec3(0.0));\n"
    "    float a5 = floor(c.a * 31.0 + 0.5);\n"
    "    float na = floor((u_fog.a * 31.0 * den + a5 * (128.0 - den)) / 128.0) / 31.0;\n"
    "    vec3 nc = u_aonly == 1 ? sc : (u_fog.rgb * den + sc * (128.0 - den)) / 128.0;\n"
    "    o = vec4(nc * na, na);\n"
    "}\n";

/* ------------------------------------------------------------------ */
/* The battle backdrop (sdk/battle_view.c, docs/battle-backdrop.md)     */
/* ------------------------------------------------------------------ */

/* A placed scene (engine/world/bmap.h) drawn before the game's polygons with
 * the battle's camera: the same projection, the same view scale and the same
 * depth buffer, so the game's sprites, shadows and particles depth test
 * against the map.  The scene's textures and vertices go to the GPU once per
 * scene, when the snapshot names a new one. */
/* The backdrop's programs.  In GLSL 3.30 k_fsb is one program for the map, the cloud dome and the pass drawn
 * again over a Pokemon (the spot editor's views, G3dBackdrop.front_only).  A GPU of OpenGL ES 2.0's class (the
 * Vita) has a program for each of what the game's own frames draw (plat_gl3d_bd_es2.h): the map, the map in a
 * frame with clearance entries, the cloud dome.  It has none for the spot editor's pass, which the game never
 * draws.  g_bd.es2 says the programs are those: always on the Vita, elsewhere with the test switch
 * EIDOS_GL_BD_ES2=1, which runs the same fragment sources under a GLSL 3.30 prelude (bd_es2_program), to compare
 * their pictures with k_fsb's on a desktop GPU. */
#define BD_CLR_PROGS 4u
static const unsigned k_bd_nclr[BD_CLR_PROGS] = { 4u, 8u, 16u, 32u };  /* the clearance programs' loop lengths */
#ifndef GL_TEXTURE_MAX_LEVEL
#define GL_TEXTURE_MAX_LEVEL 0x813D
#endif
#ifndef GL_MIRRORED_REPEAT
#define GL_MIRRORED_REPEAT 0x8370
#endif

static const char *k_vsb =
    "#version 330 core\n"
    "layout(location = 0) in vec3 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "layout(location = 2) in vec4 a_rgb;\n"
    "uniform vec4 u_r0;\n"
    "uniform vec4 u_r1;\n"
    "uniform vec4 u_r2;\n"
    "uniform vec4 u_r3;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_pivot;\n"
    "uniform float u_lift;\n"
    "uniform int u_bb;\n"
    "uniform vec3 u_uv0;\n"
    "uniform vec3 u_uv1;\n"
    "out vec2 v_st;\n"
    "out vec3 v_rgb;\n"
    "out float v_tag;\n"
    "out vec3 v_pos;\n"
    "out float v_bbc;\n"
    "void main() {\n"
    "    vec3 q = a_pos;\n"
    "    v_bbc = 1.0;\n"
    "    if (u_bb > 0) {\n"
    "        /* built facing +z around the pivot: turn it toward the camera */\n"
    "        vec3 z = u_eye - u_pivot;\n"
    "        if (u_bb == 2) { z.y = 0.0; }\n"
    "        z = normalize(z);\n"
    "        vec3 x = normalize(cross(vec3(0.0, 1.0, 0.0), z));\n"
    "        vec3 y = cross(z, x);\n"
    "        vec3 o = a_pos - u_pivot;\n"
    "        q = u_pivot + x * o.x + y * o.y + z * o.z;\n"
    "    }\n"
    "    q.y += u_lift;      /* a moving object's rise this frame */\n"
    "    vec4 p = vec4(q, 1.0);\n"
    "    v_pos = q;\n"
    "    /* the draw's texture animation this frame (identity: none) */\n"
    "    v_st = vec2(dot(u_uv0, vec3(a_st, 1.0)), dot(u_uv1, vec3(a_st, 1.0)));\n"
    "    v_rgb = a_rgb.rgb;\n"
    "    v_tag = a_rgb.a * 255.0;    /* (a tree's tag, place/trees.c; 0: none) */\n"
    "    gl_Position = vec4(dot(u_r0, p), dot(u_r1, p), dot(u_r2, p), dot(u_r3, p));\n"
    "}\n";

/* The trees a battle leaves out (G3dBackdrop.clear), not drawn and with no shadow. */
#define BD_TREES_OUT \
    "    if (u_nclr > 0 && v_tag > 0.5) {\n" \
    "        /* a tree the camera's clearance reaches goes whole: an entry with a\n" \
    "           negative radius names the tree's tag (its y) at its place within\n" \
    "           its width; the triangles that carry that tag are not drawn.  Its\n" \
    "           level faces (the flat leaf layers) go whole whatever the width (a\n" \
    "           wide tree loses only a stretch of its upright cards: the layers cut\n" \
    "           at that stretch's edge were left floating as bands) */\n" \
    "        vec3 px = dFdx(v_pos), py = dFdy(v_pos);\n" \
    "        vec3 tn = cross(px, py);\n" \
    "        bool level = abs(tn.y) > 0.7 * length(tn);\n" \
    "        /* an upright card is cut by whole pictures: what is tested is the\n" \
    "           whole span of the fragment's own repeat of the picture along the\n" \
    "           card (its middle cp, half its length sh along sd), so each painted\n" \
    "           tree goes or stays whole (a forest's wall has a tree a repeat) */\n" \
    "        vec2 sx = dFdx(v_st), sy = dFdy(v_st);\n" \
    "        float det = sx.x * sy.y - sy.x * sx.y;\n" \
    "        vec3 cp = v_pos;\n" \
    "        vec2 sd = vec2(0.0);\n" \
    "        float sh = 0.0;\n" \
    "        if (!level && abs(det) > 1e-12) {\n" \
    "            vec3 dpdu = (px * sy.y - py * sx.y) / det;\n" \
    "            if (length(dpdu) < 200.0) {\n" \
    "                cp = v_pos + dpdu * (floor(v_st.x) + 0.5 - v_st.x);\n" \
    "                sh = 0.5 * length(dpdu.xz);\n" \
    "                if (sh > 1e-6) { sd = dpdu.xz / (2.0 * sh); }\n" \
    "            }\n" \
    "        }\n" \
    "        /* (the canopy, tag 255: a wide level sheet of leaves over a forest;\n" \
    "           it goes round each tree that is out, a little wider than the tree) */\n" \
    "        for (int i = 0; i < u_nclr; i++) {\n" \
    "            if (v_tag > 254.5 && u_clr[i].w < 0.0\n" \
    "                && length(v_pos.xz - u_clr[i].xz) < -u_clr[i].w + 1.5) { discard; }\n" \
    "        }\n" \
    "        for (int i = 0; i < u_nclr; i++) {\n" \
    "            if (u_clr[i].w < 0.0 && abs(v_tag - u_clr[i].y) < 0.5) {\n" \
    "                vec2 rel = cp.xz - u_clr[i].xz;\n" \
    "                float al = dot(rel, sd);\n" \
    "                float d = length(vec2(max(abs(al) - sh, 0.0), length(rel - al * sd)));\n" \
    "                if (d < (level ? 40.0 : -u_clr[i].w)) { discard; }\n" \
    "            }\n" \
    "        }\n" \
    "    }\n"

static const char *k_fsb =
    "#version 330 core\n"
    "in vec2 v_st;\n"
    "in vec3 v_rgb;\n"
    "in float v_tag;\n"
    "in vec3 v_pos;\n"
    "in float v_bbc;\n"
    "layout(location = 0) out vec4 o;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_foc;\n"
    "uniform vec4 u_fog;\n"
    "uniform vec4 u_fogc;\n"
    "uniform vec4 u_fog2;\n"
    "uniform int u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "uniform float u_cut;\n"
    "uniform float u_cut_hi;\n"
    "uniform int u_front;\n"
    "uniform vec4 u_poke[32];\n"
    "uniform int u_npoke;\n"
    "uniform int u_grass;\n"
    "uniform int u_leaf;\n"
    "uniform float u_tint;\n"
    "uniform int u_only;\n"
    "uniform vec4 u_clr[32];\n"
    "uniform int u_nclr;\n"
    "uniform float u_steep;\n"
    "uniform vec4 u_dark;\n"
    "uniform float u_least;\n"
    "uniform vec4 u_sky;\n"
    "uniform vec3 u_skyu;\n"
    "uniform vec3 u_skyv;\n"
    /* The shadows of the sun or the moon: each pixel finds its place in the narrowest of the light's three boxes that
     * holds it (SunFrame.box), then goes by the same rules as the field's polygons (plat_sun.c sun_frame). */
    "#ifdef SUN\n"
    "uniform highp sampler2D u_sunmap;\n"   /* the near box */
    "uniform highp sampler2D u_farmap;\n"   /* the other two, side by side */
    "uniform vec4 u_box[9];\n"
    "uniform vec4 u_unit[3];\n"
    "uniform vec3 u_mapx[3];\n"
    "uniform vec3 u_mapz[3];\n"
    "uniform vec3 u_tomap[2];\n"
    "uniform vec4 u_way;\n"                 /* toward the light, and a unit of the map */
    "uniform vec4 u_shade;\n"
    "uniform vec4 u_lit;\n"
    "uniform vec4 u_edge;\n"
    "uniform vec2 u_faint;\n"
    "uniform highp sampler2D u_ownmap;\n"   /* the near box with the Pokemon alone */
    "uniform sampler2D u_ball;\n"           /* the thrown ball (SunFrame.thrown) */
    "uniform vec3 u_ballst[2];\n"
    "uniform vec4 u_ballends;\n"
    "uniform vec4 u_ballhow;\n"
    "uniform float u_fade;\n"               /* what is left of a painted shadow */
    "uniform int u_sort;\n"                 /* 1 grass, 2 a picture with holes, 3 loose grass */
    "vec4 v_sun, s_unit;\n"
    "vec3 s_mapx, s_mapz;\n"
    "vec2 v_map;\n"
    "int s_box;\n"
    "bool s_own = false;\n"
    "vec2 sun_far(vec2 q) { return vec2((clamp(q.x, 0.0, 1.0) + float(s_box - 1)) * 0.5, q.y); }\n"
    "#define SUN_AT(q) (s_own ? textureLod(u_ownmap, q, 0.0).r : s_box == 0 ? textureLod(u_sunmap, q, 0.0).r : textureLod(u_farmap, sun_far(q), 0.0).r)\n"
    "#define SUN_SQUARES false\n"         /* (a battle's camera is close: the squares show as blocks) */
    SUN_LOOK
    "vec3 sun_box(vec4 p) { return vec3(dot(u_box[s_box * 3], p), dot(u_box[s_box * 3 + 1], p), dot(u_box[s_box * 3 + 2], p)); }\n"
    /* How the pixel's place changes to the next.  Taken at the start of main: after a `discard` a derivative is
     * undefined, and the pixels at the edge of a cut-out picture showed as white specks. */
    "vec3 s_px, s_py;\n"
    "void sun_place() {\n"
    "    vec3 px = s_px, py = s_py, n = cross(px, py);\n"
    "    float ln = length(n), take = 1.0;\n"
    "    n = ln > 0.0 ? n / ln : vec3(0.0, 1.0, 0.0);\n"
    "    if (dot(n, u_eye - v_pos) < 0.0) { n = -n; }\n"
    "    bool grass = u_sort == 1 || u_sort == 3, level = !grass && n.y > 0.9;\n"
    "    if (!level && !grass) { take = u_sort == 2 ? 0.0 : clamp((dot(n, u_way.xyz) - 0.10) / 0.15, 0.0, 1.0); }\n"
    "    for (s_box = 0; s_box < 2; s_box++) {\n"
    "        vec3 c = sun_box(vec4(v_pos, 1.0));\n"
    "        if (min(min(c.x, 1.0 - c.x), min(c.y, 1.0 - c.y)) > 0.05) { break; }\n"
    "    }\n"
    "    vec3 off = u_way.xyz * u_way.w * (u_sort == 1 ? 2.0 : u_sort == 3 ? 14.0 : 1.0);\n"  /* (grass casts from a unit higher: k_fcast;
                                                      * the blades of a loose tuft do not shade each other) */
    "    if (!level && !grass) { off += n * 1.5 * u_way.w; }\n"
    "    if (s_box == 2) { off *= 3.0; }\n"  /* (its texels are that much wider) */
    "    v_sun = vec4(sun_box(vec4(v_pos + off, 1.0)), take + (level ? 2.0 : 0.0));\n"
    "    v_sun.z = min(v_sun.z, 0.9999);\n"
    "    s_unit = u_unit[s_box];\n"
    "    s_mapx = u_mapx[s_box];\n"
    "    s_mapz = u_mapz[s_box];\n"
    "    v_map = vec2(dot(u_tomap[0], vec3(v_pos.xz, 1.0)), dot(u_tomap[1], vec3(v_pos.xz, 1.0)));\n"
    "}\n"
    /* A Pokemon's: its picture laid on the ground (plat_sun.c LAID_HIGH, which is half the 24 units here).  A sharp one has
     * the picture's own pixels, a soft one an even edge, with half the grain of the map's shadows so that its outline stays. */
    "float sun_laid() {\n"
    "    vec3 at = v_sun.xyz;\n"
    "    float slope = 0.0, dark = 0.0, wide = u_edge.w > 0.0 ? min(u_edge.x + 0.3, 1.2) : 0.0;\n"
    "    if (sun_mark(2)) {\n"
    "        slope = sqrt(1.0 - s_unit.w * s_unit.w) / s_unit.w;\n"
    "        if (u_edge.w > 0.0) {\n"
    "            float g = u_edge.w * 0.5;\n"
    "            vec2 d = (floor(v_map / g) + 0.5) * g - v_map;\n"
    "            at += s_mapx * d.x + s_mapz * d.y;\n"
    "        }\n"
    "    }\n"
    "    if (wide <= 0.0) {\n"
    "        float h = sun_over(at, vec2(0.0), slope) * u_way.y;\n"
    "        return (h > 0.0 && h < 24.0) ? 1.0 : 0.0;\n"
    "    }\n"
    "    float h0 = sun_over(at, vec2(0.0), slope) * u_way.y;\n"
    "    float h1 = sun_over(at, vec2(-wide, -wide), slope) * u_way.y;\n"
    "    float h2 = sun_over(at, vec2( wide, -wide), slope) * u_way.y;\n"
    "    float h3 = sun_over(at, vec2(-wide,  wide), slope) * u_way.y;\n"
    "    float h4 = sun_over(at, vec2( wide,  wide), slope) * u_way.y;\n"
    "    dark = ((h0 > 0.0 && h0 < 24.0) ? 1.0 : 0.0)\n"
    "         + ((h1 > 0.0 && h1 < 24.0) ? 1.0 : 0.0)\n"
    "         + ((h2 > 0.0 && h2 < 24.0) ? 1.0 : 0.0)\n"
    "         + ((h3 > 0.0 && h3 < 24.0) ? 1.0 : 0.0)\n"
    "         + ((h4 > 0.0 && h4 < 24.0) ? 1.0 : 0.0);\n"
    "    if (dark <= 0.0) { return 0.0; }\n"
    "    if (dark >= 4.9) { return 1.0; }\n"
    "    float h5 = sun_over(at, vec2(-wide, 0.0), slope) * u_way.y;\n"
    "    float h6 = sun_over(at, vec2( wide, 0.0), slope) * u_way.y;\n"
    "    float h7 = sun_over(at, vec2(0.0, -wide), slope) * u_way.y;\n"
    "    float h8 = sun_over(at, vec2(0.0,  wide), slope) * u_way.y;\n"
    "    dark += ((h5 > 0.0 && h5 < 24.0) ? 1.0 : 0.0)\n"
    "          + ((h6 > 0.0 && h6 < 24.0) ? 1.0 : 0.0)\n"
    "          + ((h7 > 0.0 && h7 < 24.0) ? 1.0 : 0.0)\n"
    "          + ((h8 > 0.0 && h8 < 24.0) ? 1.0 : 0.0);\n"
    "    return dark * (1.0 / 9.0);\n"
    "}\n"
    /* the thrown ball's: the texel of its picture on the way to the light, and for a soft one those around it */
    "float sun_ball() {\n"
    "    float off = (v_sun.z - u_ballhow.x) / s_unit.z;\n"
    "    if (u_ballhow.y <= 0.0 || off <= 0.0) { return 0.0; }\n"
    "    vec2 p = floor(vec2(dot(u_ballst[0], vec3(v_sun.xy, 1.0)), dot(u_ballst[1], vec3(v_sun.xy, 1.0)))) + 0.5;\n"
    "    float wide = u_ballhow.z > 0.0 ? min(u_ballhow.z + u_edge.y * off, 1.0) * u_ballhow.w : 0.0;\n"
    "    if (any(lessThan(p, u_ballends.xy - wide)) || any(greaterThan(p, u_ballends.zw + wide))) { return 0.0; }\n"
    "    int r = wide > 0.0 ? 2 : 0;\n"
    "    float dark = 0.0, sum = 0.0;\n"
    "    for (int y = -r; y <= r; y++) {\n"
    "        for (int x = -r; x <= r; x++) {\n"
    "            vec2 d = vec2(float(x), float(y)), q = floor(p + d * wide / 2.0);\n"
    "            float w = 1.0 - length(d) / 3.0;\n"
    "            sum += w;\n"
    "            if (all(greaterThanEqual(q, u_ballends.xy)) && all(lessThan(q, u_ballends.zw))\n"
    "                && texelFetch(u_ball, ivec2(q), 0).a >= 0.5) { dark += w; }\n"
    "        }\n"
    "    }\n"
    "    return dark / sum * u_ballhow.y;\n"
    "}\n"
    "#endif\n"
    "void main() {\n"
    "#ifdef SUN\n"
    "    s_px = dFdx(v_pos);\n"
    "    s_py = dFdy(v_pos);\n"
    "#endif\n"
    "    if (u_sky.x > 0.0) {\n"
    "        /* the cloud dome: where this pixel's line of sight meets the layer u_sky.y\n"
    "           over the camera (its horizon u_sky.w under the level), the picture at\n"
    "           that point's place on the map (u_skyu, u_skyv) in blocks, fading out\n"
    "           toward that horizon */\n"
    "        vec3 d = normalize(v_pos - u_eye);\n"
    "        float e = d.y + u_sky.w;\n"
    "        if (e < 0.01) { discard; }\n"
    "        vec2 sz = vec2(textureSize(u_texture, 0));\n"
    "        vec3 q = vec3(u_eye.xz + d.xz / e * u_sky.y, 1.0);\n"
    "        vec2 st = fract(vec2(dot(u_skyu, q), dot(u_skyv, q)));\n"
    "        vec4 t = textureLod(u_texture, (floor(st * sz) + 0.5) / sz, 0.0);\n"
    "        float a = t.a * u_alpha * smoothstep(0.01, 0.12, e);\n"
    "        if (a < 0.004) { discard; }\n"
    "        o = vec4(v_rgb * t.rgb * a, a);\n"
    "        return;\n"
    "    }\n"
    BD_TREES_OUT
    "    /* (not tall grass, the camera passes through it; not a tree, which goes\n"
    "       whole above or is drawn whole: a ball cut out of it left a hole) */\n"
    "    if (u_nclr > 0 && u_grass == 0 && v_tag < 0.5) {\n"
    "        /* the camera's clearance: an upright surface inside one of the\n"
    "           places the camera passed this shot is not drawn; a floor is kept.\n"
    "           The level top of a body the camera stands in or beside goes with\n"
    "           its sides (a pedestal's top was left floating as a sheet): a level\n"
    "           face seen nearly edge-on, well over the battle's ground (1.5 units\n"
    "           over the Pokemon's middle: no floor a battle stands on) */\n"
    "        vec3 nf = cross(dFdx(v_pos), dFdy(v_pos));\n"
    "        float ln = length(nf);\n"
    "        vec3 mid = vec3(0.0);\n"
    "        float nm = 0.0;\n"
    "        for (int i = 0; i < u_npoke; i++) {\n"
    "            if (u_poke[i].w > 0.0) { mid += u_poke[i].xyz; nm += 1.0; }\n"
    "        }\n"
    "        mid = nm > 0.0 ? mid / nm : u_foc;\n"
    "        /* (between the camera and the battle: the two on either side of its plane) */\n"
    "        bool between = dot(nf, u_eye - v_pos) * dot(nf, mid - v_pos) < 0.0;\n"
    "        /* (or seen nearly edge-on: a post's narrow side, a sliver) */\n"
    "        between = between || abs(dot(nf, normalize(u_eye - v_pos))) < 0.35 * ln;\n"
    "        bool top = ln > 1e-9 && abs(nf.y) / ln >= 0.7 && v_pos.y > mid.y + 1.5\n"
    "                   && abs(dot(nf, normalize(u_eye - v_pos))) < 0.35 * ln;\n"
    "        /* (u_steep: outdoors a hillside stays, BMAP_STEEP) */\n"
    "        if ((between && ln > 1e-9 && abs(nf.y) / ln < u_steep) || top) {\n"
    "            for (int i = 0; i < u_nclr; i++) {\n"
    "                if (u_clr[i].w > 0.0 && length(v_pos - u_clr[i].xyz) < u_clr[i].w) { discard; }\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    if (u_front == 1) {\n"
    "        /* the second pass: what of the map stands between the camera and\n"
    "           a Pokemon, over the sprite's box (seen at the Pokemon's\n"
    "           distance: 2.8 units either side, from just under its feet to\n"
    "           6 above), is drawn again over it */\n"
    "        bool keep = false, behind = false;\n"
    "        vec3 f = v_pos - u_eye;\n"
    "        for (int i = 0; i < u_npoke; i++) {\n"
    "            vec3 d = u_poke[i].xyz - u_eye;\n"
    "            float L = length(d);\n"
    "            if (L < 1e-3) { continue; }\n"
    "            vec3 n = d / L;\n"
    "            float along = dot(f, n);\n"
    "            if (along < 0.05) { continue; }\n"
    "            vec3 side = normalize(cross(n, vec3(0.0, 1.0, 0.0)));\n"
    "            vec3 up = cross(side, n);\n"
    "            vec3 o = (f - n * along) * (L / along);\n"
    "            float sx = dot(o, side), uy = dot(o, up);\n"
    "            float hgt = abs(u_poke[i].w);\n"
    "            if (abs(sx) < 0.47 * hgt && uy > -1.0 && uy < hgt) {\n"
    "                if (u_poke[i].w < 0.0) { behind = true; }   /* a shield: never covered */\n"
    "                /* in front of this Pokemon: drawn again; behind it\n"
    "                   (a nearer Pokemon covers it): never over that one,\n"
    "                   tested against the sprite's own size, not the loose\n"
    "                   box (a near Pokemon's loose box reaches the far one\n"
    "                   on screen, and the map in front of the far one went) */\n"
    "                if (u_leaf == 1) {\n"
    "                    /* a grass leaf sent whole for the Pokemon u_only (chosen leaf by\n"
    "                       leaf): over that one, wherever its pixels lie; never over\n"
    "                       another Pokemon it is behind */\n"
    "                    if (i == u_only) { keep = true; }\n"
    "                    else if (along > L - 0.3 && abs(sx) < 0.25 * hgt && uy < 0.6 * hgt) { behind = true; }\n"
    "                }\n"
    "                else if (along <= L - 0.3) { keep = true; }\n"
    "                else if (abs(sx) < 0.25 * hgt && uy < 0.6 * hgt) { behind = true; }\n"
    "            }\n"
    "        }\n"
    "        if (!keep || behind) { discard; }\n"
    "    }\n"
    "    vec4 c = vec4(v_rgb, 1.0);\n"
    "    if (u_tex == 1) { c *= texture(u_texture, v_st); }\n"
    "    if (u_front == 1 && u_tint > 0.0) { c.rgb = mix(c.rgb, vec3(1.0, 0.0, 0.0), u_tint); }\n"
    "    float a = c.a * u_alpha;\n"
    "    if (a < u_cut || a >= u_cut_hi) { discard; }\n"
    "    if (u_cut > 0.4) { a = 1.0; }\n"
    "#ifdef SUN\n"
    "    a *= u_fade;\n"
    "    sun_place();\n"
    "    float dark = sun_dark();\n"
    /* (one light: a Pokemon's shadow is as dark as a house's, and no darker where the two meet) */
    "    if (s_box == 0 && sun_w() > 0.0 && dark < 0.999) {\n"
    "        s_own = true;\n"
    "        dark = max(dark, max(sun_laid(), sun_ball()) * sun_w());\n"
    "    }\n"
    "    c.rgb *= mix(vec3(1.0), u_lit.rgb, sun_w() * (1.0 - dark));\n"
    "    c.rgb *= mix(vec3(1.0), u_shade.rgb, u_shade.a * dark);\n"
    "    c.rgb = clamp(c.rgb, 0.0, 1.0);\n"
    "#endif\n"
    "    if (u_fogc.a > 0.0) {\n"
    "        float t = dot(v_pos, u_fog.xyz) - u_fog.w;\n"
    "        float f = clamp(t, 0.0, 1.0);\n"
    "        if (u_fogc.a > 1.0) {\n"
    "            t = max(t, 0.0);\n"
    "            f = clamp((u_fogc.a - 1.0) * t / (1.0 + t), 0.0, 1.0);\n"
    "            if (u_fog2.xyz != vec3(0.0)) {\n"
    "                float g = max(dot(v_pos, u_fog2.xyz) - u_fog2.w, 0.0);\n"
    "                f = max(f, clamp((u_fogc.a - 1.0) * g / (1.0 + g), 0.0, 1.0));\n"
    "            }\n"
    "        }\n"
    "        c.rgb = mix(c.rgb, u_fogc.rgb, f);\n"
    "    }\n"
    "    if (u_dark.w > 0.0) {\n"
    /* (a low pool of light: nothing over the Pokemon's heads is lit, or a bridge up there shines before a dark cave) */
    "        float near = 1.0 - smoothstep(u_dark.z, u_dark.w, length(v_pos.xz - u_dark.xy));\n"
    "        c.rgb *= mix(u_least, 1.0, near * (1.0 - smoothstep(1.2, 4.0, v_pos.y)));\n"
    "    }\n"
    "    o = vec4(c.rgb * a, a);\n"
    "}\n";

/* The sun or the moon in the sky (G3dBackdrop.disc), on the dome's triangles: square cells of a DS pixel each. */
static const char *k_fsdisc =
    "#version 330 core\n"
    "in vec3 v_pos;\n"
    "layout(location = 0) out vec4 o;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_dir;\n"
    "uniform vec4 u_core;\n"            /* a: how much of it shows */
    "uniform vec3 u_rim;\n"
    "uniform vec3 u_look;\n"            /* the cell, how many across, 1 the moon */
    "void main() {\n"
    "    vec3 d = normalize(v_pos - u_eye);\n"
    "    float along = dot(d, u_dir);\n"
    "    if (along < 0.5) { discard; }\n"
    "    vec3 r = normalize(cross(u_dir, vec3(0.0, 1.0, 0.0)));\n"
    "    vec2 k = floor(vec2(dot(d, r), -dot(d, cross(r, u_dir))) / (along * u_look.x) + 0.5);\n"
    "    float l = length(k), rim = 0.5 * u_look.y;\n"
    "    if (l > rim + 0.15) { discard; }\n"
    "    vec3 c = l > rim - 0.6 ? u_rim : u_core.rgb;\n"
    "    if (u_look.z > 0.5 && l <= rim - 0.6) {\n"
    "        /* the moon's dark plains */\n"
    "        ivec2 p = ivec2(k);\n"
    "        if ((p.x >= -2 && p.x <= -1 && p.y >= -2 && p.y <= 0) || (p.x == 0 && p.y == -1) || (p.x >= 1 && p.x <= 2 && p.y == 2)) {\n"
    "            c *= vec3(0.86, 0.87, 0.94);\n"
    "        }\n"
    "    }\n"
    "    o = vec4(c * u_core.a, u_core.a);\n"
    "}\n";

/* An array of triangles, drawn.  vitaGL draws arrays through one shared list of 16-bit indices, 0xC000 long (its
 * MAX_IDX_NUMBER): a longer draw reads past the list's end, and the battle's map, whose draws have up to hundreds
 * of thousands of vertices, came out as random triangles (Vita3K, 2026-12-01).  There a draw goes in parts of that
 * length, which is a whole number of triangles: the same triangles in the same order. */
static void draw_tris(GLint first, GLsizei count);

typedef struct Gl3dBackdrop {
    GLuint prog, vao, vbo, ibo;
    GLuint prog_plain, prog_sun;    /* not es2: `prog` is one of these two (backdrop_light) */
    GLint u_lift;
    GLint u_fog2, u_dark, u_least;
    GLint u_r[4], u_pivot, u_bb, u_eye, u_foc, u_fog, u_fogc, u_tex, u_texture, u_alpha, u_cut, u_cut_hi;
    GLint u_leaf, u_only, u_tint;
    GLint u_front, u_poke, u_npoke, u_grass, u_uv0, u_uv1, u_clr, u_nclr, u_steep, u_sky, u_skyu, u_skyv;
    /* es2 (see k_bd_nclr): `prog` and the locations above are those of the program in use (backdrop_use) */
    int es2;
    GLint u_mid;                /* the clearance programs' u_mid */
    GLuint prog_map;            /* the map's program, */
    GLuint prog_clr[BD_CLR_PROGS];  /* ... the map's with clearance entries, one a loop length, */
    unsigned n_clr;             /* ... the loop length of the program in use (0: the map's), */
    struct {
        GLuint prog;            /* ... and the cloud dome's, with its locations */
        GLint u_r[4], u_eye, u_pivot, u_lift, u_bb, u_uv0, u_uv1, u_texture, u_alpha, u_sky, u_skyu, u_skyv;
        GLint u_texsize;
    } sky;
    int view_w, view_h;         /* the frame's size (render_into) */
    const void *scene;          /* the scene on the GPU                    */
    unsigned gen;
    GLuint *tex;
    unsigned n_tex;
    unsigned tex_gen;           /* the scene textures' BmapScene.tex_gen */
    BdPieces pieces;            /* the draws' bounds and the see-through parts (idx: the ibo's) */
    BmapVertex *pv;             /* the Vita: the see-through parts' vertices in the order, */
    size_t pv_cap;              /* ... how many it holds, */
    GLuint pvbo;                /* ... and their vertex buffer (backdrop_draw) */
    GLuint part[64];            /* the Vita: the scene's vertices, BD_PART_VERTS a buffer (backdrop_parts) */
    unsigned n_part;
    int from_parts, part_on;    /* ... draws take them from there now; the buffer bound, -1 none */
    unsigned idle;              /* ... frames since a backdrop was last asked for */
    const void *up_scene;       /* a scene on its way up (backdrop_upload), or NULL */
    unsigned up_gen, up_tex;    /* ... its generation; its pictures done   */
    size_t up_vbytes;           /* the vertices sent so far */
    int up_verts;               /* ... its vertices are up                 */
} Gl3dBackdrop;

static Gl3dBackdrop g_bd;

#if defined(__vita__)
/* A scene's vertices are in buffers of this many (a whole number of draw_tris's parts, 5.5 MB).  One buffer of the
 * 80 MB of a grassy route is often not free in one piece, and vitaGL's glBufferData copies to address 0 when it got
 * no memory: the program died (Vita3K, 2026-12-03). */
#define BD_PART_VERTS (4u * 0xC000u)
static EidosGl *g_bd_gl;

/* The buffer that holds vertex `first` is bound, with the scene's layout. */
static void backdrop_part(unsigned k)
{
    if (g_bd.part_on == (int)k) {
        return;
    }
    g_bd.part_on = (int)k;
    g_bd_gl->glBindBuffer(GL_ARRAY_BUFFER, g_bd.part[k]);
    g_bd_gl->glEnableVertexAttribArray(0);
    g_bd_gl->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, x));
    g_bd_gl->glEnableVertexAttribArray(1);
    g_bd_gl->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, u));
    g_bd_gl->glEnableVertexAttribArray(2);
    g_bd_gl->glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, r));
}

static void backdrop_parts_free(EidosGl *g)
{
    if (g_bd.n_part > 0u) {
        g->glDeleteBuffers((GLsizei)g_bd.n_part, g_bd.part);
    }
    g_bd.n_part = 0;
}

/* The next of the scene's vertices to the GPU, from buffer g_bd.n_part on, while the time allows (budget_ns 0: all).
 * 1 all are there, 0 more to come, -1 no memory: the buffers are given back. */
static int backdrop_parts(EidosGl *g, const BmapScene *sc, unsigned long long t0, unsigned long long budget_ns)
{
    const unsigned n = (sc->nv + BD_PART_VERTS - 1u) / BD_PART_VERTS;

    g_bd_gl = g;
    if (n > sizeof g_bd.part / sizeof g_bd.part[0]) {
        return -1;
    }
    while (g_bd.n_part < n) {
        const unsigned at = g_bd.n_part * BD_PART_VERTS;
        const size_t bytes = (size_t)(sc->nv - at < BD_PART_VERTS ? sc->nv - at : BD_PART_VERTS) * sizeof(BmapVertex);
        void *to;

        g->glGenBuffers(1, &g_bd.part[g_bd.n_part]);
        g_bd.n_part++;
        g->glBindBuffer(GL_ARRAY_BUFFER, g_bd.part[g_bd.n_part - 1u]);
        g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)bytes, NULL, GL_STATIC_DRAW);
        to = g->glMapBuffer(GL_ARRAY_BUFFER, GL_WRITE_ONLY);    /* (NULL: there was no memory for it) */
        if (to == NULL) {
            backdrop_parts_free(g);
            return -1;
        }
        memcpy(to, sc->v + at, bytes);
        g->glUnmapBuffer(GL_ARRAY_BUFFER);
        if (budget_ns != 0 && g_bd.n_part < n && bw_clock_ns() - t0 >= budget_ns) {
            return 0;
        }
    }
    return 1;
}
#endif

static void draw_tris(GLint first, GLsizei count)
{
#if defined(__vita__)
    while (count > 0) {
        GLsizei n = count > 0xC000 ? 0xC000 : count;

        if (g_bd.from_parts) {
            const unsigned k = (unsigned)first / BD_PART_VERTS, at = (unsigned)first % BD_PART_VERTS;

            if ((unsigned)n > BD_PART_VERTS - at) {
                n = (GLsizei)(BD_PART_VERTS - at);      /* (a whole number of triangles: 0xC000 is) */
            }
            backdrop_part(k);
            glDrawArrays(GL_TRIANGLES, (GLint)at, n);
        } else {
            glDrawArrays(GL_TRIANGLES, first, n);
        }
        first += n;
        count -= n;
    }
#else
    glDrawArrays(GL_TRIANGLES, first, count);
#endif
}

/* The pictures kept on the GPU, by their fingerprint (BmapScene.tex_key): the next battle in a place, and the first
 * one in an area whose pictures went ahead, send none of theirs again.  At most BD_KEEP of them: the one unused for
 * longest goes first, never one of the scene on show. */
#define BD_KEEP 1024u
static struct { unsigned long long key; GLuint tex; unsigned used; } g_kept[BD_KEEP];
static unsigned g_n_kept, g_kept_now;

static int kept_find(unsigned long long key)
{
    unsigned i;

    for (i = 0; key != 0ull && i < g_n_kept; i++) {
        if (g_kept[i].key == key) {
            g_kept[i].used = g_kept_now;
            return (int)i;
        }
    }
    return -1;
}

static int kept_has(GLuint tex)
{
    unsigned i;

    for (i = 0; i < g_n_kept; i++) {
        if (g_kept[i].tex == tex) {
            return 1;
        }
    }
    return 0;
}

/* A picture just sent is kept.  0: there is no room (the scene's own then, deleted with it). */
static int kept_add(unsigned long long key, GLuint tex)
{
    unsigned i, at = g_n_kept;

#if defined(__vita__)           /* (its video memory is the battle's) */
    return 0;
#endif
    if (key == 0ull) {
        return 0;
    }
    if (g_n_kept < BD_KEEP) {
        g_n_kept++;
    } else {
        unsigned k;

        at = BD_KEEP;
        for (i = 0; i < BD_KEEP; i++) {
            int busy = 0;

            for (k = 0; k < g_bd.n_tex && !busy; k++) {
                busy = g_bd.tex[k] == g_kept[i].tex;
            }
            if (!busy && (at == BD_KEEP || g_kept[i].used < g_kept[at].used)) {
                at = i;
            }
        }
        if (at == BD_KEEP) {
            return 0;
        }
        glDeleteTextures(1, &g_kept[at].tex);
    }
    g_kept[at].key = key;
    g_kept[at].tex = tex;
    g_kept[at].used = g_kept_now;
    return 1;
}

static void kept_free(void)
{
    unsigned i;

    for (i = 0; i < g_n_kept; i++) {
        glDeleteTextures(1, &g_kept[i].tex);
    }
    g_n_kept = 0;
}

static void backdrop_free_tex(void)
{
    unsigned i;

    for (i = 0; i < g_bd.n_tex; i++) {
        if (g_bd.tex[i] != 0 && !kept_has(g_bd.tex[i])) {
            glDeleteTextures(1, &g_bd.tex[i]);
        }
    }
    free(g_bd.tex);
    g_bd.tex = NULL;
    g_bd.n_tex = 0;
    g_bd.tex_gen = 0;
}

/* keep_tex: the textures stay (the next scene has the same ones) */
static void backdrop_free_scene(int keep_tex)
{
    if (!keep_tex) {
        backdrop_free_tex();
    }
    bd_pieces_free(&g_bd.pieces);
    g_bd.scene = NULL;
    g_bd.up_scene = NULL;
}

static void backdrop_destroy(EidosGl *g)
{
    backdrop_free_scene(0);
    kept_free();
#if defined(__vita__)
    backdrop_parts_free(g);
#endif
    if (g_bd.vbo != 0) {
        g->glDeleteBuffers(1, &g_bd.vbo);
    }
    if (g_bd.ibo != 0) {
        g->glDeleteBuffers(1, &g_bd.ibo);
    }
    if (g_bd.vao != 0) {
        g->glDeleteVertexArrays(1, &g_bd.vao);
    }
    if (g_bd.pvbo != 0) {
        g->glDeleteBuffers(1, &g_bd.pvbo);
    }
    if (g_bd.es2) {
        unsigned i;

        g_bd.prog = 0;              /* (one of the programs below) */
        if (g_bd.prog_map != 0) {
            g->glDeleteProgram(g_bd.prog_map);
        }
        for (i = 0; i < BD_CLR_PROGS; i++) {
            if (g_bd.prog_clr[i] != 0) {
                g->glDeleteProgram(g_bd.prog_clr[i]);
            }
        }
        if (g_bd.sky.prog != 0) {
            g->glDeleteProgram(g_bd.sky.prog);
        }
    }
    if (g_bd.prog_sun != 0) {
        g->glDeleteProgram(g_bd.prog_sun);
    }
    if (g_bd.prog_plain != 0) {
        g->glDeleteProgram(g_bd.prog_plain);
    }
    free(g_bd.pv);
    memset(&g_bd, 0, sizeof(g_bd));
}

/* One of the backdrop's switches (not a sampler).  The ES 2 programs' fragment shaders hold them as floats
 * (GL_SWITCH, the Vita's rule).  With the test switch EIDOS_GL_BD_ES2 the vertex shader is still k_vsb, whose one
 * switch, u_bb, is an int. */
#if defined(__vita__)
#define BD_SWITCH(g, loc, v) GL_SWITCH(g, loc, v)
#else
#define BD_SWITCH(g, loc, v) \
    do { \
        if (g_bd.es2 && (loc) != g_bd.u_bb) { \
            (g)->glUniform1f((loc), (GLfloat)(v)); \
        } else { \
            (g)->glUniform1i((loc), (GLint)(v)); \
        } \
    } while (0)
#endif

/* An ES 2 program of the backdrop: the fragment source `fs` of plat_gl3d_bd_es2.h, its BD_NCLR defined as `nclr`
 * (0: the source has none).  On the Vita with k_vsb_es2, as written.  Elsewhere (EIDOS_GL_BD_ES2) with k_vsb, the
 * fragment source as GLSL 3.30: the words that differ are defined. */
static GLuint bd_es2_program(EidosGl *g, const char *fs, unsigned nclr)
{
#if defined(__vita__)
    static const char *const k_attribs[3] = { "a_pos", "a_st", "a_rgb" };
    static const char k_pre[] = "";
#else
    static const char k_pre[] =
        "#version 330 core\n"
        "#define varying in\n"
        "#define texture2D texture\n"
        "#define texture2DLod textureLod\n"
        "layout(location = 0) out vec4 bd_o;\n"
        "#define gl_FragColor bd_o\n";
#endif
    const size_t n = sizeof k_pre + strlen(fs) + 40u;
    char *src = (char *)malloc(n);
    GLuint p;

    if (src == NULL) {
        return 0;
    }
    if (nclr > 0u) {
        snprintf(src, n, "%s#define BD_NCLR %u\n%s", k_pre, nclr, fs);
    } else {
        snprintf(src, n, "%s%s", k_pre, fs);
    }
#if defined(__vita__)
    p = eidos_gl_compile_es2(g, k_vsb_es2, src, k_attribs, 3u);
#else
    (void)k_vsb_es2;
    p = eidos_gl_compile_program(g, k_vsb, src);
#endif
    free(src);
    return p;
}

/* The locations of g_bd.prog's uniforms. */
static void backdrop_locs(EidosGl *g)
{
    int i;

    for (i = 0; i < 4; i++) {
        char nm[8];

        snprintf(nm, sizeof(nm), "u_r%d", i);
        g_bd.u_r[i] = g->glGetUniformLocation(g_bd.prog, nm);
    }
    g_bd.u_eye = g->glGetUniformLocation(g_bd.prog, "u_eye");
    g_bd.u_foc = g->glGetUniformLocation(g_bd.prog, "u_foc");
    g_bd.u_pivot = g->glGetUniformLocation(g_bd.prog, "u_pivot");
    g_bd.u_lift = g->glGetUniformLocation(g_bd.prog, "u_lift");
    g_bd.u_bb = g->glGetUniformLocation(g_bd.prog, "u_bb");
    g_bd.u_fog = g->glGetUniformLocation(g_bd.prog, "u_fog");
    g_bd.u_fogc = g->glGetUniformLocation(g_bd.prog, "u_fogc");
    g_bd.u_fog2 = g->glGetUniformLocation(g_bd.prog, "u_fog2");
    g_bd.u_tex = g->glGetUniformLocation(g_bd.prog, "u_tex");
    g_bd.u_texture = g->glGetUniformLocation(g_bd.prog, "u_texture");
    g_bd.u_alpha = g->glGetUniformLocation(g_bd.prog, "u_alpha");
    g_bd.u_cut = g->glGetUniformLocation(g_bd.prog, "u_cut");
    g_bd.u_cut_hi = g->glGetUniformLocation(g_bd.prog, "u_cut_hi");
    g_bd.u_front = g->glGetUniformLocation(g_bd.prog, "u_front");
    g_bd.u_poke = g->glGetUniformLocation(g_bd.prog, "u_poke");
    g_bd.u_npoke = g->glGetUniformLocation(g_bd.prog, "u_npoke");
    g_bd.u_clr = g->glGetUniformLocation(g_bd.prog, "u_clr");
    g_bd.u_nclr = g->glGetUniformLocation(g_bd.prog, "u_nclr");
    g_bd.u_steep = g->glGetUniformLocation(g_bd.prog, "u_steep");
    g_bd.u_dark = g->glGetUniformLocation(g_bd.prog, "u_dark");
    g_bd.u_least = g->glGetUniformLocation(g_bd.prog, "u_least");
    g_bd.u_grass = g->glGetUniformLocation(g_bd.prog, "u_grass");
    g_bd.u_leaf = g->glGetUniformLocation(g_bd.prog, "u_leaf");
    g_bd.u_only = g->glGetUniformLocation(g_bd.prog, "u_only");
    g_bd.u_tint = g->glGetUniformLocation(g_bd.prog, "u_tint");
    g_bd.u_uv0 = g->glGetUniformLocation(g_bd.prog, "u_uv0");
    g_bd.u_uv1 = g->glGetUniformLocation(g_bd.prog, "u_uv1");
    g_bd.u_sky = g->glGetUniformLocation(g_bd.prog, "u_sky");
    g_bd.u_skyu = g->glGetUniformLocation(g_bd.prog, "u_skyu");
    g_bd.u_skyv = g->glGetUniformLocation(g_bd.prog, "u_skyv");
    g_bd.u_mid = g->glGetUniformLocation(g_bd.prog, "u_mid");
}

/* es2: the program for a frame with `n` clearance entries, in use, its locations in g_bd.  With none it is the
 * map's own, else the clearance program with the shortest loop that holds them: the same pixels as the longest
 * (an entry past the count does nothing), in fewer steps a pixel. */
static void backdrop_use(EidosGl *g, unsigned n)
{
    GLuint want = g_bd.prog_map;
    unsigned len = 0, i;

    for (i = 0; n > 0u && i < BD_CLR_PROGS; i++) {
        if (k_bd_nclr[i] >= n || i + 1u == BD_CLR_PROGS) {
            want = g_bd.prog_clr[i];
            len = k_bd_nclr[i];
            break;
        }
    }
    if (want != g_bd.prog) {
        g_bd.prog = want;
        g_bd.n_clr = len;
        backdrop_locs(g);
    }
}

static int backdrop_init(EidosGl *g)
{
#if defined(__vita__)
    (void)k_vsb;
    (void)k_fsb;
    g_bd.es2 = 1;
#else
    g_bd.es2 = getenv("EIDOS_GL_BD_ES2") != NULL;
#endif
    if (g_bd.es2) {
        unsigned i;
        int ok;

        g_bd.prog_map = bd_es2_program(g, k_fsb_es2, 0u);
        g_bd.sky.prog = bd_es2_program(g, k_fsb_sky_es2, 0u);
        ok = g_bd.prog_map != 0 && g_bd.sky.prog != 0;
        for (i = 0; ok && i < BD_CLR_PROGS; i++) {
            g_bd.prog_clr[i] = bd_es2_program(g, k_fsb_clr_es2, k_bd_nclr[i]);
            ok = g_bd.prog_clr[i] != 0;
        }
        if (!ok) {
            /* (all of them or none: a frame is not drawn with a part of the rules) */
            backdrop_destroy(g);
            return -1;
        }
        for (i = 0; i < 4u; i++) {
            char nm[8];

            snprintf(nm, sizeof(nm), "u_r%u", i);
            g_bd.sky.u_r[i] = g->glGetUniformLocation(g_bd.sky.prog, nm);
        }
        g_bd.sky.u_eye = g->glGetUniformLocation(g_bd.sky.prog, "u_eye");
        g_bd.sky.u_pivot = g->glGetUniformLocation(g_bd.sky.prog, "u_pivot");
        g_bd.sky.u_lift = g->glGetUniformLocation(g_bd.sky.prog, "u_lift");
        g_bd.sky.u_bb = g->glGetUniformLocation(g_bd.sky.prog, "u_bb");
        g_bd.sky.u_uv0 = g->glGetUniformLocation(g_bd.sky.prog, "u_uv0");
        g_bd.sky.u_uv1 = g->glGetUniformLocation(g_bd.sky.prog, "u_uv1");
        g_bd.sky.u_texture = g->glGetUniformLocation(g_bd.sky.prog, "u_texture");
        g_bd.sky.u_alpha = g->glGetUniformLocation(g_bd.sky.prog, "u_alpha");
        g_bd.sky.u_sky = g->glGetUniformLocation(g_bd.sky.prog, "u_sky");
        g_bd.sky.u_skyu = g->glGetUniformLocation(g_bd.sky.prog, "u_skyu");
        g_bd.sky.u_skyv = g->glGetUniformLocation(g_bd.sky.prog, "u_skyv");
        g_bd.sky.u_texsize = g->glGetUniformLocation(g_bd.sky.prog, "u_texsize");
        backdrop_use(g, 0u);
    } else {
        g_bd.prog = g_bd.prog_plain = eidos_gl_compile_program(g, k_vsb, k_fsb);
        if (g_bd.prog == 0) {
            return -1;
        }
        backdrop_locs(g);
    }
    g->glGenVertexArrays(1, &g_bd.vao);
    g->glGenBuffers(1, &g_bd.vbo);
    g->glGenBuffers(1, &g_bd.ibo);
    return 0;
}

/* Upload a texture with a box-filtered mip chain (alpha-weighted colour, so
 * cut-out edges do not darken): the far map does not shimmer, the near map
 * keeps its crisp texels (nearest magnification). */
/* Returns whether the picture has its smaller copies (the caller's filter).
 *
 * The Vita (vitaGL) takes no level's pixels through glTexImage2D but the
 * picture's own: glGenerateMipmap makes the chain (and fills it with its own
 * plain average), and each level's pixels from here are then written over
 * it.  Its chain ends at the level whose shorter side is 2, and a picture
 * whose sides are not powers of two has none (vitaGL lays the chain out on
 * the next powers of two): that one keeps its own pixels alone. */
static unsigned long long g_bd_send_ns;     /* (EIDOS_SLOW_LOG: the time inside glTexImage2D) */

static int backdrop_mips(const BmapScene *sc, unsigned i)
{
    const BmapTexture *t = &sc->t[i];
    unsigned char *own;
    const unsigned char *lv = bmap_scene_mips_of(sc, i, &own), *cur = t->rgba;
    unsigned long long ts;
    int w = t->w, h = t->h, lvl = 0;

    for (;;) {
#if defined(__vita__)
        if (lvl == 0) {
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, cur);
            if (lv == NULL || (w & (w - 1)) != 0 || (h & (h - 1)) != 0 || w < 4 || h < 4) {
                break;
            }
            glGenerateMipmap(GL_TEXTURE_2D);
        } else {
            glTexSubImage2D(GL_TEXTURE_2D, lvl, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, cur);
        }
        if (w <= 2 || h <= 2) {
            break;
        }
#else
        ts = bw_clock_ns();
        glTexImage2D(GL_TEXTURE_2D, lvl, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, cur);
        g_bd_send_ns += bw_clock_ns() - ts;
        if (lv == NULL || (w == 1 && h == 1)) {
            break;
        }
#endif
        cur = lvl == 0 ? lv : cur + (size_t)w * (size_t)h * 4u;
        w = w > 1 ? w / 2 : 1;
        h = h > 1 ? h / 2 : 1;
        lvl++;
    }
    free(own);
#if !defined(__vita__)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, lvl);      /* (vitaGL knows no such parameter) */
#else
    (void)ts;
#endif
    return lvl > 0;
}

/*
 * A new scene to the GPU: its textures (unless the same build's), its bounds, its see-through pieces, its vertices.
 * `gen` is the scene's generation.  Returns 1 when the scene is all there (g_bd.scene is it), 0 when more is to
 * come.  budget_ns 0: all of it now (the scene is on show).  Else a part a call: first the vertices with the bounds
 * and the pieces, then textures, as many a call as the time allows: a scene that is not shown yet goes up this way
 * over the blank frames before it shows (G3dBackdrop.warm), as in the native renderer (plat_sdlgpu3d.c, bd_upload:
 * the whole of it in the frame it first showed stood 0.1 s, more than the sound's queue holds).
 */
/* Picture i of a scene on the GPU: one kept from before, or sent now (and kept). */
static GLuint backdrop_tex(const BmapScene *sc, unsigned i)
{
    const BmapTexture *t = &sc->t[i];
    const unsigned long long key = sc->tex_key != NULL && sc->n_mips == sc->nt ? sc->tex_key[i] : 0ull;
    const int at = kept_find(key);
    GLuint tex = 0;

    if (at >= 0) {
        return g_kept[at].tex;
    }
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, backdrop_mips(sc, i) ? GL_NEAREST_MIPMAP_LINEAR : GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S,
                    !t->repeat_s ? GL_CLAMP_TO_EDGE : t->flip_s ? GL_MIRRORED_REPEAT : GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T,
                    !t->repeat_t ? GL_CLAMP_TO_EDGE : t->flip_t ? GL_MIRRORED_REPEAT : GL_REPEAT);
    (void)kept_add(key, tex);
    return tex;
}

/* The pictures of an area sent ahead, some a frame; they are kept, so the area's battle takes them. */
static void backdrop_area(const BmapScene *sc, unsigned long long budget_ns)
{
    static const BmapScene *of;
    static unsigned of_gen, at;
    const unsigned long long t0 = bw_clock_ns();

    if (sc->tex_key == NULL || sc->n_mips != sc->nt) {
        return;
    }
    if (of != sc || of_gen != sc->tex_gen) {
        of = sc;
        of_gen = sc->tex_gen;
        at = 0;
        g_kept_now++;
    }
    if (at >= sc->nt) {
        return;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    while (at < sc->nt && bw_clock_ns() - t0 < budget_ns) {
        if (kept_find(sc->tex_key[at]) < 0) {
            const GLuint tex = backdrop_tex(sc, at);

            if (kept_find(sc->tex_key[at]) < 0) {
                glDeleteTextures(1, &tex);      /* (no room to keep it) */
                at = sc->nt;
                return;
            }
        }
        at++;
    }
}

#define BD_WARM_NS 14000000u            /* a frame's share of an upload ahead: 14 ms */
#define BD_EARLY_NS 4000000u            /* ... in the field's frames, from the encounter on: 4 ms (they show motion) */
#define BD_AREA_NS 2000000u             /* ... of an area's pictures, while the player walks: 2 ms */
#define BD_VERT_PART (1u << 20)         /* the vertices go up in parts of 1 MB then */

static int backdrop_upload(EidosGl *g, const BmapScene *sc, unsigned gen, unsigned long long budget_ns)
{
    const unsigned long long t0 = bw_clock_ns();
    static int slow = -1;

    if (slow < 0) {
        slow = getenv("EIDOS_SLOW_LOG") != NULL;
    }
    g_bd_send_ns = 0;
    if (g_bd.up_scene != sc || g_bd.up_gen != gen) {
        /* it begins.  (Another placing of the same build, the spot editor's drags: its textures are already up,
         * mipmaps and all.) */
        const int keep = sc->tex_gen != 0 && sc->tex_gen == g_bd.tex_gen && sc->nt == g_bd.n_tex && g_bd.tex != NULL;

#if defined(__vita__)
        backdrop_parts_free(g);
#endif
        backdrop_free_scene(keep);
        if (!keep && sc->nt > 0) {
            g_bd.tex = (GLuint *)calloc(sc->nt, sizeof(GLuint));
            if (g_bd.tex == NULL) {
                return 0;
            }
            g_bd.n_tex = sc->nt;
            g_bd.tex_gen = sc->tex_gen;
            g_kept_now++;               /* (its textures are made or taken one by one, below) */
        }
        g_bd.up_scene = sc;
        g_bd.up_gen = gen;
        g_bd.up_tex = keep ? sc->nt : 0u;
        g_bd.up_verts = 0;
        g_bd.up_vbytes = 0;
    }
    if (!g_bd.up_verts) {
        const size_t vbytes = (size_t)sc->nv * sizeof(BmapVertex);

        if (g_bd.up_vbytes == 0) {
            bd_pieces_make(&g_bd.pieces, sc);
        }
        g->glBindVertexArray(g_bd.vao);
        g->glBindBuffer(GL_ARRAY_BUFFER, g_bd.vbo);
#if defined(__vita__)
        g_bd.up_vbytes = 1;             /* (the pieces are made) */
        {
            const int done = backdrop_parts(g, sc, t0, budget_ns);

            if (done < 0) {
                fprintf(stderr, "eidos: backdrop: no GPU memory for the map's %.1f MB of vertices: battles keep the game's own background\n",
                        (double)vbytes / 1e6);
                g3d_hw_gpu_features(G3D_SNAP_EDGE | G3D_SNAP_WBUF);
                g_bd.up_scene = NULL;
                return 0;
            }
            if (done == 0) {
                return 0;
            }
        }
#else
        if (budget_ns != 0) {
            if (g_bd.up_vbytes == 0) {
                g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vbytes, NULL, GL_STATIC_DRAW);
            }
            do {
                const size_t n = vbytes - g_bd.up_vbytes < BD_VERT_PART ? vbytes - g_bd.up_vbytes : BD_VERT_PART;

                g->glBufferSubData(GL_ARRAY_BUFFER, (GLintptr)g_bd.up_vbytes, (GLsizeiptr)n, (const char *)sc->v + g_bd.up_vbytes);
                g_bd.up_vbytes += n;
            } while (g_bd.up_vbytes < vbytes && bw_clock_ns() - t0 < budget_ns);
            if (g_bd.up_vbytes < vbytes) {
                return 0;               /* (more of them in the next call) */
            }
        } else {
            g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)vbytes, sc->v, GL_STATIC_DRAW);
        }
#endif
        g->glEnableVertexAttribArray(0);
        g->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(BmapVertex),
                                 (void *)offsetof(BmapVertex, x));
        g->glEnableVertexAttribArray(1);
        g->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(BmapVertex),
                                 (void *)offsetof(BmapVertex, u));
        g->glEnableVertexAttribArray(2);
        g->glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE,
                                 sizeof(BmapVertex),
                                 (void *)offsetof(BmapVertex, r));
        g_bd.up_verts = 1;
        if (slow) {
            fprintf(stderr, "slow: backdrop upload: the bounds, the pieces and %.1f MB of vertices %.1f ms\n",
                    (double)sc->nv * sizeof(BmapVertex) / 1e6, (double)(bw_clock_ns() - t0) / 1e6);
        }
        if (budget_ns != 0 && g_bd.up_tex < sc->nt) {
            return 0;                   /* (the textures in the calls after this one) */
        }
    }
    if (g_bd.up_tex < sc->nt) {
        const unsigned first = g_bd.up_tex;

#if !defined(__vita__)
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);      /* (vitaGL knows no such parameter: an error there) */
#endif
        while (g_bd.up_tex < sc->nt && (budget_ns == 0 || g_bd.up_tex == first || bw_clock_ns() - t0 < budget_ns)) {
            g_bd.tex[g_bd.up_tex] = backdrop_tex(sc, g_bd.up_tex);
            g_bd.up_tex++;
        }
        if (slow) {
            fprintf(stderr, "slow: backdrop upload: textures %u to %u of %u, %.1f ms, %.1f of them in glTexImage2D%s\n", first,
                    g_bd.up_tex, sc->nt, (double)(bw_clock_ns() - t0) / 1e6, (double)g_bd_send_ns / 1e6,
                    budget_ns == 0 ? " (all at once: the scene is on show)" : "");
        }
        if (g_bd.up_tex < sc->nt) {
            return 0;                   /* (more textures in the next call) */
        }
    }
    g_bd.scene = sc;
    g_bd.gen = gen;
    g_bd.up_scene = NULL;
    return 1;
}

/* What the draws of one backdrop_draw last sent: a value that stays is not
 * sent again (a battle map has hundreds of draws a pass, most with the same
 * texture, cull face and uniforms as the one before), so each draw sees the
 * same GL state with fewer calls.  A float is compared by its bits.  `have`
 * holds a BD_SENT_ bit for each value sent so far in this call. */
enum {
    BD_SENT_CULL = 1 << 0, BD_SENT_TEX = 1 << 1, BD_SENT_TEX_ON = 1 << 2, BD_SENT_BB = 1 << 3,
    BD_SENT_GRASS = 1 << 4, BD_SENT_PIVOT = 1 << 5, BD_SENT_LIFT = 1 << 6, BD_SENT_ALPHA = 1 << 7,
    BD_SENT_CUT = 1 << 8, BD_SENT_CUT_HI = 1 << 9
};

typedef struct BdSent {
    unsigned have;
    int cull;           /* 0 off, 1 back, 2 front */
    GLuint tex;
    GLint tex_on, bb, grass;
    float pivot[3], lift, alpha, cut, cut_hi;
    /* The draw held back (0 none, 1 vertices, 2 indices): the next draw with
     * the same state whose range starts where this one ends joins it.  One
     * call draws the triangles in the same order as two, so depth, blending
     * and the stencil see the same sequence.  Sent before any state changes
     * (bd_flush). */
    int held;
    unsigned held_first, held_count;
} BdSent;

static void bd_flush(BdSent *st)
{
    if (st->held == 1) {
        draw_tris((GLint)st->held_first, (GLsizei)st->held_count);
    } else if (st->held == 2) {
#if defined(__vita__)
        /* (the ordered copy of the see-through parts is the bound vertex buffer: backdrop_draw) */
        draw_tris((GLint)st->held_first, (GLsizei)st->held_count);
#else
        glDrawElements(GL_TRIANGLES, (GLsizei)st->held_count, GL_UNSIGNED_INT,
                       (const void *)((size_t)st->held_first * sizeof(GLuint)));
#endif
    }
    st->held = 0;
}

/* A draw of `count` vertices (kind 1) or indices (kind 2) from `first`. */
static void bd_draw_range(BdSent *st, int kind, unsigned first, unsigned count)
{
    if (st->held == kind && st->held_first + st->held_count == first) {
        st->held_count += count;
        return;
    }
    bd_flush(st);
    st->held = kind;
    st->held_first = first;
    st->held_count = count;
}

static void bd_send_1f(EidosGl *g, BdSent *st, unsigned bit, GLint loc, float *last, float v)
{
    if (!(st->have & bit) || memcmp(last, &v, sizeof v) != 0) {
        bd_flush(st);
        g->glUniform1f(loc, v);
        *last = v;
        st->have |= bit;
    }
}

static void bd_send_1i(EidosGl *g, BdSent *st, unsigned bit, GLint loc, GLint *last, GLint v)
{
    if (!(st->have & bit) || *last != v) {
        bd_flush(st);
        BD_SWITCH(g, loc, v);
        *last = v;
        st->have |= bit;
    }
}

/* The depth cleared over the Pokemon's boxes (bd_front_box). */
static void front_depth_clear(BdView *v)
{
    const float w = (float)g_bd.view_w, h = (float)g_bd.view_h;     /* (the frame's viewport, which render_into set) */
    float box[4];

    if (!bd_front_box(v, g_bd.view_w, g_bd.view_h, box)) {
        return;
    }
    glEnable(GL_SCISSOR_TEST);
    glScissor((GLint)floorf((box[0] * 0.5f + 0.5f) * w), (GLint)floorf((box[1] * 0.5f + 0.5f) * h),
              (GLsizei)ceilf((box[2] - box[0]) * 0.5f * w) + 2, (GLsizei)ceilf((box[3] - box[1]) * 0.5f * h) + 2);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);
    glDisable(GL_SCISSOR_TEST);
}

#if !defined(__vita__)
/* The map's program for a pass: the one with the shadows of the sun or the moon where the frame has them, with what it
 * needs sent (1), or the plain one (0). */
static int backdrop_light(EidosGl *g, const G3dBackdrop *b);
static void sun_sort(EidosGl *g, int sort);

/* How a draw is shaded: 1 grass, 3 loose grass, 2 a picture with holes, 0 all else. */
static int sun_sort_of(const BmapDraw *d)
{
    return d->tall > 0.0f ? 3 : d->grass || d->leafy ? 1 : d->holes || d->billboard ? 2 : 0;
}
#endif

/* A range of a leaf pass's draw (bd_leaves), at its own depth or whole at one. */
static void gl_leaf_range(void *ctx, unsigned first, unsigned count, float at)
{
    (void)ctx;
    if (at >= 0.0f) {
        glDepthRange((double)at, (double)at);
    }
    draw_tris((GLint)first, (GLsizei)count);
    if (at >= 0.0f) {
        glDepthRange(0.0, 1.0);
    }
}

/* The sky pass: the cloud dome first, blended over the clear colour, writing no depth (all the map draws over it;
 * bd_sky). */
static void backdrop_sky(EidosGl *g, const BdView *v, const float su[3], const float sv[3], const float sky[4], float alpha)
{
    static const float m[6] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    const BmapScene *sc = v->sc;
    int i;

    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    glBindTexture(GL_TEXTURE_2D, g_bd.tex[sc->sky_tex]);
    if (g_bd.es2) {
        /* (the dome's own program: everything it reads is sent to it) */
        g->glUseProgram(g_bd.sky.prog);
        for (i = 0; i < 4; i++) {
            g->glUniform4f(g_bd.sky.u_r[i], v->r[i][0], v->r[i][1], v->r[i][2], v->r[i][3]);
        }
        g->glUniform3fv(g_bd.sky.u_eye, 1, v->b->eye);
        g->glUniform3fv(g_bd.sky.u_pivot, 1, m + 1);    /* (0, 0, 0) */
        g->glUniform1i(g_bd.sky.u_texture, 0);
        g->glUniform3fv(g_bd.sky.u_uv0, 1, m);
        g->glUniform3fv(g_bd.sky.u_uv1, 1, m + 3);
        GL_SWITCH(g, g_bd.sky.u_bb, 0);
        g->glUniform1f(g_bd.sky.u_lift, 0.0f);
        g->glUniform1f(g_bd.sky.u_alpha, alpha);
        g->glUniform4f(g_bd.sky.u_sky, sky[0], sky[1], sky[2], sky[3]);
        g->glUniform3fv(g_bd.sky.u_skyu, 1, su);
        g->glUniform3fv(g_bd.sky.u_skyv, 1, sv);
        g->glUniform2f(g_bd.sky.u_texsize, (float)sc->t[sc->sky_tex].w, (float)sc->t[sc->sky_tex].h);
        draw_tris((GLint)sc->sky_first, (GLsizei)sc->sky_count);
        g->glUseProgram(g_bd.prog);
    } else {
        BD_SWITCH(g, g_bd.u_tex, 1);
        g->glUniform3fv(g_bd.u_uv0, 1, m);
        g->glUniform3fv(g_bd.u_uv1, 1, m + 3);
        BD_SWITCH(g, g_bd.u_bb, 0);
        BD_SWITCH(g, g_bd.u_grass, 0);
        g->glUniform1f(g_bd.u_lift, 0.0f);
        g->glUniform1f(g_bd.u_alpha, alpha);
        g->glUniform4f(g_bd.u_sky, sky[0], sky[1], sky[2], sky[3]);
        g->glUniform3fv(g_bd.u_skyu, 1, su);
        g->glUniform3fv(g_bd.u_skyv, 1, sv);
        draw_tris((GLint)sc->sky_first, (GLsizei)sc->sky_count);
        g->glUniform4f(g_bd.u_sky, 0.0f, 0.0f, 0.0f, 0.0f);
    }
}

/* (the spot editor's views) the hand-made grass over each Pokemon, leaf by leaf and ring by ring:
 * a leaf is laid whole over a Pokemon or not at all.  While the Pokemon stands outside a ring's reach,
 * the whole ring goes by its bush's heart (nearer the eye than the Pokemon: over it).  While it stands
 * inside the reach, a leaf of that ring is over it when the leaf reaches past it toward the eye (its tip
 * nearer the eye than the Pokemon's feet). */
static void backdrop_leaf_pass(EidosGl *g, const G3dBackdrop *b)
{
    const BmapScene *sc = (const BmapScene *)b->scene;
    static const float id[6] = { 1.0f, 0.0f, 0.0f, 0.0f, 1.0f, 0.0f };
    static GLuint *lidx;
    static unsigned lcap;
    static GLuint lbo;
    unsigned pi, li;

    if (lbo == 0) {
        g->glGenBuffers(1, &lbo);
    }
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glDisable(GL_CULL_FACE);
    BD_SWITCH(g, g_bd.u_leaf, 1);
    BD_SWITCH(g, g_bd.u_bb, 0);
    g->glUniform1f(g_bd.u_lift, 0.0f);
    g->glUniform1f(g_bd.u_cut, 0.5f);
    g->glUniform1f(g_bd.u_cut_hi, 2.0f);
    g->glUniform3fv(g_bd.u_uv0, 1, id);
    g->glUniform3fv(g_bd.u_uv1, 1, id + 3);
    g->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, lbo);
    for (pi = 0; pi < b->n_poke && pi < G3D_BACKDROP_SPRITES; pi++) {
        const float *pp = b->poke[pi];
        float cx = b->eye[0] - pp[0], cz = b->eye[2] - pp[2];
        const float cl = sqrtf(cx * cx + cz * cz);

        if (pp[3] <= 0.0f || cl < 1e-3f) {      /* (a shield is never covered) */
            continue;
        }
        cx /= cl;
        cz /= cl;
        BD_SWITCH(g, g_bd.u_only, (GLint)pi);
        for (li = 0; li < sc->n_leaf;) {
            const unsigned di = sc->leaf[li].draw;
            const BmapDraw *d = di < sc->nd ? &sc->d[di] : NULL;
            unsigned n = 0;

            for (; li < sc->n_leaf && sc->leaf[li].draw == di; li++) {
                const BmapLeaf *lf = &sc->leaf[li];
                const float hx = lf->heart[0] - pp[0], hz = lf->heart[1] - pp[2];
                const float val = sqrtf(hx * hx + hz * hz) > lf->reach
                                      ? hx * cx + hz * cz
                                      : (lf->tip[0] - pp[0]) * cx + (lf->tip[2] - pp[2]) * cz;
                unsigned k;

                /* (not over it; or too far to the side of the line from the eye to stand over its picture) */
                if (val <= 0.0f || lf->count == 0u || lf->first + lf->count > sc->nv
                    || fabsf(hz * cx - hx * cz) > pp[3] + lf->reach + 1.0f) {
                    continue;
                }
                if (n + lf->count > lcap) {
                    const unsigned nc = (n + lf->count) * 2u + 4096u;
                    GLuint *ni = (GLuint *)realloc(lidx, nc * sizeof *ni);

                    if (ni == NULL) {
                        continue;
                    }
                    lidx = ni;
                    lcap = nc;
                }
                for (k = 0; k < lf->count; k++) {
                    lidx[n++] = lf->first + k;
                }
            }
            if (n == 0u || d == NULL) {
                continue;
            }
            if (d->tex >= 0 && (unsigned)d->tex < g_bd.n_tex) {
                glBindTexture(GL_TEXTURE_2D, g_bd.tex[d->tex]);
                BD_SWITCH(g, g_bd.u_tex, 1);
            } else {
                BD_SWITCH(g, g_bd.u_tex, 0);
            }
            BD_SWITCH(g, g_bd.u_grass, d->grass);
            g->glUniform1f(g_bd.u_alpha, (float)d->alpha / 31.0f);
            g->glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * sizeof *lidx), lidx, GL_STREAM_DRAW);
            glDrawElements(GL_TRIANGLES, (GLsizei)n, GL_UNSIGNED_INT, (const void *)0);
        }
    }
    BD_SWITCH(g, g_bd.u_leaf, 0);
    BD_SWITCH(g, g_bd.u_only, -1);
    g->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_bd.ibo);
}

/* The see-through parts in this eye's order, on the GPU (the back and the front pass share it). */
static void bd_pieces_sort_up(EidosGl *g, const BmapScene *sc, const float eye[3])
{
    BdPieces *p = &g_bd.pieces;

    if (!bd_pieces_sort(p, eye)) {
        return;
    }
#if defined(__vita__)
    /* The Vita draws no indexed triangles here: with the order as a list of 32-bit indices (in a buffer
     * or handed over directly) the see-through parts came out as random triangles, frame by frame
     * (Vita3K, 2026-12-01), and the map was right in every frame without them.  There the parts'
     * vertices themselves go up in the order, as a second vertex buffer, and bd_flush draws arrays from
     * it at the same places the indices have. */
    if (p->n_idx > g_bd.pv_cap) {
        BmapVertex *nv_ = (BmapVertex *)realloc(g_bd.pv, (size_t)p->n_idx * sizeof *nv_);

        if (nv_ != NULL) {
            g_bd.pv = nv_;
            g_bd.pv_cap = p->n_idx;
        }
    }
    if (g_bd.pv != NULL && p->n_idx <= g_bd.pv_cap) {
        unsigned q;

        for (q = 0; q < p->n_idx; q++) {
            g_bd.pv[q] = sc->v[p->idx[q]];
        }
        if (g_bd.pvbo == 0) {
            g->glGenBuffers(1, &g_bd.pvbo);
        }
        g->glBindBuffer(GL_ARRAY_BUFFER, g_bd.pvbo);
        g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)p->n_idx * sizeof *g_bd.pv), g_bd.pv, GL_STREAM_DRAW);
    }
#else
    (void)sc;
    g->glBindVertexArray(g_bd.vao);         /* (the index buffer's place is in it) */
    g->glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, g_bd.ibo);
    g->glBufferData(GL_ELEMENT_ARRAY_BUFFER, (GLsizeiptr)((size_t)p->n_idx * sizeof *p->idx), p->idx, GL_STREAM_DRAW);
#endif
}

static struct {
    GLuint prog;
    int tried;
    GLint u_r[4], u_eye, u_uv0, u_dir, u_core, u_rim, u_look;
} g_disc;

/* The sun or the moon, before the clouds, which lie over it, and all of the map; it writes no depth. */
static void backdrop_disc(EidosGl *g, const BdView *v)
{
    static const float m[3] = { 1.0f, 0.0f, 0.0f };
    const G3dBackdrop *b = v->b;
    int i;

    if (b->disc.cells == 0u || g_bd.es2) {
        return;
    }
    if (!g_disc.tried) {
        g_disc.tried = 1;
        g_disc.prog = eidos_gl_compile_program(g, k_vsb, k_fsdisc);
        for (i = 0; g_disc.prog != 0 && i < 4; i++) {
            char nm[8];

            snprintf(nm, sizeof nm, "u_r%d", i);
            g_disc.u_r[i] = g->glGetUniformLocation(g_disc.prog, nm);
        }
        if (g_disc.prog != 0) {
            g_disc.u_eye = g->glGetUniformLocation(g_disc.prog, "u_eye");
            g_disc.u_uv0 = g->glGetUniformLocation(g_disc.prog, "u_uv0");
            g_disc.u_dir = g->glGetUniformLocation(g_disc.prog, "u_dir");
            g_disc.u_core = g->glGetUniformLocation(g_disc.prog, "u_core");
            g_disc.u_rim = g->glGetUniformLocation(g_disc.prog, "u_rim");
            g_disc.u_look = g->glGetUniformLocation(g_disc.prog, "u_look");
        }
    }
    if (g_disc.prog == 0) {
        return;
    }
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);
    g->glUseProgram(g_disc.prog);
    for (i = 0; i < 4; i++) {
        g->glUniform4f(g_disc.u_r[i], v->r[i][0], v->r[i][1], v->r[i][2], v->r[i][3]);
    }
    g->glUniform3fv(g_disc.u_uv0, 1, m);
    g->glUniform3fv(g_disc.u_eye, 1, b->eye);
    g->glUniform3fv(g_disc.u_dir, 1, b->disc.dir);
    g->glUniform4f(g_disc.u_core, b->disc.core[0], b->disc.core[1], b->disc.core[2], b->disc.alpha);
    g->glUniform3fv(g_disc.u_rim, 1, b->disc.rim);
    {
        const float look[3] = { b->disc.cell, (float)b->disc.cells, b->disc.moon ? 1.0f : 0.0f };

        g->glUniform3fv(g_disc.u_look, 1, look);
    }
    draw_tris((GLint)v->sc->sky_first, (GLsizei)v->sc->sky_count);
    g->glUseProgram(g_bd.prog);
}

/* One pass over the map (plat_g3d.h's BD_ passes).  The frame's framebuffer is bound and cleared. */
static void backdrop_draw(EidosGl *g, const G3dBackdrop *b, int what)
{
    const BmapScene *sc = (const BmapScene *)b->scene;
    BdView v;
    BdWalk walk;
    BdStep step;
    unsigned i;
    int leaf_pass, uv_set = 1, sun = 0, sorted_as = -1;
    BdSent sent;

    /* (es2: no program for the spot editor's pass) */
    if (g_bd.prog == 0 || sc == NULL || sc->nv == 0 || (g_bd.es2 && b->front_only)) {
        return;
    }
    if (g_bd.scene != sc || g_bd.gen != b->scene_gen) {
        if (!backdrop_upload(g, sc, b->scene_gen, 0)) {
            return;
        }
    }
    bd_pieces_sort_up(g, sc, b->eye);
    bd_view(&v, b, &g_bd.pieces, what, SDL_GetTicks());
    if (g_bd.es2) {
        backdrop_use(g, b->n_clear > G3D_BACKDROP_CLEAR ? G3D_BACKDROP_CLEAR : b->n_clear);
    }
#if !defined(__vita__)
    sun = backdrop_light(g, b);
#endif
    g->glUseProgram(g_bd.prog);
    g->glBindVertexArray(g_bd.vao);
    g->glBindBuffer(GL_ARRAY_BUFFER, g_bd.vbo);
#if defined(__vita__)
    g_bd.from_parts = 1;
    g_bd.part_on = -1;
    /* (the layout again at every draw, with the buffer that holds its vertices (backdrop_part): with it set once at
     * the upload, as the vertex array object keeps it elsewhere, the scene was right for its first frames and random
     * triangles after: Vita3K, 2026-12-01) */
    g_bd_gl = g;
    backdrop_part(0);
#endif
    for (i = 0; i < 4; i++) {
        g->glUniform4f(g_bd.u_r[i], v.r[i][0], v.r[i][1], v.r[i][2], v.r[i][3]);
    }
    g->glUniform3fv(g_bd.u_eye, 1, b->eye);
    g->glUniform1f(g_bd.u_steep, BMAP_STEEP((const BmapScene *)b->scene));
    g->glUniform4fv(g_bd.u_dark, 1, ((const BmapScene *)b->scene)->dark);
    g->glUniform1f(g_bd.u_least, ((const BmapScene *)b->scene)->dark_least);
    BD_SWITCH(g, g_bd.u_nclr, (GLint)(b->n_clear > G3D_BACKDROP_CLEAR ? G3D_BACKDROP_CLEAR : b->n_clear));
    if (g_bd.es2) {
        if (g_bd.n_clr > 0u) {
            /* k_fsb's `mid`, summed in its order: the middle of the Pokemon (not the shields, whose height is
             * negative), or the camera's target with none */
            float mid[3] = { 0.0f, 0.0f, 0.0f }, nm = 0.0f;

            for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
                if (b->poke[i][3] > 0.0f) {
                    mid[0] += b->poke[i][0];
                    mid[1] += b->poke[i][1];
                    mid[2] += b->poke[i][2];
                    nm += 1.0f;
                }
            }
            if (nm > 0.0f) {
                mid[0] /= nm;
                mid[1] /= nm;
                mid[2] /= nm;
            } else {
                memcpy(mid, b->target, sizeof mid);
            }
            g->glUniform3fv(g_bd.u_mid, 1, mid);
            g->glUniform4fv(g_bd.u_clr, (GLsizei)g_bd.n_clr, &b->clear[0][0]);
        }
    } else {
        BD_SWITCH(g, g_bd.u_front, v.front);
        BD_SWITCH(g, g_bd.u_npoke, (GLint)(b->n_poke > G3D_BACKDROP_SPRITES ? G3D_BACKDROP_SPRITES : b->n_poke));
        g->glUniform4fv(g_bd.u_poke, G3D_BACKDROP_SPRITES, &b->poke[0][0]);
        g->glUniform4fv(g_bd.u_clr, G3D_BACKDROP_CLEAR, &b->clear[0][0]);
        g->glUniform3fv(g_bd.u_foc, 1, b->target);
        BD_SWITCH(g, g_bd.u_leaf, 0);
        g->glUniform1f(g_bd.u_tint, gpu_env(GPU_ENV_FRONT_TINT) != NULL ? 0.75f : 0.0f);   /* (research) */
        BD_SWITCH(g, g_bd.u_only, -1);
    }
    {
        float fk[4], fk2[4], fc[4];

        bd_fog(&v, fk, fk2, fc);
        g->glUniform4fv(g_bd.u_fog, 1, fk);
        g->glUniform4fv(g_bd.u_fog2, 1, fk2);
        g->glUniform4fv(g_bd.u_fogc, 1, fc);
    }
    g->glActiveTexture(GL_TEXTURE0);
    g->glUniform1i(g_bd.u_texture, 0);
    glDisable(GL_STENCIL_TEST);
    if (v.front == 1 || what == BD_LEAVES) {
        front_depth_clear(&v);
    }
    if (v.front == 3) {
        /* the game's sprites wrote the depth of their places (bd_sprite_depths): the map nearer than a sprite
         * hid it in the ordinary test; this pass lays the see-through map again where it is nearer than what
         * the game drew, over the game's pixels only */
        glEnable(GL_STENCIL_TEST);
        glStencilFunc(GL_EQUAL, STENCIL_GAME, STENCIL_GAME);
        glStencilOp(GL_KEEP, GL_KEEP, GL_KEEP);
    }
    if (v.leaf_fix) {
        glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    }
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(0.0f, 1.0f); /* no slope term: it pushed far, grazing triangles over the near map */
#if !defined(__vita__)
    g->glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
#endif
    {
        float su[3], sv[3], sky[4], alpha;

        if (bd_sky(&v, su, sv, sky, &alpha)) {
            backdrop_disc(g, &v);
            backdrop_sky(g, &v, su, sv, sky, alpha);
        }
    }
    leaf_pass = v.front == 1 && sc->n_leaf > 0u && sc->leaf != NULL && bmap_leaf_rule();
    v.skip_leafy = leaf_pass;
    memset(&walk, 0, sizeof walk);
    sent.have = 0;
    sent.held = 0;
    for (walk.pass = bd_first_pass(&v); walk.pass <= bd_last_pass(&v); walk.pass++) {
        bd_flush(&sent);
        if (walk.pass == 1) {
            glEnable(GL_BLEND);
            g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                                   GL_ONE_MINUS_SRC_ALPHA);
            glDepthMask(GL_FALSE);
        } else {
            glDisable(GL_BLEND);
            glDepthMask(GL_TRUE);
        }
#if defined(__vita__)
        if (walk.pass == 1 && g_bd.pieces.n_piece > 0) {
            /* (the pass's draws read the ordered copy) */
            if (g_bd.pvbo == 0) {
                break;
            }
            g_bd.from_parts = 0;
            g->glBindBuffer(GL_ARRAY_BUFFER, g_bd.pvbo);
            g->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, x));
            g->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, u));
            g->glVertexAttribPointer(2, 4, GL_UNSIGNED_BYTE, GL_TRUE, sizeof(BmapVertex), (void *)offsetof(BmapVertex, r));
        }
#endif
        for (walk.i = 0; bd_next(&v, &walk, &step);) {
            const BmapDraw *d = step.d;

            if (walk.pass == 0 && bd_streaks(sc, d)) {
                bd_flush(&sent);
                glDepthMask(GL_FALSE);
            }
            {
                const int cull = step.cull;

                if (!(sent.have & BD_SENT_CULL) || sent.cull != cull) {
                    bd_flush(&sent);
                    if (cull == 0) {
                        glDisable(GL_CULL_FACE);
                    } else {
                        if (!(sent.have & BD_SENT_CULL) || sent.cull == 0) {
                            glEnable(GL_CULL_FACE);
                        }
                        glCullFace(cull == 1 ? GL_BACK : GL_FRONT);
                    }
                    sent.cull = cull;
                    sent.have |= BD_SENT_CULL;
                }
            }
            if (step.tex >= 0) {
                if (!(sent.have & BD_SENT_TEX) || sent.tex != g_bd.tex[step.tex]) {
                    bd_flush(&sent);
                    glBindTexture(GL_TEXTURE_2D, g_bd.tex[step.tex]);
                    sent.tex = g_bd.tex[step.tex];
                    sent.have |= BD_SENT_TEX;
                }
                bd_send_1i(g, &sent, BD_SENT_TEX_ON, g_bd.u_tex, &sent.tex_on, 1);
            } else {
                bd_send_1i(g, &sent, BD_SENT_TEX_ON, g_bd.u_tex, &sent.tex_on, 0);
            }
            if (d->uvanim != 0 || uv_set) {
                bd_flush(&sent);
                g->glUniform3fv(g_bd.u_uv0, 1, step.uv);
                g->glUniform3fv(g_bd.u_uv1, 1, step.uv + 3);
                uv_set = d->uvanim != 0;
            }
            bd_send_1i(g, &sent, BD_SENT_BB, g_bd.u_bb, &sent.bb, step.billboard);
            bd_send_1i(g, &sent, BD_SENT_GRASS, g_bd.u_grass, &sent.grass, d->grass);
            if (!(sent.have & BD_SENT_PIVOT) || memcmp(sent.pivot, d->pivot, sizeof sent.pivot) != 0) {
                bd_flush(&sent);
                g->glUniform3fv(g_bd.u_pivot, 1, d->pivot);
                memcpy(sent.pivot, d->pivot, sizeof sent.pivot);
                sent.have |= BD_SENT_PIVOT;
            }
            bd_send_1f(g, &sent, BD_SENT_LIFT, g_bd.u_lift, &sent.lift, step.lift);
            bd_send_1f(g, &sent, BD_SENT_ALPHA, g_bd.u_alpha, &sent.alpha, step.alpha);
            bd_send_1f(g, &sent, BD_SENT_CUT, g_bd.u_cut, &sent.cut, step.cut);
            bd_send_1f(g, &sent, BD_SENT_CUT_HI, g_bd.u_cut_hi, &sent.cut_hi, step.cut_hi);
#if !defined(__vita__)
            if (sun && (sun_sort_of(d) | (walk.pass == 1 && (d->painted == 1u || d->painted == 2u)) << 4) != sorted_as) {
                bd_flush(&sent);
                sorted_as = sun_sort_of(d) | (walk.pass == 1 && (d->painted == 1u || d->painted == 2u)) << 4;
                sun_sort(g, sorted_as);
            }
#endif
            if (step.leaves) {
                bd_flush(&sent);
                bd_leaves(&v, &step, gl_leaf_range, NULL);
            } else {
                bd_draw_range(&sent, step.sorted ? 2 : 1, step.first, step.count);
            }
        }
    }
    bd_flush(&sent);
    if (v.leaf_fix) {
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
    (void)sun;
    (void)sorted_as;
    if (leaf_pass) {
#if !defined(__vita__)
        if (sun) {
            sun_sort(g, 1);
        }
#endif
        backdrop_leaf_pass(g, b);
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glDisable(GL_CULL_FACE);
    glDisable(GL_POLYGON_OFFSET_FILL);
#if !defined(__vita__)
    g->glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
#endif
}

/*
 * The program of the game's polygons, twice.  A shader that writes the depth
 * keeps the GPU from leaving out hidden pixels before it runs, so only the
 * frames that need the write have it (g_p3[0]): one with battle sprites, which
 * stand at the depth of their place, and a w-buffered one.  The others take
 * g_p3[1], whose depth is the polygon's own, the same value.  One program a
 * frame, so its polygons' depths are all made the same way.  With 4 samples a
 * pixel the depth is then each sample's own, not the pixel's middle: the edges
 * where two surfaces meet are blended.  g_p3[1].prog is 0 on the Vita (its one
 * program writes no depth) and where it did not compile.
 */
#define P3D_UNIFORMS(X) \
    X(u_mode, "u_mode") \
    X(u_alpha5, "u_alpha5") \
    X(u_tex3, "u_tex") \
    X(u_texture, "u_texture") \
    X(u_texsize3, "u_texsize") \
    X(u_wrap, "u_wrap") \
    X(u_range, "u_range") \
    X(u_alpharef, "u_alpharef") \
    X(u_toon, "u_toon") \
    X(u_highlight, "u_highlight") \
    X(u_toontab, "u_toontab") \
    X(u_front, "u_front") \
    X(u_back, "u_back") \
    X(u_wbuf, "u_wbuf") \
    X(u_zover, "u_zover") \
    X(u_zref, "u_zref") \
    X(u_sfog, "u_sfog") \
    X(u_pass, "u_pass") \
    X(u_id, "u_id") \
    X(u_cap, "u_cap") \
    X(u_captex, "u_captex") \
    X(u_capoff, "u_capoff") \
    X(u_capmap, "u_capmap") \
    X(u_capsx, "u_capsx") \
    X(u_sunmap, "u_sunmap") \
    X(u_shade, "u_shade") \
    X(u_lit, "u_lit") \
    X(u_unit, "u_unit") \
    X(u_edge, "u_edge") \
    X(u_mapx, "u_mapx") \
    X(u_mapz, "u_mapz") \
    X(u_faint, "u_faint") \
    X(u_painted, "u_painted") \
    X(u_esr_on, "u_esr_on") \
    X(u_esr_alb, "u_esr_alb") \
    X(u_esr_nrm, "u_esr_nrm") \
    X(u_esr_spill, "u_esr_spill") \
    X(u_esr_lcal, "u_esr_lcal") \
    X(u_esr_ldyn, "u_esr_ldyn") \
    X(u_esr_params, "u_esr_params") \
    X(u_esr_light, "u_esr_light") \
    X(u_esr_shadow, "u_esr_shadow") \
    X(u_esr_deep, "u_esr_deep") \
    X(u_esr_rim, "u_esr_rim") \
    X(u_esr_key, "u_esr_key")

typedef struct P3dProgram {
    GLuint prog;
#define P3D_FIELD(field, name) GLint field;
    P3D_UNIFORMS(P3D_FIELD)
#undef P3D_FIELD
    GLint u_sunk, u_sunk2, u_sunk3, u_sunk4, u_sunk5, u_foot, u_over, u_deeper, u_overedge, u_cast, u_deep, u_slope;     /* (-1 but in SUNK's) */
} P3dProgram;

/* 0 and 1; 2 and 3: the same two with the shadows of the sun or the moon, for the frames that have them;
 * 4 and 5: without and with those shadows, for a battle with a sprite under the surface it stands on (SUNK, sunk.h).
 * g_p3_esr[0..5]: separate #define ESR variants so base battle/field polygons suffer zero register pressure. */
static P3dProgram g_p3[6];
static P3dProgram g_p3_esr[6];
static int g_p3_idx;
static int g_p3_is_esr;
static const P3dProgram *g_p3_on = &g_p3[0];

static void p3d_take(EidosGl *g, P3dProgram *p, GLuint prog)
{
    memset(p, 0, sizeof *p);
    p->prog = prog;
    if (prog != 0) {
#define P3D_FIELD(field, name) p->field = g->glGetUniformLocation(prog, name);
        P3D_UNIFORMS(P3D_FIELD)
#undef P3D_FIELD
        p->u_sunk = g->glGetUniformLocation(prog, "u_sunk");
        p->u_sunk2 = g->glGetUniformLocation(prog, "u_sunk2");
        p->u_sunk3 = g->glGetUniformLocation(prog, "u_sunk3");
        p->u_sunk4 = g->glGetUniformLocation(prog, "u_sunk4");
        p->u_sunk5 = g->glGetUniformLocation(prog, "u_sunk5");
        p->u_foot = g->glGetUniformLocation(prog, "u_foot");
        p->u_deep = g->glGetUniformLocation(prog, "u_deep");
        p->u_slope = g->glGetUniformLocation(prog, "u_slope");
        p->u_over = g->glGetUniformLocation(prog, "u_over");
        p->u_cast = g->glGetUniformLocation(prog, "u_cast");
        p->u_deeper = g->glGetUniformLocation(prog, "u_deeper");
        p->u_overedge = g->glGetUniformLocation(prog, "u_overedge");
    }
}

/* The program for a frame; own_depth: none of its polygons needs the write; sun: it has the sun's shadows; sunk: a sprite
 * is under the surface it stands on. */
static void p3d_bind_prog(EidosGl *g, const P3dProgram *p)
{
    g_p3_on = p;
    g->p3d = p->prog;
#define P3D_FIELD(field, name) g->field = p->field;
    P3D_UNIFORMS(P3D_FIELD)
#undef P3D_FIELD
}

static void p3d_use(EidosGl *g, int own_depth, int sun, int sunk)
{
    g_p3_idx = sunk ? (sun ? 5 : 4) : ((sun ? 2 : 0) + (own_depth && g_p3[sun ? 3 : 1].prog != 0 ? 1 : 0));
    g_p3_is_esr = 0;
    p3d_bind_prog(g, &g_p3[g_p3_idx]);
}

#if !defined(__vita__)
/* A shader with a line said after its version line (fs: one of two texts kept at a time). */
static const char *p3d_source(const char *src, const char *say, int fs)
{
    static char *text[2];
    const char *rest = strchr(src, '\n') + 1;
    const size_t n = strlen(src) + strlen(say) + 1u;
    char *t = (char *)realloc(text[fs], n);

    if (t == NULL) {
        return src;
    }
    text[fs] = t;
    snprintf(t, n, "%.*s%s%s", (int)(rest - src), src, say, rest);
    return t;
}

/* ------------------------------------------------------------------ */
/* The sun's and the moon's shadows (plat_sun.h)                        */
/* ------------------------------------------------------------------ */

#ifndef GL_CONTEXT_PROFILE_MASK
#define GL_CONTEXT_PROFILE_MASK 0x9126
#endif
#ifndef GL_DEPTH_CLAMP
#define GL_DEPTH_CLAMP 0x864F
#endif

static const char *k_vsun =
    "#version 330 core\n"
    "layout(location = 0) in vec3 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "layout(location = 2) in vec4 a_rng;\n"
    "out vec2 v_st;\n"
    "flat out vec4 v_rng;\n"
    "void main() {\n"
    "    v_st = a_st;\n"
    "    v_rng = a_rng;\n"
    "    gl_Position = vec4(a_pos, 1.0);\n"
    "}\n";

static const char *k_fsun =
    "#version 330 core\n"
    "in vec2 v_st;\n"
    "flat in vec4 v_rng;\n"
    "uniform int u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform ivec4 u_wrap;\n"
    "uniform float u_part;\n"           /* under 1: that part of its texels cast (a sprite that fades) */
    "int wrapc(int v, int size, int rep, int flip) {\n"
    "    if (rep == 0) { return clamp(v, 0, size - 1); }\n"
    "    if (flip != 0) {\n"
    "        int k = v & (size * 2 - 1);\n"
    "        return k >= size ? size * 2 - 1 - k : k;\n"
    "    }\n"
    "    return v & (size - 1);\n"
    "}\n"
    "void main() {\n"
    "    ivec2 g = ivec2(gl_FragCoord.xy) & 3;\n"
    "    if (float((g.x * 5 + g.y * 11 + (g.x & g.y) * 4) & 15) + 0.5 > u_part * 16.0) { discard; }\n"
    "    if (u_tex == 1) {\n"
    "        vec2 st = clamp(v_st, v_rng.xy, max(v_rng.xy, v_rng.zw - 0.01)) / 16.0;\n"
    "        ivec2 sz = textureSize(u_texture, 0);\n"
    "        ivec2 at = ivec2(wrapc(int(floor(st.x)), sz.x, u_wrap.x, u_wrap.z),\n"
    "                         wrapc(int(floor(st.y)), sz.y, u_wrap.y, u_wrap.w));\n"
    "        if (texelFetch(u_texture, at, 0).a < 0.5) { discard; }\n"
    "    }\n"
    "}\n";

/*
 * A battle's map as the light sees it: the scene's own vertices, once, and again only when the light has moved or the
 * scene is another.  A level surface casts from a little lower, as in plat_sun.c, but not a leaf of the grass: the
 * lowest lie almost on the ground, which would hide them, so they cast from a little higher; a picture that turns to the
 * camera is turned to the light.  The shadow of a tuft of loose grass, flat as a Pokemon, goes by the same
 * rule as a Pokemon's (plat_sun.c lay): never shorter than it is tall, and turned by the light but never to a line.
 */
static const char *k_vcast =
    "#version 330 core\n"
    "layout(location = 0) in vec3 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "layout(location = 2) in vec4 a_rgb;\n"
    "uniform vec4 u_box[3];\n"
    "uniform vec4 u_way;\n"
    "uniform vec3 u_pivot;\n"
    "uniform int u_bb;\n"
    "uniform vec2 u_foot;\n"           /* BmapDraw.foot, tall */
    "uniform vec2 u_east;\n"           /* the map's east in the battle: the way a tuft is wide */
    "out vec2 v_st;\n"
    "out float v_tag;\n"
    "out vec3 v_pos;\n"
    "void main() {\n"
    "    vec4 p = vec4(a_pos, 1.0);\n"
    "    if (u_foot.y > 0.0) {\n"      /* (leaned so that its shadow lies where the rule wants it) */
    "        vec2 along = u_way.xz / max(u_way.y, 0.01), off = -along / max(length(along), 0.001), north = vec2(u_east.y, -u_east.x);\n"
    "        float turn = 0.49 * dot(off, u_east);\n"     /* (LAID_TURN) */
    "        vec2 lies = u_east * sin(turn) + north * (dot(off, north) < 0.0 ? -cos(turn) : cos(turn));\n"
    "        p.xz += (lies * max(length(along), 1.0) + along) * max(u_foot.x - a_st.y, 0.0) * u_foot.y;\n"
    "        p.xyz += u_way.xyz * u_way.w * 1.5;\n"     /* (a place on the ground looks from a unit up its ray, k_fsb off: the
                                                      * foot of a blade was under that and had no shadow) */
    "    }\n"
    "    if (u_bb > 0) {\n"
    "        vec3 z = normalize(vec3(u_way.x, 0.0, u_way.z)), o = a_pos - u_pivot;\n"
    "        p.xyz = u_pivot + vec3(z.z, 0.0, -z.x) * o.x + vec3(0.0, o.y, 0.0) + z * o.z + u_way.xyz * u_way.w;\n"
    "    }\n"
    "    v_pos = p.xyz;\n"
    "    v_st = a_st;\n"
    "    v_tag = a_rgb.a * 255.0;\n"
    "    gl_Position = vec4(vec3(dot(u_box[0], p), dot(u_box[1], p), dot(u_box[2], p)) * 2.0 - 1.0, 1.0);\n"
    "}\n";

static const char *k_fcast =
    "#version 330 core\n"
    "in vec2 v_st;\n"
    "in float v_tag;\n"
    "in vec3 v_pos;\n"
    "uniform int u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform vec4 u_clr[32];\n"
    "uniform int u_nclr;\n"
    "uniform vec4 u_unit;\n"
    "uniform vec4 u_way;\n"
    "uniform int u_leaf;\n"
    "void main() {\n"
    "    vec3 n = cross(dFdx(v_pos), dFdy(v_pos));\n"      /* (before any `discard`, as s_px) */
    BD_TREES_OUT
    "    if (u_tex == 1 && texture(u_texture, v_st).a < 0.5) { discard; }\n"
    "    float up = abs(n.y) / max(length(n), 1e-20);\n"
    "    gl_FragDepth = clamp(gl_FragCoord.z + (u_leaf == 1 ? -u_way.w * u_unit.z : up > 0.9 ? 2.0 / u_unit.w * u_unit.z : 0.0), 0.0, 1.0);\n"
    "}\n";

/* What the static pictures were drawn with: the same again needs no drawing. */
typedef struct SunCast {
    const void *scene;
    unsigned gen;
    int mount;
    float dir[3];
    unsigned n_out;
    float out[G3D_BACKDROP_CLEAR][4];   /* the trees left out */
} SunCast;

/* A depth picture and its framebuffer. */
typedef struct SunPicture {
    GLuint fbo, map;
} SunPicture;

static struct {
    GLuint prog, fbo, map, vao, vbo;    /* the light's picture, and what draws it */
    GLint u_tex, u_texture, u_wrap, u_part;
    GLuint vao3, vbo_recv;              /* the frame's polygons with their places in it */
    unsigned recv_serial;
    int recv_ok;
    SunFrame frame;
    /* a battle on the real map: */
    int battle;                         /* the frame is one, with a light */
    GLuint cast;                        /* what draws the map's casters, */
    struct { GLint box, way, pivot, bb, tex, texture, clr, nclr, unit, leaf, foot, east; } uc;
    SunPicture near_, far_;             /* ... into the near box's, and the other two boxes' (side by side) */
    SunPicture own;                     /* the Pokemon and trainers alone, in the near box */
    int tried;
    SunCast *drawn;
    float reach[6];                     /* the scene's ends */
    unsigned reach_gen;
    struct {                            /* the map's program (g_bd.prog_sun) */
        GLint sunmap, farmap, box, unit, mapx, mapz, tomap, way, shade, lit, edge, faint, ownmap, fade, sort,
              ball, ballst, ballends, ballhow;
    } um;
} g_sun;

/* A depth picture `w` wide, SUN_MAP_SIZE high; 0: it cannot be drawn into. */
static int sun_picture(EidosGl *g, SunPicture *p, GLsizei w)
{
    static const GLenum none[1] = { GL_NONE };
    int ok;

    glGenTextures(1, &p->map);
    glBindTexture(GL_TEXTURE_2D, p->map);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT24, w, SUN_MAP_SIZE, 0, GL_DEPTH_COMPONENT, GL_UNSIGNED_INT, NULL);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    g->glGenFramebuffers(1, &p->fbo);
    g->glBindFramebuffer(GL_FRAMEBUFFER, p->fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, p->map, 0);
    g->glDrawBuffers(1, none);
    glReadBuffer(GL_NONE);              /* (OpenGL 3.3 calls it incomplete without) */
    ok = g->glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return ok;
}

/* The programs of a battle's map; 0: they cannot be made, and battles keep the game's own shadows. */
static int sun_battle_init(EidosGl *g)
{
    if (g_bd.prog_plain == 0) {
        return 0;
    }
    g_sun.cast = eidos_gl_compile_program(g, k_vcast, k_fcast);
    g_bd.prog_sun = eidos_gl_compile_program(g, k_vsb, p3d_source(k_fsb, "#define SUN 1\n", 1));
    if (g_sun.cast == 0 || g_bd.prog_sun == 0) {
        return 0;
    }
#define AT(field, name) g_sun.uc.field = g->glGetUniformLocation(g_sun.cast, name)
    AT(box, "u_box"); AT(way, "u_way"); AT(pivot, "u_pivot"); AT(bb, "u_bb"); AT(tex, "u_tex"); AT(texture, "u_texture");
    AT(clr, "u_clr"); AT(nclr, "u_nclr"); AT(unit, "u_unit"); AT(leaf, "u_leaf"); AT(foot, "u_foot"); AT(east, "u_east");
#undef AT
#define AT(field, name) g_sun.um.field = g->glGetUniformLocation(g_bd.prog_sun, name)
    AT(sunmap, "u_sunmap"); AT(farmap, "u_farmap"); AT(box, "u_box");
    AT(unit, "u_unit"); AT(mapx, "u_mapx"); AT(mapz, "u_mapz"); AT(tomap, "u_tomap"); AT(way, "u_way"); AT(shade, "u_shade");
    AT(lit, "u_lit"); AT(edge, "u_edge"); AT(faint, "u_faint"); AT(ownmap, "u_ownmap");
    AT(fade, "u_fade"); AT(sort, "u_sort"); AT(ball, "u_ball"); AT(ballst, "u_ballst"); AT(ballends, "u_ballends");
    AT(ballhow, "u_ballhow");
#undef AT
    return 1;
}

/* The two programs, the depth picture and its framebuffer; 0: the shadows cannot be drawn here, not even the field's. */
static int sun_init(EidosGl *g)
{
    GLint profile = 0;
    SunPicture one;
    int ok;

    /* Not on OpenGL ES (the phones, the Switch): never run there, and the soft edge reads up to 41 places a pixel. */
    glGetIntegerv(GL_CONTEXT_PROFILE_MASK, &profile);
    if (profile == 0) {                 /* (OpenGL ES 3.0 has no such number and leaves it) */
        return 0;
    }
    p3d_take(g, &g_p3[2], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                   p3d_source(k_fs3, "#define SUN 1\n", 1)));
    p3d_take(g, &g_p3[3], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                   p3d_source(k_fs3, "#define SUN 1\n#define OWN_DEPTH_ONLY 1\n", 1)));
    g_sun.prog = eidos_gl_compile_program(g, k_vsun, k_fsun);
    p3d_take(g, &g_p3[5], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                   p3d_source(k_fs3, "#define SUN 1\n#define SUNK 1\n", 1)));
    p3d_take(g, &g_p3_esr[2], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                       p3d_source(k_fs3, "#define SUN 1\n#define ESR 1\n", 1)));
    p3d_take(g, &g_p3_esr[3], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                       p3d_source(k_fs3, "#define SUN 1\n#define OWN_DEPTH_ONLY 1\n#define ESR 1\n", 1)));
    p3d_take(g, &g_p3_esr[5], eidos_gl_compile_program(g, p3d_source(k_vs3, "#define SUN 1\n", 0),
                                                       p3d_source(k_fs3, "#define SUN 1\n#define SUNK 1\n#define ESR 1\n", 1)));
    if (g_p3[2].prog == 0 || g_sun.prog == 0) {
        return 0;
    }
    g_sun.u_tex = g->glGetUniformLocation(g_sun.prog, "u_tex");
    g_sun.u_texture = g->glGetUniformLocation(g_sun.prog, "u_texture");
    g_sun.u_wrap = g->glGetUniformLocation(g_sun.prog, "u_wrap");
    g_sun.u_part = g->glGetUniformLocation(g_sun.prog, "u_part");
    ok = sun_picture(g, &one, SUN_MAP_SIZE);
    g_sun.fbo = one.fbo;
    g_sun.map = one.map;
    g->glGenVertexArrays(1, &g_sun.vao);
    g->glGenVertexArrays(1, &g_sun.vao3);
    g->glGenBuffers(1, &g_sun.vbo);
    g->glGenBuffers(1, &g_sun.vbo_recv);
    return ok;
}

/* The state both kinds of casters are drawn with. */
static void sun_state(EidosGl *g)
{
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_CULL_FACE);
    glDisable(GL_BLEND);
    glDisable(GL_STENCIL_TEST);
    glEnable(GL_DEPTH_TEST);
    glEnable(GL_DEPTH_CLAMP);
    glDepthMask(GL_TRUE);
    glDepthFunc(GL_LESS);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClearDepth(1.0);
    g->glActiveTexture(GL_TEXTURE0);
}

/* The frame's own casters and its polygons' places in the light's view to the GPU. */
static void sun_send(EidosGl *g)
{
    const SunFrame *f = &g_sun.frame;

    g->glBindVertexArray(g_sun.vao);
    g->glBindBuffer(GL_ARRAY_BUFFER, g_sun.vbo);
    g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)f->n_cast * SUN_CAST_FLOATS * sizeof(float)), f->cast,
                    GL_STREAM_DRAW);
    g->glEnableVertexAttribArray(0);
    g->glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, SUN_CAST_FLOATS * sizeof(float), (void *)0);
    g->glEnableVertexAttribArray(1);
    g->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, SUN_CAST_FLOATS * sizeof(float), (void *)(3 * sizeof(float)));
    g->glEnableVertexAttribArray(2);
    g->glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, SUN_CAST_FLOATS * sizeof(float), (void *)(5 * sizeof(float)));
    g->glBindBuffer(GL_ARRAY_BUFFER, g_sun.vbo_recv);
    g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)f->n_recv * SUN_RECV_FLOATS * sizeof(float)), f->recv,
                    GL_STREAM_DRAW);
}

/* Those casters into the picture that is bound. */
static void sun_polygons(EidosGl *g, const G3dSnapshot *s)
{
    const SunFrame *f = &g_sun.frame;
    unsigned i;
    s32 bound = -2;
    int wrap = -1, tex = -1;

    g->glBindVertexArray(g_sun.vao);
    g->glUseProgram(g_sun.prog);
    g->glActiveTexture(GL_TEXTURE0);
    g->glUniform1i(g_sun.u_texture, 0);
    for (i = 0; i < f->n_run; i++) {
        const SunRun *r = &f->run[i];
        const int textured = r->slot >= 0 && (s->disp3dcnt & 1u) != 0u;

        g->glUniform1f(g_sun.u_part, (float)r->alpha / 31.0f);
        if (tex != textured) {
            g->glUniform1i(g_sun.u_tex, textured);
            tex = textured;
        }
        if (textured && bound != r->slot) {
            glBindTexture(GL_TEXTURE_2D, g->gtex[r->slot]);
            bound = r->slot;
        }
        if (textured && wrap != r->wrap) {
            g->glUniform4i(g_sun.u_wrap, r->wrap & 1, (r->wrap >> 1) & 1, (r->wrap >> 2) & 1, (r->wrap >> 3) & 1);
            wrap = r->wrap;
        }
        glDrawArrays(GL_TRIANGLES, (GLint)r->first, (GLsizei)r->count);
    }
}

/* The scene's ends (battle space), from its draws' spheres. */
static void sun_reach(const BmapScene *sc, unsigned gen)
{
    float *r = g_sun.reach;
    unsigned i, k;

    if (g_sun.reach_gen == gen && r[0] < r[3]) {
        return;
    }
    g_sun.reach_gen = gen;
    for (k = 0; k < 3u; k++) {
        r[k] = 0.0f;
        r[3u + k] = 1.0f;
    }
    for (i = 0; g_bd.pieces.bound != NULL && i < sc->nd; i++) {
        const BdBound *q = &g_bd.pieces.bound[i];

        for (k = 0; q->r < 1e29f && k < 3u; k++) {
            r[k] = fminf(r[k], q->c[k] - q->r);
            r[3u + k] = fmaxf(r[3u + k], q->c[k] + q->r);
        }
    }
}

/* The map's casters into one box's picture. */
static void sun_cast_map(EidosGl *g, const BmapScene *sc, const SunCast *c, const SunBox *box, float scale)
{
    unsigned i;
    int bb = -1, tex = -1, leaf = -1;
    float foot[2] = { -1.0f, -1.0f };
    GLuint bound = 0;

    g->glUniform2f(g_sun.uc.east, cosf(sc->place_a), sinf(sc->place_a));
    g->glUniform4fv(g_sun.uc.box, 3, &box->row[0][0]);
    g->glUniform4fv(g_sun.uc.unit, 1, box->unit);
    g->glUniform4f(g_sun.uc.way, c->dir[0], c->dir[1], c->dir[2], scale);
    for (i = 0; i < sc->nd; i++) {
        const BmapDraw *d = &sc->d[i];
        const int textured = d->tex >= 0 && (unsigned)d->tex < g_bd.n_tex, turned = d->billboard != 0 && d->billboard != 3;

        /* (not what is see-through, nor a painted shadow; nor a picture with holes that runs over its
         * polygons, falling leaves: they would hang still here) */
        if (d->count == 0u || d->first + d->count > sc->nv || d->alpha < 31u || (d->painted & 1u) != 0u
            || (d->uvanim != 0u && d->holes) || (d->mount && c->mount)) {
            continue;
        }
        if (bb != turned) {
            g->glUniform1i(g_sun.uc.bb, turned);
            bb = turned;
        }
        if (turned) {
            g->glUniform3fv(g_sun.uc.pivot, 1, d->pivot);
        }
        if (leaf != (d->grass || d->leafy)) {
            leaf = d->grass || d->leafy;
            g->glUniform1i(g_sun.uc.leaf, leaf);
        }
        if (tex != textured) {
            g->glUniform1i(g_sun.uc.tex, textured);
            tex = textured;
        }
        if (foot[0] != d->foot || foot[1] != d->tall) {
            foot[0] = d->foot;
            foot[1] = d->tall;
            g->glUniform2f(g_sun.uc.foot, foot[0], foot[1]);
        }
        if (textured && bound != g_bd.tex[d->tex]) {
            bound = g_bd.tex[d->tex];
            glBindTexture(GL_TEXTURE_2D, bound);
        }
        draw_tris((GLint)d->first, (GLsizei)d->count);
    }
}

static void sun_picture_free(EidosGl *g, SunPicture *p)
{
    if (p->fbo != 0) {
        g->glDeleteFramebuffers(1, &p->fbo);
        glDeleteTextures(1, &p->map);
    }
    memset(p, 0, sizeof *p);
}

/* The program of the sunk sprites' effects (sunk.h), and a texture for each of their pictures (sunk_pic). */
static struct { GLuint prog, vao, vbo, tex[24]; GLint texture, sunmap, ownmap, unit, shade, high; } g_fx;

/* What the renderer says it draws (hw3d.h); `battles`: the shadows of a battle's map too. */
static void tell_features(const EidosGl *g, int sun, int battles)
{
    g3d_hw_gpu_features((g->pedge != 0 ? G3D_SNAP_EDGE : 0u)
                        | (g->pfog != 0 ? G3D_SNAP_FOG : 0u) | G3D_SNAP_WBUF | (sun ? G3D_SNAP_SUN : 0u)
                        | (sun && battles ? G3D_SNAP_SUNMAP : 0u) | (g_bd.prog != 0 ? G3D_SNAP_BACKDROP : 0u)
                        | (g_p3[4].prog != 0 && g_fx.prog != 0 && (!sun || g_p3[5].prog != 0) ? G3D_SNAP_SUNK : 0u));
}

/* The map in the three boxes, when it is not what they hold already; 0: it cannot be. */
static int sun_map(EidosGl *g, const G3dBackdrop *b, const BmapScene *sc)
{
    const SunFrame *f = &g_sun.frame;
    const unsigned long long t = bw_clock_ns();
    SunCast now;
    unsigned i;

    if (!g_sun.tried) {
        g_sun.tried = 1;
        g_sun.drawn = (SunCast *)calloc(1, sizeof *g_sun.drawn);
        if (g_sun.drawn == NULL || !sun_picture(g, &g_sun.near_, SUN_MAP_SIZE) || !sun_picture(g, &g_sun.far_, 2 * SUN_MAP_SIZE)
            || !sun_picture(g, &g_sun.own, SUN_MAP_SIZE)) {
            free(g_sun.drawn);
            g_sun.drawn = NULL;
            sun_picture_free(g, &g_sun.near_);
            sun_picture_free(g, &g_sun.far_);
            sun_picture_free(g, &g_sun.own);
            while (glGetError() != GL_NO_ERROR) {
            }
            fprintf(stderr, "eidos: no GPU memory for a battle's shadows: battles keep the game's own\n");
            tell_features(g, 1, 0);     /* (from the next frame on) */
        }
    }
    if (g_sun.drawn == NULL) {
        return 0;
    }
    memset(&now, 0, sizeof now);
    now.scene = sc;
    now.gen = b->scene_gen;
    now.mount = bmap_mount_hidden();
    memcpy(now.dir, f->dir, sizeof now.dir);
    for (i = 0; i < b->n_clear && i < G3D_BACKDROP_CLEAR; i++) {
        if (b->clear[i][3] < 0.0f) {
            memcpy(now.out[now.n_out++], b->clear[i], sizeof now.out[0]);
        }
    }
    if (memcmp(&now, g_sun.drawn, sizeof now) == 0) {
        return 1;
    }
    *g_sun.drawn = now;
    g->glUseProgram(g_sun.cast);
    g->glBindVertexArray(g_bd.vao);
    g->glUniform1i(g_sun.uc.texture, 0);
    g->glUniform1i(g_sun.uc.nclr, (GLint)now.n_out);
    g->glUniform4fv(g_sun.uc.clr, G3D_BACKDROP_CLEAR, &now.out[0][0]);
    for (i = 0; i < SUN_BOXES; i++) {
        if (i < 2u) {
            g->glBindFramebuffer(GL_FRAMEBUFFER, i == 0u ? g_sun.near_.fbo : g_sun.far_.fbo);
            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        }
        glViewport(i == 2u ? (GLint)SUN_MAP_SIZE : 0, 0, SUN_MAP_SIZE, SUN_MAP_SIZE);
        glEnable(GL_SCISSOR_TEST);      /* (the two that share a picture) */
        glScissor(i == 2u ? (GLint)SUN_MAP_SIZE : 0, 0, SUN_MAP_SIZE, SUN_MAP_SIZE);
        sun_cast_map(g, sc, &now, &f->box[i], f->scale);
        glDisable(GL_SCISSOR_TEST);
    }
    if (getenv("EIDOS_SUN_TRACE") != NULL) {
        static unsigned n;

        glFinish();
        if (++n % 20u == 1u) {
            fprintf(stderr, "sun: the battle's map drawn for the light in %.2f ms (time %u)\n", (double)(bw_clock_ns() - t) / 1e6, n);
        }
    }
    return 1;
}

/* A battle's frame on the real map: the map as the light sees it, and its Pokemon and trainers alone.  Their pictures are
 * laid flat for the ground only (plat_sun.c, LAID_HIGH): a sprite looks up the map's, or its own would shade its head. */
static int sun_battle(EidosGl *g, const G3dSnapshot *s)
{
    const G3dBackdrop *b = &s->backdrop;
    const BmapScene *sc = (const BmapScene *)b->scene;
    SunFrame *f = &g_sun.frame;

    if (sc == NULL || sc->nv == 0u || g_bd.prog_sun == 0 || g_sun.cast == 0 || g_bd.es2 || b->front_only) {
        return 0;
    }
    if (f->have && f->serial == s->serial) {
        return f->on;
    }
    if ((g_bd.scene != sc || g_bd.gen != b->scene_gen) && !backdrop_upload(g, sc, b->scene_gen, 0)) {
        return 0;
    }
    sun_reach(sc, b->scene_gen);
    if (!sun_battle_frame(f, s, (const float (*)[4])g_bd.pieces.bound, g_sun.reach)) {
        return f->on;
    }
    sun_state(g);
    if (!sun_map(g, b, sc)) {
        glDisable(GL_DEPTH_CLAMP);
        f->on = 0;
        return 0;
    }
    sun_send(g);
    g->glBindFramebuffer(GL_FRAMEBUFFER, g_sun.own.fbo);
    glViewport(0, 0, SUN_MAP_SIZE, SUN_MAP_SIZE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sun_polygons(g, s);
    glDisable(GL_DEPTH_CLAMP);
    return 1;
}

/* The light's picture of the snapshot, once for each; 1: the frame has shadows. */
static int sun_pass(EidosGl *g, const G3dSnapshot *s)
{
    SunFrame *f = &g_sun.frame;

    g_sun.battle = 0;
    if (g_sun.fbo == 0 || !s->sun.valid) {
        return 0;
    }
    if (s->backdrop.valid) {
        g_sun.battle = sun_battle(g, s);
        return g_sun.battle;
    }
    if (!sun_frame(f, s)) {
        return f->on;
    }
    sun_state(g);
    g->glBindFramebuffer(GL_FRAMEBUFFER, g_sun.fbo);
    glViewport(0, 0, SUN_MAP_SIZE, SUN_MAP_SIZE);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    sun_send(g);
    sun_polygons(g, s);
    glDisable(GL_DEPTH_CLAMP);
    return f->on;
}

static void sun_sort(EidosGl *g, int sort)
{
    g->glUniform1i(g_sun.um.sort, sort & 15);
    g->glUniform1f(g_sun.um.fade, (sort & 16) != 0 ? g_sun.frame.painted : 1.0f);
}

static int backdrop_light(EidosGl *g, const G3dBackdrop *b)
{
    const SunFrame *f = &g_sun.frame;
    const int on = g_sun.battle && !g_bd.es2 && !b->front_only;
    const GLuint want = on ? g_bd.prog_sun : g_bd.prog_plain;
    const float no_ball[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
    const struct { GLenum unit; GLuint tex; GLint at; } pic[4] = {
        { GL_TEXTURE6, g_sun.near_.map, g_sun.um.sunmap }, { GL_TEXTURE9, g_sun.far_.map, g_sun.um.farmap },
        { GL_TEXTURE11, g_sun.own.map, g_sun.um.ownmap },
        { GL_TEXTURE12, f->thrown.on ? g->gtex[f->thrown.slot] : 0u, g_sun.um.ball }
    };
    float unit[SUN_BOXES][4], mapx[SUN_BOXES][3], mapz[SUN_BOXES][3], box[SUN_BOXES * 3u][4];
    unsigned i;

    if (g_bd.es2) {
        return 0;
    }
    if (g_bd.prog != want) {
        g_bd.prog = want;
        backdrop_locs(g);
    }
    if (!on) {
        return 0;
    }
    g->glUseProgram(want);
    for (i = 0; i < sizeof pic / sizeof pic[0]; i++) {
        g->glActiveTexture(pic[i].unit);
        glBindTexture(GL_TEXTURE_2D, pic[i].tex);
        g->glUniform1i(pic[i].at, (GLint)(pic[i].unit - GL_TEXTURE0));
    }
    g->glActiveTexture(GL_TEXTURE0);
    for (i = 0; i < SUN_BOXES; i++) {
        memcpy(box[i * 3u], f->box[i].row, sizeof f->box[i].row);
        memcpy(unit[i], f->box[i].unit, sizeof unit[i]);
        memcpy(mapx[i], f->box[i].map[0], sizeof mapx[i]);
        memcpy(mapz[i], f->box[i].map[1], sizeof mapz[i]);
    }
    g->glUniform4fv(g_sun.um.box, SUN_BOXES * 3, box[0]);
    g->glUniform4fv(g_sun.um.unit, SUN_BOXES, unit[0]);
    g->glUniform3fv(g_sun.um.mapx, SUN_BOXES, mapx[0]);
    g->glUniform3fv(g_sun.um.mapz, SUN_BOXES, mapz[0]);
    g->glUniform3fv(g_sun.um.tomap, 2, f->to_map[0]);
    g->glUniform4f(g_sun.um.way, f->dir[0], f->dir[1], f->dir[2], f->scale);
    g->glUniform4fv(g_sun.um.shade, 1, f->shade);
    g->glUniform4fv(g_sun.um.lit, 1, f->lit);
    g->glUniform4fv(g_sun.um.edge, 1, f->edge);
    g->glUniform2f(g_sun.um.faint, f->faint[0], f->faint[1]);
    g->glUniform3fv(g_sun.um.ballst, 2, f->thrown.st[0]);
    g->glUniform4fv(g_sun.um.ballends, 1, f->thrown.ends);
    g->glUniform4fv(g_sun.um.ballhow, 1, f->thrown.on ? f->thrown.how : no_ball);
    return 1;
}

#define SUN_VAO g_sun.vao3

static void sun_free(EidosGl *g)
{
    if (g_sun.prog != 0) {
        g->glDeleteProgram(g_sun.prog);
    }
    if (g_sun.fbo != 0) {
        g->glDeleteFramebuffers(1, &g_sun.fbo);
        glDeleteTextures(1, &g_sun.map);
        g->glDeleteVertexArrays(1, &g_sun.vao);
        g->glDeleteVertexArrays(1, &g_sun.vao3);
        g->glDeleteBuffers(1, &g_sun.vbo);
        g->glDeleteBuffers(1, &g_sun.vbo_recv);
    }
    if (g_sun.cast != 0) {
        g->glDeleteProgram(g_sun.cast);
    }
    sun_picture_free(g, &g_sun.near_);
    sun_picture_free(g, &g_sun.far_);
    sun_picture_free(g, &g_sun.own);
    free(g_sun.drawn);
    sun_frame_free(&g_sun.frame);
    memset(&g_sun, 0, sizeof g_sun);
}
#endif

#if !defined(__vita__)
/* The effects of sunk.h over the frame: pictures at places of the battle, tested against its depth, written nowhere in it. */
static const char *k_vsfx =
    "#version 330 core\n"
    "layout(location = 0) in vec4 a_pos;\n"
    "layout(location = 1) in vec2 a_st;\n"
    "layout(location = 2) in vec4 a_rgba;\n"
    "layout(location = 3) in vec4 a_lie;\n"
    "out vec2 v_st;\n"
    "out vec4 v_rgba;\n"
    "flat out vec4 v_lie;\n"
    "void main() { gl_Position = a_pos; v_st = a_st; v_rgba = a_rgba; v_lie = a_lie; }\n";
static const char *k_fsfx =
    "#version 330 core\n"
    "in vec2 v_st;\n"
    "in vec4 v_rgba;\n"
    "flat in vec4 v_lie;\n"            /* its place in the light's near box (u, v, depth); the fourth 0: no shadow on it */
    "layout(location = 0) out vec4 o;\n"
    "uniform sampler2D u_texture;\n"
    "uniform highp sampler2D u_sunmap;\n"
    "uniform highp sampler2D u_ownmap;\n"     /* (the shadows the Pokemon cast: as the ground takes them, sun_laid) */
    "uniform float u_high;\n"
    "uniform vec4 u_unit;\n"
    "uniform vec4 u_shade;\n"
    "void main() {\n"
    "    vec4 t = texture(u_texture, v_st);\n"
    "    float a = t.a * v_rgba.a;\n"
    "    if (a < 0.02) { discard; }\n"
    "    if (v_lie.w > 0.5) {\n"
    "        float dark = 0.0;\n"
    "        for (int i = 0; i < 9; i++) {\n"
    "            vec2 d = (vec2(float(i % 3), float(i / 3)) - 1.0) * 0.6;\n"
    "            dark += v_lie.z > textureLod(u_sunmap, v_lie.xy + d * u_unit.xy, 0.0).r ? 1.0 / 9.0 : 0.0;\n"
    "        }\n"
    "        for (int i = 0; i < 25; i++) {\n"     /* (a gap of a few units between two feet leaves no light column) */
    "            vec2 d = (vec2(float(i % 5), float(i / 5)) - 2.0) * 1.5;\n"
    "            float h = (v_lie.z - textureLod(u_ownmap, v_lie.xy + d * u_unit.xy, 0.0).r) / u_unit.z * u_high;\n"
    "            if (h > 0.0 && h < 24.0) { dark = 1.0; }\n"
    "        }\n"
    "        t.rgb *= mix(vec3(1.0), u_shade.rgb, u_shade.a * dark);\n"
    "    }\n"
    "    o = vec4(t.rgb * v_rgba.rgb * a, a);\n"
    "}\n";
static void sunk_effects_free(EidosGl *g)
{
    unsigned k;

    for (k = 0; k < sizeof g_fx.tex / sizeof *g_fx.tex; k++) {
        if (g_fx.tex[k] != 0) {
            glDeleteTextures(1, &g_fx.tex[k]);
        }
    }
    if (g_fx.vao != 0) {
        g->glDeleteVertexArrays(1, &g_fx.vao);
        g->glDeleteBuffers(1, &g_fx.vbo);
    }
    if (g_fx.prog != 0) {
        g->glDeleteProgram(g_fx.prog);
    }
    memset(&g_fx, 0, sizeof g_fx);
}
#endif

int eidos_gl3d_init(EidosGl *g)
{
#if !defined(__vita__)
    int sun, battles;
#endif
#if defined(__vita__)
    static const char *const k_attribs[3] = { "a_pos", "a_st", "a_rgb" };

    (void)k_vs3;
    (void)k_fs3;
    p3d_take(g, &g_p3[0], eidos_gl_compile_es2(g, k_vs3_es2, k_fs3_es2, k_attribs, 3u));
#else
    p3d_take(g, &g_p3[0], eidos_gl_compile_program(g, k_vs3, k_fs3));
    p3d_take(g, &g_p3[1], eidos_gl_compile_program(g, k_vs3, p3d_source(k_fs3, "#define OWN_DEPTH_ONLY 1\n", 1)));
    p3d_take(g, &g_p3[4], eidos_gl_compile_program(g, k_vs3, p3d_source(k_fs3, "#define SUNK 1\n", 1)));
    p3d_take(g, &g_p3_esr[0], eidos_gl_compile_program(g, k_vs3, p3d_source(k_fs3, "#define ESR 1\n", 1)));
    p3d_take(g, &g_p3_esr[1], eidos_gl_compile_program(g, k_vs3, p3d_source(k_fs3, "#define OWN_DEPTH_ONLY 1\n#define ESR 1\n", 1)));
    p3d_take(g, &g_p3_esr[4], eidos_gl_compile_program(g, k_vs3, p3d_source(k_fs3, "#define SUNK 1\n#define ESR 1\n", 1)));
    g_fx.prog = eidos_gl_compile_program(g, k_vsfx, k_fsfx);
    if (g_fx.prog != 0) {
        g_fx.texture = g->glGetUniformLocation(g_fx.prog, "u_texture");
        g_fx.sunmap = g->glGetUniformLocation(g_fx.prog, "u_sunmap");
        g_fx.ownmap = g->glGetUniformLocation(g_fx.prog, "u_ownmap");
        g_fx.unit = g->glGetUniformLocation(g_fx.prog, "u_unit");
        g_fx.shade = g->glGetUniformLocation(g_fx.prog, "u_shade");
        g_fx.high = g->glGetUniformLocation(g_fx.prog, "u_high");
    }
#endif
    if (g_p3[0].prog == 0) {
        return -1;
    }
    p3d_use(g, 0, 0, 0);
#if defined(__vita__)
    /* No polygon ID target, so neither pass that reads it; no backdrop
     * program yet.  A frame with the DS's edge marking on is still drawn
     * here, without its outlines, which is what every other system draws
     * with the outline setting at its default (none): the field keeps edge
     * marking on, and left to the CPU rasteriser for it the GPU would draw
     * nothing of the game.  A frame with fog stays on the CPU rasteriser. */
    (void)k_vse;
    (void)k_fse;
    (void)k_fsf;
    /* The battle backdrop (plat_gl3d_bd_es2.h).  EIDOS_VITA_REALMAP=0, a test switch, leaves it out: the battle
     * then keeps the game's own background (G3D_SNAP_BACKDROP is not named, sdk/battle_view.c real_map). */
    if (getenv("EIDOS_VITA_REALMAP") == NULL || strcmp(getenv("EIDOS_VITA_REALMAP"), "0") != 0) {
        (void)backdrop_init(g);
    }
    g->pedge = 0;
    g->pfog = 0;
#if !defined(__vita__)
    esr_set_evict_cb(NULL, NULL);
#endif
    g->glGenFramebuffers(1, &g->fb[0].fbo);
    g->glGenFramebuffers(1, &g->fb[1].fbo);
    g->glGenFramebuffers(1, &g->fb[2].fbo);
    g->integer_samples = 0;
    g->es = 1;
    g->glGenVertexArrays(1, &g->vao3);
    g->glGenVertexArrays(1, &g->vao3n);
    g->glGenBuffers(1, &g->vbo3);
    g->have3d = 1;
    while (glGetError() != GL_NO_ERROR) {
    }
    /* (a W-buffer frame is drawn with its depth from the vertex: wbuf_by_vertex) */
    g3d_hw_gpu_features(G3D_SNAP_EDGE | G3D_SNAP_WBUF | (g_bd.prog != 0 ? G3D_SNAP_BACKDROP : 0u));
    /* One pass into a target now, before the first frame.  Found by test
     * (Vita3K, 2026-12-01): when the first target pass of the run comes in
     * the middle of a frame, after the window has been drawn to, every
     * target stays empty from then on and the window's own next pass is lost
     * with it; with one pass at start-up, targets made later work too. */
    if (fbo_resize(g, &g->fb[2], 256, 192) == 0) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, g->fb[2].fbo);
        glViewport(0, 0, 256, 192);
        glDisable(GL_SCISSOR_TEST);
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        glClearColor(0.f, 0.f, 0.f, 0.f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    while (glGetError() != GL_NO_ERROR) {
    }
    return 0;
#else
    /* Edge marking is optional: without it, frames that use it stay on the
     * CPU rasteriser (g3d_hw_gpu_features). */
    g->pedge = eidos_gl_compile_program(g, k_vse, k_fse);
    if (g->pedge != 0) {
        g->ue_col = g->glGetUniformLocation(g->pedge, "u_col");
        g->ue_id = g->glGetUniformLocation(g->pedge, "u_id");
        g->ue_dep = g->glGetUniformLocation(g->pedge, "u_dep");
        g->ue_step = g->glGetUniformLocation(g->pedge, "u_step");
        g->ue_variant = g->glGetUniformLocation(g->pedge, "u_variant");
        g->ue_cid = g->glGetUniformLocation(g->pedge, "u_cid");
        g->ue_cdep = g->glGetUniformLocation(g->pedge, "u_cdep");
        g->ue_edge = g->glGetUniformLocation(g->pedge, "u_edge");
    }
    /* Fog likewise (the fog pass reads the same three targets). */
    g->pfog = eidos_gl_compile_program(g, k_vse, k_fsf);
    if (g->pfog != 0) {
        g->uf_col = g->glGetUniformLocation(g->pfog, "u_col");
        g->uf_id = g->glGetUniformLocation(g->pfog, "u_id");
        g->uf_dep = g->glGetUniformLocation(g->pfog, "u_dep");
        g->uf_fog = g->glGetUniformLocation(g->pfog, "u_fog");
        g->uf_table = g->glGetUniformLocation(g->pfog, "u_table");
        g->uf_offset = g->glGetUniformLocation(g->pfog, "u_offset");
        g->uf_step = g->glGetUniformLocation(g->pfog, "u_step");
        g->uf_aonly = g->glGetUniformLocation(g->pfog, "u_aonly");
        g->uf_clear = g->glGetUniformLocation(g->pfog, "u_clear");
    }
    /* The battle backdrop is optional too: without its program the game's
     * own scenery is not drawn either and the frame has only the sky
     * colour. */
    (void)backdrop_init(g);
    g->glGenFramebuffers(1, &g->fb[0].fbo);
    g->glGenFramebuffers(1, &g->fb[1].fbo);
    g->glGenFramebuffers(1, &g->fb[2].fbo);
    /* OpenGL ES 3.0 has no GL_MAX_INTEGER_SAMPLES (3.1 does): an error
     * there means none, and must not fail the whole 3D renderer */
    g->integer_samples = 0;
    glGetIntegerv(GL_MAX_INTEGER_SAMPLES, &g->integer_samples);
    if (glGetError() != GL_NO_ERROR) {
        g->integer_samples = 0;
    }
    /* the phone hosts draw with OpenGL ES and say so (host/main.c); the
     * Switch's host makes desktop OpenGL or OpenGL ES, so the context says:
     * OpenGL ES has no profile mask (an error), desktop OpenGL 3.2 and up
     * has one.  The query's error is read every time: left pending (the
     * phones name ES first and skipped the read), the check below took it
     * for a failure and the 3D renderer went off, so the one-screen world
     * never drew and the DS screens showed under its menus */
    {
        GLint mask = 0;
        int mask_err;

        while (glGetError() != GL_NO_ERROR) {
        }
        glGetIntegerv(0x9126 /* GL_CONTEXT_PROFILE_MASK */, &mask);
        mask_err = glGetError() != GL_NO_ERROR;
        g->es = getenv("EIDOS_GL_ES") != NULL || mask_err || mask == 0;
    }
    g->glGenVertexArrays(1, &g->vao3);
    g->glGenVertexArrays(1, &g->vao3n);
    g->glGenBuffers(1, &g->vbo3);
    g->have3d = 1;
    if (glGetError() != GL_NO_ERROR) {
        return -1;
    }
    {
        /* (the setting can turn them on at any time: the programs are made here, once) */
        unsigned long long t = bw_clock_ns();

        sun = sun_init(g);
        battles = sun && sun_battle_init(g);
        if (getenv("EIDOS_SUN_TRACE") != NULL) {
            fprintf(stderr, "sun: %s, made in %.1f ms\n",
                    battles ? "ready" : sun ? "ready, not for battles" : "not drawn by this renderer",
                    (double)(bw_clock_ns() - t) / 1e6);
        }
        while (glGetError() != GL_NO_ERROR) {
        }
    }
    tell_features(g, sun, battles);
    return 0;
#endif
}

#if !defined(__vita__)
typedef struct EsrTexMeta {
    EsrPack *pack;
    u32 gen;
    int shiny;
} EsrTexMeta;
static EsrTexMeta *g_esr_meta;
static unsigned g_esr_meta_cap;
static int g_esr_frame_on;
static int g_esr_last_enabled = -1;
static int g_esr_prog_synced;
static int g_esr_frame_range, g_esr_frame_sun, g_esr_frame_wvert, g_esr_frame_backdrop;
static float g_esr_frame_toon[96];
static EsrLightUniforms g_esr_frame_light;
#endif

void eidos_gl3d_destroy(EidosGl *g)
{
    unsigned i;

    for (i = 0; i < 3; i++) {
        GlFb *f = &g->fb[i];

        if (f->fbo != 0) {
            g->glDeleteFramebuffers(1, &f->fbo);
        }
        if (f->depth != 0) {
#if defined(__vita__)
            g->glDeleteRenderbuffers(1, &f->depth);
#else
            glDeleteTextures(1, &f->depth);
#endif
        }
        if (f->color != 0) {
            glDeleteTextures(1, &f->color);
            glDeleteTextures(1, &f->pid);
            glDeleteTextures(1, &f->color2);
        }
        if (f->post_fbo != 0) {
            g->glDeleteFramebuffers(1, &f->post_fbo);
        }
        if (f->ms_fbo != 0) {
            g->glDeleteFramebuffers(1, &f->ms_fbo);
            g->glDeleteRenderbuffers(1, &f->ms_color);
            g->glDeleteRenderbuffers(1, &f->ms_depth);
            g->glDeleteRenderbuffers(1, &f->ms_id);
        }
    }
    if (g->vbo3 != 0) {
        g->glDeleteBuffers(1, &g->vbo3);
    }
    if (g->vao3 != 0) {
        g->glDeleteVertexArrays(1, &g->vao3);
        g->glDeleteVertexArrays(1, &g->vao3n);
    }
    {
        unsigned k;

        for (k = 0; k < sizeof g_p3 / sizeof *g_p3; k++) {
            if (g_p3[k].prog != 0) {
                g->glDeleteProgram(g_p3[k].prog);
            }
            if (g_p3_esr[k].prog != 0) {
                g->glDeleteProgram(g_p3_esr[k].prog);
            }
        }
        memset(g_p3, 0, sizeof g_p3);
        memset(g_p3_esr, 0, sizeof g_p3_esr);
        g->p3d = 0;
    }
    if (g->pedge != 0) {
        g->glDeleteProgram(g->pedge);
    }
    if (g->pfog != 0) {
        g->glDeleteProgram(g->pfog);
    }
    backdrop_destroy(g);
#if !defined(__vita__)
    sun_free(g);
    sunk_effects_free(g);
    esr_shutdown();
    free(g_esr_meta);
    g_esr_meta = NULL;
    g_esr_meta_cap = 0;
#endif
    g3d_hw_gpu_features(0u);
    for (i = 0; i < g->n_gtex; i++) {
        glDeleteTextures(1, &g->gtex[i]);
    }
    free(g->gtex);
    free(g->gtex_key);
    free(g->vtx);
}

static void tex_params(GLint filter)
{
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, filter);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/* Attach `color`, the ID buffer and the depth to the frame's FBO, and
 * `color2` to the edge pass's.  The two colour textures swap after an
 * edge pass, so this runs again then. */
static int fbo_attach(EidosGl *g, GlFb *f)
{
#if defined(__vita__)
    /* one colour texture, and the depth and stencil in a renderbuffer */
    g->glBindFramebuffer(GL_FRAMEBUFFER, f->fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, f->color, 0);
    g->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, f->depth);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    return 0;
#else
    static const GLenum bufs[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };

    g->glBindFramebuffer(GL_FRAMEBUFFER, f->fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_TEXTURE_2D, f->color, 0);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1,
                              GL_TEXTURE_2D, f->pid, 0);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT,
                              GL_TEXTURE_2D, f->depth, 0);
    g->glDrawBuffers(2, bufs);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, f->post_fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_TEXTURE_2D, f->color2, 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    return 0;
#endif
}

static int fbo_resize(EidosGl *g, GlFb *f, int w, int h)
{
    if (f->w == w && f->h == h && f->color != 0) {
        return 0;
    }
#if defined(__vita__)
    if (f->color == 0) {
        glGenTextures(1, &f->color);
        g->glGenRenderbuffers(1, &f->depth);
    }
    glBindTexture(GL_TEXTURE_2D, f->color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    tex_params(GL_LINEAR);
    g->glBindRenderbuffer(GL_RENDERBUFFER, f->depth);
    g->glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH24_STENCIL8, w, h);
    if (fbo_attach(g, f) != 0) {
        return -1;
    }
    f->w = w;
    f->h = h;
    return 0;
#else
    if (f->color == 0) {
        glGenTextures(1, &f->color);
        glGenTextures(1, &f->color2);
        glGenTextures(1, &f->pid);
        glGenTextures(1, &f->depth);
        g->glGenFramebuffers(1, &f->post_fbo);
    }
    glBindTexture(GL_TEXTURE_2D, f->color);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    tex_params(GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, f->color2);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                 GL_UNSIGNED_BYTE, NULL);
    tex_params(GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, f->pid);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_R8UI, w, h, 0, GL_RED_INTEGER,
                 GL_UNSIGNED_BYTE, NULL);
    tex_params(GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, f->depth);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH24_STENCIL8, w, h, 0,
                 GL_DEPTH_STENCIL, GL_UNSIGNED_INT_24_8, NULL);
    tex_params(GL_NEAREST);
    if (fbo_attach(g, f) != 0) {
        return -1;
    }
    f->w = w;
    f->h = h;
    return 0;
#endif
}

/* The edge-marking pass: the frame's colour, ID and depth in, the marked
 * frame out into color2, which then becomes the frame's colour. */
static void edge_pass(EidosGl *g, GlFb *f, const G3dSnapshot *s, int w,
                      double clear_depth)
{
    GLfloat edge[24];
    GLuint t;
    int k, step, variant;

    gpu_edge_of(w, g->edge_mode, &step, &variant);     /* (EIDOS_EDGE / EIDOS_EDGE_WIDTH: the variants side by side, above) */
    for (k = 0; k < 8; k++) {
        u32 c = s->edge[k];

        edge[k * 3 + 0] = (float)gpu_c5to8(c) / 255.f;
        edge[k * 3 + 1] = (float)gpu_c5to8(c >> 5) / 255.f;
        edge[k * 3 + 2] = (float)gpu_c5to8(c >> 10) / 255.f;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, f->post_fbo);
    glViewport(0, 0, f->w, f->h);
    g->glUseProgram(g->pedge);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, f->color);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, f->pid);
    g->glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, f->depth);
    g->glUniform1i(g->ue_col, 0);
    g->glUniform1i(g->ue_id, 1);
    g->glUniform1i(g->ue_dep, 2);
    g->glUniform1i(g->ue_step, step);
    g->glUniform1i(g->ue_variant, variant);
    g->glUniform1ui(g->ue_cid, (GLuint)((s->clear_color >> 24) & 0x3Fu));
    g->glUniform1f(g->ue_cdep, (GLfloat)clear_depth);
    g->glUniform3fv(g->ue_edge, 8, edge);
    g->glBindVertexArray(g->vao3);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, 0);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    g->glActiveTexture(GL_TEXTURE0);
    t = f->color;
    f->color = f->color2;
    f->color2 = t;
    (void)fbo_attach(g, f);
}

/* The fog pass: the frame's colour, ID and depth in, the fogged frame out
 * into color2, which then becomes the frame's colour (k_fsf). */
static void fog_pass(EidosGl *g, GlFb *f, const G3dSnapshot *s)
{
    GLfloat table[32];
    GLuint t;
    u32 fc = s->fog_color, cc = s->clear_color;
    float offset, step;
    int k;

    gpu_fog_of(s, &offset, &step);
    for (k = 0; k < 32; k++) {
        table[k] = (GLfloat)s->fog_table[k];
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, f->post_fbo);
    glViewport(0, 0, f->w, f->h);
    g->glUseProgram(g->pfog);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, f->color);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, f->pid);
    g->glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, f->depth);
    g->glUniform1i(g->uf_col, 0);
    g->glUniform1i(g->uf_id, 1);
    g->glUniform1i(g->uf_dep, 2);
    g->glUniform4f(g->uf_fog, (float)gpu_c5to8(fc) / 255.f,
                   (float)gpu_c5to8(fc >> 5) / 255.f, (float)gpu_c5to8(fc >> 10) / 255.f,
                   (float)((fc >> 16) & 0x1Fu) / 31.f);
    g->glUniform1fv(g->uf_table, 32, table);
    g->glUniform1f(g->uf_offset, offset);
    g->glUniform1f(g->uf_step, step);
    g->glUniform1i(g->uf_aonly, (s->disp3dcnt & 0x40u) != 0);
    {
        GLfloat clear[3];

        clear[0] = (float)gpu_c5to8(cc) / 255.f;
        clear[1] = (float)gpu_c5to8(cc >> 5) / 255.f;
        clear[2] = (float)gpu_c5to8(cc >> 10) / 255.f;
        g->glUniform3fv(g->uf_clear, 1, clear);
    }
    g->glBindVertexArray(g->vao3);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, 0);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    g->glActiveTexture(GL_TEXTURE0);
    t = f->color;
    f->color = f->color2;
    f->color2 = t;
    (void)fbo_attach(g, f);
}

/*
 * DISP3DCNT bit 4 turns on the hardware's edge anti-aliasing.  The GPU's
 * equivalent is multisampling: render into a 4-sample target and resolve it
 * into the frame's texture.  Not worth its memory at a large size, where the
 * resolution does the same job.
 */
#define MSAA_SAMPLES 4
#define MSAA_MAX_PIXELS (2048 * 1536)

static int msaa_target(EidosGl *g, GlFb *f, int w, int h)
{
    /* the ID buffer is an integer target: a driver whose integer formats
     * take fewer samples (macOS: GL_MAX_INTEGER_SAMPLES is 1) rejects its
     * storage with GL_INVALID_OPERATION, and that error failed the frame */
    static GLint samples = -1;
    int fresh;

    if (samples < 0) {
        GLint any = 0, integer = 0;

        glGetIntegerv(GL_MAX_SAMPLES, &any);
        glGetIntegerv(GL_MAX_INTEGER_SAMPLES, &integer);
        if (glGetError() != GL_NO_ERROR) {
            integer = 0;            /* OpenGL ES 3.0: no multisampled IDs */
        }
        samples = any < integer ? any : integer;
    }
    if (samples < MSAA_SAMPLES || (long)w * (long)h > MSAA_MAX_PIXELS) {
        return 0;
    }
    if (f->ms_fbo == 0) {
        g->glGenFramebuffers(1, &f->ms_fbo);
        g->glGenRenderbuffers(1, &f->ms_color);
        g->glGenRenderbuffers(1, &f->ms_depth);
        g->glGenRenderbuffers(1, &f->ms_id);
    }
    fresh = f->ms_w != w || f->ms_h != h;
    if (fresh) {
        g->glBindRenderbuffer(GL_RENDERBUFFER, f->ms_color);
        g->glRenderbufferStorageMultisample(GL_RENDERBUFFER, MSAA_SAMPLES, GL_RGBA8, w, h);
        g->glBindRenderbuffer(GL_RENDERBUFFER, f->ms_depth);
        g->glRenderbufferStorageMultisample(GL_RENDERBUFFER, MSAA_SAMPLES, GL_DEPTH24_STENCIL8, w, h);
        /* the ID buffer too, so that edge marking and fog, which read it,
         * can run on an anti-aliased frame (resolved from sample 0) */
        g->glBindRenderbuffer(GL_RENDERBUFFER, f->ms_id);
        g->glRenderbufferStorageMultisample(GL_RENDERBUFFER, MSAA_SAMPLES, GL_R8UI, w, h);
        g->glBindFramebuffer(GL_FRAMEBUFFER, f->ms_fbo);
        g->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_RENDERBUFFER, f->ms_color);
        g->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT1, GL_RENDERBUFFER, f->ms_id);
        g->glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_STENCIL_ATTACHMENT, GL_RENDERBUFFER, f->ms_depth);
        {
            static const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };

            g->glDrawBuffers(2, both);
        }
        f->ms_w = w;
        f->ms_h = h;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, f->ms_fbo);
    /* asked when the storage is made, not every frame: the answer does not
     * change while the storage stands, and the question waits for the
     * driver's own thread (a target that fails is made again next frame) */
    if (fresh && g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        f->ms_w = 0;
        return 0;
    }
    return 1;
}

/* ------------------------------------------------------------------ */
/* MasterUnima V5 remastered sprite GL binding (plat_esr.h)            */
/* ------------------------------------------------------------------ */
#if !defined(__vita__)
static void esr_gl_evict(EsrPack *p, void *ctx)
{
    EidosGl *g = (EidosGl *)ctx;
    unsigned k;

    (void)g;
    if (p->gl_ready) {
        if (p->gl_alb != 0) { GLuint t = (GLuint)p->gl_alb; glDeleteTextures(1, &t); }
        if (p->gl_nrm != 0) { GLuint t = (GLuint)p->gl_nrm; glDeleteTextures(1, &t); }
        if (p->gl_spill != 0) { GLuint t = (GLuint)p->gl_spill; glDeleteTextures(1, &t); }
        p->gl_alb = p->gl_nrm = p->gl_spill = 0;
        p->gl_ready = 0;
    }
    for (k = 0; k < g_esr_meta_cap; k++) {
        if (g_esr_meta[k].pack == p) {
            g_esr_meta[k].pack = NULL;
            g_esr_meta[k].shiny = 0;
        }
    }
}

static GLuint esr_upload_tex(const u8 *rgba)
{
    GLuint t = 0;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)ESR_ATLAS_W,
                 (GLsizei)ESR_ATLAS_H, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    return t;
}

static void esr_ensure_gl(EsrPack *p)
{
    if (p->gl_ready || !p->loaded || p->albedo == NULL || p->nrm_ao == NULL) {
        return;
    }
    p->gl_alb = (unsigned)esr_upload_tex(p->albedo);
    p->gl_nrm = (unsigned)esr_upload_tex(p->nrm_ao);
    p->gl_spill = p->has_spill && p->spill != NULL ? (unsigned)esr_upload_tex(p->spill) : 0u;
    p->gl_ready = 1;
}
#endif

/* Render the snapshot at w x h into the framebuffer; the colour texture is
 * then eidos_gl_3d_texture(g).  Returns 0, or -1 if the GPU path cannot
 * draw this frame. */
/* What the runs of one pass last sent (draw_run): a value that stays is not
 * sent again.  -1: not sent yet in this pass. */
typedef struct RunSent {
    GLint mode, toon, a5, front, back, tex3, tw, th, wrap, id, cap;
    GLint esr_on;       /* u_esr_on (-1: not sent) */
    const EsrPack *esr_pack;
    GLint stencil;      /* the stencil function: 0 always, else the reference of "not equal" */
    float zo;           /* u_zover (-1: not sent) */
    float zref;
    float sfog;         /* u_sfog's fourth (-1: not sent) */
    const void *cells;  /* u_deep: whose */
    GLint cmask;        /* colour mask of target 1 */
} RunSent;

static void run_sent_reset(RunSent *st)
{
    st->mode = st->toon = st->a5 = st->front = st->back = st->tex3 = st->tw = st->th = st->wrap = st->id = -1;
    st->cap = -1;
    st->esr_on = -1;
    st->esr_pack = NULL;
    st->stencil = -1;
    st->cmask = -1;
    st->zo = -1.0f;
    st->zref = -2.0f;
    st->sfog = -1.0f;
    st->cells = NULL;
}

static void run_stencil(RunSent *st, GLint ref)
{
    if (st->stencil != ref) {
        if (ref == 0) {
            glStencilFunc(GL_ALWAYS, STENCIL_GAME, 0xFFu);
        } else {
            glStencilFunc(GL_NOTEQUAL, ref, STENCIL_IDS);
        }
        st->stencil = ref;
    }
}

static void run_cmask(EidosGl *g, RunSent *st, GLint on)
{
#if defined(__vita__)
    (void)g;                /* no polygon ID target */
    st->cmask = on;
#else
    if (st->cmask != on) {
        g->glColorMaski(1, on ? GL_TRUE : GL_FALSE, on ? GL_TRUE : GL_FALSE, on ? GL_TRUE : GL_FALSE,
                        on ? GL_TRUE : GL_FALSE);
        st->cmask = on;
    }
#endif
}

#define RUN_UNIFORM(field, loc, value) \
    do { \
        GLint v_ = (GLint)(value); \
        if (st->field != v_) { \
            GL_SWITCH(g, loc, v_); \
            st->field = v_; \
        } \
    } while (0)

/* The surface of the sprite whose depth is `zo` on the screen (sunk.h), or none; and the depth it is drawn with: nearer by
 * the front of its body, so that the ground there does not hide it above its line.  Its polygons' own order stays. */
typedef struct { float zo, z, v[10], loose[4][4], foot[SUNK_FEET][8], cast[3], slope; const unsigned char *deep; const signed char *edge; int n_foot, slot; } SunkDrawn;
static SunkDrawn g_sunk[G3D_BACKDROP_SPRITES];
static unsigned g_n_sunk;

/* The line on the screen (pixels: a x + b y + c, over 0 behind it) where the game's own shadow of a sunk sprite starts, and
 * the picture that shadow is drawn with: the sprite's texture with another palette than its own. */
static void sunk_cast_line(const G3dSnapshot *s, const float (*r)[4], const SunkLine *l, int w, int h, float out[3], int *slot)
{
    const G3dBackdrop *b = &s->backdrop;
    float q[3][2], unit;
    unsigned i, j, k;

    out[0] = out[1] = out[2] = 0.0f;
    *slot = -1;
    if (!l->cast) {
        return;
    }
    for (i = 0; i < 3u; i++) {
        float c[4], p[3];

        for (k = 0; k < 3u; k++) {
            p[k] = l->from[k] + (i == 1u ? l->side[k] : i == 2u ? l->back[k] : 0.0f);
        }
        for (j = 0; j < 4u; j++) {
            c[j] = r[j][0] * p[0] + r[j][1] * p[1] + r[j][2] * p[2] + r[j][3];
        }
        if (c[3] < b->znear) {
            return;
        }
        q[i][0] = (c[0] / c[3] * 0.5f + 0.5f) * (float)w;
        q[i][1] = (c[1] / c[3] * 0.5f + 0.5f) * (float)h;
    }
    out[0] = q[0][1] - q[1][1];
    out[1] = q[1][0] - q[0][0];
    out[2] = -(out[0] * q[0][0] + out[1] * q[0][1]);
    unit = (out[0] * q[2][0] + out[1] * q[2][1] + out[2]) * l->cast_texel;       /* (in texels of the shadow) */
    for (k = 0; k < 3u; k++) {
        out[k] = unit != 0.0f ? out[k] / unit : 0.0f;
    }
    for (i = 0; i < s->n_polys && *slot < 0; i++) {
        if ((s->polys[i].teximage & 0xFFFFu) == ((l->key[0] >> 3) & 0xFFFFu) && bd_sprite_of(b, &s->polys[i]) < 0) {
            *slot = (int)s->poly_tex[i];
        }
    }
}

static void sunk_lines(const G3dSnapshot *s, int w, int h)
{
    const G3dBackdrop *b = &s->backdrop;
    float r[4][4], z[G3D_BACKDROP_SPRITES], zn[G3D_BACKDROP_SPRITES];
    G3dBackdrop near_ = *b;
    unsigned i, k;

    g_n_sunk = 0;
    bd_matrix(b, r);
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const SunkLine *l = sunk_line_of(b->key[i][0], b->key[i][1]);
        float f[3], n = 0.0f;

        if (l == NULL) {
            continue;
        }
        for (k = 0; k < 3u; k++) {
            f[k] = b->eye[k] - b->target[k];
            n += f[k] * f[k];
        }
        for (k = 0; k < 3u; k++) {      /* (the line lies `arc` texels lower on the screen: that much ground before it) */
            near_.poke[i][k] += f[k] / sqrtf(n) * (l->dip + 1.5f) * l->unit / fmaxf(fabsf(f[1]) / sqrtf(n), 0.12f);
        }
    }
    bd_sprite_depths(b, (const float (*)[4])r, z);
    bd_sprite_depths(&near_, (const float (*)[4])r, zn);
    for (i = 0; i < b->n_poke && i < G3D_BACKDROP_SPRITES; i++) {
        const SunkLine *l = sunk_line_of(b->key[i][0], b->key[i][1]);
        float c[4];

        if (l == NULL) {
            continue;
        }
        for (k = 0; k < 4u; k++) {
            c[k] = r[k][0] * l->at[0] + r[k][1] * l->at[1] + r[k][2] * l->at[2] + r[k][3];
        }
        if (c[3] < b->znear) {
            continue;
        }
        g_sunk[g_n_sunk].zo = z[i];
        g_sunk[g_n_sunk].z = zn[i];
        g_sunk[g_n_sunk].v[0] = (c[0] / c[3] * 0.5f + 0.5f) * (float)w;
        g_sunk[g_n_sunk].v[1] = (c[1] / c[3] * 0.5f + 0.5f) * (float)h;
        g_sunk[g_n_sunk].v[2] = l->unit * b->fovy_cos / b->fovy_sin / c[3] * 0.5f * (float)h;
        /* (how much nearer the surface is a pixel lower: what is under it is seen on it, the same all over) */
        g_sunk[g_n_sunk].v[3] = 0.0f;
        {
            const float gx = b->eye[0] - b->target[0], gz = b->eye[2] - b->target[2], gl = sqrtf(gx * gx + gz * gz);
            float c2[4], dy;

            for (k = 0; k < 4u && gl > 1e-4f; k++) {
                c2[k] = c[k] + (r[k][0] * gx + r[k][2] * gz) / gl;
            }
            dy = gl > 1e-4f && c2[3] > b->znear ? (c[1] / c[3] - c2[1] / c2[3]) * 0.5f * (float)h : 0.0f;
            if (dy > 0.5f) {
                g_sunk[g_n_sunk].v[3] = (c[2] / c[3] - c2[2] / c2[3]) * 0.5f / dy;
            }
        }
        memset(g_sunk[g_n_sunk].loose, 0, sizeof g_sunk[g_n_sunk].loose);
        for (k = 0; k < (unsigned)l->n_loose && k < 4u; k++) {
            memcpy(g_sunk[g_n_sunk].loose[k], l->loose[k], sizeof l->loose[k]);
        }
        memcpy(g_sunk[g_n_sunk].foot, l->foot, sizeof l->foot);
        g_sunk[g_n_sunk].n_foot = l->feet ? l->n_foot : -1;
        g_sunk[g_n_sunk].deep = l->deep;
        g_sunk[g_n_sunk].edge = l->deep != NULL ? l->edge : NULL;
        g_sunk[g_n_sunk].slope = l->deep != NULL ? l->slope : 0.0f;
        sunk_cast_line(s, (const float (*)[4])r, l, w, h, g_sunk[g_n_sunk].cast, &g_sunk[g_n_sunk].slot);
        g_sunk[g_n_sunk].v[4] = l->mid;
        g_sunk[g_n_sunk].v[5] = l->half;
        g_sunk[g_n_sunk].v[6] = l->arc;
        g_sunk[g_n_sunk].v[7] = l->clear;
        g_sunk[g_n_sunk].v[8] = l->wave;
        g_sunk[g_n_sunk].v[9] = l->clock;
        g_n_sunk++;
    }
}

/* The sunk sprites, for the shader's over_sunk. */
static void sunk_over(EidosGl *g)
{
    float v[8][3][4], deeper[8], edge[8][16];
    unsigned i, k;

    if (g_p3_on->u_over < 0) {
        return;
    }
    memset(v, 0, sizeof v);
    memset(deeper, 0, sizeof deeper);
    for (i = 0; i < g_n_sunk && i < 8u; i++) {
        const float *l = g_sunk[i].v;

        v[i][0][0] = l[0];
        v[i][0][1] = l[1];
        v[i][0][2] = l[3] > 0.0f ? l[2] : 0.0f;
        v[i][0][3] = g_sunk[i].zo;
        v[i][1][0] = l[4];
        v[i][1][1] = l[5];
        v[i][1][2] = l[6];
        v[i][1][3] = l[7] < 0.0f ? -l[7] : 0.0f;
        v[i][2][0] = l[8];
        v[i][2][1] = l[9];
        v[i][2][2] = l[7] > 0.0f ? 1.0f : 0.0f;
        deeper[i] = l[3];
    }
    for (i = 0; i < 8u; i++) {
        for (k = 0; k < 16u; k++) {
            const signed char *e = i < g_n_sunk && g_sunk[i].edge != NULL ? g_sunk[i].edge + 64 + 8u * k : NULL;
            unsigned j, bits = 0;

            for (j = 0; j < 4u; j++) {
                const int low = e == NULL ? SUNK_NO_EDGE : e[2u * j] < e[2u * j + 1u] ? e[2u * j] : e[2u * j + 1u];

                bits |= (low == SUNK_NO_EDGE ? 63u : low < -40 ? 0u : low > 22 ? 62u : (unsigned)(low + 40)) << 6u * j;
            }
            edge[i][k] = (float)bits;
        }
    }
    g->glUniform4fv(g_p3_on->u_over, 24, &v[0][0][0]);
    g->glUniform1fv(g_p3_on->u_deeper, 8, deeper);
    g->glUniform4fv(g_p3_on->u_overedge, 32, &edge[0][0]);
}

static void sunk_cells(EidosGl *g, const unsigned char *cell)
{
    float v[SUNK_CELLS / 4];
    unsigned i;

    for (i = 0; i < SUNK_CELLS / 4u; i++) {
        v[i] = (float)(cell[4u * i] | cell[4u * i + 1u] << 6 | cell[4u * i + 2u] << 12 | cell[4u * i + 3u] << 18);
    }
    g->glUniform4fv(g_p3_on->u_deep, SUNK_CELLS / 16, v);
}

static void p3d_sync_shared(EidosGl *g, const G3dSnapshot *s, int is_esr)
{
    g->glUniform1i(g->u_range, g_esr_frame_range);
    if (g_esr_frame_sun) {
        g->glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, g_sun.battle ? g_sun.near_.map : g_sun.map);
        g->glUniform1i(g->u_sunmap, 6);
        g->glUniform4fv(g->u_shade, 1, g_sun.frame.shade);
        g->glUniform4fv(g->u_lit, 1, g_sun.frame.lit);
        g->glUniform4fv(g->u_unit, 1, g_sun.frame.unit);
        g->glUniform4fv(g->u_edge, 1, g_sun.frame.edge);
        g->glUniform3fv(g->u_mapx, 1, g_sun.frame.map[0]);
        g->glUniform3fv(g->u_mapz, 1, g_sun.frame.map[1]);
        g->glUniform2f(g->u_faint, g_sun.frame.faint[0], g_sun.frame.faint[1]);
        g->glUniform1f(g->u_painted, g_sun.frame.painted);
    }
    g->glUniform3fv(g->u_toontab, 32, g_esr_frame_toon);
    g->glUniform1i(g->u_texture, 0);
    if (g->u_cap >= 0 && g->wide_ok && g->wide_serial == s->cap_serial) {
        g->glActiveTexture(GL_TEXTURE7);
        glBindTexture(GL_TEXTURE_2D, g->wide_tex);
        g->glUniform1i(g->u_captex, 7);
        g->glUniform4fv(g->u_capmap, 1, g->wide_map);
        g->glUniform1f(g->u_capsx, (GLfloat)s->cap_sx / 4096.0f);
    }
    g->glActiveTexture(GL_TEXTURE0);
    g->glUniform1i(g->u_alpharef, (GLint)s->alpha_ref);
    g->glUniform1i(g->u_highlight, (GLint)s->highlight);
    g->glUniform1i(g->u_wbuf, g_esr_frame_wvert ? 0 : (GLint)s->wbuffer);
    g->glUniform1i(g->u_pass, 0);
    if (g_esr_frame_backdrop && g_p3_on->u_over >= 0) {
        sunk_over(g);
    }
    if (is_esr && g->u_esr_on >= 0) {
        g->glUniform1i(g->u_esr_alb, 3);
        g->glUniform1i(g->u_esr_nrm, 4);
        g->glUniform1i(g->u_esr_spill, 5);
        g->glUniform1i(g->u_esr_on, 0);
        g->glUniform3fv(g->u_esr_ldyn, 1, g_esr_frame_light.l_dyn);
        g->glUniform3fv(g->u_esr_light, 1, g_esr_frame_light.light);
        g->glUniform3fv(g->u_esr_shadow, 1, g_esr_frame_light.shadow);
        g->glUniform3fv(g->u_esr_deep, 1, g_esr_frame_light.deep);
        g->glUniform4f(g->u_esr_rim, g_esr_frame_light.rim[0], g_esr_frame_light.rim[1],
                       g_esr_frame_light.rim[2], g_esr_frame_light.rim_str);
        g->glUniform3fv(g->u_esr_key, 1, g_esr_frame_light.key);
    }
}

static void p3d_switch_esr(EidosGl *g, const G3dSnapshot *s, int want_esr, RunSent *st)
{
    if (want_esr == g_p3_is_esr) {
        return;
    }
    if (want_esr && g_p3_esr[g_p3_idx].prog == 0) {
        return;
    }
    g_p3_is_esr = want_esr;
    p3d_bind_prog(g, want_esr ? &g_p3_esr[g_p3_idx] : &g_p3[g_p3_idx]);
    g->glUseProgram(g->p3d);
    if (want_esr && !g_esr_prog_synced) {
        p3d_sync_shared(g, s, 1);
        g_esr_prog_synced = 1;
    }
    run_sent_reset(st);
}

static void draw_run(EidosGl *g, const G3dSnapshot *s, const GpuRun *d,
                     unsigned first, unsigned verts, int *prev_depth_eq,
                     int *prev_mask, s32 *bound_tex, RunSent *st)
{
    GLint xid = (GLint)(0x40 | d->id);
    GLint uid = (GLint)(0x80 | (d->fog ? 0x40 : 0) | d->id);
#if !defined(__vita__)
    EsrPack *run_ep = NULL;
    int run_e_mode = 0;

    if (g_esr_frame_on && d->textured && (unsigned)d->slot < g_esr_meta_cap) {
        const G3dSnapTex *t = &s->tex[d->slot];
        int capon = t->cap && g->wide_ok && g->wide_serial == s->cap_serial;
        if (!capon) {
            EsrTexMeta *m = &g_esr_meta[d->slot];
            if (m->pack != NULL && m->pack->loaded && m->pack->gl_ready && m->gen == m->pack->generation) {
                run_ep = m->pack;
                run_e_mode = m->shiny ? 2 : 1;
            }
        }
    }
    p3d_switch_esr(g, s, run_e_mode > 0, st);
#endif

    if (d->deq != *prev_depth_eq) {
        glDepthFunc(d->deq ? GL_LEQUAL : GL_LESS);
        *prev_depth_eq = d->deq;
    }
    if (d->mask != *prev_mask) {
        glDepthMask(d->mask ? GL_TRUE : GL_FALSE);
        *prev_mask = d->mask;
    }
    RUN_UNIFORM(mode, g->u_mode, d->mode);
    RUN_UNIFORM(toon, g->u_toon, d->toon);
    RUN_UNIFORM(a5, g->u_alpha5, d->a5);
    RUN_UNIFORM(front, g->u_front, d->front);
    RUN_UNIFORM(back, g->u_back, d->back);
    if (g_p3_on->u_cast >= 0) {
        static const float none[3] = { 0.0f, 0.0f, 0.0f };
        const float *line = none;
        const SunkDrawn *deep = NULL;
        unsigned k;

        for (k = 0; d->zo <= 0.0f && d->textured && k < g_n_sunk; k++) {
            if (g_sunk[k].slot >= 0 && g_sunk[k].slot == d->slot) {
                line = g_sunk[k].cast;
                deep = g_sunk[k].slope > 0.0f ? &g_sunk[k] : deep;
            }
        }
        for (k = 0; d->zo > 0.0f && k < g_n_sunk; k++) {
            deep = g_sunk[k].zo == d->zo && g_sunk[k].slope > 0.0f ? &g_sunk[k] : deep;
        }
        if (deep != NULL && st->cells != deep->deep) {
            sunk_cells(g, deep->deep);
            st->cells = deep->deep;
        }
        g->glUniform1f(g_p3_on->u_slope, deep != NULL ? deep->slope : 0.0f);
        g->glUniform3fv(g_p3_on->u_cast, 1, line);
    }
    if (st->zo != d->zo) {
        static const float none[4] = { 0.0f, 0.0f, 0.0f, 0.0f };
        const float *v = NULL, *loose = NULL, *foot = NULL;
        int n_foot = -1;
        float z = d->zo;
        unsigned k;

        for (k = 0; d->zo > 0.0f && k < g_n_sunk; k++) {
            if (g_sunk[k].zo == d->zo) {
                v = g_sunk[k].v;
                loose = &g_sunk[k].loose[0][0];
                foot = &g_sunk[k].foot[0][0];
                n_foot = g_sunk[k].n_foot;
                z = g_sunk[k].v[3] > 0.0f ? d->zo : g_sunk[k].z;
            }
        }
        g->glUniform1f(g->u_zover, z);
        if (g_p3_on->u_sunk >= 0) {
            g->glUniform4fv(g_p3_on->u_sunk, 1, v != NULL ? v : none);
            if (v != NULL) {
                g->glUniform4fv(g_p3_on->u_sunk2, 1, v + 4);
                g->glUniform2f(g_p3_on->u_sunk3, v[8], v[9]);
                g->glUniform4fv(g_p3_on->u_sunk4, 4, loose);
                g->glUniform4fv(g_p3_on->u_foot, 2 * SUNK_FEET, foot);
                g->glUniform1i(g_p3_on->u_sunk5, n_foot);
            }
        }
        st->zo = d->zo;
    }
    if (st->zref != d->zref) {
        g->glUniform1f(g->u_zref, d->zref);
        st->zref = d->zref;
    }
    if (st->sfog != d->sfog) {
        const BmapScene *bsc = (const BmapScene *)s->backdrop.scene;
        float f4[4] = { 0.0f, 0.0f, 0.0f, d->sfog };

        if (bsc != NULL) {
            f4[0] = (float)bsc->fog[0] / 255.0f;
            f4[1] = (float)bsc->fog[1] / 255.0f;
            f4[2] = (float)bsc->fog[2] / 255.0f;
        }
        g->glUniform4fv(g->u_sfog, 1, f4);
        st->sfog = d->sfog;
    }
    if (d->textured) {
        GLint tw = (GLint)s->tex[d->slot].w, th = (GLint)s->tex[d->slot].h;

        if (*bound_tex != d->slot) {
            glBindTexture(GL_TEXTURE_2D, g->gtex[d->slot]);
            *bound_tex = d->slot;
        }
        RUN_UNIFORM(tex3, g->u_tex3, 1);
        {
            const G3dSnapTex *t = &s->tex[d->slot];
            int capon = t->cap && g->wide_ok && g->wide_serial == s->cap_serial;

            RUN_UNIFORM(cap, g->u_cap, capon);
            if (capon) {
                g->glUniform2f(g->u_capoff, (GLfloat)t->cap_x, (GLfloat)t->cap_y);
            }
#if !defined(__vita__)
            if (g->u_esr_on >= 0) {
                if (st->esr_on != run_e_mode || st->esr_pack != run_ep) {
                    g->glUniform1i(g->u_esr_on, run_e_mode);
                    st->esr_on = run_e_mode;
                    st->esr_pack = run_ep;
                    if (run_e_mode > 0 && run_ep != NULL) {
                        float bl_gain = run_ep->has_spill ? (run_ep->bloom_strength * ESR_DEFAULT_BLOOM_SCALE * g_esr_frame_light.bloom_mult) : 0.0f;
                        g->glActiveTexture(GL_TEXTURE3);
                        glBindTexture(GL_TEXTURE_2D, (GLuint)run_ep->gl_alb);
                        g->glActiveTexture(GL_TEXTURE4);
                        glBindTexture(GL_TEXTURE_2D, (GLuint)run_ep->gl_nrm);
                        if (bl_gain > 0.001f && run_ep->gl_spill != 0u) {
                            g->glActiveTexture(GL_TEXTURE5);
                            glBindTexture(GL_TEXTURE_2D, (GLuint)run_ep->gl_spill);
                        }
                        g->glActiveTexture(GL_TEXTURE0);
                        g->glUniform3fv(g->u_esr_lcal, 1, run_ep->l_cal);
                        g->glUniform4f(g->u_esr_params, g_esr_frame_light.w_match,
                                       g_esr_frame_light.ao_weight,
                                       g_esr_frame_light.dir_light_str,
                                       bl_gain);
                    }
                }
            }
#endif
        }
        /* (the Vita's shader takes the two as floats, plat_gl3d_es2.h) */
        if (st->tw != tw || st->th != th) {
#if defined(__vita__)
            g->glUniform2f(g->u_texsize3, (GLfloat)tw, (GLfloat)th);
#else
            g->glUniform2i(g->u_texsize3, tw, th);
#endif
            st->tw = tw;
            st->th = th;
        }
        if (st->wrap != (GLint)d->wrap) {
#if defined(__vita__)
            g->glUniform4f(g->u_wrap, (GLfloat)(d->wrap & 1), (GLfloat)((d->wrap >> 1) & 1),
                           (GLfloat)((d->wrap >> 2) & 1), (GLfloat)((d->wrap >> 3) & 1));
#else
            g->glUniform4i(g->u_wrap, (GLint)(d->wrap & 1), (GLint)((d->wrap >> 1) & 1),
                           (GLint)((d->wrap >> 2) & 1), (GLint)((d->wrap >> 3) & 1));
#endif
            st->wrap = (GLint)d->wrap;
        }
    } else {
        RUN_UNIFORM(tex3, g->u_tex3, 0);
        RUN_UNIFORM(cap, g->u_cap, 0);
#if !defined(__vita__)
        if (g->u_esr_on >= 0 && st->esr_on != 0) {
            g->glUniform1i(g->u_esr_on, 0);
            st->esr_on = 0;
            st->esr_pack = NULL;
        }
#endif
    }
#if defined(__vita__)
    (void)uid;              /* no polygon ID target */
#else
    RUN_UNIFORM(id, g->u_id, uid);
#endif
    if (d->two_pass) {
        /* An opaque polygon whose texture has partly transparent
         * texels: the hardware decides per pixel from the final alpha,
         * so the opaque texels write depth and the translucent ones
         * do not (unless bit 11 says so).  One draw cannot do both:
         * two passes can. */
        glDepthMask(GL_TRUE);
        run_stencil(st, 0);
        GL_SWITCH(g, g->u_pass, 1);
        run_cmask(g, st, 1);
        draw_tris((GLint)first, (GLsizei)verts);
        glDepthMask(d->xlu_depth ? GL_TRUE : GL_FALSE);
        run_stencil(st, xid | STENCIL_GAME);
        GL_SWITCH(g, g->u_pass, 2);
        /* a translucent pixel keeps the ID beneath it */
        run_cmask(g, st, 0);
        draw_tris((GLint)first, (GLsizei)verts);
        GL_SWITCH(g, g->u_pass, 0);
        *prev_mask = d->xlu_depth;
    } else {
        run_stencil(st, d->a5 >= 31 ? 0 : (xid | STENCIL_GAME));
        run_cmask(g, st, d->a5 >= 31);
        draw_tris((GLint)first, (GLsizei)verts);
    }
}

#if defined(__vita__)
/* EIDOS_VITA_G3D_DUMP=FILE:N,M,... (a test's, docs/test-switches.md): the
 * bound target of w x h, read back straight after the 3D frames N, M, ... are
 * drawn, as FILE.N.bmp: what the 3D pass made, whatever the window shows of
 * it.  The rows are the target's own (row 0 at the bottom, as a BMP has
 * them); the colour is the target's premultiplied one.  An emulator has to
 * copy surfaces back for the read (Vita3K: disable-surface-sync off). */
static void vita_dump_target(const G3dSnapshot *s, int w, int h)
{
    static const char *spec, *colon;
    static int init;
    static unsigned long frame;
    const char *p;
    int listed = 0;

    if (!init) {
        init = 1;
        spec = getenv("EIDOS_VITA_G3D_DUMP");
        colon = spec != NULL ? strrchr(spec, ':') : NULL;
    }
    frame++;
    if (colon == NULL) {
        return;
    }
    for (p = colon + 1; *p != '\0'; p++) {
        listed |= (p == colon + 1 || p[-1] == ',') && strtoul(p, NULL, 10) == frame;
    }
    if (listed) {
        size_t row = ((size_t)w * 3u + 3u) & ~(size_t)3u;
        unsigned char *raw = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
        unsigned char *px = (unsigned char *)calloc(row, (size_t)h);
        char name[400];
        FILE *f;
        int x, y;

        snprintf(name, sizeof name, "%.*s.%lu.bmp", (int)(colon - spec), spec, frame);
        if (raw != NULL && px != NULL && (f = fopen(name, "wb")) != NULL) {
            unsigned char hd[54] = { 'B', 'M' };
            unsigned long sz = 54ul + (unsigned long)(row * (size_t)h);

            glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, raw);
            for (y = 0; y < h; y++) {
                for (x = 0; x < w; x++) {
                    const unsigned char *s4 = raw + ((size_t)y * (size_t)w + (size_t)x) * 4u;

                    px[(size_t)y * row + (size_t)x * 3u + 0] = s4[2];
                    px[(size_t)y * row + (size_t)x * 3u + 1] = s4[1];
                    px[(size_t)y * row + (size_t)x * 3u + 2] = s4[0];
                }
            }
            hd[2] = (unsigned char)sz; hd[3] = (unsigned char)(sz >> 8);
            hd[4] = (unsigned char)(sz >> 16); hd[5] = (unsigned char)(sz >> 24);
            hd[10] = 54; hd[14] = 40;
            hd[18] = (unsigned char)w; hd[19] = (unsigned char)(w >> 8);
            hd[22] = (unsigned char)h; hd[23] = (unsigned char)(h >> 8);
            hd[26] = 1; hd[28] = 24;
            fwrite(hd, 1, 54, f);
            fwrite(px, 1, row * (size_t)h, f);
            fclose(f);
            fprintf(stderr, "eidos: vita 3D: frame %lu (%dx%d, %u polygons, w buffer %u, clear depth %04X, "
                    "disp3dcnt %04X, alpha ref %u) written to %s\n", frame, w, h, (unsigned)s->n_polys,
                    (unsigned)s->wbuffer, (unsigned)s->clear_depth, (unsigned)s->disp3dcnt,
                    (unsigned)s->alpha_ref, name);
        }
        free(raw);
        free(px);
    }
}
#endif

/*
 * A W-buffer frame's depth from the vertex.
 *
 * The 3.30 fragment shader writes a W frame's depth itself (w / 2^24).  A GPU
 * whose fragment shader cannot write the depth (the Vita, plat_gl3d_es2.h)
 * takes it from the vertex instead, and a depth of the form 1 - c / w is one
 * a vertex can give exactly: 1 / w is linear on the screen, which is how the
 * GPU carries a depth across a triangle, so with clip z = w - 2c every pixel
 * gets 1 - c / w of its own w.  That is not w, but it rises with w, and the
 * tests are LESS and LEQUAL: the order of any two depths is w's order.  What
 * it changes is where the 24 bits lie: finest near c, and at the far end a
 * step of (far w)^2 / (c * 2^24) in w, where w / 2^24 has a step of 1.  Two
 * surfaces closer together than that step test as equal here.
 *
 * c is 0.99 of the smallest w drawn, so nothing drawn falls below depth 0.
 * The clear depth goes through the same function.
 *
 * The game's own clip is on its z (-w <= z <= w), which the replaced z no
 * longer says, so each polygon is clipped to those two planes here first
 * (the GPU clips the rest, x and y, as before).  A clipped polygon has up to
 * six corners: wv_count holds each polygon's vertex count for the draws.
 *
 * On the Vita always.  Elsewhere with EIDOS_GL_WBUF_VERTEX=1, a test of this
 * path against the shader's own depth on a desktop GPU (u_wbuf is then sent
 * as 0, so the shader hands the GPU's depth on).
 */
#define WV_FLOATS FLOATS_PER_VERTEX

static u8 *g_wv_count;
static size_t g_wv_cap;

static int wbuf_by_vertex(void)
{
#if defined(__vita__)
    return 1;
#else
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_GL_WBUF_VERTEX") != NULL;
    }
    return on;
#endif
}

/* v's n corners clipped to z >= -w (far 0) or z <= w (far 1), in place: a
 * corner inside is kept, an edge that crosses the plane gives the point on
 * it, every value carried along the edge (as the GPU's own clip does). */
static unsigned wv_clip(float (*v)[WV_FLOATS], unsigned n, int far)
{
    float out[8][WV_FLOATS];
    unsigned m = 0, i, k;

    for (i = 0; i < n; i++) {
        const float *a = v[i], *b = v[(i + 1u) % n];
        const float da = far ? a[3] - a[2] : a[3] + a[2];
        const float db = far ? b[3] - b[2] : b[3] + b[2];

        if (da >= 0.0f) {
            memcpy(out[m++], a, sizeof out[0]);
        }
        if ((da >= 0.0f) != (db >= 0.0f)) {
            const float t = da / (da - db);

            for (k = 0; k < WV_FLOATS; k++) {
                out[m][k] = a[k] + (b[k] - a[k]) * t;
            }
            m++;
        }
    }
    memcpy(v, out, (size_t)m * sizeof out[0]);
    return m;
}

/*
 * A backdrop sprite's depth from the vertex.
 *
 * The 3.30 fragment shader writes a backdrop sprite's depth itself: the depth of the sprite's place (u_zover,
 * sprite_depths) plus a twentieth of the cell's own depth against the sprite's first cell's (u_zref), held
 * between 0 and 1.  Where the fragment shader cannot write the depth (the Vita, plat_gl3d_es2.h) the vertex
 * gives it.  That depth is linear in the cell's own, so with clip z = K w + 0.05 z, where K = 2 zo - 0.95 -
 * 0.1 zref, every pixel of the cell gets zo + 0.05 (its own depth - zref).  The limits 0 and 1 are the planes
 * z = -w and z = w, at which the GPU cuts a polygon, so each corner's z is held between them here.  For a cell
 * that lies whole on one side of a limit that is the shader's result.  A cell that crosses one gets the values
 * of its corners carried across it, where the shader has the flat limit.
 *
 * On the Vita always; elsewhere with the ES 2 programs' test switch (g_bd.es2), the shader's u_zover then sent
 * as 0.  A backdrop frame is a Z-buffer frame (render_into), so the z is the polygon's own.  g->vtx holds the
 * frame's vertices polygon by polygon, in the draws' order, with the draws' rules for a polygon that is not
 * drawn and for a sprite's first cell.
 */
static int sprite_z_by_vertex(void)
{
#if defined(__vita__)
    return 1;
#else
    return g_bd.es2;
#endif
}

static void sprite_z_vertices(EidosGl *g, const G3dSnapshot *s)
{
    const G3dBackdrop *b = &s->backdrop;
    float br[4][4], sz[G3D_BACKDROP_SPRITES], zr[G3D_BACKDROP_SPRITES];
    unsigned char zr_set[G3D_BACKDROP_SPRITES];
    unsigned i, first = 0;

    bd_matrix(b, br);
    bd_sprite_depths(b, (const float (*)[4])br, sz);
    memset(zr, 0, sizeof zr);
    memset(zr_set, 0, sizeof zr_set);
    for (i = 0; i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        unsigned verts, j;
        int k;

        if (p->count < 3u || p->count > 4u) {
            continue;
        }
        verts = (p->count - 2u) * 3u;
        if (!gpu_poly_drawn(p)) {
            first += verts;
            continue;
        }
        k = bd_sprite_of(b, p);
        if (k >= 0) {
            if (!zr_set[k]) {
                const G3dVertex *v0 = &s->verts[s->idx[p->first]];

                zr[k] = v0->w != 0 ? 0.5f * ((float)v0->z / (float)v0->w) + 0.5f : 0.0f;
                zr_set[k] = 1;
            }
            if (sz[k] > 0.0f) {
                const float kk = 2.0f * sz[k] - 0.95f - 0.1f * zr[k];

                for (j = first; j < first + verts; j++) {
                    float *o = g->vtx + (size_t)j * g_vf;
                    const float z = kk * o[3] + 0.05f * o[2];

                    /* (a corner behind the camera has no depth to hold: the GPU cuts it off) */
                    o[2] = o[3] <= 0.0f ? z : z < -o[3] ? -o[3] : z > o[3] ? o[3] : z;
                }
            }
        }
        first += verts;
    }
}

#if !defined(__vita__)
/* The least and the most texture coordinates of a polygon's corners, at o. */
static void poly_range(const G3dSnapshot *s, const G3dPoly *p, float *o)
{
    unsigned k;

    for (k = 0; k < p->count; k++) {
        const G3dVertex *v = &s->verts[s->idx[p->first + k]];
        const float vs = (float)v->s, vt = (float)v->t;

        o[0] = k == 0 || vs < o[0] ? vs : o[0];
        o[1] = k == 0 || vt < o[1] ? vt : o[1];
        o[2] = k == 0 || vs > o[2] ? vs : o[2];
        o[3] = k == 0 || vt > o[3] ? vt : o[3];
    }
}
#endif

#if defined(__vita__)
#define SUN_VAO 0u                /* (no sun here: plat_sun.h) */
#endif

#if !defined(__vita__)
/* The effects of the sunk sprites; `under`: those the sprites cover (drawn before them), else the others. */
static void sunk_effects_draw(EidosGl *g, const G3dBackdrop *b, int w, int h, int under)
{
    static const int fan[6] = { 0, 1, 2, 0, 2, 3 };
    static float *vtx;
    const SunkFrame *f = sunk_frame();
    const int sun = g_sun.battle && !g_bd.es2;
    float r[4][4];
    int i, j, k, n = 0, first = 0, end = 0, last = -1;

    if (f->n_quad == 0 || b->scene == NULL || g_fx.prog == 0) {
        return;
    }
    if (vtx == NULL && (vtx = (float *)malloc(SUNK_QUADS * 84u * sizeof(float))) == NULL) {
        return;
    }
    if (g_fx.vao == 0) {
        g->glGenVertexArrays(1, &g_fx.vao);
        g->glGenBuffers(1, &g_fx.vbo);
    }
    bd_matrix(b, r);
    for (i = 0; i < f->n_quad; i++) {
        const SunkQuad *q = &f->quad[i];
        float lie[4] = { 0.0f, 0.0f, 0.0f, 0.0f };

        if (q->under != under) {
            continue;
        }
        last = i;
        if (sun && q->lie[3] > 0.0f) {
            const SunFrame *l = &g_sun.frame;

            for (k = 0; k < 3; k++) {
                const float *row = l->box[0].row[k];

                lie[k] = row[3];
                for (j = 0; j < 3; j++) {       /* (two units toward the light: off the ground it lies on) */
                    lie[k] += row[j] * (q->lie[j] + 2.0f * l->scale * l->dir[j]);
                }
            }
            lie[3] = lie[0] > 0.0f && lie[0] < 1.0f && lie[1] > 0.0f && lie[1] < 1.0f ? 1.0f : 0.0f;
        }
        for (j = 0; j < 6; j++) {
            const int c = fan[j];
            float *o = &vtx[(size_t)n * 14u], z[2];

            for (k = 0; k < 4; k++) {
                o[k] = r[k][0] * q->at[c][0] + r[k][1] * q->at[c][1] + r[k][2] * q->at[c][2] + r[k][3];
            }
            for (k = 0; k < 2; k++) {
                z[k] = o[2 + k] + q->nearer * (r[2 + k][0] * q->way[0] + r[2 + k][1] * q->way[1] + r[2 + k][2] * q->way[2]);
            }
            if (o[3] > b->znear) {      /* (whole pixels: two pieces side by side meet with no seam) */
                o[0] = (floorf((o[0] / o[3] * 0.5f + 0.5f) * (float)w + 0.5f) / (float)w * 2.0f - 1.0f) * o[3];
                o[1] = (floorf((o[1] / o[3] * 0.5f + 0.5f) * (float)h + 0.5f) / (float)h * 2.0f - 1.0f) * o[3];
            }
            o[2] = z[1] > b->znear ? z[0] / z[1] * o[3] : -o[3];
            o[4] = q->st[c][0];
            o[5] = q->st[c][1];
            memcpy(o + 6, q->rgba, 4 * sizeof(float));
            memcpy(o + 10, lie, sizeof lie);
            n++;
        }
    }
    if (n == 0) {
        return;
    }
    g->glBindVertexArray(g_fx.vao);
    g->glBindBuffer(GL_ARRAY_BUFFER, g_fx.vbo);
    g->glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)((size_t)n * 14u * sizeof(float)), vtx, GL_STREAM_DRAW);
    for (k = 0; k < 4; k++) {
        g->glEnableVertexAttribArray((GLuint)k);
        g->glVertexAttribPointer((GLuint)k, k == 1 ? 2 : 4, GL_FLOAT, GL_FALSE, 14 * sizeof(float),
                                 (void *)((k == 0 ? 0u : k == 1 ? 4u : k == 2 ? 6u : 10u) * sizeof(float)));
    }
    g->glUseProgram(g_fx.prog);
    g->glUniform1i(g_fx.texture, 0);
    g->glUniform1i(g_fx.sunmap, 6);
    if (sun) {
        g->glUniform4fv(g_fx.unit, 1, g_sun.frame.box[0].unit);
        g->glUniform4fv(g_fx.shade, 1, g_sun.frame.shade);
        g->glUniform1i(g_fx.ownmap, 11);
        g->glUniform1f(g_fx.high, g_sun.frame.dir[1]);
        g->glActiveTexture(GL_TEXTURE11);
        glBindTexture(GL_TEXTURE_2D, g_sun.own.map);
        g->glActiveTexture(GL_TEXTURE6);
        glBindTexture(GL_TEXTURE_2D, g_sun.near_.map);
    }
    g->glActiveTexture(GL_TEXTURE0);
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LESS);
    glDepthMask(GL_FALSE);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_CULL_FACE);
    glEnable(GL_BLEND);
    g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
    g->glColorMaski(1, GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
    for (i = 0; i < f->n_quad; i++) {
        if (f->quad[i].under != under) {
            continue;
        }
        end++;
        for (j = i + 1; j <= last && f->quad[j].under != under; j++) {
        }
        if (j <= last && f->quad[j].pic == f->quad[i].pic) {
            continue;
        }
        k = f->quad[i].pic % 24;
        if (g_fx.tex[k] == 0) {
            int pw, ph;
            const unsigned char *px = sunk_pic(k, &pw, &ph);

            glGenTextures(1, &g_fx.tex[k]);
            glBindTexture(GL_TEXTURE_2D, g_fx.tex[k]);
            if (px != NULL) {
                glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
                glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, pw, ph, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
            }
            tex_params(GL_NEAREST);
        }
        glBindTexture(GL_TEXTURE_2D, g_fx.tex[k]);
        glDrawArrays(GL_TRIANGLES, first * 6, (end - first) * 6);
        first = end;
    }
    g->glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    g->glBindVertexArray(0);
}

#else
/* Nothing on the Vita: its sprites are drawn as before (docs/sunk-sprites.md). */
static void sunk_effects_draw(EidosGl *g, const G3dBackdrop *b, int w, int h, int under)
{
    (void)g, (void)b, (void)w, (void)h, (void)under;
}
#endif

static int render_into(EidosGl *g, GlFb *fb, const G3dSnapshot *s, int w, int h)
{
    unsigned i, nv = 0;
    const int wvert = s->wbuffer && wbuf_by_vertex();
    int zvert = 0;      /* the backdrop sprites' depth is in the vertices (sprite_z_vertices) */
    float wv_c = 1.0f;
    size_t need;
    GpuClear clear;
    s32 bound_tex = -2;
    int prev_depth_eq = -1, prev_mask = -1;
    GLfloat toon[96];
    unsigned long long t_up, t_dr;
    int use_ms, edges, fog, backdrop, range, sun = 0, fx_drawn = 0, fx_under = 0;
    double cdepth;

    if (g == NULL || !g->have3d || s == NULL || w < 1 || h < 1) {
        return -1;
    }
    backdrop = s->backdrop.valid && g_bd.prog != 0 && !s->wbuffer;
#if defined(__vita__)
    /* An error an earlier call left is not this frame's (the check at the
     * end): vitaGL raises GL_INVALID_ENUM for each glPixelStorei parameter
     * it does not know, which the presenter's uploads and its pictures
     * set. */
    while (glGetError() != GL_NO_ERROR) {
    }
#endif
    if (fbo_resize(g, fb, w, h) != 0) {
        return -1;
    }

    /* textures: one GL texture per snapshot texture */
    while (g->n_gtex < s->n_tex) {
        if (g->n_gtex == g->cap_gtex) {
            unsigned c = g->cap_gtex ? g->cap_gtex * 2u : 16u;
            GLuint *n = (GLuint *)realloc(g->gtex, (size_t)c * sizeof(*n));
            unsigned *k;

            if (n == NULL) {
                return -1;
            }
            g->gtex = n;
            k = (unsigned *)realloc(g->gtex_key, (size_t)c * sizeof(*k));
            if (k == NULL) {
                return -1;
            }
            g->gtex_key = k;
#if !defined(__vita__)
            {
                EsrTexMeta *em = (EsrTexMeta *)realloc(g_esr_meta, (size_t)c * sizeof(*em));
                if (em == NULL) {
                    return -1;
                }
                memset(em + g_esr_meta_cap, 0, (size_t)(c - g_esr_meta_cap) * sizeof(*em));
                g_esr_meta = em;
                g_esr_meta_cap = c;
            }
#endif
            g->cap_gtex = c;
        }
        g->gtex_key[g->n_gtex] = 0;
#if !defined(__vita__)
        g_esr_meta[g->n_gtex].pack = NULL;
        g_esr_meta[g->n_gtex].gen = 0;
        g_esr_meta[g->n_gtex].shiny = 0;
#endif
        glGenTextures(1, &g->gtex[g->n_gtex]);
        glBindTexture(GL_TEXTURE_2D, g->gtex[g->n_gtex]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g->n_gtex++;
    }
#if !defined(__vita__)
    /* (vitaGL has no such parameter: the call raises GL_INVALID_ENUM there,
     * which the check at the end would take for a frame not drawn.  Its rows
     * are read as they come, and a row of RGBA texels is whole words) */
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
#endif
    t_up = eidos_prof_begin();
    /* Upload only what changed: the same snapshot is drawn twice in a frame
     * (the window's size and the DS size), and most textures stay from one
     * frame to the next.  Re-specifying a texture the GPU is still drawing
     * from can make the driver wait for that draw. */
#if !defined(__vita__)
    {
        const int esr_en = eidos_settings_get(EIDOS_OPT_REMASTER_SPRITES) != 0;
        if (esr_en && g_esr_last_enabled == 0) {
            /* Re-run ESR hash lookup for already-uploaded 256x128 textures without re-uploading vanilla pixels */
            for (i = 0; i < s->n_tex && i < g_esr_meta_cap; i++) {
                if (g_esr_meta[i].pack == NULL && s->tex[i].w == ESR_ATLAS_W && s->tex[i].h == ESR_ATLAS_H
                    && s->tex[i].rgba != NULL && !s->tex[i].cap) {
                    int shiny = 0;
                    EsrPack *ep;
                    esr_set_evict_cb(esr_gl_evict, g);
                    ep = esr_lookup(esr_hash_alpha_256x128(s->tex[i].rgba), s->tex[i].rgba, &shiny);
                    if (ep != NULL) {
                        esr_ensure_gl(ep);
                        g_esr_meta[i].pack = ep;
                        g_esr_meta[i].gen = ep->generation;
                        g_esr_meta[i].shiny = shiny;
                    }
                }
            }
        }
        g_esr_last_enabled = esr_en;
        g_esr_frame_on = esr_en;
    }
#endif
    if (!g->tex_serial_valid || g->tex_serial != s->serial) {
        for (i = 0; i < s->n_tex; i++) {
            unsigned at;

            if (g->gtex_key[i] != gpu_tex_key(&s->tex[i]) &&
                (at = gpu_tex_find(g->gtex_key, g->n_gtex, s, i)) < g->n_gtex) {
                const GLuint name = g->gtex[i];
                const unsigned key = g->gtex_key[i];

                g->gtex[i] = g->gtex[at];
                g->gtex_key[i] = g->gtex_key[at];
                g->gtex[at] = name;
                g->gtex_key[at] = key;
#if !defined(__vita__)
                {
                    EsrTexMeta tmp = g_esr_meta[i];
                    g_esr_meta[i] = g_esr_meta[at];
                    g_esr_meta[at] = tmp;
                }
#endif
            }
        }
        for (i = 0; i < s->n_tex; i++) {
            unsigned key = gpu_tex_key(&s->tex[i]);

            if (g->gtex_key[i] == key && key != 0) {
                continue;
            }
            g->gtex_key[i] = key;
            glBindTexture(GL_TEXTURE_2D, g->gtex[i]);
            /* (OpenGL ES 2.0 names the internal format as the data's) */
#if defined(__vita__)
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, (GLsizei)s->tex[i].w,
                         (GLsizei)s->tex[i].h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         s->tex[i].rgba);
#else
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, (GLsizei)s->tex[i].w,
                         (GLsizei)s->tex[i].h, 0, GL_RGBA, GL_UNSIGNED_BYTE,
                         s->tex[i].rgba);
            g_esr_meta[i].pack = NULL;
            g_esr_meta[i].gen = 0;
            g_esr_meta[i].shiny = 0;
            if (g_esr_frame_on && s->tex[i].w == ESR_ATLAS_W && s->tex[i].h == ESR_ATLAS_H
                && s->tex[i].rgba != NULL && !s->tex[i].cap) {
                int shiny = 0;
                EsrPack *ep;
                esr_set_evict_cb(esr_gl_evict, g);
                ep = esr_lookup(esr_hash_alpha_256x128(s->tex[i].rgba), s->tex[i].rgba, &shiny);
                if (ep != NULL) {
                    esr_ensure_gl(ep);
                    glBindTexture(GL_TEXTURE_2D, g->gtex[i]);
                    g_esr_meta[i].pack = ep;
                    g_esr_meta[i].gen = ep->generation;
                    g_esr_meta[i].shiny = shiny;
                }
            }
#endif
        }
        g->tex_serial = s->serial;
        g->tex_serial_valid = 1;
    }

    eidos_prof_end(EIDOS_PROF_GLUP, t_up);
    t_dr = eidos_prof_begin();
#if !defined(__vita__)
    if (!wvert) {
        sun = sun_pass(g, s);
    }
#endif
    unsigned long long t_gs = bw_clock_ns();
    /* (the test of use_ms below without its target: where that one fails,
     * the range is sent and changes nothing) */
    range = FLOATS_PER_VERTEX > FLOATS_NO_RANGE && g->integer_samples >= MSAA_SAMPLES &&
            (s->disp3dcnt & 0x10u) != 0 && (long)w * (long)h <= MSAA_MAX_PIXELS;
    g_vf = range ? FLOATS_PER_VERTEX : FLOATS_NO_RANGE;
    /* vertices: each polygon as a fan of triangles */
    need = (size_t)s->n_polys * (wvert ? 12u : 6u) * FLOATS_PER_VERTEX;
    if (need > g->cap_vtx) {
        float *n = (float *)realloc(g->vtx, need * sizeof(float));

        if (n == NULL) {
            return -1;
        }
        g->vtx = n;
        g->cap_vtx = need;
    }
    if (wvert && s->n_polys > g_wv_cap) {
        u8 *n = (u8 *)realloc(g_wv_count, s->n_polys);

        if (n == NULL) {
            return -1;
        }
        g_wv_count = n;
        g_wv_cap = s->n_polys;
    }
    if (wvert) {
        /* (see wbuf_by_vertex) each polygon clipped to the game's z planes,
         * as a fan of its corners; then every vertex's z from its w */
        float wmin = 0.0f;
        unsigned j;

        for (i = 0; i < s->n_polys; i++) {
            const G3dPoly *p = &s->polys[i];
            float cv[8][WV_FLOATS];
            unsigned n, k;

            g_wv_count[i] = 0;
            if (p->count < 3u || p->count > 4u) {
                continue;
            }
            for (k = 0; k < p->count; k++) {
                const G3dVertex *v = &s->verts[s->idx[p->first + k]];

                cv[k][0] = (float)v->x; cv[k][1] = (float)v->y;
                cv[k][2] = (float)v->z; cv[k][3] = (float)v->w;
                cv[k][4] = (float)v->s; cv[k][5] = (float)v->t;
                cv[k][6] = (float)v->r; cv[k][7] = (float)v->g; cv[k][8] = (float)v->b;
#if !defined(__vita__)
                poly_range(s, p, &cv[k][9]);
#endif
            }
            n = wv_clip(cv, p->count, 0);
            n = n >= 3u ? wv_clip(cv, n, 1) : 0u;
            if (n < 3u) {
                continue;               /* wholly outside: no vertex, no draw */
            }
            for (k = 0; k < n; k++) {
                if (cv[k][3] > 0.0f && (wmin == 0.0f || cv[k][3] < wmin)) {
                    wmin = cv[k][3];
                }
            }
            for (k = 1; k + 1u < n; k++) {
                memcpy(g->vtx + (size_t)nv * g_vf, cv[0], g_vf * sizeof(float));
                memcpy(g->vtx + (size_t)(nv + 1u) * g_vf, cv[k], g_vf * sizeof(float));
                memcpy(g->vtx + (size_t)(nv + 2u) * g_vf, cv[k + 1u], g_vf * sizeof(float));
                nv += 3u;
            }
            g_wv_count[i] = (u8)((n - 2u) * 3u);
        }
        wv_c = wmin > 0.0f ? wmin * 0.99f : 1.0f;
        for (j = 0; j < nv; j++) {
            float *o = g->vtx + (size_t)j * g_vf;

            o[2] = o[3] - 2.0f * wv_c;
        }
    }
    for (i = 0; !wvert && i < s->n_polys; i++) {
        const G3dPoly *p = &s->polys[i];
        static const unsigned fan[6] = { 0, 1, 2, 0, 2, 3 };
        unsigned tri, k, ntri;
#if !defined(__vita__)
        float rng[4];
#endif

        if (p->count < 3u || p->count > 4u) {
            continue;
        }
#if !defined(__vita__)
        if (range) {
            poly_range(s, p, rng);
        }
#endif
        ntri = p->count - 2u;
        for (tri = 0; tri < ntri * 3u; tri++) {
            const G3dVertex *v = &s->verts[s->idx[p->first + fan[tri]]];
            float *o = g->vtx + (size_t)nv * g_vf;

            o[0] = (float)v->x; o[1] = (float)v->y;
            o[2] = (float)v->z; o[3] = (float)v->w;
            o[4] = (float)v->s; o[5] = (float)v->t;
            o[6] = (float)v->r; o[7] = (float)v->g; o[8] = (float)v->b;
#if !defined(__vita__)
            if (range) {
                memcpy(o + FLOATS_NO_RANGE, rng, sizeof rng);
            }
#endif
            nv++;
            (void)k;
        }
    }
    if (backdrop && s->backdrop.n_poke > 0 && sprite_z_by_vertex()) {
        sprite_z_vertices(g, s);
        zvert = 1;
    }
    g_bd.view_w = w;
    g_bd.view_h = h;

    /* Edge marking needs the ID buffer, which the multisampled target does
     * not carry; at a large size the resolution smooths the edges anyway. */
    edges = (s->disp3dcnt & 0x20u) != 0 && g->pedge != 0 && g->edge_mode != 0 &&
            !(gpu_env(GPU_ENV_EDGE) != NULL && gpu_env(GPU_ENV_EDGE)[0] == '0');
    fog = (s->disp3dcnt & 0x80u) != 0 && g->pfog != 0;
    use_ms = g->integer_samples >= MSAA_SAMPLES &&
             (s->disp3dcnt & 0x10u) != 0 && msaa_target(g, fb, w, h);
    if (!use_ms) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, fb->fbo);
    }
    glViewport(0, 0, w, h);
    glDisable(GL_CULL_FACE);
    glDisable(GL_SCISSOR_TEST);
    glDepthMask(GL_TRUE);
    glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);

    gpu_clear_of(s, backdrop, &clear);
    glClearColor(clear.rgba[0], clear.rgba[1], clear.rgba[2], clear.rgba[3]);
    cdepth = clear.depth;
    if (wvert) {
        /* the clear plane's w (hw3d.c clear_depth_of: the 15 bits widened to
         * 24) through the same function as the polygons' */
        const u32 cd = s->clear_depth & 0x7FFFu;
        const double cw = (double)cd * 512.0 + (cd == 0x7FFFu ? 511.0 : 0.0);

        cdepth = cw > (double)wv_c ? 1.0 - (double)wv_c / cw : 0.0;
    }
    glClearDepth(cdepth);
    glStencilMask(0xFFu);
    glClearStencil(0);
#if defined(__vita__)
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
#else
    {
        /* the ID buffer is an integer target: cleared on its own, to the
         * clear plane's polygon ID (multisampled or not) */
        GLuint id4[4] = { 0, 0, 0, 0 };

        id4[0] = clear.id;
        g->glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
        g->glClearBufferfv(GL_COLOR, 0, clear.rgba);
        g->glClearBufferuiv(GL_COLOR, 1, id4);
        glClear(GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT);
    }
#endif

    if (backdrop) {
        if (s->backdrop.front_only) {
            glColorMask(GL_FALSE, GL_FALSE, GL_FALSE, GL_FALSE);
        }
        backdrop_draw(g, &s->backdrop, BD_BACK);
        g_bd.from_parts = 0;
        glColorMask(GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
    }
#if defined(__vita__)
    g_bd.idle = s->backdrop.valid || s->backdrop.warm != NULL ? 0u : g_bd.idle + 1u;
    if (g_bd.idle == 30u && g_bd.n_part > 0u) {
        backdrop_parts_free(g);
        backdrop_free_scene(0);
        g_bd.gen = 0;
    }
#endif
    if (g_bd.prog != 0 && s->backdrop.scene == NULL && s->backdrop.warm != NULL) {
        /* the battle's scene is not shown yet (the field's frames from the encounter on, the blank frames before
         * the intro's first view): a part of it sent now, so the frame it first shows only draws it */
        const BmapScene *wsc = (const BmapScene *)s->backdrop.warm;

        if (wsc->nv != 0 && (g_bd.scene != wsc || g_bd.gen != s->backdrop.warm_gen)) {
            (void)backdrop_upload(g, wsc, s->backdrop.warm_gen, s->backdrop.valid ? BD_WARM_NS : BD_EARLY_NS);
        }
    }
#if !defined(__vita__)
    if (g_bd.prog != 0 && s->backdrop.scene == NULL && s->backdrop.warm == NULL && s->backdrop.warm_tex != NULL) {
        backdrop_area((const BmapScene *)s->backdrop.warm_tex, BD_AREA_NS);
    }
#endif
    if (nv > 0) {
        gpu_slow("3D (OpenGL): vertices built, targets cleared", &t_gs);
        g->glBindVertexArray(sun ? SUN_VAO : range ? g->vao3 : g->vao3n);
        g->glBindBuffer(GL_ARRAY_BUFFER, g->vbo3);
        g->glBufferData(GL_ARRAY_BUFFER,
                        (GLsizeiptr)((size_t)nv * g_vf * sizeof(float)),
                        g->vtx, GL_STREAM_DRAW);
        gpu_slow("3D (OpenGL): vertices sent", &t_gs);
        g->glEnableVertexAttribArray(0);
        g->glVertexAttribPointer(0, 4, GL_FLOAT, GL_FALSE,
                                 g_vf * sizeof(float), (void *)0);
        g->glEnableVertexAttribArray(1);
        g->glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE,
                                 g_vf * sizeof(float),
                                 (void *)(4 * sizeof(float)));
        g->glEnableVertexAttribArray(2);
        g->glVertexAttribPointer(2, 3, GL_FLOAT, GL_FALSE,
                                 g_vf * sizeof(float),
                                 (void *)(6 * sizeof(float)));
#if !defined(__vita__)
        if (range) {
            g->glEnableVertexAttribArray(3);
            g->glVertexAttribPointer(3, 4, GL_FLOAT, GL_FALSE,
                                     g_vf * sizeof(float),
                                     (void *)(FLOATS_NO_RANGE * sizeof(float)));
        } else if (sun) {
            g->glDisableVertexAttribArray(3);
        }
        if (sun) {
            g->glBindBuffer(GL_ARRAY_BUFFER, g_sun.vbo_recv);
            g->glEnableVertexAttribArray(4);
            g->glVertexAttribPointer(4, 4, GL_FLOAT, GL_FALSE, SUN_RECV_FLOATS * sizeof(float), (void *)0);
            g->glEnableVertexAttribArray(5);
            g->glVertexAttribPointer(5, 2, GL_FLOAT, GL_FALSE, SUN_RECV_FLOATS * sizeof(float),
                                     (void *)(4 * sizeof(float)));
            g->glBindBuffer(GL_ARRAY_BUFFER, g->vbo3);
        }
#endif

        p3d_use(g, gpu_own_depth(s, backdrop), sun, backdrop && sunk_frame()->n_line > 0);
        g->glUseProgram(g->p3d);
#if !defined(__vita__)
        g_esr_prog_synced = 0;
        g_esr_frame_range = range;
        g_esr_frame_sun = sun;
        g_esr_frame_wvert = wvert;
        g_esr_frame_backdrop = backdrop;
        for (i = 0; i < 96u; i++) {
            g_esr_frame_toon[i] = (float)s->toon[i];
        }
        if (g_esr_frame_on) {
            int pid = esr_resolve_preset(eidos_settings_get(EIDOS_OPT_REMASTER_LIGHT), &s->sun);
            esr_preset_params(pid, &g_esr_frame_light);
        }
        p3d_sync_shared(g, s, 0);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glEnable(GL_BLEND);
        g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                               GL_ONE_MINUS_SRC_ALPHA);
#else
        g->glUniform1i(g->u_range, range);
        glEnable(GL_DEPTH_TEST);
        glEnable(GL_STENCIL_TEST);
        glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
        glEnable(GL_BLEND);
        g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                               GL_ONE_MINUS_SRC_ALPHA);
        for (i = 0; i < 96u; i++) {
            toon[i] = (float)s->toon[i];
        }
        g->glUniform3fv(g->u_toontab, 32, toon);
        g->glUniform1i(g->u_texture, 0);
        if (g->u_cap >= 0) {
            if (g->wide_ok && g->wide_serial == s->cap_serial) {
                g->glActiveTexture(GL_TEXTURE7);
                glBindTexture(GL_TEXTURE_2D, g->wide_tex);
                g->glUniform1i(g->u_captex, 7);
                g->glUniform4fv(g->u_capmap, 1, g->wide_map);
                g->glUniform1f(g->u_capsx, (GLfloat)s->cap_sx / 4096.0f);
            }
        }
        g->glActiveTexture(GL_TEXTURE0);
        GL_SWITCH(g, g->u_alpharef, s->alpha_ref);
        GL_SWITCH(g, g->u_highlight, s->highlight);
        GL_SWITCH(g, g->u_wbuf, wvert ? 0 : s->wbuffer);
        GL_SWITCH(g, g->u_pass, 0);
#endif
        {
            GpuRuns runs;
            RunSent sent;
            int kind, stood = 0;

            run_sent_reset(&sent);
            g_n_sunk = 0;
            if (backdrop) {
                sunk_lines(s, w, h);
                sunk_over(g);
            }
            gpu_runs_begin(&runs, s, backdrop, wvert ? g_wv_count : NULL, zvert);
            while ((kind = gpu_runs_next(&runs)) != GPU_RUNS_END) {
                /* (sunk.h: right after the sprites, so that a move's own polygons, Surf's wave, go over it as they
                 * go over the sprites; they write no depth to tell) */
                const int effects = kind == GPU_RUNS_DRAW && stood && !fx_drawn && backdrop && s->backdrop.n_poke > 0 && runs.run.zo <= 0.0f;

                const int below = kind == GPU_RUNS_DRAW && !stood && backdrop && s->backdrop.n_poke > 0 && runs.run.zo > 0.0f;

                stood |= kind == GPU_RUNS_DRAW && runs.run.zo > 0.0f;
                if (kind == GPU_RUNS_LEAVES || effects || below) {
                    if (below) {
                        sunk_effects_draw(g, &s->backdrop, w, h, 1);
                        fx_under = 1;
                    } else if (effects) {
                        sunk_effects_draw(g, &s->backdrop, w, h, 0);
                        fx_drawn = 1;
                    } else {
                        backdrop_draw(g, &s->backdrop, runs.pass);
                        g_bd.from_parts = 0;
                    }
                    /* (the game's polygons again: their buffer, program and state as before the loop,
                     * and nothing of a run taken as sent) */
                    g->glBindVertexArray(sun ? SUN_VAO : range ? g->vao3 : g->vao3n);
                    g->glBindBuffer(GL_ARRAY_BUFFER, g->vbo3);
                    g->glUseProgram(g->p3d);
                    glEnable(GL_DEPTH_TEST);
                    glEnable(GL_STENCIL_TEST);
                    glStencilOp(GL_KEEP, GL_KEEP, GL_REPLACE);
                    glEnable(GL_BLEND);
                    g->glBlendFuncSeparate(GL_ONE, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                                           GL_ONE_MINUS_SRC_ALPHA);
                    g->glActiveTexture(GL_TEXTURE0);
                    prev_depth_eq = -1;
                    prev_mask = -1;
                    bound_tex = -2;
                    run_sent_reset(&sent);
                }
                if (kind == GPU_RUNS_DRAW) {
                    draw_run(g, s, &runs.run, runs.first, runs.verts, &prev_depth_eq, &prev_mask, &bound_tex, &sent);
                }
            }
        }
    }
    if (backdrop && s->backdrop.n_poke > 0) {
        backdrop_draw(g, &s->backdrop, BD_FRONT);
        g_bd.from_parts = 0;
        if (!fx_under) {
            sunk_effects_draw(g, &s->backdrop, w, h, 1);
        }
        if (!fx_drawn) {
            sunk_effects_draw(g, &s->backdrop, w, h, 0);
        }
    }
    glDepthMask(GL_TRUE);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_STENCIL_TEST);
    glDisable(GL_BLEND);
#if !defined(__vita__)
    g->glColorMaski(1, GL_TRUE, GL_TRUE, GL_TRUE, GL_TRUE);
#endif
    if (use_ms) {
        /* resolve the samples into the frame's targets: the colour averaged,
         * the ID buffer and the depth from one sample (integer and depth
         * targets do not average), which the passes below read */
        static const GLenum c0[1] = { GL_COLOR_ATTACHMENT0 };
        static const GLenum c1[1] = { GL_COLOR_ATTACHMENT1 };
        static const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };

        gpu_slow("3D (OpenGL): polygons drawn", &t_gs);
        g->glBindFramebuffer(GL_READ_FRAMEBUFFER, fb->ms_fbo);
        g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb->fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        g->glDrawBuffers(1, c0);
        g->glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
        if (edges || fog) {
            glReadBuffer(GL_COLOR_ATTACHMENT1);
            g->glDrawBuffers(1, c1);
            g->glBlitFramebuffer(0, 0, w, h, 0, 0, w, h, GL_COLOR_BUFFER_BIT, GL_NEAREST);
            g->glBlitFramebuffer(0, 0, w, h, 0, 0, w, h,
                                 GL_DEPTH_BUFFER_BIT | GL_STENCIL_BUFFER_BIT, GL_NEAREST);
        }
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        g->glDrawBuffers(2, both);
        gpu_slow("3D (OpenGL): the many-sample picture resolved", &t_gs);
    }
    if (edges) {
        edge_pass(g, fb, s, w, cdepth);
    }
    if (fog) {
        fog_pass(g, fb, s);
    }
    gpu_slow("3D (OpenGL): outlines and fog", &t_gs);
#if defined(__vita__)
    vita_dump_target(s, w, h);          /* (EIDOS_VITA_G3D_DUMP: a test's picture) */
#endif
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    eidos_prof_end(EIDOS_PROF_GLDRAW, t_dr);
    return glGetError() == GL_NO_ERROR ? 0 : -1;
}

static int render_with_aa(EidosGl *g, GlFb *fb, const G3dSnapshot *s, int w, int h)
{
    g3d_hw_set_wide_capture(g != NULL && g->u_cap >= 0);
    if (g != NULL && g->u_cap >= 0 && s != NULL && s->cap_serial != 0u && s->cap_serial != g->wide_serial) {
        /* a new capture: the wide picture of the field it was taken of */
        g->wide_serial = s->cap_serial;
        eidos_gl_wide_take(g);
    }
    if (g != NULL && s != NULL && w > 0 && h > 0 &&
        g->integer_samples < MSAA_SAMPLES && (s->disp3dcnt & 0x10u) != 0 &&
        (long)w * h <= MSAA_MAX_PIXELS && !g->es) {
        /* (not on a phone: four times a phone screen's pixels every frame
         * cost more than a frame's time there, and at its density the
         * resolution already smooths the edges) */
        /* Some GL implementations (including Apple's) cannot multisample
         * integer attachments. Render the complete scene and postprocesses
         * at 2x instead, then average only the normalized colour target. */
        G3dSnapshot sample = *s;
        static const GLenum color[1] = { GL_COLOR_ATTACHMENT0 };
        static const GLenum both[2] = { GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1 };

        sample.disp3dcnt &= ~0x10u;
        if (render_into(g, &g->fb[2], &sample, w * 2, h * 2) != 0 ||
            fbo_resize(g, fb, w, h) != 0) {
            return -1;
        }
        g->glBindFramebuffer(GL_READ_FRAMEBUFFER, g->fb[2].fbo);
        g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, fb->fbo);
        glReadBuffer(GL_COLOR_ATTACHMENT0);
        g->glDrawBuffers(1, color);
        g->glBlitFramebuffer(0, 0, w * 2, h * 2, 0, 0, w, h,
                             GL_COLOR_BUFFER_BIT, GL_LINEAR);
        g->glDrawBuffers(2, both);
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return glGetError() == GL_NO_ERROR ? 0 : -1;
    }
    return render_into(g, fb, s, w, h);
}

void eidos_gl_set_edges(EidosGl *g, int mode)
{
    if (g != NULL) {
        g->edge_mode = mode < 0 ? 0 : mode > 2 ? 2 : mode;
    }
}

int eidos_gl_render3d(EidosGl *g, const G3dSnapshot *s, int w, int h)
{
    int look, rc;

    if (g == NULL) return -1;
    look = eidos_settings_get(EIDOS_OPT_SHADOWS) | (eidos_settings_get(EIDOS_OPT_SHADOW_INTENSITY) << 4);
    /* 30 fps scenes (field, Pokemon Center) present the same 3D snapshot on
     * two consecutive vblanks: reuse fb[0] without rebuilding/re-uploading
     * vertices or re-running the shadow/3D/post passes. */
    if (g->have3d && g->fb0_valid && s != NULL && s->serial != 0u
        && g->fb0_serial == s->serial && g->fb0_w == w && g->fb0_h == h
        && g->fb0_edge == g->edge_mode && g->fb0_look == look
        && g->fb[0].color != 0 && g->fb[0].w == w && g->fb[0].h == h
        && !s->backdrop.valid
        && !(s->cap_serial != 0u && s->cap_serial != g->wide_serial)) {
        g3d_hw_set_wide_capture(g->u_cap >= 0);
        return 0;
    }
    rc = render_with_aa(g, &g->fb[0], s, w, h);
    if (rc == 0 && s != NULL && s->serial != 0u && !s->backdrop.valid) {
        g->fb0_valid = 1;
        g->fb0_serial = s->serial;
        g->fb0_w = w;
        g->fb0_h = h;
        g->fb0_edge = g->edge_mode;
        g->fb0_look = look;
    } else {
        g->fb0_valid = 0;
    }
    return rc;
}

static int read_fb(EidosGl *g, const GlFb *fb, unsigned char *out, int w, int h)
{
    unsigned char *raw;
    unsigned long long t_rd;

    raw = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
    if (raw == NULL) {
        return -1;
    }
    t_rd = eidos_prof_begin();
    g->glBindFramebuffer(GL_FRAMEBUFFER, fb->fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, raw);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    eidos_prof_end(EIDOS_PROF_GLREAD, t_rd);
    t_rd = eidos_prof_begin();
    gpu_unpremultiply(raw, out, w, h, 1);
    eidos_prof_end(EIDOS_PROF_UNPREM, t_rd);
    free(raw);
    return 0;
}

/* Start reading `fb` into the pack buffer without waiting for the GPU. */
static int read_fb_start(EidosGl *g, const GlFb *fb, int w, int h)
{
    if (g->pbo == 0) {
        g->glGenBuffers(1, &g->pbo);
    }
    g->glBindBuffer(GL_PIXEL_PACK_BUFFER, g->pbo);
    g->glBufferData(GL_PIXEL_PACK_BUFFER, (GLsizeiptr)((size_t)w * (size_t)h * 4u),
                    NULL, GL_STREAM_READ);
    g->glBindFramebuffer(GL_FRAMEBUFFER, fb->fbo);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, (void *)0);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    g->pbo_pending = 1;
    return 0;
}

/* Collect the read started earlier (one frame ago). */
static int read_fb_finish(EidosGl *g, unsigned char *out, int w, int h)
{
    const unsigned char *raw;
    int rc = -1;

    if (!g->pbo_pending) {
        return 1;
    }
    g->glBindBuffer(GL_PIXEL_PACK_BUFFER, g->pbo);
    raw = (const unsigned char *)g->glMapBuffer(GL_PIXEL_PACK_BUFFER, GL_READ_ONLY);
    if (raw != NULL) {
        unsigned long long t0 = eidos_prof_begin();

        gpu_unpremultiply(raw, out, w, h, 1);
        eidos_prof_end(EIDOS_PROF_UNPREM, t0);
        g->glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
        rc = 0;
    }
    g->glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    g->pbo_pending = 0;
    return rc;
}

int eidos_gl_read3d(EidosGl *g, unsigned char *out, int w, int h)
{
    if (g == NULL || out == NULL || g->fb[0].w != w || g->fb[0].h != h) {
        return -1;
    }
    return read_fb(g, &g->fb[0], out, w, h);
}

/* The frame at DS size, top-down non-premultiplied RGBA: what the software
 * rasteriser's frame is, for the 2D compositor and the display capture.
 * 1 = unchanged since the last call (out is not touched).  With `async` the
 * GPU is not waited for: the call returns the frame read one call ago (the
 * first call returns 1), so the picture lags a frame but the CPU never
 * stalls. */
int eidos_gl_read3d_1x(EidosGl *g, const G3dSnapshot *s, unsigned char *out,
                       int async)
{
    int got = 1;

    if (g == NULL || !g->have3d || s == NULL || out == NULL) {
        return -1;
    }
    if (g->read_valid && s->serial == g->read_serial) {
        return 1;
    }
    if (render_with_aa(g, &g->fb[1], s, 256, 192) != 0) {
        g->read_valid = 0;
        return -1;
    }
#if defined(__vita__)
    /* no pixel pack buffer there: the frame is read at once.  On the console
     * the target's memory is the program's own to read; an emulator has to
     * copy the surface back for it (Vita3K: disable-surface-sync off), and
     * hands back black when it does not. */
    async = 0;
#endif
    if (async) {
        got = read_fb_finish(g, out, 256, 192);
        read_fb_start(g, &g->fb[1], 256, 192);
    } else {
        g->pbo_pending = 0;
        if (read_fb(g, &g->fb[1], out, 256, 192) != 0) {
            g->read_valid = 0;
            return -1;
        }
        got = 0;
    }
    g->read_serial = s->serial;
    g->read_valid = 1;
    return got;
}
