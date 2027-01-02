/*
 * games/bw2/boot.c -- the program of the Black 2/White 2 build.
 *
 * It installs the player's ARM9 image and overlays, resets the machine and
 * calls the game's NitroMain, as engine/boot/ does for Black.  A frame
 * passes each time every thread of the game waits (the OS layer's halt
 * hook).  With --window on it is a game to play (games/bw2/window.c);
 * without it the run is timed input in, pictures out.
 *
 *     eidos_bw2 --save-dir DIR [--data-root DIR] [--frames N] [--watchdog S]
 *               [--press BUTTONS@FRAME[:HOLD]] [--input FILE]
 *               [--shot N[,N...]] [--shot-every N] [--shot-dir DIR]
 *               [--read-log FILE] [--ram-dump N] [--g3d-trace N]
 *               [--window on] [--layout one|vertical|horizontal]
 *               [--outlines 0|1] [--scale 0..6] [--live FILE]
 *
 * --save-dir is required: a run never falls back to the player's own saves.
 * The run keeps the console's 59.83 frames a second.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(_WIN32)
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#else
#include <time.h>
#endif

#include "../../engine/boot/serve.h"
#include "../../engine/access/hooks.h"
#include "arm7/arm7.h"
#include "arm7/snd.h"
#include "armdata.h"
#include "audio.h"
#include "../../engine/boot/check_mod.h"
#include "dsmem.h"
#include "firmware.h"
#include "frame.h"
#include "g2d.h"
#include "hw3d.h"
#include "input.h"
#include "os.h"
#include "overlay.h"
#include "start.h"
#include "overlay_image.h"
#include "plat_crash.h"
#include "plat_save.h"
#include "plat_thread.h"
#include "port.h"
#include "save.h"
#include "save_move.h"
#include "mod_check.h"
#include "vfs_borrow.h"
#include "mods.h"
#include "vfs.h"
#include "save_slots.h"
#include "save_tidy.h"

#include "addrs.h"
#include "debug.h"
#include "live.h"
#include "online.h"
#include "readlog.h"
#include "window.h"
#include "../../engine/boot/vita_start.h"

/* engine/boot/ (boot.h has the shared program's whole state) */
int boot_launcher_arg(int argc, char **argv, int *i, int apply);
int boot_given_game(int *menu);
int eidos_settings_parse_arg(int argc, char **argv, int *i);   /* engine/platform/settings.h */
extern int g_boot_profile_given;

/* engine/ui/core/script.c: a test's own steps (ui.h) */
int eidos_ui_script_shot(char *name, int cap);
int eidos_ui_script_quit(void);
int eidos_ui_script_frozen(void);

extern const BwOvlImageSet bw_ovl_set_boot;     /* tools/ovlink.py */
extern const BwDataImage bw_arm9_data;          /* tools/armdata.py */
void bw_boot_link_init(void);                   /* tools/bootlink.py */
void NitroMain(void);                           /* the game's */
void bw_mod_restart_set_handler(void (*fn)(u32 flags));     /* sdk/mod_restart.c */

#define REG_DISPSTAT   0x04000004u
#define REG_VCOUNT     0x04000006u
#define REG_DISPCAPCNT 0x04000064u
#define FLAG_VBLANK    0x0001u
#define IRQ_VBLANK     0x0008u
#define VBLANK_LINE    192u
#define FRAME_CLOCKS   560190ull
#define CLOCK_HZ       33513982ull

#define SCREEN_BYTES (256u * 192u * 4u)
#define SHOTS_MAX    1024

/* The sine table (DS_SIN_COS, 4096 pairs of sine and cosine).  The overlays
 * read it through a header's inline function, where the name is not bound to
 * its DS address, so the program has it under its own name too: a copy of
 * the player's, taken before the game starts. */
extern s16 FX_SinCosTable_[4096 * 2];
s16 FX_SinCosTable_[4096 * 2];

