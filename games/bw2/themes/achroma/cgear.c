/*
 * games/bw2/themes/achroma/cgear.c -- the C-Gear's menu: the X menu's band
 * with the C-Gear's own entries, four rows on the paper; the black side says
 * what the chosen one does, or asks before the C-Gear goes on or off.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"

#define BAND_H 147              /* from the band's top to the canvas's foot */
#define TAB_ROOM 16             /* the paper's tab over the band and room for the player's shoes, as under the X menu */
#define ROW_STEP 30.5f
#define ROW_H 28.0f
#define CUT_X (270.0f - 16.0f * AC_LEAN)        /* where the paper begins on the foot row, at 640 dots */
#define PIC_W 28                /* an entry's picture, in dots */
#define PIC_H 21
#define GREEN 0x30C860u         /* the answers' */
#define PLAIN 0xA0A0A0u         /* an entry without a colour */
#define ON_RGB  0x40F0F8u
#define OFF_RGB 0x909090u

typedef struct Band {
    EidosUiCtx *c;
    UiCgearMenu *m;
    AcSheet s;                  /* the paper */
    const AcPaper *paper;
    int light;
    float top, dx;
} Band;

/* ---- the player's own C-Gear as a picture ---- */

static u32 dot_at(const UiImage *im, int x, int y)
{
    const u8 *p = im->rgba + ((size_t)y * (size_t)im->w + (size_t)x) * 4;

    return (u32)p[0] << 16 | (u32)p[1] << 8 | p[2];
}

/* All of it in PIC_W x PIC_H dots with a black line round it, every pixel the mean of what it covers. */
static void picture_small(EidosUiCtx *c, const UiImage *im, float x, float y)
{
    const int sub = fx_sub(c), pw = PIC_W * sub, ph = PIC_H * sub, x0 = (int)(x * (float)sub), y0 = (int)(y * (float)sub);
    int i, j, a, b;

    for (j = -sub; j < ph + sub; j++) {
        fx_run_px(c, x0 - sub, x0 + pw + sub, y0 + j, AC_BLACK, 255);
    }
    for (j = 0; j < ph; j++) {
        for (i = 0; i < pw; i++) {
            const int ax = i * im->w / pw, ay = j * im->h / ph;
            int bx = (i + 1) * im->w / pw, by = (j + 1) * im->h / ph;
            u32 r = 0, g = 0, bl = 0, n;

            bx = bx > ax ? bx : ax + 1;
            by = by > ay ? by : ay + 1;
            for (b = ay; b < by; b++) {
                for (a = ax; a < bx; a++) {
                    const u32 v = dot_at(im, a, b);

                    r += v >> 16;
                    g += v >> 8 & 255u;
                    bl += v & 255u;
                }
            }
            n = (u32)((bx - ax) * (by - ay));
            fx_put_px(c, x0 + i, y0 + j, (r / n) << 16 | (g / n) << 8 | bl / n, 255);
        }
    }
}

/* The dot of a row or column of n that place `at` falls on; past its ends the picture is mirrored. */
static int mirrored(float at, int n)
{
    const int k = ((int)floorf(at) % (2 * n) + 2 * n) % (2 * n);

    return k < n ? k : 2 * n - 1 - k;
}

/* A piece of it between the words and the paper, two thirds of a dot large, its middle at (x, y).  The left side leans
 * as the paper's edge does. */
