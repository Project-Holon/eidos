/*
 * games/bw2/themes/achroma/rows.c -- what the pages of the party, the
 * summary and the Bag share: list rows, dark panels, folder cards, slanted
 * text, type labels, and a Pokemon that stands free on the page.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "type_icons.h"
#include "ui_lang.h"

/* ---- grounds ---- */

/* The navy grid of the party and the summary (White 2's is pale). */
void ac_grid(EidosUiCtx *c, const UiPageIn *in)
{
    static const u32 col[2][3] = { { 0x101820u, 0x182028u, 0x303840u }, { 0xCCD4DEu, 0xC0C8D4u, 0xA8B0C0u } };
    const u32 *q = col[in->look == AC_LOOK_WHITE2];
    int i;

    ac_box(c, 0, 0, in->w, in->h, q[0]);
    for (i = 0; i < in->w; i += 8) {
        ac_box(c, i, 0, 1, in->h, q[1]);
    }
    for (i = 0; i < in->h; i += 8) {
        ac_box(c, 0, i, in->w, 1, q[1]);
    }
    for (i = 0; i < in->w; i += 32) {
        ac_box(c, i, 0, 1, in->h, q[2]);
    }
    for (i = 0; i < in->h; i += 32) {
        ac_box(c, 0, i, in->w, 1, q[2]);
    }
}

void ac_page_all(const UiPageIn *in, UiSpot *panel)
{
    memset(panel, 0, sizeof *panel);
    panel->r.w = in->w;
    panel->r.h = in->h;
}

float ac_foot_row(const UiPageIn *in, float row)
{
    return in->large_bars && row > (float)(in->h - AC_FOOT_H(1) - 21) ? (float)(in->h - AC_FOOT_H(1) - 21) : row;
}

AcSheet ac_page_sheet(const UiPageIn *in, float x, u32 rgb)
{
    AcSheet s = { 0 };

    s.x = x + (float)(in->w - 640);
    s.y = -20.0f;
    s.foot = 360;
    s.paper = 1;
    s.light = in->look == AC_LOOK_WHITE2;
    s.edge = rgb;
    return s;
}

/* ---- pieces on the paper ---- */

