/*
 * host/ps4/main.c -- the PS4's entry.  The game runs on a thread of its own
 * with a large stack (host/main.c, whose main the build names eidos_main);
 * this one shows the program's messages on the screen, since the console
 * gives them nowhere else.
 *
 *   a USB drive, or /data/eidos   the game's ROM, for the first start: the
 *                     only .nds file there (usb.c)
 *   /data/eidos/extract-...       the game data made from it
 *   /data/eidos       settings, saves, stderr.txt, and optionally
 *   /data/eidos/args.txt   arguments in place of the default ones, one a line
 *
 * A PS4 program must not return from main nor call exit: the end of the
 * game is caught (--wrap=exit, --wrap=abort), shown, and OPTIONS leaves.
 */
#include <errno.h>
#include <fcntl.h>
#include <pthread.h>
#include <stdarg.h>
#include <stdatomic.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/uio.h>
#include <unistd.h>

#include <orbis/Pad.h>
#include <orbis/SystemService.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

#include "font.h"
#include "screen.h"

#define W PS4_W
#define H PS4_H
#define LOG_PATH "/data/eidos/stderr.txt"

int eidos_main(int argc, char **argv);
int ps4_usb_open(const char *name, char *why, size_t n);     /* host/ps4/usb.c */
int ps4_rom_find(char *path, size_t n, char *shown, size_t m, char *why, size_t k);
int ps4_rom_installed(void);
extern unsigned ps4_usb_switches;
int k_handler(int, void (*)(int, void *)) __asm__("sceKernelInstallExceptionHandler");

#ifndef EIDOS_PS4_VERSION
#define EIDOS_PS4_VERSION "0"
#endif
#ifndef EIDOS_PS4_ARGS
#define EIDOS_PS4_ARGS "--window", "--layout", "one", "--windowed", "--standalone", "--profile", "600"
#endif

int ps4_pad = -1;
int ps4_tz_seconds;                     /* the console's local time minus UTC */
static atomic_int g_end;                /* 0: runs; 1: exit; 2: abort; 3: a fault */
static int g_code;
static int g_log = -1, g_usb = -1;    /* the messages: the file, and its copy on a USB drive */

static void stop_here(int how, int code)
{
    g_code = code;
    atomic_store(&g_end, how);
    for (;;) {
        sceKernelUsleep(1000000);
    }
}

void __wrap_exit(int code)
{
    fflush(stdout);
    fflush(stderr);
    stop_here(1, code);
}

void __wrap_abort(void)
{
    fflush(stderr);
    stop_here(2, 0);
}

/* The C library's standard streams to the log (--wrap; shadPS4 has no dup2). */
ssize_t __real__writev(int fd, const struct iovec *v, int n);
ssize_t __real__write(int fd, const void *p, size_t n);

static int is_log(int fd)
{
    return (fd == 1 || fd == 2) && g_log >= 0;
}

/* The drive's copy goes through memory: a write to the drive takes 10 ms and more (its sync a second), and the game
 * would wait for each line.  The main thread writes it out (usb_drain), after the game's end and a fault too. */
static char g_ring[1u << 20];
static size_t g_put, g_got;             /* bytes in and out since the start */
static pthread_mutex_t g_ring_lock = PTHREAD_MUTEX_INITIALIZER;

static void usb_put(const char *p, size_t n)
{
    if (g_usb < 0 || n == 0) return;
    pthread_mutex_lock(&g_ring_lock);
    if (n <= sizeof g_ring - (g_put - g_got)) {         /* (full: the line is lost here, not in the file) */
        for (size_t i = 0; i < n; i++) g_ring[(g_put + i) % sizeof g_ring] = p[i];
        g_put += n;
    }
    pthread_mutex_unlock(&g_ring_lock);
}

