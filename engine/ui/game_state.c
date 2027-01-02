/*
 * engine/ui/game_state.c -- where the game is (game_state.h).
 */

#include <stddef.h>

#include "game_mem.h"
#include "game_state.h"
#include "overlay.h"
#include "ui.h"

/* The game's variables, by the names src/game gives them.  Weak: a program
 * built without the game (the tests, the spot editor) has none. */
extern void *bw_dsref__GameSystemGlobal __attribute__((weak));
extern void *g_ProcSys __attribute__((weak));
extern void *bw_dsref_g_ProcSys __attribute__((weak));

extern u32  UI_GetInputMode(void) __attribute__((weak));
extern void UI_SetInputMode(u32 mode) __attribute__((weak));
extern u32  WAZA_TOOL_GetParam(u32 move, u32 param) __attribute__((weak));
extern u32  WAZA_TOOL_IsAlwaysHit(u16 move) __attribute__((weak));

void *ui_game_system(void)
{
    if (&bw_dsref__GameSystemGlobal == NULL || bw_dsref__GameSystemGlobal == NULL) {
        return NULL;
    }
    return *(void **)bw_dsref__GameSystemGlobal;
}

void *ui_game_field(void)
{
    void *gs = ui_game_system();

    return gs != NULL ? rdp_ds(gs, GAMESYS_FIELDMAP) : NULL;
}

void *ui_root_procsys(void)
{
    if (&g_ProcSys != NULL) {
        return g_ProcSys;
    }
    if (&bw_dsref_g_ProcSys != NULL && bw_dsref_g_ProcSys != NULL) {
        return *(void **)bw_dsref_g_ProcSys;
    }
    return NULL;
}

void *ui_procsys_top(const void *procsys)
{
    return procsys != NULL ? rdp_ds(procsys, PROCSYS_CURRENT) : NULL;
}

void *ui_game_proc(void)
{
    void *gs = ui_game_system();

    return gs != NULL ? ui_procsys_top(rdp_ds(gs, GAMESYS_PROCSYS)) : NULL;
}

void *ui_proc_work(const void *proc, int overlay)
{
    if (proc == NULL || rds32(proc, PROC_OVERLAY) != overlay || rds32(proc, PROC_SEQ) < (int)PROC_SEQ_MAIN) {
        return NULL;
    }
    return rdp_ds(proc, PROC_WORK);
}

void *ui_game_app(int overlay)
{
    return bw_overlay_is_loaded((u32)overlay) ? ui_proc_work(ui_game_proc(), overlay) : NULL;
}

void ui_game_key(u32 key)
{
    if (UI_GetInputMode != NULL && UI_SetInputMode != NULL && UI_GetInputMode() != 0) {
        UI_SetInputMode(0);
    }
    eidos_ui_press(key, 2);
}

int ui_move_accuracy(u32 move)
{
    if (move == 0 || WAZA_TOOL_GetParam == NULL || (WAZA_TOOL_IsAlwaysHit != NULL && WAZA_TOOL_IsAlwaysHit((u16)move))) {
        return 0;
    }
    return (int)WAZA_TOOL_GetParam(move, 4);
}
