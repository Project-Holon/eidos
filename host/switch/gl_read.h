/* host/switch/gl_read.h -- a framebuffer's pixels read back on the Switch (gl_read.c). */
#ifndef EIDOS_SWITCH_GL_READ_H
#define EIDOS_SWITCH_GL_READ_H

#include <stdint.h>

enum { SWITCH_READ_GPU, SWITCH_READ_ONE, SWITCH_READ_ROWS };

/* How to read (EIDOS_SWITCH_READ). */
int switch_gl_read_mode(void);

/* RGBA8 pixels of the bound read framebuffer's first color target, into the pixel-pack buffer `pack` at byte `offset`, or (pack 0) into `out`.
 * 1: done.  0: this one cannot be read this way. */
int switch_gl_read(uint32_t x, uint32_t y, uint32_t w, uint32_t h, unsigned pack, uint32_t offset, unsigned char *out);

/* Copy the pixels of the pixel-pack buffer bound for reading into `dst`.  When the GPU has not finished the compute
 * copy, the last picture read stands in for it: once in a row, and only a recent one.  Else, and at a buffer's first
 * read, the buffer is mapped, which waits for the GPU as any map does.
 * 1: `dst` filled (no host mapping left behind).  0: not tracked here, or not readable (the caller maps normally). */
int switch_gl_read_pbo_copy(int bytes, unsigned char *dst);

/* Drops any tracked fence and cached copy of pixel-pack buffer `pack` after a write that did not come
 * through the tracked compute copy, so the next read maps the buffer itself. */
void switch_gl_read_pbo_invalidate(unsigned pack);

/* The module ends and its GL context with it (host_gl_leave): nothing of that context is used in the next one. */
void switch_gl_read_leave(void);

/* A read's time, for EIDOS_SWITCH_READ_LOG (how: 0 gpu, 1 one, 2 rows, 3 the window in rows). */
void switch_gl_read_note(int how, uint64_t ns);

#endif
