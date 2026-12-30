/*
 * games/bw2/readlog.c -- which of the words that may be pointers are read.
 *
 * The tree lists words of the game's data that look like pointers and are
 * not proven to be (layout/open_pointers.tsv: region, address, value).  The
 * port relocates the proven ones only, so one of these that the game does
 * use as a pointer is a fault waiting.  With --read-log FILE the run reports
 * each of them the game reads, once per reading instruction:
 *
 *     read log: ov012 0x0216D0F4 = 0x0216D100 (listed 0x0216D100) read at 0x00812345
 *
 * How: the 4 KB pages that hold a listed word are made inaccessible.  Every
 * access to one faults, is looked at, and is let through for that one
 * instruction (the processor's single-step flag).  Such a run is slower and
 * otherwise the same.
 *
 * What it catches: reads by code of this process, whatever the pointer they
 * came through, a wider SSE read or a string copy that covers the word
 * included.  What it does not:
 *   - reads by the system on the program's behalf (a file written straight
 *     from such a page; a file read straight INTO one fails, and the game
 *     stops there with its own message);
 *   - a second thread in the same page during another's one instruction
 *     (the game's threads run one at a time, so only the port's own could);
 *   - words the run does not reach.
 * The port's own reads (the relocation, an overlay's load) are reported too:
 * the program's map file names the reader from the last address.
 */

#include "readlog.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "overlay.h"
#include "types.h"

#if defined(_WIN32) && defined(__i386__)

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#define PAGE       0x1000u
#define WORDS_MAX  4096
#define SEEN_MAX   8192
#define TRAP_FLAG  0x100u

typedef struct {
    u32 addr, value;
    int overlay;                /* -1 for the ARM9's own data */
} Word;

static Word g_words[WORDS_MAX];
static int g_word_count;
static u32 g_pages[WORDS_MAX];
static int g_page_count;
static struct { u32 word, eip; } g_seen[SEEN_MAX];
static int g_seen_count;
static struct { DWORD thread; u32 page; } g_open[8];    /* let through until the next trap */
static CRITICAL_SECTION g_lock;

static int page_listed(u32 page)
{
    int i;

    for (i = 0; i < g_page_count; i++) {
        if (g_pages[i] == page) {
            return 1;
        }
    }
    return 0;
}

static void protect(u32 page, DWORD how)
{
    DWORD old;

    (void)VirtualProtect((void *)(uintptr_t)page, PAGE, how, &old);
}

/* The bytes one access of this instruction may cover: 16 for an SSE load. */
static u32 access_width(const u8 *op)
{
    while (*op == 0x66 || *op == 0xF2 || *op == 0xF3) {
        op++;
    }
    return *op == 0x0F && op[1] != 0xB6 && op[1] != 0xB7 && op[1] != 0xBE && op[1] != 0xBF ? 16u : 4u;
}

static void note(u32 addr, u32 eip)
{
    u32 width = access_width((const u8 *)(uintptr_t)eip);
    int i, k;

    for (i = 0; i < g_word_count; i++) {
        const Word *w = &g_words[i];

        if (addr >= w->addr + 4u || (addr < w->addr && (width == 4u || addr + width <= w->addr))) {
            continue;
        }
        if (w->overlay >= 0 && !bw_overlay_is_loaded((u32)w->overlay)) {
            continue;           /* another overlay's bytes are there now */
        }
        for (k = 0; k < g_seen_count; k++) {
            if (g_seen[k].word == w->addr && g_seen[k].eip == eip) {
                break;
            }
        }
        if (k < g_seen_count || g_seen_count == SEEN_MAX) {
            continue;
        }
        g_seen[g_seen_count].word = w->addr;
        g_seen[g_seen_count++].eip = eip;
        if (w->overlay >= 0) {
            fprintf(stderr, "read log: ov%03d", w->overlay);
        } else {
            fprintf(stderr, "read log: arm9");
        }
        fprintf(stderr, " 0x%08lX = 0x%08lX (listed 0x%08lX) read at 0x%08lX%s\n", (unsigned long)w->addr,
                (unsigned long)*(const u32 *)(uintptr_t)w->addr, (unsigned long)w->value,
                (unsigned long)eip, width == 16u ? " (a wide read over it)" : "");
    }
}

static LONG WINAPI on_fault(EXCEPTION_POINTERS *ep)
{
    const EXCEPTION_RECORD *er = ep->ExceptionRecord;
    DWORD me = GetCurrentThreadId();
    u32 addr, page;
    int i, mine = 0;

    if (er->ExceptionCode == EXCEPTION_SINGLE_STEP) {
        EnterCriticalSection(&g_lock);
        for (i = 0; i < 8; i++) {
            if (g_open[i].page != 0u && g_open[i].thread == me) {
                protect(g_open[i].page, PAGE_NOACCESS);
                g_open[i].page = 0u;
                mine = 1;
            }
        }
        LeaveCriticalSection(&g_lock);
        return mine ? EXCEPTION_CONTINUE_EXECUTION : EXCEPTION_CONTINUE_SEARCH;
    }
    if (er->ExceptionCode != EXCEPTION_ACCESS_VIOLATION || er->NumberParameters < 2
        || er->ExceptionInformation[0] > 1u) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    addr = (u32)er->ExceptionInformation[1];
    page = addr & ~(PAGE - 1u);
    if (!page_listed(page)) {
        return EXCEPTION_CONTINUE_SEARCH;
    }
    EnterCriticalSection(&g_lock);
    protect(page, PAGE_READWRITE);
    if (er->ExceptionInformation[0] == 0u) {
        note(addr, (u32)ep->ContextRecord->Eip);
    }
    for (i = 0; i < 8 && g_open[i].page != 0u; i++) {
    }
    if (i < 8) {
        g_open[i].thread = me;
        g_open[i].page = page;
    }
    LeaveCriticalSection(&g_lock);
    ep->ContextRecord->EFlags |= TRAP_FLAG;
    return EXCEPTION_CONTINUE_EXECUTION;
}

int bw_readlog_start(const char *path)
{
    char line[512], region[32];
    unsigned long addr, value;
    FILE *f = fopen(path, "rb");
    int i;

    if (f == NULL) {
        return -1;
    }
    while (fgets(line, sizeof line, f) != NULL && g_word_count < WORDS_MAX) {
        Word *w = &g_words[g_word_count];

        if (sscanf(line, "%31s 0x%lx 0x%lx", region, &addr, &value) != 3) {
            continue;
        }
        w->addr = (u32)addr;
        w->value = (u32)value;
        w->overlay = strncmp(region, "ov", 2) == 0 ? atoi(region + 2) : -1;
        g_word_count++;
        if (!page_listed((u32)addr & ~(PAGE - 1u))) {
            g_pages[g_page_count++] = (u32)addr & ~(PAGE - 1u);
        }
    }
    fclose(f);
    InitializeCriticalSection(&g_lock);
    AddVectoredExceptionHandler(1, on_fault);
    for (i = 0; i < g_page_count; i++) {
        protect(g_pages[i], PAGE_NOACCESS);
    }
    fprintf(stderr, "read log: %d words in %d pages\n", g_word_count, g_page_count);
    return 0;
}

#else

int bw_readlog_start(const char *path)
{
    (void)path;
    return -1;
}

#endif