static void picture_large(const Band *b, const UiImage *im, float left, float x, float y, float y0, float y1)
{
    EidosUiCtx *c = b->c;
    const int sub = fx_sub(c), whole = sub * 2 % 3 == 0;
    const float k = (float)sub * 2.0f / 3.0f, cx = floorf(x * (float)sub), cy = floorf(y * (float)sub);
    int v, u, i;

    for (v = (int)(y0 * (float)sub); v < (int)(y1 * (float)sub); v++) {
        const float row = (float)v / (float)sub;
        const int l = (int)((left + ((float)b->s.foot - row) * AC_LEAN) * (float)sub), r = (int)((ac_edge(&b->s, row) - 1.0f) * (float)sub);

        if (ac_fine(c)) {       /* the line's left side is soft, its right one lies on the picture's first pixel */
            const float at = (left + ((float)b->s.foot - row) * AC_LEAN) * (float)sub;

            fx_put_px(c, l, v, AC_BLACK, (int)(255.0f * (1.0f - (at - (float)l))));
            fx_run_px(c, l + 1, l + sub, v, AC_BLACK, 255);
        } else {
            fx_run_px(c, l, l + sub, v, AC_BLACK, 255);
        }
        for (u = l + sub; u < r; u++) {
            u32 rd = 0, gn = 0, bl = 0;

            /* where a dot is no whole number of pixels, a pixel is the mean of four places in it */
            for (i = 0; i < (whole ? 1 : 4); i++) {
                const float px = (float)u + (whole ? 0.5f : i % 2 ? 0.75f : 0.25f), py = (float)v + (whole ? 0.5f : i / 2 ? 0.75f : 0.25f);
                const u32 q = dot_at(im, mirrored((px - cx) / k + (float)im->w / 2.0f, im->w), mirrored((py - cy) / k + (float)im->h / 2.0f, im->h));

                rd += q >> 16;
                gn += q >> 8 & 255u;
                bl += q & 255u;
            }
            fx_put_px(c, u, v, whole ? rd << 16 | gn << 8 | bl : (rd / 4) << 16 | (gn / 4) << 8 | bl / 4, 255);
        }
    }
}

/* ---- the pieces ---- */

/* "On" and "Off" behind a small lamp that stands at x; word 0: the lamp alone. */
static void state_at(const Band *b, const UiCgearEntry *e, float x, float lamp, float y, int light, int word)
{
    const u32 rgb = e->on == 1 ? ON_RGB : OFF_RGB;

    if (e->on != UI_NO_VALUE) {
        ac_box(b->c, (int)x, (int)lamp, 5, 5, rgb);
        x += 9.0f;
    }
    if (word) {
        ac_text(b->c, x, y, e->state, rgb, light, UI_FONT_LARGE, 3);
    }
}

static void set_spot(UiSpot *s, float x0, float x1, float y, float h, int upright1)
{
    s->r.x = (int)(x0 + h / 2.0f * AC_LEAN);
    s->r.y = (int)y;
    s->r.w = (int)(x1 - x0);
    s->r.h = (int)h;
    s->lean_l = AC_LEAN;
    s->lean_r = upright1 ? 0.0f : AC_LEAN;
    s->turn = 0;
}

static void draw_entry(const Band *b, int i, int chosen)
{
    EidosUiCtx *c = b->c;
    UiCgearEntry *e = &b->m->entry[i];
    const int right = i % 2, light = b->light && !chosen, off = e->off || !e->placed;
    const float y = b->top + 7.0f + (float)(i / 2) * ROW_STEP, mid = y + ROW_H / 2.0f, edge = ac_edge(&b->s, mid);
    const float x0 = edge + (right ? 171.0f : 11.0f), x1 = right ? (float)(b->m->in.w - 6) : edge + 166.0f, end = x1 - (right ? 0.0f : 6.0f);
    const float lamp = e->on != UI_NO_VALUE ? 14.0f : 0.0f, all = (e->picture != NULL ? x1 - 56.0f : end) - x0 - 22.0f;
    const float small = fx_text_w(c, e->label, UI_FONT_LARGE, 3);
    float state = e->state[0] == '\0' || e->picture != NULL ? 0.0f : fmaxf(34.0f, (float)ui_text_w(e->state, UI_FONT_LARGE) + (lamp > 0.0f ? lamp : 6.0f));
    float room = all - state;
    int font = UI_FONT_LARGE;
    AcCard k = { 0 };

    k.x0 = x0;
    k.x1 = x1;
    k.y = y;
    k.h = ROW_H;
    k.tab = e->picture != NULL ? 133.0f : 40.0f;
    k.cap = 7.0f;
    k.cap_rgb = off ? 0x707070u : e->rgb != 0 ? e->rgb : PLAIN;
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.upright1 = right;
    k.light = b->light;
    ac_card(c, &k, b->paper);
    if (small > room && state > 0.0f) {
        state = lamp;                   /* a long name leaves room for the lamp alone, or not even that */
        room = all - state;
    }
    if (small > room) {
        font = UI_FONT_MEDIUM;
    }
    if (fx_text_w(c, e->label, UI_FONT_LARGE, 4) <= room) {
        ac_text(c, x0 + 18.0f, mid - 9.0f, e->label, off ? 0x909090u : AC_WHITE, light, UI_FONT_LARGE, 4);
    } else {
        ac_text(c, x0 + 18.0f, mid - 6.0f, e->label, off ? 0x909090u : AC_WHITE, light, font, 3);
    }
    if (state > 0.0f) {
        state_at(b, e, end - state, floorf(mid), mid - 5.0f, light, state > lamp);
    }
    if (e->picture != NULL) {
        picture_small(c, e->picture, x1 - 50.0f, mid - 10.4f);
    }
    set_spot(&e->spot, x0, x1, y, ROW_H, right);
}

