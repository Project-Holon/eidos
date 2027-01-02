/*
 * engine/boot/boot.h -- what the files of engine/boot/ share: the program itself.
 *
 * It runs the game's own ARM9 boot on the host.
 *
 * docs/boot.md is the plan.  This executable is its driver: it installs the
 * player's ARM9 image (docs/armdata.md), resets the emulated machine, points
 * the file layer at the player's extract/, and calls NitroMain, which never
 * returns.  Time passes where the DS would let it pass: when every game
 * thread is waiting (NitroMain's OS_WaitIrq for the vblank, among others),
 * the idle thread halts, and the OS layer's halt hook (bw_os_set_halt_hook)
 * is this file's frame: one pass of the frame loop in engine/frame/, which
 * advances OS_GetTick, raises the vblank interrupt and, with a window,
 * composes and shows both screens.  The interrupt is taken when the halt
 * returns, the handler NitroMain installed runs, and the waiting thread
 * wakes, as on the console.
 *
 *     eidos_boot [--data-root PATH] [--frames N] [--window] [--profile [N]] [--watchdog S]
 *                [--screenshot N[,N...]] [--screenshot-dir DIR]
 *                [--press BUTTONS@FRAME[:HOLD]] [--input SCRIPT] [--keep-going]
 *
 * --keep-going makes a stub (a function the build does not define yet)
 * report itself once and return instead of stopping the run, so one run
 * lists every stub on its way; what follows a stub is not reliable.
 *
 * --press START@4800 presses buttons at a frame (held 4 frames unless
 * :HOLD says), --input reads a script of such events (sdk/input.h's text
 * format); both are the same timed input a window's keys join, so a run
 * past the title screen repeats exactly with no window.
 *
 * --screenshot saves both screens, as the hardware state has them at the
 * end of each named frame, to DIR/eidos_boot_frame<N>.png (DIR defaults to
 * the current directory), with or without a window.
 *
 * Started with no arguments it opens the window, as a double click does.
 * After N frames (default 600 headless; a window runs until closed) it prints a summary and exits 0.  A panic on
 * the way (a stub reached, an overlay not in this build) ends the run with
 * the panic's message and a failure status, which is how the boot's test
 * reads how far it got (tests/boot_run.cmake).  With --watchdog S, a run
 * that passes no frame for S seconds (a game thread spinning on something
 * the port never delivers) is reported with every thread's call chain
 * (sdk/plat_crash.h) and ends with status 3.
 *
 * The mod layer's own seams are here too: what a run restart means to the
 * port (sdk/mod_restart.c) and what the port does with a save that arrived
 * from a peer (sdk/mod_handoff.c).  Neither can be done where the request
 * is made, so the request is recorded and the frame loop carries it out at
 * its next safe point: the port's own reset, and then the run's start-up
 * again.  With the new game flag the game goes into a new game directly,
 * without stopping at the title, the way the title's own rows start one
 * (ov088's startmenu.c).
 *
 * The boot itself is NitroMain and the closure of its matched callees
 * (cmake/boot.cmake, EIDOS_BOOT=ON): aletheia's src/matched/arm9/
 * func_02005124.c.  Without it the program is boot_off.c.
 *
 * Sound: the ARM7 stand-in plays the game's SND command lists on
 * engine/audio (sdk/arm7/snd.c).  With no audio device the driver's clock
 * is run from here, one frame's worth of output frames per frame
 * (bw_snd_render with no buffer), so sequences end and the sound alarms
 * fire on time.  With a window and an audio device, the same frame thread
 * renders that frame's output and queues it on the device (the driver is
 * the game thread's, never run from SDL's audio thread).
 *
 * The window belongs to the thread that runs the frames (the game's idle
 * thread, where the halt hook runs), so it is created at the first frame,
 * not in main().
 */

#ifndef EIDOS_ENGINE_BOOT_H
#define EIDOS_ENGINE_BOOT_H

#ifndef _POSIX_C_SOURCE
#define _POSIX_C_SOURCE 200809L
#endif