void ac_slab(EidosUiCtx *c, float x, float y, float w, float h, u32 rgb)
{
    const FxPoint p[4] = { { x + h * AC_LEAN, y }, { x + w + h * AC_LEAN, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, rgb, rgb, 255, 0);
}

/* From the sheet's edge to the canvas's right end, between two rows. */
static void across_paper(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float y0, float y1, float off, u32 top, u32 low, int a, int carbon)
{
    const float r = (float)in->w;
    const FxPoint p[4] = { { ac_edge(s, y0) + off, y0 }, { r, y0 }, { r, y1 }, { ac_edge(s, y1) + off, y1 } };

    ac_shape(c, p, 4, top, low, a, carbon);
}

void ac_shade(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float y0, float y1)
{
    across_paper(c, s, in, y0, y1, 9.0f, 0, 0, 18, 0);
}

void ac_panel(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float y0, float y1, float off)
{
    const int light = s->light;

    across_paper(c, s, in, y0, y1, off, light ? 0xD0D0C8u : 0x383838u, light ? 0xC0C0B8u : 0x282828u, 255, !light);
}

static void lean_box(EidosUiCtx *c, float x0, float x1, float y, float h, float from, float to, u32 top, u32 low, int alpha, int carbon)
{
    const FxPoint p[4] = {
        { x0 - from * AC_LEAN, y + from }, { x1 - from * AC_LEAN, y + from }, { x1 - (h - to) * AC_LEAN, y + h - to }, { x0 - (h - to) * AC_LEAN, y + h - to },
    };

    ac_shape(c, p, 4, top, low, alpha, carbon);
}

float ac_row(EidosUiCtx *c, const AcRow *k)
{
    const float x0 = k->x, y = k->y, h = k->h, run = k->run, flash = k->flash;
    const float x = x0 - 7.0f * run, e = x0 + k->tooth + (k->far - x0 - k->tooth) * run;
    const u32 rim = ac_mix(0x808080u, AC_WHITE, run), rgb = k->rgb;

    if (run > 0.0f) {
        const FxPoint p[4] = {
            { x + 3.0f - 3.0f * AC_LEAN, y + 3.0f },
            { e + 3.0f - 3.0f * AC_LEAN, y + 3.0f },
            { e + 3.0f - (h + 3.0f) * AC_LEAN, y + h + 3.0f },
            { x + 3.0f - (h + 3.0f) * AC_LEAN, y + h + 3.0f },
        };

        ac_shape(c, p, 4, 0x101018u, 0x101018u, 89, 0);
    }
    lean_box(c, x, e, y, h, 0.0f, 0.0f, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x + 1.5f, e - 1.5f, y, h, 1.0f, 1.0f, rim, rim, 255, 0);
    lean_box(c, x + 1.5f, e - 3.0f, y, h, 2.0f, 2.0f, AC_BLACK, AC_BLACK, 255, 0);
    lean_box(c, x + 1.5f, e - 4.5f, y, h, 3.0f, 3.0f, ac_mix(0x303030u, rgb, flash), ac_mix(0x202020u, ac_mix(rgb, 0u, 0.3f), flash), 255,
             flash < 0.5f);
    lean_box(c, x + 1.5f, x0 + k->cap, y, h, 1.0f, 1.0f, AC_CAP_TOP(rgb), AC_CAP_LOW(rgb), 255, 0);
    return e - h / 2.0f * AC_LEAN;
}

float ac_list_row(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, float h, float tooth, float run, u32 rgb, UiSpot *spot)
{
    const float y = my - h / 2.0f;
    const AcRow k = { ac_edge(s, y), y, h, tooth, 8.0f, (float)(in->w + 50), run, 0.0f, rgb };

    if (spot != NULL) {
        memset(spot, 0, sizeof *spot);
        spot->r.x = (int)k.x;
        spot->r.y = (int)y;
        spot->r.w = in->w - spot->r.x;
        spot->r.h = (int)h;
        spot->lean_l = AC_LEAN;
    }
    return ac_row(c, &k);
}

void ac_row_text(EidosUiCtx *c, const AcPaper *paper, float end, float my, float x, float y, const char *utf8, int thirds)
{
    fx_clip_left(c, end, my, 0.0f, 0.0f);
    ac_ink(c, paper, x, y, utf8, UI_FONT_LARGE, thirds);
    fx_clip_open(c);
    fx_clip_right(c, end, my, 0.0f, 0.0f);
    ac_text(c, x, y, utf8, AC_WHITE, 0, UI_FONT_LARGE, thirds);
    fx_clip_open(c);
}

void ac_fit(EidosUiCtx *c, float edge, float row, float my, float tooth, float cap, const UiImage *im)
{
    int x, y, y0, y1 = -1, top;
    float l = 1e9f, r = 1e9f;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    y0 = im->h;
#define SOLID(x, y) (im->rgba[((y) * im->w + (x)) * 4 + 3] != 0)
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (SOLID(x, y)) {
                y0 = y < y0 ? y : y0;
                y1 = y;
            }
        }
    }
    top = (int)floorf(my - (float)(y0 + y1 + 1) / 2.0f + 0.5f);
    for (y = y0; y <= y1; y++) {
        const float e = edge + (row - ((float)(top + y) + 0.5f)) * AC_LEAN;

        for (x = 0; x < im->w; x++) {
            if (SOLID(x, y)) {
                l = fminf(l, (float)x - (e + cap));
                r = fminf(r, e + tooth - 4.5f - (float)(x + 1));
            }
        }
    }
#undef SOLID
    if (y1 >= 0) {
        fx_image(c, floorf((r - l) / 2.0f + 0.5f), (float)top, im, 3, 255, 0, 0);
    }
}

float ac_folder(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, float h, float tab, int chosen, u32 rgb, const UiImage *icon,
                UiSpot *spot)
{
    const float x = ac_line_card(c, s, &ac_paper, in, my, h, tab, chosen, rgb, spot);

    ac_fit(c, x, my, my + 1.0f, tab + 2.0f, 7.0f, icon);
    return x;
}