static void usb_drain(void)
{
    if (g_usb < 0) return;
    for (;;) {
        size_t at, n;

        pthread_mutex_lock(&g_ring_lock);
        at = g_got % sizeof g_ring;
        n = g_put - g_got;
        pthread_mutex_unlock(&g_ring_lock);
        if (n == 0) return;
        if (n > sizeof g_ring - at) n = sizeof g_ring - at;
        (void)__real__write(g_usb, g_ring + at, n);
        pthread_mutex_lock(&g_ring_lock);
        g_got += n;
        pthread_mutex_unlock(&g_ring_lock);
    }
}

/* Each line of it begins with the time since the start, in seconds. */
static void log_time(const char *last, size_t len)
{
    static int inside;                  /* a line is begun */
    char b[32];
    int n;

    if (len == 0) return;
    if (!inside) {
        n = snprintf(b, sizeof b, "[%.2f] ", (double)sceKernelGetProcessTime() / 1e6);
        usb_put(b, (size_t)n);
        (void)__real__write(g_log, b, (size_t)n);
    }
    inside = last[len - 1] != '\n' && last[len - 1] != '\r';
}

ssize_t __wrap__writev(int fd, const struct iovec *v, int n)
{
    if (is_log(fd)) {
        int k = n;

        while (k > 0 && v[k - 1].iov_len == 0) k--;
        if (k > 0) log_time(v[k - 1].iov_base, v[k - 1].iov_len);
    }
    if (is_log(fd) && g_usb >= 0) {
        for (int i = 0; i < n; i++) usb_put(v[i].iov_base, v[i].iov_len);
    }
    return __real__writev(is_log(fd) ? g_log : fd, v, n);
}

ssize_t __wrap__write(int fd, const void *p, size_t n)
{
    if (is_log(fd)) log_time(p, n);
    if (is_log(fd)) usb_put(p, n);
    return __real__write(is_log(fd) ? g_log : fd, p, n);
}

extern char __text_start[];

/* Where it stopped.  The context is FreeBSD's ucontext with the registers at
 * 0x40; addresses are given from main's, which the ELF file has too. */
static void on_fault(int sig, void *ctx)
{
    const uint64_t *m = (const uint64_t *)((const char *)ctx + 0x40);
    uint64_t rip = m[0xa0 / 8], rsp = m[0xb8 / 8], base = (uint64_t)(uintptr_t)&eidos_main;
    char b[200];
    int n, i, shown = 0;

    n = snprintf(b, sizeof b, "eidos: fault: signal %d, address 0x%llx, eidos_main%+lld\n", sig,
                 (unsigned long long)m[0x88 / 8], (long long)(rip - base));
    (void)__wrap__write(2, b, (size_t)n);
    if ((rsp & 7) == 0 && rsp > 0x10000) {
        for (i = 0; i < 2048 && shown < 24; i++) {
            uint64_t v = ((const uint64_t *)(uintptr_t)rsp)[i];

            if (v > (uint64_t)(uintptr_t)__text_start && v < (uint64_t)(uintptr_t)__text_start + 0x3000000) {
                n = snprintf(b, sizeof b, "  stack: eidos_main%+lld\n", (long long)(v - base));
                (void)__wrap__write(2, b, (size_t)n);
                shown++;
            }
        }
    }
    stop_here(3, sig);
}

static int g_making;                    /* the game data is made first, from this ROM */
static char g_rom[400];
static char *g_argv[64] = { "eidos", EIDOS_PS4_ARGS };

static void *game_main(void *p)
{
    int n = 0;
    FILE *f = fopen("/data/eidos/args.txt", "r");

    (void)p;
    if (f != NULL) {
        char line[512];

        n = 1;
        while (n < 63 && fgets(line, sizeof line, f) != NULL) {
            line[strcspn(line, "\r\n")] = 0;
            if (line[0] != 0 && line[0] != '#') {
                g_argv[n++] = strdup(line);
            }
        }
        g_argv[n] = NULL;
        fclose(f);
    }
    if (g_making) {
        for (n = 0; g_argv[n] != NULL && n < 61; n++) {
        }
        g_argv[n++] = "--rom";
        g_argv[n++] = g_rom;
        g_argv[n] = NULL;
    }
    for (n = 0; g_argv[n] != NULL; n++) {
        fprintf(stderr, "%s%s", n > 0 ? " " : "args: ", g_argv[n]);
    }
    fprintf(stderr, "\n");
    __wrap_exit(eidos_main(n, g_argv));
    return NULL;
}

