/*
 * engine/platform/plat_gl.c -- the GPU presenter (see plat_gl.h).
 *
 * No loader library: the GL 3.3 entry points past 1.1 are fetched with
 * SDL_GL_GetProcAddress.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "plat_gl_int.h"
#include "prof.h"
#include "settings.h"

#if defined(__vita__)
#include <stdint.h>
#include "plat_gl_es2.h"
#include "vita_step.h"
#include "plat_thread.h"
/* vitaGL (VitaSDK): its own header would declare the GL calls a second
 * time beside SDL_opengl.h, so the few calls used here are declared. */
GLboolean vglInitWithCustomSizes(int pool_size, int width, int height, int ram_pool_size,
                                 int cdram_pool_size, int phycont_pool_size, int cdlg_pool_size,
                                 int msaa);
void *vglGetProcAddress(const char *name);
void vglSwapBuffers(GLboolean has_commondialog);
void vglWaitVblankStart(GLboolean enable);
void glBindAttribLocation(GLuint program, GLuint index, const GLchar *name);

static int g_vita_vsync;
static void vw_init(EidosGl *g);
#endif

void eidos_gl_set_vsync(EidosGl *g, int on)
{
    (void)g;
#if defined(__vita__)
    g_vita_vsync = on != 0;
    vglWaitVblankStart(on ? GL_TRUE : GL_FALSE);
#else
    SDL_GL_SetSwapInterval(on ? 1 : 0);
#endif
}

static int gl_vsync_on(void)
{
#if defined(__vita__)
    return g_vita_vsync;
#else
    int interval = 0;

    return SDL_GL_GetSwapInterval(&interval) && interval != 0;
#endif
}

void eidos_gl_make_current(EidosGl *g)
{
#if defined(__vita__)
    (void)g;
#else
    SDL_GL_MakeCurrent(g->window, g->ctx);
#endif
}

static EidosGl *g_made;         /* the presenter there is */

int eidos_gl_thread(int take)
{
#if defined(__wasm__)
    (void)take;                 /* (the calls are the host program's, on the thread that made the context) */
    return 0;
#else
#if !defined(__vita__)          /* vitaGL has no context of a thread's: one caller at a time is all it asks */
    if (g_made != NULL && take >= 0) {
        SDL_GL_MakeCurrent(g_made->window, take ? g_made->ctx : NULL);
    }
#endif
    return g_made != NULL;
#endif
}

/* The full quad's vertex array.  The shaders work the corner out from
 * gl_VertexID, so it needs no buffer, except on the Vita, where the corner
 * is attribute 0 (vita_glsl) and the array holds the four corners. */
void eidos_gl_quad_vao(EidosGl *g, GLuint *vao)
{
    g->glGenVertexArrays(1, vao);
#if defined(__vita__)
    {
        static const GLfloat corners[8] = { 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 1.f, 1.f };

        if (g->quad_vbo == 0) {
            g->glGenBuffers(1, &g->quad_vbo);
            g->glBindBuffer(GL_ARRAY_BUFFER, g->quad_vbo);
            g->glBufferData(GL_ARRAY_BUFFER, sizeof(corners), corners, GL_STATIC_DRAW);
        }
        g->glBindVertexArray(*vao);
        g->glBindBuffer(GL_ARRAY_BUFFER, g->quad_vbo);
        g->glVertexAttribPointer(0, 2, GL_FLOAT, GL_FALSE, 0, NULL);
        g->glEnableVertexAttribArray(0);
        g->glBindVertexArray(0);
        g->glBindBuffer(GL_ARRAY_BUFFER, 0);
    }
#endif
}

static const char *k_vs =
    "#version 330 core\n"
    "uniform vec4 rect;\n"          /* x0, y0, x1, y1 in NDC */
    "out vec2 uv;\n"
    "void main() {\n"
    "    vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    uv = vec2(c.x, 1.0 - c.y);\n"
    "    gl_Position = vec4(mix(rect.xy, rect.zw, c), 0.0, 1.0);\n"
    "}\n";

/*
 * Sharp bilinear: a texel stays its own colour except across the seam to its
 * neighbour, where the blend is one output pixel wide whatever the scale.  Let
 * t be the texture coordinate in texels, `seam` the nearest texel boundary and
 * sc the output pixels per texel: sample at seam + clamp((t - seam) * sc, -0.5,
 * 0.5).  Linear filtering at a seam is an even mix of the two texels, at half a
 * texel from it the pure texel.  At a whole-number scale every output pixel
 * centre is exactly half an output pixel from a seam, so it is pure nearest;
 * there the texel is read directly, because a GPU with low-precision
 * interpolation (macOS's virtual GPU) lands a hair off the centre and mixes
 * in the neighbour.  Below 1:1 it is plain linear.
 */
#define SHARP_FN \
    "vec3 sharp(sampler2D s, vec2 uv, vec2 texsize, vec2 dstsize) {\n" \
    "    vec2 t = uv * texsize;\n" \
    "    vec2 sc = dstsize / texsize;\n" \
    "    if (sc.x >= 1.0 && all(equal(sc, floor(sc))) && sc.x == sc.y)\n" \
    "        return texelFetch(s, ivec2(clamp(floor(t), vec2(0.0), texsize - 1.0)), 0).rgb;\n" \
    "    vec2 seam = floor(t + 0.5);\n" \
    "    vec2 p = seam + clamp((t - seam) * sc, -0.5, 0.5);\n" \
    "    p = mix(t, p, step(vec2(1.0), sc));\n" \
    "    return texture(s, p / texsize).rgb;\n" \
    "}\n"

static const char *k_fs =
    "#version 330 core\n"
    "uniform sampler2D tex;\n"
    "uniform vec2 texsize;\n"
    "uniform vec2 dstsize;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    SHARP_FN
    "void main() {\n"
    "    color = vec4(sharp(tex, uv, texsize, dstsize), 1.0);\n"
    "}\n";

/* The sentinel colour as `tex` shows it at full weight: the master brightness, down or up, takes the same share of
 * every difference between two pictures.  (Left out, a blended 3D layer was faded twice.) */
static void sent_colour(GLfloat out[3], int bmode, float bfac)
{
    const float left = bmode == 0 ? 1.f : bfac < 0.98f ? 1.f - bfac : 0.02f;

    out[0] = 84.f / 255.f * left;
    out[1] = 168.f / 255.f * left;
    out[2] = 52.f / 255.f * left;
}

/*
 * A screen whose 3D layer the GPU drew.  `tex` is the screen composed with
 * the software 3D, `behind` the same screen with the 3D layer off, both at DS
 * resolution; `g3d` is the GPU's premultiplied 3D frame at any size.  Where
 * the two small images differ (dilated by one pixel, because the GPU's edges
 * land between the DS pixels) the 3D shows through the GPU frame:
 *   result = P + (1 - A) * behind
 * with the master brightness folded in exactly:
 *   up   (1 - f) P + f A + (1 - A) behind
 *   down (1 - f) P + (1 - A) behind
 * Everywhere else the screen shows as it is.  A 2D layer the game blends
 * over the 3D (the battle's message box: BG1 at full strength over 7/16 of
 * the 3D) is kept too: `zero` is the screen composed with an opaque black 3D
 * layer, so at a pixel where it differs from `tex` it is what the 2D adds,
 * and the difference over the sentinel colour `sent` (the 3D layer `tex`
 * was composed with) is how much of the 3D shows:
 *   result = zero + w * (the 3D as above),  w = (tex - zero) / sent
 * where the 3D goes without the white of the brightness: `zero` has it.
 * A pixel the dilation adds, where the two agree, shows the 3D as before.
 */
static const char *k_fs3 =
    "#version 330 core\n"
    "uniform sampler2D tex;\n"
    "uniform sampler2D behind;\n"
    "uniform sampler2D g3d;\n"
    "uniform vec2 texsize;\n"
    "uniform vec2 dstsize;\n"
    "uniform int bmode;\n"
    "uniform int dil;\n"
    "uniform float bfac;\n"
    "uniform sampler2D zero;\n"
    "uniform int hasz;\n"
    "uniform vec3 sent;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    SHARP_FN
    "void main() {\n"
    "    ivec2 sz = ivec2(texsize);\n"
    "    ivec2 ip = ivec2(floor(uv * texsize));\n"
    "    bool m = false;\n"
    "    int rad = (dil != 0) ? 1 : 0;\n"
    "    for (int dy = -rad; dy <= rad; dy++) {\n"
    "        for (int dx = -rad; dx <= rad; dx++) {\n"
    "            ivec2 q = clamp(ip + ivec2(dx, dy), ivec2(0), sz - 1);\n"
    "            if (any(notEqual(texelFetch(tex, q, 0).rgb, texelFetch(behind, q, 0).rgb))) { m = true; }\n"
    "        }\n"
    "    }\n"
    "    if (!m) {\n"
    "        color = vec4(sharp(tex, uv, texsize, dstsize), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    vec4 g = texture(g3d, vec2(uv.x, 1.0 - uv.y));\n"
    "    vec3 P = g.rgb;\n"
    "    float A = g.a;\n"
    "    if (bmode == 1) { P = (1.0 - bfac) * P + bfac * A; }\n"
    "    else if (bmode == 2) { P = (1.0 - bfac) * P; }\n"
    "    vec3 b = sharp(behind, uv, texsize, dstsize);\n"
    "    vec3 d = P + (1.0 - A) * b;\n"
    "    if (hasz != 0) {\n"
    "        ivec2 c = clamp(ip, ivec2(0), sz - 1);\n"
    "        vec3 T = texelFetch(tex, c, 0).rgb;\n"
    "        vec3 X = texelFetch(zero, c, 0).rgb;\n"
    "        if (any(notEqual(T, X))) {\n"
    "            float w = clamp((T.g - X.g) / sent.g, 0.0, 1.0);\n"
    "            if (bmode == 1) { d = max(d - vec3(bfac), vec3(0.0)); }\n"
    "            d = min(vec3(1.0), sharp(zero, uv, texsize, dstsize) + w * d);\n"
    "        }\n"
    "    }\n"
    "    color = vec4(d, 1.0);\n"
    "}\n";

/*
 * The display capture at the 3D's resolution.  mode 0 blends two frames,
 * (eva A + evb B) / 16 a channel, as DISPCAPCNT does; mode 1 shows a frame
 * with the master brightness.  A is always a GPU frame (row 0 at the
 * bottom); B is one too unless bflip says it is an uploaded picture.
 */
static const char *k_fsc =
    "#version 330 core\n"
    "uniform sampler2D A;\n"
    "uniform sampler2D B;\n"
    "uniform float eva;\n"
    "uniform float evb;\n"
    "uniform int bflip;\n"
    "uniform int mode;\n"
    "uniform int bmode;\n"
    "uniform float bfac;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    vec2 q = vec2(uv.x, 1.0 - uv.y);\n"
    "    vec3 a = texture(A, q).rgb;\n"
    "    if (mode == 0) {\n"
    "        vec3 b = texture(B, bflip != 0 ? uv : q).rgb;\n"
    "        color = vec4(min(vec3(1.0), a * eva + b * evb), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    if (bmode == 1) { a = a + (1.0 - a) * bfac; }\n"
    "    else if (bmode == 2) { a = a * (1.0 - bfac); }\n"
    "    color = vec4(a, 1.0);\n"
    "}\n";

/*
 * The run-status panel: the port's own text picture, drawn beside the two
 * screens (engine/platform/mod_panel_draw.h).  It is the presenter's third
 * image: its own texture, its own quad and its own sampler, because it is
 * the port's picture and not the game's -- the screens' shader knows about
 * the 3D layer and the capture, and the panel has neither.  Its picture is
 * opaque, so the sampler gives its colour and the panel is drawn over the
 * clear, like the screens.
 */
static const char *k_fsp =
    "#version 330 core\n"
    "uniform sampler2D ptex;\n"     /* the panel's picture */
    "uniform vec2 texsize;\n"
    "uniform vec2 dstsize;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    SHARP_FN
    "void main() {\n"
    "    color = vec4(sharp(ptex, uv, texsize, dstsize), 1.0);\n"
    "}\n";

/*
 * The panel's state in the presenter: its texture, its program and the
 * uniforms that program takes.  It is here rather than in plat_gl_int.h
 * (the presenter's private header) because the process has one presenter
 * -- one GL context -- so one set of panel state is one image.
 */
static struct {
    GLuint tex;                    /* the panel's picture */
    int w, h;                      /* its size */
    GLuint prog;                   /* the panel's program */
    GLint u_rect, u_tex, u_texsize, u_dstsize;
} g_panel;

/*
 * The one-screen layout's pictures (engine/ui/ui.h).  Three programs, all
 * drawn with the same full-quad vertex shader as everything else here.
 *
 * k_fsw: the world.  A DS screen whose 3D the GPU drew at the WINDOW's size
 * (the projection widened to the window's shape, g3d_hw_set_view_scale).
 * It is the k_fs3 composition with two changes.  The 3D frame is sampled at
 * the window pixel, one to one, never resampled; the DS-resolution images
 * (`tex`, `behind`, `zero`) are sampled through the DS screen's rectangle in
 * the window (`dsr`: x, y, w, h in window pixels, y down), which is where
 * the 2D layers belong when the view is widened around its centre.  Outside
 * that rectangle only the 3D shows (over black where it is transparent), so
 * the sides of a widened view carry the world and no stretched 2D.  hide2d
 * treats the whole window like the outside.
 *
 * k_fsb: a separable Gaussian-ish blur (13 taps along `dir`, weights
 * exp(-i^2 / 18)) times `tint`, for the world behind a modal.  Run twice,
 * horizontal into a texture, then vertical onto the window with the dark
 * tint.
 *
 * k_fsu: the interface canvas, straight RGBA, sampled nearest and blended
 * over what is there.
 */
