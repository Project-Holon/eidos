/*
 * games/bw2/themes/achroma/start.c -- the title's PRESS START: paper and
 * black side by side, cut along the theme's lean with the orange line of its
 * bars between them.  Pressed, the paper lights up and the two part, the
 * paper to the left and the black to the right, from where the menu's card
 * and rows come.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

#define PAD   11.5f             /* from an end to the letters */
#define CUT_W 3.0f              /* the line between the two */
#define WIDE  112.0f            /* words longer than this take the smaller letters */

typedef struct Start {
    EidosUiCtx *c;
    float mid, half;            /* the button's middle row, half its height */
} Start;

/* What lies between two leaning edges that are at x0 and x1 on the middle row, `in` dots smaller all round. */
static void side(const Start *s, float x0, float x1, float in, u32 top, u32 low, int alpha)
{
    const float h = s->half - in, d = h * AC_LEAN, w = in / AC_ACROSS;
    const FxPoint q[4] = {
        { x0 + w + d, s->mid - h }, { x1 - w + d, s->mid - h }, { x1 - w - d, s->mid + h }, { x0 + w - d, s->mid + h },
    };

    fx_poly(s->c, q, 4, top, low, alpha, FX_SOFT);
}

/* One of the two, with its shadow, its black edge and the thin line inside it. */
static void draw_side(const Start *s, float x0, float x1, int paper, int lit, u32 light)
{
    const Start under = { s->c, s->mid + 2.0f, s->half };

    side(&under, x0 + 2.0f, x1 + 2.0f, -1.0f, 0x101018u, 0x101018u, 89);
    side(s, x0, x1, -1.4f, AC_BLACK, AC_BLACK, 255);
    if (lit) {
        side(s, x0, x1, 0.0f, AC_CAP_TOP(light), light, 255);
    } else if (paper) {
        side(s, x0, x1, 0.0f, 0xFCFCF8u, 0xE8E8E0u, 255);
    } else {
        side(s, x0, x1, 0.0f, 0x8C8C8Cu, 0x8C8C8Cu, 255);
        side(s, x0, x1, 1.0f, 0x404040u, 0x282828u, 255);
    }
}

/* The words in two: the last one is the key's name.  One word alone stands on the second half. */
static void in_two(const char *words, char first[64], const char **last)
{
    const char *cut = strrchr(words, ' ');

    snprintf(first, 64, "%.*s", cut != NULL ? (int)(cut - words) : 0, words);
    *last = cut != NULL ? cut + 1 : words;
}

void ac_title_start(EidosUiCtx *c, const UiTitleStart *m)
{
    const int white2 = m->in.look == AC_LOOK_WHITE2;
    const int thirds = fx_text_w(c, m->words, UI_FONT_LARGE, 4) > WIDE ? 3 : 4;
    const float go = m->leave * m->leave, up = thirds == 4 ? 9.5f : 7.4f;
    const Start s = { c, m->y + m->h / 2.0f, m->h / 2.0f - 1.5f };
    const u32 line = white2 ? 0xE82020u : AC_ORANGE;
    const char *word[2];
    char first[64];
    float w[2], x, cut, end;
    int k;

    in_two(m->words, first, &word[1]);
    word[0] = first;
    for (k = 0; k < 2; k++) {
        w[k] = word[k][0] != '\0' ? fx_text_w(c, word[k], UI_FONT_LARGE, thirds) + 2.0f * PAD : 0.0f;
    }
    x = floorf(((float)m->in.w - w[0] - w[1]) / 2.0f);
    cut = x + w[0];
    end = cut + w[1];
    for (k = 1; k >= 0; k--) {
        const int paper = white2 ? k == 1 : k == 0, lit = m->lit && paper;
        const float off = k == 0 ? -go * (end + 24.0f) : go * ((float)m->in.w - x + 24.0f);
        const float x0 = (k == 0 ? x : cut) + off, x1 = (k == 0 ? cut : end) + off;

        if (w[k] <= 0.0f) {
            continue;
        }
        draw_side(&s, x0, x1, paper, lit, line);
        if (k == 0) {
            side(&s, x1 - CUT_W / 2.0f, x1 + CUT_W / 2.0f, 0.0f, m->lit ? AC_WHITE : line, m->lit ? AC_WHITE : line, 255);
        }
        if (paper && !lit) {
            ac_ink(c, &ac_paper, x0 + PAD, s.mid - up, word[k], UI_FONT_LARGE, thirds);
        } else {
            fx_text(c, x0 + PAD, s.mid - up, word[k], AC_WHITE, AC_BLACK, UI_FONT_LARGE, thirds);
        }
    }
}
