/*
 * engine/access/apps_words.c -- see apps_words.h.
 */
#include <stdio.h>
#include <string.h>

#include "access.h"
#include "apps_words.h"
#include "game_mem.h"
#include "game_text.h"
#include "textbox.h"

/* ------------------------------------------------------------------ */
/* Printed by the game                                                 */
/* ------------------------------------------------------------------ */

#define PRINTS 160

typedef struct Print {
    const void *bmp;        /* NULL: free */
    int x, y;
    u32 seq;
    int button;             /* in one of the game's single buttons */
    char text[260];
} Print;

static Print g_print[PRINTS];
static u32 g_seq;
static const void *g_lit;       /* the lit button's bitmap */
static int g_held;              /* entries in use */

static void forget(Print *p)
{
    p->bmp = NULL;
    g_held--;
}

void acc_print_heard(const void *bmp, int x, int y, const void *strbuf)
{
    char raw[512], text[512];
    Print *p = NULL;
    int i;

    if (bmp == NULL || strbuf == NULL || !acc_on()) {
        return;
    }
    (void)ui_strbuf_utf8(strbuf, raw, (int)sizeof raw, UI_TEXT_LINES);
    acc_clean(raw, text, (int)sizeof text);
    for (i = 0; i < PRINTS && p == NULL; i++) {
        const Print *o = &g_print[i];

        if (o->bmp == bmp && ((o->x == x && o->y == y)              /* over the one before, */
            || (o->x - x >= -2 && o->x - x <= 2 && o->y - y >= -2 && o->y - y <= 2 && strcmp(o->text, text) == 0))) {
            p = &g_print[i];                /* or its outline, printed a pixel beside it */
        }
    }
    if (text[0] == '\0') {
        if (p != NULL) {
            forget(p);
        }
        return;
    }
    for (i = 0; i < PRINTS && p == NULL; i++) {
        if (g_print[i].bmp == NULL) {
            p = &g_print[i];
        }
    }
    if (p == NULL) {
        p = &g_print[0];
        for (i = 1; i < PRINTS; i++) {
            p = g_print[i].seq < p->seq ? &g_print[i] : p;     /* the oldest makes room */
        }
    }
    g_held += p->bmp == NULL;
    p->bmp = bmp;
    p->x = x;
    p->y = y;
    p->seq = ++g_seq;
    p->button = 0;
    acc_clean(text, p->text, (int)sizeof p->text);
}

void acc_print_cleared(const void *bmp)
{
    int i;

    for (i = 0; g_held > 0 && bmp != NULL && i < PRINTS; i++) {
        if (g_print[i].bmp == bmp) {
            forget(&g_print[i]);
        }
    }
    g_lit = g_lit == bmp ? NULL : g_lit;
}

void acc_print_box_cleared(const void *bmp, int x, int y, int w, int h)
{
    int i;

    for (i = 0; g_held > 0 && bmp != NULL && i < PRINTS; i++) {
        const Print *p = &g_print[i];

        /* (a line of text is about 16 pixels high: its middle decides) */
        if (p->bmp == bmp && p->x >= x - 2 && p->x < x + w && p->y + 8 >= y && p->y + 8 < y + h) {
            forget(&g_print[i]);
        }
    }
}

void acc_print_forget(void)
{
    int i;

    for (i = 0; i < PRINTS; i++) {
        g_print[i].bmp = NULL;
    }
    g_held = 0;
    g_lit = NULL;
    acc_drawn_want(0);
}

int acc_print_read(const void *bmp, char *out, int cap)
{
    int at = 0, lx = -32768, ly = -32768;

    out[0] = '\0';
    while (bmp != NULL) {
        const Print *best = NULL;
        int i, n;

        /* the next one down, or to the right on the same line */
        for (i = 0; i < PRINTS; i++) {
            const Print *p = &g_print[i];

            if (p->bmp != bmp || p->y < ly || (p->y == ly && p->x <= lx)) {
                continue;
            }
            if (best == NULL || p->y < best->y || (p->y == best->y && p->x < best->x)) {
                best = p;
            }
        }
        if (best == NULL) {
            break;
        }
        n = snprintf(out + at, (size_t)(cap - at), "%s%s", at > 0 ? ", " : "", best->text);
        at = n > 0 && at + n < cap ? at + n : cap - 1;
        lx = best->x;
        ly = best->y;
        if (at >= cap - 1) {
            break;
        }
    }
    return at;
}

int acc_print_window(const void *win, char *out, int cap)
{
    out[0] = '\0';
    return win != NULL ? acc_print_read(ui_bmpwin_bmp(win), out, cap) : 0;
}

void acc_print_button(const void *bmp)
{
    int i;

    for (i = 0; bmp != NULL && i < PRINTS; i++) {
        g_print[i].button |= g_print[i].bmp == bmp;
    }
}

void acc_button_made(const void *win)
{
    acc_print_button(win != NULL ? ui_bmpwin_bmp(win) : NULL);
}

void acc_button_lit(const void *win, int on)
{
    const void *bmp = win != NULL ? ui_bmpwin_bmp(win) : NULL;

    if (on) {
        g_lit = bmp;
    } else if (g_lit == bmp) {
        g_lit = NULL;
    }
}

int acc_button_text(char *out, int cap)
{
    return acc_print_read(g_lit, out, cap);
}

u32 acc_print_seq(void)
{
    return g_seq;
}

