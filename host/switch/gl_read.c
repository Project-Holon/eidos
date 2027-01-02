/*
 * host/switch/gl_read.c -- a framebuffer's pixels read back on the Switch.
 *
 * Mesa's driver for the Switch's GPU answers a glReadPixels by copying the
 * picture to a buffer and waiting for the GPU to be done with it, also when a
 * pixel-pack buffer is bound (the read that was meant to wait for nothing).
 * In an emulator a read of more than one row came back with only a part of
 * each row (docs/consoles.md), so the read was a row at a time: as many waits
 * as the picture has rows, 192 for a DS screen.
 *
 * A compute shader copies the picture into the buffer instead: one draw-like
 * call, no wait until the buffer is mapped, and the same bytes (a texel of an
 * RGBA8 texture is put back as the four bytes it is).  It needs OpenGL 4.3,
 * which the Switch's desktop context has.
 *
 * EIDOS_SWITCH_READ: "gpu" (the default, this), "rows" (a row at a time), or
 * "one" (one glReadPixels of everything), for a comparison on a console.
 * EIDOS_SWITCH_READ_LOG=1: the time reads take, in the log.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include "gl_read.h"

static const char k_cs[] =
    "#version 430 core\n"
    "layout(local_size_x = 8, local_size_y = 8) in;\n"
    "layout(std430, binding = 0) writeonly buffer Out { uint px[]; };\n"
    "uniform sampler2D t;\n"
    "uniform ivec4 r;\n"                    /* x, y, w, h */
    "uniform int base;\n"                   /* the first word of the buffer */
    "uniform int level;\n"
    "void main() {\n"
    "    ivec2 p = ivec2(gl_GlobalInvocationID.xy);\n"
    "    if (p.x < r.z && p.y < r.w) {\n"
    "        px[base + p.y * r.z + p.x] = packUnorm4x8(texelFetch(t, r.xy + p, level));\n"
    "    }\n"
    "}\n";

typedef void (APIENTRY *FlushFn)(void);
typedef void (APIENTRY *BindTextureFn)(GLenum, GLuint);
typedef void (APIENTRY *GetIntegervFn)(GLenum, GLint *);
typedef void (APIENTRY *TexLevelFn)(GLenum, GLint, GLenum, GLint *);
typedef GLenum (APIENTRY *GetErrorFn)(void);

#define F(type, name) static type p_##name
F(PFNGLCREATESHADERPROC, glCreateShader);
F(PFNGLSHADERSOURCEPROC, glShaderSource);
F(PFNGLCOMPILESHADERPROC, glCompileShader);
F(PFNGLGETSHADERIVPROC, glGetShaderiv);
F(PFNGLGETSHADERINFOLOGPROC, glGetShaderInfoLog);
F(PFNGLDELETESHADERPROC, glDeleteShader);
F(PFNGLCREATEPROGRAMPROC, glCreateProgram);
F(PFNGLATTACHSHADERPROC, glAttachShader);
F(PFNGLLINKPROGRAMPROC, glLinkProgram);
F(PFNGLGETPROGRAMIVPROC, glGetProgramiv);
F(PFNGLUSEPROGRAMPROC, glUseProgram);
F(PFNGLGETUNIFORMLOCATIONPROC, glGetUniformLocation);
F(PFNGLUNIFORM1IPROC, glUniform1i);
F(PFNGLUNIFORM4IPROC, glUniform4i);
F(PFNGLGENBUFFERSPROC, glGenBuffers);
F(PFNGLBINDBUFFERPROC, glBindBuffer);
F(PFNGLBINDBUFFERBASEPROC, glBindBufferBase);
F(PFNGLBUFFERDATAPROC, glBufferData);
F(PFNGLMAPBUFFERRANGEPROC, glMapBufferRange);
F(PFNGLUNMAPBUFFERPROC, glUnmapBuffer);
F(PFNGLGENSAMPLERSPROC, glGenSamplers);
F(PFNGLBINDSAMPLERPROC, glBindSampler);
F(PFNGLSAMPLERPARAMETERIPROC, glSamplerParameteri);
F(PFNGLACTIVETEXTUREPROC, glActiveTexture);
F(PFNGLDISPATCHCOMPUTEPROC, glDispatchCompute);
F(PFNGLMEMORYBARRIERPROC, glMemoryBarrier);
F(PFNGLGETFRAMEBUFFERATTACHMENTPARAMETERIVPROC, glGetFramebufferAttachmentParameteriv);
F(BindTextureFn, glBindTexture);
F(GetIntegervFn, glGetIntegerv);
F(TexLevelFn, glGetTexLevelParameteriv);
F(GetErrorFn, glGetError);
F(PFNGLFENCESYNCPROC, glFenceSync);
F(PFNGLCLIENTWAITSYNCPROC, glClientWaitSync);
F(PFNGLDELETESYNCPROC, glDeleteSync);
F(FlushFn, glFlush);
F(PFNGLGETBUFFERPARAMETERIVPROC, glGetBufferParameteriv);
#undef F

