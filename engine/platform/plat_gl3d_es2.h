/*
 * engine/platform/plat_gl3d_es2.h -- the DS 3D engine's shaders for a GPU of
 * OpenGL ES 2.0's class (the PS Vita through vitaGL).  Included by
 * plat_gl3d.c, which draws with them where the GLSL 3.30 sources cannot be
 * compiled.
 *
 * Such a GPU has no integer textures, no second colour target and no
 * integer arithmetic of its own, so against k_vs3 / k_fs3:
 *
 *   - the sources are OpenGL ES 2.0's GLSL as written (attribute, varying,
 *     texture2D, gl_FragColor): they do not go through plat_gl.c's
 *     vita_glsl, and the three vertex attributes are bound by name
 *     (eidos_gl_compile_es2);
 *   - every value the 3.30 shader holds in an int is a float holding a whole
 *     number here.  The DS's colour arithmetic stays below 2^16, which a
 *     32-bit float holds exactly.  A shift right is a division by a power of
 *     two and a floor, exact in floating point; a division by 31, 63 or 255
 *     adds half a unit to the dividend before the floor, so a quotient that
 *     is a whole number cannot land just under it on a GPU that divides by
 *     multiplying with a reciprocal (the nearest other quotient is 1/63
 *     away, the half unit moves it 1/126);
 *   - a texel is read at its centre with a nearest filter, which is the
 *     texel itself (texelFetch's result);
 *   - there is no polygon ID target: edge marking and fog, the two passes
 *     that read it, are not drawn by these shaders;
 *   - the fragment shader does not write the depth: the GPU's own, from the
 *     vertex, is the Z buffer's.  A depth it writes lands as the nearest one
 *     whatever its value (Vita3K with the console's compiler, 2026-12-01:
 *     written from gl_FragCoord.z, or from the clip z and w handed down as a
 *     varying, only the first polygon drawn passed the test afterwards).  A
 *     frame with the W buffer therefore gets its depth from the vertex as
 *     well: plat_gl3d.c clips its polygons to the game's z planes and gives
 *     each vertex the clip z that makes the GPU's depth 1 - c / w
 *     (wbuf_by_vertex), with no word of it in these shaders.  A backdrop
 *     sprite's depth (u_zover) comes from the vertex the same way
 *     (plat_gl3d.c sprite_z_vertices).
 *
 * The rules are k_fs3's, line for line: see plat_gl3d.c's file comment.
 */
#ifndef EIDOS_PLAT_GL3D_ES2_H
#define EIDOS_PLAT_GL3D_ES2_H

/* (the DS's clip space has 12 fraction bits: the same point, its numbers of
 * the size a GPU expects) */
static const char *k_vs3_es2 =
    "attribute vec4 a_pos;\n"
    "attribute vec2 a_st;\n"
    "attribute vec3 a_rgb;\n"
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "void main() {\n"
    "    v_st = a_st;\n"
    "    v_rgb = a_rgb;\n"
    "    gl_Position = a_pos * (1.0 / 4096.0);\n"
    "}\n";

