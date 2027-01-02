/*
 * games/bw2/themes/plasma/bars.c -- the field's top bar and the key hints
 * along the foot, for Horos and Helix.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "padglyph.h"
#include "plasma.h"
#include "ui_lang.h"

static const UiSpot k_nowhere;

static UiSpot box_spot(float x0, float x1, int y, int h)
{
    UiSpot s = { { (int)floorf(x0), y, 0, h }, 0.0f, 0.0f, 0 };

    s.r.w = (int)ceilf(x1) - s.r.x;
    return s;
}

/* ---- key caps ---- */

#define CAP_UP 7.3f             /* the cap round its middle, with the line */
#define CAP_DOWN 6.7f

/* A light key with its letters; the middle of its line of letters is at `y`. */
static float plain_cap(EidosUiCtx *c, float x, float y, const char *label)
{
    const float w = fx_text_w(c, label, UI_FONT_LARGE, 3) + 7.0f;

    pl_box(c, x, y - CAP_UP, x + w, y + CAP_DOWN, PL_INK, 255);
    pl_box(c, x + 0.7f, y - CAP_UP + 0.7f, x + w - 0.7f, y + 6.0f, 0x8A93A2u, 255);
    pl_box(c, x + 0.7f, y - CAP_UP + 0.7f, x + w - 0.7f, y + 5.1f, PL_PAPER, 255);
    (void)fx_text(c, x + 4.0f, y - 7.85f, label, PL_INK, -1, UI_FONT_LARGE, 3);
    return w;
}

/* What stands on the key; a controller's button is told by its token (ui_key_label). */
static const char *cap_label(const char *key, int device)
{
    if (strcmp(key, "Arrows") == 0) {           /* all four ways */
        return device == UI_DEV_PAD ? "+Pad" : "\xE2\x86\x90\xE2\x86\x91\xE2\x86\x93\xE2\x86\x92";
    }
    if (strcmp(key, "Up Down") == 0) {
        return device == UI_DEV_PAD ? "+Pad" : "\xE2\x86\x91\xE2\x86\x93";
    }
    if (strcmp(key, "Left Right") == 0) {
        return device == UI_DEV_PAD ? "+Pad" : "\xE2\x86\x90\xE2\x86\x92";
    }
    if (strcmp(key, "L R") == 0) {              /* two keys share a cap */
        static char both[40];

        snprintf(both, sizeof both, "%s ", ui_key_label("L"));
        snprintf(both + strlen(both), sizeof both - strlen(both), "%s", ui_key_label("R"));
        return both;
    }
    return ui_key_label(key);
}

static float cap_w(const EidosUiCtx *c, const char *key, int device)
{
    const char *s = cap_label(key, device);

    if (strcmp(key, "L R") == 0 && s[0] == UI_PAD_TOKEN) {
        return cap_w(c, "L", device) + 2.0f + cap_w(c, "R", device);
    }
    if (device == UI_DEV_PAD && s[0] == '+') {
        return (float)ui_pad_glyph_w(ui_pad_family(), UI_PAD_DUP);
    }
    if (s[0] == UI_PAD_TOKEN) {
        return (float)ui_pad_glyph_w(ui_pad_family(), s[1] - 'A');
    }
    return fx_text_w(c, s, UI_FONT_LARGE, 3) + 7.0f;
}

/* A controller's button, with a thin edge in the bar's grey: a black one shows on the dark bar, a white one on the light bar. */
static void pad_cap(EidosUiCtx *c, float x, float y, int control, int w, int light, int off)
{
    static const float ox[4] = { -0.67f, 0.67f, 0.0f, 0.0f }, oy[4] = { 0.0f, 0.0f, -0.67f, 0.67f };
    FxSheet s;
    int i;

    if (!fx_sheet_begin(c, &s, w + 1, 14)) {
        return;
    }
    (void)ui_pad_glyph(c, 0, 0, ui_pad_family(), control);
    {
        const UiImage im = { s.w, s.h, c->canvas->rgba };
        EidosUiCtx page = s.saved;

        for (i = 0; !off && i < 4; i++) {
            fx_image(&page, x + ox[i], y - 6.5f + oy[i], &im, 3, 255, light ? 0x6C6A62u : 0x969EAAu, 256);
        }
    }
    fx_sheet_end(c, &s, x, y - 6.5f, 3, off ? 90 : 255);
}

