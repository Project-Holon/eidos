/*
 * engine/platform/plat_gl_int.h -- the GPU presenter's private state, shared
 * by plat_gl.c (screens) and plat_gl3d.c (the 3D rasteriser).
 */
#ifndef EIDOS_PLAT_GL_INT_H
#define EIDOS_PLAT_GL_INT_H

#if defined(__wasm__)
/* The wasm32 build: every GL entry point is an import the host program
 * answers (tools/wasm_gl_imports.py), so the prototypes are declared and
 * the loader (plat_gl.c) takes their addresses. */
#define GL_GLEXT_PROTOTYPES 1
#endif
#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>

#include "plat_gl.h"
#include "plat_gpu.h"

#ifndef GL_CLAMP_TO_EDGE
#define GL_CLAMP_TO_EDGE 0x812F
#endif

#define GL_FUNCS(X) \
    X(PFNGLCREATESHADERPROC, glCreateShader) \
    X(PFNGLSHADERSOURCEPROC, glShaderSource) \
    X(PFNGLCOMPILESHADERPROC, glCompileShader) \
    X(PFNGLGETSHADERIVPROC, glGetShaderiv) \
    X(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog) \
    X(PFNGLCREATEPROGRAMPROC, glCreateProgram) \
    X(PFNGLATTACHSHADERPROC, glAttachShader) \
    X(PFNGLLINKPROGRAMPROC, glLinkProgram) \
    X(PFNGLGETPROGRAMIVPROC, glGetProgramiv) \
    X(PFNGLGETPROGRAMINFOLOGPROC, glGetProgramInfoLog) \
    X(PFNGLUSEPROGRAMPROC, glUseProgram) \
    X(PFNGLDELETESHADERPROC, glDeleteShader) \
    X(PFNGLDELETEPROGRAMPROC, glDeleteProgram) \
    X(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation) \
    X(PFNGLUNIFORM1IPROC, glUniform1i) \
    X(PFNGLUNIFORM1IVPROC, glUniform1iv) \
    X(PFNGLUNIFORM1FPROC, glUniform1f) \
    X(PFNGLUNIFORM2FPROC, glUniform2f) \
    X(PFNGLUNIFORM2IPROC, glUniform2i) \
    X(PFNGLUNIFORM4FPROC, glUniform4f) \
    X(PFNGLUNIFORM4IPROC, glUniform4i) \
    X(PFNGLUNIFORM3FVPROC, glUniform3fv) \
    X(PFNGLUNIFORM4FVPROC, glUniform4fv) \
    X(PFNGLUNIFORM1FVPROC, glUniform1fv) \
    X(PFNGLGENVERTEXARRAYSPROC, glGenVertexArrays) \
    X(PFNGLBINDVERTEXARRAYPROC, glBindVertexArray) \
    X(PFNGLDELETEVERTEXARRAYSPROC, glDeleteVertexArrays) \
    X(PFNGLACTIVETEXTUREPROC, glActiveTexture) \
    X(PFNGLGENFRAMEBUFFERSPROC, glGenFramebuffers) \
    X(PFNGLBINDFRAMEBUFFERPROC, glBindFramebuffer) \
    X(PFNGLFRAMEBUFFERTEXTURE2DPROC, glFramebufferTexture2D) \
    X(PFNGLCHECKFRAMEBUFFERSTATUSPROC, glCheckFramebufferStatus) \
    X(PFNGLDELETEFRAMEBUFFERSPROC, glDeleteFramebuffers) \
    X(PFNGLGENRENDERBUFFERSPROC, glGenRenderbuffers) \
    X(PFNGLBINDRENDERBUFFERPROC, glBindRenderbuffer) \
    X(PFNGLRENDERBUFFERSTORAGEPROC, glRenderbufferStorage) \
    X(PFNGLFRAMEBUFFERRENDERBUFFERPROC, glFramebufferRenderbuffer) \
    X(PFNGLDELETERENDERBUFFERSPROC, glDeleteRenderbuffers) \
    X(PFNGLGENBUFFERSPROC, glGenBuffers) \
    X(PFNGLBINDBUFFERPROC, glBindBuffer) \
    X(PFNGLBUFFERDATAPROC, glBufferData) \
    X(PFNGLBUFFERSUBDATAPROC, glBufferSubData) \
    X(PFNGLDELETEBUFFERSPROC, glDeleteBuffers) \
    X(PFNGLVERTEXATTRIBPOINTERPROC, glVertexAttribPointer) \
    X(PFNGLENABLEVERTEXATTRIBARRAYPROC, glEnableVertexAttribArray) \
    X(PFNGLDISABLEVERTEXATTRIBARRAYPROC, glDisableVertexAttribArray) \
    X(PFNGLMAPBUFFERPROC, glMapBuffer) \
    X(PFNGLUNMAPBUFFERPROC, glUnmapBuffer) \
    X(PFNGLBLENDFUNCSEPARATEPROC, glBlendFuncSeparate)

