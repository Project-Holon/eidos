/*
 * engine/platform/plat_gl3d_bd_es2.h -- the battle backdrop's shaders (the
 * real map behind a one-screen battle, plat_gl3d.c k_vsb / k_fsb) for a GPU
 * of OpenGL ES 2.0's class: the PS Vita through vitaGL.  Included by
 * plat_gl3d.c.
 *
 * Written under the rules plat_gl3d_es2.h found for that compiler: the
 * sources are OpenGL ES 2.0's GLSL as it is (attribute, varying,
 * texture2D, gl_FragColor), every switch is a float uniform compared with
 * 0.5, a vector is compared with any(notEqual()), and a fragment shader has
 * one discard, taken on one condition.
 *
 * k_fsb is one shader with seven discards and an early return, for the map,
 * the cloud dome and the pass drawn again over a Pokemon.  Here each thing
 * the game's own frames draw is a program of its own with one discard:
 *
 *   k_fsb_es2      the map (k_fsb with u_sky off, u_front 0 and no clearance
 *                  entry): its texture, its alpha window and its fog
 *   k_fsb_clr_es2  the map in a frame with clearance entries: the trees and
 *                  the surfaces the camera's clearance takes out, then the
 *                  same
 *   k_fsb_sky_es2  the cloud dome
 *
 * k_fsb's pass over a Pokemon (u_front 1, with u_leaf, u_only and u_tint) is
 * the spot editor's (G3dBackdrop.front_only): the game never draws it, and
 * it has no program here.  The game's own pass after its sprites (u_front 3)
 * and its depth passes for the grass leaves are the map's program again.
 *
 * The fragment sources are also what the test switch EIDOS_GL_BD_ES2=1 runs
 * on a desktop GPU, under a GLSL 3.30 prelude (plat_gl3d.c bd_es2_program).
 */
#ifndef EIDOS_PLAT_GL3D_BD_ES2_H
#define EIDOS_PLAT_GL3D_BD_ES2_H

/* k_vsb, line for line (u_bb a float: 0 none, 1 faces the camera, 2 turns
 * about y only) */
static const char *k_vsb_es2 =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_st;\n"
    "attribute vec4 a_rgb;\n"
    "uniform vec4 u_r0;\n"
    "uniform vec4 u_r1;\n"
    "uniform vec4 u_r2;\n"
    "uniform vec4 u_r3;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_pivot;\n"
    "uniform float u_lift;\n"
    "uniform float u_bb;\n"
    "uniform vec3 u_uv0;\n"
    "uniform vec3 u_uv1;\n"
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "varying float v_tag;\n"
    "varying vec3 v_pos;\n"
    "void main() {\n"
    "    vec3 q = a_pos;\n"
    "    if (u_bb > 0.5) {\n"
    "        vec3 z = u_eye - u_pivot;\n"
    "        if (u_bb > 1.5) { z.y = 0.0; }\n"
    "        z = normalize(z);\n"
    "        vec3 x = normalize(cross(vec3(0.0, 1.0, 0.0), z));\n"
    "        vec3 y = cross(z, x);\n"
    "        vec3 o = a_pos - u_pivot;\n"
    "        q = u_pivot + x * o.x + y * o.y + z * o.z;\n"
    "    }\n"
    "    q.y += u_lift;\n"
    "    vec4 p = vec4(q, 1.0);\n"
    "    v_pos = q;\n"
    "    v_st = vec2(dot(u_uv0, vec3(a_st, 1.0)), dot(u_uv1, vec3(a_st, 1.0)));\n"
    "    v_rgb = a_rgb.rgb;\n"
    "    v_tag = a_rgb.a * 255.0;\n"
    "    gl_Position = vec4(dot(u_r0, p), dot(u_r1, p), dot(u_r2, p), dot(u_r3, p));\n"
    "}\n";

#if defined(__vita__)
/* The Vita's fast programs (plat_gl3d.c bd_fast_use): k_vsb_es2 and k_fsb_es2 with no fog, no tag and the picture
 * always there; the solid parts with no discard either. */