typedef struct Bw2RunState {
    EidosFrameLoop loop;
    EidosFrameHooks hooks;
    unsigned long long limit;
    unsigned long long sound_rem;
    unsigned long long start_ns;
    unsigned long long shots[SHOTS_MAX];
    int shot_count;
    unsigned long long shot_every, ram_at, trace_at;
    const char *shot_dir;
    volatile unsigned seen;     /* frames passed, for the watchdog's thread */
    volatile int opening;       /* the window is being made: the graphics driver's time, not the game's */
    FILE *wav;                  /* the sound, written at the end's sizes */
    unsigned long long wav_frames, loud;
    int peak, compose_all, live;
    unsigned long long work_ns, work_max, work_from, work_at, work_n;
    Bw2WindowConfig wincfg;
    int window;                 /* 1 asked for, 2 open */
    u32 unsupported[2];         /* what the compositor could not draw, so far */
    u8 top[SCREEN_BYTES], bottom[SCREEN_BYTES];
} Bw2RunState;
static Bw2RunState *g_run_ptr;
#define g_run (*g_run_ptr)

/* The hardware's own changes to a register, without the write hooks. */
static u32 reg_read(u32 addr, u32 width)
{
    u32 v = 0;

    memcpy(&v, (const void *)bw_io(addr), width);
    return v;
}

static void reg_write(u32 addr, u32 width, u32 v)
{
    memcpy((void *)bw_io(addr), &v, width);
}

/*
 * Asked once a second by the watchdog's thread.  The game reads its save in some thousand requests of 256 bytes, and
 * no frame passes until it has all of them: on a PC that is busy with other work this took longer than the watchdog
 * waits.  So a request the card has answered counts as progress, as a frame does.  So does every second in which the
 * window is made: a graphics driver that builds the shaders for the first time took more than half a minute.
 * EIDOS_BW2_STALL=N: when no frame passed for N seconds, one line a second says how many requests were answered.
 */
static unsigned long long progress(void)
{
    static unsigned last, still, from, opening;
    static int after = -1;
    unsigned seen = g_run.seen + (opening += g_run.opening != 0 || bw2_online_held()), req = bw_arm7_fs_requests();

    if (after < 0) {
        const char *v = getenv("EIDOS_BW2_STALL");

        after = v != NULL ? (int)strtol(v, NULL, 10) : 0;
    }
    if (after > 0) {
        if (seen != last) {
            if (still >= (unsigned)after) {
                fprintf(stderr, "stall: frame %u passed after %u s, card requests %u\n", last, still, req - from);
            }
            last = seen;
            still = 0;
            from = req;
        } else if (++still >= (unsigned)after) {
            fprintf(stderr, "stall: frame %u, %u s, card requests %u\n", seen, still, req - from);
        }
    }
    return (unsigned long long)seen + req;
}

static void print_resident(void)
{
    const BwOverlayTable *t = bw_overlay_table();
    u32 i;

    printf("eidos_bw2: resident overlays:");
    for (i = 0; i < t->overlay_count; i++) {
        if (bw_overlay_is_loaded(t->overlays[i].id)) {
            printf(" %lu", (unsigned long)t->overlays[i].id);
        }
    }
    printf("\n");
}

static void report_context(void)
{
    printf("eidos_bw2: stopped at frame %llu\n", (unsigned long long)eidos_frame_count(&g_run.loop));
    print_resident();
    fflush(stdout);
}

/* The host function of a DS code address: the ARM9's table, then the overlay
 * resident over it. */
static void *resolve_code(unsigned int ds_addr, const char **name)
{
    const BwDataImage *img = bw_data_installed();
    BwDataFn fn;
    u32 i;

    for (i = 0; img != NULL && i < img->func_count; i++) {
        if (img->funcs[i].addr == ds_addr) {
            *name = img->funcs[i].name;
            return (void *)img->funcs[i].fn;
        }
    }
    fn = bw_ovl_code_entry(ds_addr);
    *name = "overlay code";
    return (void *)fn;
}

static void put32(FILE *f, u32 v)
{
    fputc((int)(v & 255u), f);
    fputc((int)(v >> 8 & 255u), f);
    fputc((int)(v >> 16 & 255u), f);
    fputc((int)(v >> 24), f);
}