#define GL_SYNC_GPU_COMMANDS_COMPLETE_ 0x9117u
#define GL_TIMEOUT_EXPIRED_ 0x911Bu
#define GL_MAP_READ_BIT_ 0x0001u
#define GL_PIXEL_PACK_BUFFER_BINDING_ 0x88ED

#define TRACK_MAX 8
#define MAX_CACHED_READS 1u         /* the last picture stands in for a late one once, then the GPU is waited for */
#define CACHE_AGE_NS 50000000ull    /* and only while it is recent: not another scene's, after a while unread */
typedef struct {
    GLuint pbo;                 /* the pixel-pack buffer this copy went into */
    GLsync fence;               /* fence of the latest compute copy (NULL once read) */
    unsigned char *cache;       /* CPU copy of the last completed read */
    size_t bytes;
    int have_cache;
    unsigned cached_reads;      /* consecutive reads served from cache */
    uint64_t cache_ns;          /* when the cache was read */
} PboTrack;

static PboTrack g_track[TRACK_MAX];

static PboTrack *track_find(GLuint pbo)
{
    int i;

    for (i = 0; i < TRACK_MAX; i++) {
        if (pbo != 0 && g_track[i].pbo == pbo) {
            return &g_track[i];
        }
    }
    return NULL;
}

/* Forgets pixel-pack buffer `pbo`: its next read is mapped by the caller. */
static void track_forget(GLuint pbo)
{
    PboTrack *t = track_find(pbo);

    if (t != NULL) {
        if (t->fence != NULL) {
            p_glDeleteSync(t->fence);
        }
        free(t->cache);
        memset(t, 0, sizeof *t);
    }
}

/* Puts a fence after the compute copy into a full pixel-pack buffer and flushes it, so mapping
 * it later never has to wait for GPU work that was only queued now. */
static void track_fence(GLuint pbo, size_t bytes)
{
    PboTrack *t = track_find(pbo);
    int i;

    if (t == NULL) {
        for (i = 0; i < TRACK_MAX; i++) {
            if (g_track[i].pbo == 0) {
                t = &g_track[i];
                break;
            }
        }
        if (t == NULL) {
            return;
        }
        t->cache = (unsigned char *)malloc(bytes);
        if (t->cache == NULL) {
            return;
        }
        t->bytes = bytes;
        t->have_cache = 0;
        t->cached_reads = 0;
        t->fence = NULL;
        t->pbo = pbo;
    } else if (t->bytes != bytes) {
        unsigned char *nc = (unsigned char *)malloc(bytes);

        if (nc == NULL) {
            switch_gl_read_pbo_invalidate(pbo);
            return;
        }
        free(t->cache);
        t->cache = nc;
        t->bytes = bytes;
        t->have_cache = 0;
        t->cached_reads = 0;
    }
    if (t->fence != NULL) {
        p_glDeleteSync(t->fence);
        t->fence = NULL;
    }
    t->fence = p_glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE_, 0);
    p_glFlush();
    if (t->fence == NULL) {
        t->have_cache = 0;
    }
}