static const char *k_fsw =
    "#version 330 core\n"
    "uniform sampler2D tex;\n"
    "uniform sampler2D behind;\n"
    "uniform sampler2D g3d;\n"
    "uniform sampler2D zero;\n"
    "uniform vec2 texsize;\n"
    "uniform vec4 dsr;\n"
    "uniform vec2 win;\n"
    "uniform int bmode;\n"
    "uniform int dil;\n"
    "uniform int hasz;\n"
    "uniform int hide2d;\n"
    "uniform int crop;\n"
    "uniform vec3 bd;\n"
    "uniform float bfac;\n"
    "uniform vec3 sent;\n"
    /* under: beyond the DS screen the kept picture of the field (held, its
     * rows bottom-up from the viewport's vpy), not the backdrop colour */
    "uniform sampler2D held;\n"
    "uniform int under;\n"
    "uniform float vpy;\n"
    "uniform float vpx;\n"
    /* wide: the screen's text BGs continue past its left and right edges
     * (a move's effect background); side: the screen 256 pixels further
     * right (DS columns 256 to 511) */
    "uniform sampler2D side;\n"
    "uniform int wide;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    SHARP_FN
    /* the DS screen's 2D at x, y of its rectangle (0 to 1), without the 3D */
    "vec3 shown(float x, float y) {\n"
    "    ivec2 s = textureSize(behind, 0);\n"
    "    return texelFetch(behind, clamp(ivec2(floor(vec2(x, y) * vec2(s))), ivec2(0), s - 1), 0).rgb;\n"
    "}\n"
    /* the ground beside the DS screen (crop 2): the row's pattern goes on, the game's checks of 16 dots or the same
     * drawn at 256 to 300, when that side's edge shows it twice (one colour does too); else as the other edge shows
     * it; else the edge's own colour */
    "vec3 beside(float x, float y) {\n"
    "    for (int k = 0; k < 4; k++) {\n"
    "        float p = (k & 1) == 0 ? 16.0 / 256.0 : 16.0 / 300.0;\n"
    "        bool right = (x >= 1.0) == (k < 2);\n"
    "        bool same = true;\n"
    "        for (int i = 0; i < 5; i++) {\n"
    "            float t = (0.5 + 2.5 * float(i)) / 256.0;\n"
    "            float a = right ? 1.0 - t : t, b = right ? a - p : a + p;\n"
    "            if (any(greaterThan(abs(shown(a, y) - shown(b, y)), vec3(0.008)))) { same = false; }\n"
    "        }\n"
    "        float at = right ? x - 1.0 : x;\n"
    "        at -= p * floor(at / p);\n"
    "        if (same) { return shown(right ? 1.0 - p + at : at, y); }\n"
    "    }\n"
    "    return shown(x < 0.0 ? 0.5 / dsr.z : 1.0 - 0.5 / dsr.z, y);\n"
    "}\n"
    "void main() {\n"
    /* the place in the world's own pixels: gl_FragCoord counts from the
     * window's bottom left, the world's viewport starts vpx columns in and
     * vpy rows up (#50: with vpy not 0 the whole world was drawn that many
     * rows too low) */
    "    vec2 fc = gl_FragCoord.xy - vec2(vpx, vpy);\n"
    "    vec2 f = vec2(fc.x, win.y - fc.y);\n"
    "    vec2 duv = (f - dsr.xy) / dsr.zw;\n"
    /* a cropped world's 3D was rendered at the DS rectangle's size (crop 1), 3: there is none */
    "    vec4 g = crop == 3 ? vec4(0.0) : texture(g3d, crop == 1 ? vec2(duv.x, 1.0 - duv.y) : fc / win);\n"
    "    vec3 P = g.rgb;\n"
    "    float A = g.a;\n"
    "    if (bmode == 1) { P = (1.0 - bfac) * P + bfac * A; }\n"
    "    else if (bmode == 2) { P = (1.0 - bfac) * P; }\n"
    "    bool inside = hide2d == 0 && duv.x >= 0.0 && duv.y >= 0.0 && duv.x < 1.0 && duv.y < 1.0;\n"
    "    bool rows = duv.y >= 0.0 && duv.y < 1.0;\n"
    /* One exit: `res` with `done`, no return in the middle.  On the Switch
     * (Mesa's OpenGL, seen in an emulator) the code after a return went on,
     * and the world's sides got the backdrop colour added to the 3D. */
    "    vec4 res = vec4(0.0, 0.0, 0.0, 1.0);\n"
    /* A scene drawn for the DS's own frame: nothing outside its rectangle. */
    "    bool done = crop != 0 && (duv.x < 0.0 || duv.y < 0.0 || duv.x >= 1.0 || duv.y >= 1.0);\n"
    /* crop 2 and 3: its ground goes on to the sides, under the 3D that is there */
    "    if (done && crop > 1 && hide2d == 0 && rows) {\n"
    "        res = vec4(P + (1.0 - A) * beside(duv.x, duv.y), 1.0);\n"
    "    }\n"
    /* A move's effect background (BG3 with the move's picture, the other
     * 2D layers left out) continues past the DS screen's left and right
     * edges as the hardware wraps its map: BG3's map is 512 pixels wide
     * (the battle's BG3 template, screen size 512 x 512), so DS column x
     * shows what column x & 511 shows.  `behind` (the screen with the 3D
     * off) holds columns 0 to 255, `side` 256 to 511.  The 3D goes over it
     * as inside. */
    "    if (!done && !inside && wide != 0 && hide2d == 0 && rows) {\n"
    "        ivec2 bs = textureSize(behind, 0);\n"
    "        int cx = int(floor(duv.x * 256.0)) & 511;\n"
    "        int cy = clamp(int(floor(duv.y * 192.0)), 0, 191);\n"
    "        vec3 B = cx < 256 ? texelFetch(behind, ivec2(cx * bs.x / 256, cy * bs.y / 192), 0).rgb\n"
    "                          : texelFetch(side, ivec2(cx - 256, cy), 0).rgb;\n"
    "        res = vec4(P + (1.0 - A) * B, 1.0);\n"
    "        done = true;\n"
    "    }\n"
    /* Outside the DS rectangle the world shows its 3D, except where the
     * game covers the edge of its screen with black 2D (a wipe, a fade to
     * black that the game draws with a layer, not the brightness): that
     * black reaches out to the window's edge on the same row, so the
     * transition covers the whole window and nothing is stretched. */
    "    if (!done && !inside && hide2d == 0 && rows) {\n"
    "        ivec2 sz0 = ivec2(texsize);\n"
    "        ivec2 e = ivec2(duv.x < 0.0 ? 0 : sz0.x - 1, clamp(int(floor(duv.y * texsize.y)), 0, sz0.y - 1));\n"
    "        vec3 T = texelFetch(tex, e, 0).rgb;\n"
    /* a layer of one colour across the whole row (a fade the game draws
     * with a BG, white or any colour): the same at both edges and the
     * middle; a panel at the edge is not stretched out */
    "        ivec2 eo = ivec2(sz0.x - 1 - e.x, e.y), ec = ivec2(sz0.x / 2, e.y);\n"
    "        bool rowflat = all(equal(T, texelFetch(tex, eo, 0).rgb)) && all(equal(T, texelFetch(tex, ec, 0).rgb));\n"
    "        if (all(equal(T, texelFetch(behind, e, 0).rgb)) && (max(T.r, max(T.g, T.b)) < 0.03 || rowflat)) {\n"
    "            res = vec4(T, 1.0);\n"
    "            done = true;\n"
    "        }\n"
    /* the same layer (black, or one colour across the row) half blended
     * over the 3D (a fade the game makes with alpha blending): the edge
     * pixel blend, worked out from
     * the screen with a black 3D layer as inside, applied to the world on
     * the rest of the row */
    "        if (!done && hasz != 0) {\n"
    "            vec3 X = texelFetch(zero, e, 0).rgb;\n"
    "            bool xflat = all(equal(X, texelFetch(zero, eo, 0).rgb)) && all(equal(X, texelFetch(zero, ec, 0).rgb));\n"
    "            if (any(notEqual(T, X)) && (max(X.r, max(X.g, X.b)) < 0.03 || xflat)) {\n"
    "                float w = clamp((T.g - X.g) / sent.g, 0.0, 1.0);\n"
    "                res = vec4(X + w * (bmode == 1 ? P - vec3(bfac * A) : P), 1.0);\n"
    "                done = true;\n"
    "            }\n"
    "        }\n"
    "    }\n"
    /* outside: the 3D over the DS screen's own backdrop colour, under the
     * master brightness as the DS screen is (`bd` has it), so a scene with
     * little 3D, or a fade to white, fills the window like the DS
     * rectangle and does not leave it a square */
    "    if (!done) {\n"
    "        vec3 B_held = vec3(0.0);\n"
    "        if (under != 0) {\n"
    "            B_held = texture(held, fc / win).rgb * (under == 2 ? 1.0 : 0.5);\n"
    "            if (bmode == 1) B_held = (1.0 - bfac) * B_held + bfac;\n"
    "            else if (bmode == 2) B_held = (1.0 - bfac) * B_held;\n"
    "        }\n"
    "        if (!inside) {\n"
    "            vec3 B = (under != 0) ? B_held : bd;\n"
    "            res = vec4(P + (1.0 - A) * B, 1.0);\n"
    "        } else {\n"
    "            ivec2 sz = ivec2(texsize);\n"
    "            ivec2 ip = ivec2(floor(duv * texsize));\n"
    "            vec2 dstsize = dsr.zw;\n"
    "            bool m = false;\n"
    "            int rad = (dil != 0) ? 1 : 0;\n"
    "            for (int dy = -rad; dy <= rad; dy++) {\n"
    "                for (int dx = -rad; dx <= rad; dx++) {\n"
    "                    ivec2 q = clamp(ip + ivec2(dx, dy), ivec2(0), sz - 1);\n"
    "                    if (any(notEqual(texelFetch(tex, q, 0).rgb, texelFetch(behind, q, 0).rgb))) { m = true; }\n"
    "                }\n"
    "            }\n"
    "            if (!m) {\n"
    "                res = vec4(under != 0 ? B_held : sharp(tex, duv, texsize, dstsize), 1.0);\n"
    "            } else {\n"
    "                vec3 b = (under != 0) ? B_held : sharp(behind, duv, texsize, dstsize);\n"
    "                vec3 d = P + (1.0 - A) * b;\n"
    "                if (hasz != 0) {\n"
    "                    ivec2 c = clamp(ip, ivec2(0), sz - 1);\n"
    "                    vec3 T = texelFetch(tex, c, 0).rgb;\n"
    "                    vec3 X = texelFetch(zero, c, 0).rgb;\n"
    "                    if (any(notEqual(T, X))) {\n"
    "                        float w = clamp((T.g - X.g) / sent.g, 0.0, 1.0);\n"
    "                        if (bmode == 1) { d = max(d - vec3(bfac), vec3(0.0)); }\n"
    "                        d = min(vec3(1.0), sharp(zero, duv, texsize, dstsize) + w * d);\n"
    "                    }\n"
    "                }\n"
    "                res = vec4(d, 1.0);\n"
    "            }\n"
    "        }\n"
    "    }\n"
    "    color = res;\n"
    "}\n";

static const char *k_fsb =
    "#version 330 core\n"
    "uniform sampler2D src;\n"
    "uniform vec2 win;\n"
    "uniform vec2 dir;\n"            /* one tap's step, in pixels */
    "uniform float tint;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    vec2 q = gl_FragCoord.xy / win;\n"
    "    vec3 sum = vec3(0.0);\n"
    "    float wsum = 0.0;\n"
    "    for (int i = -6; i <= 6; i++) {\n"
    "        float w = exp(-float(i * i) / 18.0);\n"
    "        sum += w * texture(src, q + dir * float(i) / win).rgb;\n"
    "        wsum += w;\n"
    "    }\n"
    "    color = vec4(tint * sum / wsum, 1.0);\n"
    "}\n";

static const char *k_fsu =
    "#version 330 core\n"
    "uniform sampler2D ctex;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    color = texture(ctex, uv);\n"
    "}\n";

/*
 * The one-screen layout's state in the presenter, like g_panel: the process
 * has one presenter.  `on` is the layout; `world` says the view is a world
 * (else the fallback draws the two screens as the other layouts do).
 */
static struct {
    int on, world, screen, hide2d, crop, blur, no_fade, hold, keep, spare, dark, mix;
    int under;                     /* beyond the DS screen: the kept picture */
    SDL_Rect ds;                   /* the DS screen's rectangle in the window */
    GLuint progw, progb, progu;
    GLint w_tex, w_behind, w_g3d, w_zero, w_texsize, w_dsr, w_win, w_bmode,
          w_dil, w_hasz, w_hide2d, w_crop, w_bfac, w_sent, w_rect, w_bd, w_held, w_under, w_vpy, w_vpx,
          w_side, w_wide;
    float bd[3];                   /* the backdrop colour beyond the DS screen */
    float fill[2];                 /* around a DS rectangle, by screen (eidos_gl_set_screen_fill) */
    GLint b_src, b_win, b_dir, b_tint, b_rect;
    GLint u_ctex, u_rect;
    GLuint ctex[2];                /* the canvas, and the layer over it (plat_gpu.h one_canvas) */
    int cw[2], ch[2];              /* their sizes, 0: none uploaded */
    SDL_Rect crect[2];             /* where each goes in the window, w 0: none */
    GLuint fbo, btex[2];           /* the blur targets */
    int bw, bh;
    /* The last live world, kept for the modals: an app (the Bag, the
     * Pokedex) closes the field, so the world behind its blur would be
     * empty; the blur takes the picture from before the app opened. */
    GLuint frozen;
    int fw, fh, frozen_ok;
    /* Window pixels at the bottom the world leaves free (a phone's hint
     * bar, taller than the system's home indicator): the world is drawn
     * above them, at the window's width and the rest of its height. */
    int bottom;
    /* The world in a box of the window (eidos_gl_one_box; window pixels,
     * y down): ds is then from the box's top-left corner. */
    int has_box;
    SDL_Rect box;
    int n_inset;
    SDL_Rect inset[EIDOS_GL_INSETS], inset_src[EIDOS_GL_INSETS];
} g_one;

/* The world's viewport in the window: g_vp_x from the left and g_vp_y up
 * from the bottom while the world is drawn (0 into an off-screen target). */
static int g_vp_x, g_vp_y;

#if defined(__vita__)
/*
 * The Vita: vitaGL takes OpenGL ES 2.0's GLSL (attribute, varying,
 * texture2D, gl_FragColor) and turns it into Cg for the console's compiler.
 * The presenter's shaders are GLSL 3.30, so each is rewritten first:
 *
 *   vertex     "in" is an attribute, "out" a varying; the quad corner the
 *              others work out from gl_VertexID is an attribute here
 *              (vgl_corner, location 0, eidos_gl_quad_vao)
 *   fragment   "in" is a varying, the one "out vec4 NAME" is gl_FragColor;
 *              texelFetch reads the texel's centre through the shader's
 *              `texsize` uniform (every image fetched is that size, and
 *              the presenter's textures are linear, so the centre is the
 *              texel exactly); clamp has integer forms
 *
 * Cg compares vectors a component at a time, so the shaders compare with
 * all(equal()) and any(notEqual()), which mean the same in GLSL 3.30.
 * A shader beyond this (the GPU 2D and 3D paths: integer textures) is not
 * compiled here at all.
 */
static void vs_put(char **o, size_t *n, size_t *cap, const char *s, size_t len)
{
    if (*n + len + 1 > *cap) {
        size_t c = (*cap + len + 1) * 2;
        char *p = (char *)realloc(*o, c);

        if (p == NULL) {
            return;
        }
        *o = p;
        *cap = c;
    }
    memcpy(*o + *n, s, len);
    *n += len;
    (*o)[*n] = 0;
}

static int vs_ident(char c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || c == '_';
}

static char *vita_glsl(GLenum type, const char *src)
{
    static const char k_corner[] =
        "vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1))";
    static const char k_frag_head[] =
        "#define texelFetch(vgl_s, vgl_p, vgl_l) texture2D(vgl_s, (vec2(vgl_p) + 0.5) / texsize)\n"
        "#define clamp vgl_clamp\n"
        "float vgl_clamp(float x, float a, float b) { return min(max(x, a), b); }\n"
        "vec2 vgl_clamp(vec2 x, vec2 a, vec2 b) { return min(max(x, a), b); }\n"
        "vec2 vgl_clamp(vec2 x, float a, float b) { return min(max(x, vec2(a, a)), vec2(b, b)); }\n"
        "vec3 vgl_clamp(vec3 x, vec3 a, vec3 b) { return min(max(x, a), b); }\n"
        "int vgl_clamp(int x, int a, int b) { return x < a ? a : x > b ? b : x; }\n"
        "ivec2 vgl_clamp(ivec2 x, ivec2 a, ivec2 b) {\n"
        "    return ivec2(vgl_clamp(x.x, a.x, b.x), vgl_clamp(x.y, a.y, b.y)); }\n";
    const int vert = type == GL_VERTEX_SHADER;
    char *o = NULL;
    size_t n = 0, cap = 0;
    const char *p = src;
    const char *nl;

    /* the first line, "#version ...", stays first; vitaGL drops it */
    nl = strchr(p, '\n');
    if (nl == NULL) {
        return NULL;
    }
    vs_put(&o, &n, &cap, p, (size_t)(nl + 1 - p));
    p = nl + 1;
    vs_put(&o, &n, &cap, vert ? "attribute vec2 vgl_corner;\n" : k_frag_head,
           vert ? strlen("attribute vec2 vgl_corner;\n") : sizeof(k_frag_head) - 1);
    while (*p != 0) {
        int line_start = p == src || p[-1] == '\n';

        if (line_start && strncmp(p, "in ", 3) == 0) {
            vs_put(&o, &n, &cap, vert ? "attribute " : "varying ", vert ? 10 : 8);
            p += 3;
        } else if (line_start && strncmp(p, "out vec4 ", 9) == 0 && !vert) {
            const char *e = strchr(p + 9, ';');
            char def[96];
            int len;

            if (e == NULL || e - (p + 9) > 48) {
                free(o);
                return NULL;
            }
            len = snprintf(def, sizeof def, "#define %.*s gl_FragColor", (int)(e - (p + 9)), p + 9);
            vs_put(&o, &n, &cap, def, (size_t)len);
            p = e + 1;
        } else if (line_start && strncmp(p, "out ", 4) == 0) {
            vs_put(&o, &n, &cap, "varying ", 8);
            p += 4;
        } else if (strncmp(p, k_corner, sizeof(k_corner) - 1) == 0) {
            vs_put(&o, &n, &cap, "vgl_corner", 10);
            p += sizeof(k_corner) - 1;
        } else if (strncmp(p, "texture(", 8) == 0 && (p == src || !vs_ident(p[-1]))) {
            vs_put(&o, &n, &cap, "texture2D(", 10);
            p += 8;
        } else {
            vs_put(&o, &n, &cap, p, 1);
            p++;
        }
    }
    return o;
}
#endif

static GLuint compile(EidosGl *g, GLenum type, const char *src)
{
    GLuint s = g->glCreateShader(type);
    GLint ok = 0;
#if defined(__vita__)
    char *conv = vita_glsl(type, src);

    if (conv == NULL) {
        g->glDeleteShader(s);
        return 0;
    }
    src = conv;
#endif

    g->glShaderSource(s, 1, &src, NULL);
#if defined(__vita__)
    free(conv);
#endif
    g->glCompileShader(s);
    g->glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[512];

        g->glGetShaderInfoLog(s, sizeof(log), NULL, log);
        fprintf(stderr, "eidos: GL shader: %s\n", log);
        g->glDeleteShader(s);
        return 0;
    }
    return s;
}

