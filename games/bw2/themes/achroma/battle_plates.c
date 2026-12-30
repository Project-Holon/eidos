/*
 * games/bw2/themes/achroma/battle_plates.c -- the battle's HP plates, the
 * balls and an Ability that shows itself: steel blades with a black line, as
 * the game's own.
 */
#include <stdio.h>

#include "battle.h"
#include "theme.h"
#include "type_icons.h"

/* The steel of the two versions, White 2's light and Black 2's dark. */
typedef struct Steel {
    u32 a, b;                   /* the checker */
    u32 shadow;
    u32 exp, empty;             /* the darker stripe of the experience, the empty track */
} Steel;

static const Steel k_steel[2] = {
    { 0x303030u, 0x181818u, 0x485050u, 0x007898u, 0x989098u },
    { 0xC0C0C0u, 0xA8A8A8u, 0x303028u, 0x006898u, 0x9898A0u },
};

/* A blade's ends, a row each: how far the line stands in from the left and from the right, and how far the shadow
 * does at the right (two rows more; -1: none on that row). */
typedef struct Blade {
    int n;
    const s8 *l, *r, *sh;
    float tip[2][4];            /* the same as lines, left and right: in at the top, the tip's row, in at the tip, in at the foot */
} Blade;

static const s8 k_foe_l[9] = { 2, 1, 1, 0, 0, 1, 2, 3, 4 }, k_foe_r[9] = { 3, 2, 1, 1, 2, 2, 3, 3, 4 };
static const s8 k_foe_s[11] = { -1, -1, -1, -1, 1, 0, 0, 1, 1, 2, 2 };
static const s8 k_own_l[13] = { 3, 2, 2, 1, 1, 0, 0, 1, 2, 3, 4, 5, 6 };
static const s8 k_own_r[13] = { 5, 4, 3, 2, 1, 1, 2, 2, 3, 3, 4, 4, 5 };
static const s8 k_own_s[15] = { -1, -1, -1, -1, -1, -1, 1, 0, 0, 1, 1, 2, 2, 3, 3 };
static const Blade k_foe = { 9, k_foe_l, k_foe_r, k_foe_s, { { 2.0f, 4.0f, 0.0f, 4.5f }, { 3.2f, 3.0f, 0.8f, 4.3f } } };
static const Blade k_own = { 13, k_own_l, k_own_r, k_own_s, { { 3.0f, 6.0f, 0.0f, 6.5f }, { 5.5f, 5.0f, 0.8f, 5.2f } } };

/* The widths the game draws them with; ours are longer. */
#define FOE_W 104
#define OWN_W 114

u32 btl_type_rgb(int type)
{
    static const u32 rgb[17] = {
        0xA8B0C0u, 0xC05810u, 0x90A8F0u, 0xA048A0u, 0xD8B048u, 0xB8A038u, 0xA8B820u, 0x7058A0u, 0xA0A8B8u,
        0xF85828u, 0x4890F0u, 0x68C830u, 0xF8C028u, 0xF85888u, 0x78D0E0u, 0x7058F8u, 0x705848u,
    };

    u32 own;

    return type >= 17 && bw_type_ui_color((u32)type, &own) ? own : type >= 0 && type < 17 ? rgb[type] : 0x808080u;
}

/* 1: the plate is one of a rotation battle's that wait, which stand dark. */
#define DARK 100                /* of 255 */
static int g_dark;

static u32 shade(u32 rgb)
{
    return g_dark ? ac_mix(rgb, AC_BLACK, (float)DARK / 255.0f) : rgb;
}

static void dots(EidosUiCtx *c, int x, int y, int w, int h, u32 rgb)
{
    ac_box(c, x, y, w, h, shade(rgb));
}

void btl_picture(EidosUiCtx *c, const char *name, int x, int y)
{
    const UiImage *im = ac_picture(name);

    if (im != NULL) {
        fx_image(c, (float)x, (float)y, im, 3, 255, 0, g_dark ? DARK : 0);
    }
}

/* A picture that is cut out of the game's plate, without that plate's steel. */
static void off_the_steel(EidosUiCtx *c, const char *name, int x, int y)
{
    static const u32 steel[3] = { 0xC0C0C0u, 0xA8A8A8u, 0x303028u };
    const UiImage *im = ac_picture(name);
    int i, j;

    for (j = 0; im != NULL && j < im->h; j++) {
        for (i = 0; i < im->w; i++) {
            const u8 *p = im->rgba + (j * im->w + i) * 4;
            const u32 rgb = (u32)p[0] << 16 | (u32)p[1] << 8 | p[2], five = rgb & 0xF8F8F8u;   /* (the game's five bits) */

            if (p[3] == 0 || five == steel[0] || five == steel[1] || five == steel[2]) {
                continue;
            }
            dots(c, x + i, y + j, 1, 1, rgb);
        }
    }
}

