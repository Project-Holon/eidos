/*
 * engine/access/lines.c -- what a screen shows, read a line at a time.
 *
 * One reader for every screen.  A screen gives its lines when they are asked
 * for (AccScreen.lines in access.h), so they are always what stands there now;
 * one that gives none is read by the words it said last.  The place in them
 * starts over with each new focus: whatever is said to cut in is one.
 */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "ui_lang.h"

#define LINES    96
#define LINE_CAP 400
#define SECTIONS 16
#define HEARD    12

static char g_line[LINES][LINE_CAP];
static int g_n, g_at = -1;
static struct { int from; char title[64]; } g_section[SECTIONS];
static int g_nsection;
static AccLine g_each;

/* What the screen said since something last cut in. */
static char g_heard[HEARD][1024];
static int g_nheard;
static int g_reading;           /* the reader itself is speaking */
static char g_last[1024];       /* the last line of all, the reader's too */

/* ---- giving lines --------------------------------------------------- */

void acc_lines_add(const char *fmt, ...)
{
    char raw[LINE_CAP * 2];
    va_list ap;

    if (g_n >= LINES) {
        return;
    }
    va_start(ap, fmt);
    vsnprintf(raw, sizeof raw, fmt, ap);
    va_end(ap);
    acc_clean(raw, g_line[g_n], LINE_CAP);
    g_n += g_line[g_n][0] != '\0';
}

void acc_lines_section(const char *title)
{
    if (g_nsection > 0 && g_section[g_nsection - 1].from == g_n) {
        g_nsection--;                       /* the one before had no lines */
    }
    if (g_nsection < SECTIONS) {
        g_section[g_nsection].from = g_n;
        acc_clean(title, g_section[g_nsection].title, (int)sizeof g_section[0].title);
        g_nsection++;
    }
}

/* Whether a sentence ends at the mark `at`: not after "Sp.", "Lv.", "Dec.". */
static int sentence_ends(const char *s, int from, int at)
{
    int i = at, n = 0;

    if (at == from || s[at + 1] != ' ' || strchr(".?!", s[at]) == NULL) {
        return 0;
    }
    if (s[at] != '.') {
        return 1;
    }
    while (i > from && s[i - 1] != ' ') {
        i--;
        n++;
    }
    return (n > 3 || (s[at - 1] >= '0' && s[at - 1] <= '9')) && !(s[at + 2] >= '0' && s[at + 2] <= '9');
}

void acc_lines_text(const char *text)
{
    char all[2048];
    int i, from = 0;

    acc_clean(text, all, (int)sizeof all);
    for (i = 0; all[i] != '\0'; i++) {
        if (sentence_ends(all, from, i)) {
            all[i + 1] = '\0';
            acc_lines_add("%s", all + from);
            from = i + 2;
            i++;
        }
    }
    if (all[from] != '\0') {
        acc_lines_add("%s", all + from);
    }
}

AccLine *acc_lines_each(void)
{
    acc_line_start(&g_each);
    g_each.each = 1;
    return &g_each;
}

/* ---- what was said -------------------------------------------------- */

void acc_lines_heard(unsigned how, const char *line)
{
    snprintf(g_last, sizeof g_last, "%s", line);
    if (g_reading) {
        return;
    }
    if ((how & ACC_NOW) != 0) {
        acc_lines_reset();
    }
    if (g_nheard == HEARD) {
        memmove(g_heard[0], g_heard[1], sizeof g_heard - sizeof g_heard[0]);
        g_nheard--;
    }
    snprintf(g_heard[g_nheard++], sizeof g_heard[0], "%s", line);
}

void acc_lines_reset(void)
{
    g_at = -1;
    g_nheard = 0;
}

void acc_lines_top(void)
{
    g_at = -1;
}

void acc_lines_screen(const char *message)
{
    const int keep = g_nheard > 0 && strcmp(g_heard[g_nheard - 1], message) == 0;

    if (keep && g_nheard > 1) {
        memcpy(g_heard[0], g_heard[g_nheard - 1], sizeof g_heard[0]);
    }
    g_nheard = keep;
    g_at = -1;
}

void acc_lines_hint(void)
{
    static int told;

    if (!told) {
        told = 1;
        g_reading = 1;
        acc_say(ACC_QUEUE, acc_on_pad() ? ui_tr("Right stick down: the next line.") : ui_tr("Period: the next line."));
        g_reading = 0;
    }
}

void acc_lines_last(const char *message)
{
    char s[sizeof g_last];
    int i, asked = 0;

    for (i = 0; i < g_nheard; i++) {
        asked |= strcmp(g_heard[i], message) == 0;
    }
    snprintf(s, sizeof s, "%s", asked && !acc_battle_on() ? message : g_last);
    g_reading = 1;
    acc_say(ACC_NOW, s);
    g_reading = 0;
}

/* ---- reading -------------------------------------------------------- */

/* The length of a line without its place in a list ("..., 2 of 7"), which is
 * not this reader's. */
static int without_place(const char *s)
{
    const int n = (int)strlen(s);
    int i, a, b, end;

    for (i = n - 1; i > 1 && n - i < 24; i--) {
        if (s[i] == ' ' && strchr(",.?!:", s[i - 1]) != NULL) {
            end = 0;
            if (sscanf(s + i + 1, "%d %*s %d%n", &a, &b, &end) == 2 && i + 1 + end == n) {
                return s[i - 1] == ',' ? i - 1 : i;
            }
            break;
        }
    }
    return n;
}

static void fill(void (*lines)(void))
{
    int i, heard;

    g_n = g_nsection = 0;
    if (lines != NULL) {
        lines();
    }
    heard = g_n == 0 ? g_nheard : 0;
    for (i = 0; i < heard; i++) {
        char s[sizeof g_heard[0]];

        snprintf(s, sizeof s, "%.*s", without_place(g_heard[i]), g_heard[i]);
        acc_lines_text(s);
    }
    if (g_at >= g_n) {
        g_at = g_n - 1;
    }
}

static void say(const char *title)
{
    AccLine l;

    if (g_n == 0) {
        return;
    }
    acc_line_start(&l);
    acc_part(&l, title[0] != '\0' ? "%s:" : "%s", title);
    acc_part(&l, "%s", g_line[g_at]);
    acc_position(&l, g_at + 1, g_n);
    g_reading = 1;
    acc_line_say(&l, ACC_NOW);
    g_reading = 0;
}

void acc_lines_step(void (*lines)(void), int dir)
{
    fill(lines);
    if (g_n == 0) {
        return;
    }
    g_at += dir;
    g_at = g_at < 0 ? 0 : g_at >= g_n ? g_n - 1 : g_at;
    say("");
}

void acc_lines_jump(void (*lines)(void), int dir)
{
    int i, now = -1;

    fill(lines);
    if (g_nsection < 2) {
        return;
    }
    for (i = 0; i < g_nsection && g_section[i].from <= g_at; i++) {
        now = i;
    }
    if (dir > 0) {
        now += now < g_nsection - 1;
    } else if (now > 0 && g_section[now].from == g_at) {
        now--;                              /* from inside one: to its first line */
    }
    now = now < 0 ? 0 : now;
    if (g_section[now].from >= g_n) {
        return;
    }
    g_at = g_section[now].from;
    say(g_section[now].title);
}
