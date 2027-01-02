/*
 * engine/boot/serve.h -- --preview-serve (serve.c), for the two programs'
 * starts and the window.
 */
#ifndef EIDOS_BOOT_SERVE_H
#define EIDOS_BOOT_SERVE_H

#define BW_PREVIEW_FIRST_ZONE 317       /* Route 1, in both pairs */

/* First of all at the start, before anything is printed: the option is read
 * and the memory made.  Then boot_serve_arg passes over its words where the
 * others are read, and boot_serve_setup, once the profile is known, gives the
 * run its own folder. */
void boot_serve_args(int argc, char **argv);
int  boot_serve_arg(int argc, char **argv, int *i);
void boot_serve_setup(void);

void boot_serve_size(int *w, int *h);
void boot_serve_picture(const unsigned char *rgb, int w, int h);

/* host/preview.c, from the module or in the same program */
#if defined(__wasm__)
#include "wasm_host.h"
#define preview_start   bw_host_preview_start
#define preview_take    bw_host_preview_take
#define preview_say     bw_host_preview_say
#define preview_picture bw_host_preview_picture
#else
int  preview_host_start(const char *name);
int  preview_host_take(char *out, unsigned cap);
void preview_host_say(const char *line);
void preview_host_picture(const unsigned char *rgb, unsigned w, unsigned h, unsigned frame);
#define preview_start   preview_host_start
#define preview_take    preview_host_take
#define preview_say     preview_host_say
#define preview_picture preview_host_picture
#endif

#endif