#include "discord_ipc.h"
#include "mod_frame.h"
#include "mod_handoff.h"
#include "mod_hooks.h"
#include "mod_loader.h"
#include "bw_limits.h"
#include "battle_handlers.h"
#include "battle_gimmick.h"
#include "trainer_mons.h"
#include "shops.h"
#include "found_items.h"
#include "species_ability.h"
#include "evolutions.h"
#include "item_heal.h"
#include "wild_forms.h"
#include "balls.h"
#include "move_anims.h"
#include "mod_catalog.h"
#include "mod_menu.h"
#include "avatar.h"
#include "follow.h"
#include "ow_sprites.h"
#include "mod_net.h"
#include "save.h"
#include "mod_title.h"
#include "plat_save.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "frame.h"
#include "plat_crash.h"
#include "crash_log.h"
#include "port.h"
#include "vfs.h"
#include "settings.h"
#include "armdata.h"
#include "arm7/arm7.h"
#include "arm7/snd.h"
#include "audio.h"
#include "prof.h"
#include "plat_thread.h"
#include "dsmem.h"
#include "g2d.h"
#include "g2d_gpu.h"
#include "hw3d.h"
#include "input.h"
#include "os.h"
#include "overlay.h"
#include "font.h"
#include "platform.h"
#include "setup.h"
#include "ui.h"
#include "ui_lang.h"
#include "langmap.h"
#include "kit.h"
#include "wizard.h"
#include "profiles.h"
#include "picker.h"
#include "mp.h"
#include "link.h"
#include "arm7/wm.h"
#include "save_slots.h"
#include "save_tidy.h"
#include "save_move.h"
#include "firmware.h"
#include "overlay_image.h"

#define BOOT_DEFAULT_FRAMES 600u

#define BOOT_CPU_3D_MAX     2u

/* --screenshot: the frames to save both screens at, and where. */
#define BOOT_MAX_SHOTS 1024

#define REG_DISPSTAT 0x04000004u

#define DISPSTAT_VBLANK_FLAG 0x0001u

/* VCOUNT, the line the display is on.  The port has no line timing, so it
 * holds the line the game's code would see: 192, the first line of vblank,
 * from vblank until the next frame starts, and 0 from then.  The game's
 * frame work runs after the vblank wait, while the console is still in
 * vblank, and some of it checks for that: MCSS_TransTextureTask (the
 * intro's professor and Pokemon, battle sprites) uploads its texture only
 * when VCOUNT is between 192 and 200, and with VCOUNT stuck at 0 the sprites
 * never became drawable. */
#define REG_VCOUNT 0x04000006u

#define VCOUNT_VBLANK_LINE 192u

#define DISPSTAT_VBLANK_IRQ  0x0008u

/* One DS frame is 560190 cycles of the 33513982 Hz system clock. */
#define DS_FRAME_CLOCKS 560190u

#define DS_CLOCK_HZ     33513982u