static float draw_cap(EidosUiCtx *c, float x, float y, const char *key, int device, int light)
{
    const char *s = cap_label(key, device);
    const float w = cap_w(c, key, device);

    if (strcmp(key, "L R") == 0 && s[0] == UI_PAD_TOKEN) {
        x += draw_cap(c, x, y, "L", device, light) + 2.0f;
        (void)draw_cap(c, x, y, "R", device, light);
    } else if (device == UI_DEV_PAD && s[0] == '+') {
        pad_cap(c, x, y, UI_PAD_DUP, (int)w, light, 0);
    } else if (s[0] == UI_PAD_TOKEN) {
        pad_cap(c, x, y, s[1] - 'A', (int)w, light, 0);
    } else {
        (void)plain_cap(c, x, y, s);
    }
    return w;
}

float pl_key_cap(EidosUiCtx *c, float right, float y, const char *label)
{
    const float w = fx_text_w(c, label, UI_FONT_LARGE, 3) + 7.0f;

    (void)plain_cap(c, right - w, y, label);
    return w;
}

float pl_pad_cap(EidosUiCtx *c, float right, float y, int control, int light)
{
    const int w = ui_pad_glyph_w(ui_pad_family(), control);

    pad_cap(c, right - (float)w, y, control, w, light, 0);
    return (float)w;
}

/* ---- the field's top bar ---- */

#define BUTTON_Y 2.0f
#define BUTTON_H 15.4f
#define BUTTON_CUT 6.0f         /* how far its point goes                    */
#define CAP_Y 9.7f
#define WORD_Y 2.2f

/* White 2's bar is light: every button has its own tint, dark letters.  Above, below, edge. */
static const u32 k_tint[UI_BAR_BUTTONS][3] = {
    { 0xC6E8CCu, 0xACD8B6u, 0x28904Cu },
    { 0xF2E0ACu, 0xE4CC88u, 0xA07A18u },
    { 0xCADDF4u, 0xB0CAE8u, 0x3468A8u },
    { 0xF8D4B4u, 0xECBC90u, 0xC06010u },
};
static const u32 k_time_tint[3] = { 0xF0CCC6u, 0xE2B2AAu, 0xBD1010u };
static const u32 k_edge[UI_BAR_BUTTONS] = { 0x28B050u, 0x8A93A2u, 0x8A93A2u, 0xF07810u };

static float bar_button_w(const EidosUiCtx *c, const UiFieldBarButton *b, int device)
{
    const float key = b->key[0] != '\0' ? cap_w(c, b->key, device) + 3.0f : 0.0f;

    return fx_text_w(c, b->label, UI_FONT_LARGE, 3) + key + 22.0f;
}

/* The button's shape `d` inside its outline, its point on the side away from the time. */
static void button_shape(FxPoint p[6], float x, float w, int left, float d)
{
    const float y = BUTTON_Y, foot = BUTTON_Y + BUTTON_H, mid = BUTTON_Y + BUTTON_H / 2.0f;

    if (left) {
        p[0] = (FxPoint){ x + BUTTON_CUT + d * 0.5f, y + d };
        p[1] = (FxPoint){ x + w - d, y + d };
        p[2] = (FxPoint){ x + w - d, y + d };
        p[3] = (FxPoint){ x + w - d, foot - d };
        p[4] = (FxPoint){ x + BUTTON_CUT + d * 0.5f, foot - d };
        p[5] = (FxPoint){ x + d * 1.6f, mid };
    } else {
        p[0] = (FxPoint){ x + d, y + d };
        p[1] = (FxPoint){ x + w - BUTTON_CUT - d * 0.5f, y + d };
        p[2] = (FxPoint){ x + w - d * 1.6f, mid };
        p[3] = (FxPoint){ x + w - BUTTON_CUT - d * 0.5f, foot - d };
        p[4] = (FxPoint){ x + d, foot - d };
        p[5] = (FxPoint){ x + d, mid };
    }
}