GLuint eidos_gl_compile_program(EidosGl *g, const char *vsrc, const char *fsrc)
{
    GLuint vs = compile(g, GL_VERTEX_SHADER, vsrc);
    GLuint fs = compile(g, GL_FRAGMENT_SHADER, fsrc);
    GLuint prog;
    GLint ok = 0;

    if (vs == 0 || fs == 0) {
        return 0;
    }
    prog = g->glCreateProgram();
    g->glAttachShader(prog, vs);
    g->glAttachShader(prog, fs);
#if defined(__vita__)
    glBindAttribLocation(prog, 0, "vgl_corner");
#endif
    g->glLinkProgram(prog);
    g->glDeleteShader(vs);
    g->glDeleteShader(fs);
    g->glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[512];

        g->glGetProgramInfoLog(prog, sizeof(log), NULL, log);
        fprintf(stderr, "eidos: GL link: %s\n", log);
        g->glDeleteProgram(prog);
        return 0;
    }
    return prog;
}

#if defined(__vita__)
/* A program whose two sources are OpenGL ES 2.0's GLSL as written (the 3D
 * renderer's, plat_gl3d_es2.h): compiled as they are, the vertex attributes
 * bound to locations 0, 1, ... in the order of `attribs`. */
GLuint eidos_gl_compile_es2(EidosGl *g, const char *vsrc, const char *fsrc, const char *const *attribs,
                            unsigned n_attribs)
{
    const char *srcs[2];
    GLuint sh[2], prog;
    GLint ok = 0;
    char log[512];
    unsigned i;

    srcs[0] = vsrc;
    srcs[1] = fsrc;
    for (i = 0; i < 2u; i++) {
        sh[i] = g->glCreateShader(i == 0 ? GL_VERTEX_SHADER : GL_FRAGMENT_SHADER);
        g->glShaderSource(sh[i], 1, &srcs[i], NULL);
        g->glCompileShader(sh[i]);
        g->glGetShaderiv(sh[i], GL_COMPILE_STATUS, &ok);
        if (!ok) {
            log[0] = 0;
            g->glGetShaderInfoLog(sh[i], sizeof(log), NULL, log);
            fprintf(stderr, "eidos: GL shader (ES 2, %s): %s\n", i == 0 ? "vertex" : "fragment", log);
            return 0;
        }
    }
    prog = g->glCreateProgram();
    g->glAttachShader(prog, sh[0]);
    g->glAttachShader(prog, sh[1]);
    for (i = 0; i < n_attribs; i++) {
        glBindAttribLocation(prog, i, attribs[i]);
    }
    g->glLinkProgram(prog);
    g->glDeleteShader(sh[0]);
    g->glDeleteShader(sh[1]);
    g->glGetProgramiv(prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        log[0] = 0;
        g->glGetProgramInfoLog(prog, sizeof(log), NULL, log);
        fprintf(stderr, "eidos: GL link (ES 2): %s\n", log);
        g->glDeleteProgram(prog);
        return 0;
    }
    return prog;
}
#endif

/*
 * Debugging aid: EIDOS_GL_DUMP=path.bmp:N writes (path:N-M: each one from N to M, as path.N.bmp; path:N,M,...: each
 * of those, in rising order, as path.N.bmp) the window's pixels (what the GPU actually drew, before the swap) at the
 * Nth presented frame.
 */
static void gl_debug_dump(int w, int h)
{
    static int frame;
    static const char *spec;
    static int init;
    static char path[512];
    static int at, last;
    static int done;
    static const char *list;    /* "path:N,M,...": the numbers */
    char name[600];

    if (!init) {
        const char *colon;

        init = 1;
        spec = getenv("EIDOS_GL_DUMP");
        if (spec != NULL && (colon = strrchr(spec, ':')) != NULL &&
            (size_t)(colon - spec) < sizeof(path)) {
            const char *dash;

            memcpy(path, spec, (size_t)(colon - spec));
            path[colon - spec] = 0;
            at = atoi(colon + 1);
            /* "path:N-M": every presented frame from N to M, as path.N.bmp */
            dash = strchr(colon + 1, '-');
            last = dash != NULL ? atoi(dash + 1) : 0;
            /* "path:N,M,...": each of those presented frames, as path.N.bmp */
            if (strchr(colon + 1, ',') != NULL) {
                const char *p = colon + 1;

                list = colon + 1;
                for (last = 0; *p != '\0'; p++) {
                    if ((p == list || p[-1] == ',') && atoi(p) > last) {
                        last = atoi(p);
                    }
                }
            }
        } else {
            spec = NULL;
        }
    }
    if (spec == NULL || ++frame < at || done) {
        return;
    }
    if (last == 0 || frame >= last) {
        done = 1;
    }
    if (list != NULL) {
        const char *p = list;
        int listed = 0;

        for (; *p != '\0'; p++) {
            listed |= (p == list || p[-1] == ',') && atoi(p) == frame;
        }
        if (!listed) {
            return;
        }
    }
    if (last != 0) {
        snprintf(name, sizeof name, "%s.%d.bmp", path, frame);
    } else {
        snprintf(name, sizeof name, "%s", path);
    }
    {
        size_t row = ((size_t)w * 3u + 3u) & ~(size_t)3u;
        unsigned char *px = (unsigned char *)malloc(row * (size_t)h);
        unsigned char *rgb = (unsigned char *)malloc((size_t)w * (size_t)h * 4u);
        FILE *f;
        int x, y;

        if (px == NULL || rgb == NULL) {
            free(px);
            free(rgb);
            return;
        }
        glPixelStorei(GL_PACK_ALIGNMENT, 4);
        glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgb);
        for (y = 0; y < h; y++) {          /* GL rows run bottom-up: so does BMP */
            for (x = 0; x < w; x++) {
                px[(size_t)y * row + (size_t)x * 3u + 0] = rgb[((size_t)y * w + x) * 4u + 2];
                px[(size_t)y * row + (size_t)x * 3u + 1] = rgb[((size_t)y * w + x) * 4u + 1];
                px[(size_t)y * row + (size_t)x * 3u + 2] = rgb[((size_t)y * w + x) * 4u + 0];
            }
        }
        f = fopen(name, "wb");
        if (f != NULL) {
            unsigned char hd[54] = { 'B', 'M' };
            unsigned long sz = 54ul + (unsigned long)(row * (size_t)h);

            hd[2] = (unsigned char)sz; hd[3] = (unsigned char)(sz >> 8);
            hd[4] = (unsigned char)(sz >> 16); hd[5] = (unsigned char)(sz >> 24);
            hd[10] = 54; hd[14] = 40;
            hd[18] = (unsigned char)w; hd[19] = (unsigned char)(w >> 8);
            hd[20] = (unsigned char)(w >> 16);
            hd[22] = (unsigned char)h; hd[23] = (unsigned char)(h >> 8);
            hd[24] = (unsigned char)(h >> 16);
            hd[26] = 1; hd[28] = 24;
            fwrite(hd, 1, 54, f);
            fwrite(px, 1, row * (size_t)h, f);
            fclose(f);
        }
        free(px);
        free(rgb);
    }
}

/* (the one-screen interface's own presenter, plat_gl_view.c, presents too: its frames count and dump alike) */
void eidos_gl_dump_frame(int w, int h)
{
    gl_debug_dump(w, h);
}

EidosGl *eidos_gl_create(SDL_Window *window)
{
    EidosGl *g;
    int i;

#if !defined(__vita__)
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MAJOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_MINOR_VERSION, 3);
    SDL_GL_SetAttribute(SDL_GL_CONTEXT_PROFILE_MASK, SDL_GL_CONTEXT_PROFILE_CORE);
#endif
    g = (EidosGl *)calloc(1, sizeof(*g));
    if (g == NULL) {
        return NULL;
    }
    g->window = window;
    g->s3d = -1;
    g->s3d2 = -1;
    g->edge_mode = 0;           /* no outlines until the setting asks */
#if defined(__vita__)
    /* vitaGL owns the GPU (GXM) and the display itself: no SDL context.
     * It runs only with the console's shader compiler (libshacccg.suprx,
     * which the player extracts); engine/boot/ picks SDL's renderer
     * when that file is missing, so the call here is the only GXM owner.
     * Its pools are fixed (32 MiB of RAM, 100 of the 112 MiB of video memory,
     * 16 MiB physically contiguous): the presenter's textures and two
     * window-size targets need a few MiB, a battle's real map up to 80 MiB of
     * vertices.  The value vglInit* returns says the resolution fell back,
     * not that it failed. */
    VITA_STEP("vitaGL");
    (void)vglInitWithCustomSizes(0, 960, 544, 32 * 1024 * 1024, 100 * 1024 * 1024,
                                 16 * 1024 * 1024, 0, 0);
    VITA_STEP("vitaGL is up: functions and the first shader");
    g->ctx = (SDL_GLContext)(uintptr_t)1;    /* "made", for eidos_gl_destroy */
#else
    g->ctx = SDL_GL_CreateContext(window);
    if (g->ctx == NULL) {
        free(g);
        return NULL;
    }
#endif
#if defined(__wasm__)
#define GL_ENTRY(N) (&N)                     /* an import (plat_gl_int.h) */
#elif defined(__vita__)
#define GL_ENTRY(N) vglGetProcAddress(#N)
#else
#define GL_ENTRY(N) SDL_GL_GetProcAddress(#N)
#endif
#define X(T, N) \
    g->N = (T)GL_ENTRY(N); \
    if (g->N == NULL) { eidos_gl_destroy(g); return NULL; }
    GL_FUNCS(X)
#if defined(__vita__)
#undef X
#define X(T, N) g->N = (T)GL_ENTRY(N);   /* NULL: that path is off */
#endif
    GL_FUNCS_OPT(X)