/* ---- the messages on the screen ---- */

static void text(uint32_t *fb, int x, int y, int k, uint32_t c, const char *s)
{
    for (; *s; s++, x += EIDOS_FONT_ADVANCE * k) {
        const u8 *g = eidos_font_glyph((u8)*s);

        if (x + EIDOS_FONT_COLS * k > W || y + EIDOS_FONT_ROWS * k > H) return;
        for (int r = 0; r < EIDOS_FONT_ROWS * k; r++)
            for (int q = 0; q < EIDOS_FONT_COLS * k; q++)
                if (g[r / k] >> (4 - q / k) & 1) fb[(size_t)(y + r) * W + x + q] = c;
    }
}

/* The end of the messages, cut into lines that fit. */
#define COLS 102
#define ROWS 34
static char g_row[ROWS][COLS + 1];
static int g_rows, g_col;

static void log_char(char c)
{
    if (c == '\n' || g_col == COLS) {
        g_rows++;
        g_col = 0;
        g_row[g_rows % ROWS][0] = 0;
        if (c == '\n') return;
    }
    if (c == '\r') {                    /* (the progress of making the data: one line, written over) */
        g_col = 0;
        g_row[g_rows % ROWS][0] = 0;
        return;
    }
    if ((unsigned char)c < 32) c = ' ';
    g_row[g_rows % ROWS][g_col++] = c;
    g_row[g_rows % ROWS][g_col] = 0;
}

static void log_read(void)
{
    static off_t at;
    char b[4096];
    ssize_t n;

    while ((n = pread(g_log, b, sizeof b, at)) > 0) {
        at += n;
        for (ssize_t i = 0; i < n; i++) log_char(b[i]);
    }
}

/* The start picture (sce_sys/pic1.png) stays until there is another to show. */
static void splash_off(void)
{
    static int done;

    if (!done) {
        done = 1;
        sceSystemServiceHideSplashScreen();
    }
}

static void leave(void)
{
    usb_drain();
    if (g_usb >= 0) fsync(g_usb);
    sceSystemServiceLoadExec("exit", NULL);
    for (;;) sceKernelUsleep(1000000);
}

/* The picture while the game starts, in the console's language: until
 * Vulkan has the television, and Vulkan's first one (host/sdl_gpu.c). */
static const char *g_loading = "LOADING";

static void read_language(void)
{
    int lang = 1;

    if (sceSystemServiceParamGetInt(1, &lang) != 0) return;
    g_loading = lang == 3 || lang == 20 ? "CARGANDO" : lang == 2 || lang == 22 ? "CHARGEMENT" : lang == 4 ? "LADEN"
              : lang == 5 ? "CARICAMENTO" : "LOADING";
}

void ps4_loading_picture(uint32_t *fb, int dots)
{
    const int k = 8, x = (W - (int)strlen(g_loading) * EIDOS_FONT_ADVANCE * k) / 2, y = (H - EIDOS_FONT_ROWS * k) / 2;
    char b[32];

    for (size_t p = 0; p < (size_t)W * H; p++) fb[p] = 0xFF000000;
    snprintf(b, sizeof b, "%s%.*s", g_loading, dots, "...");
    text(fb, x, y, k, 0xFFE0E0E0, b);
}

/* The messages, under a line of their own. */
static void draw_log(const char *head, uint32_t color)
{
    uint32_t *fb;

    log_read();
    if ((fb = ps4_screen_back()) == NULL) return;
    for (size_t p = 0; p < (size_t)W * H; p++) fb[p] = 0xFF102040;
    text(fb, 40, 24, 4, color, head);
    for (int i = 0; i < ROWS; i++) {
        int row = g_rows - ROWS + 1 + i;

        if (row >= 0) text(fb, 40, 76 + i * 29, 3, 0xFFE0E0E0, g_row[row % ROWS]);
    }
    ps4_screen_flip();
}