/* The entry points only the GPU 2D and 3D paths and the scene-change blend
 * use.  Every desktop and phone driver has them; the Vita's vitaGL has none
 * of them, and there the presenter runs without those paths. */
#define GL_FUNCS_OPT(X) \
    X(PFNGLRENDERBUFFERSTORAGEMULTISAMPLEPROC, glRenderbufferStorageMultisample) \
    X(PFNGLBLITFRAMEBUFFERPROC, glBlitFramebuffer) \
    X(PFNGLBLENDCOLORPROC, glBlendColor) \
    X(PFNGLDRAWBUFFERSPROC, glDrawBuffers) \
    X(PFNGLCOLORMASKIPROC, glColorMaski) \
    X(PFNGLCLEARBUFFERFVPROC, glClearBufferfv) \
    X(PFNGLCLEARBUFFERUIVPROC, glClearBufferuiv) \
    X(PFNGLUNIFORM1UIPROC, glUniform1ui)

typedef struct GlFb {
    GLuint fbo, color, depth;     /* depth: a DEPTH24_STENCIL8 texture (the
                                     Vita: a renderbuffer, and no pid)      */
    GLuint pid;                   /* R8UI: 0x80 | polygon ID of an opaque pixel,
                                     else the clear plane's ID (edge marking) */
    GLuint post_fbo, color2;      /* the edge-marking pass writes here      */
    int w, h;
    GLuint ms_fbo, ms_color, ms_depth, ms_id;   /* the multisampled target (anti-aliasing) */
    int ms_w, ms_h;
} GlFb;

struct EidosGl {
    EidosGpu base;              /* first: the backend's head (plat_gpu.h) */
    SDL_Window *window;
    SDL_GLContext ctx;
#define X(T, N) T N;
    GL_FUNCS(X)
    GL_FUNCS_OPT(X)
#undef X

    /* the screen presenter */
    GLuint prog;
    GLuint vao;
    GLuint quad_vbo;               /* the quad's corners, where a shader
                                      cannot use gl_VertexID (the Vita) */
    GLint u_rect, u_tex, u_texsize, u_dstsize;
    GLuint tex[2];
    int tw[2], th[2];

    /* the 3D composite (a screen whose 3D layer the GPU draws) */
    GLuint prog3;
    GLint u3_rect, u3_tex, u3_behind, u3_g3d, u3_texsize, u3_dstsize,
          u3_bmode, u3_bfac, u3_dil, u3_zero, u3_hasz, u3_sent;
    int s3d;                       /* screen index, -1 none                */
    int s3d2;                      /* the screen whose 3D the 2D shader
                                      composes (phase 3), -1 none          */
    int s3d2_w, s3d2_h;            /* ... and the size it is shown at      */
    int s3d_from2d;                /* s3d's screens come from the 2D shader; 2: the 3D alone is shown */
    int edge_mode;                 /* outlines: 0 off, 1 thin, 2 DS pixel  */
    GLuint behind_tex;
    GLuint zero_tex;               /* the screen with a black 3D layer, or 0 */
    int has_zero;                  /* zero_tex holds this frame's          */
    /* what the pictures sent hold (plat_gl.c send_picture): the two
     * screens, behind_tex, zero_tex, the canvas and the layer over it */
    struct EidosGlSent {
        unsigned char *px;
        size_t size;
        int w, h, ok;              /* ok 0: the texture was written another way */
    } sent[6];
    GLuint side_tex;               /* the screen's continuation past its right
                                      edge (the world's wide_bg), or 0      */
    int has_side;                  /* side_tex holds this frame's          */
    int side_want;                 /* the world asks for it (one_set)      */
    int behind_w, behind_h;
    int bmode;                     /* master brightness: 0 off, 1 up, 2 down */
    float bfac;                    /* 0..1                                  */
    int dilate;                    /* mask dilated by a pixel (1) or exact (0) */

    /* the high-resolution display capture (eidos_gl_capture) */
    GLuint progc;
    GLint uc_rect, uc_a, uc_b, uc_eva, uc_evb, uc_bflip, uc_mode, uc_bmode,
          uc_bfac;
    GLuint cap_fbo, capa_tex, cap_tex[2], cap_src[3];
    int cap_w, cap_h, cap_cur, cap_valid;
    int cap_screen;                /* screen that shows the capture, -1 none */
    int cap_bmode;
    float cap_bfac;

