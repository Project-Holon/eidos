/*
 * games/bw2/themes/achroma/bars.c -- the bar along the top, the time that
 * hangs from it, and the bar of key hints along the foot.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "padglyph.h"
#include "ui_lang.h"

#define SHADOW 0x101018u
#define TAG_TOP 5               /* the paper at the foot bar's right end rises over it */

/* A picture of a controller, 15 x 8. */
static void draw_controller(EidosUiCtx *c, int x, int y, u32 rgb)
{
    ac_box(c, x + 1, y, 13, 1, rgb);
    ac_box(c, x + 1, y + 7, 13, 1, rgb);
    ac_box(c, x, y + 1, 1, 6, rgb);
    ac_box(c, x + 14, y + 1, 1, 6, rgb);
    ac_box(c, x + 2, y + 3, 5, 1, rgb);
    ac_box(c, x + 4, y + 2, 1, 3, rgb);
    ac_box(c, x + 9, y + 4, 2, 2, rgb);
    ac_box(c, x + 11, y + 2, 2, 2, rgb);
}

/* The spot of a strip whose foot row begins at x. */
static UiSpot strip_spot(float x, float w, int y, int h)
{
    UiSpot s;

    s.r.x = (int)(x + (float)h * AC_LEAN);
    s.r.y = y;
    s.r.w = (int)w;
    s.r.h = h;
    s.lean_l = s.lean_r = AC_LEAN;
    return s;
}

/* ---- key caps ---- */

static const UiSpot k_nowhere;

static int is_arrows(const char *key)
{
    return strcmp(key, "Arrows") == 0 ? 1 : strcmp(key, "Up Down") == 0 ? 2 : strcmp(key, "Left Right") == 0 ? 3 : 0;
}

static void draw_arrows(EidosUiCtx *c, int x, int y, int how, u32 rgb)
{
    int i;

    if (how == 1) {
        ac_box(c, x + 5, y + 2, 2, 8, rgb);
        ac_box(c, x + 2, y + 5, 8, 2, rgb);
        return;
    }
    for (i = 0; i < 3; i++) {
        if (how == 2) {
            ac_box(c, x + 5 - i, y + 2 + i, 2 + 2 * i, 1, rgb);
            ac_box(c, x + 5 - i, y + 9 - i, 2 + 2 * i, 1, rgb);
        } else {
            ac_box(c, x + 2 + i, y + 5 - i, 1, 2 + 2 * i, rgb);
            ac_box(c, x + 9 - i, y + 5 - i, 1, 2 + 2 * i, rgb);
        }
    }
}

int ac_key(EidosUiCtx *c, int x, int y, const char *key, int light, int narrow)
{
    const char *label = ui_key_label(key);
    const int arrows = is_arrows(key);
    int w;

    if (strcmp(key, "L R") == 0) {
        w = ac_key(c, x, y, "L", light, narrow) + 3;
        return w + ac_key(c, x + w, y, "R", light, narrow);
    }
    if (label[0] == UI_PAD_TOKEN) {
        const int control = label[1] - 'A', family = ui_pad_family();

        if (c != NULL) {
            ui_pad_glyph(c, x, y, family, control);
        }
        return ui_pad_glyph_w(family, control);
    }
    w = arrows != 0 ? 12 : ui_text_w(label, UI_FONT_LARGE) + (narrow ? 6 : 7);
    w = w < 12 ? 12 : w;
    if (c != NULL) {
        const int plain = light && narrow;      /* no darker foot row on the light bar */
        const u32 face = light ? 0x303030u : 0xF0F0F0u, sign = light ? AC_WHITE : AC_INK;

        ac_box(c, x + 1, y, w - 2, 12, face);
        ac_box(c, x, y + 1, w, 10, face);
        ac_box(c, x + 1, y + 11, w - 2, 1, plain ? face : light ? AC_BLACK : 0xA0A0A0u);
        if (arrows != 0) {
            draw_arrows(c, x, y, arrows, sign);
        } else {
            const int tx = x + (w - ui_text_w(label, UI_FONT_LARGE) + (narrow ? 2 : 1)) / 2;

            fx_text(c, (float)tx, (float)(y - 1), label, sign, -1, UI_FONT_LARGE, 3);
        }
    }
    return w;
}

/* ---- the top bar ---- */