#undef X
    g_made = g;
    /* The pacer is the timebase, never the display's refresh. */
    eidos_gl_set_vsync(g, 0);

    g->cap_screen = -1;
    g->prog = eidos_gl_compile_program(g, k_vs, k_fs);
    if (g->prog == 0) {
        eidos_gl_destroy(g);
        return NULL;
    }
    g->u_rect = g->glGetUniformLocation(g->prog, "rect");
    g->u_tex = g->glGetUniformLocation(g->prog, "tex");
    g->u_texsize = g->glGetUniformLocation(g->prog, "texsize");
    g->u_dstsize = g->glGetUniformLocation(g->prog, "dstsize");
    eidos_gl_quad_vao(g, &g->vao);
    glGenTextures(2, g->tex);
    for (i = 0; i < 2; i++) {
        glBindTexture(GL_TEXTURE_2D, g->tex[i]);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }
    glGenTextures(1, &g->behind_tex);
    glBindTexture(GL_TEXTURE_2D, g->behind_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenTextures(1, &g->zero_tex);
    glBindTexture(GL_TEXTURE_2D, g->zero_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 192, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    glGenTextures(1, &g->side_tex);
    glBindTexture(GL_TEXTURE_2D, g->side_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 256, 192, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
    if (glGetError() != GL_NO_ERROR) {
        eidos_gl_destroy(g);
        return NULL;
    }

    /* The 3D path is optional: a failure here leaves a working presenter. */
    /* (the Vita: its GPU 3D is plat_gl3d.c's OpenGL ES 2.0 form, with the
     * two programs of plat_gl_es2.h to show its frames.  On unless
     * EIDOS_VITA_GPU3D=0 (a line of ux0:data/eidos/env.txt): the CPU then
     * draws the 3D, and the one-screen layout shows the two DS screens) */
#if defined(__vita__)
    (void)k_fs3;
    (void)k_fsw;
    VITA_STEP("vitaGL: 3D shaders");
    g->prog3 = 0;
    if (getenv("EIDOS_VITA_GPU3D") == NULL || getenv("EIDOS_VITA_GPU3D")[0] != '0') {
        static const char *const k_corner[1] = { "vgl_corner" };

        g->prog3 = eidos_gl_compile_es2(g, k_vs_es2, k_fs3s_es2, k_corner, 1u);
    }
#else
    g->prog3 = eidos_gl_compile_program(g, k_vs, k_fs3);
#endif
    if (g->prog3 != 0) {
        g->u3_rect = g->glGetUniformLocation(g->prog3, "rect");
        g->u3_tex = g->glGetUniformLocation(g->prog3, "tex");
        g->u3_behind = g->glGetUniformLocation(g->prog3, "behind");
        g->u3_g3d = g->glGetUniformLocation(g->prog3, "g3d");
        g->u3_texsize = g->glGetUniformLocation(g->prog3, "texsize");
        g->u3_dstsize = g->glGetUniformLocation(g->prog3, "dstsize");
        g->u3_bmode = g->glGetUniformLocation(g->prog3, "bmode");
        g->u3_bfac = g->glGetUniformLocation(g->prog3, "bfac");
        g->u3_dil = g->glGetUniformLocation(g->prog3, "dil");
        g->u3_zero = g->glGetUniformLocation(g->prog3, "zero");
        g->u3_hasz = g->glGetUniformLocation(g->prog3, "hasz");
        g->u3_sent = g->glGetUniformLocation(g->prog3, "sent");
        /* (EIDOS_GL_NO3D: a test of that fallback, as EIDOS_GPU_NO3D for
         * the SDL GPU presenter) */
        if (getenv("EIDOS_GL_NO3D") != NULL || eidos_gl3d_init(g) != 0) {
            /* said out loud: a 3D renderer that turns itself off leaves
             * the one-screen layout on its two-screen fallback */
            g->have3d = 0;
            fprintf(stderr, "eidos: OpenGL 3D renderer off: its setup failed; "
                    "the one-screen world falls back to the DS screens\n");
        }
        g->progc = eidos_gl_compile_program(g, k_vs, k_fsc);
        if (g->progc != 0) {
            g->uc_rect = g->glGetUniformLocation(g->progc, "rect");
            g->uc_a = g->glGetUniformLocation(g->progc, "A");
            g->uc_b = g->glGetUniformLocation(g->progc, "B");
            g->uc_eva = g->glGetUniformLocation(g->progc, "eva");
            g->uc_evb = g->glGetUniformLocation(g->progc, "evb");
            g->uc_bflip = g->glGetUniformLocation(g->progc, "bflip");
            g->uc_mode = g->glGetUniformLocation(g->progc, "mode");
            g->uc_bmode = g->glGetUniformLocation(g->progc, "bmode");
            g->uc_bfac = g->glGetUniformLocation(g->progc, "bfac");
        }
    }

    /* The run-status panel's image: the third picture the presenter draws.
     * It is optional like the 3D path: a program that does not compile
     * leaves a working presenter, without the panel. */
    g_panel.prog = eidos_gl_compile_program(g, k_vs, k_fsp);
    if (g_panel.prog != 0) {
        g_panel.u_rect = g->glGetUniformLocation(g_panel.prog, "rect");
        g_panel.u_tex = g->glGetUniformLocation(g_panel.prog, "ptex");
        g_panel.u_texsize = g->glGetUniformLocation(g_panel.prog, "texsize");
        g_panel.u_dstsize = g->glGetUniformLocation(g_panel.prog, "dstsize");
        glGenTextures(1, &g_panel.tex);
        glBindTexture(GL_TEXTURE_2D, g_panel.tex);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    }

    /* The one-screen layout's programs: optional like the panel's. */
#if defined(__vita__)
    VITA_STEP("vitaGL: one-screen shaders (GPU 3D %s)", g->have3d ? "on" : "off");
    g_one.progw = 0;
    if (g->have3d) {
        static const char *const k_corner[1] = { "vgl_corner" };

        g_one.progw = eidos_gl_compile_es2(g, k_vs_es2, k_fsw_es2, k_corner, 1u);
    }
    if (g->have3d && g_one.progw == 0) {
        /* (the 3D renderer alone would leave the one-screen world with
         * nothing to draw it with: the CPU draws the 3D as before) */
        g->have3d = 0;
        fprintf(stderr, "eidos: OpenGL world program failed: the 3D renderer is off, "
                "the one-screen world falls back to the DS screens\n");
    }
#else
    g_one.progw = eidos_gl_compile_program(g, k_vs, k_fsw);
#endif
    if (g_one.progw != 0) {
        g_one.w_rect = g->glGetUniformLocation(g_one.progw, "rect");
        g_one.w_tex = g->glGetUniformLocation(g_one.progw, "tex");
        g_one.w_behind = g->glGetUniformLocation(g_one.progw, "behind");
        g_one.w_g3d = g->glGetUniformLocation(g_one.progw, "g3d");
        g_one.w_zero = g->glGetUniformLocation(g_one.progw, "zero");
        g_one.w_texsize = g->glGetUniformLocation(g_one.progw, "texsize");
        g_one.w_dsr = g->glGetUniformLocation(g_one.progw, "dsr");
        g_one.w_win = g->glGetUniformLocation(g_one.progw, "win");
        g_one.w_bmode = g->glGetUniformLocation(g_one.progw, "bmode");
        g_one.w_dil = g->glGetUniformLocation(g_one.progw, "dil");
        g_one.w_hasz = g->glGetUniformLocation(g_one.progw, "hasz");
        g_one.w_hide2d = g->glGetUniformLocation(g_one.progw, "hide2d");
        g_one.w_crop = g->glGetUniformLocation(g_one.progw, "crop");
        g_one.w_bd = g->glGetUniformLocation(g_one.progw, "bd");
        g_one.w_held = g->glGetUniformLocation(g_one.progw, "held");
        g_one.w_under = g->glGetUniformLocation(g_one.progw, "under");
        g_one.w_vpy = g->glGetUniformLocation(g_one.progw, "vpy");
        g_one.w_vpx = g->glGetUniformLocation(g_one.progw, "vpx");
        g_one.w_bfac = g->glGetUniformLocation(g_one.progw, "bfac");
        g_one.w_sent = g->glGetUniformLocation(g_one.progw, "sent");
        g_one.w_side = g->glGetUniformLocation(g_one.progw, "side");
        g_one.w_wide = g->glGetUniformLocation(g_one.progw, "wide");
    }
    g_one.progb = eidos_gl_compile_program(g, k_vs, k_fsb);
    if (g_one.progb != 0) {
        g_one.b_rect = g->glGetUniformLocation(g_one.progb, "rect");
        g_one.b_src = g->glGetUniformLocation(g_one.progb, "src");
        g_one.b_win = g->glGetUniformLocation(g_one.progb, "win");
        g_one.b_dir = g->glGetUniformLocation(g_one.progb, "dir");
        g_one.b_tint = g->glGetUniformLocation(g_one.progb, "tint");
    }
#if defined(__vita__)
    if (g_one.progw != 0) {
        vw_init(g);
    }
#endif
    g_one.progu = eidos_gl_compile_program(g, k_vs, k_fsu);
    if (g_one.progu != 0) {
        g_one.u_rect = g->glGetUniformLocation(g_one.progu, "rect");
        g_one.u_ctex = g->glGetUniformLocation(g_one.progu, "ctex");
        int i;

        glGenTextures(2, g_one.ctex);
        for (i = 0; i < 2; i++) {
            glBindTexture(GL_TEXTURE_2D, g_one.ctex[i]);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
    }
    return g;
}

void eidos_gl_destroy(EidosGl *g)
{
    size_t i;

    if (g == NULL) {
        return;
    }
    if (g->ctx != NULL) {
        eidos_gl_make_current(g);
        if (g->tex[0] != 0) {
            glDeleteTextures(2, g->tex);
        }
        if (g->zero_tex != 0) {
            glDeleteTextures(1, &g->zero_tex);
        }
        if (g->side_tex != 0) {
            glDeleteTextures(1, &g->side_tex);
        }
        if (g->behind_tex != 0) {
            glDeleteTextures(1, &g->behind_tex);
        }
        if (g_panel.tex != 0) {
            glDeleteTextures(1, &g_panel.tex);
        }
        if (g_panel.prog != 0 && g->glDeleteProgram != NULL) {
            g->glDeleteProgram(g_panel.prog);
        }
        g_panel.tex = 0;
        g_panel.prog = 0;

        if (g_one.ctex[0] != 0) {
            glDeleteTextures(2, g_one.ctex);
        }
        if (g_one.btex[0] != 0) {
            glDeleteTextures(2, g_one.btex);
        }
        if (g_one.fbo != 0 && g->glDeleteFramebuffers != NULL) {
            g->glDeleteFramebuffers(1, &g_one.fbo);
        }
        if (g->glDeleteProgram != NULL) {
            if (g_one.progw != 0) {
                g->glDeleteProgram(g_one.progw);
            }
            if (g_one.progb != 0) {
                g->glDeleteProgram(g_one.progb);
            }
            if (g_one.progu != 0) {
                g->glDeleteProgram(g_one.progu);
            }
        }
        memset(&g_one, 0, sizeof(g_one));
        g_panel.w = 0;
        g_panel.h = 0;
        if (g->have3d || g->p3d != 0) {
            eidos_gl3d_destroy(g);
        }
        if (g->vao != 0 && g->glDeleteVertexArrays != NULL) {
            g->glDeleteVertexArrays(1, &g->vao);
        }
        if (g->prog != 0 && g->glDeleteProgram != NULL) {
            g->glDeleteProgram(g->prog);
        }
        if (g->prog3 != 0 && g->glDeleteProgram != NULL) {
            g->glDeleteProgram(g->prog3);
        }
        if (g->quad_vbo != 0 && g->glDeleteBuffers != NULL) {
            g->glDeleteBuffers(1, &g->quad_vbo);
        }
#if !defined(__vita__)                  /* vitaGL stays up with the process */
        SDL_GL_DestroyContext(g->ctx);
#endif
    }
    for (i = 0; i < sizeof g->sent / sizeof g->sent[0]; i++) {
        free(g->sent[i].px);
    }
    if (g_made == g) {
        g_made = NULL;
    }
    free(g);
}

int eidos_gl_has3d(const EidosGl *g)
{
    return g != NULL && g->have3d;
}

/* `rgba` into the bound texture of w x h: only the rows that are not as they
 * were sent last (most pictures of a menu, a talk or the field's own screens
 * change a few, or none).  Whatever else writes such a texture clears its
 * sent[].ok.  EIDOS_GL_SEND_ALL=1: everything, always. */
static void send_picture(EidosGl *g, int which, const unsigned char *rgba, int w, int h, int sized)
{
    static int all = -1;
    struct EidosGlSent *s = &g->sent[which];
    const size_t row = (size_t)w * 4u, n = row * (size_t)h;
    size_t y0 = 0, y1 = (size_t)h;

    if (all < 0) {
        const char *e = getenv("EIDOS_GL_SEND_ALL");

        all = e != NULL && e[0] == '1';
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (s->size < n && !all) {
        unsigned char *px = (unsigned char *)realloc(s->px, n);

        s->ok = 0;
        if (px != NULL) {
            s->px = px;
            s->size = n;
        }
    }
    if (!sized) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    } else {
        if (s->ok && s->w == w && s->h == h) {
            while (y0 < y1 && memcmp(s->px + y0 * row, rgba + y0 * row, row) == 0) {
                y0++;
            }
            while (y1 > y0 && memcmp(s->px + (y1 - 1u) * row, rgba + (y1 - 1u) * row, row) == 0) {
                y1--;
            }
        }
        if (y0 == y1) {
            return;
        }
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, (GLint)y0, w, (GLsizei)(y1 - y0), GL_RGBA, GL_UNSIGNED_BYTE,
                        rgba + y0 * row);
    }
    if (s->size >= n && !all) {
        memcpy(s->px + y0 * row, rgba + y0 * row, (y1 - y0) * row);
        s->w = w;
        s->h = h;
        s->ok = 1;
    }
}

#if defined(__vita__)
/* The world's fast picture (vita_world below). */
static struct {
    GLuint prog, progq, progm, tex;
    GLint m_rect, m_src, m_mixes;
    GLint u_at, u_over, u_g3d, u_sc, u_bri;
    GLint q_rect, q_src, q_dir, q_tint;
    GLuint qfbo[2], qtex[2];
    uint32_t screen[2][256 * 192], behind[256 * 192];   /* copies of what was sent */
    int has_screen[2], has_behind;
    int dirty;
    unsigned pend;          /* what its texture has still to be sent: 1, 2 the screens, 4 behind (vita_2d_send) */
    int was_hide, was_dil, was_s;
    uint32_t was_bd;
} g_vw;
#endif

#if defined(__vita__)
/* A 2D screen (or the one with the 3D off) for copy `c`: 1 when it is kept in
 * the copy alone.  The world's fast picture is made from the copies, and in
 * the field they seldom change: sending each picture's took the drawing thread
 * some 6 ms.  Whatever draws the textures themselves sends them first. */
static int vita_2d_keep(uint32_t *c, int *has, int sized, unsigned bit, const unsigned char *rgba)
{
    if (*has && memcmp(c, rgba, sizeof g_vw.behind) == 0) {
        if (sized) {
            return 1;
        }
    } else {
        memcpy(c, rgba, sizeof g_vw.behind);
        *has = 1;
        g_vw.dirty = 1;
    }
    if (sized) {
        g_vw.pend |= bit;
        return 1;
    }
    g_vw.pend &= ~bit;
    return 0;
}

static void vita_2d_send(EidosGl *g)
{
    unsigned k;

    for (k = 0; k < 3u && g_vw.pend != 0; k++) {
        if ((g_vw.pend & (1u << k)) != 0) {
            g->glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, k < 2u ? g->tex[k] : g->behind_tex);
            glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE,
                            k < 2u ? g_vw.screen[k] : g_vw.behind);
            g_vw.pend &= ~(1u << k);
        }
    }
}
#endif

void eidos_gl_upload(EidosGl *g, int i, const unsigned char *rgba, int w,
                     int h)
{
    if (g == NULL || rgba == NULL || w <= 0 || h <= 0) {
        return;
    }
#if defined(__vita__)
    if (w != 256 || h != 192) {
        g_vw.has_screen[i & 1] = 0;
        g_vw.pend &= ~(1u << (i & 1));
        g_vw.dirty = 1;
    } else if (vita_2d_keep(g_vw.screen[i & 1], &g_vw.has_screen[i & 1], g->tw[i] == w && g->th[i] == h,
                            1u << (i & 1), rgba)) {
        return;
    }
#endif
    glBindTexture(GL_TEXTURE_2D, g->tex[i]);
    send_picture(g, i, rgba, w, h, g->tw[i] == w && g->th[i] == h);
    g->tw[i] = w;
    g->th[i] = h;
}

/*
 * The run-status panel's picture: w x h RGBA bytes, R, G, B, A -- the byte
 * order the panel's own drawing writes (engine/platform/mod_panel_draw.h).
 * The picture is uploaded when it changes and not once per frame: the
 * platform layer asks for it only when the model's generation has moved.
 */
void eidos_gl_upload_panel(EidosGl *g, const unsigned char *rgba, int w,
                            int h)
{
    if (g == NULL || rgba == NULL || w <= 0 || h <= 0 || g_panel.tex == 0) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, g_panel.tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (g_panel.w != w || g_panel.h != h) {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                     GL_UNSIGNED_BYTE, rgba);
        g_panel.w = w;
        g_panel.h = h;
    } else {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA,
                        GL_UNSIGNED_BYTE, rgba);
    }
}

/* The sentinel colour in the shader matches engine/boot/'s
 * boot_sentinel: the opaque 3D layer the 2D screen is composed with. */
void eidos_gl_set_3d_zero(EidosGl *g, const unsigned char *zero, int w, int h)
{
    if (g == NULL) {
        return;
    }
    g->has_zero = 0;
    if (zero == NULL || g->zero_tex == 0 || w != 256 || h != 192) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, g->zero_tex);
    send_picture(g, 3, zero, w, h, 1);
    g->has_zero = 1;
}

void eidos_gl_set_3d_side(EidosGl *g, const unsigned char *side, int w, int h)
{
    if (g == NULL) {
        return;
    }
    g->has_side = 0;
    if (side == NULL || g->side_tex == 0 || w != 256 || h != 192) {
        return;
    }
    glBindTexture(GL_TEXTURE_2D, g->side_tex);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, side);
    g->has_side = 1;
}

void eidos_gl_set_3d(EidosGl *g, int screen, const unsigned char *behind,
                     int w, int h, int bmode, float bfac, int dilate)
{
    if (g == NULL) {
        return;
    }
    g->s3d2 = -1;
    g->s3d_from2d = 0;
    if (screen < 0 || behind == NULL || w <= 0 || h <= 0) {
        g->s3d = -1;
        return;
    }
#if defined(__vita__)
    g->s3d = screen;
    g->bmode = bmode;
    g->bfac = bfac;
    g->dilate = dilate;
    if (w != 256 || h != 192) {
        g_vw.has_behind = 0;
        g_vw.pend &= ~4u;
        g_vw.dirty = 1;
    } else if (vita_2d_keep(g_vw.behind, &g_vw.has_behind, g->behind_w == w && g->behind_h == h, 4u, behind)) {
        return;
    }
#endif
    glBindTexture(GL_TEXTURE_2D, g->behind_tex);
    send_picture(g, 2, behind, w, h, g->behind_w == w && g->behind_h == h);
    g->behind_w = w;
    g->behind_h = h;
    g->s3d = screen;
    g->bmode = bmode;
    g->bfac = bfac;
    g->dilate = dilate;
}

void eidos_gl_set_3d_from2d(EidosGl *g, int screen, int bmode, float bfac, int only)
{
    if (g == NULL) {
        return;
    }
    g->s3d2 = -1;
    g->s3d = screen;
    g->s3d_from2d = only ? 2 : 1;
    g->has_zero = 0;
    g->bmode = bmode;
    g->bfac = bfac;
    g->dilate = 0;
}

void eidos_gl_set_3d2d(EidosGl *g, int screen)
{
    if (g != NULL) {
        g->s3d_from2d = 0;
        g->s3d = -1;
        g->s3d2 = screen == 0 || screen == 1 ? screen : -1;
    }
}

void eidos_gl_set_world_backdrop(EidosGl *g, unsigned rgb)
{
    (void)g;
    g_one.bd[0] = (float)((rgb >> 16) & 255u) / 255.f;
    g_one.bd[1] = (float)((rgb >> 8) & 255u) / 255.f;
    g_one.bd[2] = (float)(rgb & 255u) / 255.f;
}

void eidos_gl_set_screen_fill(EidosGl *g, int screen, unsigned level)
{
    (void)g;
    if (screen == 0 || screen == 1) {
        g_one.fill[screen] = (float)(level > 255u ? 255u : level) / 255.f;
    }
}

void eidos_gl_set_3d2d_shown(EidosGl *g, int w, int h)
{
    if (g != NULL) {
        g->s3d2_w = w > 0 ? w : 0;
        g->s3d2_h = h > 0 ? h : 0;
    }
}

static void cap_tex_setup(GLuint t, int w, int h, const unsigned char *px)
{
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, px);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
}

/*
 * One frame of the display capture, kept at the 3D's resolution.  The game
 * captures the main screen into a VRAM bank every frame and shows that bank
 * (a feedback blend: the title's motion trail); the DS-size capture still
 * runs on the CPU for the game's memory, and this is the same thing on the
 * GPU for the picture.  `a2d` is the graphics screen with the sentinel 3D
 * layer and `behind` the same with the 3D off (both 256 x 192 RGBA);
 * `snap` the 3D frame; blend != 0 mixes it with what was captured before,
 * eva and evb in sixteenths.  `b1x`, when not NULL, replaces the earlier
 * capture (the bank's content, 256 x 192 RGBA): the first frame, or after
 * the game wrote the bank itself.
 */
/* EIDOS_DEBUG_CAP: where eidos_gl_capture stops and which GL error is
 * pending at each step, for the first 40 frames that capture.  A diagnosis
 * aid for drivers that refuse what others accept (macOS). */
static int cap_dbg_left = -1;

static void cap_dbg(const char *step)
{
    GLenum e;

    if (cap_dbg_left < 0) {
        cap_dbg_left = getenv("EIDOS_DEBUG_CAP") != NULL ? 40 : 0;
    }
    if (cap_dbg_left == 0) {
        return;
    }
    e = glGetError();
    fprintf(stderr, "cap %s: GL error %04X\n", step, (unsigned)e);
}