static void bar_button(EidosUiCtx *c, const PlSet *s, UiFieldBarButton *b, int which, float x, int left, const UiPageIn *in)
{
    const float w = bar_button_w(c, b, in->device);
    const float key = b->key[0] != '\0' ? bar_button_w(c, b, in->device) - fx_text_w(c, b->label, UI_FONT_LARGE, 3) - 22.0f : 0.0f;
    const float at = x + (left ? 14.0f : 8.0f);
    u32 top = s->light ? k_tint[which][0] : 0x39404Cu, low = s->light ? k_tint[which][1] : 0x2E343Eu;
    FxPoint out[6], in_[6];

    button_shape(out, x, w, left, 0.0f);
    button_shape(in_, x, w, left, 1.0f);
    if (b->off) {
        const u32 word = pl_mix(s->dim, s->none, 0.3f), edge = pl_mix(s->dim, s->none, 0.55f);

        pl_fill(c, out, 6, edge, 255);
        pl_fill(c, in_, 6, s->none, 255);
        if (key > 0.0f && cap_label(b->key, in->device)[0] == UI_PAD_TOKEN) {
            pad_cap(c, at, CAP_Y, cap_label(b->key, in->device)[1] - 'A', (int)key - 3, s->light, 1);
        } else if (key > 0.0f) {
            pl_box(c, at, CAP_Y - CAP_UP, at + key - 3.0f, CAP_Y + CAP_DOWN, word, 255);
            (void)fx_text(c, at + 4.0f, CAP_Y - 7.85f, cap_label(b->key, in->device), s->none, -1, UI_FONT_LARGE, 3);
        }
        (void)fx_text(c, at + key, WORD_Y, b->label, word, -1, UI_FONT_LARGE, 3);
        return;
    }
    if (b->lit) {
        top = pl_mix(top, s->light ? PL_INK : 0xFFFFFFu, 0.16f);
        low = pl_mix(low, s->light ? PL_INK : 0xFFFFFFu, 0.16f);
    }
    pl_fill(c, out, 6, s->light ? k_tint[which][2] : k_edge[which], 255);
    pl_shade(c, in_, 6, top, low);
    if (key > 0.0f) {
        (void)draw_cap(c, at, CAP_Y, b->key, in->device, s->light);
    }
    (void)fx_text(c, at + key, WORD_Y, b->label, s->light ? PL_INK : PL_PAPER, s->light ? -1 : (s32)PL_SHADOW, UI_FONT_LARGE, 3);
}

/* One layer of the place's plate at the left end: `at` its right side, `point` how far its point goes, `back` how far its
 * foot stands back. */
static void place_layer(EidosUiCtx *c, float left, float at, float point, float back, int height, float foot, u32 top, u32 low)
{
    const FxPoint p[6] = {
        { left, -9.0f }, { at, -9.0f }, { at, 0.0f }, { at + point, (float)height * 0.42f }, { at - back, foot }, { left, foot },
    };

    pl_shade(c, p, 6, top, low);
}

static void time_layer(EidosUiCtx *c, float mid, float half, int height, float d, u32 top, u32 low)
{
    const float l = mid - half, r = mid + half, h = (float)height;
    const FxPoint p[6] = {
        { l + d, -9.0f }, { r - d, -9.0f }, { r - d, h - 3.0f }, { r - 9.0f - d * 0.3f, h + 6.0f - d },
        { l + 9.0f + d * 0.3f, h + 6.0f - d }, { l + d, h - 3.0f },
    };

    pl_shade(c, p, 6, top, low);
}

#define TIME_HALF 32.0f