typedef struct BootRun {
    EidosFrameLoop loop;
    EidosFrameHooks hooks;    /* the frame loop's hooks, kept for a restart */
    u64 limit;         /* frames to run before the clean exit            */
    u64 vblanks;       /* vblank interrupts raised                       */
    u32 skipped;       /* presents skipped in a row (badly behind)       */
    u64 ff_shown_ns;   /* fast forward: when a frame was last shown      */
    int ff_skip;       /* fast forward: this frame is neither drawn nor shown */
    int lag_skip;      /* badly behind: this frame is neither drawn nor shown */
    int remake;        /* a DS screen marked stale is made again when something asks (boot_screen_make) */
    int refresh;       /* this tick's pictures are made between it and the next (refresh.c) */
    int must_show;     /* a test takes this frame's picture: it is shown, however late */
    u32 ff_since;      /* fast forward: frames since one was shown        */
    u32 ff_alt;        /* fast forward: odd-stride toggle for even speeds */
    u64 audio_rem;     /* the output-frame remainder, in clock units     */
    u8 *top;
    u8 *bottom;
    u8 *hi_top;        /* the window's frames, 256n x 192n               */
    u8 *hi_bottom;
    u32 hi_n;          /* the n those buffers are sized for              */
    u32 stale;         /* the screens (bit 0 top, 1 bottom) the last frame did not make */
    int only3d;        /* the frame shows the 3D alone: its 2D is not made */
    int nocap;         /* ... and the display capture nothing shows is not made */
    u8 *behind;        /* the 3D screen with its 3D layer off, 256x192   */
    u8 *ui_px[2];      /* the screens at 1x for the interface layer (ONE) */
    u8 *ui_objs[2];    /* their OBJ layers alone, when a recipe asks      */
    int gpu3d_ok;      /* the last frame could use the GPU rasteriser    */
    u8 *frame1x;       /* the GPU's 3D frame at DS size (read back)      */
    int frame1x_valid; /* the GPU drew this frame's 3D (frame1x or sentinel) */
    u8 *sentinel;      /* a 3D layer of one unlikely colour, alpha 255   */
    u8 *black3d;       /* a 3D layer of opaque black                      */
    u8 *zero;          /* the 3D screen composed with black3d, 256x192    */
    u8 *side;          /* the 3D screen's continuation past its right edge
                          (the world's wide_bg), 256x192                  */
    int gpu_real;      /* this frame's 3D layer is the real read-back frame */
    int gpu2d;         /* the GPU composes the 2D screens (boot_gpu2d_on) */
    int gpu2d3d;       /* phase 3: the 2D shader composes the main screen's
                          3D layer from the GPU's frame (docs/gpu-2d.md)   */
    u8 *cap_a;         /* capture source A with the sentinel 3D layer, 256x192 */
    u8 *cap_behind;    /* the same with the 3D layer off                  */
    u8 *cap_b;         /* the captured bank as RGBA, to seed the GPU's copy */
    int cap_ok;        /* the GPU holds the capture of bank cap_bank      */
    int cap_bank;
    u32 cap_hash;      /* the bank's content after the capture the GPU mirrors */
    u32 hi_sn[2];      /* the n each screen was written at (top, bottom) */
    EidosPlatform *plat;
    int want_window;   /* --window: open one at the first frame          */
    int window_tried;
} BootRun;

/*
 * The register file is plain memory (sdk/dsmem.h): the hardware's own
 * updates to DISPSTAT are made on its bytes directly, so no write hook runs
 * for them.  IF is never written here: the OS layer owns it.
 */
static inline u32 io_raw_read(u32 addr, u32 width)
{
    u32 v = 0;
    memcpy(&v, (const void *)bw_io(addr), width);
    return v;
}

static inline void io_raw_write(u32 addr, u32 width, u32 v)
{
    memcpy((void *)bw_io(addr), &v, width);
}

/* The 256 x 192 BGR555 picture at the start of a VRAM bank, hashed. */
static inline u32 boot_bank_hash(const u8 *bank)
{
    const u32 *w = (const u32 *)(const void *)bank;
    u32 h = 2166136261u, i;

    for (i = 0; i < 256u * 192u / 2u; i++) {
        h = (h ^ w[i]) * 16777619u;
    }
    return h;
}

/*
 * The display capture at the 3D's resolution (the GPU path).  A scene that
 * captures the main screen into a VRAM bank every frame and shows that bank
 * (the title: a feedback blend with the frame before) is DS size by nature.
 * The DS-size capture still runs for the game's memory; when the fields are
 * the plain ones (the whole screen, the graphics as source A, the shown bank
 * as source B) the presenter keeps the same capture at the chosen scale and
 * shows that instead.  boot_capture_plan runs before the frame's capture
 * (it needs the bank as it was), boot_capture_run after it.
 */
typedef struct BootCapture {
    int plan, blend, bank, eva, evb;
    int no2d;           /* the one-screen world shows this screen's 3D alone */
    int only;           /* ... and the capture is not made */
    const u8 *bankp;
    const u8 *b1x;
} BootCapture;

/* The gimmick icon's side in DS pixels (gimmick_icon.c). */
#define DSGIM_SIZE 32

