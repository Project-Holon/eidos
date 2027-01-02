/*
 * engine/platform/plat_gl_es2.h -- the presenter's two programs that put the
 * GPU's 3D frame on a screen, for a GPU of OpenGL ES 2.0's class (the PS Vita
 * through vitaGL).  Included by plat_gl.c.
 *
 *   k_fs3s_es2   plat_gl.c's k_fs3: a DS screen whose 3D layer the GPU drew
 *   k_fsw_es2    plat_gl.c's k_fsw: the one-screen world
 *
 * The rules are those shaders', statement for statement; read their comments
 * for what each rule is for.  What differs is the form, each point found by
 * test (Vita3K with the console's compiler, 2026-12-01):
 *
 *   - OpenGL ES 2.0's GLSL as written (attribute, varying, texture2D,
 *     gl_FragColor), compiled as it is (eidos_gl_compile_es2), not through
 *     vita_glsl's rewrite of the GLSL 3.30 sources;
 *   - no integer arithmetic.  A texel's place is a vec2 of whole numbers and
 *     the texel is read at its centre (the textures here are linear, and the
 *     centre of a texel is the texel exactly).  The 3.30 world shader
 *     compiled there, and then took branches its values did not lead to (its
 *     switches read 0, its 3D frame was right, and it painted the screen's
 *     own colour or black); one of its integer blocks stopped the emulator's
 *     shader translator outright.  The switches are float uniforms too
 *     (plat_gl_int.h's GL_SWITCH): in the 3D draw's shader integer uniforms
 *     were stored wrong once several were set.  And no GLSL mod, with
 *     which that shader lost textures that repeat (plat_gl3d_es2.h);
 *   - one assignment of the result at the end, in an if / else chain with
 *     the 3.30 shader's order of precedence, in place of its early returns;
 *   - the nine texels of the dilation are nine reads, not a loop: a loop
 *     whose bounds are a run-time value has to be unrolled by a compiler of
 *     this class;
 *   - the pixel's place comes from the quad's coordinate `uv`, not from
 *     gl_FragCoord, whose y there depends on which target the library last
 *     drew to.
 */
#ifndef EIDOS_PLAT_GL_ES2_H
#define EIDOS_PLAT_GL_ES2_H

/* plat_gl.c's k_vs: the quad's corner is attribute 0 (eidos_gl_quad_vao). */
static const char *k_vs_es2 =
    "attribute vec2 vgl_corner;\n"
    "uniform vec4 rect;\n"
    "varying vec2 uv;\n"
    "void main() {\n"
    "    uv = vec2(vgl_corner.x, 1.0 - vgl_corner.y);\n"
    "    gl_Position = vec4(mix(rect.xy, rect.zw, vgl_corner), 0.0, 1.0);\n"
    "}\n";

/* What the two fragment shaders share: a texel by its place, the sharp
 * sampler (plat_gl.c's SHARP_FN), two colours' equality, and whether the
 * screen and the screen with its 3D off differ at a texel. */
