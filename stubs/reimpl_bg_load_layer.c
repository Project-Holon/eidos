/*
 * BG_SYS_LoadTileLayer (src/game/arm9/bg_sys.c) -- sends a background
 * layer's screen to video memory.  The game's own, and a layer with no
 * screen sends nothing.
 *
 * The word input screen (overlay 110, pms_input_view.c) frees its layers as
 * it closes, while a layer can still be marked to be sent: the next VBlank
 * then sends from address 0.  On the DS that is memory like any other, and
 * the screen is black.  The 32-bit program stopped there.
 */

#include "stubs.h"

extern void DC_FlushRange(const void *start, u32 size);
extern void GX_LoadBG0Scr(const void *src, u32 offset, u32 size);
extern void GX_LoadBG1Scr(const void *src, u32 offset, u32 size);
extern void GX_LoadBG2Scr(const void *src, u32 offset, u32 size);
extern void GX_LoadBG3Scr(const void *src, u32 offset, u32 size);
extern void GXS_LoadBG0Scr(const void *src, u32 offset, u32 size);
extern void GXS_LoadBG1Scr(const void *src, u32 offset, u32 size);
extern void GXS_LoadBG2Scr(const void *src, u32 offset, u32 size);
extern void GXS_LoadBG3Scr(const void *src, u32 offset, u32 size);

void BG_SYS_LoadTileLayer(u32 layer, const void *src, u32 offset, u32 size)
{
    if (src == NULL) {
        return;
    }
    DC_FlushRange(src, size);
    switch (layer) {
    case 0: GX_LoadBG0Scr(src, offset, size); break;
    case 1: GX_LoadBG1Scr(src, offset, size); break;
    case 2: GX_LoadBG2Scr(src, offset, size); break;
    case 3: GX_LoadBG3Scr(src, offset, size); break;
    case 4: GXS_LoadBG0Scr(src, offset, size); break;
    case 5: GXS_LoadBG1Scr(src, offset, size); break;
    case 6: GXS_LoadBG2Scr(src, offset, size); break;
    case 7: GXS_LoadBG3Scr(src, offset, size); break;
    default: break;
    }
}
