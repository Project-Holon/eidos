/*
 * engine/boot/capture.c -- the DS's display capture: which screens need the 3D
 * picture twice.
 */

#include "boot.h"

/*
 * One-screen: the DS screens the frame makes.
 *
 * The interface draws most scenes whole, over the 3D at the window's shape or
 * over a kept picture: neither DS screen is seen or read then, and its 2D is
 * not composed, copied or uploaded (eidos_platform_world_needs says what the
 * window can show, eidos_ui_screens_read what the interface reads).  A scene
 * that starts reading gets its picture made when it asks (boot_screen_make):
 * the game's state as it is then, one frame newer than the one a frame made
 * ahead would show.  EIDOS_DS_SCREENS=1: both are made, always.
 */
static BootRun *g_screen_run;

void boot_screen_make(int screen)
{
    BootRun *run = g_screen_run;
    G2dHwState hw;
    u32 uns = 0;
    u8 *out;
    int main_on_top;

    if (run == NULL || (run->stale & (1u << screen)) == 0u) {
        return;
    }
    out = screen == 0 ? run->hi_top : run->hi_bottom;
    if (out == NULL || run->hi_n != 1u) {
        return;
    }
    g2d_hw_state_from_dsmem(&hw);
    if (hw.io == NULL || hw.pal == NULL || hw.oam == NULL) {
        return;
    }
    g2d_tables_init();
    main_on_top = (bw_io_read16(0x04000304u) & 0x8000u) != 0;
    if ((screen == 0) == main_on_top) {
        (void)g2d_hw_render_engine(&hw, G2D_HW_MAIN, boot_sentinel(run), out, &uns);
    } else {
        (void)g2d_hw_render_engine(&hw, G2D_HW_SUB, NULL, out, &uns);
    }
    run->stale &= ~(1u << screen);
}

/* EIDOS_DS_SCREENS=1: both DS screens are made, always. */
static int boot_screens_both(void)
{
    static int both = -1;

    if (both < 0) {
        const char *e = getenv("EIDOS_DS_SCREENS");

        both = e != NULL && e[0] == '1';
    }
    return both;
}

/*
 * A frame whose display capture nothing shows: the one-screen world shows the
 * captured screen as its live 3D alone (boot_capture_run; the title), so the
 * 3D is not read back, the main screen not composed and the capture not made.
 * The bank keeps what it holds: it is shown by the DS screen only, and a
 * layout with the DS screens captures again from its first frame on.
 */