/* A test switch the frame loop checks on every frame, read once: getenv
 * walks the whole environment on each call, and nothing sets these switches
 * while the game runs (boot_setenv sets start-up names only).  The value is
 * kept as a copy, so a later change to the environment cannot move it. */
typedef struct {
    int read;
    const char *value;
} BootSwitch;

/* The output frames one DS frame is worth, the remainder carried. */
static inline u32 boot_audio_frames(BootRun *run)
{
    u64 num = (u64)BW_AUDIO_RATE * DS_FRAME_CLOCKS + run->audio_rem;
    u32 n = (u32)(num / DS_CLOCK_HZ);

    run->audio_rem = num % DS_CLOCK_HZ;
    return n;
}

/* What the run does once it has started again (run.c). */
typedef enum BootRunNext {
    BOOT_RUN_TITLE = 0,    /* the title screen, as the port's reset leaves it */
    BOOT_RUN_NEW_GAME,     /* a new game, without the title                   */
    BOOT_RUN_CONTINUE,     /* the save that is in force                       */
    BOOT_RUN_MENU          /* the title menu, without the logos and the title */
} BootRunNext;

/* Where the game keeps its save control pointer (_pSaveControl). */
extern void *bw_dsref__pSaveControl __attribute__((weak));

/* Whether the game has made its save control.  The game's own getter halts
 * the game when there is none, and after a restart the game's start-up may
 * need more than one frame to make it (a slow disk: a game data folder
 * that was written a moment ago), so the pointer itself is read. */
static inline int boot_save_control_made(void)
{
    if (&bw_dsref__pSaveControl == NULL) {
        return 0;
    }
    return bw_dsref__pSaveControl != NULL && *(void **)bw_dsref__pSaveControl != NULL;
}

/* POSIX's, which the Vita's newlib declares only outside strict C99 */
int setenv(const char *name, const char *value, int overwrite);

static inline void boot_setenv(const char *name, const char *value)
{
#ifdef _WIN32
    (void)_putenv_s(name, value);
#else
    (void)setenv(name, value, 1);
#endif
}

/* The data root compiled into a development build (a release build has
 * none), for a start that names no folder.  --game and --rom mean the
 * install's own folders, so it stands aside for them, and
 * EIDOS_NO_BUILT_DATA=1 leaves it out (docs/test-switches.md). */
static inline const char *boot_built_data(const BwSetupRequest *s)
{
    if (s->game != BW_GAME_UNKNOWN || s->rom != NULL || getenv("EIDOS_NO_BUILT_DATA") != NULL) {
        return "";
    }
    return EIDOS_DEFAULT_DATA_ROOT;
}

/* main.c */
extern u64 g_boot_shots[BOOT_MAX_SHOTS];
extern int g_boot_shot_count;
extern const char *g_boot_shot_dir;
extern const char *g_boot_only_mod;
extern u64 g_boot_trace_frame;
extern int g_boot_trace_on;
extern char g_boot_input_script[262144];

/* run.c */
void *boot_resolve_code(unsigned int ds_addr, const char **name);
extern BootRun g_boot_run;

/* frame.c and render.c, for refresh.c: the picture's own part of a frame */
void boot_render_screens(BootRun *run);
void boot_present(BootRun *run);
void boot_shots(BootRun *run);
void boot_script_shots(BootRun *run);
int  boot_refresh_step(BootRun *run);
void boot_refresh_take(const BootRun *run);
void boot_refresh_plan(BootRun *run);
void boot_refresh_wait(BootRun *run);
extern BootRunNext g_boot_run_next;
extern int g_boot_restart_pending;
extern int g_boot_game_switch_pending;
extern int g_boot_run_quick;
extern int g_boot_push;
int boot_proc_replaceable(void);
int boot_proc_pushing_logo(void);
void boot_start_game(BootRunNext next);
void boot_run_restart(void);
int boot_run_game(u64 frames, int window, unsigned watchdog);
void eidos_boot_restart_to(int what);

/* frame.c */
unsigned long long boot_progress(void);
void boot_frame(void *user);