static void top_ground(EidosUiCtx *c, int height, int light)
{
    static const u32 dark[3][2] = { { 0x282828u, 0x383838u }, { 0x202020u, 0x2C2C2Cu }, { 0x181818u, 0x222222u } };
    static const u32 pale[3][2] = { { 0xF0F0E8u, 0xE0E0D8u }, { 0xE4E4DCu, 0xD8D8D0u }, { 0xDCDCD4u, 0xD0D0C8u } };
    const int sub = fx_sub(c);
    int x0, y0, x1, y1, y, turn[2] = { 0, 0 };

    if (!fx_bounds_px(c, &x0, &y0, &x1, &y1)) {
        return;
    }
    for (y = y0; y < y1 && y < (height + 3) * sub; y++) {
        const float in = (float)height - ((float)y + 0.5f) / (float)sub;
        const int row = y / sub;

        if (in < 0.0f) {
            fx_run_px(c, x0, x1, y, SHADOW, 77);
        } else if (in <= 5.5f) {
            fx_run_px(c, x0, x1, y, in < 1.0f ? AC_BLACK : in < 3.4f ? AC_WHITE : in < 4.5f ? AC_BLACK : 0x707070u, 255);
        } else {
            /* (dark near a sheet's edge: the bar begins some way in already) */
            turn[1] = (int)ceilf(389.0f - (float)row * AC_LEAN - 0.11f) * sub;
            if (ac_fine(c)) {
                turn[1] = (int)ceilf(389.5f * (float)sub - ((float)y + 0.5f) * AC_LEAN);
            }
            ac_mesh_row(c, x0, x1, y, row % 3 == 0, turn, light ? pale : dark);
        }
    }
}

/* One layer of the paper the time stands on: `in` dots inside its outline, its lower right corner turned back. */
static void clock_layer(EidosUiCtx *c, float mid, float hang, float in, u32 rgb)
{
    const float h = hang - in, a = mid - 36.0f + in * 1.06f, b = mid + 36.0f - in * 1.06f;
    const FxPoint p[5] = {
        { a + 27.0f * AC_LEAN, -2.0f },
        { b + 27.0f * AC_LEAN, -2.0f },
        { b + (34.0f - h) * AC_LEAN, h - 7.0f },
        { b - 7.0f + (27.0f - h) * AC_LEAN, h },
        { a + (27.0f - h) * AC_LEAN, h },
    };

    ac_shape(c, p, 5, rgb, rgb, 255, 0);
}

static void draw_clock(EidosUiCtx *c, float mid, int large, int light, u32 rgb, const char *clock, int colon)
{
    const char *second = strchr(clock, ':');
    const float left = mid + 2.0f - fx_text_w(c, clock, UI_FONT_LARGE, 4) / 2.0f;
    const u32 ink = light ? AC_WHITE : AC_INK;
    const s32 shadow = light ? 0x080808 : 0xB8B8B0;
    const float more = large ? 4.0f : 0.0f, down = large ? 3.0f : 0.0f;
    const FxPoint shade[4] = {
        { mid - 32.0f, 22.0f + more },
        { mid + 43.0f, 22.0f + more },
        { mid + 34.0f, 31.0f + more },
        { mid - 34.0f, 31.0f + more },
    };

    ac_shape(c, shade, 4, SHADOW, SHADOW, 77, 0);
    clock_layer(c, mid, 28.0f + more, 0.0f, AC_BLACK);
    clock_layer(c, mid, 28.0f + more, 1.0f, rgb);
    clock_layer(c, mid, 28.0f + more, 3.5f, AC_BLACK);
    clock_layer(c, mid, 28.0f + more, 4.5f, 0xA0A0A0u);
    clock_layer(c, mid, 28.0f + more, 5.5f, light ? 0x282828u : 0xE8E8E0u);
    if (colon || second == NULL) {
        fx_text(c, left, down, clock, ink, shadow, UI_FONT_LARGE, 4);
    } else {
        char hour[8];

        /* the colon blinks: its place stays free */
        snprintf(hour, sizeof hour, "%.*s", (int)(second + 1 - clock), clock);
        fx_text(c, left + fx_text_w(c, hour, UI_FONT_LARGE, 4), down, second + 1, ink, shadow, UI_FONT_LARGE, 4);
        hour[strlen(hour) - 1] = '\0';
        fx_text(c, left, down, hour, ink, shadow, UI_FONT_LARGE, 4);
    }
}