int boot_capture_unseen(BootRun *run)
{
    u32 cap = bw_io_read32(G2D_HW_DISPCAPCNT), dc = bw_io_read32(0x04000000u), mode = (cap >> 29) & 3u;
    int main_screen = (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1;
    const G3dSnapshot *snap;

    if ((cap & 0x80000000u) == 0u || boot_screens_both() || run->plat == NULL || !eidos_ui_enabled()
        || !eidos_platform_gpu3d(run->plat) || !run->gpu3d_ok || eidos_settings_internal_scale() < 2
        || !eidos_platform_world_2d_hidden(run->plat, main_screen)) {
        return 0;
    }
    snap = g3d_hw_snapshot();
    /* (the plain fields, as boot_capture_plan asks) */
    if (snap == NULL || snap->unsupported != 0u || ((cap >> 20) & 3u) != 3u || ((cap >> 18) & 3u) != 0u || (cap & 0x01000000u) != 0u
        || (dc & 0x8u) == 0u || (dc & 0x100u) == 0u || ((dc >> 16) & 3u) != 2u || ((dc >> 18) & 3u) != ((cap >> 16) & 3u)
        || mode == 1u || (mode >= 2u && ((cap & 0x02000000u) != 0u || ((cap >> 26) & 3u) != 0u))) {
        return 0;
    }
    return (((u32)eidos_platform_world_needs(run->plat, main_screen) | (u32)eidos_ui_screens_read()) & (1u << main_screen)) == 0u
        && !(main_screen == 0 && boot_flash_on());
}

/* The screens to make this frame. */
u32 boot_screens_needed(BootRun *run, u32 n, int gpu_check)
{
    const G3dSnapshot *snap;
    u32 dispcnt = bw_io_read32(0x04000000u), need;
    int main_screen = (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1, only = -1;

    run->only3d = 0;
    run->remake = 0;
    if (boot_screens_both() || gpu_check || n != 1u || run->plat == NULL || !eidos_ui_enabled() || !eidos_platform_world_active(run->plat)
        || !eidos_platform_gpu3d(run->plat)) {
        return 3u;
    }
    g_screen_run = run;
    run->remake = 1;
    eidos_ui_set_screen_maker(boot_screen_make);
    snap = g3d_hw_snapshot();
    if (snap != NULL && snap->unsupported == 0u && run->gpu3d_ok && !run->gpu_real
        && (bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u) == 0u
        && (dispcnt & 0x8u) != 0u && (dispcnt & 0x100u) != 0u && ((dispcnt >> 16) & 3u) == 1u) {
        only = main_screen;
    }
    need = (u32)eidos_platform_world_needs(run->plat, only) | (u32)eidos_ui_screens_read();
    if (boot_flash_on()) {
        need |= 1u;
    }
    if (run->nocap) {
        need &= ~(1u << main_screen);
        return need;
    }
    if ((bw_io_read32(G2D_HW_DISPCAPCNT) & 0x80000000u) != 0u) {
        need |= 1u << main_screen;      /* the display capture reads the main engine */
    }
    run->only3d = only >= 0 && (need & (1u << only)) == 0u && eidos_platform_world_2d_hidden(run->plat, only);
    return need;
}

/* The main screen's graphics with the sentinel 3D layer into run->cap_a and with the 3D off into
 * run->cap_behind: what the one-screen world is composed with when the frame's own compose had the real 3D
 * (the display capture reads it).  0 when made. */
int boot_sentinel_pair(BootRun *run)
{
    if (run->cap_a == NULL) {
        run->cap_a = (u8 *)calloc(1, (size_t)256 * 192 * 4);
    }
    if (run->cap_behind == NULL) {
        run->cap_behind = (u8 *)calloc(1, (size_t)256 * 192 * 4);
    }
    if (run->cap_a == NULL || run->cap_behind == NULL || boot_sentinel(run) == NULL) {
        return -1;
    }
    return g2d_hw_main_graphics_pair_dsmem(run->sentinel, run->cap_a, run->cap_behind);
}

void boot_capture_plan(BootRun *run, BootCapture *c)
{
    u32 cap = bw_io_read32(G2D_HW_DISPCAPCNT);
    u32 dc = bw_io_read32(0x04000000u);
    u32 mode = (cap >> 29) & 3u;
    const G3dSnapshot *snap;

    memset(c, 0, sizeof(*c));
    c->bank = (int)((dc >> 18) & 3u);
    c->bankp = (const u8 *)bw_ds_try_ptr(0x06800000u + (u32)c->bank * 0x20000u);
    if (run->plat == NULL || !eidos_platform_gpu3d(run->plat)
        || eidos_settings_internal_scale() < 2 || c->bankp == NULL) {
        return;
    }
    snap = g3d_hw_snapshot();
    if (snap == NULL || snap->unsupported != 0u
        || (cap & 0x80000000u) == 0u          /* no capture this frame */
        || ((cap >> 20) & 3u) != 3u           /* not the whole screen */
        || ((cap >> 18) & 3u) != 0u           /* a write offset */
        || (cap & 0x01000000u) != 0u          /* source A is the 3D alone */
        || (dc & 0x8u) == 0u || (dc & 0x100u) == 0u
        || ((dc >> 16) & 3u) != 2u            /* the screen does not show a bank */
        || (u32)c->bank != ((cap >> 16) & 3u)) {
        return;
    }
    if (mode == 1u || (mode >= 2u && ((cap & 0x02000000u) != 0u
                                      || ((cap >> 26) & 3u) != 0u))) {
        return;
    }
    if (run->nocap) {
        c->plan = c->no2d = c->only = 1;
        return;
    }
    if (run->cap_b == NULL) {
        run->cap_b = (u8 *)malloc((size_t)256 * 192 * 4);
    }
    if (run->cap_b == NULL) {
        return;
    }
    c->blend = mode != 0u;
    c->eva = (int)((cap & 0x1Fu) > 16u ? 16u : (cap & 0x1Fu));
    c->evb = (int)(((cap >> 8) & 0x1Fu) > 16u ? 16u : ((cap >> 8) & 0x1Fu));
    if (c->blend && !(eidos_ui_enabled() && eidos_platform_world_active(run->plat))
        && !(run->cap_ok && run->cap_bank == c->bank
             && boot_bank_hash(c->bankp) == run->cap_hash)) {
        /* the GPU has no copy of what the bank holds: give it the bank */
        u32 k;

        for (k = 0; k < 256u * 192u; k++) {
            u32 v = (u32)c->bankp[k * 2u] | ((u32)c->bankp[k * 2u + 1u] << 8);

            run->cap_b[k * 4u + 0] = (u8)((v & 31u) * 255u / 31u);
            run->cap_b[k * 4u + 1] = (u8)(((v >> 5) & 31u) * 255u / 31u);
            run->cap_b[k * 4u + 2] = (u8)(((v >> 10) & 31u) * 255u / 31u);
            run->cap_b[k * 4u + 3] = 255;
        }
        c->b1x = run->cap_b;
    }
    /* The one-screen world with the screen's 2D layers left out (the title's
     * Press Start screen: the interface draws the logo and the text itself)
     * shows the 3D over the backdrop colour alone.  The screen's two 2D
     * pictures, each a whole compose of the main engine, are then looked at
     * by nothing, so they are not made. */
    c->no2d = eidos_ui_enabled()
              && eidos_platform_world_2d_hidden(run->plat, (bw_io_read16(0x04000304u) & 0x8000u) != 0 ? 0 : 1);
    if (c->no2d || boot_sentinel_pair(run) == 0) {
        c->plan = 1;
    }
}

void boot_capture_run(BootRun *run, const BootCapture *c)
{
    u32 dc = bw_io_read32(0x04000000u);
    u32 bright = bw_io_read16(0x0400006Cu), bmode = (bright >> 14) & 3u;
    u32 f = bright & 0x1Fu;
    int main_on_top = (bw_io_read16(0x04000304u) & 0x8000u) != 0;
    int show = 0;

    if (run->plat == NULL || !eidos_platform_gpu3d(run->plat)) {
        return;
    }
    if (f > 16u) {
        f = 16u;
    }
    if (c->plan && eidos_ui_enabled() && eidos_platform_world_active(run->plat)) {
        /*
         * The one-screen world: the screen that shows the capture (the
         * title's motion trail) is shown as its live 3D instead, drawn at
         * the window's shape like any other 3D screen, so the scene fills
         * the window; the trail is the price.  cap_a is the screen's
         * graphics with the sentinel 3D layer and cap_behind the same with
         * the 3D off: what eidos_platform_set_3d composes with.
         */
        int scr = main_on_top ? 0 : 1;
        u8 *dst = scr == 0 ? run->hi_top : run->hi_bottom;

        if (run->hi_n == 1u && dst != NULL && !c->no2d) {
            memcpy(dst, run->cap_a, (size_t)256 * 192 * 4);
        }
        if (c->only) {
            if (eidos_platform_set_3d_from2d(run->plat, scr, g3d_hw_snapshot(), eidos_settings_internal_scale(),
                                             bmode == 1u || bmode == 2u ? (int)bmode : 0, (float)f / 16.f, 1) == 0) {
                run->gpu3d_ok = 1;
            }
        } else if (eidos_platform_set_3d(run->plat, scr, run->cap_behind,
                                  g3d_hw_snapshot(),
                                  eidos_settings_internal_scale(),
                                  bmode == 1u || bmode == 2u ? (int)bmode : 0,
                                  (float)f / 16.f, 0) == 0) {
            run->gpu3d_ok = 1;
        }
        run->cap_ok = 0;
        eidos_platform_show_capture(run->plat, -1, 0, 0.f);
        return;
    }
    if (c->plan) {
        if (eidos_platform_capture_hires(run->plat, run->cap_a, run->cap_behind,
                                         g3d_hw_snapshot(),
                                         eidos_settings_internal_scale(),
                                         c->blend, c->eva, c->evb, c->b1x) == 0) {
            run->cap_ok = 1;
            run->cap_bank = c->bank;
            run->cap_hash = boot_bank_hash(c->bankp);
            show = 1;
        } else {
            run->cap_ok = 0;
        }
    } else if (run->cap_ok && c->bankp != NULL && ((dc >> 16) & 3u) == 2u
               && c->bank == run->cap_bank) {
        /* no capture this frame: the copy stands while the bank is as it was */
        if (boot_bank_hash(c->bankp) == run->cap_hash) {
            show = 1;
        } else {
            run->cap_ok = 0;
        }
    }
    if (f > 16u) {
        f = 16u;
    }
    eidos_platform_show_capture(run->plat, show ? (main_on_top ? 0 : 1) : -1,
                                bmode == 1u || bmode == 2u ? (int)bmode : 0,
                                (float)f / 16.f);
}

/*
 * The layout the player last played in: the launcher's Remaster and Classic
 * buttons choose it for one run (--layout one, --two-screens) and the
 * settings do not keep that.  A normal windowed start writes it beside the
 * settings (last_layout.txt) as it begins and whenever it changes;
 * --preview-move and --test-saves runs read it and never write it
 * (boot_last_layout_find).
 */
char g_boot_last_layout[1100];        /* the file; "": not kept by this run */

void boot_last_layout_keep(int layout)
{
    static const char *const names[3] = { "vertical", "horizontal", "one" };
    static int was = -1;
    FILE *f;

    if (layout == was || layout < 0 || layout > 2 || g_boot_last_layout[0] == '\0') {
        return;
    }
    was = layout;
    f = bw_fopen_utf8(g_boot_last_layout, "wb");
    if (f != NULL) {
        fprintf(f, "%s\n", names[layout]);
        fclose(f);
    }
}
