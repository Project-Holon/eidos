/*
 * sdk/png.h -- reading a mod's PNG pictures, and writing indexed ones.
 *
 * Why it exists: mods give some pictures as PNG files (the overworld
 * sprites of eidos/tables/overworld.txt, sdk/ow_sprites.h), and the port
 * may not use a third-party library.  The reader takes the PNGs a paint
 * program saves: 8-bit RGB or RGBA, or palette colours of 1, 2, 4 or 8
 * bits, not interlaced.  The rest is refused with a message.  The
 * image data is unpacked with sdk/inflate.c; every read is bounds checked,
 * and a damaged or hostile file gives an error, never a read or write
 * outside the buffers.
 *
 * The writer makes an indexed PNG (4 or 8 bits, stored without
 * compression) for the port's own exports, such as EIDOS_OW_EXPORT.
 */

#ifndef BW_PORT_PNG_H
#define BW_PORT_PNG_H

#include <stddef.h>

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

#define BW_PNG_MAX_SIDE 4096u

typedef struct BwPng {
    u32 width, height;
    int indexed;            /* 1: `index` and `palette` hold the picture; 0: `rgba` */
    u8 *index;              /* width * height palette indices (indexed) */
    u8 palette[256][4];     /* R, G, B, A (A from tRNS, else 255) */
    u32 colours;            /* palette entries the file has */
    u8 *rgba;               /* width * height * 4 (not indexed) */
} BwPng;

/*
 * Read the PNG file data[0..n).  0 on success (free it with bw_png_free),
 * else -1 with a short reason in err (no trailing newline).
 */
int bw_png_read(const u8 *data, size_t n, BwPng *out, char *err, size_t err_len);

/* Read the PNG at `path`: as bw_png_read. */
int bw_png_load(const char *path, BwPng *out, char *err, size_t err_len);

void bw_png_free(BwPng *png);

/*
 * Write an indexed PNG of width x height indices (each < colours, 1 to
 * 256) to `path`.  palette holds R, G, B, A per entry; a tRNS chunk is
 * written when any A is below 255.  0 on success, else -1.
 */
int bw_png_write_indexed(const char *path, u32 width, u32 height, const u8 *index, const u8 (*palette)[4],
                         u32 colours);

#ifdef __cplusplus
}
#endif

#endif /* BW_PORT_PNG_H */
