/*
 * games/bw2/themes/achroma/note.c -- what the player just got: a card that
 * stands on the strip with the game's words.  For the large moment the
 * picture is cut open first and the thing stands in the light.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define CARD_H 50.0f
#define COMES 8                 /* frames */
#define GOES 5
#define TOP 20.0f
#define LIGHT_FROM 180.0f       /* the light's two edges on the foot row, at 640 dots */
#define LIGHT_WIDE 200.0f
#define LIGHT_STAYS 70

static float slowing(u32 t, int n)
{
    const float left = t < (u32)n ? 1.0f - (float)t / (float)n : 0.0f;

    return 1.0f - left * left;
}

static void lean_box(EidosUiCtx *c, float x, float w, float y, float h, u32 top, u32 low, int alpha, int mesh)
{
    const float d = h * AC_LEAN;
    const FxPoint p[4] = { { x + d, y }, { x + w + d, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, top, low, alpha, mesh);
}

/* The picture as large as `room` has place for, in whole thirds of a dot. */
static void icon(EidosUiCtx *c, const UiImage *im, float x, float y, float room, int most)
{
    const int side = im->w > im->h ? im->w : im->h;
    int thirds = side > 0 ? (int)(room * 3.0f) / side : 3;

    thirds = thirds < 2 ? 2 : thirds > most ? most : thirds;
    fx_image(c, floorf((x - (float)(im->w * thirds) / 6.0f) * 3.0f + 0.5f) / 3.0f, floorf((y - (float)(im->h * thirds) / 6.0f) * 3.0f + 0.5f) / 3.0f,
             im, thirds, 255, 0, 0);
}

static void draw_card(EidosUiCtx *c, const UiFieldNote *m, float out)
{
    const float y = (float)m->foot - CARD_H, d = CARD_H * AC_LEAN, end = (float)(m->in.w - m->in.safe_r - 14);
    const u32 own = m->kind == UI_GOT_MEDAL ? 0xF0B030u : 0xF8C840u;
    const float most = (float)(m->in.w - m->in.safe_l - m->in.safe_r) - 150.0f;
    const int thirds = ac_size_for(c, m->name, most, 6);
    char t[48], count[16] = "";
    float w, x;

    if (m->count > 1) {
        snprintf(count, sizeof count, "x %d", m->count);
    }
    snprintf(t, sizeof t, "%s", m->sort);
    w = fmaxf(fx_text_w(c, m->name, UI_FONT_LARGE, thirds) + (count[0] != '\0' ? 12.0f + fx_text_w(c, count, UI_FONT_LARGE, 4) : 0.0f),
              fx_text_w(c, t, UI_FONT_LARGE, 3) + 10.0f) + 96.0f;
    x = end - w - d + out * (w + 60.0f);
    lean_box(c, x + 4.0f, w, y + 3.0f, CARD_H - 3.0f, 0x101018u, 0x101018u, 89, 0);
    lean_box(c, x, w, y, CARD_H, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x + 1.4f, w - 2.6f, y + 1.4f, CARD_H - 1.4f, 0xFCFCF8u, 0xE8E8E0u, 255, 1);
    lean_box(c, x + 1.4f, 56.8f, y + 1.4f, CARD_H - 1.4f, 0x404040u, 0x242424u, 255, 0);
    lean_box(c, x + 58.0f, 4.0f, y, CARD_H, own, ac_mix(own, 0u, 0.25f), 255, 0);
    if (m->icon != NULL) {
        icon(c, m->icon, x + 40.0f, y + 26.0f, 48.0f, 6);
    }
    ac_ink(c, &ac_paper, x + d + 68.0f, y + (thirds == 6 ? 5.0f : 9.0f), m->name, UI_FONT_LARGE, thirds);
    if (count[0] != '\0') {
        ac_ink(c, &ac_paper, x + d + 80.0f + fx_text_w(c, m->name, UI_FONT_LARGE, thirds), y + 9.0f, count, UI_FONT_LARGE, 4);
    }
    ac_ink_in(c, x + d + 62.0f, y + 31.0f, t, 0x606058u, 3);
}

/* The field is dark, one leaning field of light in it; `open` 0 to 1. */
static void draw_light(EidosUiCtx *c, const UiFieldNote *m, float open)
{
    const float h = (float)m->foot - TOP, wide = LIGHT_WIDE * open, x = LIGHT_FROM + (float)(m->in.w - 640) / 2.0f + (LIGHT_WIDE - wide) / 2.0f;
    const float my = TOP + h * 0.455f, mid = x + wide / 2.0f + ((float)m->foot - my) * AC_LEAN;
    static const struct { float from, wide; u32 top, low; } ray[3] = {
        { 26.0f, 16.0f, 0xFFFFFFu, 0xF4F4F0u }, { 60.0f, 5.0f, 0xFFFFFFu, 0xF4F4F0u }, { 150.0f, 9.0f, 0xD8D8D0u, 0xD0D0C8u },
    };
    int i;

    ui_fill(c, 0, 0, m->in.w, m->foot, UI_RAW(0x000000u), (int)(110.0f * open));
    lean_box(c, x + 10.0f, wide + 4.0f, TOP, h, 0x101018u, 0x101018u, 89, 0);
    lean_box(c, x - 9.0f, wide + 18.0f, TOP, h, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x - 7.0f, wide + 14.0f, TOP, h, AC_WHITE, AC_WHITE, 255, 0);
    lean_box(c, x - 3.5f, wide + 7.0f, TOP, h, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x - 2.0f, wide + 4.0f, TOP, h, 0xFCFCF8u, 0xE4E4DCu, 255, 0);
    if (open >= 1.0f) {
        for (i = 0; i < 3; i++) {
            lean_box(c, x + ray[i].from, ray[i].wide, TOP, h, ray[i].top, ray[i].low, 255, 0);
        }
        lean_box(c, mid - 49.0f, 96.0f, my + 71.0f, 6.0f, 0, 0, 71, 0);
        if (m->icon != NULL) {
            icon(c, m->icon, mid, my, 122.0f, 15);
        }
    }
}

void ac_field_note(EidosUiCtx *c, UiFieldNote *m)
{
    const int going = m->in.closing != UI_NEVER;
    u32 age = m->in.age;

    m->busy = 0;
    if (going && m->in.closing >= GOES) {
        return;
    }
    if (m->large && !going) {
        const u32 stays = LIGHT_STAYS + COMES;

        if (age < stays + COMES) {
            m->busy = 1;
            draw_light(c, m, age < stays ? slowing(age + 1, COMES) : 1.0f - slowing(age - stays + 1, COMES));
            return;
        }
        age -= stays + COMES;
    }
    m->busy = going || age < COMES;
    draw_card(c, m, going ? (float)(m->in.closing + 1) / (float)GOES : 1.0f - slowing(age, COMES));
}