/* What the chosen entry does. */
static void draw_words(const Band *b)
{
    EidosUiCtx *c = b->c;
    const UiCgearMenu *m = b->m;
    const UiCgearEntry *e = &m->entry[m->cur];
    const float x = (float)m->in.safe_l + 14.0f, foot = (float)(m->in.h - AC_FOOT_H(m->in.large_bars) - 1);
    const float left = 71.0f + b->dx;
    AcPara p = { 0 };
    float w;
    int thirds;

    if (e->picture != NULL) {
        picture_large(b, e->picture, left, 200.0f + b->dx, (b->top + 4.0f + foot) / 2.0f, b->top + 4.0f, foot);
    }
    thirds = ac_size_for(c, e->label, (e->picture != NULL ? left + 40.0f : 200.0f + b->dx) - x, 4);
    ac_text(c, x, b->top + (thirds == 4 ? 9.0f : 12.0f), e->label, AC_WHITE, b->light, UI_FONT_LARGE, thirds);
    w = fx_text_w(c, e->label, UI_FONT_LARGE, thirds);
    if (e->state[0] != '\0') {
        state_at(b, e, floorf(x + w + 12.0f), b->top + 17.0f, b->top + 12.0f, b->light, 1);
    }
    p.x = x;
    p.y = b->top + 32.0f;
    p.right = (e->picture != NULL ? 106.0f : 262.0f) + b->dx;
    p.step = 15.0f;
    p.max = 6;
    p.thirds = 3;
    p.rgb = AC_WHITE;
    p.light = b->light;
    ac_para(c, &p, m->words);
}

/* The question in the black with its answers under it. */
static void draw_question(const Band *b)
{
    EidosUiCtx *c = b->c;
    UiAnswers *a = &b->m->ask;
    const float left = (float)b->m->in.safe_l + 16.0f, y = b->top + 77.0f;
    const float step = a->n > 2 ? 260.0f / (float)a->n : 130.0f;
    AcPara p = { 0 };
    int i;

    p.x = left - 2.0f;
    p.y = b->top + 12.0f;
    p.right = 286.0f + b->dx;
    p.step = 20.0f;
    p.max = 3;
    p.thirds = 4;
    p.rgb = AC_WHITE;
    p.light = b->light;
    ac_para(c, &p, b->m->question);
    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float x0 = left + (float)i * step, x1 = x0 + step - 6.0f;
        const int thirds = ac_size_for(c, a->label[i], step - 40.0f, 4);
        AcCard k = { 0 };

        k.x0 = x0;
        k.x1 = x1;
        k.y = y;
        k.h = 32.0f;
        k.tab = 54.0f;
        k.cap = 7.0f;
        k.cap_rgb = GREEN;
        k.paint = chosen ? AC_PARTY_CHOSEN : AC_REST;
        k.light = b->light;
        k.flash = chosen && a->press_age < 4u ? 255 : 0;
        ac_card(c, &k, b->paper);
        ac_text(c, (x0 + x1 - fx_text_w(c, a->label[i], UI_FONT_LARGE, thirds)) / 2.0f, y + (thirds == 4 ? 9.0f : 11.0f), a->label[i], AC_WHITE,
                b->light && !chosen, UI_FONT_LARGE, thirds);
        set_spot(&a->spot[i], x0, x1, y, 32.0f, 0);
    }
    memset(&a->up, 0, sizeof a->up);
    memset(&a->down, 0, sizeof a->down);
    memset(&a->panel, 0, sizeof a->panel);
}