void ac_pair(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, UiPageButton *const b[2], u32 rgb)
{
    const int n = b[1] != NULL && b[1]->shown ? 2 : 1;
    const float first = ac_edge(s, my) + 14.0f, end = (float)(in->w - 6), half = n == 1 ? end - first : (end - first - 6.0f) / 2.0f;
    int i;

    for (i = 0; i < n; i++) {
        AcCard k = { 0 };
        const int light = s->light && !b[i]->lit;
        int thirds = 4;

        k.x0 = first + (float)i * (half + 6.0f);
        k.x1 = i == n - 1 ? end : k.x0 + half;
        k.y = my - 18.0f;
        k.h = 36.0f;
        k.tab = 54.0f;
        k.cap = 8.0f;
        k.cap_rgb = b[i]->off ? 0x808080u : rgb;
        k.paint = b[i]->lit ? AC_PARTY_CHOSEN : AC_REST;
        k.upright1 = i == n - 1;
        k.light = s->light;
        ac_card(c, &k, &ac_paper);
        if (fx_text_w(c, b[i]->label, UI_FONT_LARGE, 4) > k.x1 - k.x0 - 36.0f) {
            thirds = 3;
        }
        ac_text(c, (k.x0 + k.x1) / 2.0f - fx_text_w(c, b[i]->label, UI_FONT_LARGE, thirds) / 2.0f + 3.0f, my - (thirds == 4 ? 7.0f : 5.0f),
                b[i]->label, b[i]->off ? 0x909090u : AC_WHITE, light, UI_FONT_LARGE, thirds);
        memset(&b[i]->spot, 0, sizeof b[i]->spot);
        b[i]->spot.r.x = (int)(k.x0 + 18.0f * AC_LEAN);
        b[i]->spot.r.y = (int)k.y;
        b[i]->spot.r.w = (int)(k.x1 - k.x0 - (k.upright1 ? 18.0f * AC_LEAN : 0.0f));
        b[i]->spot.r.h = 36;
        b[i]->spot.lean_l = AC_LEAN;
        b[i]->spot.lean_r = k.upright1 ? 0.0f : AC_LEAN;
    }
}

void ac_tag(EidosUiCtx *c, float y, float h, float end, int light)
{
    int i;

    for (i = 0; i < 4; i++) {
        const u32 col[4] = { AC_BLACK, AC_WHITE, AC_BLACK, light ? 0xF0F0E8u : 0x282828u };
        const float n = (float)i, d = (h / 2.0f - n) * AC_LEAN;
        const FxPoint p[4] = { { -4.0f, y + n }, { end + d - n, y + n }, { end - d - n, y + h - n }, { -4.0f, y + h - n } };

        ac_shape(c, p, 4, col[i], i == 3 ? (light ? 0xE0E0D8u : 0x202020u) : col[i], 255, i == 3 && !light);
    }
}

/* ---- how many ---- */

#define AMOUNT_L 60.0f          /* the card's ends, from the sheet's edge and the canvas's right end */
#define AMOUNT_R 50.0f

void ac_amount_card(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, float my, int amount, int still)
{
    const float a = ac_edge(s, my) + AMOUNT_L, z = (float)(in->w - in->safe_r) - AMOUNT_R, mid = (a + z) / 2.0f;
    AcCard k = { 0 };
    char t[24];

    k.x0 = a;
    k.x1 = z;
    k.y = my - 23.0f;
    k.h = 46.0f;
    k.paint = still ? AC_REST : AC_CHOSEN;
    k.light = s->light;
    ac_card(c, &k, &ac_paper);
    snprintf(t, sizeof t, "x %d", amount);
    ac_text(c, floorf(mid - fx_text_w(c, t, UI_FONT_LARGE, 9) / 2.0f), my - 24.0f, t, AC_WHITE, still && s->light, UI_FONT_LARGE, 9);
    if (!still) {
        ac_arrow(c, a + 22.0f, my, 7.0f, 2, AC_WHITE);
        ac_arrow(c, z - 22.0f, my, 7.0f, 3, AC_WHITE);
        ac_arrow(c, mid, my - 28.0f, 5.0f, 0, 0x404040u);
        ac_arrow(c, mid, my + 29.0f, 5.0f, 1, 0x404040u);
        ac_ink(c, &ac_paper, a - 22.0f, my - 7.0f, "-10", UI_FONT_LARGE, 3);
        ac_ink(c, &ac_paper, z + 14.0f, my - 7.0f, "+10", UI_FONT_LARGE, 3);
    }
}

