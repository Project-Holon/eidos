/*
 * engine/boot/hold.c -- the game held: the text while players load or save.
 */

#include "boot.h"
#include "../access/hooks.h"

/* ------------------------------------------------------------------ */
/* Multiplayer: the held game                                          */
/* ------------------------------------------------------------------ */

/* One line of the port's bitmap font into an RGBA screen of 256n x 192n,
 * centred, at row `y` of the DS screen, in white (ASCII only: the game's
 * font is not open yet). */
static void hold_text_bitmap(u8 *rgba, u32 n, int y, const char *text)
{
    const char *s = text;
    int len = 0;
    int x0;
    u32 ch;

    while (eidos_utf8_next(&s) != 0u) {
        len++;
    }
    x0 = (256 - len * EIDOS_FONT_ADVANCE) / 2;
    if (x0 < 2) {
        x0 = 2;
    }
    s = text;
    while ((ch = eidos_utf8_next(&s)) != 0u) {
        const u8 *g = eidos_font_glyph(ch);
        int r, c;

        for (r = 0; r < EIDOS_FONT_ROWS && g != NULL; r++) {
            for (c = 0; c < EIDOS_FONT_COLS; c++) {
                u32 px, py;

                if (!(g[r] & (0x10u >> c))) {
                    continue;
                }
                for (py = 0; py < n; py++) {
                    for (px = 0; px < n; px++) {
                        int X = (x0 + c) * (int)n + (int)px;
                        int Y = (y + r) * (int)n + (int)py;
                        u8 *d;

                        if (X < 0 || X >= 256 * (int)n || Y < 0 ||
                            Y >= 192 * (int)n) {
                            continue;
                        }
                        d = rgba + ((size_t)Y * 256u * n + (size_t)X) * 4u;
                        d[0] = d[1] = d[2] = 255;
                    }
                }
            }
        }
        x0 += EIDOS_FONT_ADVANCE;
        if (x0 > 256 - EIDOS_FONT_ADVANCE) {
            break;
        }
    }
}

/* One line in the game's font (the interface's, so a translation's own
 * letters show), centred at row `y` of the DS screen, in white. */
static void hold_text(u8 *rgba, u32 n, int y, const char *text)
{
    static EidosUiCanvas canvas;
    EidosUiCtx c;
    int w = ui_text_w(text, UI_FONT_SMALL);
    int x, yy;

    if (w <= 0) {
        hold_text_bitmap(rgba, n, y, text);
        return;
    }
    ui_begin(&c, &canvas, 256, 16, 1);
    if (canvas.rgba == NULL || canvas.w != 256) {
        hold_text_bitmap(rgba, n, y, text);
        return;
    }
    x = w < 252 ? (256 - w) / 2 : 2;
    (void)ui_text(&c, x, 2, text, 0xFFFFFFu, 0x404040, UI_FONT_SMALL, 1);
    for (yy = 0; yy < 16; yy++) {
        for (x = 0; x < 256; x++) {
            const u8 *s = canvas.rgba + ((size_t)yy * 256u + (size_t)x) * 4u;
            u32 px, py;

            if (s[3] == 0) {
                continue;
            }
            for (py = 0; py < n; py++) {
                int Y = (y - 2 + yy) * (int)n + (int)py;
                u8 *d;

                if (Y < 0 || Y >= 192 * (int)n) {
                    continue;
                }
                d = rgba + ((size_t)Y * 256u * n + (size_t)x * n) * 4u;
                for (px = 0; px < n; px++, d += 4) {
                    d[0] = s[0];
                    d[1] = s[1];
                    d[2] = s[2];
                }
            }
        }
    }
}

/* The held screen: the last frame, darkened, with the wait's text. */
static void hold_draw(u8 *dst, const u8 *src, u32 n, const char *line1,
                      const char *line2)
{
    size_t i;
    size_t bytes = (size_t)256 * n * 192 * n * 4;

    for (i = 0; i < bytes; i += 4) {
        dst[i] = (u8)(src[i] / 3);
        dst[i + 1] = (u8)(src[i + 1] / 3);
        dst[i + 2] = (u8)(src[i + 2] / 3);
        dst[i + 3] = src[i + 3];
    }
    if (line1 != NULL) {
        hold_text(dst, n, 84, line1);
    }
    if (line2 != NULL && line2[0] != '\0') {
        hold_text(dst, n, 100, line2);
    }
}

/*
 * Multiplayer holds the game (sdk/mp.h): a player dropped past the grace,
 * the host is gone, or this game lost the relay.  The game's own thread is
 * held here, in its halt hook, so nothing of the game runs; the network,
 * the multiplayer timers and the window go on.  The host's START starts
 * the game again when everyone is back.  A session that ends while held
 * (the host never came back) sends a joiner back to the title.
 */
