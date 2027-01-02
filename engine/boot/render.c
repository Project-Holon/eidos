/*
 * engine/boot/render.c -- a frame's pictures, from the two engines to the window.
 */

#include "boot.h"
#include "beside.h"

u64 g_boot_render_ns;   /* this frame's 3D + 2D time, for the profiler */

/*
 * The GPU 3D layer for this frame, when the main engine shows one and the
 * snapshot is something the GPU path can draw.  The screen composed with the
 * 3D layer off goes to the presenter beside the one the CPU composed with its
 * own 1x 3D; the presenter shows the GPU's frame where the two differ.
 */
/* The one-screen world beyond the DS screen, where no 3D is: the main
 * engine's backdrop (BG palette entry 0) under its master brightness, as
 * the DS screen shows it (bg.c's 6-bit stage). */
static void boot_world_backdrop(BootRun *run, u32 bright)
{
    const u8 *pal = (const u8 *)bw_ds_ptr(0x05000000u);
    u16 c = pal != NULL ? bw_rd16(pal) : 0;
    u32 mode = (bright >> 14) & 3u, f = bright & 0x1Fu, rgb = 0, i;

    f = f > 16u ? 16u : f;
    for (i = 0; i < 3u; i++) {
        u32 c5 = ((u32)c >> (5u * i)) & 31u, c6 = c5 != 0u ? c5 * 2u + 1u : 0u;

        if (mode == 1u && f != 0u) {
            c6 += ((63u - c6) * f) >> 4;
        } else if (mode == 2u && f != 0u) {
            c6 -= (c6 * f) >> 4;
        }
        rgb |= (c6 * 255u / 63u) << (16u - 8u * i);
    }
    eidos_platform_set_world_backdrop(run->plat, rgb);
}

static void boot_gpu3d_do(BootRun *run, int behind_done, const char **why);
static int g_gpu_asked;         /* the GPU has been asked for a 3D frame */

/* The 3D's path for the next frame (the GPU, or the software rasteriser
 * when the GPU cannot take this one).  A change of path is logged with its
 * reason: the software rasteriser costs about 10 ms a frame more. */
static void boot_gpu3d(BootRun *run, int behind_done)
{
    static int last = -1;
    static const char *last_why;
    const char *why = "";

    if (run->plat != NULL) {
        /* Around a DS screen shown as a rectangle: black under that screen's
         * own master brightness (MASTER_BRIGHT, 0x0400006C the main engine's,
         * 0x0400106C the sub engine's; POWCNT1 bit 15 puts the main engine
         * on the upper screen), every frame: a fade to white whitens the
         * whole window, and black stays black whatever the last 3D frame
         * was. */
        int main_top = (bw_io_read16(0x04000304u) & 0x8000u) != 0, sc;
        u32 main_level = 0;

        for (sc = 0; sc < 2; sc++) {
            u32 bright = bw_io_read16((sc == 0) == main_top ? 0x0400006Cu : 0x0400106Cu);
            u32 f = bright & 0x1Fu, level;

            f = f > 16u ? 16u : f;
            level = ((bright >> 14) & 3u) == 1u ? 255u * f / 16u : 0u;
            eidos_platform_set_screen_fill(run->plat, sc, level);
            if ((sc == 0) == main_top) {
                main_level = level;
            }
        }
        /* The world beyond the DS screen the same way, until this frame's
         * 3D sets its own backdrop (boot_world_backdrop, below): a frame
         * with no 3D (the logos after a restart, shown for a moment in the
         * view held from before it) has no world, and kept the colour of
         * the last frame that had one. */
        eidos_platform_set_world_backdrop(run->plat, main_level * 0x010101u);
    }
    boot_gpu3d_do(run, behind_done, &why);
    if (run->plat != NULL && eidos_platform_gpu3d(run->plat) && (run->gpu3d_ok != last || (!run->gpu3d_ok && why != last_why))) {
        const G3dSnapshot *snap = g3d_hw_snapshot();

        fprintf(stderr, "eidos: 3D %s from frame %llu%s%s (snapshot flags 0x%X)\n",
                run->gpu3d_ok ? "on the GPU" : "on the software rasteriser",
                (unsigned long long)eidos_frame_count(&run->loop), why[0] != '\0' ? ": " : "", why,
                snap != NULL ? (unsigned)snap->unsupported : 0xFFFFFFFFu);
        last = run->gpu3d_ok;
        last_why = why;
    }
}

