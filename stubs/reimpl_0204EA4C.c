/*
 * DOUBLE3DDISP_SetDrawDone (0x0204EA4C) -- the double 3D display's frame is drawn.  REIMPLEMENTATION, not a match.
 *
 * The game shows 3D on both screens by drawing one screen's view a frame and swapping the screens in between
 * (src/game/arm9/double3Ddisp.c): the view just drawn goes to its screen live, the other screen keeps the picture
 * captured the frame before.  This function only sets a flag, and the game's VBlank hook (DOUBLE3DDISP_Delete)
 * then sets the screens up for the view.  On the DS that is the moment the drawn 3D comes up as well:
 * SWAP_BUFFERS waits for the same vertical blank.
 *
 * Here a finished 3D frame is shown at the vertical blank it ends at (engine/g3d/hw3d.c), before the hook has run,
 * so the screens were set up one frame after the picture they belong to, and every such scene had its two halves
 * on the wrong screens (the dragons' flight from N's Castle with the sea above the sky, the castle's rise).  The
 * screens are set up here, with the picture, as the hook would: its test for polygons still waiting is left out,
 * as they are this frame's, swapped before the screens are composed.  The hook finds no flag and does nothing.
 */

#include "stubs.h"
#include "dsmem.h"

#define DS_DOUBLE3DDISP 0x02146A80u     /* gDouble3Ddisp: the display's record  */
#define DISPLAY_MODE    4u              /* its displayMode: 0 the upper screen's view, 1 the lower's */
#define DRAW_DONE       8u              /* its drawDone                         */

extern void DOUBLE3DDISP_SetupGraphics(void);
extern void DOUBLE3DDISP_SetupGraphicsSubObj(void);

void DOUBLE3DDISP_SetDrawDone(void)
{
    const u32 *slot = (const u32 *)bw_ds_try_ptr(DS_DOUBLE3DDISP);
    u32 *mode, *done;

    if (slot == NULL || *slot == 0u) {
        return;
    }
    mode = (u32 *)bw_ds_ptr(*slot + DISPLAY_MODE);
    done = (u32 *)bw_ds_ptr(*slot + DRAW_DONE);
    if (*mode != 0u) {
        DOUBLE3DDISP_SetupGraphicsSubObj();
    } else {
        DOUBLE3DDISP_SetupGraphics();
    }
    *done = 0u;
    *mode = *mode == 0u ? 1u : 0u;
}
