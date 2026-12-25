/*
 * engine/platform/plat_gl_view.c -- drawing straight into a window with
 * OpenGL, for a tool that lays 3D pictures, sprites and an interface
 * canvas over each other (tools/spot-editor): the 3D picture stays a GPU
 * texture (no read back), the sprites are textures, the canvas is one
 * texture drawn on top.
 */

#include <stdlib.h>
#include <string.h>

#include "plat_gl_int.h"

static const char *k_vs_view =
    "#version 330 core\n"
    "uniform vec4 rect;\n"            /* x0 y0 x1 y1, NDC                  */
    "uniform vec4 uvr;\n"             /* u0 v0 u1 v1                       */
    "out vec2 uv;\n"
    "void main() {\n"
    "    vec2 c = vec2(float(gl_VertexID & 1), float((gl_VertexID >> 1) & 1));\n"
    "    uv = mix(uvr.xy, uvr.zw, c);\n"
    "    gl_Position = vec4(mix(rect.xy, rect.zw, c), 0.0, 1.0);\n"
    "}\n";

/* mode 0: a premultiplied 3D picture, its clear pixels left out and the rest
 * shown opaque and unpremultiplied (what eidos_gl_read3d gives the CPU);
 * mode 1: a straight sprite, its clear pixels left out, the rest opaque;
 * mode 2: a straight canvas, blended by its alpha;
 * mode 3: a straight sprite as mode 1, its colours faded fx.a of the way to
 * fx.rgb and blended at `alpha` (eidos_gl_view_draw_fx);
 * mode 4: a premultiplied 3D picture laid over a sprite (eidos_gl_view_draw_front): its opaque pixels as mode 0,
 * its see-through ones blended, and only where the sprite (mask, in the window rectangle mrect) has a pixel */
static const char *k_fs_view =
    "#version 330 core\n"
    "uniform sampler2D tex;\n"
    "uniform int mode;\n"
    "uniform vec4 fx;\n"
    "uniform float alpha;\n"
    "uniform sampler2D mask;\n"
    "uniform vec4 mrect;\n"
    "uniform float winh;\n"
    "uniform int strict;\n"
    "uniform vec4 rl_ldyn;\n"
    "uniform vec4 rl_lcal;\n"
    "uniform vec4 rl_light;\n"
    "uniform vec4 rl_shadow;\n"
    "uniform vec4 rl_deep;\n"
    "uniform vec4 rl_rim;\n"
    "in vec2 uv;\n"
    "out vec4 color;\n"
    "void main() {\n"
    "    vec4 c = texture(tex, uv);\n"
    "    if (mode == 2) { color = c; return; }\n"
    "    if (c.a <= 0.0) discard;\n"
    "    if (mode == 5) {\n"
    "        vec4 nrm_ao = texture(mask, uv);\n"
    "        int mc = int(nrm_ao.a * 255.0 + 0.5);\n"
    "        if (mc >= 220) { color = vec4(c.rgb, 1.0); return; }\n"
    "        if (mc >= 144) { color = vec4(c.rgb * mix(vec3(1.0), rl_light.rgb, 0.35), 1.0); return; }\n"
    "        float luma = dot(c.rgb, vec3(0.299, 0.587, 0.114));\n"
    "        if (luma < 0.14) { color = vec4(c.rgb * mix(vec3(1.0), rl_light.rgb, 0.25), 1.0); return; }\n"
    "        vec2 nxy = nrm_ao.rg * 2.0 - 1.0;\n"
    "        float nz = sqrt(max(0.0, 1.0 - dot(nxy, nxy)));\n"
    "        vec3 N = normalize(vec3(nxy, nz));\n"
    "        float ao = nrm_ao.b;\n"
    "        float w_match = rl_ldyn.w;\n"
    "        float ao_w = rl_lcal.w;\n"
    "        float s_hyb = w_match * dot(N, rl_lcal.xyz) + (1.0 - w_match) * dot(N, rl_ldyn.xyz);\n"
    "        float shade = s_hyb * ((1.0 - ao_w) + ao_w * ao);\n"
    "        vec3 l_eff = normalize(w_match * rl_lcal.xyz + (1.0 - w_match) * rl_ldyn.xyz);\n"
    "        float t_mid = 0.02 + 0.76 * l_eff.z;\n"
    "        float t_deep = max(0.06, t_mid - 0.25);\n"
    "        float t_catch = min(0.93, t_mid + 0.22);\n"
    "        vec3 tint = shade >= t_mid ? (rl_light.rgb * rl_light.w)\n"
    "                  : (shade >= t_deep ? rl_shadow.rgb : rl_deep.rgb);\n"
    "        if (mc >= 80 && shade >= t_catch) { tint *= 1.08; }\n"
    "        vec3 res = c.rgb * tint;\n"
    "        if (rl_rim.w > 0.001) {\n"
    "            ivec2 tsz = textureSize(tex, 0);\n"
    "            ivec2 tc = clamp(ivec2(floor(uv * vec2(tsz))), ivec2(0), tsz - ivec2(1));\n"
    "            bool sil = (tc.x < 2 || tc.y < 2 || tc.x >= tsz.x - 2 || tc.y >= tsz.y - 2)\n"
    "                || texelFetch(tex, tc + ivec2(2, 0), 0).a <= 0.0\n"
    "                || texelFetch(tex, tc - ivec2(2, 0), 0).a <= 0.0\n"
    "                || texelFetch(tex, tc + ivec2(0, 2), 0).a <= 0.0\n"
    "                || texelFetch(tex, tc - ivec2(0, 2), 0).a <= 0.0;\n"
    "            if (sil) { res = mix(res, res * rl_rim.rgb + rl_rim.rgb * 0.18, rl_rim.w); }\n"
    "        }\n"
    "        color = vec4(clamp(res, 0.0, 1.0), 1.0);\n"
    "        return;\n"
    "    }\n"
    "    if (mode == 4) {\n"
    "        /* (strict: the opaque pixels too only on the sprite's own pixels, as the game lays the map over a\n"
    "           sprite only where the sprite is; BMAP_FRONT_SPRITE_ONLY=0: over the sprite's whole box) */\n"
    "        if (c.a >= 0.999 && strict == 0) { color = vec4(c.rgb / c.a, 1.0); return; }\n"
    "        if (mrect.z <= mrect.x || mrect.w <= mrect.y) discard;\n"
    "        vec2 m = (vec2(gl_FragCoord.x, winh - gl_FragCoord.y) - mrect.xy) / (mrect.zw - mrect.xy);\n"
    "        if (m.x < 0.0 || m.y < 0.0 || m.x > 1.0 || m.y > 1.0 || texture(mask, m).a <= 0.0) discard;\n"
    "        if (c.a >= 0.999) { color = vec4(c.rgb / c.a, 1.0); return; }\n"
    "        color = c;\n"
    "        return;\n"
    "    }\n"
    "    if (mode == 3) { color = vec4(mix(c.rgb, fx.rgb, fx.a), alpha); return; }\n"
    "    color = vec4(mode == 0 ? c.rgb / c.a : c.rgb, 1.0);\n"
    "}\n";

