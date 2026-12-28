/*
 * games/bw2/themes/achroma/apps.c -- what the C-Gear opens: WIRELESS and
 * ONLINE.  Leaning fields, the one that can be chosen wide and in colour; what
 * there is to know stands on the strip.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

#define TOP 20.0f
#define OPEN 0.6f               /* the chosen field's part of the width */
#define WIRELESS 0x48B870u
#define ONLINE 0x4898E8u
#define MUSHARNA 518
#define TALL(foot) ((foot) > 380.0f)     /* a 5:4 window: what stands in a field is larger */

/* A field between two leaning lines; the places are on its foot row. */
typedef struct Field {
    float x, w, foot;
    float mid;                  /* the middle of what is in sight on its middle row */
} Field;

static Field field(const UiPageIn *in, float x, float w, float foot)
{
    const float half = (foot - TOP) * AC_LEAN * 0.5f;
    Field f = { x, w, foot, 0.0f };

    f.mid = (fmaxf(0.0f, x + half) + fminf((float)in->w, x + w + half)) / 2.0f;
    return f;
}

static void band(EidosUiCtx *c, const Field *f, float x, float w, u32 top, u32 low, int alpha, int mesh)
{
    const float d = (f->foot - TOP) * AC_LEAN;
    const FxPoint p[4] = { { x + d, TOP }, { x + w + d, TOP }, { x + w, f->foot }, { x, f->foot } };

    ac_shape(c, p, 4, top, low, alpha, mesh);
}

static void open_field(EidosUiCtx *c, const Field *f, u32 top, u32 low)
{
    band(c, f, f->x, f->w, top, low, 255, 1);
    band(c, f, f->x + f->w * 0.14f, 14.0f, AC_WHITE, AC_WHITE, 26, 0);
    band(c, f, f->x + f->w * 0.22f, 44.0f, AC_WHITE, AC_WHITE, 36, 0);
    band(c, f, f->x + f->w * 0.70f, 20.0f, AC_WHITE, AC_WHITE, 26, 0);
}

/* The open field's name, large; its middle keeps to the lean. */
static void open_name(EidosUiCtx *c, const Field *f, const char *name)
{
    const int thirds = ac_size_for(c, name, f->w - 24.0f, 9);
    const float x = f->mid + 108.0f * AC_LEAN * 0.8f - fx_text_w(c, name, UI_FONT_LARGE, thirds) / 2.0f;

    ac_text(c, fmaxf(x, 8.0f), 34.0f, name, AC_WHITE, 0, UI_FONT_LARGE, thirds);
}

static void slab(EidosUiCtx *c, float x, float y, float w, float h, u32 rgb)
{
    const float d = h * AC_LEAN;
    const FxPoint p[4] = { { x + d, y }, { x + w + d, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, rgb, rgb, 255, 0);
}

/* The lock on a field with nothing behind it; x, y: its corner. */
static void lock(EidosUiCtx *c, float x, float y)
{
    static const struct { float grow; u32 rgb; } pass[2] = { { 1.4f, AC_BLACK }, { 0.0f, 0x909090u } };
    const FxPoint hole[4] = { { x + 11.2f, y + 4.8f }, { x + 24.0f, y + 4.8f }, { x + 20.8f, y + 16.0f }, { x + 7.6f, y + 16.0f } };
    int i;

    for (i = 0; i < 2; i++) {
        const float g = pass[i].grow;
        const FxPoint bow[4] = { { x + 6.0f - g, y - g }, { x + 30.0f + g, y - g }, { x + 26.0f + g, y + 18.0f }, { x + 2.0f - g, y + 18.0f } };
        const FxPoint body[4] = { { x - g, y + 16.0f - g }, { x + 32.0f + g, y + 16.0f - g }, { x + 24.0f + g, y + 40.0f + g }, { x - 8.0f - g, y + 40.0f + g } };

        ac_shape(c, bow, 4, pass[i].rgb, pass[i].rgb, 255, 0);
        ac_shape(c, body, 4, pass[i].rgb, pass[i].rgb, 255, 0);
    }
    ac_shape(c, hole, 4, AC_INK, AC_INK, 255, 0);
}

/* A line in a closed field, in the middle of what is in sight of it on row y. */
static void closed_line(EidosUiCtx *c, const UiPageIn *in, const Field *f, float y, const char *t, int thirds)
{
    const float e = f->x + (f->foot - y - 8.0f) * AC_LEAN, l = fmaxf(0.0f, e), r = fminf((float)in->w, e + f->w);
    float w;

    thirds = ac_size_for(c, t, r - l - 12.0f, thirds);
    w = fx_text_w(c, t, UI_FONT_LARGE, thirds);
    if (in->look == AC_LOOK_WHITE2) {
        ac_ink_in(c, (l + r - w) / 2.0f, y, t, 0x303030u, thirds);
    } else {
        ac_text(c, (l + r - w) / 2.0f, y, t, 0xE0E0E0u, 0, UI_FONT_LARGE, thirds);
    }
}

static void closed_field(EidosUiCtx *c, const UiPageIn *in, const Field *f, const UiGearButton *b, u32 rgb, u32 dark)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const u32 ground = light ? 0xE8E8E0u : 0x202020u;
    const float t = light ? 0.4f : 0.55f, mid = TOP + (f->foot - TOP) * 0.45f;

    if (b->off) {
        rgb = light ? 0xA8A8A0u : 0x484848u;
        dark = light ? 0x888880u : 0x303030u;
    } else {
        rgb = ac_mix(rgb, ground, t);
        dark = ac_mix(dark, ground, t);
    }
    band(c, f, f->x, f->w, rgb, dark, 255, 1);
    closed_line(c, in, f, 34.0f, b->label, 4);
    if (b->off) {
        lock(c, f->mid - 12.0f, mid);
        closed_line(c, in, f, mid + 52.0f, b->words, 3);
    }
}

