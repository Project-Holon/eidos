/*
 * sdk/crash_log.h -- a crash's report as a file in the player's profile.
 *
 * A release game is a windowed program: its stderr goes nowhere, and a
 * player whose game stopped has nothing to send.  So a crash or a panic
 * (and a native run's watchdog, --watchdog: the 64-bit program has none)
 * writes its report to <profile>/crashes/crash-<date>-<time>.txt as
 * well, beside settings.ini and never inside saves/: a header (the eidos
 * version and the mods in force, bw_crash_log_folder), the run's first
 * lines and its last ones (the program's stderr as it went by,
 * bw_crash_log_line: the game and data it found, the mods' load lines and
 * their errors), then the report itself.  Each crash has a file of its
 * own, and every file is bounded (BW_CRASH_LOG_HEAD lines and
 * BW_CRASH_LOG_TAIL lines of at most BW_CRASH_LOG_WIDTH bytes).
 *
 * The file is meant to be posted in a public issue: the player's own
 * folder (USERPROFILE, HOME) is written as "~" wherever a line names it.
 *
 * The 64-bit program's host (host/main.c, host/wasi.c) keeps the lines and
 * writes the file, since a trap leaves nothing of the game's to run; the
 * game hands it the folder through the host's crash_folder (sdk/plat_crash.c).
 * It sees every stderr write of the game's (fd 2) and its own messages
 * (host_say).  A native build (the 32-bit Windows one, the Vita's) writes
 * the file from its own reporters, with the header and the report but none
 * of the run's lines: its stderr is the C library's, with no one place that
 * sees every write.  The Vita has no reporter (the system's crash dump
 * stands), so a file there comes from a panic only.  No allocation and no
 * lock that a crash could have left held: what the report needs lives in
 * fixed buffers, and a writer that cannot take the lines goes without them.
 */
#ifndef BW_CRASH_LOG_H
#define BW_CRASH_LOG_H

#include <stddef.h>
#include <stdio.h>

#define BW_CRASH_LOG_HEAD  40u      /* the run's first lines */
#define BW_CRASH_LOG_TAIL  80u      /* its last ones */
#define BW_CRASH_LOG_WIDTH 240u     /* a longer line is cut */

/* The folder a report goes in (the profile's; "crashes" is made in it), and
 * the header's text: "eidos 0.2.13", the mods, one per line.  Either may be
 * NULL to keep what it was.  Called again at each change. */
void bw_crash_log_folder(const char *dir, const char *about);

/* Bytes the program wrote to stderr, in pieces as they come: whole lines
 * are kept, the first BW_CRASH_LOG_HEAD for good and the rest in a ring. */
void bw_crash_log_line(const char *text, size_t n);

/* A report begins: the file made and its header, `what` (the first line of
 * the report: "the game stopped (wasm trap: out of bounds)") and the kept
 * lines written.  The caller writes the rest of the report with
 * bw_crash_log_say, which also writes it to stderr, and ends it with
 * bw_crash_log_end.  Returns 0 when no folder was given or the file cannot
 * be made: the report then goes to stderr only. */
int  bw_crash_log_begin(const char *what);
void bw_crash_log_say(const char *fmt, ...)
#if defined(__GNUC__)
    __attribute__((format(printf, 1, 2)))
#endif
    ;
void bw_crash_log_end(void);

#endif /* BW_CRASH_LOG_H */