void ac_amount_spots(const AcSheet *s, const UiPageIn *in, float my, UiSpot *less, UiSpot *more)
{
    less->r.x = (int)(ac_edge(s, my) + AMOUNT_L) + 6;
    more->r.x = (int)((float)(in->w - in->safe_r) - AMOUNT_R) - 40;
    less->r.y = more->r.y = (int)my - 22;
    less->r.w = more->r.w = 34;
    less->r.h = more->r.h = 44;
}

/* ---- words ---- */

int ac_size_for(const EidosUiCtx *c, const char *utf8, float room, int thirds)
{
    while (thirds > 3 && fx_text_w(c, utf8, UI_FONT_LARGE, thirds) > room) {
        thirds--;
        thirds = thirds == 5 ? 4 : thirds;
    }
    return thirds;
}

int ac_words_size(const EidosUiCtx *c, const char *utf8, float room, int thirds)
{
    const char *s = utf8;
    char word[96];

    while (*s != '\0') {
        const size_t n = strcspn(s, " \n");

        snprintf(word, sizeof word, "%.*s", (int)n, s);
        thirds = ac_size_for(c, word, room, thirds);
        s += n;
        s += strspn(s, " \n");
    }
    return thirds;
}

void ac_ink_in(EidosUiCtx *c, float x, float y, const char *utf8, u32 rgb, int thirds)
{
    x = thirds == 3 ? floorf(x) : ac_floor(c, x);
    y = thirds == 3 ? floorf(y) : ac_floor(c, y);
    fx_text(c, x, y, utf8, rgb, (s32)ac_paper.ink_shadow, UI_FONT_LARGE, thirds);
}

void ac_text_right(EidosUiCtx *c, float right, float y, const char *utf8, u32 rgb, int light, int thirds)
{
    ac_text(c, right - fx_text_w(c, utf8, UI_FONT_LARGE, thirds), y, utf8, rgb, light, UI_FONT_LARGE, thirds);
}

void ac_ink_right(EidosUiCtx *c, float right, float y, const char *utf8, int thirds)
{
    ac_ink(c, &ac_paper, right - fx_text_w(c, utf8, UI_FONT_LARGE, thirds), y, utf8, UI_FONT_LARGE, thirds);
}

typedef struct FirstLine {
    const char *start;
    int len, n;
} FirstLine;

static void first_line(void *user, const char *line, int len)
{
    FirstLine *f = (FirstLine *)user;

    if (f->n++ == 0) {
        f->start = line;
        f->len = len;
    }
}

/* c NULL is not allowed; draw 0: only counted. */
static int para_lines(EidosUiCtx *c, const AcPara *p, const char *s, int thirds, float step, float gap, int draw)
{
    float down = 0.0f;
    int n = 0;

    while (*s != '\0' && n < 24) {
        const float y = p->y + (float)n * step + (down += n > 0 && s[0] == '\n' && s[1] == '\n' ? gap : 0.0f);
        const float x = p->edge != NULL ? ac_edge(p->edge, y + 9.0f) + p->x : p->x;
        FirstLine f = { NULL, 0, 0 };
        char t[256];

        (void)ui_wrap(s, (int)((p->right - x) / fx_dot(c, thirds)), UI_FONT_LARGE, first_line, &f);
        if (f.start == NULL) {
            break;
        }
        snprintf(t, sizeof t, "%.*s", f.len, f.start);
        if (draw && p->ink && p->rgb != 0) {
            ac_ink_in(c, x, y, t, p->rgb, thirds);
        } else if (draw && p->ink) {
            ac_ink(c, &ac_paper, x, y, t, UI_FONT_LARGE, thirds);
        } else if (draw) {
            ac_text(c, x, y, t, p->rgb, p->light, UI_FONT_LARGE, thirds);
        }
        s = f.start + f.len;
        n++;
    }
    return n;
}