/* 16-bit stereo; the sizes are right once it is written a second time. */
static void wav_header(void)
{
    u32 bytes = (u32)(g_run.wav_frames * 4u);

    rewind(g_run.wav);
    fwrite("RIFF", 1, 4, g_run.wav);
    put32(g_run.wav, 36u + bytes);
    fwrite("WAVEfmt ", 1, 8, g_run.wav);
    put32(g_run.wav, 16u);
    put32(g_run.wav, 0x00020001u);
    put32(g_run.wav, BW_AUDIO_RATE);
    put32(g_run.wav, BW_AUDIO_RATE * 4u);
    put32(g_run.wav, 0x00100004u);
    fwrite("data", 1, 4, g_run.wav);
    put32(g_run.wav, bytes);
}

static void sound(u32 frames)
{
    static s16 out[4096 * 2];
    u32 i;

    if (g_run.wav == NULL || frames > 4096u) {
        bw_snd_render(NULL, frames);
        return;
    }
    bw_snd_render(out, frames);
    for (i = 0; i < frames * 2u; i++) {
        int v = out[i] < 0 ? -out[i] : out[i];

        g_run.loud += v > 64;
        g_run.peak = v > g_run.peak ? v : g_run.peak;
    }
    fwrite(out, 4, frames, g_run.wav);
    g_run.wav_frames += frames;
}

/* What a frame costs: from the end of one wait to the start of the next. */
static void time_frame(unsigned long long n, unsigned long long now)
{
    unsigned long long d = now - g_run.work_from;

    if (g_run.work_from != 0) {
        g_run.work_ns += d;
        g_run.work_n++;
        if (d > g_run.work_max) {
            g_run.work_max = d;
            g_run.work_at = n;
        }
    }
    if (n % 600u == 0u && g_run.work_n != 0) {
        printf("eidos_bw2: work per frame: mean %.2f ms, longest %.2f ms (frame %llu)\n",
               (double)g_run.work_ns / 1e6 / (double)g_run.work_n, (double)g_run.work_max / 1e6, g_run.work_at);
        g_run.work_ns = g_run.work_n = g_run.work_max = 0;
    }
}

static void finish(int status)
{
    bw2_window_close();
    if (g_run.wav != NULL) {
        wav_header();
        printf("eidos_bw2: sound: %llu frames, highest sample %d, %llu samples above 64\n",
               g_run.wav_frames, g_run.peak, g_run.loud);
    }
    printf("eidos_bw2: ran %llu frames\n", (unsigned long long)eidos_frame_count(&g_run.loop));
    if ((g_run.unsupported[0] | g_run.unsupported[1]) != 0u) {
        printf("eidos_bw2: not drawn by the compositor: top 0x%02X, bottom 0x%02X (G2D_HW_UNSUP_*)\n",
               (unsigned)g_run.unsupported[0], (unsigned)g_run.unsupported[1]);
    }
    print_resident();
    fflush(NULL);
#if defined(__vita__)
    boot_vita_next();
#endif
    _Exit(status);
}

/* The window's own end (engine/boot/refresh.c). */
void boot_finish(int status, const char *why)
{
    printf("eidos_bw2: %s\n", why);
    finish(status);
}

/* ---- pictures ------------------------------------------------------------ */

static void compose(void)
{
    u32 un[2] = { 0u, 0u };

    (void)g2d_hw_render_dsmem(g3d_hw_frame(), g_run.top, g_run.bottom, un);
    g_run.unsupported[0] |= un[0];
    g_run.unsupported[1] |= un[1];
}

static int shot_wanted(unsigned long long n)
{
    int i;

    if (bw2_live_shot() != NULL) {
        return 1;
    }
    for (i = 0; i < g_run.shot_count; i++) {
        if (g_run.shots[i] == n) {
            return 1;
        }
    }
    return g_run.shot_every != 0 && n % g_run.shot_every == 0;
}