static int button_w(const UiFieldBarButton *b)
{
    const int key = b->key[0] != '\0' ? ac_key(NULL, 0, 0, b->key, 0, 1) : 0;

    return ui_text_w(b->label, UI_FONT_LARGE) + 18 + (key > 0 ? key + 5 : 0);
}

static void bar_button(EidosUiCtx *c, UiFieldBarButton *b, float x, int large, int light, u32 rgb)
{
    const int w = button_w(b), more = large ? 2 : 0, tw = ui_text_w(b->label, UI_FONT_LARGE);
    const u32 words = b->off ? 0x808080u : AC_WHITE;
    u32 face = light ? AC_WHITE : 0x383838u;

    if (b->lit && !b->off) {
        face = ac_mix(face, light ? 0u : 0xFFFFFFu, 0.15f);
    }
    ac_small_card(c, x, (float)w, -1.0f, (float)(17 + 2 * more), b->off ? 0x606060u : rgb, face);
    ac_text(c, x + 12.0f, (float)more, b->label, words, light, UI_FONT_LARGE, 3);
    if (b->key[0] != '\0') {
        ac_key(c, (int)x + 16 + tw, 1 + more, b->key, light, 1);
    }
    b->spot = strip_spot(x, (float)w, 0, AC_BAR_H(large));
}

static void draw_battery(EidosUiCtx *c, int x, int y, int cells, int light)
{
    const u32 line = light ? AC_INK : AC_WHITE;
    int i;

    ac_box(c, x, y, 17, 9, line);
    ac_box(c, x + 1, y + 1, 15, 7, AC_BLACK);
    ac_box(c, x + 17, y + 3, 2, 3, line);
    for (i = 0; i < cells && i < 3; i++) {
        ac_box(c, x + 2 + i * 5, y + 2, 3, 5, 0x40E870u);
    }
}

/* The lamps and the battery from the right end; returns the column they begin at. */
static int draw_lamps(EidosUiCtx *c, const UiFieldBar *m, int right, int down, int light)
{
    int x = right - 28, i;

    draw_battery(c, right - 24, 3 + down, m->battery, light);
    for (i = UI_BAR_LAMPS - 1; i >= 0; i--) {
        const int on = m->lamp[i].on;

        if (m->lamp[i].name == NULL || m->lamp[i].name[0] == '\0') {
            continue;
        }
        x -= ui_text_w(m->lamp[i].name, UI_FONT_SMALL);
        fx_text(c, (float)x, (float)(3 + down), m->lamp[i].name, light ? ac_on_light(on ? AC_WHITE : 0x808080u) : on ? AC_WHITE : 0x808080u,
                -1, UI_FONT_SMALL, 3);
        x -= 7;
        ac_box(c, x, 6 + down, 4, 4, on ? 0x40F0F8u : 0x585858u);
        x -= 7;
    }
    return x;
}

/* The place's name between x and `end`; while it changes, the old one goes and the new one comes. */
static void draw_place(EidosUiCtx *c, const UiFieldBar *m, int x, int end, int down, int light)
{
    const int first = m->place_mix < 128;
    const char *s = first && m->place_before[0] != '\0' ? m->place_before : m->place;
    const int shown = first && m->place_before[0] != '\0' ? 256 - 2 * m->place_mix : first ? 256 : 2 * m->place_mix - 256;
    const int font = ui_text_w(s, UI_FONT_LARGE) > end - x ? UI_FONT_SMALL : UI_FONT_LARGE;
    const u32 ink = light ? AC_INK : AC_WHITE, ground = light ? 0xF0F0E8u : 0x282828u;

    fx_text(c, (float)x, (float)(down + (font == UI_FONT_LARGE ? ac_text_drop(s) : 3)), s, ac_mix(ground, ink, (float)shown / 256.0f),
            shown < 256 ? -1 : light ? 0xB8B8B0 : (s32)AC_BLACK, font, 3);
}

/* `x`: where the strip's foot corner of the coloured end is. */
static void bar_end(EidosUiCtx *c, float x, int large, u32 top, u32 low)
{
    const float foot = large ? 19.0f : 15.0f;
    const FxPoint p[4] = { { -2.0f, 0.0f }, { x + 15.0f * AC_LEAN, 0.0f }, { x + (15.0f - foot) * AC_LEAN, foot }, { -2.0f, foot } };

    ac_shape(c, p, 4, top, low, 255, 0);
}

