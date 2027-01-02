/*
 * games/bw2/themes/achroma/words.c -- the wide letters, and lines of text on
 * the theme's two grounds.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

typedef struct AcLetter {
    const char *id;             /* the letter, UTF-8 */
    const char *rows;
} AcLetter;

typedef struct AcMarked {
    const char *id, *base, *mark;
} AcMarked;

#ifndef AC_LETTERS
#define AC_LETTERS "letters.h"
#endif
#include AC_LETTERS

#define SPACE_W 3               /* a letter that is not there leaves this much */

typedef struct Found {
    const AcLetter *letter;     /* NULL: not there */
    const char *mark;           /* over it, or NULL */
    int bytes;
} Found;

static const AcLetter *look_up(const AcLetter *table, const char *s)
{
    for (; table->id != NULL; table++) {
        if (strncmp(s, table->id, strlen(table->id)) == 0) {
            return table;
        }
    }
    return NULL;
}

static Found next_letter(const char *s, int attack)
{
    Found f = { NULL, NULL, 1 };
    const AcMarked *m;

    for (m = k_marked; m->id != NULL; m++) {
        if (strncmp(s, m->id, strlen(m->id)) == 0) {
            f.letter = look_up(attack ? k_big : k_small, m->base);
            f.mark = m->mark;
            f.bytes = (int)strlen(m->id);
            return f;
        }
    }
    f.letter = look_up(attack ? k_big : k_small, s);
    if (f.letter != NULL) {
        f.bytes = (int)strlen(f.letter->id);
        return f;
    }
    while (((u8)s[f.bytes] & 0xC0u) == 0x80u) {
        f.bytes++;
    }
    return f;
}

static int all_known(const char *utf8, int attack)
{
    while (*utf8 != '\0') {
        const Found f = next_letter(utf8, attack);

        if (f.letter == NULL && *utf8 != ' ') {
            return 0;
        }
        utf8 += f.bytes;
    }
    return 1;
}

int ac_word_known(const char *utf8)
{
    return all_known(utf8, 0);
}

int ac_attack_known(const char *utf8)
{
    return all_known(utf8, 1);
}

/* The room between letters: the shorter the word, the wider. */
static int gap_of(const char *utf8, int attack)
{
    int n = 0;

    for (; *utf8 != '\0'; utf8++) {
        n += ((u8)*utf8 & 0xC0u) != 0x80u;
    }
    return attack ? 3 : n <= 3 ? 4 : n <= 5 ? 3 : 2;
}

static int letter_w(const Found *f)
{
    return f->letter != NULL ? (int)strcspn(f->letter->rows, "|") : SPACE_W;
}

/* The attack command's '!' stands a dot nearer. */
static int nearer(const char *s, int attack)
{
    return attack && *s == '!';
}

static int word_dots(const char *utf8, int attack)
{
    const int gap = gap_of(utf8, attack);
    int w = 0;

    while (*utf8 != '\0') {
        const Found f = next_letter(utf8, attack);

        w += letter_w(&f) + gap - nearer(utf8, attack);
        utf8 += f.bytes;
    }
    return w > 0 ? w - gap : 0;
}

float ac_word_w(const EidosUiCtx *c, const char *utf8, int attack, int thirds)
{
    return (float)word_dots(utf8, attack) * fx_dot(c, thirds);
}

typedef struct Pen {
    EidosUiCtx *c;
    int x, y, px;               /* the first row's corner and a dot, in pixels */
    u32 full, half;
} Pen;

static void pen_dot(const Pen *p, int x, int y, char how)
{
    int i;

    if (how == '.') {
        return;
    }
    for (i = 0; i < p->px; i++) {
        fx_run_px(p->c, p->x + x * p->px, p->x + (x + 1) * p->px, p->y + y * p->px + i, how == '#' ? p->full : p->half, 255);
    }
}

/* The two rows of a mark, one free row over the letter. */
static void draw_mark(const Pen *p, int x, int w, const char *mark)
{
    static const char *const shape[4][2] = {
        { "##.", ".##" }, { ".##", "##." }, { ".##.", "#..#" }, { "+##.#", "#.##+" },
    };
    const char *row[2] = { mark, mark };
    int i, j;

    switch (*mark) {
    case '`': row[0] = shape[0][0]; row[1] = shape[0][1]; break;
    case '/': row[0] = shape[1][0]; row[1] = shape[1][1]; break;
    case '^': row[0] = shape[2][0]; row[1] = shape[2][1]; break;
    case '~': row[0] = shape[3][0]; row[1] = shape[3][1]; break;
    default: break;
    }
    x += (w - (int)strlen(row[0])) / 2;
    for (j = 0; j < 2; j++) {
        for (i = 0; row[j][i] != '\0'; i++) {
            pen_dot(p, x + i, j - 3, row[j][i]);
        }
    }
}