int ac_paras(EidosUiCtx *c, const AcPara *p, float gap, const char *utf8)
{
    int thirds = p->thirds;
    float step = p->step;

    if (thirds > 3 && para_lines(c, p, utf8, thirds, step, gap, 0) > p->max) {
        thirds = 3;
        step = fmaxf(12.0f, floorf(step * 0.75f));
    }
    return para_lines(c, p, utf8, thirds, step, gap, 1);
}

int ac_para(EidosUiCtx *c, const AcPara *p, const char *utf8)
{
    return ac_paras(c, p, 0.0f, utf8);
}

/* ---- the game's labels ---- */

u32 ac_type_rgb(int type)
{
    static const u32 col[17] = {
        0xA8B0C0u, 0xC05810u, 0x90A8F0u, 0xA048A0u, 0xD8B048u, 0xB8A038u, 0xA8B820u, 0x7058A0u, 0xA0A8B8u,
        0xF85828u, 0x4890F0u, 0x68C830u, 0xF8C028u, 0xF85888u, 0x78D0E0u, 0x7058F8u, 0x705848u,
    };

    u32 rgb;

    return type >= 17 && bw_type_ui_color((u32)type, &rgb) ? rgb : type >= 0 && type < 17 ? col[type] : col[0];
}

static void label(EidosUiCtx *c, const char *name, float x, float y)
{
    const UiImage *im = ac_picture(name);

    if (im != NULL) {
        fx_image(c, floorf(x), floorf(y), im, 3, 255, 0, 0);
    }
}

void ac_type(EidosUiCtx *c, float x, float y, int type)
{
    char name[16];

    if (type >= 0 && type != UI_TYPE_UNKNOWN) {
        snprintf(name, sizeof name, "type-%d", type);
        label(c, name, x, y);
    }
}

void ac_kind(EidosUiCtx *c, float x, float y, int kind)
{
    static const char *const name[3] = { "kind-physical", "kind-special", "kind-status" };

    if (kind >= 0 && kind < 3) {
        label(c, name[kind], x, y);
    }
}

void ac_number(char *t, size_t n, int v)
{
    if (v == UI_NO_VALUE) {
        snprintf(t, n, "---");
    } else {
        snprintf(t, n, "%d", v);
    }
}

/* ---- a Pokemon that stands free ---- */

static u16 front_species(const UiPageMon *m)
{
    return m->egg ? (u16)(m->species == 490 ? 651 : 650) : (u16)m->species;     /* the Egg's own pictures */
}

void ac_mon(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t)
{
    (void)fx_mon(c, x, foot, front_species(m), m->egg ? 0 : (u8)m->form, m->gender, m->shiny, t, 6, 0, 0, NULL);
}

#define SHADE_W 256

void ac_mon_shadow_at(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t, int thirds)
{
    int dx, dy, w, h, y, i, j;
    const UiImage *im = ui_mon_front_form_stand(front_species(m), m->egg ? 0 : (u8)m->form, m->gender, m->shiny, t, &dx, &dy, &w, &h);
    const int k = fx_px(c, thirds), sub = fx_sub(c), ground = (int)(foot * (float)sub), left = (int)(x * (float)sub) + dx * k;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    /* the picture laid flat: a quarter of its height, leaning to the right; every place gets it once */
    for (y = ground - (im->h * k) / 4 - k; y < ground; y++) {
        u8 on[SHADE_W];
        int from = -1;

        memset(on, 0, sizeof on);
        for (j = 0; j < im->h; j++) {
            const int up = -(dy + j + 1) * k, row = ground - up / 4 - k, over = up * 5 / 8 / k;

            if (up < 0 || y < row || y >= row + k) {
                continue;
            }
            for (i = 0; i < im->w && i + over < SHADE_W; i++) {
                on[i + over] |= im->rgba[(j * im->w + i) * 4 + 3] != 0;
            }
        }
        for (i = 0; i <= SHADE_W; i++) {
            const int lit = i < SHADE_W && on[i];

            if (lit && from < 0) {
                from = i;
            } else if (!lit && from >= 0) {
                fx_run_px(c, left + from * k, left + i * k, y, 0x000008u, 128);
                from = -1;
            }
        }
    }
}