void ac_field_bar(EidosUiCtx *c, UiFieldBar *m)
{
    static const u32 rgb[UI_BAR_BUTTONS] = { 0x30C860u, 0xF8C028u, 0x28A0F8u, 0xD048F0u };
    const int large = m->in.large_bars != 0, light = m->in.look == AC_LOOK_WHITE2, down = large ? 2 : 0;
    const int height = AC_BAR_H(large), left = m->in.safe_l;
    const int up = -(height + 9) * m->away / 256;           /* (the time hangs 9 under the bar) */
    const float mid = (float)m->in.w / 2.0f;
    EidosUiRect saved;
    float x = mid - 40.0f;
    int i, lamps, busy;

    m->height = height;
    m->stays = 1;
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        m->button[i].spot = k_nowhere;
    }
    if (m->away >= 256) {
        return;
    }
    ui_push(c, 0, up, &saved);
    top_ground(c, height, light);
    draw_clock(c, mid, large, light, AC_WHITE, m->clock, m->colon);
    bar_end(c, (float)(left + 5), large, AC_WHITE, 0xC8C8C8u);
    for (i = UI_BAR_ITEM; !m->bare && i >= UI_BAR_GEAR; i--) {
        if (m->button[i].shown) {
            x -= (float)button_w(&m->button[i]);
            bar_button(c, &m->button[i], x, large, light, rgb[i]);
            x -= 3.0f;
        }
    }
    busy = (int)x;
    x = mid + 44.0f;
    for (i = UI_BAR_MENU; !m->bare && i < UI_BAR_BUTTONS; i++) {
        if (m->button[i].shown) {
            bar_button(c, &m->button[i], x, large, light, rgb[i]);
            x += (float)(button_w(&m->button[i]) + 3);
        }
    }
    draw_place(c, m, left + 15, busy, down, light);
    lamps = draw_lamps(c, m, m->in.w - m->in.safe_r, down, light);
    if (m->in.fps != UI_NO_VALUE) {
        char t[16];

        snprintf(t, sizeof t, "%d FPS", m->in.fps);
        UI_FPS_SEEN();
        ac_text(c, (float)(lamps - 8 - ui_text_w(t, UI_FONT_LARGE)), (float)(1 + down), t, 0xB0B8C0u, light, UI_FONT_LARGE, 3);
    }
    ui_pop(c, 0, up, &saved);
}

/* ---- a page's top bar ---- */

/* In capitals: the title's wide letters have no others, and some cartridges write a page's name in small ones. */
static void capitals(char *out, size_t n, const char *s)
{
    size_t i;

    for (i = 0; s[i] != '\0' && i + 1u < n; i++) {
        const u8 b = (u8)s[i], before = i > 0u ? (u8)s[i - 1u] : 0u;

        /* (the accented ones follow C3: 20 apart too, but for the divided-by sign) */
        out[i] = (char)((b >= 'a' && b <= 'z') || (before == 0xC3u && b >= 0xA0u && b <= 0xBEu && b != 0xB7u) ? b - 0x20u : b);
    }
    out[i] = '\0';
}

void ac_page_top(EidosUiCtx *c, const UiPageIn *in, const UiPageTop *t, u32 rgb, u32 word)
{
    char title[96];
    UiPageTop top = *t;

    if (t->title != NULL) {
        capitals(title, sizeof title, t->title);
        top.title = title;
    }
    ac_page_top_as(c, in, &top, rgb, word);
}

void ac_page_top_as(EidosUiCtx *c, const UiPageIn *in, const UiPageTop *t, u32 rgb, u32 word)
{
    const int large = in->large_bars != 0, light = in->look == AC_LOOK_WHITE2, down = large ? 2 : 0;
    const int right = in->w - in->safe_r - 8, w = ui_text_w(t->right, UI_FONT_LARGE);

    top_ground(c, AC_BAR_H(large), light);
    draw_clock(c, (float)in->w / 2.0f, large, light, rgb, t->clock, t->colon);
    bar_end(c, (float)(in->safe_l + 9), large, AC_CAP_TOP(rgb), AC_CAP_LOW(rgb));
    ac_title(c, (float)(in->safe_l + 20), 8.67f + (float)down, t->title, word, light);
    ac_text(c, (float)(right - w), (float)(ac_text_drop(t->right) + down), t->right, AC_WHITE, light, UI_FONT_LARGE, 3);
    if (in->fps != UI_NO_VALUE) {
        char s[16];

        snprintf(s, sizeof s, "%d FPS", in->fps);
        UI_FPS_SEEN();
        ac_text(c, (float)(right - (w > 0 ? w + 16 : 0) - ui_text_w(s, UI_FONT_LARGE)), (float)(1 + down), s, 0xB0B8C0u, light,
                UI_FONT_LARGE, 3);
    }
}