void ac_word(EidosUiCtx *c, float x, float mid, const char *utf8, u32 full, u32 half, int attack, int thirds)
{
    const int gap = gap_of(utf8, attack), sub = fx_sub(c), rows = attack ? 10 : 8;
    Pen p;
    int at = 0;

    p.c = c;
    p.px = fx_px(c, thirds);
    p.x = (int)floorf(x * (float)sub);
    p.y = (int)floorf(mid * (float)sub - (float)(rows / 2 * p.px));
    p.full = full;
    p.half = half;
    while (*utf8 != '\0') {
        const Found f = next_letter(utf8, attack);
        const char *r;
        int i = 0, j = 0, n = 1;

        if (f.letter != NULL) {
            for (r = f.letter->rows; *r != '\0'; r++) {
                n += *r == '|';
            }
            /* what is taller than the others stands on their foot row, but a cedilla hangs under it */
            j = strcmp(f.letter->id, "\xC3\x87") == 0 ? 0 : rows - n;
            for (r = f.letter->rows; *r != '\0'; r++) {
                if (*r == '|') {
                    i = 0;
                    j++;
                    continue;
                }
                pen_dot(&p, at + i, j, *r);
                i++;
            }
            if (f.mark != NULL) {
                draw_mark(&p, at, letter_w(&f), f.mark);
            }
        }
        at += letter_w(&f) + gap - nearer(utf8, attack);
        utf8 += f.bytes;
    }
}

/* ---- lines of text ---- */

u32 ac_on_light(u32 rgb)
{
    const int r = (int)(rgb >> 16 & 255u), g = (int)(rgb >> 8 & 255u), b = (int)(rgb & 255u);
    const int hi = r > g ? (r > b ? r : b) : g > b ? g : b;
    const int lo = r < g ? (r < b ? r : b) : g < b ? g : b;

    if (hi - lo > 0x50) {
        return ac_mix(rgb, 0u, g <= 0x90 ? 0.18f : r > 0xB0 ? 0.64f : 0.52f);
    }
    return hi > 0xE0 ? AC_INK : hi > 0x90 ? 0x484850u : 0x686868u;
}

/* A line of the plain size stands on whole dots, a larger one on pixels. */
static float at(const EidosUiCtx *c, float v, int thirds)
{
    return thirds == 3 ? floorf(v) : ac_floor(c, v);
}

float ac_text(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, int light, int font, int thirds)
{
    x = at(c, x, thirds);
    y = at(c, y, thirds);
    return fx_text(c, x, y, utf8, light ? ac_on_light(rgb) : rgb, light ? 0xB8B8B0 : (s32)AC_BLACK, font, thirds);
}

float ac_ink(EidosUiCtx *c, const AcPaper *p, float x, float y, const char *utf8, int font, int thirds)
{
    x = at(c, x, thirds);
    y = at(c, y, thirds);
    return fx_text(c, x, y, utf8, p->ink, (s32)p->ink_shadow, font, thirds);
}

void ac_title(EidosUiCtx *c, float x, float mid, const char *utf8, u32 rgb, int light)
{
    if (ac_word_known(utf8)) {
        const u32 full = light ? ac_on_light(rgb) : rgb;

        ac_word(c, x, mid, utf8, full, ac_mix(full, 0u, 0.4f), 0, 4);
    } else {
        ac_text(c, x, mid - 7.0f * fx_dot(c, 4), utf8, rgb, light, UI_FONT_LARGE, 4);
    }
}

typedef struct Wrapped {
    EidosUiCtx *c;
    float x, y;
    int step, n, max, light, thirds;
    u32 rgb;
} Wrapped;

static void wrapped_line(void *user, const char *line, int len)
{
    Wrapped *w = (Wrapped *)user;
    char t[256];

    if (w->n < w->max) {
        snprintf(t, sizeof t, "%.*s", len, line);
        ac_text(w->c, w->x, w->y + (float)(w->n * w->step), t, w->rgb, w->light, UI_FONT_LARGE, w->thirds);
    }
    w->n++;
}

int ac_text_wrapped(EidosUiCtx *c, float x, float y, float wide, int step, int max, const char *utf8, u32 rgb, int light, int thirds)
{
    Wrapped w = { c, x, y, step, 0, max, light, thirds, rgb };

    (void)ui_wrap(utf8, (int)(wide / fx_dot(c, thirds)), UI_FONT_LARGE, wrapped_line, &w);
    return w.n < max ? w.n : max;
}

void ac_join_lines(char *dst, int n, const char *src)
{
    int i;

    for (i = 0; i < n - 1 && src[i] != '\0'; i++) {
        const int blank = src[i + 1] == '\n' || (i > 0 && src[i - 1] == '\n');

        dst[i] = src[i] == '\n' && !blank ? ' ' : src[i];
    }
    dst[i] = '\0';
}

int ac_text_drop(const char *utf8)
{
    int accent = 0, tail = 0;
    const u8 *p;

    for (p = (const u8 *)utf8; *p != 0; p++) {
        if (*p == 0xC3u) {
            accent |= p[1] >= 0x80u && p[1] <= 0x9Du;
            tail |= p[1] == 0xA7u || p[1] == 0x87u;
        }
        tail |= strchr("gjpqyQ,;", *p) != NULL;
    }
    return accent && !tail;
}
