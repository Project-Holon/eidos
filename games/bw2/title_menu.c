/*
 * games/bw2/title_menu.c -- a run that begins at the title menu: the player
 * came from another game with the VERSION flag, so the logos, the opening
 * and the title screen are not shown again (Black's: engine/boot/run.c,
 * boot_start_game with BOOT_RUN_MENU).
 *
 * The game's launch driver (arm9's app_power.c, OVERLAY_LAUNCH_Driver)
 * pushes the logos, the opening, the film and the title one after the other
 * on the global process manager.  Its first push is queued, not yet begun,
 * when the frame loop sees it: a push of the title menu then takes its place
 * in the queue, and when the menu ends the driver goes on as after the logos.
 */

#include "boot.h"
#include "game_addr.h"
#include "title_menu.h"

#define OVERLAY_TITLE 162u

typedef struct TitleProc {
    const void *data;
    u32 overlayId, seq, subSeq;
    void *procWork, *work;
    struct TitleProc *prev, *next;
} TitleProc;

typedef struct TitleProcSys {
    u16 heapId, padding02;
    u32 unused04;
    TitleProc *current;
    u32 pushPending, replacePending, nextOverlayId;
    const void *nextData;
    void *nextProcWork;
} TitleProcSys;

extern void *ui_root_procsys(void);      /* engine/ui: the global process manager */
extern void PROCSYS_PushGlobal(u32 overlayId, const void *data, void *procWork);

int bw2_title_menu_step(void)
{
    const TitleProcSys *sys = (const TitleProcSys *)ui_root_procsys();

    if (sys == NULL || sys->current == NULL || sys->current->prev != NULL || sys->pushPending == 0u
        || sys->replacePending != 0u || sys->nextOverlayId != OVERLAY_TITLE) {
        return 0;
    }
    boot_menu_dark();
    PROCSYS_PushGlobal(OVERLAY_TITLE, bw_ds_ptr(GA_OV088_PROC_MENU), NULL);
    return 1;
}