int eidos_gl_capture(EidosGl *g, const unsigned char *a2d,
                     const unsigned char *behind,
                     const struct G3dSnapshot *snap, int scale, int blend,
                     int eva, int evb, const unsigned char *b1x)
{
    int w = 256 * scale, h = 192 * scale, next, i, r3;

    if (g == NULL || !g->have3d || g->progc == 0 || g->prog3 == 0
        || a2d == NULL || behind == NULL || snap == NULL || scale < 1) {
        cap_dbg("refused (no 3D, programs or input)");
        return -1;
    }
    cap_dbg("before the 3D render");
    r3 = eidos_gl_render3d(g, snap, w, h);
    if (cap_dbg_left > 0) {
        fprintf(stderr, "cap render3d %dx%d returned %d (scale %d blend %d valid %d b1x %d)\n",
                w, h, r3, scale, blend, g->cap_valid, b1x != NULL);
        cap_dbg("after the 3D render");
    }
    if (r3 != 0) {
        if (cap_dbg_left > 0) {
            cap_dbg_left--;
        }
        return -1;
    }
    if (g->cap_fbo == 0) {
        g->glGenFramebuffers(1, &g->cap_fbo);
        glGenTextures(1, &g->capa_tex);
        glGenTextures(2, g->cap_tex);
        glGenTextures(3, g->cap_src);
        for (i = 0; i < 3; i++) {
            cap_tex_setup(g->cap_src[i], 256, 192, NULL);
        }
    }
    if (g->cap_w != w || g->cap_h != h) {
        cap_tex_setup(g->capa_tex, w, h, NULL);
        cap_tex_setup(g->cap_tex[0], w, h, NULL);
        cap_tex_setup(g->cap_tex[1], w, h, NULL);
        g->cap_w = w;
        g->cap_h = h;
        g->cap_valid = 0;
    }
    if (blend && !g->cap_valid && b1x == NULL) {
        cap_dbg("refused (blend with no valid capture before)");
        if (cap_dbg_left > 0) {
            cap_dbg_left--;
        }
        return -1;
    }
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    glBindTexture(GL_TEXTURE_2D, g->cap_src[0]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, a2d);
    glBindTexture(GL_TEXTURE_2D, g->cap_src[1]);
    glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, behind);
    if (b1x != NULL) {
        glBindTexture(GL_TEXTURE_2D, g->cap_src[2]);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 256, 192, GL_RGBA, GL_UNSIGNED_BYTE, b1x);
    }

    /* source A: the screen with the GPU's 3D layer, at the 3D's size */
    g->glBindFramebuffer(GL_FRAMEBUFFER, g->cap_fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                              g->capa_tex, 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        if (cap_dbg_left > 0) {
            fprintf(stderr, "cap source FBO incomplete: %04X\n",
                    (unsigned)g->glCheckFramebufferStatus(GL_FRAMEBUFFER));
            cap_dbg_left--;
        }
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    cap_dbg("after the uploads and the FBO");
    glViewport(0, 0, w, h);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g->prog3);
    g->glUniform1i(g->u3_tex, 0);
    g->glUniform1i(g->u3_behind, 1);
    g->glUniform1i(g->u3_g3d, 2);
    g->glUniform4f(g->u3_rect, -1.f, -1.f, 1.f, 1.f);
    g->glUniform2f(g->u3_texsize, 256.f, 192.f);
    g->glUniform2f(g->u3_dstsize, (float)w, (float)h);
    GL_SWITCH(g, g->u3_bmode, 0);
    g->glUniform1f(g->u3_bfac, 0.f);
    GL_SWITCH(g, g->u3_dil, 1);
    GL_SWITCH(g, g->u3_hasz, 0);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g->cap_src[1]);
    g->glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_2D, g->fb[0].color);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->cap_src[0]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    cap_dbg("after source A");

    /* the capture: A alone, or mixed with the capture before it */
    next = g->cap_cur ^ 1;
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                              g->cap_tex[next], 0);
    g->glUseProgram(g->progc);
    g->glUniform4f(g->uc_rect, -1.f, -1.f, 1.f, 1.f);
    g->glUniform1i(g->uc_a, 0);
    g->glUniform1i(g->uc_b, 1);
    g->glUniform1i(g->uc_mode, 0);
    g->glUniform1f(g->uc_eva, blend ? (float)eva / 16.f : 1.f);
    g->glUniform1f(g->uc_evb, blend ? (float)evb / 16.f : 0.f);
    g->glUniform1i(g->uc_bflip, b1x != NULL ? 1 : 0);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, b1x != NULL ? g->cap_src[2] : g->cap_tex[g->cap_cur]);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g->capa_tex);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g->cap_cur = next;
    g->cap_valid = 1;
    if (cap_dbg_left > 0) {
        cap_dbg("after the capture");
        cap_dbg_left--;
        return 0;
    }
    return glGetError() == GL_NO_ERROR ? 0 : -1;
}

/* The screen that shows the capture this frame (-1: none), with the master
 * brightness (0 off, 1 up, 2 down; fac 0..1). */
void eidos_gl_show_capture(EidosGl *g, int screen, int bmode, float bfac)
{
    if (g == NULL) {
        return;
    }
    g->cap_screen = (screen >= 0 && g->cap_valid) ? screen : -1;
    g->cap_bmode = bmode;
    g->cap_bfac = bfac;
}

/* The colour draw_frame clears to: black, or the grey a master
 * brightness fade has brought black to (one_world). */
static float g_frame_clear;

static void draw_frame(EidosGl *g, int out_w, int out_h, const SDL_Rect dst[2])
{
    int i;

    if (g == NULL || out_w <= 0 || out_h <= 0) {
        return;
    }
    glViewport(g_vp_x, g_vp_y, out_w, out_h);
    glClearColor(g_frame_clear, g_frame_clear, g_frame_clear, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    g->glBindVertexArray(g->vao);
#if defined(__vita__)
    vita_2d_send(g);
#endif
    for (i = 0; i < 2; i++) {
        float x0, y0, x1, y1;
        int is3d = (i == g->s3d && g->prog3 != 0 && g->fb[0].color != 0 &&
                    g->behind_w == g->tw[i] && g->behind_h == g->th[i]);

        if (dst[i].w <= 0 || dst[i].h <= 0 || g->tw[i] == 0) {
            continue;
        }
        x0 = 2.f * (float)dst[i].x / (float)out_w - 1.f;
        x1 = 2.f * (float)(dst[i].x + dst[i].w) / (float)out_w - 1.f;
        y1 = 1.f - 2.f * (float)dst[i].y / (float)out_h;
        y0 = 1.f - 2.f * (float)(dst[i].y + dst[i].h) / (float)out_h;
        if (i == g->cap_screen && g->cap_valid && g->progc != 0) {
            g->glUseProgram(g->progc);
            g->glUniform4f(g->uc_rect, x0, y0, x1, y1);
            g->glUniform1i(g->uc_a, 0);
            g->glUniform1i(g->uc_b, 0);
            g->glUniform1i(g->uc_mode, 1);
            g->glUniform1i(g->uc_bmode, g->cap_bmode);
            g->glUniform1f(g->uc_bfac, g->cap_bfac);
            glBindTexture(GL_TEXTURE_2D, g->cap_tex[g->cap_cur]);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            continue;
        }
        if (is3d) {
            g->glUseProgram(g->prog3);
            g->glUniform1i(g->u3_tex, 0);
            g->glUniform1i(g->u3_behind, 1);
            g->glUniform1i(g->u3_g3d, 2);
            g->glUniform4f(g->u3_rect, x0, y0, x1, y1);
            g->glUniform2f(g->u3_texsize, (float)g->tw[i], (float)g->th[i]);
            g->glUniform2f(g->u3_dstsize, (float)dst[i].w, (float)dst[i].h);
            GL_SWITCH(g, g->u3_bmode, g->bmode);
            g->glUniform1f(g->u3_bfac, g->bfac);
            GL_SWITCH(g, g->u3_dil, g->dilate);
            {
                GLfloat sent[3];

                sent_colour(sent, g->bmode, g->bfac);
                g->glUniform1i(g->u3_zero, 3);
                GL_SWITCH(g, g->u3_hasz, g->has_zero);
                g->glUniform3fv(g->u3_sent, 1, sent);
            }
            g->glActiveTexture(GL_TEXTURE3);
            glBindTexture(GL_TEXTURE_2D, g->zero_tex);
            g->glActiveTexture(GL_TEXTURE1);
            glBindTexture(GL_TEXTURE_2D, g->behind_tex);
            g->glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_2D, g->fb[0].color);
            g->glActiveTexture(GL_TEXTURE0);
        } else {
            g->glUseProgram(g->prog);
            g->glUniform1i(g->u_tex, 0);
            g->glUniform4f(g->u_rect, x0, y0, x1, y1);
            g->glUniform2f(g->u_texsize, (float)g->tw[i], (float)g->th[i]);
            g->glUniform2f(g->u_dstsize, (float)dst[i].w, (float)dst[i].h);
        }
        glBindTexture(GL_TEXTURE_2D, g->tex[i]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
}

/*
 * The panel's quad: the third image, in the rectangle the platform layer
 * gives (window pixels, y down).  It is drawn like the screens: the sharp
 * sampler, the picture's own size and the rectangle's size, so the text
 * stays as sharp as the scale allows.
 */
static void draw_panel(EidosGl *g, int out_w, int out_h, const SDL_Rect *r)
{
    float x0, y0, x1, y1;

    if (g == NULL || r == NULL || r->w <= 0 || r->h <= 0 ||
        g_panel.prog == 0 || g_panel.tex == 0 || g_panel.w <= 0 ||
        g_panel.h <= 0) {
        return;
    }
    x0 = 2.f * (float)r->x / (float)out_w - 1.f;
    x1 = 2.f * (float)(r->x + r->w) / (float)out_w - 1.f;
    y1 = 1.f - 2.f * (float)r->y / (float)out_h;
    y0 = 1.f - 2.f * (float)(r->y + r->h) / (float)out_h;
    g->glUseProgram(g_panel.prog);
    g->glUniform1i(g_panel.u_tex, 0);
    g->glUniform4f(g_panel.u_rect, x0, y0, x1, y1);
    g->glUniform2f(g_panel.u_texsize, (float)g_panel.w, (float)g_panel.h);
    g->glUniform2f(g_panel.u_dstsize, (float)r->w, (float)r->h);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_panel.tex);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}


/* ------------------------------------------------------------------ */
/* The one-screen layout                                               */
/* ------------------------------------------------------------------ */

void eidos_gl_one_set(EidosGl *g, int on, int world, int screen,
                      const SDL_Rect *ds, int hide_2d, int blur, int no_fade)
{
    g_one.on = on != 0;
    if (g != NULL) {
        g->side_want = on && (no_fade & (1 << 22)) != 0;
    }
    g_one.world = on && world && ds != NULL && screen >= 0 && screen < 2;
    g_one.screen = screen;
    g_one.hide2d = hide_2d != 0;
    g_one.crop = (no_fade & (1 << 18)) != 0 ? 1 + ((no_fade >> 23) & 1) : 0;
    g_one.blur = blur < 0 ? 0 : blur > 16 ? 16 : blur;
    g_one.no_fade = (no_fade & 1) != 0;
    g_one.hold = (no_fade & 2) != 0;
    g_one.keep = (no_fade & 4) != 0;
    g_one.spare = (no_fade & (1 << 19)) != 0;
    g_one.under = (no_fade >> 20) & 3;
    g_one.dark = (no_fade >> 8) & 31;
    g_one.mix = (no_fade >> 13) & 31;
    if (ds != NULL) {
        g_one.ds = *ds;
    }
}

/* The canvas: uploaded when the caller says its picture changed (rgba not
 * NULL), shown in `rect` (window pixels); rect NULL hides it. */
void eidos_gl_one_bottom(EidosGl *g, int px)
{
    (void)g;
    g_one.bottom = px > 0 ? px : 0;
}

void eidos_gl_one_box(EidosGl *g, const SDL_Rect *box)
{
    (void)g;
    g_one.has_box = box != NULL && box->w > 0 && box->h > 0;
    if (g_one.has_box) {
        g_one.box = *box;
    }
}

void eidos_gl_one_insets(EidosGl *g, int n, const SDL_Rect *dst, const SDL_Rect *src)
{
    int i;

    (void)g;
    g_one.n_inset = n < 0 ? 0 : n > EIDOS_GL_INSETS ? EIDOS_GL_INSETS : n;
    for (i = 0; i < g_one.n_inset; i++) {
        g_one.inset[i] = dst[i];
        g_one.inset_src[i] = src[i];
    }
}

#if defined(__vita__)
int eidos_vita_canvas_y0, eidos_vita_canvas_y1;     /* the rows that changed since the last call with a picture */
void *vglGetTexDataPointer(GLenum target);

/*
 * The canvas sent as the rows that changed, written straight into a texture
 * the GPU is done with: vitaGL's glTexSubImage2D may first copy the whole of
 * one that was drawn lately.  Four take turns, each with the rows it has
 * missed.
 */
static int vita_canvas(const unsigned char *rgba, int w, int h)
{
    static int off, tw, th, at;     /* off: vitaGL gives no pointer to a texture */
    static GLuint tex[4];
    static unsigned char *px[4];
    static int m0[4], m1[4];
    const size_t row = (size_t)w * 4u;
    int i, y0 = eidos_vita_canvas_y0, y1 = eidos_vita_canvas_y1;

    if (off || (w & 7) != 0) {
        return 0;
    }
    if (tw != w || th != h) {
        if (tex[0] == 0) {
            glGenTextures(4, tex);
        }
        for (i = 0; i < 4; i++) {
            glBindTexture(GL_TEXTURE_2D, tex[i]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            px[i] = (unsigned char *)vglGetTexDataPointer(GL_TEXTURE_2D);
            if (px[i] == NULL) {
                off = 1;
                return 0;
            }
            m0[i] = h;
            m1[i] = 0;
        }
        tw = w;
        th = h;
        y0 = y1 = 0;
    }
    if (y0 < y1) {
        for (i = 0; i < 4; i++) {
            m0[i] = y0 < m0[i] ? y0 : m0[i];
            m1[i] = y1 > m1[i] ? y1 : m1[i];
        }
    }
    at = (at + 1) & 3;
    if (m0[at] < m1[at]) {
        memcpy(px[at] + (size_t)m0[at] * row, rgba + (size_t)m0[at] * row, (size_t)(m1[at] - m0[at]) * row);
    }
    m0[at] = h;
    m1[at] = 0;
    g_one.ctex[0] = tex[at];
    g_one.cw[0] = w;
    g_one.ch[0] = h;
    return 1;
}
#endif

void eidos_gl_one_canvas(EidosGl *g, int layer, const unsigned char *rgba, int w, int h,
                         const SDL_Rect *rect)
{
    const int n = layer != 0;

    if (g == NULL || g_one.ctex[n] == 0) {
        return;
    }
    if (rect == NULL || w <= 0 || h <= 0) {
        g_one.crect[n].w = g_one.crect[n].h = 0;
        return;
    }
    g_one.crect[n] = *rect;
    if (rgba == NULL) {
        return;
    }
#if defined(__vita__)
    if (n == 0 && vita_canvas(rgba, w, h)) {
        return;
    }
#endif
    glBindTexture(GL_TEXTURE_2D, g_one.ctex[n]);
    send_picture(g, 4 + n, rgba, w, h, g_one.cw[n] == w && g_one.ch[n] == h);
    g_one.cw[n] = w;
    g_one.ch[n] = h;
}

/* Non-zero when the last 3D frame belongs to `screen` and has out_w x
 * out_h's shape, at that size or fewer pixels (a phone draws the 3D with
 * fewer rows, platform.c rows_3d): the world path stretches it over the
 * window. */
int eidos_gl_3d_matches(const EidosGl *g, int screen, int out_w, int out_h)
{
    long fw, fh, err;

    if (g == NULL || g->s3d != screen || g->fb[0].color == 0) {
        return 0;
    }
    fw = g->fb[0].w;
    fh = g->fb[0].h;
    err = fw * out_h - fh * out_w;
    if (err < 0) {
        err = -err;
    }
    return fw > 0 && fh > 0 && fw <= out_w && fh <= out_h &&
           err <= (out_w > out_h ? out_w : out_h);
}

/* The wide picture for an effect the game makes from a picture of its
 * screen (plat_gl3d.c, a G3dSnapTex with cap): when the game captures the
 * field's screen, the kept picture of the field (g_one.frozen, the window's
 * world as last drawn) is copied into g->wide_tex, and wide_map[] maps a
 * capture pixel (x 0..256, y 0..192, the DS screen's) to that picture's
 * texture coordinates: u = map[0] + x * map[2], v = map[1] + y * map[3].
 * A pixel past the capture's edges reaches the window's sides.  -1 (and
 * no picture) when the world is not the field's live one. */
int eidos_gl_wide_take(EidosGl *g)
{
    float W, H;

    g->wide_ok = 0;
    if (!g_one.on || !g_one.world || g_one.has_box || !g_one.keep || !g_one.frozen_ok
        || g_one.frozen == 0 || g_one.fw <= 0 || g_one.fh <= 0 || g_one.ds.w <= 0 || g_one.ds.h <= 0) {
        return -1;
    }
    if (g->wide_fbo == 0) {
        g->glGenFramebuffers(1, &g->wide_fbo);
    }
    if (g->wide_tex == 0) {
        glGenTextures(1, &g->wide_tex);
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, g->wide_fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_one.frozen, 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    glBindTexture(GL_TEXTURE_2D, g->wide_tex);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, g_one.fw, g_one.fh, 0);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, 0, 0);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    W = (float)g_one.fw;
    H = (float)g_one.fh;
    /* (the kept picture's rows are bottom-up; the DS rectangle's y is down) */
    g->wide_map[0] = (float)g_one.ds.x / W;
    g->wide_map[1] = 1.f - (float)g_one.ds.y / H;
    g->wide_map[2] = (float)g_one.ds.w / 256.f / W;
    g->wide_map[3] = -(float)g_one.ds.h / 192.f / H;
    g->wide_ok = 1;
    return 0;
}

static float ndc_x(int x, int w) { return 2.f * (float)x / (float)w - 1.f; }
static float ndc_y(int y, int h) { return 1.f - 2.f * (float)y / (float)h; }

/* Make blur target i the size of the window and bind it. */
static int one_bind_target(EidosGl *g, int i, int w, int h)
{
    if (g_one.fbo == 0) {
        g->glGenFramebuffers(1, &g_one.fbo);
        glGenTextures(2, g_one.btex);
    }
    if (g_one.bw != w || g_one.bh != h) {
        int k;

        for (k = 0; k < 2; k++) {
            glBindTexture(GL_TEXTURE_2D, g_one.btex[k]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA,
                         GL_UNSIGNED_BYTE, NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        }
        g_one.bw = w;
        g_one.bh = h;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, g_one.fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                              GL_TEXTURE_2D, g_one.btex[i], 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    glViewport(0, 0, w, h);
    return 0;
}

/* Make the kept picture (g_one.frozen) the size of the window's world and bind it to draw the world into: -1 when the
 * driver cannot, and the world is then drawn in the window and copied from it (one_world). */
static int one_bind_kept(EidosGl *g, int w, int h)
{
    static int bad;

    if (bad || g->glBlitFramebuffer == NULL) {
        return -1;
    }
    if (g_one.fbo == 0) {
        g->glGenFramebuffers(1, &g_one.fbo);
        glGenTextures(2, g_one.btex);
    }
    if (g_one.frozen == 0) {
        glGenTextures(1, &g_one.frozen);
        g_one.fw = g_one.fh = 0;
    }
    if (g_one.fw != w || g_one.fh != h) {
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_one.fw = w;
        g_one.fh = h;
        g_one.frozen_ok = 0;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, g_one.fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_one.frozen, 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        bad = 1;
        return -1;
    }
    return 0;
}

#if defined(__vita__)
/* An attack's own background in a battle (g2d_hw_bg3_alone), for the next
 * pictures of the 3D alone; px NULL: none. */
static struct {
    const uint32_t *px;
    int w, h, x, y;
    unsigned serial;
    GLuint prog, tex;
    GLint u_at, u_over, u_g3d, u_sc, u_bri, u_inv;
    int tw, th;                 /* the texture's size, 0 none, */
    unsigned sent;              /* ... and the picture it holds */
} g_fx;

void eidos_gl_vita_fx(const unsigned *px, int w, int h, int x, int y, unsigned serial)
{
    g_fx.px = (const uint32_t *)px;
    g_fx.w = w;
    g_fx.h = h;
    g_fx.x = x;
    g_fx.y = y;
    g_fx.serial = serial;
}

int eidos_gl_vita_fx_ready(void)
{
    return g_fx.prog != 0;
}

static void vw_init(EidosGl *g)
{
    static const char *const k_corner[1] = { "vgl_corner" };
    int k;

    memset(&g_vw, 0, sizeof g_vw);
    g_vw.progm = eidos_gl_compile_es2(g, k_vs_es2, k_fsm_es2, k_corner, 1u);
    if (g_vw.progm != 0) {
        g_vw.m_rect = g->glGetUniformLocation(g_vw.progm, "rect");
        g_vw.m_src = g->glGetUniformLocation(g_vw.progm, "src");
        g_vw.m_mixes = g->glGetUniformLocation(g_vw.progm, "mixes");
    }
    g_vw.progq = eidos_gl_compile_es2(g, k_vs_es2, k_fsq_es2, k_corner, 1u);
    if (g_vw.progq != 0) {
        g_vw.q_rect = g->glGetUniformLocation(g_vw.progq, "rect");
        g_vw.q_src = g->glGetUniformLocation(g_vw.progq, "src");
        g_vw.q_dir = g->glGetUniformLocation(g_vw.progq, "dir");
        g_vw.q_tint = g->glGetUniformLocation(g_vw.progq, "tint");
        glGenTextures(2, g_vw.qtex);
        g->glGenFramebuffers(2, g_vw.qfbo);
        for (k = 0; k < 2 && g_vw.progq != 0; k++) {
            glBindTexture(GL_TEXTURE_2D, g_vw.qtex[k]);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 240, 136, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            g->glBindFramebuffer(GL_FRAMEBUFFER, g_vw.qfbo[k]);
            g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_vw.qtex[k], 0);
            if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
                g_vw.progq = 0;
            }
        }
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    memset(&g_fx, 0, sizeof g_fx);
    g_fx.prog = eidos_gl_compile_es2(g, k_vsv_es2, k_fsx_es2, k_corner, 1u);
    if (g_fx.prog != 0) {
        g_fx.u_at = g->glGetUniformLocation(g_fx.prog, "at");
        g_fx.u_over = g->glGetUniformLocation(g_fx.prog, "over");
        g_fx.u_g3d = g->glGetUniformLocation(g_fx.prog, "g3d");
        g_fx.u_sc = g->glGetUniformLocation(g_fx.prog, "sc");
        g_fx.u_bri = g->glGetUniformLocation(g_fx.prog, "bri");
        g_fx.u_inv = g->glGetUniformLocation(g_fx.prog, "inv");
        glGenTextures(1, &g_fx.tex);
    }
    g_vw.prog = eidos_gl_compile_es2(g, k_vsv_es2, k_fsv_es2, k_corner, 1u);
    if (g_vw.prog != 0) {
        g_vw.u_at = g->glGetUniformLocation(g_vw.prog, "at");
        g_vw.u_over = g->glGetUniformLocation(g_vw.prog, "over");
        g_vw.u_g3d = g->glGetUniformLocation(g_vw.prog, "g3d");
        g_vw.u_sc = g->glGetUniformLocation(g_vw.prog, "sc");
        g_vw.u_bri = g->glGetUniformLocation(g_vw.prog, "bri");
        glGenTextures(1, &g_vw.tex);
        glBindTexture(GL_TEXTURE_2D, g_vw.tex);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, 264, 192, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_vw.dirty = 1;
    }
}

/* Rows of bytes of 4: whether a colour is black (k_fsw_es2's under 0.03). */
static int vw_black(uint32_t c)
{
    return (c & 255u) < 8u && ((c >> 8) & 255u) < 8u && ((c >> 16) & 255u) < 8u;
}

/* k_fsw_es2's choice for each texel, as `over` (k_fsv_es2).  bd: the colour
 * past the screen's edges. */
static void vw_over(uint32_t *out, int s, int hide, int dil, uint32_t bd)
{
    const uint32_t RGB = 0xFFFFFFu, FRONT = 0xFF000000u;
    static unsigned char m[192][256];
    int x, y;

    if (hide) {
        for (x = 0; x < 264 * 192; x++) {
            out[x] = bd | FRONT;
        }
        return;
    }
    if (dil) {
        for (y = 0; y < 192; y++) {
            for (x = 0; x < 256; x++) {
                m[y][x] = ((g_vw.screen[s][y * 256 + x] ^ g_vw.behind[y * 256 + x]) & RGB) != 0;
            }
        }
    }
    for (y = 0; y < 192; y++) {
        const uint32_t *t = g_vw.screen[s] + y * 256, *b = g_vw.behind + y * 256;
        uint32_t *o = out + y * 264, *d = o + 4;
        const uint32_t el = t[0] & RGB, er = t[255] & RGB, ec = t[128] & RGB;
        const int flat = el == er && el == ec;
        const uint32_t l = el == (b[0] & RGB) && (vw_black(el) || flat) ? el : bd | FRONT;
        const uint32_t r = er == (b[255] & RGB) && (vw_black(er) || flat) ? er : bd | FRONT;

        for (x = 0; x < 4; x++) {
            o[x] = l;
            o[260 + x] = r;
        }
        if (!dil) {
            for (x = 0; x < 256; x++) {
                const uint32_t tc = t[x] & RGB, bc = b[x] & RGB;

                d[x] = tc == bc ? tc : bc | FRONT;
            }
        } else {
            const unsigned char *m0 = m[y > 0 ? y - 1 : 0], *m1 = m[y], *m2 = m[y < 191 ? y + 1 : 191];

            for (x = 0; x < 256; x++) {
                const int p = x > 0 ? x - 1 : 0, n = x < 255 ? x + 1 : 255;

                d[x] = m0[p] | m0[x] | m0[n] | m1[p] | m1[x] | m1[n] | m2[p] | m2[x] | m2[n]
                       ? (b[x] & RGB) | FRONT : t[x] & RGB;
            }
        }
    }
}

/*
 * The last picture of the world vita_world drew, and whether it is still to be
 * put in g_one.frozen (vita_keep_make): the two textures it is made of stay
 * until the next 3D is drawn, so it is drawn again, into the kept picture, when
 * that is wanted.  Drawing every picture of the field there and from there to
 * the window took the GPU 12 ms a picture.
 */
static struct {
    int due;
    int tw, th;             /* g_one.frozen's size as a target */
    float at[4], sc[2], bri[2];
} g_keep;

static void vita_world_draw(EidosGl *g)
{
    glDisable(GL_BLEND);
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g_vw.prog);
    g->glUniform1i(g_vw.u_over, 0);
    g->glUniform1i(g_vw.u_g3d, 1);
    g->glUniform4f(g_vw.u_at, g_keep.at[0], g_keep.at[1], g_keep.at[2], g_keep.at[3]);
    g->glUniform2f(g_vw.u_sc, g_keep.sc[0], g_keep.sc[1]);
    g->glUniform2f(g_vw.u_bri, g_keep.bri[0], g_keep.bri[1]);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g->fb[0].color);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_vw.tex);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The 3D alone is shown: its 2D is hidden, or is an attack's background. */
