/*
 * sdk/crash_log.c -- a crash's report as a file in the player's profile
 * (sdk/crash_log.h).
 */

#include "crash_log.h"

#include <stdarg.h>
#include <stdatomic.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include "plat_dir.h"
#include "plat_save.h"

static char g_dir[1024];
static char g_about[2048];

/* The kept lines.  g_lines counts every whole line seen; the first
 * BW_CRASH_LOG_HEAD are in g_head, the last BW_CRASH_LOG_TAIL after them
 * in g_tail (line k at k % BW_CRASH_LOG_TAIL). */
static char g_head[BW_CRASH_LOG_HEAD][BW_CRASH_LOG_WIDTH];
static char g_tail[BW_CRASH_LOG_TAIL][BW_CRASH_LOG_WIDTH];
static unsigned long g_lines;
static char g_cur[BW_CRASH_LOG_WIDTH];      /* the line being written */
static size_t g_cur_n;

/* Held while the lines change: a writer on another thread waits a little,
 * a report goes without the lines rather than wait for a thread that
 * stopped holding it. */
static atomic_flag g_busy = ATOMIC_FLAG_INIT;

static int take(unsigned tries)
{
    while (atomic_flag_test_and_set(&g_busy)) {
        if (tries-- == 0) {
            return 0;
        }
    }
    return 1;
}

static void give(void)
{
    atomic_flag_clear(&g_busy);
}