/* flash: 0 to 16, the steel turns white. */
/* The blade's outline `in` dots smaller, `at` dots to the right and down. */
static void blade_shape(EidosUiCtx *c, float x, float y, float w, const Blade *b, float in, float at, u32 rgb)
{
    const float n = (float)b->n, l = x + at + in, r = x + at + w - in, t = y + at + in, f = y + at + n - in;
    float e[2][2];
    FxPoint p[6];
    int i;

    for (i = 0; i < 2; i++) {           /* how far in the two sloped lines are on the smaller shape's first and last row */
        const float *q = b->tip[i];

        e[i][0] = q[0] + (q[2] - q[0]) * in / q[1];
        e[i][1] = q[3] + (q[2] - q[3]) * in / (n - q[1]);
    }
    p[0] = (FxPoint){ l + e[0][0], t };
    p[1] = (FxPoint){ r - e[1][0], t };
    p[2] = (FxPoint){ r - b->tip[1][2], y + at + b->tip[1][1] };
    p[3] = (FxPoint){ r - e[1][1], f };
    p[4] = (FxPoint){ l + e[0][1], f };
    p[5] = (FxPoint){ l + b->tip[0][2], y + at + b->tip[0][1] };
    ac_shape(c, p, 6, shade(rgb), shade(rgb), 255, 0);
}

static void draw_blade(EidosUiCtx *c, int x, int y, int w, const Blade *b, const Steel *s, int flash)
{
    const u32 a = ac_mix(s->a, 0xF8F8F8u, (float)flash / 16.0f), plain = ac_mix(s->b, 0xF8F8F8u, (float)flash / 16.0f);
    const int fine = ac_fine(c);
    int i, j;

    if (fine) {
        if (b->sh[b->n + 1] >= 0) {
            blade_shape(c, (float)x, (float)y, (float)w, b, 0.0f, 2.0f, s->shadow);
        }
        blade_shape(c, (float)x, (float)y, (float)w, b, 0.0f, 0.0f, AC_BLACK);
        blade_shape(c, (float)x, (float)y, (float)w, b, 1.0f, 0.0f, plain);
    }
    for (j = 0; j < b->n + (fine ? 0 : 2); j++) {
        if (j >= b->n) {
            const int l = b->l[b->n - 1] + 2 + j - b->n;

            dots(c, x + l, y + j, w - b->sh[j] - l, 1, s->shadow);
            continue;
        }
        if (!fine && b->sh[j] >= 0) {
            dots(c, x + w - b->r[j], y + j, b->r[j] - b->sh[j], 1, s->shadow);
        }
        if (!fine) {
            dots(c, x + b->l[j], y + j, w - b->r[j] - b->l[j], 1, AC_BLACK);
        }
        if (j == 0 || j == b->n - 1) {
            continue;
        }
        if (!fine) {
            dots(c, x + b->l[j] + 1, y + j, w - b->r[j] - b->l[j] - 2, 1, plain);
        }
        for (i = b->l[j] + 1 + ((b->l[j] + 1 + j) & 1); j < b->n - 2 && i < w - b->r[j] - 2; i += 2) {
            dots(c, x + i, y + j, 1, 1, a);
        }
    }
}

void btl_hp_bar(EidosUiCtx *c, int x, int y, int n, int hp, int max, int look)
{
    static const u32 mid[3] = { 0x00F848u, 0xF8B000u, 0xF83040u }, rim[3] = { 0x008828u, 0x986000u, 0x902030u };
    const int k = hp * 2 > max ? 0 : hp * 5 > max ? 1 : 2;
    int fill = max > 0 ? hp * n / max : 0;

    fill = fill == 0 && hp > 0 ? 1 : fill > n ? n : fill;
    dots(c, x, y, n + 2, 5, AC_BLACK);
    dots(c, x + 1, y + 1, fill, 3, rim[k]);
    dots(c, x + 1, y + 2, fill, 1, mid[k]);
    dots(c, x + 1 + fill, y + 1, n - fill, 3, k_steel[look].empty);
    dots(c, x + 1 + fill, y + 2, n - fill, 1, 0xF0F0F0u);
}