    /* the 3D rasteriser (plat_gl3d.c) */
    int have3d;
    GLuint p3d;
    GLint u_mode, u_alpha5, u_tex3, u_texture, u_texsize3, u_wrap, u_alpharef,
          u_toon, u_highlight, u_toontab, u_front, u_back, u_wbuf, u_pass, u_zover, u_zref, u_sfog,
          u_id;
    GLint u_cap, u_captex, u_capoff, u_capmap, u_capsx;
    GLint u_sunmap, u_shade, u_lit, u_unit, u_edge, u_mapx, u_mapz, u_faint, u_painted;       /* the sun's shadows (plat_sun.h): only in the programs that draw them */
    /* the wide picture of the field for an effect made from a capture of
     * the screen (eidos_gl_wide_take, plat_gl.c) */
    GLuint wide_tex, wide_fbo;
    float wide_map[4];
    int wide_ok;
    unsigned wide_serial;          /* the snapshot's cap_serial it is for    */
    GLuint pedge;                  /* the edge-marking pass (0: unavailable) */
    GLint ue_col, ue_id, ue_dep, ue_step, ue_cid, ue_cdep, ue_edge, ue_variant;
    GLuint pfog;                   /* the fog pass (0: unavailable)          */
    GLint uf_col, uf_id, uf_dep, uf_fog, uf_table, uf_offset, uf_step,
          uf_aonly, uf_clear;
    GlFb fb[3];                    /* display, DS readback, AA fallback */
    GLint integer_samples;
    int es;                        /* OpenGL ES (a phone): no 2x fallback AA */
    unsigned read_serial;          /* snapshot serial last read back         */
    GLuint pbo;                    /* async readback target                  */
    int pbo_pending;               /* a readback is in flight in the pbo     */
    int read_valid;
    GLuint vbo3, vao3;
    GLuint vao3n;           /* vao3 without the polygons' ranges (plat_gl3d.c) */
    GLint u_range;
    GLuint *gtex;
    unsigned n_gtex, cap_gtex;
    unsigned *gtex_key;            /* per GL texture: what it holds (w, h and
                                      a hash of the texels), so an unchanged
                                      texture is not uploaded again          */
    unsigned tex_serial;           /* snapshot whose textures are uploaded   */
    int tex_serial_valid;
    unsigned fb0_serial;           /* snapshot already rendered into fb[0]   */
    int fb0_valid, fb0_w, fb0_h, fb0_edge, fb0_look;
    float *vtx;
    size_t cap_vtx;
};

/* plat_gl3d.c */
int eidos_gl3d_init(EidosGl *g);
/* plat_gl.c: copy the field's wide picture for the capture just made
 * (EidosGl.wide_tex, wide_map); 0 when there is one. */
int eidos_gl_wide_take(EidosGl *g);
void eidos_gl3d_destroy(EidosGl *g);
GLuint eidos_gl_compile_program(EidosGl *g, const char *vs, const char *fs);
#if defined(__vita__)
/* The same for two sources that are OpenGL ES 2.0's GLSL as written
 * (plat_gl_es2.h, plat_gl3d_es2.h), the attributes bound to locations 0, 1,
 * ... in order. */
GLuint eidos_gl_compile_es2(EidosGl *g, const char *vsrc, const char *fsrc, const char *const *attribs,
                            unsigned n_attribs);
#endif
/* One of a program's integer switches (not a sampler).  The Vita's shaders
 * hold them as floats (plat_gl_es2.h, plat_gl3d_es2.h): integer uniforms
 * were stored wrong there once several were set. */
#if defined(__vita__)
#define GL_SWITCH(g, loc, v) (g)->glUniform1f((loc), (GLfloat)(v))
#else
#define GL_SWITCH(g, loc, v) (g)->glUniform1i((loc), (GLint)(v))
#endif
/* A vertex array for the full-quad shaders (4 vertices, a triangle strip). */
void eidos_gl_quad_vao(EidosGl *g, GLuint *vao);
/* SDL_GL_MakeCurrent, or nothing where the presenter owns no SDL context. */
void eidos_gl_make_current(EidosGl *g);

#if defined(__vita__)
/* The 3D's target is about to be drawn to again: the world's picture that is
 * made of it is kept first, when it has to be (plat_gl.c). */
void eidos_gl_vita_before_3d(EidosGl *g);
#endif

#endif