static GLuint g_prog, g_buf, g_sampler;
static GLint g_r, g_base, g_level;
static size_t g_buf_bytes;
static int g_state;                         /* 0 not tried, 1 ready, -1 not here */
static int g_mode = -1;
static int g_log = -1;

#define UNIT 15                             /* a texture unit of its own */

static int start(void)
{
    GLuint sh;
    GLint ok = 0;
    const char *src = k_cs;

#define GET(name) do { *(void **)&p_##name = (void *)SDL_GL_GetProcAddress(#name); if (p_##name == NULL) { return -1; } } while (0)
    GET(glCreateShader); GET(glShaderSource); GET(glCompileShader); GET(glGetShaderiv); GET(glGetShaderInfoLog);
    GET(glDeleteShader); GET(glCreateProgram); GET(glAttachShader); GET(glLinkProgram); GET(glGetProgramiv);
    GET(glUseProgram); GET(glGetUniformLocation); GET(glUniform1i); GET(glUniform4i); GET(glGenBuffers);
    GET(glBindBuffer); GET(glBindBufferBase); GET(glBufferData); GET(glMapBufferRange); GET(glUnmapBuffer);
    GET(glGenSamplers); GET(glBindSampler); GET(glSamplerParameteri); GET(glActiveTexture); GET(glDispatchCompute);
    GET(glMemoryBarrier); GET(glGetFramebufferAttachmentParameteriv); GET(glBindTexture); GET(glGetIntegerv);
    GET(glGetTexLevelParameteriv); GET(glGetError);
    GET(glFenceSync); GET(glClientWaitSync); GET(glDeleteSync); GET(glFlush);
    GET(glGetBufferParameteriv);
#undef GET
    sh = p_glCreateShader(GL_COMPUTE_SHADER);
    if (sh == 0) {
        return -1;
    }
    p_glShaderSource(sh, 1, &src, NULL);
    p_glCompileShader(sh);
    p_glGetShaderiv(sh, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char msg[400] = "";

        p_glGetShaderInfoLog(sh, (GLsizei)sizeof msg, NULL, msg);
        fprintf(stderr, "eidos: the read-back shader: %s\n", msg);
        p_glDeleteShader(sh);
        return -1;
    }
    g_prog = p_glCreateProgram();
    p_glAttachShader(g_prog, sh);
    p_glLinkProgram(g_prog);
    p_glDeleteShader(sh);
    p_glGetProgramiv(g_prog, GL_LINK_STATUS, &ok);
    if (!ok) {
        return -1;
    }
    g_r = p_glGetUniformLocation(g_prog, "r");
    g_base = p_glGetUniformLocation(g_prog, "base");
    g_level = p_glGetUniformLocation(g_prog, "level");
    p_glGenBuffers(1, &g_buf);
    p_glGenSamplers(1, &g_sampler);
    p_glSamplerParameteri(g_sampler, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    p_glSamplerParameteri(g_sampler, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    return 1;
}

int switch_gl_read_mode(void)
{
    if (g_mode < 0) {
        const char *e = getenv("EIDOS_SWITCH_READ");

        g_mode = e != NULL && strcmp(e, "rows") == 0 ? SWITCH_READ_ROWS
               : e != NULL && strcmp(e, "one") == 0 ? SWITCH_READ_ONE : SWITCH_READ_GPU;
    }
    return g_mode;
}

void switch_gl_read_note(int how, uint64_t ns)
{
    static uint64_t sum[4];
    static unsigned n[4];
    static const char *const names[4] = { "gpu", "one", "rows", "a window read in rows" };

    if (g_log < 0) {
        g_log = getenv("EIDOS_SWITCH_READ_LOG") != NULL;
    }
    if (!g_log || how < 0 || how > 3) {
        return;
    }
    sum[how] += ns;
    if (++n[how] % 300u == 0u) {
        fprintf(stderr, "eidos: reads (%s): %u, %.2f ms each\n", names[how], n[how], (double)sum[how] / 300.0 / 1e6);
        sum[how] = 0;
    }
}

int switch_gl_read(uint32_t x, uint32_t y, uint32_t w, uint32_t h, unsigned pack, uint32_t offset, unsigned char *out)
{
    GLint type = 0, name = 0, level = 0, internal = 0, prog = 0, active = 0, tex = 0, sampler = 0, ssbo = 0;
    const size_t bytes = (size_t)w * h * 4u;

    if (g_state == 0) {
        g_state = start();
        if (g_state < 0) {
            fprintf(stderr, "eidos: no read-back on the GPU here: a row at a time\n");
        }
    }
    if (g_state < 0 || (offset & 3u) != 0u) {
        return 0;
    }
    p_glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE, &type);
    if (p_glGetError() != GL_NO_ERROR || type != GL_TEXTURE) {
        return 0;                           /* (the window, a renderbuffer) */
    }
    p_glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                            GL_FRAMEBUFFER_ATTACHMENT_OBJECT_NAME, &name);
    p_glGetFramebufferAttachmentParameteriv(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0,
                                            GL_FRAMEBUFFER_ATTACHMENT_TEXTURE_LEVEL, &level);
    p_glGetIntegerv(GL_CURRENT_PROGRAM, &prog);
    p_glGetIntegerv(GL_ACTIVE_TEXTURE, &active);
    p_glGetIntegerv(0x90D3 /* GL_SHADER_STORAGE_BUFFER_BINDING */, &ssbo);
    p_glActiveTexture(GL_TEXTURE0 + UNIT);
    p_glGetIntegerv(GL_TEXTURE_BINDING_2D, &tex);
    p_glGetIntegerv(GL_SAMPLER_BINDING, &sampler);
    p_glBindTexture(GL_TEXTURE_2D, (GLuint)name);
    p_glGetTexLevelParameteriv(GL_TEXTURE_2D, level, GL_TEXTURE_INTERNAL_FORMAT, &internal);
    if (p_glGetError() != GL_NO_ERROR || (internal != GL_RGBA8 && internal != GL_RGBA)) {
        p_glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
        p_glActiveTexture((GLenum)active);
        return 0;                           /* (not a plain 2D RGBA8 texture) */
    }
    p_glBindSampler(UNIT, g_sampler);
    p_glUseProgram(g_prog);
    if (pack == 0u) {
        p_glBindBuffer(GL_SHADER_STORAGE_BUFFER, g_buf);
        if (g_buf_bytes < bytes) {
            p_glBufferData(GL_SHADER_STORAGE_BUFFER, (GLsizeiptr)bytes, NULL, GL_STREAM_READ);
            g_buf_bytes = bytes;
        }
    }
    p_glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, pack != 0u ? (GLuint)pack : g_buf);
    p_glUniform4i(g_r, (GLint)x, (GLint)y, (GLint)w, (GLint)h);
    p_glUniform1i(g_base, (GLint)(pack != 0u ? offset / 4u : 0u));
    p_glUniform1i(g_level, level);
    p_glUniform1i(p_glGetUniformLocation(g_prog, "t"), UNIT);
    p_glDispatchCompute((w + 7u) / 8u, (h + 7u) / 8u, 1);
    p_glMemoryBarrier(GL_BUFFER_UPDATE_BARRIER_BIT | GL_PIXEL_BUFFER_BARRIER_BIT | GL_SHADER_STORAGE_BARRIER_BIT);
    if (pack != 0u) {
        GLint usage = 0;

        p_glGetBufferParameteriv(GL_PIXEL_PACK_BUFFER, GL_BUFFER_USAGE, &usage);
        /* only the 2D screens' buffers (GL_STREAM_READ) take a late frame: the 3D capture's
         * (plat_gl3d.c, GL_DYNAMIC_READ) must hold the frame it asked for */
        if (offset == 0u && usage == GL_STREAM_READ) {
            track_fence((GLuint)pack, bytes);
        } else if (offset == 0u) {
            track_forget((GLuint)pack);
        } else {
            switch_gl_read_pbo_invalidate(pack);
        }
    }
    p_glBindBufferBase(GL_SHADER_STORAGE_BUFFER, 0, 0);
    if (pack == 0u) {
        void *m;

        p_glBindBuffer(GL_SHADER_STORAGE_BUFFER, g_buf);
        m = p_glMapBufferRange(GL_SHADER_STORAGE_BUFFER, 0, (GLsizeiptr)bytes, GL_MAP_READ_BIT);
        if (m != NULL) {
            memcpy(out, m, bytes);
            p_glUnmapBuffer(GL_SHADER_STORAGE_BUFFER);
        }
    }
    p_glBindBuffer(GL_SHADER_STORAGE_BUFFER, (GLuint)ssbo);
    p_glBindSampler(UNIT, (GLuint)sampler);
    p_glBindTexture(GL_TEXTURE_2D, (GLuint)tex);
    p_glActiveTexture((GLenum)active);
    p_glUseProgram((GLuint)prog);
    return 1;
}