/* The experience, `fill` of `n` dots: upright stripes, two shades. */
void btl_exp_bar(EidosUiCtx *c, int x, int y, int n, int fill, int look)
{
    int i;

    dots(c, x, y, n + 2, 4, AC_BLACK);
    for (i = 0; i < n; i++) {
        const int odd = i & 1;

        dots(c, x + 1 + i, y + 1, 1, 2, i < fill ? (odd ? 0x00B8F0u : k_steel[look].exp) : odd ? 0xF0F0F0u : k_steel[look].empty);
    }
}

/* The name, the gender and the level over a plate. */
static void head(EidosUiCtx *c, const UiBattleMon *m, int x, int y, int name_x, int sex_x)
{
    const u32 ink = shade(0xF0F0F0u);
    char t[12];

    if (ui_text_w(m->name, UI_FONT_MEDIUM) > 48) {
        name_x -= 6;                    /* a long name begins further out */
    }
    fx_text(c, (float)(x + name_x), (float)y, m->name, ink, (s32)shade(0x181818u), UI_FONT_MEDIUM, 3);
    if (m->gender < 2) {
        btl_picture(c, m->gender == 0 ? "sex-male" : "sex-female", x + sex_x, y - 5);
    }
    btl_picture(c, "lv-mark", x + sex_x + 8, y + 4);
    snprintf(t, sizeof t, "%d", m->level);
    fx_text(c, (float)(x + sex_x + 16), (float)y, t, ink, (s32)shade(0x181818u), UI_FONT_MEDIUM, 3);
}

static void seal(EidosUiCtx *c, const UiBattleMon *m, int x, int y)
{
    /* the cell of the state's seal: poisoned, paralysed, burned, asleep, frozen, fainted */
    static const u8 cell[6] = { 4, 1, 5, 3, 2, 6 };
    char t[16];

    if (m->status >= 0 && m->status < 5) {
        snprintf(t, sizeof t, "status-%d", cell[m->status]);
        btl_picture(c, t, x, y);
    }
}

static void plate_foe(EidosUiCtx *c, const UiBattleMon *m, int x, int y, int w, int look)
{
    const int more = w - FOE_W;

    draw_blade(c, x, y + 12, w, &k_foe, &k_steel[look], 0);
    btl_hp_bar(c, x + 37, y + 12, 48 + more, m->hp, m->maxhp, look);
    off_the_steel(c, "hp-mark", x + 21, y + 11);
    head(c, m, x, y, 14, 70 + more);
    if (m->caught) {
        btl_picture(c, "caught-mark", x - 2, y + 3);
    }
    seal(c, m, x, y + 11);
}

static void plate_own(EidosUiCtx *c, const UiBattleMon *m, int x, int y, int w, int look)
{
    const int more = w - OWN_W, n = 80 + more;
    const int fill = m->expmax > 0 ? (int)((s64)m->exp * n / m->expmax) : 0;
    char t[24], name[12];
    int i;

    draw_blade(c, x, y + 12, w, &k_own, &k_steel[look], 0);
    btl_hp_bar(c, x + 49, y + 12, 48 + more, m->hp, m->maxhp, look);
    off_the_steel(c, "hp-mark", x + 33, y + 11);
    off_the_steel(c, "exp-mark", x + 11, y + 18);
    snprintf(t, sizeof t, "%3d%-3d", m->hp > 999 ? 999 : m->hp, m->maxhp > 999 ? 999 : m->maxhp);
    for (i = 0; i < 6; i++) {
        if (t[i] != ' ') {
            snprintf(name, sizeof name, "figure-%c", t[i]);
            off_the_steel(c, name, x + 50 + more + (i < 3 ? i : i + 1) * 8, y + 16);
        }
    }
    off_the_steel(c, "figure-of", x + 74 + more, y + 16);
    btl_exp_bar(c, x + 25, y + 25, n, fill, look);
    head(c, m, x, y, 10, 66 + more);
    seal(c, m, x + 12, y + 11);
}

/* ---- where they stand ---- */

