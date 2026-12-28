/*
 * engine/world/shade/mosaic.c -- a sheet in the game's mosaic (MCSS_ApplyMosaic, src/game/arm9/mcss.c): a sprite that
 * turns into another (a new form, Transform) goes through it.
 *
 * The game fills each block of a cell with the first drawn texel it finds there.  The same walk with a note of which
 * texel that was: a block takes that texel's light and shade too.
 */

#include <string.h>

#include "shade.h"

#define PITCH (SHADE_W / 2)

static s32 word(const u8 *p)
{
    return (s32)((u32)p[0] | (u32)p[1] << 8 | (u32)p[2] << 16 | (u32)p[3] << 24);
}

/* One rectangle of the sheet, in blocks of `size`. */
static void blocks(u8 *px, u16 *from, int s, int t, int w, int h, int size)
{
    int x, y, row, col;

    for (y = 0; y < h; y += size) {
        for (x = 0; x < w; x += size) {
            const int bw = x + size > w ? w - x : size, bh = y + size > h ? h - y : size;
            u32 colour = 0;
            int source = -1;

            for (row = 0; row < bh && colour == 0u; row++) {
                for (col = 0; col < bw; col++) {
                    /* (which half of the byte: by the column in the block, not on the sheet, as the game does) */
                    const int at = (s + x + col) / 2 + (t + y + row) * PITCH;

                    if (at < 0 || at >= SHADE_TEXELS / 2) {
                        continue;
                    }
                    colour = px[at] >> ((col & 1) * 4) & 15u;
                    if (colour != 0u) {
                        source = from[at * 2 + (col & 1)];
                        break;
                    }
                }
            }
            for (row = 0; row < bh; row++) {
                for (col = 0; col < bw; col++) {
                    const int tx = s + x + col, at = tx / 2 + (t + y + row) * PITCH, high = tx & 1;

                    if (at >= 0 && at < SHADE_TEXELS / 2) {
                        px[at] = (u8)(high ? (px[at] & 0x0Fu) | colour << 4 : (px[at] & 0xF0u) | colour);
                        if (source >= 0) {
                            from[at * 2 + high] = (u16)source;
                        }
                    }
                }
            }
        }
    }
}

void shade_mosaic(const u8 *texels, const u8 *header, u32 n, int level, u8 *out, u16 *from)
{
    const u32 cells = n >= 12u ? (u32)word(header) : 0u;
    u32 i;

    memcpy(out, texels, SHADE_TEXELS / 2);
    for (i = 0; i < SHADE_TEXELS; i++) {
        from[i] = (u16)i;
    }
    for (i = 0; i < cells && 12u + 48u * (i + 1u) <= n; i++) {
        /* (the body: x, y, w, h, s, t; the eyes the same, of half their height) */
        const u8 *c = header + 12u + 48u * i;

        blocks(out, from, word(c + 16) >> 12, word(c + 20) >> 12, word(c + 8) >> 12, word(c + 12) >> 12, level + 1);
        if (word(c + 32) != 0) {
            blocks(out, from, word(c + 40) >> 12, word(c + 44) >> 12, word(c + 32) >> 12, (word(c + 36) >> 12) * 2, level + 1);
        }
    }
}