static void draw_time(EidosUiCtx *c, const PlSet *s, float mid, int height, const char *clock, int colon)
{
    const char *second = strchr(clock, ':');
    const float x = mid - fx_text_w(c, clock, UI_FONT_LARGE, 4) / 2.0f;
    const u32 ink = s->light ? PL_INK : PL_PAPER;
    const s32 shadow = s->light ? -1 : 0x0A0C1C;
    char hour[8];

    time_layer(c, mid, TIME_HALF, height, -1.4f, PL_INK, PL_INK);
    if (s->light) {
        time_layer(c, mid, TIME_HALF, height, 0.0f, k_time_tint[2], k_time_tint[2]);
        time_layer(c, mid, TIME_HALF, height, 1.3f, k_time_tint[0], k_time_tint[1]);
    } else {
        time_layer(c, mid, TIME_HALF, height, 0.0f, PL_STEEL, PL_STEEL);
        time_layer(c, mid, TIME_HALF, height, 1.3f, 0x39416Eu, 0x232750u);
    }
    if (colon || second == NULL) {
        (void)fx_text(c, x, 2.4f, clock, ink, shadow, UI_FONT_LARGE, 4);
        return;
    }
    /* the colon blinks: its place stays free */
    snprintf(hour, sizeof hour, "%.*s", (int)(second + 1 - clock), clock);
    (void)fx_text(c, x + fx_text_w(c, hour, UI_FONT_LARGE, 4), 2.4f, second + 1, ink, shadow, UI_FONT_LARGE, 4);
    hour[strlen(hour) - 1] = '\0';
    (void)fx_text(c, x, 2.4f, hour, ink, shadow, UI_FONT_LARGE, 4);
}

static void draw_battery(EidosUiCtx *c, float x, int cells)
{
    int i;

    pl_box(c, x - 20.0f, 4.4f, x - 2.4f, 14.6f, PL_STEEL, 255);
    pl_box(c, x - 2.4f, 7.0f, x, 12.0f, PL_STEEL, 255);
    pl_box(c, x - 18.8f, 5.6f, x - 3.6f, 13.4f, PL_INK, 255);
    for (i = 0; i < cells && i < 3; i++) {
        const float at = x - 17.8f + (float)i * 4.6f;

        pl_box(c, at, 6.6f, at + 3.6f, 12.4f, 0x28D868u, 255);
    }
}

static void lamp_shape(EidosUiCtx *c, float x, float tall, float side, float point, u32 rgb)
{
    const FxPoint p[6] = {
        { x - side, 9.5f - tall }, { x + side, 9.5f - tall }, { x + point, 9.5f },
        { x + side, 9.5f + tall }, { x - side, 9.5f + tall }, { x - point, 9.5f },
    };

    pl_fill(c, p, 6, rgb, 255);
}

/* The lamps and the battery from the right end; returns the column they begin at. */
static float draw_lamps(EidosUiCtx *c, const UiFieldBar *m, const PlSet *s, float right)
{
    float x = right - 4.0f;
    int i;

    draw_battery(c, x, m->battery);
    x -= 25.0f;
    for (i = UI_BAR_LAMPS - 1; i >= 0; i--) {
        const char *name = m->lamp[i].name;
        const int on = m->lamp[i].on;

        if (name == NULL || name[0] == '\0') {
            continue;
        }
        x -= fx_text_w(c, name, UI_FONT_SMALL, 3);
        (void)fx_text(c, x, 5.0f, name, on ? s->ink : s->dim, s->light ? -1 : (s32)PL_SHADOW, UI_FONT_SMALL, 3);
        x -= 6.0f;
        lamp_shape(c, x, 4.3f, 2.4f, 5.0f, PL_INK);
        lamp_shape(c, x, 3.3f, 1.8f, 3.7f, on ? 0x20D8F8u : 0x5A6270u);
        x -= 10.0f;
    }
    return x;
}

/* The place's plate: from the left end to its name's end, not over `end`.  While it changes, the old name goes and the new one
 * comes, the plate's end moves from one to the other. */