void btl_tri(EidosUiCtx *c, float x, float y, int to, float r, u32 rgb)
{
    const FxPoint p[4][3] = {
        { { x - r * 1.3f, y - r * 0.6f }, { x + r * 1.3f, y - r * 0.6f }, { x, y + r } },
        { { x, y - r }, { x + r * 1.3f, y + r * 0.6f }, { x - r * 1.3f, y + r * 0.6f } },
        { { x - r, y }, { x + r * 0.6f, y - r * 1.3f }, { x + r * 0.6f, y + r * 1.3f } },
        { { x + r, y }, { x - r * 0.6f, y + r * 1.3f }, { x - r * 0.6f, y - r * 1.3f } },
    };

    ac_shape(c, p[to & 3], 3, rgb, rgb, 255, 0);
}

#define MARK_RED 0xF83848u

/* Whose turn it is, and who is aimed at. */
static u32 mark_of(const UiBattleMon *w, int look)
{
    return w->aimed == 2 ? MARK_RED : w->chooses ? (look == AC_LOOK_WHITE2 ? 0xD82028u : 0x40B8F8u) : 0;
}

/* The two of a rotation battle that wait: their pictures on small cards. */
static void waiting_mine(EidosUiCtx *c, const UiBattle *m, int right)
{
    int i, k = 0;

    for (i = 0; i < m->n_mine; i++) {
        const UiBattleMon *w = &m->mine[i];
        AcCard card = { 0 };

        if (w->turn == 0) {
            continue;
        }
        card.x0 = (float)(right - 230 + 36 * k);
        card.x1 = card.x0 + 34.0f;
        card.y = 12.0f;
        card.h = 28.0f;
        card.light = m->in.look == AC_LOOK_WHITE2;
        ac_card(c, &card, &ac_paper);
        if (w->icon != NULL) {
            fx_image(c, card.x0 + 2.0f, 8.0f, w->icon, 3, 255, 0, 0);
        }
        k++;
    }
}

void btl_plates(EidosUiCtx *c, UiBattle *m, int low)
{
    const int look = m->in.look, right = m->in.w;
    int i;

    switch (m->form) {
    case UI_BTL_ROTATION:
        for (i = 0; i < m->n_foe; i++) {
            const int y = 8 + 28 * m->foe[i].turn;

            g_dark = m->foe[i].turn != 0;       /* as in the game */
            plate_foe(c, &m->foe[i], 10, y, 146, look);
            g_dark = 0;
        }
        for (i = 0; i < m->n_mine; i++) {
            if (m->mine[i].turn == 0) {
                plate_own(c, &m->mine[i], right - 156, 8, 150, look);
            }
        }
        waiting_mine(c, m, right);
        break;
    case UI_BTL_DOUBLE:
        for (i = 0; i < m->n_foe; i++) {
            const int x = 10 + 158 * m->foe[i].place;

            plate_foe(c, &m->foe[i], x, 8, 146, look);
            if (mark_of(&m->foe[i], look) != 0) {
                btl_tri(c, (float)(x + 76), 36.0f, 0, 4.0f, mark_of(&m->foe[i], look));
            }
        }
        for (i = 0; i < m->n_mine; i++) {
            const int x = right - 314 + 158 * m->mine[i].place;

            plate_own(c, &m->mine[i], x, 8, 146, look);
            if (mark_of(&m->mine[i], look) != 0) {
                btl_tri(c, (float)(x + 76), 44.0f, 0, 4.0f, mark_of(&m->mine[i], look));
            }
        }
        break;
    case UI_BTL_TRIPLE:
        for (i = 0; i < m->n_foe; i++) {
            const int y = 8 + 32 * m->foe[i].place;

            plate_foe(c, &m->foe[i], 10, y, 116, look);
            if (mark_of(&m->foe[i], look) != 0) {
                btl_tri(c, 5.0f, (float)(y + 14), 3, 4.0f, mark_of(&m->foe[i], look));
            }
        }
        for (i = 0; i < m->n_mine; i++) {
            const int y = 8 + 32 * m->mine[i].place;

            plate_own(c, &m->mine[i], 136, y, 116, look);
            if (mark_of(&m->mine[i], look) != 0) {
                btl_tri(c, m->mine[i].aimed == 2 ? 255.0f : 131.0f, (float)(y + 16), m->mine[i].aimed == 2 ? 2 : 3, 4.0f,
                        mark_of(&m->mine[i], look));
            }
        }
        break;
    default:
        if (m->n_foe > 0) {
            plate_foe(c, &m->foe[0], right - 162, 12, 154, look);
        }
        if (m->n_mine > 0) {
            plate_own(c, &m->mine[0], 6, low + 319, 154, look);
        }
        break;
    }
    m->free_y = m->form == UI_BTL_SINGLE ? 40 : m->form == UI_BTL_TRIPLE ? 0 : 50;
}