void ac_mon_shadow(EidosUiCtx *c, const UiPageMon *m, float x, float foot, u32 t)
{
    ac_mon_shadow_at(c, m, x, foot, t, 6);
}

/* ---- a Pokemon and its moves: the summary, a new move, the Move Reminder ---- */

/* The game's slanted light behind the Pokemon. */
static void slant_light(EidosUiCtx *c, const UiPageIn *in, float dx)
{
    static const float stop[4] = { 8.0f, 18.0f, 118.0f, 128.0f };
    int y;

    for (y = 0; ac_fine(c) && y < 3; y++) {
        const float top = 360.0f * AC_LEAN + dx / 2.0f, foot = (360.0f - (float)in->h) * AC_LEAN + dx / 2.0f;
        const FxPoint p[4] = { { top + stop[y], 0.0f }, { top + stop[y + 1], 0.0f }, { foot + stop[y + 1], (float)in->h }, { foot + stop[y], (float)in->h } };

        ac_shape(c, p, 4, AC_WHITE, AC_WHITE, y == 1 ? 31 : 15, 0);
    }
    for (y = ac_fine(c) ? in->h : 0; y < in->h; y++) {
        const float x = (360.0f - (float)y) * AC_LEAN + dx / 2.0f;
        const int from[5] = { (int)floorf(x + 8.0f) + 1, (int)ceilf(x + 18.0f), (int)floorf(x + 118.0f) + 1, (int)ceilf(x + 128.0f), 0 };
        const int sub = fx_sub(c);
        int i, j;

        for (i = 0; i < 3; i++) {
            for (j = 0; j < sub; j++) {
                fx_run_px(c, from[i] * sub, from[i + 1] * sub, y * sub + j, AC_WHITE, i == 1 ? 31 : 15);
            }
        }
    }
}

void ac_mon_side(EidosUiCtx *c, const UiPageIn *in, float strip, int light)
{
    AcSheet s = { 0 };

    ac_grid(c, in);
    slant_light(c, in, (float)(in->w - 640));
    s.x = -90.0f;
    s.y = strip;
    s.foot = 360;
    s.light = light;
    s.edge = light ? AC_WHITE : 0x585858u;
    s.inner = light ? 0 : 0x303030u;
    ac_sheet(c, &s, &ac_paper);
}

float ac_strip_end(const AcSheet *s, float y)
{
    return s->x - 10.0f + (AC_PANEL_FOOT - y) * AC_LEAN;
}

void ac_mon_asks(EidosUiCtx *c, const UiPageIn *in, const AcSheet *s, const UiPageMon *q, float strip, const char *question)
{
    const float x = (float)in->safe_l + 14.0f, y = strip + 7.0f;
    const AcPara say = { NULL, x, y + 27.0f, ac_strip_end(s, y + 66.0f) + 2.0f, 19.0f, 3, 4, 0, AC_WHITE, s->light };
    float room;
    int thirds;
    char t[32];

    snprintf(t, sizeof t, ui_tr("Lv.%d"), q->level);
    room = ac_strip_end(s, y) - 4.0f - x - (float)(q->egg ? 0 : fx_text_w(c, t, UI_FONT_LARGE, 4)) - 26.0f;
    thirds = ac_size_for(c, q->name, room, 6);
    ac_text(c, x, y + (thirds == 6 ? 0.0f : 4.0f), q->name, AC_WHITE, s->light, UI_FONT_LARGE, thirds);
    if (!q->egg && q->gender < 2) {
        const UiImage *im = ac_picture(q->gender == 0 ? "sex-male" : "sex-female");

        if (im != NULL) {
            fx_image(c, floorf(x + fx_text_w(c, q->name, UI_FONT_LARGE, thirds) + 6.0f), y + 4.0f, im, 3, 255, 0, 0);
        }
    }
    if (!q->egg) {
        ac_text_right(c, ac_strip_end(s, y) - 4.0f, y + 4.0f, t, AC_WHITE, s->light, 4);
    }
    ac_para(c, &say, question);
}

