/*
 * games/bw2/themes/achroma/diploma.c -- the diploma of a full Pokedex: a sheet
 * of paper on the Pokedex's red.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_W 560.0f
#define PAPER_H 284.0f
#define SHOWN 16

static void rect(EidosUiCtx *c, float x, float y, float w, float h, u32 top, u32 low, int alpha)
{
    const FxPoint p[4] = { { x, y }, { x + w, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, top, low, alpha, 0);
}

static void frame(EidosUiCtx *c, float x, float y, float w, float h, u32 rgb)
{
    rect(c, x, y, w, 1.0f, rgb, rgb, 255);
    rect(c, x, y + h - 1.0f, w, 1.0f, rgb, rgb, 255);
    rect(c, x, y, 1.0f, h, rgb, rgb, 255);
    rect(c, x + w - 1.0f, y, 1.0f, h, rgb, rgb, 255);
}

static void middle(EidosUiCtx *c, float mid, float y, const char *t, u32 rgb, float room, int thirds)
{
    thirds = ac_size_for(c, t, room, thirds);
    ac_ink_in(c, mid - fx_text_w(c, t, UI_FONT_LARGE, thirds) / 2.0f, y, t, rgb, thirds);
}

/* The words in the middle, at most two lines. */
static void certifies(EidosUiCtx *c, float mid, float y, const char *words, float room)
{
    char t[256];
    const char *line = t;

    strncpy(t, words, sizeof t - 1);
    t[sizeof t - 1] = '\0';
    while (line != NULL) {
        char *next = strchr(line, '\n');

        if (next != NULL) {
            *next++ = '\0';
        }
        middle(c, mid, y, line, AC_INK, room, 4);
        y += 21.0f;
        line = next;
    }
}

void ac_diploma(EidosUiCtx *c, UiDiplomaPage *m)
{
    static const u16 shown[2][SHOWN] = {
        { 494, 495, 498, 501, 509, 570, 571, 587, 609, 612, 637, 638, 643, 644, 645, 646 },
        { 1, 4, 7, 25, 150, 151, 249, 250, 384, 483, 484, 487, 493, 494, 643, 644 },
    };
    const int national = m->kind == UI_DIPLOMA_NATIONAL;
    const u32 rgb = national ? 0xB88020u : 0xB82010u;
    const float w = fminf(PAPER_W, (float)(m->in.w - m->in.safe_l - m->in.safe_r) - 32.0f), mid = (float)(m->in.w + m->in.safe_l - m->in.safe_r) / 2.0f;
    const float x = floorf(mid - w / 2.0f), y = 32.0f + floorf((float)(m->in.h - 360) / 2.0f), step = 66.0f * w / PAPER_W;
    UiPageTop bar = m->top;
    int i;

    ac_box(c, 0, 0, m->in.w, m->in.h, 0xB82010u);
    for (i = 0; i < m->in.w; i += 8) {
        ac_box(c, i, 0, 1, m->in.h, 0x801808u);
    }
    for (i = 0; i < m->in.h; i += 8) {
        ac_box(c, 0, i, m->in.w, 1, 0x801808u);
    }
    {
        const FxPoint shade[4] = { { x + 6.0f, y + 8.0f }, { x + w + 6.0f, y + 8.0f }, { x + w - 6.0f, y + PAPER_H + 6.0f }, { x - 6.0f, y + PAPER_H + 6.0f } };

        ac_shape(c, shade, 4, 0, 0, 89, 0);
    }
    rect(c, x, y, w, PAPER_H, 0xF8F8F8u, 0xE8E0C8u, 255);
    frame(c, x + 6.0f, y + 6.0f, w - 12.0f, PAPER_H - 12.0f, rgb);
    frame(c, x + 10.0f, y + 10.0f, w - 20.0f, PAPER_H - 20.0f, rgb);
    middle(c, mid, y + 22.0f, m->top.title, rgb, w - 60.0f, 9);
    middle(c, mid, y + 68.0f, m->name, AC_INK, w - 60.0f, 6);
    certifies(c, mid, y + 104.0f, m->what, w - 40.0f);
    for (i = 0; i < SHOWN; i++) {
        const UiImage *im = ui_mon_icon(shown[national][i], 0, 0, 0);

        if (im != NULL) {
            fx_image(c, floorf(x + 24.0f * w / PAPER_W + (float)(i % 8) * step), y + 150.0f + (float)(i / 8) * 46.0f, im, 4, 255, 0, 0);
        }
    }
    {
        const char *const by = "GAME FREAK";

        ac_ink_in(c, x + w - 36.0f - fx_text_w(c, by, UI_FONT_LARGE, 4), y + 256.0f, by, rgb, 4);
    }
    bar.right = national ? ui_tr("NATIONAL") : ui_tr("UNOVA");
    ac_page_all(&m->in, &m->panel);
    ac_page_top(c, &m->in, &bar, AC_RED, AC_RED);
    ac_hints(c, &m->in, &m->hints, AC_RED, m->in.look == AC_LOOK_WHITE2);
}