/* Both screens, one over the other, as a 24-bit BMP. */
static void write_shot(unsigned long long n)
{
    static u8 row[256 * 3];
    u8 h[54] = { 'B', 'M' };
    u32 size = 256u * 384u * 3u, total = size + (u32)sizeof h;
    char path[1024];
    FILE *f;
    int x, y;

    if (bw2_live_shot() != NULL) {
        snprintf(path, sizeof path, "%s/%s.bmp", g_run.shot_dir, bw2_live_shot());
    } else {
        snprintf(path, sizeof path, "%s/frame%06llu.bmp", g_run.shot_dir, n);
    }
    f = fopen(path, "wb");
    if (f == NULL) {
        fprintf(stderr, "eidos_bw2: cannot write %s\n", path);
        return;
    }
    memcpy(h + 2, &total, 4);
    h[10] = 54;
    h[14] = 40;
    h[19] = 1;                  /* 256 wide */
    h[22] = 0x80;               /* 384 high, bottom row first */
    h[23] = 1;
    h[26] = 1;
    h[28] = 24;
    memcpy(h + 34, &size, 4);
    fwrite(h, 1, sizeof h, f);
    for (y = 383; y >= 0; y--) {
        const u8 *s = (y < 192 ? g_run.top : g_run.bottom) + (size_t)(y % 192) * 256u * 4u;

        for (x = 0; x < 256; x++) {
            row[x * 3 + 0] = s[x * 4 + 2];
            row[x * 3 + 1] = s[x * 4 + 1];
            row[x * 3 + 2] = s[x * 4 + 0];
        }
        fwrite(row, 1, sizeof row, f);
    }
    fclose(f);
    printf("eidos_bw2: frame %llu saved to %s\n", n, path);
    fflush(stdout);
}

/* The game's main RAM as it is after a frame, for a look at its objects. */
static void write_ram(unsigned long long n)
{
    char path[1024];
    FILE *f;

    snprintf(path, sizeof path, "%s/ram%06llu.bin", g_run.shot_dir, n);
    f = fopen(path, "wb");
    if (f != NULL) {
        fwrite(bw_ds_ptr(0x02000000u), 1, 0x400000u, f);
        fclose(f);
    }
}

/* ---- the frame ----------------------------------------------------------- */

static void on_vblank(void *user)
{
    u32 dispstat = reg_read(REG_DISPSTAT, 2);

    (void)user;
    bw_arm7_vblank();
    reg_write(REG_DISPSTAT, 2, dispstat | FLAG_VBLANK);
    reg_write(REG_VCOUNT, 2, VBLANK_LINE);
    bw_io_sync();
    if ((dispstat & IRQ_VBLANK) != 0u) {
        bw_os_raise_irq(OS_IE_V_BLANK);
    }
}

static void sleep_ns(unsigned long long ns)
{
#if defined(_WIN32)
    Sleep((DWORD)(ns / 1000000ull));
#else
    struct timespec t = { (time_t)(ns / 1000000000ull), (long)(ns % 1000000000ull) };

    nanosleep(&t, NULL);
#endif
}

/* Never faster than the console: wait for this frame's time. */
static void keep_pace(unsigned long long frame)
{
    unsigned long long due = g_run.start_ns + frame * (FRAME_CLOCKS * 1000000ull / CLOCK_HZ) * 1000ull
                             + frame * (FRAME_CLOCKS * 1000000ull % CLOCK_HZ) * 1000ull / CLOCK_HZ;
    unsigned long long now = bw_clock_ns();

    if (now < due) {
        sleep_ns(due - now + 999999ull);
    } else if (now - due > 100000000ull) {
        g_run.start_ns += now - due;    /* far behind: no hurry to catch up */
    }
}

/* ---- the reset ----------------------------------------------------------- */

static volatile int g_reset_asked;

/*
 * The game resets the console on L + R + START + SELECT, after the credits
 * and when its game system ends.  OSi_DoBoot (sdk/asm/func_01FF8460.c) asks
 * through sdk/mod_restart.c, on the game's thread, and waits; the frame loop does it at its next
 * frame, as Black's does (engine/boot/run.c, boot_run_restart).
 */
static void reset_asked(u32 flags)
{
    (void)flags;
    g_reset_asked = 1;
}

static void game_thread(void *arg)
{
    (void)arg;
    NitroMain();
    bw_panic("NitroMain returned", 0, "its loop has no exit");
}

