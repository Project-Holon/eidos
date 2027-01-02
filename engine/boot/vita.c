/*
 * engine/boot/vita.c -- the PS Vita's start: its clocks, its memory, its
 * arguments.
 */

#include "boot.h"
#include "vita_step.h"

#if defined(__vita__)
#include <sys/stat.h>
#include <psp2/kernel/sysmem.h>
#include <psp2/power.h>
#include <SDL3/SDL.h>

/* VitaSDK's C library takes these from the program: the heap the game's
 * malloc may use (the DS memory, the decoded assets, SDL) and the main
 * thread's stack (the game's boot runs on it). */
/* (an application has about 365 MiB: the rest is the GPU's memory, which
 * vitaGL or SDL's GXM renderer allocates outside the C heap.  With 160 MiB
 * 205 stayed free, and vitaGL's RAM pool takes 32 of them.  A battle on a
 * grassy route's real map asks for one block of 80 MiB: in 160 the heap's
 * free memory was there, in smaller pieces) */
unsigned int _newlib_heap_size_user = 240u * 1024u * 1024u;
unsigned int sceUserMainThreadStackSize = 4u * 1024u * 1024u;

/* The console's clocks, and what the program was given, said once in
 * stderr.txt.
 *
 * A Vita application starts with its CPU at 333 MHz: 444 is the highest an
 * application may ask for, with the bus and the GPU at 222 and the GPU's
 * crossbar at 166 (the system rounds each to a step it has, and the line
 * says what it took).  EIDOS_VITA_CLOCKS=0 in env.txt leaves the system's
 * own, for a comparison on a console.
 *
 * The memory: the package asks for the extended budget (CMakeLists.txt,
 * ATTRIBUTE2: about 365 MiB in place of 256), and the line says what is free
 * after the C heap above was taken: the user pool (the game's own blocks
 * outside the heap, vitaGL's RAM pool), the GPU's (CDRAM) and the physically
 * contiguous pool. */
static void vita_system_setup(void)
{
    SceKernelFreeMemorySizeInfo mem;
    const char *clocks = getenv("EIDOS_VITA_CLOCKS");

    if (clocks == NULL || strcmp(clocks, "0") != 0) {
        (void)scePowerSetArmClockFrequency(444);
        (void)scePowerSetBusClockFrequency(222);
        (void)scePowerSetGpuClockFrequency(222);
        (void)scePowerSetGpuXbarClockFrequency(166);
    }
    memset(&mem, 0, sizeof mem);
    mem.size = (int)sizeof mem;
    (void)sceKernelGetFreeMemorySize(&mem);
    fprintf(stderr, "eidos: vita: clocks cpu %d bus %d gpu %d xbar %d MHz; free memory user %d cdram %d phycont %d KiB; "
            "C heap %u KiB\n", scePowerGetArmClockFrequency(), scePowerGetBusClockFrequency(),
            scePowerGetGpuClockFrequency(), scePowerGetGpuXbarClockFrequency(), mem.size_user / 1024,
            mem.size_cdram / 1024, mem.size_phycont / 1024, _newlib_heap_size_user / 1024u);
}

/* EIDOS_VITA_HEARTBEAT=1 (a test's): a thread that calls vita_heartbeat twice a
 * second and does nothing else.  Vita3K's GDB stub cannot interrupt a running
 * game, so a debugger breaks on that function to stop a game that hangs and
 * read every thread's stack (docs/test-switches.md). */
#include <pthread.h>
#include <psp2/kernel/threadmgr.h>

__attribute__((noinline)) void vita_heartbeat(void);
void vita_heartbeat(void)
{
    static volatile unsigned beats;

    beats++;
}

static unsigned g_vita_beat_us = 500000u;

static void *vita_heartbeat_main(void *arg)
{
    (void)arg;
    for (;;) {
        (void)sceKernelDelayThread(g_vita_beat_us);
        vita_heartbeat();
    }
    return NULL;
}

static void vita_heartbeat_start(void)
{
    pthread_t t;
    const char *e = getenv("EIDOS_VITA_HEARTBEAT");

    if (e != NULL) {
        /* (a number above 1 is the beat's period in milliseconds: a sampling profile wants more of them) */
        if (atoi(e) > 1) {
            g_vita_beat_us = (unsigned)atoi(e) * 1000u;
        }
        (void)pthread_create(&t, NULL, vita_heartbeat_main, NULL);
    }
}

/* The C library's abort, which the program's own takes the place of (an
 * assert of the library's, a panic): before it ends, the code addresses on
 * the stack are written to ux0:data/eidos/abort.txt, the nearest first, for
 * addr2line with the build's eidos_boot.elf.  The library's own only stops,
 * and nothing says from where. */
#include <psp2/io/fcntl.h>