void btl_corners(EidosUiCtx *c, const EidosUiRect *r)
{
    /* the black line under them, then the marks */
    static const float off[5][2] = { { -0.7f, -0.7f }, { 0.7f, -0.7f }, { -0.7f, 0.7f }, { 1.0f, 1.4f }, { 0.0f, 0.0f } };
    const float mid = (float)r->y + (float)r->h / 2.0f, hh = (float)r->h / 2.0f;
    int k, i;

    for (k = 0; k < 5; k++) {
        const u32 rgb = k == 4 ? 0xF8D840u : AC_BLACK;
        const float cx = (float)r->x + (float)r->w / 2.0f + off[k][0], cy = mid + off[k][1];

        for (i = 0; i < 4; i++) {
            const float d = (i & 1) != 0 ? -1.0f : 1.0f, e = (i & 2) != 0 ? -1.0f : 1.0f;
            const float x = cx - d * (float)r->w / 2.0f, y = cy - e * hh;
            const float lx = d > 0.0f ? x : x - 20.0f, sx = d > 0.0f ? x : x - 2.4f;
            const float ly = e > 0.0f ? y : y - 2.0f, sy = e > 0.0f ? y : y - 14.0f;
#define AT(px, py) { (px) + (cy - (py)) * AC_LEAN, (py) }
            const FxPoint level[4] = { AT(lx, ly), AT(lx + 20.0f, ly), AT(lx + 20.0f, ly + 2.0f), AT(lx, ly + 2.0f) };
            const FxPoint side[4] = { AT(sx, sy), AT(sx + 2.4f, sy), AT(sx + 2.4f, sy + 14.0f), AT(sx, sy + 14.0f) };
#undef AT

            ac_shape(c, level, 4, rgb, rgb, 255, 0);
            ac_shape(c, side, 4, rgb, rgb, 255, 0);
        }
    }
}

/* ---- the balls ---- */

/* Six balls on a blade, 128 dots wide: the foe's under its corner, yours over the foot bar. */
static void ball_blade(EidosUiCtx *c, float x, float y, int mine, const int *kind)
{
    static const u8 cell[4] = { 3, 0, 2, 1 };       /* none, well, fainted, a condition */
    const float b = x + 128.0f;
    const FxPoint shadow[4] = { { x + 3, y + 3 }, { b + 3, y + 3 }, { b - 5, y + 24 }, { x - 5, y + 24 } };
#define ROW(px, d) { (px) - (d) * AC_LEAN, y + (d) }
    const FxPoint line[4] = { ROW(x, 0), ROW(b, 0), ROW(b, 21), ROW(x, 21) };
    const FxPoint foot[4] = { ROW(x + 1, 17), ROW(b - 1, 17), ROW(b - 1, 20), ROW(x + 1, 20) };
    const FxPoint face[4] = { ROW(x + 1, 1), ROW(b - 1.5f, 1), ROW(b - 1.5f, 16), ROW(x + 1, 16) };
#undef ROW
    char name[12];
    int i;

    ac_shape(c, shadow, 4, 0x101018u, 0x101018u, 89, 0);
    ac_shape(c, line, 4, AC_BLACK, AC_BLACK, 255, 0);
    ac_shape(c, foot, 4, AC_WHITE, AC_WHITE, 255, 0);
    ac_shape(c, face, 4, 0x303030u, 0x202020u, 255, 1);
    for (i = 0; i < 6; i++) {
        const UiImage *im;

        snprintf(name, sizeof name, "ball-%d", cell[kind[mine ? i : 5 - i] & 3]);
        im = ac_picture(name);
        if (im != NULL) {
            fx_image(c, (float)((int)(x + 13.0f + (float)i * 19.0f) - im->w / 2), (float)((int)y + 9 - im->h / 2), im, 3, 255, 0, 0);
        }
    }
}

/* It slides in from its side in eight frames. */
static float ball_slide(u32 age)
{
    const float t = age < 8u ? 1.0f - (float)(age + 1u) / 8.0f : 0.0f;

    return t * t * 150.0f;
}

void btl_balls(EidosUiCtx *c, const UiBattle *m, int low)
{
    if (m->balls_up[1] && m->n_foe == 0) {
        ball_blade(c, (float)(m->in.w - 152) + ball_slide(m->balls_age[1]), 16.0f, 0, m->balls[1]);
    }
    if (m->balls_up[0] && m->n_mine == 0) {
        ball_blade(c, 14.0f - ball_slide(m->balls_age[0]), (float)(low + 330), 1, m->balls[0]);
    }
}