static void copy(char *dst, size_t cap, const char *src)
{
    size_t n = strlen(src);

    if (n >= cap) {
        n = cap - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

void bw_crash_log_folder(const char *dir, const char *about)
{
    if (!take(1000000u)) {
        return;
    }
    if (dir != NULL) {
        copy(g_dir, sizeof g_dir, dir);
    }
    if (about != NULL) {
        copy(g_about, sizeof g_about, about);
    }
    give();
}

static void line_done(void)
{
    char *to = g_lines < BW_CRASH_LOG_HEAD ? g_head[g_lines]
             : g_tail[(g_lines - BW_CRASH_LOG_HEAD) % BW_CRASH_LOG_TAIL];

    memcpy(to, g_cur, g_cur_n);
    to[g_cur_n] = '\0';
    g_cur_n = 0;
    g_lines++;
}

void bw_crash_log_line(const char *text, size_t n)
{
    size_t i;

    if (text == NULL || !take(1000000u)) {
        return;
    }
    for (i = 0; i < n; i++) {
        if (text[i] == '\n') {
            line_done();
        } else if (text[i] != '\r' && g_cur_n < BW_CRASH_LOG_WIDTH - 1) {
            g_cur[g_cur_n++] = text[i];
        }
    }
    give();
}

/* ------------------------------------------------------------------ */
/* The report                                                          */
/* ------------------------------------------------------------------ */

static FILE *g_file;
static char g_path[1200];         /* the folder's 1100, "/crash-", the date, "-99.txt" */
static char g_home[512];          /* the player's own folder, written "~" */
static size_t g_home_n;

static int same_char(char a, char b)
{
    if (a == '\\') {
        a = '/';
    }
    if (b == '\\') {
        b = '/';
    }
#if defined(_WIN32)
    if (a >= 'A' && a <= 'Z') {
        a = (char)(a - 'A' + 'a');
    }
    if (b >= 'A' && b <= 'Z') {
        b = (char)(b - 'A' + 'a');
    }
#endif
    return a == b;
}

/* `s` to the file, the player's folder as "~" (a path can be cut at the
 * line's width: whatever of the folder is left is written as it is). */
static void put_clean(const char *s)
{
    while (*s != '\0') {
        size_t k = 0;

        if (g_home_n > 1) {
            while (k < g_home_n && s[k] != '\0' && same_char(s[k], g_home[k])) {
                k++;
            }
        }
        if (g_home_n > 1 && k == g_home_n) {
            fputc('~', g_file);
            s += k;
        } else {
            fputc(*s, g_file);
            s++;
        }
    }
}

static void home_find(void)
{
#if defined(_WIN32)
    const char *h = getenv("USERPROFILE");
#else
    const char *h = getenv("HOME");
#endif
    size_t n;

    g_home_n = 0;
    if (h == NULL || h[0] == '\0' || strlen(h) >= sizeof g_home) {
        return;
    }
    copy(g_home, sizeof g_home, h);
    n = strlen(g_home);
    while (n > 1 && (g_home[n - 1] == '/' || g_home[n - 1] == '\\')) {
        g_home[--n] = '\0';
    }
    g_home_n = n;
}

int bw_crash_log_begin(const char *what)
{
    char folder[1100], stamp[64];
    time_t now = time(NULL);
    struct tm *tm = localtime(&now);
    int have_lines;
    unsigned i;

    if (g_file != NULL || g_dir[0] == '\0') {
        return g_file != NULL;
    }
    snprintf(folder, sizeof folder, "%s/crashes", g_dir);
    if (bw_plat_mkdirs(folder) != 0) {
        return 0;
    }
    if (tm != NULL) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d-%H%M%S", tm);
    } else {
        snprintf(stamp, sizeof stamp, "%lu", (unsigned long)now);
    }
    /* never over an earlier report: a second crash in the same second
     * takes the next number */
    snprintf(g_path, sizeof g_path, "%s/crash-%s.txt", folder, stamp);
    for (i = 2; bw_plat_path_kind(g_path) != BW_PATH_NONE && i < 100; i++) {
        snprintf(g_path, sizeof g_path, "%s/crash-%s-%u.txt", folder, stamp, i);
    }
    if (bw_plat_path_kind(g_path) != BW_PATH_NONE || (g_file = fopen(g_path, "w")) == NULL) {
        return 0;
    }
    home_find();
    have_lines = take(1000u);
    fputs("eidos crash report\n", g_file);
    if (g_about[0] != '\0') {
        put_clean(g_about);
        fputc('\n', g_file);
    }
    if (tm != NULL) {
        strftime(stamp, sizeof stamp, "%Y-%m-%d %H:%M:%S", tm);
        fprintf(g_file, "at %s\n", stamp);
    }
    fputs("\n", g_file);
    put_clean(what != NULL ? what : "?");
    fputs("\n\n", g_file);
    if (!have_lines) {
        fputs("(the run's lines could not be read)\n", g_file);
    } else if (g_lines == 0 && g_cur_n == 0) {
        give();                     /* (a native build: no lines are kept) */
    } else {
        unsigned long head = g_lines < BW_CRASH_LOG_HEAD ? g_lines : BW_CRASH_LOG_HEAD;
        unsigned long tail = g_lines - head;
        unsigned long k;

        fputs("The run's first lines:\n", g_file);
        for (k = 0; k < head; k++) {
            fputs("  ", g_file);
            put_clean(g_head[k]);
            fputc('\n', g_file);
        }
        if (tail > BW_CRASH_LOG_TAIL) {
            fprintf(g_file, "  (%lu lines left out)\n", tail - BW_CRASH_LOG_TAIL);
            k = g_lines - BW_CRASH_LOG_TAIL;
        } else {
            k = head;
        }
        for (; k < g_lines; k++) {
            fputs("  ", g_file);
            put_clean(g_tail[(k - BW_CRASH_LOG_HEAD) % BW_CRASH_LOG_TAIL]);
            fputc('\n', g_file);
        }
        if (g_cur_n > 0) {
            g_cur[g_cur_n] = '\0';
            fputs("  ", g_file);
            put_clean(g_cur);
            fputc('\n', g_file);
        }
        give();
    }
    fputs("\nThe report:\n", g_file);
    put_clean(what != NULL ? what : "?");
    fputc('\n', g_file);
    fflush(g_file);
    return 1;
}

void bw_crash_log_say(const char *fmt, ...)
{
    char line[1024];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    fputs(line, stderr);
    if (g_file != NULL) {
        put_clean(line);
    }
}

void bw_crash_log_end(void)
{
    fflush(stderr);
    if (g_file == NULL) {
        return;
    }
    fclose(g_file);
    g_file = NULL;
    fprintf(stderr, "eidos: this report is also in %s\n", g_path);
    fflush(stderr);
}
