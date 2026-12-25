/*
 * sdk/busy_wait.c -- the game's waits that turn round without ever sleeping.
 *
 * An error of the connection (arm9/net_err.c, GFL_NET_ERR_ProcScreen) shows
 * its message and then reads the buttons in a loop until A or B; after a
 * panic (GFL_NET_ERR_DrawAndHang) the game does that for ever.  On the DS the
 * interrupts go on under such a loop.  Here a frame passes only when the
 * game's thread sleeps, so without this neither the picture nor a button comes
 * through, the window does not close, and a link that breaks in the Union Room
 * freezes both players' games.
 *
 * Both loops call one small function each turn.  Many calls of it with no new
 * frame between them are such a loop, and there the thread sleeps for a frame.
 * Every other caller comes by once a frame and is not touched.
 */
#include <stdio.h>

#include "busy_wait.h"
#include "types.h"

extern u32 bw_input_frame_number(void);
extern void OS_Sleep(u32 msec);
extern int  bw_overlay_is_loaded(u32 id);

#define ERROR_SCREEN 17u        /* ov017/error_screen.c waits for A or B by the second function */

#define TURNS   16u             /* calls in one frame: a loop */
#define FRAME   16u             /* milliseconds */
#define FRESH   3u              /* frames without another sleep: the loop is over */

static u32 g_turns, g_frame, g_slept_at;
static int g_kind, g_inside;

static void turn(int kind)
{
    const u32 now = bw_input_frame_number();

    if (now != g_frame) {
        g_frame = now;
        g_turns = 0;
    }
    if (++g_turns <= TURNS) {
        return;
    }
    if (kind == BW_BUSY_HALT && g_kind != kind) {
        fprintf(stderr, "eidos: the game stopped for good on its own error screen\n");
    }
    g_kind = kind;
    g_slept_at = now;
    OS_Sleep(FRAME);
}

int bw_busy_waiting(void)
{
    return g_kind != BW_BUSY_NO && bw_input_frame_number() - g_slept_at <= FRESH ? g_kind : BW_BUSY_NO;
}

int __real_WIH_DWC_PollSystem(void);

int __wrap_WIH_DWC_PollSystem(void)
{
    int r;

    g_inside = 1;                       /* (it calls the other one itself) */
    r = __real_WIH_DWC_PollSystem();
    g_inside = 0;
    turn(BW_BUSY_NET);
    return r;
}

void __real_GFL_USE_PollPowerExit(void);

void __wrap_GFL_USE_PollPowerExit(void)
{
    __real_GFL_USE_PollPowerExit();
    if (g_inside) {
        return;
    }
    turn(bw_overlay_is_loaded(ERROR_SCREEN) ? BW_BUSY_NET : BW_BUSY_HALT);
}