/* ---- an Ability ---- */

#define STRIP_H 16
#define STRIP_W 168

static void ability_strip(EidosUiCtx *c, const UiBattleAbility *a, int left, int y, int look, int right)
{
    const int leaving = a->gone != UI_NEVER;
    const int out = leaving ? (int)(a->gone < 8u ? 7u - a->gone : 0u) : (int)(a->age < 8u ? a->age + 1u : 8u);
    const int away = (8 - out) * STRIP_W / 8, x = left ? -away : right - STRIP_W + away;
    const int t = !leaving && a->age >= 29u && a->age < 37u ? (int)a->age - 29 : -1;
    const u32 mark = look == AC_LOOK_WHITE2 ? 0x505050u : 0xA0A0A0u;
    s8 l[STRIP_H], r[STRIP_H], sh[STRIP_H + 2];
    Blade b = { STRIP_H, l, r, sh, { { 0.0f, 3.0f, 0.0f, 0.0f }, { 0.0f, 3.0f, 0.0f, 0.0f } } };
    int i;

    for (i = 0; i < STRIP_H; i++) {     /* the nose of the plates, drawn out to this height */
        const int e = i < 3 ? 3 - i : 1 + (int)((float)(i - 2) * AC_LEAN + 0.5f);

        l[i] = (s8)(left ? 0 : e);
        r[i] = (s8)(left ? e : 0);
    }
    for (i = 0; i < STRIP_H + 2; i++) {
        sh[i] = (s8)(!left ? -1 : i < 2 ? r[i] : r[i - 2] > 2 ? r[i - 2] - 2 : 0);
    }
    b.tip[left][0] = 3.0f;
    b.tip[left][2] = 1.0f;
    b.tip[left][3] = 1.0f + (float)(STRIP_H - 3) * AC_LEAN;
    draw_blade(c, x, y, STRIP_W, &b, &k_steel[look], t >= 0 ? 16 - 2 * t : 0);
    if (ac_fine(c)) {                   /* the arrow head at its end, in two halves */
        const float h = (float)(STRIP_H - 5) / 2.0f, t = (float)y + 2.0f, d = left ? 2.75f : -2.75f, a = (float)(left ? x + STRIP_W - 14 : x + 11);
        const FxPoint up[4] = { { a, t }, { a + 3.0f, t }, { a + 3.0f + d, t + h }, { a + d, t + h } };
        const FxPoint down[4] = { { a + d, t + h }, { a + 3.0f + d, t + h }, { a + 3.0f, t + 2.0f * h }, { a, t + 2.0f * h } };

        ac_shape(c, up, 4, mark, mark, 255, 0);
        ac_shape(c, down, 4, mark, mark, 255, 0);
    }
    for (i = ac_fine(c) ? STRIP_H : 0; i < STRIP_H - 5; i++) {
        const int d = (i < STRIP_H - 6 - i ? i : STRIP_H - 6 - i) / 2;

        ac_box(c, left ? x + STRIP_W - 14 + d : x + 11 - d, y + 2 + i, 3, 1, mark);
    }
    /* two lines: whose it is stands over the upper line, the Ability ends at the lower one */
    if (a->who != NULL) {
        fx_image(c, (float)(x + (left ? 38 : 26)), (float)(y - 2), a->who, 3, 255, 0, 0);
    }
    if (a->name != NULL) {
        fx_image(c, (float)(x + (left ? 58 : 46)), (float)(y + 9), a->name, 3, 255, 0, 0);
    }
}

void btl_abilities(EidosUiCtx *c, const UiBattle *m, int low)
{
    int i;

    for (i = 0; i < 2; i++) {
        int left = i == 0, y = i == 0 ? low + 284 : 46;

        if (!m->ability[i].up) {
            continue;
        }
        if (m->form == UI_BTL_DOUBLE) {     /* under the plates, each on its Pokemon's side of the row */
            left = i == 1;
            y = i == 1 ? 42 : 44;
        } else if (m->form == UI_BTL_TRIPLE) {
            left = 1;
            y = i == 1 ? 110 : 134;
        } else if (m->form == UI_BTL_ROTATION) {
            left = i == 1;
            y = i == 1 ? 98 : 46;
        }
        ability_strip(c, &m->ability[i], left, y, m->in.look, m->in.w);
    }
}
