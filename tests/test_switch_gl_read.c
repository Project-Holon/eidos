/*
 * tests/test_switch_gl_read.c -- the Switch's pixel read-back (host/switch/gl_read.c)
 * over a GL of the test's own: which pixel-pack buffers may be answered from
 * the cached copy.  No GPU and no SDL library.
 */

#include <stdint.h>
#include <string.h>

#include <SDL3/SDL.h>
#include <SDL3/SDL_opengl.h>
#include <SDL3/SDL_opengl_glext.h>

#include "gl_read.h"
#include "port_test.h"

#define PIXEL_BYTES (256u * 192u * 4u)

static GLint g_pack;
static GLint g_usage;
static GLenum g_wait = GL_ALREADY_SIGNALED;
static GLboolean g_unmap = GL_TRUE;
static Uint64 g_now = 1000000000u;
static unsigned char g_mapped[PIXEL_BYTES];

Uint64 SDL_GetTicksNS(void) { return g_now; }

static void APIENTRY fake_flush(void) {}
static void APIENTRY fake_name(GLuint name) { (void)name; }
static void APIENTRY fake_enum(GLenum value) { (void)value; }
static void APIENTRY fake_bits(GLbitfield bits) { (void)bits; }
static void APIENTRY fake_enum_name(GLenum target, GLuint name) { (void)target; (void)name; }
static void APIENTRY fake_two_names(GLuint a, GLuint b) { (void)a; (void)b; }
static void APIENTRY fake_three_names(GLuint a, GLuint b, GLuint c) { (void)a; (void)b; (void)c; }
static void APIENTRY fake_bind_base(GLenum target, GLuint index, GLuint name) { (void)target; (void)index; (void)name; }
static void APIENTRY fake_uniform1(GLint at, GLint v) { (void)at; (void)v; }
static void APIENTRY fake_uniform4(GLint at, GLint a, GLint b, GLint c, GLint d) { (void)at; (void)a; (void)b; (void)c; (void)d; }
static void APIENTRY fake_sampler(GLuint name, GLenum what, GLint v) { (void)name; (void)what; (void)v; }
static void APIENTRY fake_delete_sync(GLsync sync) { (void)sync; }
static GLboolean APIENTRY fake_unmap(GLenum target) { (void)target; return g_unmap; }

static void APIENTRY fake_gen(GLsizei n, GLuint *names)
{
    while (n-- > 0) {
        names[n] = 1;
    }
}

static void APIENTRY fake_source(GLuint shader, GLsizei n, const GLchar *const *text, const GLint *length)
{
    (void)shader;
    (void)n;
    (void)text;
    (void)length;
}

static void APIENTRY fake_info_log(GLuint shader, GLsizei cap, GLsizei *length, GLchar *out)
{
    (void)shader;
    (void)cap;
    (void)length;
    out[0] = '\0';
}

static void APIENTRY fake_buffer_data(GLenum target, GLsizeiptr size, const void *bytes, GLenum usage)
{
    (void)target;
    (void)size;
    (void)bytes;
    (void)usage;
}

static int g_programs;
static GLuint APIENTRY fake_create(void) { return (GLuint)++g_programs; }
static GLuint APIENTRY fake_create_shader(GLenum type) { (void)type; return 1; }

static void APIENTRY fake_get_status(GLuint object, GLenum name, GLint *out)
{
    (void)object;
    (void)name;
    *out = 1;
}

static void APIENTRY fake_attachment(GLenum target, GLenum attachment, GLenum name, GLint *out)
{
    (void)target;
    (void)attachment;
    *out = name == GL_FRAMEBUFFER_ATTACHMENT_OBJECT_TYPE ? GL_TEXTURE : 0;
}

static void APIENTRY fake_get_integer(GLenum name, GLint *out)
{
    *out = name == 0x88ED ? g_pack : 0;
}

static void APIENTRY fake_tex_level(GLenum target, GLint level, GLenum name, GLint *out)
{
    (void)target;
    (void)level;
    (void)name;
    *out = GL_RGBA8;
}

static void APIENTRY fake_buffer_parameter(GLenum target, GLenum name, GLint *out)
{
    (void)target;
    (void)name;
    *out = g_usage;
}

static GLint APIENTRY fake_uniform(GLuint program, const GLchar *name)
{
    (void)program;
    (void)name;
    return 0;
}

static GLenum APIENTRY fake_get_error(void) { return GL_NO_ERROR; }
static GLsync APIENTRY fake_fence(GLenum condition, GLbitfield flags) { (void)condition; (void)flags; return (GLsync)g_mapped; }
static GLenum APIENTRY fake_wait(GLsync sync, GLbitfield flags, GLuint64 timeout)
{
    (void)sync;
    (void)flags;
    (void)timeout;
    return g_wait;
}

static void *APIENTRY fake_map(GLenum target, GLintptr offset, GLsizeiptr length, GLbitfield access)
{
    (void)target;
    (void)offset;
    (void)length;
    (void)access;
    return g_mapped;
}