__attribute__((noreturn)) void abort(void)
{
    extern char _start[];
    const unsigned text = (unsigned)(uintptr_t)_start;      /* (the program's code: under 12 MB) */
    char line[9];
    unsigned mark = 0;
    const unsigned *sp = &mark;
    int n = 0, k;
    SceUID fd = sceIoOpen("ux0:data/eidos/abort.txt", SCE_O_WRONLY | SCE_O_CREAT | SCE_O_TRUNC, 0777);

    /* (no more than a thread's smallest stack is read: 8 KB up from here) */
    for (k = 0; k < 2048 && n < 64 && fd >= 0; k++) {
        const unsigned v = sp[k];

        if ((v & 1u) != 0u && v > text && v < text + 0xC00000u) {
            int q;

            for (q = 0; q < 8; q++) {   /* (by hand: the C library's printing may be what stopped) */
                line[q] = "0123456789abcdef"[(v >> (28 - 4 * q)) & 15u];
            }
            line[8] = 10;
            (void)sceIoWrite(fd, line, 9);
            n++;
        }
    }
    if (fd >= 0) {
        (void)sceIoClose(fd);
    }
    __builtin_trap();
}

/* The kernel plugin kubridge sends the game's calls and accesses at DS
 * addresses to the right place (sdk/plat_crash.c), and the game cannot run
 * without it.  Not there, too old, or refused: the system's own message box
 * says what to do, and the program ends.  1 when it is ready. */
int boot_vita_kubridge_ok(void)
{
    const int state = bw_vita_kubridge();
    const char *why = state == BW_KUBRIDGE_OLD ? "The kernel plugin kubridge may be too old."
                      : state == BW_KUBRIDGE_MISSING ? "The kernel plugin kubridge is not loaded."
                                                     : "The kernel plugin kubridge did not accept eidos.";
    SDL_Window *win = NULL;
    SDL_Renderer *ren = NULL;
    char text[480];

    if (state == BW_KUBRIDGE_READY) {
        return 1;
    }
    snprintf(text, sizeof text, "%s eidos needs version 0.3 or later.\n\n"
             "1. Copy kubridge.skprx (0.3.1_hotfix) to ur0:tai/.\n"
             "2. In ur0:tai/config.txt, add the line ur0:tai/kubridge.skprx under *KERNEL. "
             "If ux0:tai/config.txt exists, add it there: that file is read first.\n"
             "3. Restart the console.\n\nMore in ux0:data/eidos/stderr.txt.", why);
    fprintf(stderr, "eidos: %s\n", text);
    /* (the box needs the GPU started, which the window's renderer does: on its own SDL starts it only when the system
     * says so, and Vita3K does not) */
    VITA_STEP("message box: window");
    if (SDL_Init(SDL_INIT_VIDEO) && (win = SDL_CreateWindow("eidos", 960, 544, 0)) != NULL) {
        ren = SDL_CreateRenderer(win, NULL);
    }
    VITA_STEP("message box%s", ren != NULL ? "" : ": no renderer, stderr.txt alone has the message");
    if (ren != NULL && !SDL_ShowSimpleMessageBox(SDL_MESSAGEBOX_ERROR, "eidos", text, win)) {
        fprintf(stderr, "eidos: no message box: %s\n", SDL_GetError());
    }
    VITA_STEP("message box closed, the program ends");
    SDL_Quit();
    return 0;
}

/*
 * What makes this version faster on the Vita, a line of env.txt for each, so
 * that a player can turn one off without another vpk; EIDOS_VITA_PLAIN=1 turns
 * them all off.  The start-up log says which are on.
 */
extern int bw_vita_mem;                 /* sdk/mem_fast.c */

static void vita_parts(void)
{
    static const struct { const char *env, *off, *what; } k[] = {
        { "EIDOS_SOUND_THREAD", "0", "sound thread" },
        { "EIDOS_GL_THREAD", "0", "drawing thread (OpenGL)" },
        { "EIDOS_UI_LIST", "0", "interface in parts" },
        { "EIDOS_GL_SEND_ALL", "1", "pictures sent in parts" },
        { "EIDOS_SND_BLOCK", "0", "sound mixer" },
        { "EIDOS_G2D_FAST", "0", "2D" },
        { "EIDOS_G3D_FAST", "0", "3D" },
        { "EIDOS_VITA_MEM", "0", "memory copies" },
        { "EIDOS_NO_FILE_PAGES", "1", "file pages" },
        { "EIDOS_LANG_PLAIN", "1", "language map" },
        { "EIDOS_VITA_PIN", "0", "threads on fixed cores" },
    };
    const char *plain = getenv("EIDOS_VITA_PLAIN"), *mem;
    char on[200] = "", off[200] = "";
    size_t i;

    for (i = 0; i < sizeof k / sizeof k[0]; i++) {
        const char *v;
        char *to;

        if (plain != NULL && plain[0] == '1') {
            setenv(k[i].env, k[i].off, 0);      /* (a line of its own stands) */
        }
        v = getenv(k[i].env);
        to = v != NULL && v[0] == k[i].off[0] ? off : on;
        snprintf(to + strlen(to), sizeof on - strlen(to), "%s%s", to[0] != '\0' ? ", " : "", k[i].what);
    }
    mem = getenv("EIDOS_VITA_MEM");
    bw_vita_mem = mem == NULL || mem[0] != '0';
    VITA_STEP("parts on: %s", on[0] != '\0' ? on : "none");
    VITA_STEP("parts off (env.txt): %s", off[0] != '\0' ? off : "none");
}