#define ES2_FS_COMMON \
    "varying vec2 uv;\n" \
    "uniform sampler2D tex;\n" \
    "uniform sampler2D behind;\n" \
    "uniform sampler2D g3d;\n" \
    "uniform sampler2D zero;\n" \
    "uniform vec2 texsize;\n" \
    "uniform float bmode;\n" \
    "uniform float dil;\n" \
    "uniform float hasz;\n" \
    "uniform float bfac;\n" \
    "uniform vec3 sent;\n" \
    "vec3 texel(sampler2D s, vec2 p) {\n" \
    "    return texture2D(s, (p + 0.5) / texsize).rgb;\n" \
    "}\n" \
    "vec2 in_image(vec2 p) {\n" \
    "    return min(max(p, vec2(0.0, 0.0)), texsize - 1.0);\n" \
    "}\n" \
    "vec3 sharp(sampler2D s, vec2 at, vec2 dstsize) {\n" \
    "    vec2 t = at * texsize;\n" \
    "    vec2 sc = dstsize / texsize;\n" \
    "    vec3 r;\n" \
    "    if (sc.x >= 1.0 && sc.x == floor(sc.x) && sc.y == floor(sc.y) && sc.x == sc.y) {\n" \
    "        r = texel(s, in_image(floor(t)));\n" \
    "    } else {\n" \
    "        vec2 seam = floor(t + 0.5);\n" \
    "        vec2 p = seam + min(max((t - seam) * sc, vec2(-0.5, -0.5)), vec2(0.5, 0.5));\n" \
    "        p = mix(t, p, step(vec2(1.0, 1.0), sc));\n" \
    "        r = texture2D(s, p / texsize).rgb;\n" \
    "    }\n" \
    "    return r;\n" \
    "}\n" \
    "bool same(vec3 a, vec3 b) {\n" \
    "    return a.r == b.r && a.g == b.g && a.b == b.b;\n" \
    "}\n" \
    "float differ(vec2 p) {\n" \
    "    vec2 q = in_image(p);\n" \
    "    return same(texel(tex, q), texel(behind, q)) ? 0.0 : 1.0;\n" \
    "}\n" \
    /* m of the 3.30 shaders: the texel ip, and with `dil` its eight neighbours */ \
    "float differ_near(vec2 ip) {\n" \
    "    float m = differ(ip);\n" \
    /* (the neighbours only where the texel alone does not answer: every use \
     * asks no more than whether any differs) */ \
    "    if (dil > 0.5 && m < 0.5) {\n" \
    "        m = m + differ(ip + vec2(-1.0, -1.0)) + differ(ip + vec2(0.0, -1.0)) + differ(ip + vec2(1.0, -1.0))\n" \
    "              + differ(ip + vec2(-1.0, 0.0)) + differ(ip + vec2(1.0, 0.0))\n" \
    "              + differ(ip + vec2(-1.0, 1.0)) + differ(ip + vec2(0.0, 1.0)) + differ(ip + vec2(1.0, 1.0));\n" \
    "    }\n" \
    "    return m;\n" \
    "}\n" \
    /* the 3D over what is behind it, and the 2D the game blends over the 3D \
     * (`zero`: the screen composed with a black 3D layer) */ \
    "vec3 with_3d(vec3 P, float A, vec3 b, vec2 ip, vec2 at, vec2 dstsize) {\n" \
    "    vec3 d = P + (1.0 - A) * b;\n" \
    "    if (hasz > 0.5) {\n" \
    "        vec2 c = in_image(ip);\n" \
    "        vec3 zt = texel(tex, c);\n" \
    "        vec3 zx = texel(zero, c);\n" \
    "        if (!same(zt, zx)) {\n" \
    "            float zw = min(max((zt.g - zx.g) / sent.g, 0.0), 1.0);\n" \
    "            if (bmode > 0.5 && bmode < 1.5) { d = max(d - vec3(bfac, bfac, bfac), vec3(0.0, 0.0, 0.0)); }\n" \
    "            d = min(vec3(1.0, 1.0, 1.0), sharp(zero, at, dstsize) + zw * d);\n" \
    "        }\n" \
    "    }\n" \
    "    return d;\n" \
    "}\n"

static const char *k_fs3s_es2 =
    ES2_FS_COMMON
    "uniform vec2 dstsize;\n"
    "void main() {\n"
    "    vec2 ip = floor(uv * texsize);\n"
    "    vec3 res;\n"
    "    if (differ_near(ip) < 0.5) {\n"
    "        res = sharp(tex, uv, dstsize);\n"
    "    } else {\n"
    "        vec4 g = texture2D(g3d, vec2(uv.x, 1.0 - uv.y));\n"
    "        vec3 P = g.rgb;\n"
    "        float A = g.a;\n"
    "        if (bmode > 0.5 && bmode < 1.5) { P = (1.0 - bfac) * P + bfac * A; }\n"
    "        else if (bmode > 1.5) { P = (1.0 - bfac) * P; }\n"
    "        res = with_3d(P, A, sharp(behind, uv, dstsize), ip, uv, dstsize);\n"
    "    }\n"
    "    gl_FragColor = vec4(res, 1.0);\n"
    "}\n";