static const char *k_vsb_fast_es2 =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_st;\n"
    "attribute vec4 a_rgb;\n"
    "uniform vec4 u_r0;\n"
    "uniform vec4 u_r1;\n"
    "uniform vec4 u_r2;\n"
    "uniform vec4 u_r3;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_pivot;\n"
    "uniform float u_lift;\n"
    "uniform float u_bb;\n"
    "uniform vec3 u_uv0;\n"
    "uniform vec3 u_uv1;\n"
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "void main() {\n"
    "    vec3 q = a_pos;\n"
    "    if (u_bb > 0.5) {\n"
    "        vec3 z = u_eye - u_pivot;\n"
    "        if (u_bb > 1.5) { z.y = 0.0; }\n"
    "        z = normalize(z);\n"
    "        vec3 x = normalize(cross(vec3(0.0, 1.0, 0.0), z));\n"
    "        vec3 y = cross(z, x);\n"
    "        vec3 o = a_pos - u_pivot;\n"
    "        q = u_pivot + x * o.x + y * o.y + z * o.z;\n"
    "    }\n"
    "    q.y += u_lift;\n"
    "    vec4 p = vec4(q, 1.0);\n"
    "    v_st = vec2(dot(u_uv0, vec3(a_st, 1.0)), dot(u_uv1, vec3(a_st, 1.0)));\n"
    "    v_rgb = a_rgb.rgb;\n"
    "    gl_Position = vec4(dot(u_r0, p), dot(u_r1, p), dot(u_r2, p), dot(u_r3, p));\n"
    "}\n";

static const char *k_fsb_cut_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "uniform float u_cut;\n"
    "uniform float u_cut_hi;\n"
    "void main() {\n"
    "    vec4 c = texture2D(u_texture, v_st);\n"
    "    float a = c.a * u_alpha;\n"
    "    bool drop = a < u_cut || a >= u_cut_hi;\n"
    "    if (u_cut > 0.4) { a = 1.0; }\n"
    "    if (drop) { discard; }\n"
    "    gl_FragColor = vec4(c.rgb * v_rgb * a, a);\n"
    "}\n";

static const char *k_fsb_solid_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform sampler2D u_texture;\n"
    "void main() {\n"
    "    vec4 c = texture2D(u_texture, v_st);\n"
    "    gl_FragColor = vec4(c.rgb * v_rgb, 1.0);\n"
    "}\n";

/* k_vsb_es2 for the cloud dome drawn after the map's solid parts: behind all of them. */
static const char *k_vsb_sky_es2 =
    "attribute vec3 a_pos;\n"
    "attribute vec2 a_st;\n"
    "attribute vec4 a_rgb;\n"
    "uniform vec4 u_r0;\n"
    "uniform vec4 u_r1;\n"
    "uniform vec4 u_r2;\n"
    "uniform vec4 u_r3;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_pivot;\n"
    "uniform float u_lift;\n"
    "uniform float u_bb;\n"
    "uniform vec3 u_uv0;\n"
    "uniform vec3 u_uv1;\n"
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "varying float v_tag;\n"
    "varying vec3 v_pos;\n"
    "void main() {\n"
    "    vec3 q = a_pos;\n"
    "    if (u_bb > 0.5) {\n"
    "        vec3 z = u_eye - u_pivot;\n"
    "        if (u_bb > 1.5) { z.y = 0.0; }\n"
    "        z = normalize(z);\n"
    "        vec3 x = normalize(cross(vec3(0.0, 1.0, 0.0), z));\n"
    "        vec3 y = cross(z, x);\n"
    "        vec3 o = a_pos - u_pivot;\n"
    "        q = u_pivot + x * o.x + y * o.y + z * o.z;\n"
    "    }\n"
    "    q.y += u_lift;\n"
    "    vec4 p = vec4(q, 1.0);\n"
    "    v_pos = q;\n"
    "    v_st = vec2(dot(u_uv0, vec3(a_st, 1.0)), dot(u_uv1, vec3(a_st, 1.0)));\n"
    "    v_rgb = a_rgb.rgb;\n"
    "    v_tag = a_rgb.a * 255.0;\n"
    "    float w = dot(u_r3, p);\n"
    "    gl_Position = vec4(dot(u_r0, p), dot(u_r1, p), w * 0.9999, w);\n"
    "}\n";
#endif

/* The map: k_fsb from "vec4 c = vec4(v_rgb, 1.0)" on, with its one discard
 * (the alpha window) taken after the colour is made. */
