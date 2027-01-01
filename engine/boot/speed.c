/*
 * engine/boot/speed.c -- fast forward: which frames are drawn and shown.
 */

#include "boot.h"

/* Fast forward (Tab): one frame in `speed` is composed and shown, the
 * rest neither, so the game's own work is most of what runs; composing a
 * frame costs more than running one, more so at higher resolutions.  The
 * 3D engine still works out every frame: a swap shows what was sent the
 * frame before, so a frame it skipped would show stale or empty.  A frame is
 * shown sooner when a display period (1/60 s) has passed, so the window
 * keeps its frame rate at any speed, unlimited (left Shift+Tab) included.  Not
 * while the display capture is on: it reads the drawn frame back into
 * VRAM for the game. */
void boot_speed_step(BootRun *run)
{
    int ff;
    u32 want;
    u64 limit_ns;

    /* No fast forward in a multiplayer session (host or joiner): the
     * other players run at the game's own speed. */
    eidos_platform_fast_forward_lock(bw_mp_state() != BW_MP_OFF &&
                                     bw_mp_state() != BW_MP_ENDED);
    ff = run->plat != NULL ? eidos_platform_fast_forward(run->plat) : 1;

    /* For even bounded speeds (2x, 4x), showing strictly 1 in every ff frames
     * locks presented frames to one parity (all even or all odd) and flips
     * randomly on timing jitter, causing 60 Hz alternating flame/glow sprites
     * (e.g. Darmanitan) to flicker.  Alternating odd strides (ff-1, ff+1)
     * keeps the exact average rate while alternating frame parity every show. */
    if (ff <= 1) {
        run->ff_alt = 0u;
        want = 1u;
        limit_ns = 16666667ull;
    } else if (ff < EIDOS_FAST_FORWARD_MAX && (ff & 1) == 0) {
        want = run->ff_alt ? (u32)(ff + 1) : (u32)(ff - 1);
        limit_ns = want > (u32)ff
            ? (16666667ull * (u64)want) / (u64)ff + 2000000ull
            : 16666667ull;
    } else {
        want = (u32)ff;
        limit_ns = 16666667ull;
    }

    run->ff_skip = ff > 1 && run->ff_since + 1u < want
        && eidos_platform_now_ns(run->plat) - run->ff_shown_ns < limit_ns
        && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u
        && !eidos_ui_script_draw();     /* a test's picture is about to be taken */
    if (run->ff_skip) {
        run->ff_since++;
    } else {
        run->ff_since = 0u;
        if (ff > 1 && ff < EIDOS_FAST_FORWARD_MAX && (ff & 1) == 0) {
            run->ff_alt ^= 1u;
        }
    }
}