typedef struct GlView {
    GLuint prog, vao;
    GLint u_rect, u_uvr, u_tex, u_mode, u_fx, u_alpha, u_mask, u_mrect, u_winh, u_strict;
    GLint u_rl_ldyn, u_rl_lcal, u_rl_light, u_rl_shadow, u_rl_deep, u_rl_rim;
    int win_w, win_h;
    int failed;
} GlView;

static GlView g_view;

static int view_init(EidosGl *g)
{
    GlView *v = &g_view;

    if (v->prog != 0 || v->failed) {
        return v->prog != 0 ? 0 : -1;
    }
    v->prog = eidos_gl_compile_program(g, k_vs_view, k_fs_view);
    if (v->prog == 0) {
        v->failed = 1;
        return -1;
    }
    v->u_rect = g->glGetUniformLocation(v->prog, "rect");
    v->u_uvr = g->glGetUniformLocation(v->prog, "uvr");
    v->u_tex = g->glGetUniformLocation(v->prog, "tex");
    v->u_mode = g->glGetUniformLocation(v->prog, "mode");
    v->u_fx = g->glGetUniformLocation(v->prog, "fx");
    v->u_alpha = g->glGetUniformLocation(v->prog, "alpha");
    v->u_mask = g->glGetUniformLocation(v->prog, "mask");
    v->u_mrect = g->glGetUniformLocation(v->prog, "mrect");
    v->u_winh = g->glGetUniformLocation(v->prog, "winh");
    v->u_strict = g->glGetUniformLocation(v->prog, "strict");
    v->u_rl_ldyn = g->glGetUniformLocation(v->prog, "rl_ldyn");
    v->u_rl_lcal = g->glGetUniformLocation(v->prog, "rl_lcal");
    v->u_rl_light = g->glGetUniformLocation(v->prog, "rl_light");
    v->u_rl_shadow = g->glGetUniformLocation(v->prog, "rl_shadow");
    v->u_rl_deep = g->glGetUniformLocation(v->prog, "rl_deep");
    v->u_rl_rim = g->glGetUniformLocation(v->prog, "rl_rim");
    eidos_gl_quad_vao(g, &v->vao);
    return 0;
}