static int vita_only(const EidosGl *g)
{
    return g->s3d_from2d == 2 && (g_one.hide2d || g->side_want);
}

/* The world over an attack's background. */
static void vita_fx(EidosGl *g, int out_w, int out_h, float b0, float b1)
{
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_fx.tex);
    if (g_fx.tw != g_fx.w || g_fx.th != g_fx.h) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA, g_fx.w, g_fx.h, 0, GL_RGBA, GL_UNSIGNED_BYTE, g_fx.px);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
        g_fx.tw = g_fx.w;
        g_fx.th = g_fx.h;
        g_fx.sent = g_fx.serial;
    } else if (g_fx.sent != g_fx.serial) {
        glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, g_fx.w, g_fx.h, GL_RGBA, GL_UNSIGNED_BYTE, g_fx.px);
        g_fx.sent = g_fx.serial;
    }
    glDisable(GL_BLEND);
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g_fx.prog);
    g->glUniform1i(g_fx.u_over, 0);
    g->glUniform1i(g_fx.u_g3d, 1);
    g->glUniform4f(g_fx.u_at, (float)g_fx.x - (float)g_one.ds.x * 256.f / (float)g_one.ds.w,
                   (float)g_fx.y - (float)g_one.ds.y * 192.f / (float)g_one.ds.h,
                   (float)out_w * 256.f / (float)g_one.ds.w, (float)out_h * 192.f / (float)g_one.ds.h);
    g->glUniform2f(g_fx.u_sc, (float)g_one.ds.w / 256.f, (float)g_one.ds.h / 192.f);
    g->glUniform2f(g_fx.u_bri, b0, b1);
    g->glUniform2f(g_fx.u_inv, 1.f / (float)g_fx.w, 1.f / (float)g_fx.h);
    g->glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, g->fb[0].color);
    g->glActiveTexture(GL_TEXTURE0);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

/* The world with k_fsv_es2, into the target and viewport already set; 0 when
 * it did not (a case that is left to k_fsw_es2). */
static int vita_world(EidosGl *g, int s, int out_w, int out_h)
{
    static uint32_t out[264 * 192];
    const int hide = g_one.hide2d != 0 || vita_only(g);
    const uint32_t bd = g_one.no_fade ? 0u
        : (uint32_t)(g_one.bd[0] * 255.f + 0.5f) | (uint32_t)(g_one.bd[1] * 255.f + 0.5f) << 8
          | (uint32_t)(g_one.bd[2] * 255.f + 0.5f) << 16;
    const int bm = g_one.no_fade ? 0 : g->bmode;
    const float f = bm != 0 ? g->bfac : 0.f;

    if (vita_only(g) && !g_one.hide2d && g_fx.px != NULL && g_fx.prog != 0 && !g_one.under && !g_one.crop
        && !g_one.keep && g_one.ds.w > 0 && g_one.ds.h > 0) {
        vita_fx(g, out_w, out_h, 1.f - f, bm == 1 ? f : 0.f);
        return 1;
    }
    if (g_vw.prog == 0 || g->has_zero || g_one.under || g_one.crop || (g->side_want && g->has_side && !hide)
        || g_one.ds.w <= 0 || g_one.ds.h <= 0
        || (!hide && (!g_vw.has_screen[s] || !g_vw.has_behind || g_one.ds.y > 0 || g_one.ds.y + g_one.ds.h < out_h
                      || g_one.ds.w < 256 || g_one.ds.h < 192))) {
        return 0;
    }
    g->glActiveTexture(GL_TEXTURE0);
    if (g_vw.was_hide != hide || g_vw.was_dil != g->dilate || g_vw.was_s != s || g_vw.was_bd != bd
        || (g_vw.dirty && !hide)) {
        vw_over(out, s, hide, g->dilate, bd);
        glBindTexture(GL_TEXTURE_2D, g_vw.tex);
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, 264, 192, GL_RGBA, GL_UNSIGNED_BYTE, out);
        g_vw.was_hide = hide;
        g_vw.was_dil = g->dilate;
        g_vw.was_s = s;
        g_vw.was_bd = bd;
        g_vw.dirty = 0;
    }
    g_keep.at[0] = 4.f - (float)g_one.ds.x * 256.f / (float)g_one.ds.w;
    g_keep.at[1] = -(float)g_one.ds.y * 192.f / (float)g_one.ds.h;
    g_keep.at[2] = (float)out_w * 256.f / (float)g_one.ds.w;
    g_keep.at[3] = (float)out_h * 192.f / (float)g_one.ds.h;
    g_keep.sc[0] = (float)g_one.ds.w / 256.f;
    g_keep.sc[1] = (float)g_one.ds.h / 192.f;
    g_keep.bri[0] = 1.f - f;
    g_keep.bri[1] = bm == 1 ? f : 0.f;
    vita_world_draw(g);
    return 1;
}

/* A picture of the window's size, as it is or (blur 1..16) blurred and
 * darkened as one_blur does, to the window: the blur at a quarter of the
 * size.  0 when it did not. */