static const char *k_fs3_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform float u_mode;\n"        /* 0 modulate, 1 decal, 2 toon/highlight */
    "uniform float u_alpha5;\n"
    "uniform float u_tex;\n"
    "uniform sampler2D u_texture;\n"
    /* (every switch and size is a float uniform here, sent with glUniform1f,
     * 2f and 4f: with integer uniforms, once several were set, a run of
     * polygons drawn alone left no pixel; Vita3K with the console's
     * compiler, 2026-12-01) */
    "uniform vec2 u_texsize;\n"
    "uniform vec4 u_wrap;\n"         /* repeat s, repeat t, flip s, flip t */
    "uniform float u_alpharef;\n"
    "uniform float u_toon;\n"
    "uniform float u_highlight;\n"
    "uniform vec3 u_toontab[32];\n"
    "uniform float u_front;\n"
    "uniform float u_back;\n"
    "uniform float u_pass;\n"
    "uniform vec4 u_sfog;\n"
    /* v & (size - 1) and v & (size * 2 - 1) of a power-of-two size, as
     * v - m * floor(v / m): the division by a power of two and the floor are
     * exact, and a negative v wraps as the mask wraps it.  Not GLSL's mod:
     * with mod(v, m) here the field's tree leaves and the plaza's tile lines
     * were not drawn, and with this form they are (Vita3K with the
     * console's compiler, 2026-12-01).  vitaGL's GLSL header defines
     * mod(x,y) as fmod(x,y), whose result takes a negative x's sign. */
    "float wrapc(float v, float size, float rep, float flip) {\n"
    "    if (size <= 0.0) { return 0.0; }\n"
    "    if (rep < 0.5) { return min(max(v, 0.0), size - 1.0); }\n"
    "    if (flip > 0.5) {\n"
    "        float k = v - size * 2.0 * floor(v / (size * 2.0));\n"
    "        if (k >= size) { k = size * 2.0 - 1.0 - k; }\n"
    "        return k;\n"
    "    }\n"
    "    return v - size * floor(v / size);\n"
    "}\n"
    "float mod6(float a8, float b8) {\n"
    "    float a6 = floor(a8 / 4.0);\n"
    "    float b6 = floor(b8 / 4.0);\n"
    "    float r = floor(((a6 + 1.0) * (b6 + 1.0) - 1.0) / 64.0);\n"
    "    r = min(r, 63.0);\n"
    "    return floor((r * 255.0 + 0.5) / 63.0);\n"
    "}\n"
    "float mod5(float a, float b) {\n"
    "    float r = floor(((a + 1.0) * (b + 1.0) - 1.0) / 32.0);\n"
    "    return min(r, 31.0);\n"
    "}\n"
    "void main() {\n"
    "    if (gl_FrontFacing) { if (u_front < 0.5) { discard; } }\n"
    "    else { if (u_back < 0.5) { discard; } }\n"
    "    vec3 c = min(max(floor(v_rgb + 0.001), vec3(0.0, 0.0, 0.0)), vec3(255.0, 255.0, 255.0));\n"
    "    vec3 hl = vec3(0.0, 0.0, 0.0);\n"
    "    if (u_toon > 0.5) {\n"
    "        vec3 e = floor(u_toontab[int(floor(c.r / 8.0))] + 0.5);\n"
    "        if (u_highlight > 0.5) { hl = e; c.g = c.r; c.b = c.r; }\n"
    "        else { c = e; }\n"
    "    }\n"
    "    float a5 = u_alpha5;\n"
    "    vec3 col = c;\n"
    "    if (u_tex > 0.5) {\n"
    "        vec2 ts = u_texsize;\n"
    "        float x = wrapc(floor(v_st.x / 16.0), ts.x, u_wrap.x, u_wrap.z);\n"
    "        float y = wrapc(floor(v_st.y / 16.0), ts.y, u_wrap.y, u_wrap.w);\n"
    "        vec4 tc = floor(texture2D(u_texture, (vec2(x, y) + 0.5) / ts) * 255.0 + 0.5);\n"
    "        if (u_mode > 0.5 && u_mode < 1.5) {\n"
    "            float ta = floor(tc.a / 8.0);\n"
    "            col = floor((tc.rgb * ta + c * (31.0 - ta) + 0.5) / 31.0);\n"
    "        } else {\n"
    "            col = vec3(mod6(tc.r, c.r), mod6(tc.g, c.g), mod6(tc.b, c.b));\n"
    "            a5 = mod5(floor(tc.a / 8.0), u_alpha5);\n"
    "        }\n"
    "    }\n"
    "    col = min(col + hl, vec3(255.0, 255.0, 255.0));\n"
    /* k_fs3's three rules in one discard: the three as statements of their
     * own, each of which draws right alone, left no pixel at all (Vita3K
     * with the console's compiler, 2026-12-01) */
    "    bool drop = (u_pass > 0.5 && u_pass < 1.5 && a5 < 31.0) || (u_pass > 1.5 && a5 >= 31.0)\n"
    "             || a5 == 0.0 || a5 <= u_alpharef;\n"
    "    if (drop) { discard; }\n"
    "    float a = a5 / 31.0;\n"
    "    gl_FragColor = vec4(mix(col / 255.0, u_sfog.rgb, u_sfog.a) * a, a);\n"
    "}\n";

/* The common polygons' programs: modulated, not toon, no fog (draw_run's
 * fast path).  k_fs3_es2 works the DS's arithmetic out for every pixel and
 * may drop any of them, so the GPU could hide nothing behind anything.
 * Here the sampler wraps the texture, the coordinate comes straight from the
 * vertex, the faces are culled before (render_into), and an opaque polygon
 * neither drops nor blends.  A colour may differ by one step.
 * 0: opaque texture; 1: texture with alpha; 2: no texture. */
static const char *k_vs3f_es2 =
    "attribute vec4 a_pos;\n"
    "attribute vec2 a_st;\n"
    "attribute vec3 a_rgb;\n"
    "uniform vec2 u_st;\n"
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "void main() {\n"
    "    v_st = a_st * u_st;\n"
    "    v_rgb = a_rgb * (1.0 / 255.0);\n"
    "    gl_Position = a_pos * (1.0 / 4096.0);\n"
    "}\n";
static const char *const k_fs3f_es2[3] = {
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform sampler2D u_texture;\n"
    "void main() {\n"
    "    gl_FragColor = vec4(texture2D(u_texture, v_st).rgb * v_rgb, 1.0);\n"
    "}\n",
    /* u_al: the polygon's alpha, and the two a pixel's has to be between */
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform sampler2D u_texture;\n"
    "uniform vec4 u_al;\n"
    "void main() {\n"
    "    vec4 t = texture2D(u_texture, v_st);\n"
    "    float a = t.a * u_al.x;\n"
    "    if (a < u_al.y || a > u_al.z) { discard; }\n"
    "    gl_FragColor = vec4(t.rgb * v_rgb * a, a);\n"
    "}\n",
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform vec4 u_al;\n"
    "void main() {\n"
    "    gl_FragColor = vec4(v_rgb * u_al.x, u_al.x);\n"
    "}\n",
};

/* 0 of the above with its texels' edges mixed over about a pixel.  The window
 * shows a texel 2.8 pixels wide: taken whole, texels are 2 or 3 pixels wide by
 * where they fall, and as the view moves they change from one to the other, a
 * floor's all over the screen.  The texture is sampled GL_LINEAR. */
static const char *k_fs3s_es2 =
    "varying vec2 v_st;\n"
    "varying vec3 v_rgb;\n"
    "uniform sampler2D u_texture;\n"
    "uniform vec4 u_tsize;\n"
    "void main() {\n"
    "    vec2 t = v_st * u_tsize.xy;\n"
    "    vec2 seam = floor(t + 0.5);\n"
    "    vec2 p = seam + min(max((t - seam) * 2.0, vec2(-0.5, -0.5)), vec2(0.5, 0.5));\n"
    "    gl_FragColor = vec4(texture2D(u_texture, p * u_tsize.zw).rgb * v_rgb, 1.0);\n"
    "}\n";

#endif