int acc_print_after(u32 since, char *out, int cap)
{
    u32 done = since;
    int at = 0;

    out[0] = '\0';
    for (;;) {
        const Print *first = NULL;
        char words[600];
        int i, n;

        /* the bitmap whose first new print is the oldest one left */
        for (i = 0; i < PRINTS; i++) {
            const Print *p = &g_print[i];
            int k, older = 0;

            if (p->bmp == NULL || p->button || p->seq <= done || (first != NULL && p->seq >= first->seq)) {
                continue;
            }
            for (k = 0; k < PRINTS && !older; k++) {        /* (one said with an earlier print of its bitmap) */
                older = g_print[k].bmp == p->bmp && g_print[k].seq > since && g_print[k].seq < p->seq;
            }
            first = older ? first : p;
        }
        if (first == NULL || at >= cap - 1) {
            return at;
        }
        done = first->seq;
        if (acc_print_read(first->bmp, words, (int)sizeof words) > 0 && strstr(out, words) == NULL) {
            n = snprintf(out + at, (size_t)(cap - at), "%s%s", at > 0 ? ". " : "", words);
            at = n > 0 && at + n < cap ? at + n : cap - 1;
        }
    }
}

/* ------------------------------------------------------------------ */
/* Drawn by the interface                                              */
/* ------------------------------------------------------------------ */

#define WORDS 160
#define ROWS  64

typedef struct Word { int x, y; char text[240]; } Word;
typedef struct Row { int x, y, w, h, lit; } Row;

static Word g_word[WORDS];
static Row g_row[ROWS];
static int g_nword, g_nrow, g_want, g_quiet;

static char g_focus[600];
static char g_page[24][300];
static int g_npage;

void acc_drawn_want(int on)
{
    if (!on || !g_want) {
        g_nword = g_nrow = g_npage = 0;
        g_focus[0] = '\0';
    }
    g_want = on;
}

void acc_drawn_quiet(int on)
{
    g_quiet = on;
}

void acc_drawn_text(int x, int y, const char *utf8)
{
    if (!g_want || g_quiet || g_nword >= WORDS || utf8 == NULL || utf8[strspn(utf8, " :/.,-|")] == '\0') {
        return;                         /* (a mark alone is no word: the C-Gear clock's colon comes and goes each second) */
    }
    g_word[g_nword].x = x;
    g_word[g_nword].y = y;
    acc_clean(utf8, g_word[g_nword].text, (int)sizeof g_word[0].text);
    g_nword += g_word[g_nword].text[0] != '\0';
}

void acc_drawn_bmp(int x, int y, const void *bmp)
{
    char text[400];

    if (g_want && !g_quiet && acc_print_read(bmp, text, (int)sizeof text) > 0) {
        acc_drawn_text(x, y, text);
    }
}

void acc_drawn_row(int x, int y, int w, int h, int lit)
{
    int i;

    if (!g_want || g_quiet) {
        return;
    }
    for (i = 0; i < g_nrow; i++) {
        Row *r = &g_row[i];

        if (r->x == x && r->y == y && r->w == w) {      /* the same row through two pieces */
            r->lit |= lit;
            r->h = h > r->h ? h : r->h;
            return;
        }
    }
    if (g_nrow < ROWS) {
        const Row r = { x, y, w, h, lit != 0 };

        g_row[g_nrow++] = r;
    }
}

static int in_row(const Word *w, const Row *r)
{
    return w->x >= r->x - 2 && w->x < r->x + r->w && w->y >= r->y - 4 && w->y < r->y + r->h - 2;
}

static int has(const char *line, const char *piece)
{
    return strstr(line, piece) != NULL;
}

void acc_drawn_frame(void)
{
    int i, j, at = 0, last_y = -1000;

    g_quiet = 0;
    if (!g_want || g_nword == 0) {
        return;                 /* nothing drawn this frame: the last one stands */
    }
    g_focus[0] = '\0';
    g_npage = 0;
    for (i = 0; i < g_nword; i++) {
        const Word *w = &g_word[i];
        int row = -1;

        for (j = 0; j < g_nrow; j++) {
            if (in_row(w, &g_row[j]) && (row < 0 || g_row[j].lit > g_row[row].lit)) {
                row = j;
            }
        }
        if (row >= 0) {
            if (g_row[row].lit && !has(g_focus, w->text) && at < (int)sizeof g_focus - 1) {
                const int n = snprintf(g_focus + at, sizeof g_focus - (size_t)at, "%s%s", at > 0 ? ", " : "", w->text);

                at = n > 0 ? at + n : at;
                at = at > (int)sizeof g_focus - 1 ? (int)sizeof g_focus - 1 : at;
            }
            continue;
        }
        /* a wrapped text's lines go on in one piece */
        if (g_npage > 0 && i > 0 && w->x == g_word[i - 1].x && w->y > last_y && w->y - last_y <= 18
            && strlen(g_page[g_npage - 1]) + strlen(w->text) + 2 < sizeof g_page[0]) {
            strcat(g_page[g_npage - 1], " ");
            strcat(g_page[g_npage - 1], w->text);
        } else if (g_npage < 24) {
            snprintf(g_page[g_npage++], sizeof g_page[0], "%s", w->text);
        }
        last_y = w->y;
    }
    g_nword = g_nrow = 0;
}

const char *acc_drawn_focus(void) { return g_focus; }
int acc_drawn_page_count(void) { return g_npage; }
const char *acc_drawn_page(int i) { return i >= 0 && i < g_npage ? g_page[i] : ""; }
