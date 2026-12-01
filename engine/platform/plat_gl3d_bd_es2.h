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
 * the cloud dome and the pass drawn again over a Pokemon.  Here each of
 * those is a program of its own with one discard.  This file holds the
 * first: the map itself (k_fsb with u_sky off, u_front 0 and no clearance
 * entry), its texture, its alpha window and its fog.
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
    "    if (drop) { discard; }\n"
    "    gl_FragColor = vec4(c.rgb * a, a);\n"
    "}\n";

#endif