static const char *k_fsb_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "varying float v_tag;\n"
    "varying vec3 v_pos;\n"
    "uniform vec4 u_fog;\n"
    "uniform vec4 u_fogc;\n"
    "uniform vec4 u_fog2;\n"
    "uniform vec4 u_dark;\n"
    "uniform float u_least;\n"
    "uniform float u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "uniform float u_cut;\n"
    "uniform float u_cut_hi;\n"
    "void main() {\n"
    "    vec4 c = vec4(v_rgb, 1.0);\n"
    "    if (u_tex > 0.5) { c = c * texture2D(u_texture, v_st); }\n"
    "    float a = c.a * u_alpha;\n"
    "    bool drop = a < u_cut || a >= u_cut_hi;\n"
    "#if __VERSION__ >= 330\n"
    "    if (drop) { discard; }\n"
    "#endif\n"
    "    if (u_cut > 0.4) { a = 1.0; }\n"
    "    if (u_fogc.a > 0.0) {\n"
    "        float t = dot(v_pos, u_fog.xyz) - u_fog.w;\n"
    "        float f = clamp(t, 0.0, 1.0);\n"
    "        if (u_fogc.a > 1.0) {\n"
    "            t = max(t, 0.0);\n"
    "            f = clamp((u_fogc.a - 1.0) * t / (1.0 + t), 0.0, 1.0);\n"
    "            if (any(notEqual(u_fog2.xyz, vec3(0.0, 0.0, 0.0)))) {\n"
    "                float g = max(dot(v_pos, u_fog2.xyz) - u_fog2.w, 0.0);\n"
    "                f = max(f, clamp((u_fogc.a - 1.0) * g / (1.0 + g), 0.0, 1.0));\n"
    "            }\n"
    "        }\n"
    "        c.rgb = mix(c.rgb, u_fogc.rgb, f);\n"
    "    }\n"
    "    if (u_dark.w > 0.0) {\n"
    "        float near = 1.0 - smoothstep(u_dark.z, u_dark.w, length(v_pos.xz - u_dark.xy));\n"
    "        c.rgb *= mix(u_least, 1.0, near * (1.0 - smoothstep(1.2, 4.0, v_pos.y)));\n"
    "    }\n"
    "    if (drop) { discard; }\n"
    "    gl_FragColor = vec4(c.rgb * a, a);\n"
    "}\n";

/* The map in a frame with clearance entries (G3dBackdrop.clear): k_fsb's two
 * u_nclr blocks before the map's body above.  Each reason not to draw the
 * pixel goes into `drop`, taken with the alpha window at the one discard.
 *
 *   - The four derivatives are taken once, at the top, outside every branch.
 *   - k_fsb's three loops over the entries are one loop here.  Its length is
 *     BD_NCLR, which the program's first line defines (plat_gl3d.c compiles
 *     one program a length, and a frame takes the shortest that holds its
 *     entries): the compiler unrolls a loop, so a pixel pays for the length,
 *     not for the entries in use.
 *   - An entry is taken whole, as one vector: the entry itself inside the
 *     count, zeros past it (which are no entry: neither a tree's negative
 *     radius nor a ball's positive one).  The loop's body then has no
 *     branch: each entry gives one truth value, made of comparisons joined
 *     with && and ||.  This is the form found to work there, by test
 *     (Vita3K with the console's compiler, 2026-12-01, Route 3, where the
 *     tree of tag 35 stands at the camera and is out).  What was seen:
 *       - as k_fsb has it, an `if` for the count around an `if` for a tree
 *         entry around the `if` of the tag: the tag test never held and the
 *         tree stayed drawn, on 44,969 pixels.  A statement inside that
 *         copied the whole entry to a vector, to read it back as a colour,
 *         changed nothing, and the four values it read back were right;
 *       - the body as one expression, the entry read from the list as it
 *         is (vec4 e = u_clr[i]): the tree stayed drawn;
 *       - the same with that copy statement in the loop: the tree was
 *         gone, on no pixel;
 *       - the body as one expression and the entry through the select, as
 *         here: the tree is gone.
 *     Why the two middle cases differ is not known: the copy statement has
 *     no part in the result.  The cause is in the compiler or in Vita3K's
 *     reading of its output, and a console may behave another way.
 *   - u_mid is k_fsb's `mid` (the middle of the Pokemon, or the camera's
 *     target with none), which is the same for every pixel: plat_gl3d.c
 *     makes it, so the Pokemon's places are not in this shader.
 *
 * The sign of a derivative along y differs between GPUs (the Vita's frame is
 * top down).  Every use below is of a product of two such terms or of an
 * absolute value, so the sign is not in the result. */