/* The first start: the ROM the game data is made from.  Comes back with one. */
static void find_rom(void)
{
    char shown[400], why[100];

    while (!ps4_rom_installed()) {
        int c = ps4_rom_find(g_rom, sizeof g_rom, shown, sizeof shown, why, sizeof why);
        unsigned was = ~0u;

        if (why[0] != 0) fprintf(stderr, "eidos: the USB drives: %s\n", why);
        if (c == 1) {
            fprintf(stderr, "eidos: the game's data is made from %s (this once)\n", shown);
            g_making = 1;
            return;
        }
        if (c < 0) {
            fprintf(stderr, "\nThe ROM cannot be opened: %s\n", shown);
        } else if (c > 1) {
            fprintf(stderr, "\nThere are %d .nds files (one is %s).\nLeave only the one to play.\n", c, shown);
        } else {
            fprintf(stderr, "\nNo game yet.  Put your Pokemon Black or White ROM (a .nds file, only one)\n"
                            "at the root of a USB drive, or in /data/eidos.\n");
        }
        fprintf(stderr, "\nCROSS: look again     OPTIONS: exit\n\n");
        splash_off();
        for (;;) {
            OrbisPadData d;

            memset(&d, 0, sizeof d);
            if (ps4_pad >= 0) (void)scePadReadState(ps4_pad, &d);
            if (d.buttons & ORBIS_PAD_BUTTON_OPTIONS) leave();
            if (d.buttons & ~was & ORBIS_PAD_BUTTON_CROSS) break;
            was = d.buttons;
            draw_log("EIDOS   THE GAME'S ROM", 0xFFFFE060);
        }
    }
}

/* The time zone and summer time of the console's settings (parameters 4, in
 * minutes, and 5). */
static void read_time_zone(void)
{
    int zone = 0, summer = 0;
    int rc = sceSystemServiceParamGetInt(4, &zone), rc2 = sceSystemServiceParamGetInt(5, &summer);

    if (rc == 0 && zone >= -720 && zone <= 840) {
        ps4_tz_seconds = zone * 60 + (rc2 == 0 && summer == 1 ? 3600 : 0);
    }
    fprintf(stderr, "eidos: time zone %d min (0x%08x), summer time %d (0x%08x): UTC%+d s\n", zone, (unsigned)rc, summer,
            (unsigned)rc2, ps4_tz_seconds);
}

/* A switch: an empty file at a USB drive's root (usb.c's bit), or in /data/eidos. */
static int switched(unsigned bit, const char *path)
{
    return (ps4_usb_switches >> bit & 1u) != 0 || access(path, F_OK) == 0;
}