static const char *k_fsw_es2 =
    ES2_FS_COMMON
    "uniform vec4 dsr;\n"
    "uniform vec2 win;\n"
    "uniform float hide2d;\n"
    "uniform float crop;\n"
    "uniform vec3 bd;\n"
    "uniform sampler2D held;\n"
    "uniform float under;\n"
    "uniform sampler2D side;\n"
    "uniform float wide;\n"
    "void main() {\n"
    /* fc: the place in the world's viewport, y up; f: the same, y down */
    "    vec2 fc = vec2(uv.x, 1.0 - uv.y) * win;\n"
    "    vec2 f = uv * win;\n"
    "    vec2 duv = (f - dsr.xy) / dsr.zw;\n"
    "    vec4 g = texture2D(g3d, crop > 0.5 && crop < 1.5 ? vec2(duv.x, 1.0 - duv.y) : fc / win);\n"
    "    vec3 P = g.rgb;\n"
    "    float A = g.a;\n"
    "    if (bmode > 0.5 && bmode < 1.5) { P = (1.0 - bfac) * P + bfac * A; }\n"
    "    else if (bmode > 1.5) { P = (1.0 - bfac) * P; }\n"
    "    bool in_x = duv.x >= 0.0 && duv.x < 1.0;\n"
    "    bool in_y = duv.y >= 0.0 && duv.y < 1.0;\n"
    "    bool inside = hide2d < 0.5 && in_x && in_y;\n"
    "    vec3 res;\n"
    "    if (crop > 0.5 && !(in_x && in_y)) {\n"
    /* a scene drawn for the DS's own frame: nothing outside its rectangle */
    "        res = vec3(0.0, 0.0, 0.0);\n"
    "    } else if (!inside && wide > 0.5 && hide2d < 0.5 && in_y) {\n"
    /* a move's effect background past the screen's sides: DS column cx of
     * 512, `behind` the first 256 and `side` the rest (both 256 x 192) */
    "        float cx = floor(duv.x * 256.0);\n"
    "        cx = cx - 512.0 * floor(cx / 512.0);\n"
    "        float cy = min(max(floor(duv.y * 192.0), 0.0), 191.0);\n"
    "        vec3 wb = cx < 256.0 ? texture2D(behind, (vec2(cx, cy) + 0.5) / vec2(256.0, 192.0)).rgb\n"
    "                             : texture2D(side, (vec2(cx - 256.0, cy) + 0.5) / vec2(256.0, 192.0)).rgb;\n"
    "        res = P + (1.0 - A) * wb;\n"
    "    } else {\n"
    /* the kept picture of the field under the world, when the view asks */
    "        vec3 hb = vec3(0.0, 0.0, 0.0);\n"
    "        if (under > 0.5) {\n"
    "            hb = texture2D(held, fc / win).rgb * (under > 1.5 ? 1.0 : 0.5);\n"
    "            if (bmode > 0.5 && bmode < 1.5) { hb = (1.0 - bfac) * hb + bfac; }\n"
    "            else if (bmode > 1.5) { hb = (1.0 - bfac) * hb; }\n"
    "        }\n"
    "        if (!inside) {\n"
    /* outside the DS rectangle: the 3D over the backdrop (or the kept
     * picture), unless one of the two edge-row rules below takes the pixel */
    "            res = P + (1.0 - A) * (under > 0.5 ? hb : bd);\n"
    "            if (hide2d < 0.5 && in_y) {\n"
    "                vec2 e = vec2(duv.x < 0.0 ? 0.0 : texsize.x - 1.0,\n"
    "                              min(max(floor(duv.y * texsize.y), 0.0), texsize.y - 1.0));\n"
    "                vec2 eo = vec2(texsize.x - 1.0 - e.x, e.y);\n"
    "                vec2 ec = vec2(floor(texsize.x / 2.0), e.y);\n"
    "                vec3 et = texel(tex, e);\n"
    "                bool rowflat = same(et, texel(tex, eo)) && same(et, texel(tex, ec));\n"
    "                if (same(et, texel(behind, e)) && (max(et.r, max(et.g, et.b)) < 0.03 || rowflat)) {\n"
    /* the game covers its screen's edge with black, or with one colour
     * across the row: it reaches out to the window's edge */
    "                    res = et;\n"
    "                } else if (hasz > 0.5) {\n"
    /* the same layer half blended over the 3D */
    "                    vec3 ex = texel(zero, e);\n"
    "                    bool xflat = same(ex, texel(zero, eo)) && same(ex, texel(zero, ec));\n"
    "                    if (!same(et, ex) && (max(ex.r, max(ex.g, ex.b)) < 0.03 || xflat)) {\n"
    "                        float ew = min(max((et.g - ex.g) / sent.g, 0.0), 1.0);\n"
    "                        res = ex + ew * (bmode > 0.5 && bmode < 1.5 ? P - bfac * A : P);\n"
    "                    }\n"
    "                }\n"
    "            }\n"
    "        } else {\n"
    /* inside the DS rectangle: the screen as it is where it has no 3D, the
     * 3D over the screen with its 3D off elsewhere */
    "            vec2 ip = floor(duv * texsize);\n"
    "            if (differ_near(ip) < 0.5) {\n"
    "                res = under > 0.5 ? hb : sharp(tex, duv, dsr.zw);\n"
    "            } else {\n"
    "                res = with_3d(P, A, under > 0.5 ? hb : sharp(behind, duv, dsr.zw), ip, duv, dsr.zw);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    gl_FragColor = vec4(res, 1.0);\n"
    "}\n";