/* shots.c */
int boot_write_screens_png(const char *path, const u8 *top, const u8 *bottom);
void boot_capture_step(BootRun *run);
void boot_screenshot(BootRun *run, u64 n);
void boot_scripted_step(BootRun *run);
void boot_net_test_step(BootRun *run);
int boot_net_test_held(void);       /* scripted_net.c */
void boot_report_context(void);
void boot_finish(int status, const char *why);
void boot_vblank(void *user);

/* render.c */
extern u64 g_boot_render_ns;
u8 *boot_sentinel(BootRun *run);
int boot_sentinel_pair(BootRun *run);
void boot_render(void *user, u8 *top, u8 *bottom);

/* capture.c */
void boot_screen_make(int screen);
int boot_capture_unseen(BootRun *run);
u32 boot_screens_needed(BootRun *run, u32 n, int gpu_check);
void boot_capture_plan(BootRun *run, BootCapture *c);
void boot_capture_run(BootRun *run, const BootCapture *c);
extern char g_boot_last_layout[1100];
void boot_last_layout_keep(int layout);

/* gimmick_icon.c */
typedef struct BootGimmickIcon {
    int up;             /* the control is on the lower screen this frame */
    u32 kind;
    int on;
    int x, y;           /* its place, lower-screen pixels */
    u32 prev_r;
    int prev_touch;
    u8 *save;           /* the lower screen's pixels under the icon, as last composed */
    u32 save_sn;
    int have_save;
} BootGimmickIcon;

extern BootGimmickIcon g_boot_dsgim;
void boot_ds_gimmick_step(void);
void boot_ds_gimmick_paint(BootRun *run);

/* flash.c */
int boot_flash_on(void);
const char *boot_switch(BootSwitch *s, const char *name);
void boot_flash_watch(BootRun *run, u64 frame);
void boot_slow_log(const char *what, unsigned long long *t);

/* speed.c */
void boot_speed_step(BootRun *run);

/* audio.c */
void boot_audio_silent(u32 n, int speed);
void boot_window_open(BootRun *run);
void boot_audio_push(BootRun *run);
void boot_audio_fast(BootRun *run);
int  boot_audio_is_sped_up(void);
void boot_audio_sync_step(void);

/* hold.c */
void boot_mp_hold(BootRun *run);
void boot_mp_wait_saves(BootRun *run);
/* discord.c: the player's status in Discord, once a frame */
void boot_discord_frame(void);

/* profile.c */
extern int g_boot_profile_given;
extern int g_boot_standalone_flag;
extern int g_boot_import_only;
extern const char *g_boot_tidy_only;
extern const char *g_boot_test_saves;
extern unsigned g_boot_preview_move;
extern unsigned g_boot_preview_a;
extern unsigned g_boot_preview_b;
extern int g_boot_standalone;
extern int g_boot_profiles;
extern int g_boot_profile_game;
void boot_share_reference(const char *name);
void boot_profile_use(int game);
void boot_crash_folder(int settled);
int boot_user_dir(char *out, size_t n);        /* user_dir.c */
void boot_profile_first(int argc, char **argv);
/* pairs.c */
int boot_given_game(int *menu);
int boot_hand_over(int game, int menu);
int eidos_boot_came_over(void);
int boot_menu_coming(void);
void boot_menu_dark(void);
int boot_game_of_start(int argc, char **argv, int follow_last);
/* eidos_boot_game_state's answers (the title's engine/ui/title/title.h has the same) */
enum { BOOT_GAME_NONE, BOOT_GAME_THERE, BOOT_GAME_MISSING, BOOT_GAME_NOW };
void boot_game_note(int game);
void boot_game_switch_now(void);
void boot_game_add_step(void);
void boot_game_test_step(u64 frame);

/* test_saves.c */
void boot_preview_setup(void);
extern int g_boot_layout_given;
extern char g_boot_last_layout_read[16];
void boot_last_layout_find(int argc, char **argv);
void boot_test_saves_setup(void);

/* launcher.c */
int boot_launcher_arg(int argc, char **argv, int *i, int apply);

#include "vita_start.h"

#endif /* EIDOS_ENGINE_BOOT_H */