int main(void)
{
    OrbisPthread th;
    OrbisPthreadAttr at;
    int user = -1, rc;

    (void)mkdir("/data/eidos", 0777);
    (void)rename(LOG_PATH, "/data/eidos/stderr.last.txt");
    g_log = open(LOG_PATH, O_RDWR | O_CREAT | O_TRUNC | O_APPEND, 0666);
    setvbuf(stderr, NULL, _IONBF, 0);
    setvbuf(stdout, NULL, _IOLBF, 1024);
    setenv("HOME", "/data/eidos", 1);
    setenv("EIDOS_HOME", "/data/eidos", 1);
    setenv("EIDOS_USER_DIR", "/data/eidos", 1);
    setenv("EIDOS_NO_BUILT_DATA", "1", 1);
    setenv("EIDOS_PAR_WORKERS", "4", 1);    /* six cores: the game, these, and one for the rest */
    setenv("SDL_VIDEO_DRIVER", "ps4", 1);
    setenv("SDL_AUDIO_DRIVER", "ps4", 1);
    setenv("SDL_JOYSTICK_ALLOW_BACKGROUND_EVENTS", "1", 1);
    {
        char why[100];

        g_usb = ps4_usb_open("eidos-log.txt", why, sizeof why);
        fprintf(stderr, "eidos: USB log: %s\n", why);
    }
    {
        /* Vulkan, or with a file nogpu.txt the CPU's drawing */
        int cpu = switched(1, "/data/eidos/nogpu.txt");

        setenv("EIDOS_RENDERER", cpu ? "sdl" : "gpu:vulkan", 1);
        setenv("EIDOS_WINDOW_SIZE", cpu ? "512x192" : "1920x1080", 1);
    }
    if (switched(0, "/data/eidos/slowlog.txt")) {
        setenv("EIDOS_SLOW_LOG", "1", 1);   /* each part of a frame over 2 ms, to the log */
        setenv("BMAP_PLACE_LOG", "1", 1);   /* and how long each battle's map took, and held the battle */
    }
    sceUserServiceInitialize(NULL);
    sceUserServiceGetInitialUser(&user);
    if (scePadInit() >= 0) ps4_pad = scePadOpen(user, 0, 0, NULL);
    rc = ps4_screen_init();
    fprintf(stderr, "eidos: PS4 port v" EIDOS_PS4_VERSION " (%s), video 0x%08x, log %d\n", sceKernelIsNeoMode() ? "Pro" : "base or Slim",
            (unsigned)rc, g_log);
    for (int s = 4; s <= 11; s++)
        if (s == 4 || s == 8 || s == 10 || s == 11) (void)k_handler(s, on_fault);

    read_time_zone();
    read_language();
    find_rom();
    scePthreadAttrInit(&at);
    scePthreadAttrSetstacksize(&at, 16u << 20);
    rc = scePthreadCreate(&th, &at, game_main, NULL, "eidos");
    if (rc != 0) fprintf(stderr, "eidos: no game thread (0x%08x)\n", (unsigned)rc);

    for (int shown = 0;;) {
        static const char *const k_how[] = { "STARTING", "ENDED", "ABORTED", "FAULT" };
        int how = atomic_load(&g_end);
        static uint64_t synced;
        OrbisPadData d;
        char b[120];

        usb_drain();
        if (g_usb >= 0 && sceKernelGetProcessTime() - synced > 2000000u) {
            fsync(g_usb);               /* the drive can be pulled out at any time */
            synced = sceKernelGetProcessTime();
        }
        if (ps4_screen_given() && how == 0) {       /* Vulkan shows its frames itself */
            splash_off();
            sceKernelUsleep(20000);
            continue;
        }
        /* the game's picture; the messages before its first one and after its end */
        if (how == 0 && ps4_game_frame_draw(250)) {
            shown = 1;
            splash_off();
            ps4_screen_flip();
            continue;
        }
        if (how == 0 && shown) continue;
        if (how == 0 && !g_making && sceKernelGetProcessTime() < 180000000u) {     /* (3 min: it is stuck, say where) */
            uint32_t *fb = ps4_screen_back();

            if (sceKernelGetProcessTime() > 4000000u && fb != NULL) {      /* (the start picture has its time) */
                splash_off();
                ps4_loading_picture(fb, (int)(sceKernelGetProcessTime() / 500000u % 4u));
                ps4_screen_flip();
            }
            continue;
        }
        splash_off();
        if (how != 0) sceKernelUsleep(100000);
        memset(&d, 0, sizeof d);
        if (ps4_pad >= 0) (void)scePadReadState(ps4_pad, &d);
        if (d.buttons & ORBIS_PAD_BUTTON_OPTIONS) leave();
        snprintf(b, sizeof b, "EIDOS   %s (%d)   %.0f s   OPTIONS: exit", how == 0 && g_making ? "MAKING THE GAME'S DATA" : k_how[how],
                 g_code, (double)sceKernelGetProcessTime() / 1e6);
        draw_log(b, how == 0 ? 0xFFFFE060 : how == 1 && g_code == 0 ? 0xFFA0FFA0 : 0xFFFF8080);
    }
}