static void cut(EidosUiCtx *c, const Field *f)
{
    band(c, f, f->x - 3.5f, 7.0f, AC_BLACK, AC_BLACK, 255, 0);
    band(c, f, f->x - 2.0f, 4.0f, AC_WHITE, AC_WHITE, 255, 0);
}

/* A yellow tag at the field's foot: somebody is there. */
static void call_tag(EidosUiCtx *c, const Field *f, const char *t)
{
    const float w = fx_text_w(c, t, UI_FONT_LARGE, 4) + 24.0f, x = fmaxf(f->mid - w / 2.0f - 20.0f, 8.0f), y = f->foot - 25.0f;

    slab(c, x - 1.4f, y - 1.4f, w + 2.8f, 22.8f, AC_BLACK);
    slab(c, x, y, w, 20.0f, 0xF8D840u);
    ac_ink_in(c, x + 15.0f, y + 1.0f, t, AC_BLACK, 4);
}

static void field_spot(UiSpot *s, const Field *f)
{
    memset(s, 0, sizeof *s);
    s->r.x = (int)(f->x + (f->foot - TOP) * AC_LEAN);
    s->r.y = (int)TOP;
    s->r.w = (int)f->w;
    s->r.h = (int)(f->foot - TOP);
    s->lean_l = s->lean_r = AC_LEAN;
}

/* ---- WIRELESS ---- */

/* The player between two others; who stands lower stands in front. */
static void people(EidosUiCtx *c, const Field *f)
{
    const int thirds = TALL(f->foot) ? 7 : 5;
    const float k = (float)thirds / 5.0f;

    ac_stand(c, ui_trainer_front(3), f->mid - 60.0f * k, f->foot - 23.0f - 30.0f * k, thirds, 0);
    ac_stand(c, ui_trainer_front(2), f->mid + 60.0f * k, f->foot - 23.0f - 30.0f * k, thirds, 0);
    ac_stand(c, ui_trainer_front(0), f->mid, f->foot - 23.0f, thirds, 0);
}

/* Three facts side by side: a third each, or, where a name is longer than that, as much as each needs. */
static void facts(EidosUiCtx *c, const UiWirelessPage *m, float x, float third, float top)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    float w[UI_WIRELESS_FACTS], sum = 0.0f, gap;
    int i, even = 1;

    for (i = 0; i < m->n_fact; i++) {
        w[i] = fmaxf(fx_text_w(c, m->fact[i].name, UI_FONT_LARGE, 3), fx_text_w(c, m->fact[i].value, UI_FONT_LARGE, 4));
        sum += w[i];
        even = even && w[i] <= third - 14.0f;
    }
    gap = m->n_fact > 1 ? fmaxf(6.0f, (third * 3.0f - 32.0f - sum) / (float)(m->n_fact - 1)) : 0.0f;
    for (i = 0; i < m->n_fact; i++) {
        ac_text(c, x, top + 8.0f, m->fact[i].name, 0x909090u, light, UI_FONT_LARGE, 3);
        ac_text(c, x, top + 24.0f, m->fact[i].value, AC_WHITE, light, UI_FONT_LARGE, 4);
        x += even ? third : w[i] + gap;
    }
}