/* What every start of the game needs once the machine is at power-on. */
static void start_state(void)
{
    memcpy(FX_SinCosTable_, bw_ds_ptr(DS_SIN_COS), sizeof FX_SinCosTable_);
    g3d_hw_reset();
    bw_boot_link_init();
}

static void on_halt(void *user);

void boot_run_restart(void)
{
    g_reset_asked = 0;
    printf("eidos_bw2: the game resets the console at frame %llu\n",
           (unsigned long long)eidos_frame_count(&g_run.loop));
    fflush(stdout);
    bw_data_install(&bw_arm9_data, 0);
    bw_port_restart();              /* stops the game's threads, not this one, and the mods */
    bw_overlay_sdk_init();          /* no overlay is loaded any more */
    bw_input_restart();
    start_state();
    bw2_online_start();             /* (and the save in force: another game's after the VERSION flag) */
    bw2_mods_start();
    bw_os_set_halt_hook(on_halt, NULL);
    /* This thread stays the one that runs the frames, so the game starts on
     * a new one (sdk/os.h). */
    (void)bw_thread_start(game_thread, NULL);
}

static void still_here(void)
{
    g_run.seen++;
}

static void on_halt(void *user)
{
    unsigned long long n = eidos_frame_count(&g_run.loop), clocks;
    u32 frames;

    (void)user;
    if (g_run.window == 2 && bw2_window_between()) {
        return;                 /* a picture between two ticks */
    }
    if (n >= g_run.limit) {
        finish(0);
    }
    if (g_reset_asked) {
        boot_run_restart();
        return;
    }
    bw2_start_frame(n);             /* (may start the run again, or end it for the other module) */
    if (g_run.window == 1) {
        /* here, and not in main: a window belongs to the thread that made it */
        g_run.opening = 1;
        if (bw2_window_open(&g_run.wincfg) != 0) {
            fprintf(stderr, "eidos_bw2: no window\n");
            finish(1);
        }
        g_run.opening = 0;
        g_run.window = 2;
    }
    if (bw2_online_frame(&g_run.loop)) {
        return;                 /* the game was started again */
    }
    if (g_run.live && !bw2_live_step(still_here)) {
        finish(0);
    }
    bw2_debug_env();
    reg_write(REG_DISPSTAT, 2, reg_read(REG_DISPSTAT, 2) & ~FLAG_VBLANK);
    reg_write(REG_VCOUNT, 2, 0);
    bw_input_frame();
    if (g_run.trace_at != 0) {
        g3d_hw_trace(n + 1u == g_run.trace_at);
    }
    eidos_frame_run_one(&g_run.loop);
    n++;
    /* The display capture writes the drawn frame into VRAM, so a frame with
     * it on is composed whether or not a picture is wanted. */
    if (g_run.window == 2) {
        ;                       /* the window composes, and takes the pictures */
    } else if (shot_wanted(n) || (bw_io_read32(REG_DISPCAPCNT) & 0x80000000u) != 0u) {
        compose();
        if (shot_wanted(n)) {
            write_shot(n);
        }
    }
    if (n == g_run.ram_at) {
        write_ram(n);
    }
    /* The sound driver's clock; the samples go to the --wav file, or nowhere. */
    clocks = FRAME_CLOCKS * BW_AUDIO_RATE + g_run.sound_rem;
    frames = (u32)(clocks / CLOCK_HZ);
    g_run.sound_rem = clocks % CLOCK_HZ;
    if (!bw2_window_sound()) {
        sound(frames);
    }
    g_run.seen++;
    bw2_mods_frame();
    if (n % 600u == 0u) {
        printf("eidos_bw2: frame %llu\n", n);
        print_resident();
        fflush(stdout);
    }
    if (g_run.window == 2) {
        char path[1024], name[80];
        const int scripted = eidos_ui_script_shot(name, (int)sizeof name);     /* EIDOS_UI_SCRIPT's "shot NAME" */

        if (scripted) {
            snprintf(path, sizeof path, "%s/%s.bmp", g_run.shot_dir, name);
        } else if (bw2_live_shot() != NULL) {
            snprintf(path, sizeof path, "%s/%s.bmp", g_run.shot_dir, bw2_live_shot());
        } else {
            snprintf(path, sizeof path, "%s/window%06llu.bmp", g_run.shot_dir, n);
        }
        (void)eidos_ui_script_frozen(); /* a `live` script is read on (the game goes on meanwhile: --live has the waits) */
        time_frame(n, bw_clock_ns());   /* (the game's part and the sound's) */
        bw2_window_frame(&g_run.loop, scripted || shot_wanted(n) ? path : NULL);
        ACC_ALWAYS(acc_frame);          /* the speech, after the interface drew */
        if (eidos_ui_script_quit()) {
            finish(eidos_ui_script_quit() == 2 ? 3 : 0);
        }
        g_run.work_from = bw_clock_ns();
        return;
    }
    if (g_run.compose_all) {
        compose();              /* as a window would, for the time it takes */
    }
    time_frame(n, bw_clock_ns());
    keep_pace(n);
    g_run.work_from = bw_clock_ns();
}