static const char *k_fsb_clr_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "varying float v_tag;\n"
    "varying vec3 v_pos;\n"
    "uniform vec3 u_eye;\n"
    "uniform vec3 u_mid;\n"
    "uniform vec4 u_fog;\n"
    "uniform vec4 u_fogc;\n"
    "uniform vec4 u_fog2;\n"
    "uniform vec4 u_dark;\n"
    "uniform float u_least;\n"
    "uniform float u_tex;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "uniform float u_cut;\n"
    "uniform float u_cut_hi;\n"
    "uniform float u_grass;\n"
    "uniform vec4 u_clr[BD_NCLR];\n"
    "uniform float u_nclr;\n"
    "uniform float u_steep;\n"
    "void main() {\n"
    "    vec3 px = dFdx(v_pos);\n"
    "    vec3 py = dFdy(v_pos);\n"
    "    vec2 sx = dFdx(v_st);\n"
    "    vec2 sy = dFdy(v_st);\n"
    "#if __VERSION__ >= 330\n"
    "    vec4 c = vec4(v_rgb, 1.0);\n"
    "    if (u_tex > 0.5) { c = c * texture2D(u_texture, v_st); }\n"
    "    float a = c.a * u_alpha;\n"
    "    if (a < u_cut || a >= u_cut_hi) { discard; }\n"
    "    if (v_tag > 0.5 || u_grass < 0.5) {\n"
    "#endif\n"
    "    vec3 nf = cross(px, py);\n"
    "    float ln = length(nf);\n"
    "    bool drop = false;\n"
    /* a tree (k_fsb's first block): the span of the fragment's own repeat of
     * the picture along an upright card */
    "    bool tree = v_tag > 0.5;\n"
    "    bool level = abs(nf.y) > 0.7 * ln;\n"
    "    float det = sx.x * sy.y - sy.x * sx.y;\n"
    "    vec3 cp = v_pos;\n"
    "    vec2 sd = vec2(0.0, 0.0);\n"
    "    float sh = 0.0;\n"
    "    if (!level && abs(det) > 1e-12) {\n"
    "        vec3 dpdu = (px * sy.y - py * sx.y) / det;\n"
    "        if (length(dpdu) < 200.0) {\n"
    "            cp = v_pos + dpdu * (floor(v_st.x) + 0.5 - v_st.x);\n"
    "            sh = 0.5 * length(dpdu.xz);\n"
    "            if (sh > 1e-6) { sd = dpdu.xz / (2.0 * sh); }\n"
    "        }\n"
    "    }\n"
    /* the camera's clearance (k_fsb's second block): the surfaces a ball
     * takes out */
    "    vec3 ev = normalize(u_eye - v_pos);\n"
    "    bool edge = abs(dot(nf, ev)) < 0.35 * ln;\n"
    "    bool between = dot(nf, u_eye - v_pos) * dot(nf, u_mid - v_pos) < 0.0 || edge;\n"
    "    bool top = ln > 1e-9 && abs(nf.y) / ln >= 0.7 && v_pos.y > u_mid.y + 1.5 && edge;\n"
    "    bool ball = u_grass < 0.5 && v_tag < 0.5\n"
    "             && ((between && ln > 1e-9 && abs(nf.y) / ln < u_steep) || top);\n"
    "    for (int i = 0; i < BD_NCLR; i++) {\n"
    "        vec4 e = (float(i) < u_nclr) ? u_clr[i] : vec4(0.0, 0.0, 0.0, 0.0);\n"
    "#if __VERSION__ >= 330\n"
    "        if (e.w < 0.0 && tree) {\n"
    "            if (v_tag > 254.5 && length(v_pos.xz - e.xz) < -e.w + 1.5) { discard; }\n"
    "            if (abs(v_tag - e.y) < 0.5) {\n"
    "                vec2 rel = cp.xz - e.xz;\n"
    "                float al = dot(rel, sd);\n"
    "                float d = length(vec2(max(abs(al) - sh, 0.0), length(rel - al * sd)));\n"
    "                if (d < (level ? 40.0 : -e.w)) { discard; }\n"
    "            }\n"
    "        } else if (e.w > 0.0 && ball && length(v_pos - e.xyz) < e.w) { discard; }\n"
    "#else\n"
    "        vec2 rel = cp.xz - e.xz;\n"
    "        float al = dot(rel, sd);\n"
    "        float d = length(vec2(max(abs(al) - sh, 0.0), length(rel - al * sd)));\n"
    "        bool canopy = v_tag > 254.5 && length(v_pos.xz - e.xz) < -e.w + 1.5;\n"
    "        bool own = abs(v_tag - e.y) < 0.5 && d < (level ? 40.0 : -e.w);\n"
    "        bool out_tree = e.w < 0.0 && tree && (canopy || own);\n"
    "        bool in_ball = e.w > 0.0 && ball && length(v_pos - e.xyz) < e.w;\n"
    "        drop = drop || out_tree || in_ball;\n"
    "#endif\n"
    "    }\n"
    "#if __VERSION__ >= 330\n"
    "    }\n"
    "#else\n"
    "    vec4 c = vec4(v_rgb, 1.0);\n"
    "    if (u_tex > 0.5) { c = c * texture2D(u_texture, v_st); }\n"
    "    float a = c.a * u_alpha;\n"
    "    drop = drop || a < u_cut || a >= u_cut_hi;\n"
    "#endif\n"
    "    if (u_cut > 0.4) { a = 1.0; }\n"
    "    if (u_fogc.a > 0.0) {\n"
    "        float t = dot(v_pos, u_fog.xyz) - u_fog.w;\n"
    "        float f = clamp(t, 0.0, 1.0);\n"
    "        if (u_fogc.a > 1.0) {\n"
    "            t = max(t, 0.0);\n"
    "            f = clamp((u_fogc.a - 1.0) * t / (1.0 + t), 0.0, 1.0);\n"
    "            if (any(notEqual(u_fog2.xyz, vec3(0.0, 0.0, 0.0)))) {\n"
    "                float g = max(dot(v_pos, u_fog2.xyz) - u_fog2.w, 0.0);\n"
    "                f = max(f, clamp((u_fogc.a - 1.0) * g / (1.0 + g), 0.0, 1.0));\n"
    "            }\n"
    "        }\n"
    "        c.rgb = mix(c.rgb, u_fogc.rgb, f);\n"
    "    }\n"
    "    if (u_dark.w > 0.0) {\n"
    "        float near = 1.0 - smoothstep(u_dark.z, u_dark.w, length(v_pos.xz - u_dark.xy));\n"
    "        c.rgb *= mix(u_least, 1.0, near * (1.0 - smoothstep(1.2, 4.0, v_pos.y)));\n"
    "    }\n"
    "#if __VERSION__ < 330\n"
    "    if (drop) { discard; }\n"
    "#endif\n"
    "    gl_FragColor = vec4(c.rgb * a, a);\n"
    "}\n";