/* The one-screen world's common case (plat_gl.c vita_world): the CPU has
 * made the rules above into one picture, `over`: a texel's colour, and in its
 * alpha whether the 3D is in front of it.  264 texels wide: the DS screen's
 * 256 and, 4 on each side, what shows past its edges. */
static const char *k_vsv_es2 =
    "attribute vec2 vgl_corner;\n"
    "uniform vec4 at;\n"
    "varying vec2 v_g;\n"
    "varying vec2 v_t;\n"
    "void main() {\n"
    "    v_g = vgl_corner;\n"
    "    v_t = at.xy + vec2(vgl_corner.x, 1.0 - vgl_corner.y) * at.zw;\n"
    "    gl_Position = vec4(vgl_corner * 2.0 - 1.0, 0.0, 1.0);\n"
    "}\n";
static const char *k_fsv_es2 =
    "varying vec2 v_g;\n"
    "varying vec2 v_t;\n"
    "uniform sampler2D over;\n"
    "uniform sampler2D g3d;\n"
    "uniform vec2 sc;\n"
    "uniform vec2 bri;\n"
    "void main() {\n"
    "    vec2 seam = floor(v_t + 0.5);\n"
    "    vec2 p = seam + min(max((v_t - seam) * sc, vec2(-0.5, -0.5)), vec2(0.5, 0.5));\n"
    "    vec4 o = texture2D(over, p * vec2(1.0 / 264.0, 1.0 / 192.0));\n"
    "    vec4 g = texture2D(g3d, v_g);\n"
    "    gl_FragColor = vec4(o.rgb * (1.0 - o.a * g.a) + (g.rgb * bri.x + g.a * bri.y) * o.a, 1.0);\n"
    "}\n";

/* As k_fsv_es2, with a picture that repeats (an attack's background, plat_gl.c
 * vita_fx) behind all of the 3D. */
static const char *k_fsx_es2 =
    "varying vec2 v_g;\n"
    "varying vec2 v_t;\n"
    "uniform sampler2D over;\n"
    "uniform sampler2D g3d;\n"
    "uniform vec2 sc;\n"
    "uniform vec2 bri;\n"
    "uniform vec2 inv;\n"
    "void main() {\n"
    "    vec2 seam = floor(v_t + 0.5);\n"
    "    vec2 p = seam + min(max((v_t - seam) * sc, vec2(-0.5, -0.5)), vec2(0.5, 0.5));\n"
    "    vec4 o = texture2D(over, p * inv);\n"
    "    vec4 g = texture2D(g3d, v_g);\n"
    "    gl_FragColor = vec4(o.rgb * (1.0 - g.a) + g.rgb * bri.x + g.a * bri.y, 1.0);\n"
    "}\n";

/* A blur pass over a quarter-size target (plat_gl.c vita_blur), nine taps
 * in place of k_fsb's thirteen; `dir` is a tap's step in the picture's own
 * units.  The picture's rows run bottom-up. */
static const char *k_fsq_es2 =
    "varying vec2 uv;\n"
    "uniform sampler2D src;\n"
    "uniform vec2 dir;\n"
    "uniform float tint;\n"
    "void main() {\n"
    "    vec2 q = vec2(uv.x, 1.0 - uv.y);\n"
    "    vec3 c = texture2D(src, q).rgb * 0.16;\n"
    "    c = c + (texture2D(src, q + dir).rgb + texture2D(src, q - dir).rgb) * 0.148;\n"
    "    c = c + (texture2D(src, q + dir * 2.0).rgb + texture2D(src, q - dir * 2.0).rgb) * 0.122;\n"
    "    c = c + (texture2D(src, q + dir * 3.0).rgb + texture2D(src, q - dir * 3.0).rgb) * 0.09;\n"
    "    c = c + (texture2D(src, q + dir * 4.0).rgb + texture2D(src, q - dir * 4.0).rgb) * 0.06;\n"
    "    gl_FragColor = vec4(c * tint, 1.0);\n"
    "}\n";

/* A bottom-up picture as it is, at a tint and an alpha. */
static const char *k_fsm_es2 =
    "varying vec2 uv;\n"
    "uniform sampler2D src;\n"
    "uniform vec2 mixes;\n"
    "void main() {\n"
    "    gl_FragColor = vec4(texture2D(src, vec2(uv.x, 1.0 - uv.y)).rgb * mixes.x, mixes.y);\n"
    "}\n";

#endif