/* ---- the start ----------------------------------------------------------- */

static int usage(void)
{
    fprintf(stderr, "usage: eidos_bw2 [the options of a player's start, then those of a test]\n%s"
                    "  --profile-dir DIR  the folder of this game's saves and settings\n"
                    "  --mod DIR          this mod and no other, for this run\n"
                    "  --save-dir DIR     a test: the saves and the settings, both in DIR\n"
                    "                 [--frames N] [--watchdog S]\n"
                    "                 [--press BUTTONS@FRAME[:HOLD]] [--input FILE] [--shot N[,N...]]\n"
                    "                 [--shot-every N] [--shot-dir DIR] [--read-log FILE] [--ram-dump N] [--g3d-trace N]\n"
                    "                 [--wav FILE] [--compose all]\n"
                    "                 [--window on] [--layout one|vertical|horizontal] [--outlines 0|1] [--scale 0..6]\n"
                    "                 [--live FILE]\n"
                    "       eidos_bw2 --check-mod PATH [--json] [--data-root PATH]...\n",
            bw_setup_usage());
    return 2;
}

/* "START@4800:4" as a line of the input script. */
static int add_press(const char *s, char *script, size_t size)
{
    const char *at = strchr(s, '@'), *hold;
    size_t used = strlen(script);

    if (at == NULL) {
        return -1;
    }
    hold = strchr(at, ':');
    snprintf(script + used, size - used, "%lu press %.*s %s\n", strtoul(at + 1, NULL, 10),
             (int)(at - s), s, hold != NULL ? hold + 1 : "4");
    return 0;
}

static int read_script(const char *path, char *script, size_t size)
{
    FILE *f = fopen(path, "rb");
    size_t used = strlen(script), n;

    if (f == NULL) {
        return -1;
    }
    n = fread(script + used, 1, size - used - 2, f);
    script[used + n] = '\n';
    script[used + n + 1] = '\0';
    fclose(f);
    return 0;
}

/* The saves folder in order, and the save in force as the chip's file, before the game reads it (as in
 * engine/boot/run.c; sdk/save_tidy.h, sdk/save_slots.h). */
static void saves_ready(int test)
{
    char note[1200];

    note[0] = '\0';
    if (bw_saves_tidy(bw_save_dir(), note, sizeof note) != 0 && note[0] != '\0') {
        fprintf(stderr, "eidos_bw2: %s\n", note);
    }
    bw_slots_apply();
    bw_saves_set_offered(test || bw2_start_standalone());   /* without a launcher the title's SAVES window moves saves */
}