static void draw_place(EidosUiCtx *c, const UiFieldBar *m, const PlSet *s, int height, float end)
{
    const int change = m->place_before[0] != '\0' && m->place_mix < 256;
    const int old = change && m->place_mix < 128;
    const char *name = old ? m->place_before : m->place;
    const int shown = !change ? 256 : old ? 256 - 2 * m->place_mix : 2 * m->place_mix - 256;
    const float x = (float)m->in.safe_l + 12.0f, h = (float)height, left = -9.0f;
    const u32 top = s->light ? 0xFFFFFFu : 0x24262Bu, low = s->light ? 0xEFEFE8u : 0x14161Au;
    float w = fx_text_w(c, m->place, UI_FONT_LARGE, 3), at;
    int font = UI_FONT_LARGE;

    if (change) {
        const float from = fx_text_w(c, m->place_before, UI_FONT_LARGE, 3);

        w = from + (w - from) * (float)m->place_mix / 256.0f;
    }
    if (x + w + 26.0f > end) {
        font = UI_FONT_SMALL;
        w = fmaxf(end - x - 26.0f, 0.0f);
    }
    at = x + w + 18.0f;
    place_layer(c, left, at + 6.0f, 5.6f, 6.0f, height, h + 1.0f, PL_INK, PL_INK);
    place_layer(c, left, at + 4.4f, 5.0f, 6.0f, height, h - 0.2f, s->accent, s->accent);
    place_layer(c, left, at, 4.6f, 6.0f, height, h - 0.2f, PL_INK, PL_INK);
    place_layer(c, left, at - 1.4f, 4.4f, 5.8f, height, h - 1.4f, top, low);
    (void)fx_text(c, x, font == UI_FONT_LARGE ? 2.6f : 5.0f, name, pl_mix(pl_mix(top, low, 0.6f), s->ink, (float)shown / 256.0f),
                  s->light || shown < 256 ? -1 : (s32)PL_SHADOW, font, 3);
}

static u32 bar_key(const UiFieldBar *m)
{
    int v[8 + UI_BAR_BUTTONS + UI_BAR_LAMPS], n = 0, i;
    u32 key;

    v[n++] = m->bare;
    v[n++] = m->place_mix;
    v[n++] = m->colon;
    v[n++] = m->battery;
    v[n++] = m->in.fps;
    v[n++] = m->in.device * 16 + m->in.pad_family;
    v[n++] = m->in.safe_l;
    v[n++] = m->in.safe_r;
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        v[n++] = m->button[i].shown * 4 + m->button[i].off * 2 + m->button[i].lit;
    }
    for (i = 0; i < UI_BAR_LAMPS; i++) {
        v[n++] = m->lamp[i].on;
    }
    key = fx_key(0, v, sizeof v);
    key = fx_key_text(key, m->place);
    key = fx_key_text(key, m->place_mix < 256 ? m->place_before : "");
    key = fx_key_text(key, m->clock);
    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        if (m->button[i].shown) {
            key = fx_key_text(key, m->button[i].label);
            key = fx_key_text(key, m->button[i].key);
            key = fx_key_text(key, ui_key_label(m->button[i].key));
        }
    }
    for (i = 0; i < UI_BAR_LAMPS; i++) {
        key = fx_key_text(key, m->lamp[i].name);
    }
    return key;
}

/* Where the buttons stand; returns the column the leftmost begins at. */
static float place_buttons(EidosUiCtx *c, UiFieldBar *m, float mid, int height, float x[UI_BAR_BUTTONS])
{
    float l = mid - TIME_HALF - 5.0f, r = mid + TIME_HALF + 5.0f;
    int i;

    for (i = 0; i < UI_BAR_BUTTONS; i++) {
        m->button[i].spot = k_nowhere;
    }
    for (i = UI_BAR_ITEM; !m->bare && i >= UI_BAR_GEAR; i--) {
        if (m->button[i].shown) {
            const float w = bar_button_w(c, &m->button[i], m->in.device);

            x[i] = l - w;
            m->button[i].spot = box_spot(x[i], l, 0, height);
            l -= w + 3.0f;
        }
    }
    for (i = UI_BAR_MENU; !m->bare && i < UI_BAR_BUTTONS; i++) {
        if (m->button[i].shown) {
            const float w = bar_button_w(c, &m->button[i], m->in.device);

            x[i] = r;
            m->button[i].spot = box_spot(r, r + w, 0, height);
            r += w + 3.0f;
        }
    }
    return l;
}