void boot_mp_hold(BootRun *run)
{
    u8 *top = NULL;
    u8 *bottom = NULL;
    u8 *work = NULL;
    u32 n = run->hi_n;
    size_t bytes = (size_t)256 * n * 192 * n * 4;

    printf("eidos_boot: the game is held: %s\n", bw_mp_wait_text());
    fflush(stdout);
    boot_screen_make(0);
    boot_screen_make(1);
    if (n != 0u && run->hi_top != NULL && run->hi_bottom != NULL) {
        top = (u8 *)malloc(bytes);
        bottom = (u8 *)malloc(bytes);
        work = (u8 *)malloc(bytes);
        if (top != NULL && bottom != NULL && work != NULL) {
            memcpy(top, run->hi_top, bytes);
            memcpy(bottom, run->hi_bottom, bytes);
        }
    }
    while (bw_mp_paused()) {
        bw_mod_net_frame();
        bw_mp_frame();
        boot_discord_frame();
        if (run->plat != NULL) {
            if (!eidos_platform_pump(run->plat)) {
                boot_finish(0, "window closed");
            }
            if (bw_mp_is_host() && ((eidos_platform_buttons_pressed(run->plat) & EIDOS_PAD_START) || boot_net_test_held())) {
                (void)bw_mp_start();
            }
            ACC_HOOK(acc_port_held);
            if (top != NULL && bottom != NULL && work != NULL) {
                /* the code again, in case the players forgot it */
                char code_line[64];

                snprintf(code_line, sizeof code_line, ui_trf("Code: %s"), bw_mp_code());
                /* a host whose relay restarted shows its new code */
                hold_draw(work, top, n, ui_tr(bw_mp_wait_text()),
                          !bw_mp_is_host() ? ui_tr("The host starts the game.") :
                          bw_mp_relay_restarted()
                          ? ui_tr(bw_mp_end_reason()) : code_line);
                memcpy(run->hi_top, work, bytes);
                /* the bottom screen only dims: the text is on the top one,
                 * and the title's Multiplayer screen, when it is the one
                 * held, already shows the code there (the two overlapped) */
                hold_draw(work, bottom, n, NULL, NULL);
                memcpy(run->hi_bottom, work, bytes);
                eidos_platform_present_nn(run->plat, run->hi_top,
                                          (int)run->hi_sn[0], run->hi_bottom,
                                          (int)run->hi_sn[1]);
            }
            eidos_platform_wait_frame(run->plat);
            continue;
        }
        bw_mp_hold_wait();
    }
    if (top != NULL && bottom != NULL) {
        memcpy(run->hi_top, top, bytes);
        memcpy(run->hi_bottom, bottom, bytes);
    }
    free(top);
    free(bottom);
    free(work);
    if (bw_mp_state() == BW_MP_ENDED && !bw_mp_is_host()) {
        printf("eidos_boot: the session ended (%s); back to the title\n",
               bw_mp_end_reason());
        fflush(stdout);
        bw_mp_leave();
        g_boot_run_next = BOOT_RUN_TITLE;
        g_boot_restart_pending = 1;
    } else {
        printf("eidos_boot: the game goes on\n");
        fflush(stdout);
    }
}

/*
 * The host closes the window while its players' games are still saving
 * (they save at their next quiet moment after the host did): the window
 * stays, darkened, until every save is in, for up to 30 seconds.  The
 * network and the multiplayer timers go on; the game does not.
 */
#define BOOT_SAVE_WAIT_FRAMES (30 * 60)

void boot_mp_wait_saves(BootRun *run)
{
    u32 n = run->hi_n;
    size_t bytes = (size_t)256 * n * 192 * n * 4;
    u8 *work = NULL;
    int f;

    if (bw_mp_saves_pending() == 0) {
        return;
    }
    printf("eidos_boot: the window waits for %d player save(s)\n",
           bw_mp_saves_pending());
    fflush(stdout);
    boot_screen_make(0);
    boot_screen_make(1);
    if (n != 0u && run->hi_top != NULL && run->hi_bottom != NULL) {
        work = (u8 *)malloc(bytes);
    }
    for (f = 0; f < BOOT_SAVE_WAIT_FRAMES && bw_mp_saves_pending() > 0; f++) {
        char line[64];

        bw_mod_net_frame();
        bw_mp_frame();
        if (run->plat == NULL) {
            bw_mp_hold_wait();
            continue;
        }
        (void)eidos_platform_pump(run->plat);   /* a second close: still waits */
        snprintf(line, sizeof line, "%d of the players' saves to come",
                 bw_mp_saves_pending());
        ACC_HOOK(acc_port_notice, line);
        if (work != NULL) {
            u8 *top = (u8 *)malloc(bytes);
            u8 *bottom = (u8 *)malloc(bytes);

            if (top != NULL && bottom != NULL) {
                memcpy(top, run->hi_top, bytes);
                memcpy(bottom, run->hi_bottom, bytes);
                hold_draw(work, top, n, ui_tr("Saving everyone's games"), line);
                memcpy(run->hi_top, work, bytes);
                hold_draw(work, bottom, n, NULL, NULL);
                memcpy(run->hi_bottom, work, bytes);
                eidos_platform_present_nn(run->plat, run->hi_top,
                                          (int)run->hi_sn[0], run->hi_bottom,
                                          (int)run->hi_sn[1]);
                memcpy(run->hi_top, top, bytes);
                memcpy(run->hi_bottom, bottom, bytes);
            }
            free(top);
            free(bottom);
        }
        eidos_platform_wait_frame(run->plat);
    }
    free(work);
    printf("eidos_boot: %s\n", bw_mp_saves_pending() == 0
           ? "every player's save is in"
           : "closing without every player's save");
    fflush(stdout);
}