SDL_FunctionPointer SDL_GL_GetProcAddress(const char *name)
{
    static const struct {
        const char *name;
        SDL_FunctionPointer fn;
    } fakes[] = {
        { "glCreateShader", (SDL_FunctionPointer)fake_create_shader },
        { "glCreateProgram", (SDL_FunctionPointer)fake_create },
        { "glGetShaderiv", (SDL_FunctionPointer)fake_get_status },
        { "glGetProgramiv", (SDL_FunctionPointer)fake_get_status },
        { "glGetFramebufferAttachmentParameteriv", (SDL_FunctionPointer)fake_attachment },
        { "glGetIntegerv", (SDL_FunctionPointer)fake_get_integer },
        { "glGetTexLevelParameteriv", (SDL_FunctionPointer)fake_tex_level },
        { "glGetBufferParameteriv", (SDL_FunctionPointer)fake_buffer_parameter },
        { "glGetError", (SDL_FunctionPointer)fake_get_error },
        { "glGetUniformLocation", (SDL_FunctionPointer)fake_uniform },
        { "glFenceSync", (SDL_FunctionPointer)fake_fence },
        { "glClientWaitSync", (SDL_FunctionPointer)fake_wait },
        { "glMapBufferRange", (SDL_FunctionPointer)fake_map },
        { "glFlush", (SDL_FunctionPointer)fake_flush },
        { "glCompileShader", (SDL_FunctionPointer)fake_name },
        { "glDeleteShader", (SDL_FunctionPointer)fake_name },
        { "glLinkProgram", (SDL_FunctionPointer)fake_name },
        { "glUseProgram", (SDL_FunctionPointer)fake_name },
        { "glActiveTexture", (SDL_FunctionPointer)fake_enum },
        { "glMemoryBarrier", (SDL_FunctionPointer)fake_bits },
        { "glBindBuffer", (SDL_FunctionPointer)fake_enum_name },
        { "glBindTexture", (SDL_FunctionPointer)fake_enum_name },
        { "glAttachShader", (SDL_FunctionPointer)fake_two_names },
        { "glBindSampler", (SDL_FunctionPointer)fake_two_names },
        { "glDispatchCompute", (SDL_FunctionPointer)fake_three_names },
        { "glBindBufferBase", (SDL_FunctionPointer)fake_bind_base },
        { "glUniform1i", (SDL_FunctionPointer)fake_uniform1 },
        { "glUniform4i", (SDL_FunctionPointer)fake_uniform4 },
        { "glSamplerParameteri", (SDL_FunctionPointer)fake_sampler },
        { "glDeleteSync", (SDL_FunctionPointer)fake_delete_sync },
        { "glUnmapBuffer", (SDL_FunctionPointer)fake_unmap },
        { "glGenBuffers", (SDL_FunctionPointer)fake_gen },
        { "glGenSamplers", (SDL_FunctionPointer)fake_gen },
        { "glShaderSource", (SDL_FunctionPointer)fake_source },
        { "glGetShaderInfoLog", (SDL_FunctionPointer)fake_info_log },
        { "glBufferData", (SDL_FunctionPointer)fake_buffer_data },
    };
    size_t i;

    for (i = 0; i < sizeof fakes / sizeof fakes[0]; i++) {
        if (strcmp(name, fakes[i].name) == 0) {
            return fakes[i].fn;
        }
    }
    return NULL;
}

static unsigned char g_out[PIXEL_BYTES];

/* A compute copy into the pack buffer `pack` made with `usage`, then whether
 * mapping it is answered by gl_read.c (the pixels in g_out). */
static int served_after_copy(GLint pack, GLint usage)
{
    g_pack = pack;
    g_usage = usage;
    switch_gl_read(0, 0, 256, 192, (unsigned)pack, 0, NULL);
    return switch_gl_read_pbo_copy((int)PIXEL_BYTES, g_out);
}

/* The first pixel byte read after the GPU's picture became `value`, `ms` later. */
static int byte_read(unsigned char value, unsigned ms)
{
    memset(g_mapped, value, sizeof g_mapped);
    g_now += (Uint64)ms * 1000000u;
    return served_after_copy(5, GL_STREAM_READ) ? g_out[0] : -1;
}

static void test_late_pictures(void)
{
    g_wait = GL_TIMEOUT_EXPIRED;
    BW_CHECK_EQ("the first picture is waited for", byte_read(1, 16), 1);
    BW_CHECK_EQ("a late one: the last stands in", byte_read(2, 16), 1);
    BW_CHECK_EQ("never twice in a row", byte_read(3, 16), 3);
    BW_CHECK_EQ("after a while unread, not the old scene", byte_read(4, 500), 4);
    g_wait = GL_ALREADY_SIGNALED;
    BW_CHECK_EQ("one in time is read", byte_read(5, 16), 5);
    g_unmap = GL_FALSE;
    BW_CHECK_EQ("a lost mapping is not served", byte_read(6, 16), -1);
    g_unmap = GL_TRUE;
    g_wait = GL_TIMEOUT_EXPIRED;
    BW_CHECK_EQ("nor kept", byte_read(7, 16), 7);
}

static void test_game_change(void)
{
    const int made = g_programs;

    switch_gl_read_leave();
    BW_CHECK_EQ("the old context's buffer is not served", switch_gl_read_pbo_copy((int)PIXEL_BYTES, g_out), 0);
    BW_CHECK_EQ("the next game's first picture is its own", byte_read(8, 16), 8);
    BW_CHECK_EQ("read by a program of its own context", g_programs, made + 1);
}

int main(void)
{
    BW_CHECK_EQ("a 2D screen's buffer is served", served_after_copy(3, GL_STREAM_READ), 1);
    BW_CHECK_EQ("the 3D capture's buffer is mapped as it is", served_after_copy(4, GL_DYNAMIC_READ), 0);
    BW_CHECK_EQ("a buffer turned 3D stops being served", served_after_copy(3, GL_DYNAMIC_READ), 0);
    test_late_pictures();
    test_game_change();
    BW_REPORT("test_switch_gl_read");
}