/* The frames a second: before the lamps, or before the buttons when the tracker's button is in the way.  Returns the column the
 * place's name may go to. */
static float draw_fps(EidosUiCtx *c, const UiFieldBar *m, const PlSet *s, float busy, float lamps)
{
    const UiFieldBarButton *last = m->button[UI_BAR_TRACKER].shown ? &m->button[UI_BAR_TRACKER] : &m->button[UI_BAR_MENU];
    char t[16];
    float w, x;

    snprintf(t, sizeof t, "%d FPS", m->in.fps);
    UI_FPS_SEEN();
    w = fx_text_w(c, t, UI_FONT_SMALL, 3);
    x = lamps - w - 4.0f;
    if (!m->bare && last->shown && x < (float)(last->spot.r.x + last->spot.r.w) + 4.0f) {
        x = busy - w - 6.0f;
        busy = x - 4.0f;
    }
    (void)fx_text(c, x, 5.0f, t, s->dim, s->light ? -1 : (s32)PL_SHADOW, UI_FONT_SMALL, 3);
    return busy;
}

static void draw_bar(EidosUiCtx *c, UiFieldBar *m, const float x[UI_BAR_BUTTONS], float busy, int height)
{
    const PlSet *s = pl_set(m->in.look);
    const float w = (float)m->in.w, h = (float)height;
    const FxPoint ground[4] = { { -9.0f, -9.0f }, { w + 9.0f, -9.0f }, { w + 9.0f, h - 1.4f }, { -9.0f, h - 1.4f } };
    float lamps;
    int i;

    pl_box(c, -9.0f, h, w + 9.0f, h + 2.0f, 0x000000u, 77);
    pl_box(c, -9.0f, -9.0f, w + 9.0f, h + 1.0f, PL_INK, 255);
    pl_box(c, -9.0f, h - 1.4f, w + 9.0f, h - 0.2f, s->accent, 255);
    pl_shade(c, ground, 4, s->row_top, s->row_low);
    lamps = draw_lamps(c, m, s, (float)(m->in.w - m->in.safe_r));
    if (m->in.fps != UI_NO_VALUE) {
        busy = draw_fps(c, m, s, busy, lamps);
    }
    draw_place(c, m, s, height, busy);
    draw_time(c, s, w / 2.0f, height, m->clock, m->colon);
    for (i = 0; !m->bare && i < UI_BAR_BUTTONS; i++) {
        if (m->button[i].shown) {
            bar_button(c, s, &m->button[i], i, x[i], i <= UI_BAR_ITEM, &m->in);
        }
    }
}

void pl_field_bar(EidosUiCtx *c, UiFieldBar *m)
{
    const int height = PL_BAR_H(m->in.large_bars);
    const int up = -(height + 8) * m->away / 256;       /* (the time hangs 7 under the bar) */
    float x[UI_BAR_BUTTONS] = { 0.0f }, busy;
    EidosUiRect saved;
    FxPart part;
    int i;

    m->height = height;
    m->stays = 1;
    busy = place_buttons(c, m, (float)m->in.w / 2.0f, height, x);
    if (m->away >= 256) {
        for (i = 0; i < UI_BAR_BUTTONS; i++) {
            m->button[i].spot = k_nowhere;
        }
        return;
    }
    ui_push(c, 0, up, &saved);
    if (fx_part_begin(c, &part, "plasma bar", bar_key(m), 0, 0, m->in.w, height + 8)) {
        draw_bar(c, m, x, busy, height);
        fx_part_end(c, &part);
    }
    ui_pop(c, 0, up, &saved);
}

/* ---- the key hints ---- */

int pl_foot_h(const UiPageIn *in)
{
    return in->device != UI_DEV_TOUCH ? 20 : in->large_bars ? 40 : 30;
}