void ac_wireless(EidosUiCtx *c, UiWirelessPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float top = ac_say_top(&m->in, 2), foot = top - 1.0f, d = (foot - TOP) * AC_LEAN, wide = (float)m->in.w;
    const float x1 = wide * OPEN - d * 0.5f, l = (float)m->in.safe_l + 16.0f, third = (wide - (float)(m->in.safe_l + m->in.safe_r)) / 3.0f;
    const Field a = field(&m->in, -d - 4.0f, x1 + d + 4.0f, foot), b = field(&m->in, x1, wide + 6.0f - x1, foot);

    open_field(c, &a, WIRELESS, 0x1C6038u);
    open_name(c, &a, m->button[0].label);
    people(c, &a);
    if (m->button[0].calls) {
        call_tag(c, &a, m->button[0].words);
    }
    closed_field(c, &m->in, &b, &m->button[1], 0xE88838u, 0x884410u);
    cut(c, &b);
    ui_fill(c, 0, (int)top - 1, m->in.w, 1, 0, 255);
    ac_say_strip(c, &m->in, top);
    facts(c, m, l, third, top);
    field_spot(&m->button[0].spot, &a);
    field_spot(&m->button[1].spot, &b);
    ac_page_all(&m->in, &m->panel);
    ac_page_top(c, &m->in, &m->top, WIRELESS, WIRELESS);
    ac_hints(c, &m->in, &m->hints, WIRELESS, light);
}

/* ---- ONLINE ---- */

void ac_online(EidosUiCtx *c, UiOnlinePage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float top = ac_say_top(&m->in, 2), foot = top - 1.0f, d = (foot - TOP) * AC_LEAN;
    const Field a = field(&m->in, -d - 4.0f, (float)m->in.w + d + 10.0f, foot);
    UiPageMon mon;
    UiSay say;
    int i;

    /* one button, so its field has the whole width */
    open_field(c, &a, 0x8078E0u, 0x302C70u);
    memset(&mon, 0, sizeof mon);
    mon.species = MUSHARNA;
    ac_mon_shadow_at(c, &mon, a.mid + 4.0f, foot - 23.0f, m->in.age, TALL(foot) ? 12 : 9);
    (void)fx_mon(c, a.mid + 4.0f, foot - 23.0f, MUSHARNA, 0, 0, 0, m->in.age, TALL(foot) ? 12 : 9, 0, 0, NULL);
    open_name(c, &a, m->button.label);
    ui_fill(c, 0, (int)top - 1, m->in.w, 1, 0, 255);
    if (m->said == NULL) {
        const AcPara p = { NULL, (float)m->in.safe_l + 16.0f, top + 9.0f, (float)(m->in.w - m->in.safe_r) - 16.0f, (float)AC_SAY_LINE, 2, 4, 0, AC_WHITE, light };
        char words[256];

        ac_say_strip(c, &m->in, top);
        ac_join_lines(words, (int)sizeof words, m->button.words);
        (void)ac_para(c, &p, words);
    }
    ac_page_top(c, &m->in, &m->top, ONLINE, ONLINE);
    if (m->said != NULL) {
        memset(&say, 0, sizeof say);
        say.said.text = m->said;
        say.said.kind = UI_SAID_SYSTEM;
        say.said.who_x = UI_NO_VALUE;
        for (i = 0; i < 4; i++) {
            if (fx_said(NULL, m->said, i, 0.0f, 0.0f, 0, 0, 0, 3, NULL)) {
                say.said.lines = i + 1;
            }
        }
        say.ask = m->ask;
        ac_say(c, &m->in, &say, ONLINE);
        m->ask = say.ask;
    }
    field_spot(&m->button.spot, &a);
    ac_page_all(&m->in, &m->panel);
    ac_hints(c, &m->in, &m->hints, ONLINE, light);
}