static GLuint tex_new(void)
{
    GLuint t;

    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

unsigned eidos_gl_view_keep3d(EidosGl *g, unsigned tex, int w, int h)
{
    GLuint t = (GLuint)tex;

    if (g == NULL || g->fb[0].w != w || g->fb[0].h != h) {
        return tex;
    }
    if (t == 0) {
        t = tex_new();
    }
    glBindTexture(GL_TEXTURE_2D, t);
    g->glBindFramebuffer(GL_FRAMEBUFFER, g->fb[0].fbo);
    glCopyTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 0, 0, w, h, 0);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return (unsigned)t;
}

unsigned eidos_gl_view_upload(EidosGl *g, unsigned tex, const unsigned char *rgba, int w, int h, int same_size)
{
    GLuint t = (GLuint)tex;

    (void)g;
    if (rgba == NULL || w <= 0 || h <= 0) {
        return tex;
    }
    if (t == 0) {
        t = tex_new();
        same_size = 0;
    }
    glBindTexture(GL_TEXTURE_2D, t);
    glPixelStorei(GL_UNPACK_ALIGNMENT, 4);
    if (same_size) {
        glTexSubImage2D(GL_TEXTURE_2D, 0, 0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    } else {
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    }
    return (unsigned)t;
}

void eidos_gl_view_free(EidosGl *g, unsigned tex)
{
    GLuint t = (GLuint)tex;

    (void)g;
    if (t != 0) {
        glDeleteTextures(1, &t);
    }
}

void eidos_gl_view_begin(EidosGl *g, int win_w, int win_h, unsigned rgb)
{
    if (g == NULL) {
        return;
    }
    (void)view_init(g);
    g_view.win_w = win_w;
    g_view.win_h = win_h;
    eidos_gl_make_current(g);
    g->glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, win_w, win_h);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_CULL_FACE);
    glClearColor((float)((rgb >> 16) & 255u) / 255.0f, (float)((rgb >> 8) & 255u) / 255.0f,
                 (float)(rgb & 255u) / 255.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

static float g_fx[4], g_alpha = 1.0f;
static unsigned g_mask_tex;         /* mode 4: the sprite's picture, 0 none */
static float g_mrect[4];            /* ... and its rectangle of the window (x0 y0 x1 y1, top down) */
static float g_rl_ldyn[4], g_rl_lcal[4], g_rl_light[4], g_rl_shadow[4], g_rl_deep[4], g_rl_rim[4];

void eidos_gl_view_draw_relight(EidosGl *g, unsigned alb_tex, unsigned nrm_tex, int x, int y, int w, int h,
                                const int *clip, const float ldyn[4], const float lcal[4], const float light[4],
                                const float shadow[4], const float deep[4], const float rim[4])
{
    memcpy(g_rl_ldyn, ldyn, sizeof g_rl_ldyn);
    memcpy(g_rl_lcal, lcal, sizeof g_rl_lcal);
    memcpy(g_rl_light, light, sizeof g_rl_light);
    memcpy(g_rl_shadow, shadow, sizeof g_rl_shadow);
    memcpy(g_rl_deep, deep, sizeof g_rl_deep);
    memcpy(g_rl_rim, rim, sizeof g_rl_rim);
    g_mask_tex = nrm_tex;
    eidos_gl_view_draw(g, alb_tex, 5, x, y, w, h, 0, clip);
    g_mask_tex = 0;
}

void eidos_gl_view_draw_front(EidosGl *g, unsigned tex, int x, int y, int w, int h, const int *clip, unsigned sprite_tex,
                              int sx, int sy, int sw, int sh)
{
    g_mask_tex = sprite_tex;
    g_mrect[0] = (float)sx;
    g_mrect[1] = (float)sy;
    g_mrect[2] = sprite_tex != 0 ? (float)(sx + sw) : (float)sx;
    g_mrect[3] = sprite_tex != 0 ? (float)(sy + sh) : (float)sy;
    eidos_gl_view_draw(g, tex, 4, x, y, w, h, 1, clip);
    g_mask_tex = 0;
}

void eidos_gl_view_draw_fx(EidosGl *g, unsigned tex, int x, int y, int w, int h, const int *clip, const float fade[4],
                           float alpha)
{
    int i;

    for (i = 0; i < 4; i++) {
        g_fx[i] = fade[i];
    }
    g_alpha = alpha;
    eidos_gl_view_draw(g, tex, 3, x, y, w, h, 0, clip);
}

void eidos_gl_view_draw(EidosGl *g, unsigned tex, int mode, int x, int y, int w, int h, int flip,
                        const int *clip)
{
    GlView *v = &g_view;
    float W = (float)v->win_w, H = (float)v->win_h;

    if (g == NULL || tex == 0 || v->prog == 0 || w <= 0 || h <= 0 || W <= 0.0f || H <= 0.0f) {
        return;
    }
    if (clip != NULL) {
        glEnable(GL_SCISSOR_TEST);
        glScissor(clip[0], v->win_h - (clip[1] + clip[3]), clip[2], clip[3]);
    } else {
        glDisable(GL_SCISSOR_TEST);
    }
    if (mode == 2 || mode == 3) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    } else if (mode == 4) {
        glEnable(GL_BLEND);
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);    /* (the picture is premultiplied) */
    } else {
        glDisable(GL_BLEND);
    }
    g->glUseProgram(v->prog);
    g->glUniform4f(v->u_rect, (float)x / W * 2.0f - 1.0f, 1.0f - (float)y / H * 2.0f,
                   (float)(x + w) / W * 2.0f - 1.0f, 1.0f - (float)(y + h) / H * 2.0f);
    /* a top-down picture's first row at the top; a GL target's (flip) at the bottom */
    if (flip) {
        g->glUniform4f(v->u_uvr, 0.0f, 1.0f, 1.0f, 0.0f);
    } else {
        g->glUniform4f(v->u_uvr, 0.0f, 0.0f, 1.0f, 1.0f);
    }
    g->glUniform1i(v->u_mode, mode);
    if (mode == 3) {
        g->glUniform4f(v->u_fx, g_fx[0], g_fx[1], g_fx[2], g_fx[3]);
        g->glUniform1f(v->u_alpha, g_alpha);
    }
    if (mode == 5) {
        g->glUniform4fv(v->u_rl_ldyn, 1, g_rl_ldyn);
        g->glUniform4fv(v->u_rl_lcal, 1, g_rl_lcal);
        g->glUniform4fv(v->u_rl_light, 1, g_rl_light);
        g->glUniform4fv(v->u_rl_shadow, 1, g_rl_shadow);
        g->glUniform4fv(v->u_rl_deep, 1, g_rl_deep);
        g->glUniform4fv(v->u_rl_rim, 1, g_rl_rim);
        g->glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, (GLuint)(g_mask_tex != 0 ? g_mask_tex : tex));
        g->glUniform1i(v->u_mask, 1);
    }
    if (mode == 4) {
        g->glUniform4f(v->u_mrect, g_mrect[0], g_mrect[1], g_mrect[2], g_mrect[3]);
        g->glUniform1f(v->u_winh, H);
        {
            const char *e = getenv("BMAP_FRONT_SPRITE_ONLY");

            g->glUniform1i(v->u_strict, e == NULL || e[0] != '0');
        }
        g->glActiveTexture(GL_TEXTURE1);
        glBindTexture(GL_TEXTURE_2D, (GLuint)(g_mask_tex != 0 ? g_mask_tex : tex));
        g->glUniform1i(v->u_mask, 1);
    }
    g->glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    g->glUniform1i(v->u_tex, 0);
    g->glBindVertexArray(v->vao);
    glDrawArrays(GL_TRIANGLE_STRIP, 0, 4);
    glDisable(GL_SCISSOR_TEST);
    glDisable(GL_BLEND);
}

int eidos_gl_view_read(EidosGl *g, unsigned char *rgba)
{
    int y, w = g_view.win_w, h = g_view.win_h;
    unsigned char *row;

    if (g == NULL || rgba == NULL || w <= 0 || h <= 0) {
        return -1;
    }
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGBA, GL_UNSIGNED_BYTE, rgba);
    row = (unsigned char *)malloc((size_t)w * 4u);
    for (y = 0; row != NULL && y < h / 2; y++) {
        unsigned char *a = rgba + (size_t)y * (size_t)w * 4u, *b = rgba + (size_t)(h - 1 - y) * (size_t)w * 4u;

        memcpy(row, a, (size_t)w * 4u);
        memcpy(a, b, (size_t)w * 4u);
        memcpy(b, row, (size_t)w * 4u);
    }
    free(row);
    return 0;
}

void eidos_gl_view_end(EidosGl *g)
{
    if (g != NULL) {
        eidos_gl_dump_frame(g_view.win_w, g_view.win_h);    /* (EIDOS_GL_DUMP: a test's picture) */
        eidos_gl_swap(g);
    }
}