/* "Warning!" and its lines on the paper: the game's own breaks where they have room. */
static void draw_warning(const Band *b)
{
    EidosUiCtx *c = b->c;
    const char *s = b->m->warning;
    const u32 red = b->light ? 0xD02020u : 0xF85858u;
    float y = b->top + 12.0f;
    char line[8][96];
    int n = 0, k = 0, fits = 1, i;

    for (; *s != '\0' && n < 8; s++) {
        if (*s == '\n') {
            line[n++][k] = '\0';
            k = 0;
        } else if (k < 95) {
            line[n][k++] = *s;
        }
    }
    if (n < 8 && k > 0) {
        line[n++][k] = '\0';
    }
    if (n == 0) {
        return;
    }
    fx_text(c, ac_floor(c, ac_edge(&b->s, y + 8.0f) + 18.0f), y, line[0], red, (s32)b->paper->ink_shadow, UI_FONT_LARGE, 4);
    y += 22.0f;
    for (i = 1; i < n; i++) {
        fits &= n <= 5 && ac_edge(&b->s, y + (float)(i - 1) * 21.0f) + 18.0f + fx_text_w(c, line[i], UI_FONT_LARGE, 4) < (float)(b->m->in.w - 6);
    }
    if (fits) {
        for (i = 1; i < n; i++, y += 21.0f) {
            ac_ink(c, b->paper, ac_edge(&b->s, y + 10.0f) + 18.0f, y, line[i], UI_FONT_LARGE, 4);
        }
    } else {
        for (i = 1; i < n; i++, y += 13.0f) {
            ac_ink(c, b->paper, ac_edge(&b->s, y + 7.0f) + 18.0f, y, line[i], UI_FONT_LARGE, 3);
        }
    }
}

/* ---- the page ---- */

void ac_cgear(EidosUiCtx *c, UiCgearMenu *m)
{
    const int look = m->in.look, light = look == AC_LOOK_WHITE2, down = m->shows ? 0 : ac_band_down(&m->in);
    const int cur = !m->shows && m->cur >= 0 && m->cur < m->n ? m->cur : -1;
    const int asks = m->question[0] != '\0', warns = asks && m->warning[0] != '\0';
    Band b = { 0 };
    AcSheet black = { 0 };
    int i;

    m->way = 7;
    m->foot = m->in.h;
    if (down == AC_BAND_GONE) {
        return;
    }
    if (m->in.closing == UI_NEVER) {
        ui_fill(c, 0, 0, m->in.w, m->in.h, UI_RAW(0x000000u), 85);  /* as under the X menu */
    }
    b.c = c;
    b.m = m;
    b.light = light;
    b.paper = &ac_paper_menu[look];
    b.dx = (float)(m->in.w - 640);
    b.top = (float)(m->in.h - BAND_H - (m->in.large_bars ? 10 : 0));
    if (!m->shows) {
        ui_page_world_foot((int)b.top - TAB_ROOM + down);
    }
    ui_push(c, 0, down, NULL);
    black.x = -90.0f;
    black.y = b.top;
    black.foot = m->in.h;
    black.light = light;
    black.edge = AC_WHITE;
    ac_sheet(c, &black, &ac_paper);
    b.s.x = CUT_X + b.dx;
    b.s.y = b.top;
    b.s.foot = m->in.h;
    b.s.tab = 92.0f;
    b.s.paper = 1;
    b.s.light = light;
    b.s.edge = warns || cur < 0 || m->entry[cur].rgb == 0 ? PLAIN : m->entry[cur].rgb;
    ac_sheet(c, &b.s, b.paper);
    if (asks) {
        draw_question(&b);
    } else if (cur >= 0) {
        draw_words(&b);
    }
    if (warns) {
        draw_warning(&b);
    } else {
        for (i = 0; i < m->n; i++) {
            draw_entry(&b, i, i == cur);
        }
    }
    if (!m->shows) {
        ac_hints(c, &m->in, &m->hints, 0, light);
    }
    ui_pop(c, 0, down, NULL);
}