static int vita_picture(EidosGl *g, GLuint src, int blur, int out_w, int out_h)
{
    const float a = (float)blur / 16.f;
    /* one_blur's step in pixels of the window, of which its 13 taps' weights
     * reach as far as 1.4 of these 9 taps' steps */
    const float step = (float)out_h / 180.f * a * 1.4f;

    if (g_one.progu == 0 || (blur && g_vw.progq == 0)) {
        return 0;
    }
    glDisable(GL_BLEND);
    g->glBindVertexArray(g->vao);
    g->glActiveTexture(GL_TEXTURE0);
    if (blur) {
        g->glUseProgram(g_vw.progq);
        g->glUniform1i(g_vw.q_src, 0);
        g->glUniform4f(g_vw.q_rect, -1.f, -1.f, 1.f, 1.f);
        g->glBindFramebuffer(GL_FRAMEBUFFER, g_vw.qfbo[0]);
        glViewport(0, 0, 240, 136);
        g->glUniform2f(g_vw.q_dir, step / (float)out_w, 0.f);
        g->glUniform1f(g_vw.q_tint, 1.f);
        glBindTexture(GL_TEXTURE_2D, src);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        g->glBindFramebuffer(GL_FRAMEBUFFER, g_vw.qfbo[1]);
        glViewport(0, 0, 240, 136);
        g->glUniform2f(g_vw.q_dir, 0.f, step / (float)out_h);
        g->glUniform1f(g_vw.q_tint, 1.f - 0.55f * a);
        glBindTexture(GL_TEXTURE_2D, g_vw.qtex[0]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        src = g_vw.qtex[1];
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(g_vp_x, g_vp_y, out_w, out_h);
    g->glUseProgram(g_one.progu);
    g->glUniform1i(g_one.u_ctex, 0);
    g->glUniform4f(g_one.u_rect, -1.f, 1.f, 1.f, -1.f);     /* (bottom-up, as vita_keep_show) */
    glBindTexture(GL_TEXTURE_2D, src);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    return 1;
}
#endif

/* The two blur passes: target 0 (the world) to target 1 horizontally, then
 * target 1 to the window vertically, darkened.  The tap spacing follows the
 * window's height so the blur looks the same at any size. */
static void one_blur(EidosGl *g, int out_w, int out_h)
{
    /* the strength eases in and out (g_one.blur 1..16): the taps spread
     * and the tint darkens with it */
    float a = (float)g_one.blur / 16.f;
    float step = (float)out_h / 180.f * a;

#if defined(__vita__)
    if (vita_picture(g, g_one.btex[0], g_one.blur, out_w, out_h)) {
        return;
    }
#endif
    glDisable(GL_BLEND);
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g_one.progb);
    g->glUniform1i(g_one.b_src, 0);
    g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
    g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
    g->glActiveTexture(GL_TEXTURE0);

    if (one_bind_target(g, 1, out_w, out_h) == 0) {
        g->glUniform2f(g_one.b_dir, step, 0.f);
        g->glUniform1f(g_one.b_tint, 1.f);
        glBindTexture(GL_TEXTURE_2D, g_one.btex[0]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(g_vp_x, g_vp_y, out_w, out_h);
    g->glUniform2f(g_one.b_dir, 0.f, step);
    g->glUniform1f(g_one.b_tint, 1.f - 0.55f * a);
    glBindTexture(GL_TEXTURE_2D, g_one.btex[1]);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
}

#if defined(__vita__)
/* The world drawn straight into the kept picture (g_one.frozen), which is
 * then drawn to the window.  vitaGL's glCopyTexImage2D waits for the GPU
 * and copies the window twice with the CPU: done for every picture of the
 * field, as the copy in one_world is, it took most of the frame. */
static GLuint g_keep_fbo;

static int vita_keep_bind(EidosGl *g, int w, int h)
{
    if (g_one.frozen == 0) {
        glGenTextures(1, &g_one.frozen);
    }
    if (g_keep_fbo == 0) {
        g->glGenFramebuffers(1, &g_keep_fbo);
    }
    if (g_keep.tw != w || g_keep.th != h) {
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, NULL);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        g_keep.tw = w;
        g_keep.th = h;
        g_one.fw = w;
        g_one.fh = h;
        g_one.frozen_ok = 0;
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, g_keep_fbo);
    g->glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, g_one.frozen, 0);
    if (g->glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return -1;
    }
    return 0;
}

static void vita_keep_show(EidosGl *g, int w, int h)
{
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(g_vp_x, g_vp_y, w, h);
    glDisable(GL_BLEND);
    g->glUseProgram(g_one.progu);
    g->glUniform1i(g_one.u_ctex, 0);
    /* (upside down: this program's pictures run top-down, the kept one is
     * bottom-up) */
    g->glUniform4f(g_one.u_rect, -1.f, 1.f, 1.f, -1.f);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_one.frozen);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    g_one.frozen_ok = 1;
}

/* The kept picture that is still to be made, now. */
static void vita_keep_make(EidosGl *g)
{
    const int w = g_one.fw, h = g_one.fh;

    if (!g_keep.due) {
        return;
    }
    g_keep.due = 0;
    if (!g_one.frozen_ok || g_vw.prog == 0 || g->fb[0].color == 0) {
        return;
    }
    if (vita_keep_bind(g, w, h) != 0) {
        g_one.frozen_ok = 0;
        return;
    }
    glViewport(0, 0, w, h);
    vita_world_draw(g);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    g_one.frozen_ok = 1;
}

void eidos_gl_vita_before_3d(EidosGl *g)
{
    /* (a scene change blends the last picture out over the new world: that
     * picture is kept before the new world's 3D takes its place) */
    if (g_keep.due && (g_one.mix > 0 || !(g_one.on && g_one.world && g_one.keep && !g_one.hold))) {
        vita_keep_make(g);
    }
}

/* The program for a bottom-up picture over the whole target, at `tint`
 * (one_world's kept pictures).  Not k_fsb: gl_FragCoord's y, which that one
 * finds its texel by, runs down or up with the target vitaGL drew to last, and
 * the picture of a door came out upside down. */
static int vita_tinted(EidosGl *g, float tint, float alpha)
{
    if (g_vw.progm == 0) {
        return 0;
    }
    g->glUseProgram(g_vw.progm);
    g->glUniform1i(g_vw.m_src, 0);
    g->glUniform4f(g_vw.m_rect, -1.f, -1.f, 1.f, 1.f);
    g->glUniform2f(g_vw.m_mixes, tint, alpha);
    return 1;
}
#endif

static void one_world(EidosGl *g, int out_w, int out_h, const SDL_Rect dst[2])
{
    const int s = g_one.screen;
    /* (the 3D alone, its 2D hidden: the screen's own pictures are not read) */
#if defined(__vita__)
    const int only = vita_only(g);
#else
    const int only = g->s3d_from2d == 2 && g_one.hide2d;
#endif
    const int use_w = g_one.progw != 0 && g->prog3 != 0 && s != g->cap_screen &&
                      (only || (g->tw[s] != 0 && g->behind_w == g->tw[s] && g->behind_h == g->th[s])) &&
                      eidos_gl_3d_matches(g, s, g_one.crop == 1 ? g_one.ds.w : out_w,
                                          g_one.crop == 1 ? g_one.ds.h : out_h);
    /* a scene for the DS's own frame whose ground goes on to the sides (crop 2), without 3D: the world's program shows
     * the screen as it is, with the screen itself for the one that has no 3D */
    const int plain = !use_w && g_one.crop > 1 && !g_one.hide2d && !g_one.keep && !g_one.hold && !g_one.blur &&
                      g_one.progw != 0 && s != g->cap_screen && g->tw[s] != 0;
    int blur = g_one.blur && g_one.progb != 0;
    int frozen = g_one.frozen_ok && g_one.fw == out_w && g_one.fh == out_h;
    int dark = g->bmode != 0 && g->bfac > 0.f;
    int kept = 0;                       /* the world is drawn into the kept picture first */

    (void)dst;
#if defined(__vita__)
    /* (the window's own picture, kept as the copy below keeps it) */
    const int keep = use_w && !blur && g_one.keep && !g_one.hold && !g_one.under && (!dark || g_one.no_fade) &&
                     !g_one.has_box && g_one.progu != 0 &&
                     !(g_one.mix > 0 && frozen && g_vw.progm != 0);
    int lazy = 0;

    if (!keep) {
        vita_keep_make(g);
        frozen = g_one.frozen_ok && g_one.fw == out_w && g_one.fh == out_h;
    }
#endif
    if ((g_one.hold || (!use_w && g_one.no_fade)) && !blur && frozen) {
        /* an app opening or closing over the world, the world not drawn:
         * the last picture of it stands */
#if defined(__vita__)
        if (vita_picture(g, g_one.frozen, 0, out_w, out_h)) {
            return;
        }
#endif
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(g_vp_x, g_vp_y, out_w, out_h);
        g->glBindVertexArray(g->vao);
        g->glUseProgram(g_one.progb);
        g->glUniform1i(g_one.b_src, 0);
        g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
        g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
        g->glUniform2f(g_one.b_dir, 0.f, 0.f);
        g->glUniform1f(g_one.b_tint, 1.f);
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen);
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        return;
    }
    if (g_one.hold && !frozen) {
        /* an app over the field with no picture of it kept (a live scene
         * in between, an evolution after a Rare Candy): a plain dark
         * ground, not the app's own DS screen behind its modal */
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(g_vp_x, g_vp_y, out_w, out_h);
        glClearColor(0.04f, 0.04f, 0.05f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
#if defined(__vita__)
    if (blur && (g_one.hold || !use_w) && frozen && vita_picture(g, g_one.frozen, g_one.blur, out_w, out_h)) {
        return;
    }
#endif
#if defined(__vita__)
    if (blur && use_w && !g_one.hold && g_vw.progq != 0 && g_one.progu != 0) {
        /* (the live world for the blur, at the blur's own size: the window's
         * size took the GPU one picture more) */
        g->glBindFramebuffer(GL_FRAMEBUFFER, g_vw.qfbo[1]);
        glViewport(0, 0, 240, 136);
        if (vita_world(g, s, out_w, out_h) && vita_picture(g, g_vw.qtex[1], g_one.blur, out_w, out_h)) {
            return;
        }
    }
#endif
    if (blur && one_bind_target(g, 0, out_w, out_h) != 0) {
        blur = 0;
    }
    if (blur && (g_one.hold || !use_w) && frozen) {
        /* a modal over an app that closed the world: the kept picture */
        g->glBindVertexArray(g->vao);
        g->glUseProgram(g_one.progb);
        g->glUniform1i(g_one.b_src, 0);
        g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
        g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
        g->glUniform2f(g_one.b_dir, 0.f, 0.f);
        g->glUniform1f(g_one.b_tint, 1.f);
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen);
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
        one_blur(g, out_w, out_h);
        return;
    }
    if (use_w && !blur && !g_one.keep && !g_one.hold && !g_one.no_fade && !g_one.spare && !g_one.under) {
        /* a live world that is not the field (a battle, the title): the
         * kept picture of the field is out of date from here */
        g_one.frozen_ok = 0;
    }
    if (use_w || plain) {
        GLfloat sent[3];
#if defined(__vita__)
        int direct = 0;
#else
        const int direct = 0;
#endif

        /* The field's world is kept each frame for a later modal.  It is drawn into the kept picture and that is copied
         * to the window: a copy taken from the window in the middle of its frame made a phone's GPU write the window
         * out and read it back in before the interface was drawn over it. */
#if !defined(__vita__)                  /* (there it is vita_keep_bind's) */
        kept = !blur && g_one.keep && !g_one.under && !g_one.has_box && !(g_one.mix > 0 && frozen) &&
               (!dark || g_one.no_fade) && one_bind_kept(g, out_w, out_h) == 0;
#else
        if (keep && !plain) {
            g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(g_vp_x, g_vp_y, out_w, out_h);
            glClearColor(0.f, 0.f, 0.f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
            lazy = vita_world(g, s, out_w, out_h);
            if (lazy) {
                g_keep.due = 1;
                if (g_one.frozen == 0) {
                    glGenTextures(1, &g_one.frozen);
                }
                g_one.fw = out_w;
                g_one.fh = out_h;
                g_one.frozen_ok = 1;
                goto world_drawn;
            }
            g_keep.due = 0;             /* (this picture is kept in its place) */
            direct = vita_keep_bind(g, out_w, out_h) == 0;
        }
#endif
        glViewport(blur || kept || direct ? 0 : g_vp_x, blur || kept || direct ? 0 : g_vp_y, out_w, out_h);
        if (g_one.has_box && !blur && !g_one.no_fade) {
            /* round a boxed world, the window takes the screen's backdrop as
             * the brightness has it (the clear is the whole window's) */
            glClearColor(g_one.bd[0], g_one.bd[1], g_one.bd[2], 1.f);
        } else {
            glClearColor(0.f, 0.f, 0.f, 1.f);
        }
        glClear(GL_COLOR_BUFFER_BIT);
#if defined(__vita__)
        if (vita_world(g, s, out_w, out_h)) {
            goto world_drawn;
        }
        vita_2d_send(g);
#endif
        g->glBindVertexArray(g->vao);
        g->glUseProgram(g_one.progw);
        g->glUniform1i(g_one.w_tex, 0);
        g->glUniform1i(g_one.w_behind, 1);
        g->glUniform1i(g_one.w_g3d, 2);
        g->glUniform1i(g_one.w_zero, 3);
        g->glUniform4f(g_one.w_rect, -1.f, -1.f, 1.f, 1.f);
        g->glUniform2f(g_one.w_texsize, (float)g->tw[s], (float)g->th[s]);
        g->glUniform4f(g_one.w_dsr, (float)g_one.ds.x, (float)g_one.ds.y,
                       (float)g_one.ds.w, (float)g_one.ds.h);
        g->glUniform2f(g_one.w_win, (float)out_w, (float)out_h);
        GL_SWITCH(g, g_one.w_bmode, g_one.no_fade ? 0 : g->bmode);
        g->glUniform1f(g_one.w_bfac, g->bfac);
        GL_SWITCH(g, g_one.w_dil, plain ? 0 : g->dilate);
        GL_SWITCH(g, g_one.w_hasz, plain ? 0 : g->has_zero);
        GL_SWITCH(g, g_one.w_hide2d, g_one.hide2d || only);
        GL_SWITCH(g, g_one.w_crop, plain ? 3 : g_one.crop);
        {
            static const GLfloat none[3] = { 0.f, 0.f, 0.f };

            g->glUniform3fv(g_one.w_bd, 1, g_one.no_fade ? none : g_one.bd);
        }
        sent_colour(sent, g_one.no_fade ? 0 : g->bmode, g->bfac);
        g->glUniform3fv(g_one.w_sent, 1, sent);
        g->glUniform1i(g_one.w_held, 4);
        GL_SWITCH(g, g_one.w_under, (g_one.under && frozen && g_one.frozen != 0) ? g_one.under : 0);
        g->glUniform1f(g_one.w_vpy, (float)(blur || kept || direct ? 0 : g_vp_y));
        g->glUniform1f(g_one.w_vpx, (float)(blur || kept || direct ? 0 : g_vp_x));
        g->glUniform1i(g_one.w_side, 5);
        GL_SWITCH(g, g_one.w_wide, !plain && g->side_want && g->has_side);
        g->glActiveTexture(GL_TEXTURE5);
        glBindTexture(GL_TEXTURE_2D, g->side_tex);
        g->glActiveTexture(GL_TEXTURE4);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen != 0 && !kept && !direct ? g_one.frozen : g->behind_tex);
        g->glActiveTexture(GL_TEXTURE3);
        glBindTexture(GL_TEXTURE_2D, g->zero_tex);
        g->glActiveTexture(GL_TEXTURE2);
        glBindTexture(GL_TEXTURE_2D, g->fb[0].color);
        g->glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, plain ? g->tex[s] : g->behind_tex);
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g->tex[s]);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
#if defined(__vita__)
world_drawn:
        if (lazy) {
            return;
        }
#endif
        if (kept) {
            g->glBindFramebuffer(GL_READ_FRAMEBUFFER, g_one.fbo);
            g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
            glClear(GL_COLOR_BUFFER_BIT);
            g->glBlitFramebuffer(0, 0, out_w, out_h, g_vp_x, g_vp_y, g_vp_x + out_w, g_vp_y + out_h,
                                 GL_COLOR_BUFFER_BIT, GL_NEAREST);
            g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(g_vp_x, g_vp_y, out_w, out_h);
            g_one.frozen_ok = 1;
#if defined(__vita__)
        } else if (direct) {
            vita_keep_show(g, out_w, out_h);
        } else if (g_one.mix > 0 && frozen && !blur && g_vw.progm != 0) {
            /* (as below; vitaGL has no glBlendColor, the weight is the program's) */
            g->glBindVertexArray(g->vao);
            (void)vita_tinted(g, 1.f, g_one.mix >= 16 ? 1.f : (float)g_one.mix / 16.f);
            g->glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, g_one.frozen);
            glEnable(GL_BLEND);
            glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glDisable(GL_BLEND);