/* The bar's order: A first, else as the page gave them. */
static int hint_order(const UiPageHints *h, int touch, int order[UI_PAGE_HINTS])
{
    int n = 0, i, k;

    for (k = 0; k < 2; k++) {
        for (i = 0; i < h->n && i < UI_PAGE_HINTS; i++) {
            const char *key = h->hint[i].key;
            const int arrows = strcmp(key, "Arrows") == 0 || strcmp(key, "Up Down") == 0 || strcmp(key, "Left Right") == 0;

            if ((strcmp(key, "A") == 0) == (k == 0) && !(touch && (arrows || h->hint[i].what[0] == '\0'))) {
                order[n++] = i;
            }
        }
    }
    return n;
}

static float hint_w(const EidosUiCtx *c, const UiPageHint *h, int device)
{
    const float key = cap_w(c, h->key, device);

    return h->what[0] == '\0' ? key : key + 5.0f + fx_text_w(c, h->what, UI_FONT_LARGE, 3);
}

static u32 hints_key(const UiPageIn *in, const UiPageHints *h)
{
    const int v[] = { in->device, in->pad_family, in->large_bars, in->pad_button, in->safe_l, in->safe_r, in->safe_b, in->h, h->n };
    u32 key = fx_key(0, v, sizeof v);
    int i;

    for (i = 0; i < h->n && i < UI_PAGE_HINTS; i++) {
        key = fx_key_text(key, h->hint[i].key);
        key = fx_key_text(key, ui_key_label(h->hint[i].key));
        key = fx_key_text(key, h->hint[i].what);
        key = fx_key(key, &h->hint[i].off, sizeof h->hint[i].off);
    }
    return fx_key_text(key, h->right);
}

/* The cell a hint is on touch. */
static void touch_cell(EidosUiCtx *c, const PlSet *s, float x0, float x1, int top, int foot)
{
    pl_box(c, x0, (float)top + 4.6f, x1, (float)foot - 3.2f, s->light ? 0xD6D6CBu : 0x3C4049u, 255);
}

typedef struct HintPlace {
    int order[UI_PAGE_HINTS], n;
    float x[UI_PAGE_HINTS], pad_x, right_x;
} HintPlace;

/* Where everything on the bar stands. */
static void place_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, int top, HintPlace *p)
{
    const int touch = in->device == UI_DEV_TOUCH, tall = in->h - top;
    const float right = (float)(in->w - in->safe_r) - 10.0f, word = fx_text_w(c, h->right, UI_FONT_LARGE, 3);
    const float end = h->right[0] != '\0' ? right - word : right + 14.0f;
    float x = (float)in->safe_l + 10.0f, gap = 18.0f, all = 0.0f;
    int i;

    p->n = hint_order(h, touch, p->order);
    p->right_x = right - word;
    for (i = 0; i < h->n && i < UI_PAGE_HINTS; i++) {
        h->hint[i].spot = k_nowhere;
    }
    for (i = 0; i < p->n; i++) {
        all += hint_w(c, &h->hint[p->order[i]], in->device);
    }
    /* many keys: closer together before one is cut */
    while (!touch && gap > 6.0f && x + all + (float)(p->n - 1) * gap > end - 20.0f) {
        gap -= 1.0f;
    }
    for (i = 0; i < p->n; i++) {
        UiPageHint *k = &h->hint[p->order[i]];
        const float w = hint_w(c, k, in->device);

        p->x[i] = x;
        /* (a click or a tap presses its key on every device: beside the keyboard and the pad there is a mouse) */
        k->spot = touch ? box_spot(x - 6.0f, x + w + 8.0f, top, tall)
                        : box_spot(x - 3.0f, x + w + (k->what[0] == '\0' ? 0.0f : 3.0f), top, tall);
        x += w + (k->what[0] == '\0' ? 3.0f : gap);
    }
    h->right_spot = h->pad_spot = k_nowhere;
    if (h->right_button && h->right[0] != '\0') {
        h->right_spot = box_spot(p->right_x - 8.0f, (float)in->w, top, tall);
    }
    p->pad_x = 0.0f;
    if (touch && in->pad_button != 0) {
        const char *s = ui_tr(in->pad_button == 2 ? "Hide controller" : "Show controller");
        const float w = cap_w(c, "+", UI_DEV_TOUCH) + 5.0f + fx_text_w(c, s, UI_FONT_LARGE, 3);

        p->pad_x = end - 14.0f - w - 9.0f;
        h->pad_spot = box_spot(p->pad_x - 6.0f, p->pad_x + w + 8.0f, top, tall);
    }
}