/* ---- the key hints ---- */

static void foot_ground(EidosUiCtx *c, int top, int foot, int light)
{
    static const u32 dark[3][2] = { { 0x2A2A2Au, 0x383838u }, { 0x242424u, 0x303030u }, { 0x1E1E1Eu, 0x282828u } };
    static const u32 pale[3][2] = { { 0xF0F0E8u, 0xE0E0D8u }, { 0xE6E6DEu, 0xD8D8D0u }, { 0xDCDCD4u, 0xD0D0C8u } };
    static const u32 lines[2][4] = { { AC_BLACK, AC_WHITE, AC_BLACK, 0x707070u }, { AC_BLACK, 0xFFFFFFu, 0x808080u, 0xE8E8E0u } };
    const int sub = fx_sub(c);
    int x0, y0, x1, y1, y, turn[2];

    if (!fx_bounds_px(c, &x0, &y0, &x1, &y1)) {
        return;
    }
    for (y = (top - 2) * sub < y0 ? y0 : (top - 2) * sub; y < y1; y++) {
        const float in = ((float)y + 0.5f) / (float)sub - (float)top;

        if (in < 0.0f) {
            fx_run_px(c, x0, x1, y, SHADOW, 77);
        } else if (in < 5.5f) {
            fx_run_px(c, x0, x1, y, lines[light][in < 1.0f ? 0 : in < 3.4f ? 1 : in < 4.5f ? 2 : 3], 255);
        } else {
            const float lean = ((float)(foot * sub) - (float)y) * AC_LEAN;

            turn[0] = (int)ceilf(210.0f * (float)sub + lean - 0.001f);
            turn[1] = (int)ceilf(430.0f * (float)sub + lean - 0.001f);
            /* (the mesh is counted from the foot: it is the same in every window) */
            ac_mesh_row(c, x0, x1, y, (foot - y / sub) % 3 == 0, turn, light ? pale : dark);
        }
    }
}

/* The coloured strokes at the bar's two ends. */
static void foot_ends(EidosUiCtx *c, const UiPageIn *in, int top, u32 rgb)
{
    const float a = (float)(top + 4), foot = (float)in->h, lean = (foot - a) * AC_LEAN;
    const float l = (float)in->safe_l, r = (float)(in->w - in->safe_r);
    const u32 up = AC_CAP_TOP(rgb), low = AC_CAP_LOW(rgb);
    const FxPoint edge[4] = { { -2.0f, a }, { l + 11.0f + lean, a }, { l + 11.0f, foot }, { -2.0f, foot } };
    const FxPoint end[4] = { { -2.0f, a }, { l + 9.0f + lean, a }, { l + 9.0f, foot }, { -2.0f, foot } };
    const FxPoint thin[4] = { { r - 16.0f + lean, a }, { r - 12.0f + lean, a }, { r - 12.0f, foot }, { r - 16.0f, foot } };
    const FxPoint wide[4] = { { r - 9.0f + lean, a }, { (float)in->w + 2.0f + lean, a }, { (float)in->w + 2.0f, foot }, { r - 9.0f, foot } };

    ac_shape(c, edge, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, end, 4, up, low, 255, 0);
    ac_shape(c, thin, 4, up, low, 255, 0);
    ac_shape(c, wide, 4, up, low, 255, 0);
}

/* The piece of paper at the right end, its upper left corner cut.  Returns the column it begins at. */
static float foot_tag(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, int top, u32 rgb, int light)
{
    static const float inset[5] = { 0.0f, 1.0f, 3.4f, 4.4f, 5.4f };
    const u32 col[5] = { AC_BLACK, rgb, AC_BLACK, 0xA0A0A0u, light ? 0x282828u : 0xE8E8E0u };
    const float b = (float)(in->w - in->safe_r - 24), a = b - (float)ui_text_w(h->right, UI_FONT_LARGE) - 26.0f, foot = (float)in->h;
    int i;

    for (i = 0; i < 5; i++) {
        const float y = (float)(top - TAG_TOP) + inset[i], z = inset[i] * 0.7f, tall = foot - y;
        const FxPoint p[5] = {
            { a + z + 7.0f + tall * AC_LEAN, y },
            { b - z + tall * AC_LEAN, y },
            { b - z, foot },
            { a + z, foot },
            { a + z + (tall - 7.0f) * AC_LEAN, y + 7.0f },
        };

        ac_shape(c, p, 5, col[i], col[i], 255, 0);
    }
    fx_text(c, (float)(int)(a + 15.0f + 6.0f * AC_LEAN), (float)(top + 4 + (in->large_bars ? 5 : 0)), h->right, light ? AC_WHITE : AC_INK,
            light ? 0x080808 : 0xB8B8B0, UI_FONT_LARGE, 3);
    if (h->right_button) {
        h->right_spot = strip_spot(a, b - a, top - TAG_TOP, in->h - top + TAG_TOP);
    }
    return a;
}