/* The cloud dome: k_fsb's u_sky block.  u_texsize is the picture's size
 * (textureSize has no form here); its two discards are one condition (the
 * division by e is by 0.01 at least, for the pixels the condition drops). */
static const char *k_fsb_sky_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "varying float v_tag;\n"
    "varying vec3 v_pos;\n"
    "uniform vec3 u_eye;\n"
    "uniform sampler2D u_texture;\n"
    "uniform float u_alpha;\n"
    "uniform vec4 u_sky;\n"
    "uniform vec3 u_skyu;\n"
    "uniform vec3 u_skyv;\n"
    "uniform vec2 u_texsize;\n"
    "void main() {\n"
    "    vec3 d = normalize(v_pos - u_eye);\n"
    "    float e = d.y + u_sky.w;\n"
    "    vec3 q = vec3(u_eye.xz + d.xz / max(e, 0.01) * u_sky.y, 1.0);\n"
    "    vec2 st = fract(vec2(dot(u_skyu, q), dot(u_skyv, q)));\n"
    "    vec4 t = texture2DLod(u_texture, (floor(st * u_texsize) + 0.5) / u_texsize, 0.0);\n"
    "    float a = t.a * u_alpha * smoothstep(0.01, 0.12, e);\n"
    "    if (e < 0.01 || a < 0.004) { discard; }\n"
    "    gl_FragColor = vec4(v_rgb * t.rgb * a, a);\n"
    "}\n";

#endif