#endif
        } else if (g_one.mix > 0 && frozen && !blur && g->glBlendColor != NULL) {
            /* a scene change blends the old picture out over the new
             * world: the kept wide picture at the game's weight */
            float a = g_one.mix >= 16 ? 1.f : (float)g_one.mix / 16.f;

            g->glUseProgram(g_one.progb);
            g->glUniform1i(g_one.b_src, 0);
            g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
            g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
            g->glUniform2f(g_one.b_dir, 0.f, 0.f);
            g->glUniform1f(g_one.b_tint, 1.f);
            g->glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, g_one.frozen);
            glEnable(GL_BLEND);
            g->glBlendColor(0.f, 0.f, 0.f, a);
            glBlendFunc(GL_CONSTANT_ALPHA, GL_ONE_MINUS_CONSTANT_ALPHA);
            glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
            glDisable(GL_BLEND);
        } else if (!blur && g_one.keep && !g_one.under && (!dark || g_one.no_fade)) {
            /* keep this live world for a later modal (see g_one.frozen) */
            if (g_one.frozen == 0) {
                glGenTextures(1, &g_one.frozen);
            }
            glBindTexture(GL_TEXTURE_2D, g_one.frozen);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, g_vp_y, out_w, out_h, 0);
            g_one.fw = out_w;
            g_one.fh = out_h;
            g_one.frozen_ok = 1;
        }
    } else if (g_one.keep && frozen && !blur) {
        /* The field without window-size 3D for a while (a door: the game
         * shows a capture of its screen while it fades): the last wide
         * picture of the field, faded the way the game fades the screen,
         * not the DS rectangle (which would squeeze the world to 4:3). */
        int bm = s == g->cap_screen ? g->cap_bmode : g->bmode;
        float bf = s == g->cap_screen ? g->cap_bfac : g->bfac;
        float tint = bm == 2 ? 1.f - bf : 1.f;

        /* the game's fade by any means (the master brightness or the
         * blend registers, which the UI measures) */
        if (1.f - (float)g_one.dark / 16.f < tint) {
            tint = 1.f - (float)g_one.dark / 16.f;
        }
        glViewport(g_vp_x, g_vp_y, out_w, out_h);
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        g->glBindVertexArray(g->vao);
        g->glUseProgram(g_one.progb);
        g->glUniform1i(g_one.b_src, 0);
        g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
        g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
        g->glUniform2f(g_one.b_dir, 0.f, 0.f);
        g->glUniform1f(g_one.b_tint, tint);
#if defined(__vita__)
        (void)vita_tinted(g, tint, 1.f);
#endif
        g->glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, g_one.frozen);
        glDisable(GL_BLEND);
        glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    } else {
        /* No window-size 3D this frame (a screen without the GPU 3D, the
         * capture, an older frame): the screen as it is, at the DS
         * rectangle, which keeps its own aspect. */
        SDL_Rect d[2];

        memset(d, 0, sizeof(d));
        d[s] = g_one.ds;
        /* around it, black as the game's brightness has it: a fade to
         * white whitens the whole window, not only the DS rectangle (the
         * shown screen's own brightness, set every frame) */
        g_frame_clear = g_one.no_fade ? 0.f : g_one.fill[s & 1];
        {
            int vy = g_vp_y;

            if (blur) {
                g_vp_y = 0;             /* into the blur target */
            }
            draw_frame(g, out_w, out_h, d);
            g_vp_y = vy;
        }
        g_frame_clear = 0.f;
    }
    if (blur) {
        one_blur(g, out_w, out_h);
    }
}

/* The small copies of the world: the window at half its size first (each pixel the mean of four), then a part of that
 * in every rectangle.  Without glBlitFramebuffer (OpenGL ES 2.0) there are none, and the world shows there as it is. */
static void one_insets(EidosGl *g, int out_w, int out_h)
{
    const int hw = out_w / 2, hh = out_h / 2;
    int i;

    if (g_one.n_inset == 0 || g->glBlitFramebuffer == NULL || hw < 1 || hh < 1 || one_bind_target(g, 0, hw, hh) != 0) {
        return;
    }
    g->glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, g_one.fbo);
    g->glBlitFramebuffer(0, 0, out_w, out_h, 0, 0, hw, hh, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    g->glBindFramebuffer(GL_READ_FRAMEBUFFER, g_one.fbo);
    g->glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    for (i = 0; i < g_one.n_inset; i++) {
        const SDL_Rect *d = &g_one.inset[i], *s = &g_one.inset_src[i];

        /* (GL's rows count from the bottom) */
        g->glBlitFramebuffer(s->x / 2, hh - (s->y + s->h) / 2, (s->x + s->w) / 2, hh - s->y / 2,
                             d->x, out_h - d->y - d->h, d->x + d->w, out_h - d->y, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    }
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

static void one_canvas(EidosGl *g, int n, int out_w, int out_h)
{
    const SDL_Rect *r = &g_one.crect[n];

    if (g_one.progu == 0 || g_one.ctex[n] == 0 || g_one.cw[n] <= 0 || g_one.ch[n] <= 0 ||
        r->w <= 0 || r->h <= 0) {
        return;
    }
    glViewport(0, 0, out_w, out_h);
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g_one.progu);
    g->glUniform1i(g_one.u_ctex, 0);
    g->glUniform4f(g_one.u_rect, ndc_x(r->x, out_w), ndc_y(r->y + r->h, out_h),
                   ndc_x(r->x + r->w, out_w), ndc_y(r->y, out_h));
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_one.ctex[n]);
    glEnable(GL_BLEND);
    /* the canvas is straight RGBA (engine/ui/kit.c): a pixel fading out
     * keeps its colour and loses its alpha, so it is weighed by its alpha
     * here, or a fading panel would brighten toward white */
    g->glBlendFuncSeparate(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA, GL_ONE,
                           GL_ONE_MINUS_SRC_ALPHA);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_BLEND);
}

/*
 * The one-screen layout with no world because there is no GPU 3D (the DS
 * screens stand in for the world; with the GPU 3D a view without a world
 * is a screen of its own and keeps the DS screens).  The field's picture is kept as one_world keeps the world's
 * (EidosUiView.keep_world), and an app over the field
 * (EidosUiView.hold_world) shows that picture, blurred as the app asks,
 * not the app's own DS screens behind its modal; a plain dark ground when
 * no picture was kept.
 */
static void one_keep_screens(int out_w, int out_h)
{
    if (g_one.frozen == 0) {
        glGenTextures(1, &g_one.frozen);
    }
    glBindTexture(GL_TEXTURE_2D, g_one.frozen);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, out_w, out_h, 0);
    g_one.fw = out_w;
    g_one.fh = out_h;
    g_one.frozen_ok = 1;
}

static void one_held(EidosGl *g, int out_w, int out_h)
{
    int frozen = g_one.frozen_ok && g_one.frozen != 0 && g_one.fw == out_w && g_one.fh == out_h;
    int blur = g_one.blur && g_one.progb != 0;

    if (!frozen || g_one.progb == 0) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, out_w, out_h);
        glClearColor(0.04f, 0.04f, 0.05f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        return;
    }
    if (blur && one_bind_target(g, 0, out_w, out_h) != 0) {
        blur = 0;
    }
    if (!blur) {
        g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glViewport(0, 0, out_w, out_h);
    }
    g->glBindVertexArray(g->vao);
    g->glUseProgram(g_one.progb);
    g->glUniform1i(g_one.b_src, 0);
    g->glUniform4f(g_one.b_rect, -1.f, -1.f, 1.f, 1.f);
    g->glUniform2f(g_one.b_win, (float)out_w, (float)out_h);
    g->glUniform2f(g_one.b_dir, 0.f, 0.f);
    g->glUniform1f(g_one.b_tint, 1.f);
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, g_one.frozen);
    glDisable(GL_BLEND);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    if (blur) {
        one_blur(g, out_w, out_h);
    }
}

/* One frame: the layout's picture, or the two screens as ever. */
static void draw_scene(EidosGl *g, int out_w, int out_h, const SDL_Rect dst[2])
{
    if (g == NULL || out_w <= 0 || out_h <= 0) {
        return;
    }
    if (!g_one.on) {
        draw_frame(g, out_w, out_h, dst);
        return;
    }
    if (g_one.world) {
        int b = g_one.bottom > 0 && g_one.bottom < out_h / 2 ? g_one.bottom : 0;

        if (b > 0) {
            /* the strip under the world, which the hint bar covers */
            g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, out_w, out_h);
            glClearColor(0.f, 0.f, 0.f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
        }
        if (g_one.has_box && !g_one.blur && g_one.box.x < out_w && g_one.box.y < out_h) {
            /* the world in its box: GL's rows count from the bottom (below 0 where the box goes on past it: EidosUiView.down) */
            g_vp_x = g_one.box.x;
            g_vp_y = out_h - g_one.box.y - g_one.box.h;
            g_one.frozen_ok = 0;        /* (the kept picture is the whole window's) */
            one_world(g, g_one.box.w, g_one.box.h, dst);
        } else {
            g_vp_y = b;
            one_world(g, out_w, out_h - b, dst);
        }
        g_vp_x = g_vp_y = 0;
        one_insets(g, out_w, out_h);
    } else if (!eidos_gl_has3d(g) && g_one.hold) {
        one_held(g, out_w, out_h);
    } else {
        draw_frame(g, out_w, out_h, dst);
        if (!eidos_gl_has3d(g) && g_one.keep) {
            one_keep_screens(out_w, out_h);
        }
    }
    one_canvas(g, 0, out_w, out_h);
    one_canvas(g, 1, out_w, out_h);
}

/*
 * The present: the two screens and, when the port has one, the run-status
 * panel beside them.  The panel's rectangle is the room the arrangement
 * reserved for it, so it never covers the game; NULL for no panel.
 */
void eidos_gl_present_panel(EidosGl *g, int out_w, int out_h,
                            const SDL_Rect dst[2], const SDL_Rect *panel)
{
    if (g == NULL || out_w <= 0 || out_h <= 0) {
        return;
    }
    {
        /* Debugging aid: EIDOS_GL_STATE=N logs, at the Nth present, the GL
         * state the presenter draws with and the columns a full-window
         * clear in magenta reaches (the frame then shows the clear). */
        static int n, at = -1;

        if (at < 0) {
            const char *e = getenv("EIDOS_GL_STATE");

            at = e != NULL ? atoi(e) : 0;
        }
        if (at > 0 && ++n == at) {
            GLint vp[4] = { 0 }, sc[4] = { 0 }, fbo = 0;
            unsigned char px[4];
            int x, first = -1, last = -1;

            glGetIntegerv(GL_VIEWPORT, vp);
            glGetIntegerv(GL_SCISSOR_BOX, sc);
            glGetIntegerv(0x8CA6 /* GL_DRAW_FRAMEBUFFER_BINDING */, &fbo);
            fprintf(stderr, "eidos: GL state at present %d: out %dx%d, viewport %d %d %d %d, scissor %s %d %d %d %d, "
                    "draw framebuffer %d, screen 0 %dx%d at %d,%d\n", n, out_w, out_h, vp[0], vp[1], vp[2], vp[3],
                    glIsEnabled(GL_SCISSOR_TEST) ? "on" : "off", sc[0], sc[1], sc[2], sc[3], (int)fbo,
                    dst[0].w, dst[0].h, dst[0].x, dst[0].y);
            g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
            glViewport(0, 0, out_w, out_h);
            glClearColor(1.f, 0.f, 1.f, 1.f);
            glClear(GL_COLOR_BUFFER_BIT);
            glPixelStorei(GL_PACK_ALIGNMENT, 1);
            for (x = 0; x < out_w; x += 8) {
                glReadPixels(x, out_h / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
                if (px[0] > 128 && px[2] > 128) {
                    if (first < 0) {
                        first = x;
                    }
                    last = x;
                }
            }
            fprintf(stderr, "eidos: GL state: a full-window clear reaches x %d..%d of %d\n", first, last, out_w);
            /* then the frame as drawn: its lit columns, and the last quad
             * the screens' programs were given */
            draw_scene(g, out_w, out_h, dst);
            first = last = -1;
            for (x = 0; x < out_w; x += 8) {
                int y;

                for (y = out_h / 8; y < out_h; y += out_h / 8) {
                    glReadPixels(x, y, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, px);
                    if (px[0] | px[1] | px[2]) {
                        if (first < 0) {
                            first = x;
                        }
                        last = x;
                        break;
                    }
                }
            }
            {
                GLfloat r[4] = { 0 }, r1[4] = { 0 }, rw[4] = { 0 };
                typedef void (APIENTRY *GetUf)(GLuint, GLint, GLfloat *);
#if defined(__wasm__)
                GetUf get = &glGetUniformfv;    /* an import (plat_gl_int.h) */
#else
                GetUf get = (GetUf)SDL_GL_GetProcAddress("glGetUniformfv");
#endif

                if (get != NULL) {
                    get(g->prog, g->u_rect, r);
                    if (g->prog3 != 0) {
                        get(g->prog3, g->u3_rect, r1);
                    }
                    if (g_one.progw != 0) {
                        get(g_one.progw, g_one.w_rect, rw);
                    }
                }
                fprintf(stderr, "eidos: GL state: the frame lights x %d..%d; rect %.3f %.3f %.3f %.3f, "
                        "3D rect %.3f %.3f %.3f %.3f, world rect %.3f %.3f %.3f %.3f, one %d world %d\n",
                        first, last, r[0], r[1], r[2], r[3], r1[0], r1[1], r1[2], r1[3], rw[0], rw[1], rw[2], rw[3],
                        g_one.on, g_one.world);
            }
            eidos_gl_swap(g);
            return;
        }
    }
    draw_scene(g, out_w, out_h, dst);
    if (!g_one.on) {
        draw_panel(g, out_w, out_h, panel);
    }
    gl_debug_dump(out_w, out_h);
    eidos_gl_swap(g);
}

#if defined(EIDOS_FPS_COUNTER) && !defined(EIDOS_PS4)
/* The pictures shown in the last half second, as pictures a second (the setting Display > FPS counter): pictures, not the
 * game's steps, since a slow game skips pictures to keep its speed.  Counted on the thread that shows them. */
unsigned long long bw_clock_ns(void);        /* sdk/plat_thread.h */

static volatile int g_fps;

int eidos_shown_fps(void);

int eidos_shown_fps(void)
{
    return g_fps;
}

static void fps_frame(void)
{
    static unsigned long long since;
    static unsigned n;
    const unsigned long long now = bw_clock_ns();

    n++;
    if (since == 0 || now - since >= 500000000u) {
        g_fps = since == 0 ? 0 : (int)((n * 1000000000ull + (now - since) / 2u) / (now - since));
        since = now;
        n = 0;
    }
}
#endif

/* The swap.  With VSync on it blocks until the vblank: that time is the
 * pacing's, so the profile counts it as the wait, not as the frame's work
 * (the SDL3 GPU backend waits in the same place the clock does).  With
 * VSync off a slow swap is the GPU's work and stays in the present. */
void eidos_gl_swap(EidosGl *g)
{
#if defined(EIDOS_FPS_COUNTER) && !defined(EIDOS_PS4)
    fps_frame();
#endif
#if defined(__vita__)
#define GL_SWAP(g) ((void)(g), vglSwapBuffers(GL_FALSE))
#else
#define GL_SWAP(g) SDL_GL_SwapWindow((g)->window)
#endif
    if (gl_vsync_on()) {
        unsigned long long t = eidos_prof_begin();

        GL_SWAP(g);
        eidos_prof_end(EIDOS_PROF_WAIT, t);
        return;
    }
    GL_SWAP(g);
#undef GL_SWAP
}

/* The two screens alone: the panel is the port's own, and a caller that
 * has none says so with a NULL rectangle. */
void eidos_gl_present(EidosGl *g, int out_w, int out_h, const SDL_Rect dst[2])
{
    eidos_gl_present_panel(g, out_w, out_h, dst, NULL);
}

int eidos_gl_grab(EidosGl *g, int out_w, int out_h, const SDL_Rect dst[2],
                  unsigned char *rgb)
{
    unsigned char *raw;
    int y;

    if (g == NULL || rgb == NULL || out_w <= 0 || out_h <= 0) {
        return -1;
    }
    raw = (unsigned char *)malloc((size_t)out_w * (size_t)out_h * 4u);
    if (raw == NULL) {
        return -1;
    }
    while (glGetError() != GL_NO_ERROR) {
        /* (an older error is not this read's: the answer below is) */
    }
    draw_scene(g, out_w, out_h, dst);      /* not swapped: only read */
#if !defined(__vita__)
    /* (vitaGL knows only GL_UNPACK_ROW_LENGTH here and raises an error for
     * any other, which failed every picture on the Vita; 4 is the default) */
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
#endif
    glReadPixels(0, 0, out_w, out_h, GL_RGBA, GL_UNSIGNED_BYTE, raw);
    for (y = 0; y < out_h; y++) {          /* GL rows run bottom-up */
        const unsigned char *src = raw + (size_t)(out_h - 1 - y) * (size_t)out_w * 4u;
        unsigned char *d = rgb + (size_t)y * (size_t)out_w * 3u;
        int x;

        for (x = 0; x < out_w; x++) {
            d[x * 3 + 0] = src[x * 4 + 0];
            d[x * 3 + 1] = src[x * 4 + 1];
            d[x * 3 + 2] = src[x * 4 + 2];
        }
    }
    free(raw);
    return glGetError() == GL_NO_ERROR ? 0 : -1;
}