/* Whether the last picture may stand in for the one the GPU has not finished. */
static int cache_usable(const PboTrack *t)
{
    return t->have_cache && t->cached_reads < MAX_CACHED_READS && SDL_GetTicksNS() - t->cache_ns < CACHE_AGE_NS;
}

/* Maps the bound buffer (waiting for the GPU when it must) into `dst` and the cache.  0: it could not be read. */
static int read_through(PboTrack *t, unsigned char *dst)
{
    void *m = p_glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, (GLsizeiptr)t->bytes, GL_MAP_READ_BIT_);

    t->have_cache = 0;
    if (m == NULL) {
        return 0;
    }
    memcpy(dst, m, t->bytes);
    if (!p_glUnmapBuffer(GL_PIXEL_PACK_BUFFER)) {
        return 0;
    }
    memcpy(t->cache, dst, t->bytes);
    t->cache_ns = SDL_GetTicksNS();
    t->have_cache = 1;
    t->cached_reads = 0;
    return 1;
}

int switch_gl_read_pbo_copy(int bytes, unsigned char *dst)
{
    GLint pack = 0;
    PboTrack *t;

    if (dst == NULL || bytes <= 0 || g_state != 1) {
        return 0;
    }
    p_glGetIntegerv(GL_PIXEL_PACK_BUFFER_BINDING_, &pack);
    t = track_find((GLuint)pack);
    if (t == NULL || t->bytes != (size_t)bytes) {
        return 0;
    }
    if (t->fence != NULL) {
        if (p_glClientWaitSync(t->fence, 0, 0) == GL_TIMEOUT_EXPIRED_ && cache_usable(t)) {
            t->cached_reads++;
            memcpy(dst, t->cache, t->bytes);
            return 1;
        }
        p_glDeleteSync(t->fence);
        t->fence = NULL;
    }
    return read_through(t, dst);
}

void switch_gl_read_pbo_invalidate(unsigned pack)
{
    PboTrack *t = track_find((GLuint)pack);

    if (t != NULL) {
        if (t->fence != NULL) {
            p_glDeleteSync(t->fence);
            t->fence = NULL;
        }
        t->have_cache = 0;
        t->cached_reads = 0;
    }
}

void switch_gl_read_leave(void)
{
    int i;

    /* (the names and the fences went with their context: there is nothing to delete) */
    for (i = 0; i < TRACK_MAX; i++) {
        free(g_track[i].cache);
    }
    memset(g_track, 0, sizeof g_track);
    g_prog = g_buf = g_sampler = 0;
    g_buf_bytes = 0;
    g_state = 0;
}