int main(int argc, char **argv)
{
    static char script[1 << 16];
    static char data_dir[BW_SETUP_PATH_MAX];
    const char *save_dir = NULL, *read_log = NULL;
    BwSetupRequest setup;
    int player = 1;             /* started as a player starts it: with none of a test's options */
    unsigned watchdog = 30;
    char err[160];
    int i, status = 0;
    u32 addr;

#if defined(__vita__)
    argv = boot_vita_args(&argc);
#endif
    {
        int count = argc;
        char **names = bw_os_utf8_argv(&count, argv);

        if (boot_check_mod(count, names, &status)) {
            return status;          /* --check-mod: no game starts */
        }
    }
    /* Main RAM at its own address first, before anything takes the range
     * (this may start the program again: sdk/dsmem.h). */
    if (bw_ds_identity_prepare(&status)) {
        return status;
    }
    g_run_ptr = (Bw2RunState *)calloc(1, sizeof *g_run_ptr);
    if (g_run_ptr == NULL) {
        return 1;
    }
    boot_serve_args(argc, argv);        /* (before anything prints: kenon reads this stdout) */
    setvbuf(stderr, NULL, _IONBF, 0);
#if defined(__vita__)
    if (!boot_vita_kubridge_ok()) {
        return 1;
    }
#endif
    bw_borrow_set_find(bw_setup_find_data);         /* (a mod may take files from another of the player's games) */
    bw_mod_set_parts_check(bw_mod_check_parts);     /* (a mod is loaded when all of it works) */
    argv = bw_os_utf8_argv(&argc, argv);    /* (paths in UTF-8 on Windows too) */
    memset(&setup, 0, sizeof setup);
    g_run.limit = 600;
    g_run.shot_dir = ".";
    g_run.wincfg.outlines = -1;
    for (i = 1; i + 1 < argc; i++) {
        save_dir = strcmp(argv[i], "--save-dir") == 0 ? argv[i + 1] : save_dir;
    }
    if (!bw2_start_args(argc, argv, save_dir != NULL, &status)) {
        return status;
    }
    g_run.wincfg.argc = argc;
    g_run.wincfg.argv = argv;
    for (i = 1; i < argc; i++) {
        const char *a = argv[i], *v;
        /* --rom, --data-root and the like; the launcher's; the settings' (--layout, --speech, --resolution) */
        int taken = bw_setup_parse_arg(&setup, argc, argv, &i);

        if (taken == 0) {
            taken = boot_launcher_arg(argc, argv, &i, 0);
        }
        if (taken == 0) {
            taken = eidos_settings_parse_arg(argc, argv, &i);
        }
        if (taken > 0) {
            continue;
        }
        if (strcmp(a, "--window") == 0 && (i + 1 == argc || argv[i + 1][0] == '-')) {
            g_run.window = 1;       /* (alone, as Black's) */
            g_run.limit = ~0ull;
            player = 0;
            continue;
        }
        v = i + 1 < argc ? argv[i + 1] : NULL;
        if (taken < 0 || v == NULL) {
            if (boot_given_game(NULL) != 0) {
                continue;           /* (a word for the module the program began with) */
            }
            return usage();
        }
        i++;
        if (strcmp(a, "--mod") == 0) {
            g_boot_only_mod = v;
            continue;
        }
        player = 0;
        if (strcmp(a, "--save-dir") == 0) {
            ;                       /* (read above) */
        } else if (strcmp(a, "--frames") == 0) {
            g_run.limit = strtoull(v, NULL, 10);
        } else if (strcmp(a, "--watchdog") == 0) {
            watchdog = (unsigned)strtoul(v, NULL, 10);
        } else if (strcmp(a, "--press") == 0) {
            if (add_press(v, script, sizeof script) != 0) {
                return usage();
            }
        } else if (strcmp(a, "--input") == 0) {
            if (read_script(v, script, sizeof script) != 0) {
                fprintf(stderr, "eidos_bw2: cannot read %s\n", v);
                return 2;
            }
        } else if (strcmp(a, "--shot") == 0) {
            while (*v != '\0' && g_run.shot_count < SHOTS_MAX) {
                char *end;

                g_run.shots[g_run.shot_count++] = strtoull(v, &end, 10);
                if (end == v) {
                    return usage();
                }
                v = *end == ',' ? end + 1 : end;
            }
        } else if (strcmp(a, "--shot-every") == 0) {
            g_run.shot_every = strtoull(v, NULL, 10);
        } else if (strcmp(a, "--read-log") == 0) {
            read_log = v;       /* games/bw2/readlog.c */
        } else if (strcmp(a, "--g3d-trace") == 0) {
            g_run.trace_at = strtoull(v, NULL, 10);
        } else if (strcmp(a, "--ram-dump") == 0) {
            g_run.ram_at = strtoull(v, NULL, 10);
        } else if (strcmp(a, "--window") == 0) {
            g_run.window = strcmp(v, "on") == 0;
            g_run.limit = ~0ull;    /* (--frames after it still counts) */
        } else if (strcmp(a, "--live") == 0) {
            g_run.live = bw2_live_open(v, g_run.shot_dir) == 0;     /* live.c; after --shot-dir */
            g_run.limit = ~0ull;
        } else if (strcmp(a, "--outlines") == 0) {
            g_run.wincfg.outlines = atoi(v);
        } else if (strcmp(a, "--scale") == 0) {
            g_run.wincfg.scale = atoi(v);
        } else if (strcmp(a, "--compose") == 0) {
            g_run.compose_all = strcmp(v, "all") == 0;
        } else if (strcmp(a, "--wav") == 0) {
            g_run.wav = fopen(v, "wb");
            if (g_run.wav == NULL) {
                fprintf(stderr, "eidos_bw2: cannot write %s\n", v);
                return 2;
            }
            wav_header();
        } else if (strcmp(a, "--shot-dir") == 0 || strcmp(a, "--screenshot-dir") == 0) {
            g_run.shot_dir = v;
        } else if (boot_given_game(NULL) != 0) {
            i--;                    /* (a word for the module the program began with) */
        } else {
            return usage();
        }
    }
    if (player && !setup.no_window) {
        g_run.window = 1;
        g_run.limit = ~0ull;
    }
    if (!player && save_dir == NULL && !g_boot_profile_given && getenv("EIDOS_USER_DIR") == NULL) {
        fprintf(stderr, "eidos_bw2: a test needs --save-dir: it does not touch the player's saves\n");
        return usage();
    }
    if (!bw2_start_data(&setup, g_run.window, data_dir, sizeof data_dir, &status)) {
        return status;
    }
    if (save_dir != NULL) {
        bw_set_save_dir(save_dir);  /* (else the profile's: engine/boot/profile.c) */
    } else if (bw_plat_mkdirs(bw_save_dir()) != 0) {
        fprintf(stderr, "eidos_bw2: the folder for the saves could not be made\n");
        return 1;
    }
    bw_set_data_root(data_dir);
    bw_plat_crash_install();
    bw_plat_crash_code_resolver(resolve_code);

    /* The images before the first reset, which copies, binds and relocates. */
    bw_data_install(&bw_arm9_data, 0);
    bw_ovl_install(&bw_ovl_set_boot, 0);
    bw_port_reset();
    bw_plat_crash_context(report_context);
    if (watchdog != 0) {
        bw_plat_watchdog(watchdog, progress);
    }
    bw_input_reset();
    if (script[0] != '\0' && bw_input_script_load(script, err, sizeof err) != 0) {
        fprintf(stderr, "eidos_bw2: input: %s\n", err);
        return 2;
    }
    start_state();
    printf("eidos_bw2: DS address space %s; %lu code pointers relocated by the scan\n",
           bw_ds_identity() ? "identity-mapped" : "on movable host blocks", (unsigned long)bw_data_scanned());
    fflush(stdout);
    /* The game carves its heaps out of main RAM by arithmetic alone: all of
     * it is there before it runs (engine/boot/run.c, commit_main_ram). */
    for (addr = 0x02000000u; addr < 0x03000000u; addr += 0x10000u) {
        (void)bw_ds_ptr(addr);
    }
    if (read_log != NULL && bw_readlog_start(read_log) != 0) {
        fprintf(stderr, "eidos_bw2: no read log from %s\n", read_log);
        return 2;
    }
    g_run.hooks.vblank = on_vblank;
    g_run.start_ns = bw_clock_ns();
    eidos_frame_init(&g_run.loop, &g_run.hooks, NULL, NULL);
    eidos_frame_set_current(&g_run.loop);
    bw_mod_restart_set_handler(reset_asked);
    saves_ready(save_dir != NULL);
    bw2_online_start();
    bw2_mods_start();
    bw_os_set_halt_hook(on_halt, NULL);
    NitroMain();
    bw_panic("NitroMain returned", 0, "its loop has no exit");
    return 3;
}
