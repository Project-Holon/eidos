/*
 * engine/access/message.c -- the texts the game types out, a page at a time.
 *
 * The game types a text with a printer (arm9/printsys.c): state 0 types, 1
 * waits for a button, 2 is done.  At a wait its cursor already stands on the
 * next page, so the page to come is read there and said when the game goes
 * on.  A printer is the work of a game task and can be freed at any time:
 * each frame it must still look like the one that was started, or it is
 * forgotten.
 */
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_text.h"
#include "input.h"
#include "offsets.h"

#define TP_STATE   0x00u
#define TP_WIN     0x08u
#define TP_TASK    0x10u
#define TP_CURSOR  0x14u

#define CH_END     0xFFFFu
#define CH_TAG     0xF000u
#define TAG_SCROLL 0xBE00u
#define TAG_CLEAR  0xBE01u

#define PRINTERS 8
#define TAKERS   8

typedef struct Watch {
    const u8 *printer;
    const void *win, *task;
    u32 first, end;             /* the text: its first character and its end  */
    int page, waiting;
    u32 next;                   /* where the page after the wait starts       */
    u32 frame;                  /* when it was started                       */
} Watch;

static Watch g_watch[PRINTERS];
static AccMessageTaker g_taker[TAKERS];
static char g_last[1024];
static u32 g_count;

void acc_message_taker(AccMessageTaker fn)
{
    int i;

    for (i = 0; i < TAKERS; i++) {
        if (g_taker[i] == fn) {
            return;
        }
        if (g_taker[i] == NULL) {
            g_taker[i] = fn;
            return;
        }
    }
}

const char *acc_message_last(void) { return g_last; }
u32 acc_message_count(void) { return g_count; }

/* The length of the page at `u`: up to the wait for a button or the end. */
static int page_len(const u16 *u, int max)
{
    int i = 0;

    while (i < max && u[i] != CH_END) {
        if (u[i] == CH_TAG) {
            if (i + 2 >= max) {
                break;
            }
            if (u[i + 1] == TAG_SCROLL || u[i + 1] == TAG_CLEAR) {
                break;
            }
            i += 3 + (int)u[i + 2];
            continue;
        }
        i++;
    }
    return i < max ? i : max;
}

/* A page's characters as a message, to the takers or said. */
static void say_message(const u16 *u, int n, const void *win, const void *printer, int page)
{
    char raw[1024], text[1024];
    AccMessage m;
    int i;

    ui_utf8(u, n, raw, (int)sizeof raw, UI_TEXT_LINES);
    acc_clean(raw, text, (int)sizeof text);
    if (text[0] == '\0') {
        return;
    }
    memcpy(g_last, text, sizeof g_last);
    g_count++;
    m.win = win;
    m.printer = printer;
    m.page = page;
    m.text = g_last;
    for (i = 0; i < TAKERS && g_taker[i] != NULL; i++) {
        if (g_taker[i](&m)) {
            return;
        }
    }
    /* a page the player turned to replaces the one before; a battle's lines
     * follow each other on their own, so they wait their turn */
    if (!acc_battle_on()) {
        acc_lines_reset();
    }
    acc_say(page > 0 && !acc_battle_on() ? ACC_NOW : ACC_QUEUE, g_last);
}

static void page_said(const Watch *w, u32 at)
{
    const u16 *u = (const u16 *)(uintptr_t)at;

    if (at >= w->first && at < w->end) {
        say_message(u, page_len(u, (int)(w->end - at) / 2), w->win, w->printer, w->page);
    }
}

void acc_text_shown(const void *win, const void *strbuf)
{
    if (strbuf != NULL && acc_on()) {
        say_message((const u16 *)(uintptr_t)((u32)(uintptr_t)strbuf + STR_CHARS), (int)rd16(strbuf, STR_LENGTH), win, NULL, 0);
    }
}

void acc_text_started(void *printer, const void *win, const void *strbuf)
{
    Watch *w = NULL;
    int i;

    if (printer == NULL || strbuf == NULL || !acc_on()) {
        return;
    }
    for (i = 0; i < PRINTERS; i++) {
        /* one of the game's two print calls goes through the other: heard twice */
        if (g_watch[i].printer == (const u8 *)printer && g_watch[i].frame == bw_input_frame_number()
            && g_watch[i].first == (u32)(uintptr_t)strbuf + STR_CHARS) {
            return;
        }
    }
    for (i = 0; i < PRINTERS && w == NULL; i++) {
        if (g_watch[i].printer == (const u8 *)printer || g_watch[i].printer == NULL) {
            w = &g_watch[i];
        }
    }
    if (w == NULL) {
        w = &g_watch[0];
    }
    w->printer = (const u8 *)printer;
    w->win = win;
    w->task = rdp(printer, TP_TASK);
    w->first = (u32)(uintptr_t)strbuf + STR_CHARS;
    w->end = w->first + 2u * (u32)rd16(strbuf, STR_LENGTH);
    w->page = 0;
    w->waiting = 0;
    w->frame = bw_input_frame_number();
    page_said(w, w->first);
}

void acc_message_forget(void)
{
    memset(g_watch, 0, sizeof g_watch);
}

void acc_message_frame(void)
{
    int i;

    for (i = 0; i < PRINTERS; i++) {
        Watch *w = &g_watch[i];
        u32 state, cursor;

        if (w->printer == NULL) {
            continue;
        }
        state = rd32(w->printer, TP_STATE);
        cursor = rd32(w->printer, TP_CURSOR);
        if (rdp(w->printer, TP_WIN) != w->win || rdp(w->printer, TP_TASK) != w->task || state > 2u
            || cursor < w->first || cursor > w->end) {
            w->printer = NULL;
            continue;
        }
        if (state == 1u) {
            w->waiting = 1;
            w->next = cursor;
        } else if (w->waiting) {
            w->waiting = 0;
            w->page++;
            page_said(w, w->next);
        }
        if (state == 2u) {
            w->printer = NULL;
        }
    }
}