/* A stroke between two hints. */
static void foot_stroke(EidosUiCtx *c, float x, float y, u32 rgb)
{
    const FxPoint p[4] = {
        { x + 9.0f * AC_LEAN, y }, { x + 1.5f + 9.0f * AC_LEAN, y }, { x + 1.5f - 3.0f * AC_LEAN, y + 11.0f }, { x - 3.0f * AC_LEAN, y + 11.0f },
    };

    ac_shape(c, p, 4, rgb, rgb, 255, 0);
}

void ac_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent, int light)
{
    const int top = in->h - AC_FOOT_H(in->large_bars), down = in->large_bars ? 5 : 0, touch = in->device == UI_DEV_TOUCH;
    const u32 rgb = accent != 0 ? accent : light ? 0x707070u : AC_WHITE, face = light ? AC_WHITE : 0x383838u;
    const u32 ink = light ? AC_INK : AC_WHITE, off = light ? 0xA0A098u : 0x808080u;
    const s32 shadow = light ? 0xB8B8B0 : (s32)AC_BLACK;
    const float words = (float)(top + 5 + down);
    float x = (float)(in->safe_l + 24), end = (float)(in->w - in->safe_r - 20), at;
    int i;

    h->right_spot = h->pad_spot = k_nowhere;
    foot_ground(c, top, in->h, light);
    foot_ends(c, in, top, rgb);
    for (i = 0; i < h->n; i++) {
        UiPageHint *k = &h->hint[i];
        const int w = ui_text_w(k->what, UI_FONT_LARGE);

        k->spot = k_nowhere;
        if (touch) {
            if (is_arrows(k->key) || k->what[0] == '\0') {
                continue;
            }
            ac_small_card(c, x - 4.0f, (float)(w + 24), words, (float)(15 + 2 * down), k->off ? 0x606060u : rgb, face);
            fx_text(c, x + 10.0f, words, k->what, k->off ? off : ink, shadow, UI_FONT_LARGE, 3);
            k->spot = strip_spot(x - 4.0f, (float)(w + 24), top, in->h - top);
            x += (float)(w + 32);
            continue;
        }
        at = x;
        x += (float)(ac_key(c, (int)x, top + 6 + down, k->key, light, 0) + 4);
        if (k->what[0] == '\0') {
            x -= 1.0f;
            k->spot = strip_spot(at - 2.0f, x - at, top, in->h - top);
            continue;
        }
        fx_text(c, x, words, k->what, k->off ? off : ink, shadow, UI_FONT_LARGE, 3);
        x += (float)(w + 8);
        /* (a click or a tap presses its key on every device: beside the keyboard and the pad there is a mouse) */
        k->spot = strip_spot(at - 4.0f, x - at, top, in->h - top);
        if (i + 1 < h->n) {
            foot_stroke(c, x, (float)(top + 7 + down), light ? 0xA0A098u : 0x585858u);
            x += 9.0f;
        }
    }
    if (h->right[0] != '\0') {
        end = foot_tag(c, in, h, top, rgb, light) - 6.0f;
    }
    if (touch && in->pad_button != 0) {
        const char *s = ui_tr(in->pad_button == 2 ? "Hide controller" : "Show controller");
        const float w = (float)(ui_text_w(s, UI_FONT_LARGE) + 44);

        ac_small_card(c, end - w, w, words, (float)(15 + 2 * down), rgb, face);
        draw_controller(c, (int)(end - w) + 15, top + 9 + down, ink);
        fx_text(c, (float)((int)(end - w) + 34), words, s, ink, shadow, UI_FONT_LARGE, 3);
        h->pad_spot = strip_spot(end - w, w, top, in->h - top);
    }
}