static void draw_hints(EidosUiCtx *c, const UiPageIn *in, const UiPageHints *h, int top, const HintPlace *p)
{
    const PlSet *s = pl_set(in->look);
    const int touch = in->device == UI_DEV_TOUCH;
    const float w = (float)in->w, y = (float)top, mid = y + 1.4f + ((float)(in->h - top) - 1.4f) / 2.0f;
    const s32 shadow = s->light ? -1 : (s32)PL_SHADOW;
    int i;

    pl_box(c, -9.0f, y, w + 9.0f, (float)in->h + 9.0f, s->row_low, 255);
    pl_box(c, -9.0f, y, w + 9.0f, y + 1.4f, s->accent, 255);
    for (i = 0; i < p->n; i++) {
        const UiPageHint *k = &h->hint[p->order[i]];
        float x = p->x[i];

        if (touch) {
            touch_cell(c, s, x - 6.0f, x + hint_w(c, k, in->device) + 8.0f, top, in->h);
        }
        x += draw_cap(c, x, mid, k->key, in->device, s->light) + 5.0f;
        (void)fx_text(c, x, mid - 7.4f, k->what, k->off ? s->dim : s->ink, shadow, UI_FONT_LARGE, 3);
    }
    if (h->pad_spot.r.w > 0) {
        const char *word = ui_tr(in->pad_button == 2 ? "Hide controller" : "Show controller");
        const float cap = cap_w(c, "+", UI_DEV_TOUCH);

        touch_cell(c, s, p->pad_x - 6.0f, p->pad_x + cap + 13.0f + fx_text_w(c, word, UI_FONT_LARGE, 3), top, in->h);
        (void)plain_cap(c, p->pad_x, mid, "+");
        (void)fx_text(c, p->pad_x + cap + 5.0f, mid - 7.4f, word, s->ink, shadow, UI_FONT_LARGE, 3);
    }
    (void)fx_text(c, p->right_x, mid - 7.4f, h->right, s->ink, shadow, UI_FONT_LARGE, 3);
}

/* `accent`: the page's colour.  The bar keeps the version's line on every page. */
void pl_hints(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent)
{
    const int top = in->h - pl_foot_h(in);
    HintPlace p;
    FxPart part;

    (void)accent;
    place_hints(c, in, h, top, &p);
    if (fx_part_begin(c, &part, "plasma hints", hints_key(in, h), 0, top, in->w, in->h - top)) {
        draw_hints(c, in, h, top, &p);
        fx_part_end(c, &part);
    }
}

void pl_hints_words(EidosUiCtx *c, const UiPageIn *in, UiPageHints *h, u32 accent)
{
    const float room = (float)(in->w - in->safe_l - in->safe_r) - 40.0f - fx_text_w(c, h->right, UI_FONT_LARGE, 3);
    const int all = h->n;
    float sum = 0.0f;
    int i, n = 0;

    for (i = 0; i < h->n && i < UI_PAGE_HINTS && h->right[0] != '\0'; i++) {
        sum += hint_w(c, &h->hint[i], in->device) + 7.0f;
        n += sum <= room;
    }
    if (h->right[0] != '\0') {
        h->n = n;
    }
    pl_hints(c, in, h, accent);
    for (i = h->n; i < all && i < UI_PAGE_HINTS; i++) {
        h->hint[i].spot = k_nowhere;
    }
    h->n = all;
}
