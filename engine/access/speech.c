/*
 * engine/access/speech.c -- from a line of words to the voice, or to the trace.
 */
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "access.h"
#include "nav_int.h"
#include "settings.h"
#include "ui_lang.h"

static int g_state;             /* 0 not opened, 1 speaking, 2 trace only, 3 off */
static int g_trace;
static u32 g_life = 1;          /* grows each time speech is turned on */

static int env_on(const char *name)
{
    const char *v = getenv(name);

    return v != NULL && v[0] != '\0' && v[0] != '0';
}

static void open_once(void)
{
    if (g_state != 0) {
        return;
    }
    /* a silent run never opens the library: even "stop speaking" would reach
     * the screen reader of whoever uses the computer */
    if (!env_on("EIDOS_ACCESS_SILENT") && acc_out_open()) {
        g_state = 1;
    } else {
        g_state = g_trace ? 2 : 3;
    }
    if (g_trace) {
        fprintf(stderr, "access: %s\n", g_state == 1 ? "speech is open" : "trace only");
    }
}

/* The library lies beside the program (or a trace is kept).  Nothing is
 * opened to answer. */
int acc_there(void)
{
    static int there = -1;

    if (there < 0) {
        g_trace = env_on("EIDOS_ACCESS_TRACE");
        there = g_trace || acc_out_there();
    }
    return there;
}

static void emit(unsigned how, const char *utf8);

/* The player's setting (Accessibility, Speech).  While nobody has chosen, it is on
 * for who runs a screen reader: looked for once, and only here, where the
 * library is known to be there.  Turned off, it says so as its last line;
 * the library is not opened while it is off. */
static int wanted(void)
{
    static int was = 1, looked;
    int now;

    if (!looked && eidos_settings_speech_from() == EIDOS_SPEECH_OPEN) {
        looked = 1;
        if (g_trace || acc_out_asked()) {
            eidos_settings_speech_found();
        }
    }
    now = eidos_settings_get(EIDOS_OPT_SPEECH) != 0;
    if (now != was) {
        was = now;
        g_life += now;
        if (!now && (g_state == 1 || g_state == 2)) {
            emit(ACC_NOW, ui_tr("Speech off. Turn it on again on this row, or in the launcher."));
        }
    }
    return now;
}

u32 acc_life(void)
{
    return g_life;
}

int acc_offered(void)
{
    return acc_there() && (eidos_settings_speech_from() != EIDOS_SPEECH_TOLD || eidos_settings_get(EIDOS_OPT_SPEECH) != 0);
}

void acc_check_voice(void)
{
    if (g_state == 1 && !acc_out_open()) {
        g_state = g_trace ? 2 : 3;
    }
}

int acc_on(void)
{
    if (!acc_there() || !wanted()) {
        return 0;
    }
    open_once();
    return g_state != 3;
}

void acc_say(unsigned how, const char *utf8)
{
    if (utf8 != NULL && acc_on()) {
        emit(how, utf8);
    }
}

static void emit(unsigned how, const char *utf8)
{
    char line[1024];

    acc_clean(utf8, line, (int)sizeof line);
    if (line[0] == '\0') {
        return;
    }
    if (nav_sweep_heard != NULL) {
        nav_sweep_heard(how, line);
    }
    acc_lines_heard(how, line);
    if (g_trace) {
        fprintf(stderr, "access: [%s] %s\n", (how & ACC_NOW) != 0 ? "now" : "queue", line);
    }
    if (g_state == 1) {
        acc_out_say(line, (how & ACC_NOW) != 0);
    }
}

void acc_sayf(unsigned how, const char *fmt, ...)
{
    char line[1024];
    va_list ap;

    va_start(ap, fmt);
    vsnprintf(line, sizeof line, fmt, ap);
    va_end(ap);
    acc_say(how, line);
}

void acc_hush(void)
{
    if (acc_on() && g_state == 1) {
        acc_out_hush();
    }
}