void ac_move_row(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, const AcMoveRow *k)
{
    UiPageMove *v = k->move;
    const float right = (float)(in->w - in->safe_r - 8), my = k->y, e = ac_edge(s, my), x = e + 100.0f, y = my - 7.0f, pp = right - 60.0f;
    float end;
    int thirds;
    char t[16];

    memset(&v->spot, 0, sizeof v->spot);
    if (!v->there) {
        return;
    }
    end = ac_list_row(c, s, in, my, 32.0f, 86.0f, k->run, k->held ? 0xF8D840u : ac_type_rgb(v->type),
                      &v->spot);
    ac_type(c, e + 14.0f, my - 8.0f, v->type);
    ac_kind(c, e + 48.0f, my - 8.0f, v->kind);
    thirds = ac_size_for(c, v->name, pp - 8.0f - (k->newest ? 48.0f : 0.0f) - x, 6);
    if (thirds == 6) {
        ac_row_text(c, &ac_paper, end, my, floorf(x), floorf(my - 14.0f), v->name, 6);
    } else {
        ac_row_text(c, &ac_paper, end, my, x, my - (thirds == 4 ? 10.0f : 7.0f), v->name, thirds);
    }
    snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
    if (k->run > 0.0f) {
        ac_text(c, pp, y, ui_tr("PP"), 0xB0B0B0u, 0, UI_FONT_LARGE, 3);
        ac_text_right(c, right, y, t, AC_WHITE, 0, 3);
    } else {
        ac_ink(c, &ac_paper, pp, y, ui_tr("PP"), UI_FONT_LARGE, 3);
        ac_ink_right(c, right, y, t, 3);
    }
    if (k->newest) {
        const char *word = ui_tr("NEW");
        const float w = (float)ui_text_w(word, UI_FONT_LARGE) + 13.0f, a = pp - 46.0f, top = my - 8.0f;
        const FxPoint q[4] = { { a + 16.0f * AC_LEAN, top }, { a + w + 16.0f * AC_LEAN, top }, { a + w, top + 16.0f }, { a, top + 16.0f } };

        ac_shape(c, q, 4, 0xF8C028u, ac_mix(0xF8C028u, 0u, 0.25f), 255, 0);
        fx_text(c, floorf(a + 10.0f), floorf(top + 1.0f), word, AC_INK, -1, UI_FONT_LARGE, 3);
    }
}

void ac_move_facts(EidosUiCtx *c, const AcSheet *s, const UiPageIn *in, const AcMoveFacts *f)
{
    const UiPageMove *v = f->move;
    const float y = f->y, right = (float)(in->w - in->safe_r - 8);
    const float bottom = in->h > 372 ? (float)in->h : AC_PANEL_FOOT, first = f->first;
    const AcPara words = { s, 16.35f, y + f->words, right - 14.0f, f->step, f->max, 4, 0, AC_WHITE, s->light };
    float x = ac_edge(s, y + first + 11.0f + (first == 12.0f ? 1.0f : 0.0f)) + 16.0f, at;
    char t[16];

    ac_panel(c, s, in, y, bottom, 7.0f);
    if (v == NULL || !v->there) {
        return;
    }
    ac_text(c, x, y + first, f->power, 0xA8B8D8u, s->light, UI_FONT_LARGE, 3);
    at = x + fmaxf(42.0f, (float)ui_text_w(f->power, UI_FONT_LARGE) + 8.0f);
    ac_number(t, sizeof t, v->power);
    ac_text(c, at, y + first - 3.0f, t, AC_WHITE, s->light, UI_FONT_LARGE, 4);
    x = at + 60.0f;
    ac_text(c, x, y + first, f->accuracy, 0xA8B8D8u, s->light, UI_FONT_LARGE, 3);
    at = x + fmaxf(58.0f, (float)ui_text_w(f->accuracy, UI_FONT_LARGE) + 8.0f);
    ac_number(t, sizeof t, v->accuracy);
    ac_text(c, at, y + first - 3.0f, t, AC_WHITE, s->light, UI_FONT_LARGE, 4);
    ac_para(c, &words, f->refusal[0] != '\0' ? f->refusal : v->text);
}