static void boot_gpu3d_do(BootRun *run, int behind_done, const char **why)
{
    const G3dSnapshot *snap;
    u32 dispcnt, bright;
    int main_on_top, screen;
    u32 bmode;

    const int was_ok = run->gpu3d_ok;

    run->gpu3d_ok = 0;
    if (run->plat == NULL || !eidos_platform_gpu3d(run->plat)) {
        return;
    }
    boot_draw_drop();
    snap = g3d_hw_snapshot();
    dispcnt = bw_io_read32(0x04000000u);
    if (snap == NULL || snap->unsupported != 0u || (dispcnt & 0x8u) == 0u
        || (dispcnt & 0x100u) == 0u || ((dispcnt >> 16) & 3u) != 1u) {
        (void)eidos_platform_set_3d(run->plat, -1, NULL, NULL, 1, 0, 0.f, 0);
        run->gpu3d_ok = snap != NULL && snap->unsupported == 0u;
        *why = snap == NULL ? "no snapshot" : snap->unsupported != 0u ? "a feature the GPU path lacks" : "";
        return;
    }
    if (run->only3d) {
        ;       /* the 3D alone is shown: no 2D of its screen (below) */
    } else if (run->gpu2d3d) {
        /* phase 3: the 2D shader composes the 3D from the GPU's frame */
        const G2dGpuFrame *mf = g2d_gpu_frame(0);

        if (mf == NULL || !mf->valid) {
            *why = "no 2D frame for the shader";
            return;
        }
        main_on_top = (bw_io_read16(0x04000304u) & 0x8000u) != 0;
        if (!(eidos_ui_enabled() && eidos_platform_world_active(run->plat))) {
            if (eidos_platform_set_3d2d(run->plat, main_on_top ? 0 : 1, snap,
                                        eidos_settings_internal_scale()) == 0) {
                run->gpu3d_ok = 1;
            } else {
                *why = "the GPU did not draw the frame (set_3d2d)";
            }
            return;
        }
        /* the world view: its own composite, with the screens it takes
         * made by the shader (below) */
    } else if (!behind_done || run->behind == NULL) {
        *why = "the compositor did not make the screen with the 3D off";
        return;     /* the compositor did not make the 3D-off screen */
    }
    unsigned long long t_slow = bw_clock_ns();

    g_gpu_asked = 1;
    main_on_top = (bw_io_read16(0x04000304u) & 0x8000u) != 0;
    screen = main_on_top ? 0 : 1;
    bright = bw_io_read16(0x0400006Cu);
    boot_world_backdrop(run, bright);
    boot_slow_log("3D step: the world's backdrop", &t_slow);
    bmode = (bright >> 14) & 3u;
    {
        u32 f = bright & 0x1Fu;

        if (f > 16u) {
            f = 16u;
        }
        if (bmode == 0u || f == 0u) {
            /* A fade the game makes with the 2D brightness effect (BLDCNT
             * brighten or darken, BLDY) on the 3D layer, not the master
             * brightness: the GPU's 3D takes it the same way, so the 3D
             * fades with the 2D (in the one-screen world, all of it). */
            u32 bld = bw_io_read16(0x04000050u), fx = (bld >> 6) & 3u;

            if ((fx == 2u || fx == 3u) && (bld & 1u) != 0u) {
                bmode = fx == 2u ? 1u : 2u;
                f = bw_io_read16(0x04000054u) & 0x1Fu;
                if (f > 16u) {
                    f = 16u;
                }
            }
        }
        /* What 2D the game blends over the 3D (the battle's message box):
         * the screen with an opaque black 3D layer, beside the one with the
         * sentinel.  Only when the screen was composed with the sentinel,
         * and only when a 2D pixel can blend over the 3D at all: BG0 (the 3D
         * layer) is one of BLDCNT's second targets.  Otherwise it is a
         * second compose of the main screen every frame for nothing. */
        const u8 *zero = NULL;

        if (run->gpu2d3d || run->only3d) {
            const BootDraw3d d = { screen, NULL, snap, eidos_settings_internal_scale(),
                                   bmode == 1u || bmode == 2u ? (int)bmode : 0, (float)f / 16.f, 0, run->only3d, was_ok };

            if (boot_draw_3d(run, &d) == 0) {
                run->gpu3d_ok = 1;
            } else {
                *why = "the GPU did not draw the frame (set_3d_from2d)";
            }
            boot_slow_log("3D step: the 3D drawn for the 2D shader", &t_slow);
            return;
        }
        if (!run->gpu_real && (bw_io_read16(0x04000050u) & 0x0100u) != 0u
            && g2d_hw_main_blended_over_3d()) {
            /* only when the frame's compose blended 2D over the 3D at all:
             * otherwise the second compose finds nothing (the field) */
            if (run->black3d == NULL) {
                u32 k;

                run->black3d = (u8 *)calloc(1, (size_t)256 * 192 * 4);
                for (k = 0; run->black3d != NULL && k < 256u * 192u; k++) {
                    run->black3d[k * 4u + 3] = 255;
                }
            }
            if (run->zero == NULL) {
                run->zero = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            if (g2d_hw_main_zero_done()) {
                zero = run->zero;       /* made by the frame's own compose */
            } else if (run->black3d != NULL && run->zero != NULL
                       && g2d_hw_main_graphics_dsmem(run->black3d, run->zero) == 0) {
                zero = run->zero;
            }
        }
        boot_slow_log("3D step: the screen with a black 3D layer", &t_slow);
        eidos_platform_set_3d_zero(run->plat, zero);
        /* a move's effect background past the DS screen's sides (the
         * world's wide_bg): the screen with every text BG scrolled 256
         * pixels further, the columns a 512-wide map shows past either
         * edge (a world the 2D shader composes makes its own) */
        if (eidos_platform_world_wide_bg(run->plat)) {
            if (run->side == NULL) {
                run->side = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            eidos_platform_set_3d_side(run->plat, run->side != NULL
                                       && g2d_hw_main_shifted_dsmem(256u, run->side) == 0 ? run->side : NULL);
        } else {
            eidos_platform_set_3d_side(run->plat, NULL);
        }
        boot_slow_log("3D step: the wide view's side columns", &t_slow);
        const u8 *behind = run->behind;
        int real = run->gpu_real;

        if (real && eidos_ui_enabled() && eidos_platform_world_active(run->plat) && run->hi_n == 1u) {
            /* The one-screen world of a frame the display capture reads (a story scene over both DS screens).
             * Its compose had the real 3D frame, which the world's wide view squeezes into the DS screen: where
             * that picture has no 3D is not where the window's has none, and the sky was black at the sides.
             * The world is composed with the sentinel's screens, as in every other frame. */
            u8 *dst = screen == 0 ? run->hi_top : run->hi_bottom;

            if (dst != NULL && boot_sentinel_pair(run) == 0) {
                memcpy(dst, run->cap_a, (size_t)256 * 192 * 4);
                behind = run->cap_behind;
                real = 0;
            }
        }
        const BootDraw3d d = { screen, behind, snap, eidos_settings_internal_scale(),
                               bmode == 1u || bmode == 2u ? (int)bmode : 0, (float)f / 16.f, real, 0, was_ok };

        if (boot_draw_3d(run, &d) == 0) {
            run->gpu3d_ok = 1;
        } else {
            *why = "the GPU did not draw the frame (set_3d)";
        }
        boot_slow_log("3D step: the 3D drawn and handed to the presenter", &t_slow);
    }
}

u8 *boot_sentinel(BootRun *run)
{
    if (run->sentinel == NULL) {
        u32 k;

        run->sentinel = (u8 *)malloc((size_t)256 * 192 * 4);
        for (k = 0; run->sentinel != NULL && k < 256u * 192u; k++) {
            run->sentinel[k * 4u + 0] = 84;
            run->sentinel[k * 4u + 1] = 168;
            run->sentinel[k * 4u + 2] = 52;
            run->sentinel[k * 4u + 3] = 255;
        }
    }
    return run->sentinel;
}

/*
 * The one-screen layout, once per frame before the frame is rendered: tell
 * the interface layer when the layout changes, and in layout ONE ask it
 * what to show (eidos_ui_frame), hand the view and the canvas to the
 * presenter, and give the geometry engine the widening for the next frame
 * so the game's own culling sees the wider view.  The widening applies only
 * while the GPU draws this scene's 3D (gpu3d_ok): the CPU rasteriser draws
 * at the DS shape and must not be fed a widened projection.  Outside layout
 * ONE everything is as before: a fallback view, no canvas, scale 1:1.
 */
static void boot_ui_frame(BootRun *run)
{
    static int was_one = -1;
    int one;
    EidosUiFrame in;
    EidosUiView view;
    const EidosUiCanvas *canvas = NULL;
    s32 kx = 4096, ky = 4096;

    if (run->plat == NULL) {
        return;
    }
    /* (with a presenter that cannot show the interface, the one-screen
     * layout is the game's two screens and the game's own controls) */
    boot_last_layout_keep(eidos_platform_layout(run->plat));
    one = eidos_platform_layout(run->plat) == EIDOS_LAYOUT_ONE && eidos_platform_presents_ui(run->plat);
    if (one != was_one) {
        was_one = one;
        eidos_ui_set_enabled(one);
        if (!one) {
            eidos_platform_text_mode(run->plat, 0);
            eidos_platform_set_view(run->plat, NULL);
            eidos_platform_set_ui_canvas(run->plat, NULL);
            eidos_platform_set_ui_over(run->plat, NULL);
            eidos_platform_set_touch_controls(run->plat, NULL, 0);
            g3d_hw_set_view_scale(4096, 4096);
        }
    }
    if (!one) {
        boot_ds_gimmick_step();
        return;
    }
    if (g_boot_dsgim.up) {
        g_boot_dsgim.up = 0;         /* (the layout changed with the control up: the interface's is the control now) */
        g_boot_dsgim.have_save = 0;
    }
    memset(&in, 0, sizeof(in));
    memset(&view, 0, sizeof(view));
    view.zoom = 1.0f;
    {
        /* the interface covers the whole window and is told what the
         * system covers on each side (a phone's notch, its corners, the
         * home indicator), where it keeps nothing to read or touch */
        int sx, sy, sw, sh;

        eidos_platform_window_size(run->plat, &in.win_w, &in.win_h);
        eidos_platform_safe_area(run->plat, &sx, &sy, &sw, &sh);
        if (sw > 0 && sh > 0) {
            in.safe_l = sx;
            in.safe_t = sy;
            in.safe_r = in.win_w - sx - sw;
            in.safe_b = in.win_h - sy - sh;
        }
        (void)eidos_platform_mouse(run->plat, &in.mouse);
    }
    in.buttons = bw_input_filtered(eidos_platform_buttons(run->plat));
    in.frame = bw_input_frame_number();
    /* The two screens as the game composed them last frame, at 1x (a
     * GPU-drawn 3D area holds the compositor's placeholder colour). */
    if (run->hi_n != 0u && run->hi_top != NULL && run->hi_bottom != NULL) {
        const u8 *src[2];
        int i;

        src[0] = run->hi_top;
        src[1] = run->hi_bottom;
        for (i = 0; i < 2; i++) {
            if (run->hi_sn[i] == 1u) {
                in.screen_rgba[i] = src[i];
                continue;
            }
            if (run->ui_px[i] == NULL) {
                run->ui_px[i] = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            if (run->ui_px[i] != NULL) {
                g2d_hw_box_downsample(src[i], run->hi_sn[i], run->ui_px[i]);
                in.screen_rgba[i] = run->ui_px[i];
            }
        }
    }
    {
        /* the OBJ layers a recipe asked for last frame */
        int want = eidos_ui_objs_wanted(), i;

        for (i = 0; i < 2; i++) {
            if ((want & (1 << i)) == 0) {
                continue;
            }
            if (run->ui_objs[i] == NULL) {
                run->ui_objs[i] = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            if (run->ui_objs[i] != NULL && g2d_hw_objs_dsmem(i, run->ui_objs[i]) == 0) {
                in.objs_rgba[i] = run->ui_objs[i];
            }
        }
    }
    {
        /* typing, for a recipe that asked for it last frame */
        static char typed[128];

        if (eidos_platform_take_text(run->plat, typed, (int)sizeof(typed)) > 0) {
            in.text = typed;
        }
    }
    in.touch_keys = eidos_platform_touch_keys(run->plat);   /* the on-screen controller lights them */
    in.touch_stick = eidos_platform_touch_stick(run->plat, &in.touch_stick_dx, &in.touch_stick_dy);
    {
        /* the hints name the keys of the device the player used last */
        const char *names[12];

        eidos_platform_key_names(run->plat, names);
        ui_set_key_names(names);
        /* the pad's icons: the player's choice, or the pad's own kind */
        {
            int icons = eidos_settings_get(EIDOS_OPT_PAD_ICONS);

            ui_set_pad_family(icons > 0 ? icons - 1 : eidos_platform_pad_family(run->plat));
        }
    }
    {
        /* EIDOS_UI_TIME: the interface's cost, the mean over 300 frames */
        static u64 spent, worst;
        static u32 n;
        u64 t0 = eidos_platform_now_ns(run->plat), dt;

        ui_lang_set(bw_lang_language());     /* the labels in the game's language */
        eidos_ui_frame(&in, &view, &canvas);
        eidos_platform_text_mode(run->plat, eidos_ui_text_wanted());
        eidos_platform_set_view(run->plat, &view);
        eidos_platform_set_ui_canvas(run->plat, canvas);
        eidos_platform_set_ui_over(run->plat, eidos_ui_over());    /* (the parts at the interface's own scale) */
        {
            /* the on-screen controller's controls, for the fingers on them */
            EidosTouchControl tc[EIDOS_TOUCH_CONTROLS_MAX];

            eidos_platform_set_touch_controls(run->plat, tc, eidos_ui_touch_controls(tc, EIDOS_TOUCH_CONTROLS_MAX));
        }
        dt = eidos_platform_now_ns(run->plat) - t0;
        if (eidos_prof_on) {
            eidos_prof_end(EIDOS_PROF_UI, eidos_prof_begin() - dt);
        }
        spent += dt;
        worst = dt > worst ? dt : worst;
        if (++n == 300) {
            if (getenv("EIDOS_UI_TIME") != NULL) {
                fprintf(stderr, "eidos: ui time %s mean %.2f ms worst %.2f ms\n",
                        eidos_ui_scene_name(), (double)spent / n / 1e6, (double)worst / 1e6);
            }
            spent = worst = 0;
            n = 0;
        }
    }
    if (run->gpu3d_ok) {
        eidos_platform_view_scale(run->plat, &kx, &ky);
    }
    g3d_hw_set_view_scale(kx, ky);
}

/* The 2D screens composed by the GPU (docs/gpu-2d.md): the "GPU drawing"
 * setting, on by default; EIDOS_G2D_GPU=0 or 1 overrides it (tests). */
static int boot_gpu2d_on(void)
{
    const char *env = getenv("EIDOS_G2D_GPU");

    if (env != NULL && env[0] != '\0') {
        return env[0] != '0';
    }
    return eidos_settings_get(EIDOS_OPT_GPU_2D) != 0;
}

/*
 * EIDOS_G2D_GPU_CHECK (docs/gpu-2d.md, phase 1): every frame both engines
 * are also composed by the GPU shader and compared with the CPU's screens;
 * a line every 120 frames gives the frames compared and the pixels that
 * differ, and the first different pixel of a frame is named.
 */
static void boot_gpu2d_check(BootRun *run)
{
    static u8 *gpu;
    static unsigned long frames, bad_frames, bad_px, skipped, calls;
    static int logged;
    int slot;

    g2d_gpu_export(1);      /* the next frames' composes fill the frames */
    if (gpu == NULL) {
        gpu = (u8 *)malloc((size_t)256 * 192 * 4);
        if (gpu == NULL) {
            return;
        }
    }
    for (slot = 0; slot < 2; slot++) {
        const G2dGpuFrame *f = g2d_gpu_frame(slot);
        const u8 *cpu;
        unsigned long diff = 0;
        int i, first = -1;

        if (f == NULL || !f->valid || run->hi_sn[f->screen] != 1u
            || eidos_platform_gpu2d(run->plat, f, gpu) != 0) {
            static unsigned long why[4];

            why[f == NULL || !f->valid ? 0 : run->hi_n != 1u ? 1 : run->hi_sn[f->screen] != 1u ? 2 : 3]++;
            if (++skipped % 600u == 0u) {
                fprintf(stderr, "g2d gpu check skipped: invalid %lu scale %lu screen scale %lu gl %lu\n",
                        why[0], why[1], why[2], why[3]);
            }
            continue;
        }
        cpu = f->screen == 0 ? run->hi_top : run->hi_bottom;
        if (cpu == NULL) {
            continue;
        }
        for (i = 0; i < 256 * 192; i++) {
            if (memcmp(cpu + i * 4, gpu + i * 4, 3) != 0) {
                if (first < 0) {
                    first = i;
                }
                diff++;
            }
        }
        frames++;
        if (diff != 0) {
            bad_frames++;
            bad_px += diff;
            if (logged < 20) {
                logged++;
                fprintf(stderr, "g2d gpu: frame %u screen %d: %lu pixels differ, first (%d, %d) cpu %u %u %u gpu %u %u %u\n",
                        (unsigned)bw_input_frame_number(), f->screen, diff, first % 256, first / 256,
                        cpu[first * 4], cpu[first * 4 + 1], cpu[first * 4 + 2],
                        gpu[first * 4], gpu[first * 4 + 1], gpu[first * 4 + 2]);
            }
        }
    }
    if (++calls % 240u == 0u) {
        fprintf(stderr, "g2d gpu check: %lu screens compared, %lu differ (%lu pixels), %lu skipped\n",
                frames, bad_frames, bad_px, skipped);
    }
}

static BootSwitch g_gpu_check;     /* EIDOS_G2D_GPU_CHECK */

void boot_render(void *user, u8 *top, u8 *bottom)
{
    BootRun *run = (BootRun *)user;

    (void)top;
    (void)bottom;
    if (run->ff_skip && eidos_ui_quiet()) {
        /* the style chooser's preview covers the game while it goes to
         * another screen, and this frame is not shown: the interface has
         * nothing to draw for it (it runs with the frames that are shown) */
        return;
    }
    boot_ui_frame(run);
    if (run->plat != NULL) {
        eidos_platform_pictures(run->plat);
    }
    if (run->ff_skip || run->lag_skip) {
        return;     /* fast forward, or badly behind: this frame is not shown (boot_frame) */
    }
    if (run->refresh) {
        return;     /* the field's pictures are made between the ticks (refresh.c) */
    }
    boot_render_screens(run);
}

/* The game's screens, 2D and 3D, as they stand now. */
void boot_render_screens(BootRun *run)
{
    u32 unsupported[2];
    u64 t0 = eidos_prof_begin();
    const u8 *rgba3d;
    u32 n;
    int top_fresh;              /* run->hi_top holds a new picture (the flash watch) */
    u32 need;                   /* the screens made this frame (boot_screens_needed) */
    int gpu_check;              /* EIDOS_G2D_GPU_CHECK: the GPU 2D check mode */

    if (eidos_ui_quiet() && (bw_io_read32(0x04000064u) & 0x80000000u) == 0u) {
        /* the preview's cut covers the whole window: the game's screens and
         * its 3D are not drawn for it (the frame shown is the cut over the
         * last picture; not while the display capture reads the frame) */
        return;
    }
    /*
     * The 3D renders at the scale set before its swap, so a change shows one
     * frame late.  With the GPU rasteriser the CPU renders the 3D at 1x only
     * (the 2D layer priorities and the capture need it) and the GPU draws the
     * same polygons at the chosen resolution.  Without it, or for a frame that
     * uses a feature the GPU path lacks, the CPU rasteriser draws the frame at
     * the chosen scale, held at BOOT_CPU_3D_MAX: its cost grows with n
     * squared (about 360 ms a frame at 6x).
     */
    {
        u32 want = (u32)eidos_settings_internal_scale();
        int gpu = run->plat != NULL && eidos_platform_gpu3d(run->plat);
        /* (a one-screen page that composes a screen with its 3D itself asks
         * for the frame at DS size: the CPU draws it too, at 1x) */
        /* (until the GPU has been asked for its first frame it is expected to draw it: the rasteriser's, 0.6 s on a
         * Vita for the title's, would not be shown.  A frame the GPU lacks something for is the rasteriser's in any
         * case, engine/g3d/hw3d.c) */
        const int ok = run->gpu3d_ok || !g_gpu_asked;
        int wanted = gpu && ok && eidos_ui_3d_wanted();
        int skip = gpu && ok && !wanted;

        g3d_hw_snapshot_enable(gpu);
        g3d_hw_skip_raster(skip);
        if (skip || wanted) {
            g3d_hw_set_scale(1u);
        } else {
            g3d_hw_set_scale(want > BOOT_CPU_3D_MAX ? BOOT_CPU_3D_MAX : want);
        }
    }
    rgba3d = g3d_hw_frame();
    n = g3d_hw_frame_scale();
    run->frame1x_valid = 0;
    run->gpu_real = 0;
    run->nocap = 0;
    if (run->plat != NULL && eidos_platform_gpu3d(run->plat)) {
        const G3dSnapshot *snap = g3d_hw_snapshot();

        if (snap != NULL && snap->unsupported == 0u) {
            u32 dispcnt = bw_io_read32(0x04000000u);
            u32 cap = bw_io_read32(G2D_HW_DISPCAPCNT);
            int main3d = (dispcnt & 0x8u) && (dispcnt & 0x100u);
            int graphics = ((dispcnt >> 16) & 3u) == 1u;

            if (run->frame1x == NULL) {
                run->frame1x = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            run->nocap = boot_capture_unseen(run);
            if ((cap & 0x80000000u) && !run->nocap) {
                /* The display capture reads the 3D layer: it needs the real
                 * frame at DS size.  When that frame only feeds the capture
                 * (the screen shows VRAM) the read does not wait for the GPU
                 * and arrives a frame late. */
                if (run->frame1x != NULL
                    && eidos_platform_read3d_1x(run->plat, snap, run->frame1x,
                                                !(main3d && graphics)) >= 0) {
                    rgba3d = run->frame1x;
                    n = 1u;
                    run->frame1x_valid = 1;
                    run->gpu_real = 1;
                }
            } else {
                /* The GPU draws the 3D layer itself; the 2D compositor only
                 * needs to know where it shows, so its 3D layer is one
                 * opaque unlikely colour. */
                if (boot_sentinel(run) != NULL) {
                    rgba3d = run->sentinel;
                    n = 1u;
                    run->frame1x_valid = 1;
                }
            }
        }
    }
    eidos_prof_end(EIDOS_PROF_G3D, t0);
    if (run->hi_n != n) {
        size_t bytes = (size_t)256 * n * 192 * n * 4;

        free(run->hi_top);
        free(run->hi_bottom);
        run->hi_top = (u8 *)calloc(1, bytes);
        run->hi_bottom = (u8 *)calloc(1, bytes);
        if (run->hi_top == NULL || run->hi_bottom == NULL) {
            bw_panic("eidos_boot", 0, "out of memory for the screens");
        }
        run->hi_n = n;
    }
    run->hi_sn[0] = run->hi_sn[1] = 1u;
    /* phase 3 (docs/gpu-2d.md): with the GPU 2D path on, the main screen's
     * 3D layer is the GPU's own frame in the 2D shader; the CPU's screens
     * with the 3D off and over black are not needed (the one-screen world
     * gets them from the shader too).  Not with the capture (it reads the
     * real frame) nor in the check mode. */
    run->gpu2d = run->plat != NULL && boot_gpu2d_on() && eidos_platform_gpu2d_ready(run->plat);
    /* phase 2 asks the composes for their frames; phase 4 leaves the
     * screens the GPU composes to it (not while the check compares) */
    gpu_check = boot_switch(&g_gpu_check, "EIDOS_G2D_GPU_CHECK") != NULL;
    g2d_gpu_export(run->gpu2d || gpu_check);
    /* (the two-screen layouts' gimmick control is painted on the CPU's lower screen: boot_ds_gimmick_paint) */
    g2d_gpu_skip_cpu(run->gpu2d && !gpu_check && !g_boot_dsgim.up);
    run->gpu2d3d = run->gpu2d && run->frame1x_valid && !run->gpu_real
                   && !gpu_check;
    need = boot_screens_needed(run, n, gpu_check);
    g2d_gpu_main_3d(run->gpu2d3d);
    if (run->behind == NULL && run->plat != NULL && eidos_platform_gpu3d(run->plat)) {
        run->behind = (u8 *)calloc(1, (size_t)256 * 192 * 4);
    }
    {
        int behind_done = 0;
        BootCapture capt;

        boot_capture_plan(run, &capt);      /* (run->nocap: the 3D alone, capt.only) */
        /* a frame that can blend 2D over the GPU's 3D (BG0 a second target)
         * also gets its screen over a black 3D layer from the same compose
         * (boot_gpu3d) */
        g2d_hw_main_zero_request(NULL);
        if (run->plat != NULL && eidos_platform_gpu3d(run->plat) && !run->gpu_real && !run->gpu2d3d
            && (bw_io_read16(0x04000050u) & 0x0100u) != 0u) {
            if (run->zero == NULL) {
                run->zero = (u8 *)calloc(1, (size_t)256 * 192 * 4);
            }
            g2d_hw_main_zero_request(run->zero);
        }
        {
            unsigned long long ts = bw_clock_ns();

            {
                /* the screens as the engines that draw them (POWCNT1 bit 15) */
                u32 leave = ~need & 3u;

                if ((bw_io_read16(0x04000304u) & 0x8000u) == 0u) {
                    leave = ((leave & 1u) << 1) | (leave >> 1);
                }
                g2d_hw_leave_out(leave | (run->nocap ? 4u : 0u));
            }
            (void)g2d_hw_render_dsmem_adaptive_ex(
                n, rgba3d, run->hi_top, run->hi_bottom, unsupported, run->hi_sn,
                run->frame1x_valid && !run->gpu2d3d ? run->behind : NULL, &behind_done);
            boot_slow_log("the 2D screens composed", &ts);
        }
        {
            unsigned long long t3 = eidos_prof_begin();
            unsigned long long ts = bw_clock_ns();

            boot_gpu3d(run, behind_done);
            boot_slow_log("the 3D drawn (boot_gpu3d)", &ts);
            boot_capture_run(run, &capt);
            boot_slow_log("the display capture", &ts);
            eidos_prof_end(EIDOS_PROF_BOOT3D, t3);
        }
    }
    if (run->plat != NULL && gpu_check) {
        boot_gpu2d_check(run);
    }
    run->stale = ~need & 3u;
    top_fresh = (need & 1u) != 0u;
    if (run->gpu2d) {
        /* docs/gpu-2d.md, phase 2: a screen the shader can compose is shown
         * from its output; the CPU's stays for the readers that need it */
        int slot;

        for (slot = 0; slot < 2; slot++) {
            const G2dGpuFrame *f = g2d_gpu_frame(slot);

            if (f != NULL && f->valid && run->hi_sn[f->screen] == 1u && !(f->screen == 1 && g_boot_dsgim.up)) {
                /* (the lower screen under the two-screen layouts' gimmick control is the CPU's:
                 * boot_ds_gimmick_paint) */
                unsigned long long ts = bw_clock_ns();
                /* shown, and read by nobody (the interface's last frame says): its pixels stay on the GPU, and a
                 * reader that comes has them made (boot_screen_make) */
                const int unread = run->remake && g2d_gpu_cpu_skipped(slot)
                                   && ((u32)eidos_ui_screens_read() & (1u << f->screen)) == 0u
                                   && !(f->screen == 0 && boot_flash_on());

                g2d_gpu_unread(slot, unread);
                (void)eidos_platform_gpu2d_show(run->plat, f, f->screen);
                boot_slow_log("a 2D screen shown by the GPU", &ts);
                if (unread) {
                    run->stale |= 1u << f->screen;
                    if (f->screen == 0) {
                        top_fresh = 0;
                    }
                } else if (g2d_gpu_cpu_skipped(slot)) {
                    /* the readers of the pixels (the one-screen interface,
                     * the held screens) get the GPU's, a frame late; none
                     * when the last frame was not shown (fast forward) */
                    int got = eidos_platform_gpu2d_pixels(run->plat, f->screen,
                                                          f->screen == 0 ? run->hi_top : run->hi_bottom) == 0;

                    boot_slow_log("a 2D screen's pixels read back from the GPU", &ts);

                    if (!got && run->remake) {
                        run->stale |= 1u << f->screen;      /* (the first frame read again: none on its way) */
                    }
                    if (f->screen == 0) {
                        top_fresh = got;
                    }
                }
            }
        }
    }
    boot_ds_gimmick_paint(run);
    if (top_fresh) {
        boot_flash_watch(run, eidos_frame_count(&run->loop));
    }
    g_boot_render_ns = eidos_prof_on ? bw_clock_ns() - t0 : 0;
    eidos_prof_end(EIDOS_PROF_RENDER, t0);
}