/* A Vita app has no command line: its arguments are made as the phones'
 * are (host/main.c, mobile_args), from its folder ux0:data/eidos/:
 *
 *   extract/     the extracted game data (docs/installer.md)
 *   profiles/    Black and White: settings, saves and mods of each game
 *   profile/     the same before the two profiles: copied once, left there
 *   args.txt     more arguments, one a line
 *   env.txt      NAME=value lines for the environment (EIDOS_* switches)
 *   stderr.txt   the program's messages
 *
 * and the one-screen layout on the Vita's screen (docs/consoles.md). */
char **boot_vita_args(int *argc)
{
    static char *argv[64];
    static char line[1024];
    const char *dir = "ux0:data/eidos/";
    char file[256];
    int n = 0;
    FILE *f;

    mkdir("ux0:data/eidos", 0777);
    snprintf(file, sizeof file, "%sstderr.txt", dir);
    (void)freopen(file, "w", stderr);
    setvbuf(stderr, NULL, _IONBF, 0);
    /* the program's other output goes to the same file: a stdout reopened
     * on its own wrote nothing under Vita3K */
    (void)freopen(file, "a", stdout);
    setvbuf(stdout, NULL, _IONBF, 0);   /* each line reaches the card at once */
    /* the home (extract/, config.txt) and the user folder (profiles/), as on a phone (host/main.c, mobile_args) */
    setenv("EIDOS_HOME", "ux0:data/eidos", 1);
    setenv("EIDOS_USER_DIR", "ux0:data/eidos", 1);
    setenv("EIDOS_OLD_PROFILE", "ux0:data/eidos/profile", 1);
    /* the game data is this folder's: a development build's own data
     * folder (a path of the PC it was built on) is never used here */
    setenv("EIDOS_NO_BUILT_DATA", "1", 1);
    argv[n++] = "eidos";
    argv[n++] = "--layout";
    argv[n++] = "one";
    argv[n++] = "--window";
    argv[n++] = "--standalone";    /* no launcher here: the game's own mod manager */
    setenv("EIDOS_TOUCH_DEVICE", "1", 1);
    /* the first-run screen names the ROM's folder (install/picker.c) */
    setenv("EIDOS_CONSOLE", "Vita", 1);
    setenv("EIDOS_ROM_FOLDER", "ux0:data/eidos/", 1);
    /* The presenter: OpenGL through vitaGL when the shader compiler the
     * player extracts from their own firmware is there (vitaGL looks in
     * these two places, docs/consoles.md); without it SDL's renderer
     * (GXM).  env.txt can still ask for either. */
    {
        FILE *cg = fopen("ur0:data/libshacccg.suprx", "rb");

        if (cg == NULL) {
            cg = fopen("ur0:data/external/libshacccg.suprx", "rb");
        }
        if (cg != NULL) {
            fclose(cg);
            setenv("EIDOS_RENDERER", "gl", 1);
        } else {
            setenv("EIDOS_RENDERER", "sdl", 1);
        }
    }
    snprintf(file, sizeof file, "%senv.txt", dir);
    if ((f = fopen(file, "r")) != NULL) {
        while (fgets(line, sizeof line, f) != NULL) {
            char *eq = strchr(line, '=');

            line[strcspn(line, "\r\n")] = 0;
            if (eq != NULL && line[0] != '#') {
                *eq = 0;
                setenv(line, eq + 1, 1);
            }
        }
        fclose(f);
    }
    vita_parts();
    vita_system_setup();        /* (after env.txt: EIDOS_VITA_CLOCKS) */
    vita_heartbeat_start();
    snprintf(file, sizeof file, "%sargs.txt", dir);
    if ((f = fopen(file, "r")) != NULL) {
        while (n < 63 && fgets(line, sizeof line, f) != NULL) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] != '\0' && line[0] != '#') {
                char *a = (char *)malloc(strlen(line) + 1);

                if (a != NULL) {
                    strcpy(a, line);
                    argv[n++] = a;
                }
            }
        }
        fclose(f);
    }
    argv[n] = NULL;
    *argc = n;
    return argv;
}
#endif

#if defined(_WIN32)
/* A laptop with two graphics chips: the drivers look for these exports and
 * run the program on the fast one (NVIDIA Optimus, AMD PowerXpress).  With
 * OpenGL nothing else asks for it. */
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
#endif
