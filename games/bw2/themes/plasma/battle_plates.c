/*
 * games/bw2/themes/plasma/battle_plates.c -- what a battle shows over its
 * field: the HP plates in the second games' own shape, who is aimed at, an
 * Ability, the party's Balls and cards, a level gained.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../pictures.h"
#include "battle_parts.h"

/* ---- the plate's marks, without the game's plate around them ---- */

#define MARKS 14
#define MARK_W 24
#define MARK_H 8

static const UiImage *mark_of(const char *name)
{
    static struct { char name[12]; u8 px[MARK_W * MARK_H * 4]; UiImage im; } g_mark[MARKS];
    static int g_n;
    const UiImage *im;
    int i;

    for (i = 0; i < g_n; i++) {
        if (strcmp(g_mark[i].name, name) == 0) {
            return &g_mark[i].im;
        }
    }
    im = bw2_picture(name);
    if (im == NULL || im->rgba == NULL || im->w > MARK_W || im->h > MARK_H || g_n == MARKS) {
        return NULL;
    }
    snprintf(g_mark[g_n].name, sizeof g_mark[g_n].name, "%s", name);
    memcpy(g_mark[g_n].px, im->rgba, (size_t)(im->w * im->h * 4));
    for (i = 0; i < im->w * im->h; i++) {
        u8 *const v = &g_mark[g_n].px[i * 4];
        const u32 five = ((u32)v[0] << 16 | (u32)v[1] << 8 | v[2]) & 0xF8F8F8u;

        if (five == 0xC0C0C0u || five == 0xA8A8A8u || five == 0x303028u) {
            v[3] = 0;
        }
    }
    g_mark[g_n].im = (UiImage){ .w = im->w, .h = im->h, .rgba = g_mark[g_n].px };
    return &g_mark[g_n++].im;
}

static void put_mark(EidosUiCtx *c, const char *name, float x, float y, int thirds)
{
    const UiImage *im = mark_of(name);

    if (im != NULL) {
        fx_image(c, x, y, im, thirds, 255, 0, 0);
    }
}

/* ---- the HP plate ---- */

#define FOE_W 103.0f            /* in the plate's own dots */
#define OWN_W 113.0f

typedef struct Plate {
    EidosUiCtx *c;
    const UiBattleMon *m;
    float x, y, u;              /* its corner, and one of its dots             */
    int thirds, own, light;
} Plate;

/* The plate's outline, e further out. */
static void outline(const Plate *p, float e, float dx, float dy, u32 rgb, int dots)
{
    const float w = p->own ? OWN_W : FOE_W, h = p->own ? 13.0f : 9.0f, l = p->own ? 6.5f : 5.5f;
    const float at[6][2] = {
        { 2.4f - e * 0.5f, -e }, { w - 2.6f + e * 0.5f, -e }, { w + e, h * 0.4f }, { w - 2.6f + e * 0.6f, h + e }, { l - e * 0.4f, h + e }, { -e, h * 0.46f },
    };
    FxPoint q[6];
    int i;

    for (i = 0; i < 6; i++) {
        q[i] = (FxPoint){ p->x + (at[i][0] + dx) * p->u, p->y + (at[i][1] + dy) * p->u };
    }
    if (dots) {
        pl_dots(p->c, q, 6, rgb, 255, 2.0f * p->u, p->u);
    } else {
        pl_fill(p->c, q, 6, rgb, 255);
    }
}

/* A bar from (x, y) to x + w in the plate's dots, its end leaning by `lean`. */
static void strip(const Plate *p, float x, float y, float w, float h, float lean, u32 rgb)
{
    const float l = p->x + x * p->u, t = p->y + y * p->u;

    pl_lean(p->c, l, l + w * p->u, t, l, l + (w - lean) * p->u, t + h * p->u, rgb, 255);
}

static void draw_hp(const Plate *p)
{
    const float w = p->own ? OWN_W : FOE_W, x = p->own ? 50.0f : 38.0f, y = p->own ? 1.2f : 2.0f, all = w - x - 5.0f;
    const float part = p->m->maxhp > 0 ? (float)p->m->hp / (float)p->m->maxhp : 0.0f, full = fmaxf(all * part, 1.0f);
    const int k = part > 0.5f ? 0 : part > 0.2f ? 1 : 2;
    static const u32 top[3] = { 0x00FF4Au, 0xF6B400u, 0xFF3141u }, low[3] = { 0x008B29u, 0x9C6210u, 0x942031u };

    strip(p, x - 1.0f, y - 1.0f, all + 3.0f, 6.0f, 1.0f, 0x101010u);
    strip(p, x, y, all + 1.0f, 4.0f, 1.0f, 0x4A4A52u);
    if (part > 0.0f) {
        strip(p, x, y, full + 1.0f, 2.0f, 0.5f, top[k]);
        strip(p, x, y + 2.0f, full + 0.5f, 2.0f, 0.5f, low[k]);
    }
    put_mark(p->c, "hp-mark", p->x + (x - 17.5f) * p->u, p->y - (p->own ? 1.8f : 1.0f) * p->u, p->thirds);
}

static void draw_figures(const Plate *p)
{
    const float w = OWN_W, all = w - 42.0f, h = 13.0f, dot = fx_dot(p->c, p->thirds), x = p->x + (w - 62.0f) * p->u, y = p->y + 6.4f * p->u;
    const float part = p->m->expmax > 0 ? fminf((float)p->m->exp / (float)p->m->expmax, 1.0f) : 0.0f;
    char t[24], name[12];
    int i;

    strip(p, 34.0f, h + 0.4f, all + 3.6f, 3.4f, 1.2f, 0x101010u);
    strip(p, 36.0f, h + 1.3f, all, 1.5f, 0.5f, 0x4A4A52u);
    if (part > 0.0f) {
        strip(p, 36.0f, h + 1.3f, all * part, 1.5f, 0.5f, 0x00BDF6u);
    }
    pl_exp_mark_sized(p->c, p->x + 11.0f * p->u, p->y + 7.8f * p->u, p->thirds);
    snprintf(t, sizeof t, "%3d%-3d", p->m->hp > 999 ? 999 : p->m->hp, p->m->maxhp > 999 ? 999 : p->m->maxhp);
    for (i = 0; i < 6; i++) {
        if (t[i] != ' ') {
            snprintf(name, sizeof name, "figure-%c", t[i]);
            put_mark(p->c, name, x + (float)((i < 3 ? i : i + 1) * 8) * dot, y, p->thirds);
        }
    }
    put_mark(p->c, "figure-of", x + 24.0f * dot, y, p->thirds);
}

/* The name over it, its Ball when the kind is caught, what it is and its level. */
static void draw_name(const Plate *p)
{
    const float end = p->x + ((p->own ? OWN_W : FOE_W) - 5.0f) * p->u, top = p->y - 16.0f * p->u + 1.0f - (p->thirds < 5 ? 1.5f : 0.0f);
    const float dot = fx_dot(p->c, p->thirds), small = fx_dot(p->c, p->thirds - 1);
    const int ball = !p->own && p->m->caught;
    float x = p->x + 8.0f * p->u, level, room;
    int size;
    char t[12];

    snprintf(t, sizeof t, "%d", p->m->level);
    level = end - fx_text_w(p->c, t, UI_FONT_LARGE, p->thirds);
    if (ball) {
        pl_ball(p->c, p->x + 12.5f, top + 11.5f, 3);
        x = p->x + 24.0f;
    }
    room = level - 13.0f * dot - 9.0f * small - 5.0f - x;
    size = pl_text_fit(p->c, p->m->name, room, p->thirds);
    pl_text_lined(p->c, x, top + 7.5f * (dot - fx_dot(p->c, size)), p->m->name, PL_PAPER, size);
    if (p->m->gender < 2) {
        fx_image(p->c, x + fx_text_w(p->c, p->m->name, UI_FONT_LARGE, size) + 5.0f, top + 2.0f, bw2_picture(p->m->gender == 0 ? "sex-male" : "sex-female"),
                 p->thirds - 1, 255, 0, 0);
    }
    pl_text_lined(p->c, level, top, t, PL_PAPER, p->thirds);
    fx_image(p->c, level - 9.0f * dot, top + 2.2f * (float)p->thirds, bw2_picture("lv-mark"), p->thirds, 255, 0, 0);
}

static void draw_plate(const Plate *p)
{
    const u32 body = p->light ? 0xC5C5C5u : 0x313131u;

    outline(p, 1.0f, 1.0f, 2.0f, p->light ? 0x313129u : 0x4A5252u, 0);
    outline(p, 1.0f, 0.0f, 0.0f, 0x101010u, 0);
    outline(p, 0.0f, 0.0f, 0.0f, body, 0);
    outline(p, 0.0f, 0.0f, 0.0f, p->light ? 0xACACACu : 0x181818u, 1);
    draw_hp(p);
    if (p->own) {
        draw_figures(p);
    }
    if (p->m->status >= 0) {            /* yours beside the HP, a foe's under it, as in the games */
        UiPageMon m;

        memset(&m, 0, sizeof m);
        m.hp = m.maxhp = 1;
        m.status = p->m->status;
        pl_state_sized(p->c, p->x + (p->own ? 9.0f : 10.0f) * p->u, p->y + (p->own ? 0.6f : 6.2f) * p->u, &m, 0, p->thirds);
    }
    draw_name(p);
}

static void hp_plate(const Btl *b, const UiBattleMon *m, int i, float x, float y, int own, int thirds)
{
    Plate p = { b->c, m, x, y, (float)thirds / 3.0f, thirds, own, b->s->light };
    const float at[2] = { x, y };
    const int v[10] = { m->gender, m->level, m->hp, m->maxhp, m->status, m->caught, own ? m->exp : 0, own ? m->expmax : 0, thirds, p.light };
    FxPart part;

    if (pl_part(b->c, &part, own ? "battle own" : "battle foe", i, fx_key(fx_key(fx_key_text(0, m->name), v, sizeof v), at, sizeof at), x - 3.0f,
                y - 17.0f * p.u - 2.0f, x + (own ? 116.0f : 106.0f) * p.u + 2.0f, y + 19.0f * p.u)) {
        draw_plate(&p);
        fx_part_end(b->c, &part);
    }
}

/* Whose turn it is and who is aimed at: a sign that points up at the plate over it, or to a side. */
static u32 sign_of(const Btl *b, const UiBattleMon *m)
{
    return m->aimed == 2 ? BTL_FOE : m->chooses ? b->s->accent : 0;
}

static void sign_up(const Btl *b, float x, float y, u32 rgb)
{
    const FxPoint line[3] = { { x - 9.0f, y + 11.0f }, { x, y }, { x + 9.0f, y + 11.0f } };
    const FxPoint face[3] = { { x - 6.0f, y + 9.6f }, { x, y + 2.4f }, { x + 6.0f, y + 9.6f } };

    pl_fill(b->c, line, 3, PL_INK, 255);
    pl_fill(b->c, face, 3, rgb, 255);
}

void pb_sign(const Btl *b, float x, float y, float way, u32 rgb)
{
    /* the corners run clockwise whichever way it points */
    const FxPoint line[3] = { { x, y }, { x - 11.0f * way, y + 9.0f * way }, { x - 11.0f * way, y - 9.0f * way } };
    const FxPoint face[3] = { { x - 2.4f * way, y }, { x - 9.6f * way, y + 6.0f * way }, { x - 9.6f * way, y - 6.0f * way } };

    pl_fill(b->c, line, 3, PL_INK, 255);
    pl_fill(b->c, face, 3, rgb, 255);
}

/* A rotation battle's two that wait: their pictures and their HP. */
static void waiting(const Btl *b, float left)
{
    const UiBattle *m = b->m;
    int i, k = 0;

    for (i = 0; i < m->n_mine; i++) {
        const UiBattleMon *w = &m->mine[i];
        const float x = left + 44.0f * (float)k, part = w->maxhp > 0 ? (float)w->hp / (float)w->maxhp : 0.0f;
        const BtlPlate q = { .x = x, .y = 11.0f, .w = 40.0f, .h = 38.0f, .ends = BTL_LEFT | BTL_RIGHT, .state = BTL_REST };
        const u32 rgb = part > 0.5f ? 0x00C840u : part > 0.2f ? 0xF6B400u : 0xFF3141u;

        if (w->turn == 0) {
            continue;
        }
        pb_plate(b->c, b->s, b->leans, &q);
        if (w->icon != NULL) {
            fx_image(b->c, x + 4.0f, 7.0f, w->icon, 3, 255, 0, 0);
        }
        pl_box(b->c, x + 6.0f, 41.0f, x + 34.0f, 46.0f, PL_INK, 255);
        if (part > 0.0f) {
            pl_box(b->c, x + 7.0f, 42.0f, x + 7.0f + 26.0f * part, 45.0f, rgb, 255);
        }
        k++;
    }
}

void pb_hp_plates(const Btl *b)
{
    UiBattle *m = b->m;
    const float l = (float)m->in.safe_l, r = b->w - (float)m->in.safe_r;
    int i;

    for (i = 0; i < m->n_foe; i++) {
        const UiBattleMon *q = &m->foe[i];
        const u32 rgb = sign_of(b, q);

        if (m->form == UI_BTL_DOUBLE) {
            const float x = l + 6.0f + 150.0f * (float)q->place;

            hp_plate(b, q, i, x, 30.0f, 0, 4);
            if (rgb != 0) {
                sign_up(b, x + 60.0f, 51.0f, rgb);
            }
        } else if (m->form == UI_BTL_TRIPLE) {
            hp_plate(b, q, i, l + 6.0f, 25.0f + 32.0f * (float)q->place, 0, 3);
            if (rgb != 0) {
                pb_sign(b, l + 114.0f, 29.0f + 32.0f * (float)q->place, -1.0f, rgb);
            }
        } else if (m->form == UI_BTL_ROTATION) {
            hp_plate(b, q, i, l + 6.0f, 26.0f + 38.0f * (float)q->turn, 0, 4);
        } else {
            hp_plate(b, q, i, l + 10.0f, 36.0f, 0, 5);
        }
    }
    for (i = 0; i < m->n_mine; i++) {
        const UiBattleMon *q = &m->mine[i];
        const u32 rgb = sign_of(b, q);

        if (m->form == UI_BTL_DOUBLE) {
            const float x = r - 314.0f + 158.0f * (float)q->place;

            hp_plate(b, q, i, x, 30.0f, 1, 4);
            if (rgb != 0) {
                sign_up(b, x + 70.0f, 53.0f, rgb);
            }
        } else if (m->form == UI_BTL_TRIPLE) {
            hp_plate(b, q, i, l + 140.0f, 25.0f + 32.0f * (float)q->place, 1, 3);
            if (rgb != 0) {
                pb_sign(b, l + 137.0f, 31.0f + 32.0f * (float)q->place, 1.0f, rgb);
            }
        } else if (m->form == UI_BTL_ROTATION) {
            if (q->turn == 0) {
                hp_plate(b, q, 0, r - 158.0f, 30.0f, 1, 4);
            }
        } else {
            hp_plate(b, q, i, r - 202.0f, 36.0f, 1, 5);
        }
    }
    if (m->form == UI_BTL_ROTATION) {
        waiting(b, r - 248.0f);
    }
    m->free_y = m->form == UI_BTL_SINGLE ? 70 : m->form == UI_BTL_TRIPLE ? 0 : 62;
    m->between = (EidosUiRect){ (int)l + 188, 4, m->form == UI_BTL_SINGLE ? (int)(r - l) - 188 - 208 : 1, 26 };
}

/* ---- who is aimed at ---- */

/* A line t thick from one point to another, o longer and wider all around. */
static void stroke(EidosUiCtx *c, float x0, float y0, float x1, float y1, float t, float o, u32 rgb)
{
    const float l = hypotf(x1 - x0, y1 - y0), dx = (x1 - x0) / l, dy = (y1 - y0) / l, e = t / 2.0f + o;
    const FxPoint q[4] = {
        { x0 + dy * e - dx * o, y0 - dx * e - dy * o }, { x1 + dy * e + dx * o, y1 - dx * e + dy * o },
        { x1 - dy * e + dx * o, y1 + dx * e + dy * o }, { x0 - dy * e - dx * o, y0 + dx * e - dy * o },
    };

    pl_fill(c, q, 4, rgb, 255);
}

/* Horos: two points that look at it; Helix: two leaning lines with their ends turned in. */
static void aim(const Btl *b, const EidosUiRect *r)
{
    const float x0 = (float)r->x, x1 = (float)(r->x + r->w), y0 = (float)r->y, y1 = (float)(r->y + r->h), mid = (y0 + y1) / 2.0f, s = (y1 - y0) * 0.14f;
    int k;

    for (k = 0; k < 2; k++) {
        const u32 rgb = k == 0 ? PL_INK : BTL_FOE;
        const float o = k == 0 ? 1.4f : 0.0f;

        if (!b->leans) {
            stroke(b->c, x0 - 12.0f, mid - 15.0f, x0 - 3.0f, mid, 4.0f, o, rgb);
            stroke(b->c, x0 - 12.0f, mid + 15.0f, x0 - 3.0f, mid, 4.0f, o, rgb);
            stroke(b->c, x1 + 12.0f, mid - 15.0f, x1 + 3.0f, mid, 4.0f, o, rgb);
            stroke(b->c, x1 + 12.0f, mid + 15.0f, x1 + 3.0f, mid, 4.0f, o, rgb);
            continue;
        }
        stroke(b->c, x0 - 6.0f + s, y0, x0 - 6.0f - s, y1, 3.4f, o, rgb);
        stroke(b->c, x0 - 6.0f + s, y0, x0 + 8.0f + s, y0, 3.4f, o, rgb);
        stroke(b->c, x0 - 6.0f - s, y1, x0 + 8.0f - s, y1, 3.4f, o, rgb);
        stroke(b->c, x1 + 6.0f + s, y0, x1 + 6.0f - s, y1, 3.4f, o, rgb);
        stroke(b->c, x1 + 6.0f + s, y0, x1 - 8.0f + s, y0, 3.4f, o, rgb);
        stroke(b->c, x1 + 6.0f - s, y1, x1 - 8.0f - s, y1, 3.4f, o, rgb);
    }
}

void pb_aims(const Btl *b)
{
    int i;

    for (i = 0; i < b->m->n_foe; i++) {
        if (b->m->foe[i].aimed == 2 && b->m->foe[i].at.w > 0) {
            aim(b, &b->m->foe[i].at);
        }
    }
    for (i = 0; i < b->m->n_mine; i++) {
        if (b->m->mine[i].aimed == 2 && b->m->mine[i].at.w > 0) {
            aim(b, &b->m->mine[i].at);
        }
    }
}

/* ---- an Ability ---- */

#define ABILITY_H 38.0f
#define ABILITY_COMES 8u

#define PRINT_W 256
#define PRINT_H 24

/* What the game printed, white with a dark shadow, in the plate's own ink; `shadow` -1: none.  Two at a time. */
static const UiImage *printed(int i, const UiImage *im, u32 ink, s32 shadow)
{
    static u8 px[2][PRINT_W * PRINT_H * 4];
    static UiImage own[2];
    int k;

    if (im == NULL || im->rgba == NULL || im->w > PRINT_W || im->h > PRINT_H) {
        return im;
    }
    for (k = 0; k < im->w * im->h; k++) {
        const u8 *const from = &im->rgba[k * 4];
        u8 *const to = &px[i][k * 4];
        const int letter = from[0] + from[1] + from[2] > 3 * 128;
        const u32 rgb = letter ? ink : (u32)shadow;

        to[0] = (u8)(rgb >> 16);
        to[1] = (u8)(rgb >> 8);
        to[2] = (u8)rgb;
        to[3] = letter || shadow >= 0 ? from[3] : 0;
    }
    own[i] = (UiImage){ .w = im->w, .h = im->h, .rgba = px[i] };
    return &own[i];
}

static void ability(const Btl *b, const UiBattleAbility *a, int own, float y)
{
    const float who = a->who != NULL ? (float)a->who->w * fx_dot(b->c, 3) : 0.0f, name = a->name != NULL ? (float)a->name->w * fx_dot(b->c, 4) : 0.0f;
    const float w = fmaxf(who, name) + 44.0f, l = (float)b->m->in.safe_l, r = b->w - (float)b->m->in.safe_r;
    const int leaves = a->gone != UI_NEVER;
    const u32 age = leaves ? a->gone : a->age;
    const float t = age < ABILITY_COMES ? (float)(age + 1u) / (float)ABILITY_COMES : 1.0f, left = 1.0f - t;
    const float out = (leaves ? t * t : left * left * left) * (w + 24.0f), x = own ? r - w + 26.0f : l + 14.0f;
    const BtlPlate q = {
        .x = own ? r - w : -20.0f, .y = y, .w = own ? w + 20.0f + (float)b->m->in.safe_r : l + w + 20.0f, .h = ABILITY_H, .ends = own ? BTL_LEFT : BTL_RIGHT,
        .state = BTL_COLOUR, .rgb = own ? BTL_OWN : BTL_FOE,
    };
    const int dx = (int)(own ? out + 0.5f : -out - 0.5f);
    const s32 shadow = b->s->light ? -1 : (s32)PL_SHADOW;
    EidosUiRect saved;

    if (leaves && t >= 1.0f) {
        return;
    }
    ui_push(b->c, dx, 0, &saved);
    pb_plate(b->c, b->s, b->leans, &q);
    if (a->who != NULL) {
        fx_image(b->c, x, y + 9.5f - (float)a->who->h * fx_dot(b->c, 3) / 2.0f, printed(0, a->who, b->s->dim, shadow), 3, 255, 0, 0);
    }
    if (a->name != NULL) {
        const float mid = a->who != NULL ? y + 25.4f : y + ABILITY_H / 2.0f;

        fx_image(b->c, x, mid - (float)a->name->h * fx_dot(b->c, 4) / 2.0f, printed(1, a->name, b->s->light ? PL_INK : PL_PAPER, shadow), 4, 255, 0, 0);
    }
    ui_pop(b->c, dx, 0, &saved);
}

void pb_abilities(const Btl *b)
{
    /* under the HP plates, on the side of the one it belongs to: yours, a foe's */
    static const float y[4][2] = { { 87.0f, 73.0f }, { 68.0f, 68.0f }, { 24.0f, 112.0f }, { 66.0f, 124.0f } };
    int i;

    for (i = 0; i < 2; i++) {
        if (b->m->ability[i].up) {
            ability(b, &b->m->ability[i], i == 0, y[b->m->form & 3][i]);
        }
    }
}

/* ---- the Balls ---- */

#define OUT 184                 /* a Ball whose Pokemon is out: so much of its ground, of 256 */

/* The other side's before its first Pokemon: Balls on a plate at the left, under the names. */
static void balls_foe(const Btl *b)
{
    const float t = b->m->balls_age[1] < 8u ? 1.0f - (float)(b->m->balls_age[1] + 1u) / 8.0f : 0.0f;
    const float l = (float)b->m->in.safe_l, dx = floorf(-150.0f * t * t);
    const BtlPlate q = { .x = -20.0f, .y = 30.0f, .w = l + 154.0f, .h = 28.0f, .ends = BTL_RIGHT, .state = BTL_COLOUR, .rgb = BTL_FOE };
    EidosUiRect saved;
    int i;

    ui_push(b->c, (int)dx, 0, &saved);
    pb_plate(b->c, b->s, b->leans, &q);
    for (i = 0; i < 6; i++) {
        const int kind = b->m->balls[1][i];
        const float x = l + 18.0f + 18.0f * (float)i;

        if (kind == 0) {
            pl_box(b->c, x - 2.5f, 41.5f, x + 2.5f, 46.5f, b->s->dim, 255);
            continue;
        }
        pl_ball_mixed(b->c, x, 44.0f, 3, b->s->row_top, kind == 2 ? OUT : 0);
    }
    ui_pop(b->c, (int)dx, 0, &saved);
}

/* From one Ball at the foot to the next: a small window's are as large as its dots allow. */
float pb_ball_step(EidosUiCtx *c)
{
    return fmaxf(13.0f, 15.0f * fx_dot(c, 2) + 1.0f);
}

void pb_balls(const Btl *b)
{
    const float end = b->w - (float)b->m->in.safe_r - 10.0f, mid = b->foot + 1.4f + ((float)b->m->foot_h - 1.4f) / 2.0f;
    const float step = pb_ball_step(b->c);
    int i, n = 0;

    if (b->m->balls_up[1] && b->m->n_foe == 0) {
        balls_foe(b);
    }
    for (i = 0; i < 6; i++) {
        n += b->m->balls[0][i] != 0;
    }
    for (i = 0; i < 6 && n > 0; i++) {
        const int kind = b->m->balls[0][i];
        const float x = end - step * (float)(6 - i) + 6.0f;

        if (kind == 0) {
            pl_box(b->c, x - 1.85f, mid - 1.85f, x + 1.85f, mid + 1.85f, b->s->light ? 0xA8A294u : 0x5A616Cu, 255);
            continue;
        }
        pl_ball_mixed(b->c, x, mid, 2, b->s->row_low, kind == 2 ? OUT : 0);
    }
}

/* ---- a panel, the party's cards, a level ---- */

static void cut_shape(EidosUiCtx *c, float x, float y, float w, float h, float cut, float d, u32 top, u32 low)
{
    const FxPoint q[6] = {
        { x + cut + d * 0.4f, y + d }, { x + w - d, y + d }, { x + w - d, y + h - cut - d * 0.4f }, { x + w - cut - d * 0.4f, y + h - d },
        { x + d, y + h - d }, { x + d, y + cut + d * 0.4f },
    };

    pl_shade(c, q, 6, top, low);
}

/* Helix's: to the right end of the window. */
static void lean_shape(EidosUiCtx *c, float x, float end, float y, float h, float d, u32 top, u32 low)
{
    const float k = h * 0.30f;
    const FxPoint q[4] = { { x + k + d * 0.75f, y + d }, { end, y + d }, { end, y + h - d }, { x + d * 1.35f, y + h - d } };

    pl_shade(c, q, 4, top, low);
}

void pb_panel(EidosUiCtx *c, const PlSet *s, int leans, float x, float y, float w, float h)
{
    const u32 line = s->light ? 0x5C5F66u : 0xDDE2F0u, top = s->light ? 0xF8F8F2u : 0x39416Eu, low = s->light ? 0xDED6CCu : 0x232750u;

    if (leans) {
        const float end = x + w + 60.0f;

        lean_shape(c, x - 16.0f, end, y, h, -1.4f, PL_INK, PL_INK);
        lean_shape(c, x - 16.0f, end, y, h, 0.0f, line, line);
        lean_shape(c, x - 16.0f, end, y, h, 1.2f, top, low);
        return;
    }
    cut_shape(c, x, y, w, h, 10.0f, -1.4f, PL_INK, PL_INK);
    cut_shape(c, x, y, w, h, 10.0f, 0.0f, line, line);
    cut_shape(c, x, y, w, h, 10.0f, 1.2f, top, low);
}

typedef struct CardLook {
    u32 top, low, line, ink;
    s32 shadow;
} CardLook;

static CardLook card_look(const PlSet *s, const UiPageMon *m, int chosen)
{
    const int out = m != NULL && !m->egg && m->hp == 0;
    CardLook k;

    if (s->light) {
        k.top = m == NULL ? 0xD2CABEu : chosen ? 0x2C2F35u : out ? 0xF4D4DAu : 0xF8F8F2u;
        k.low = m == NULL ? 0xD2CABEu : chosen ? 0x1C1E23u : out ? 0xE8BAC4u : 0xDED6CCu;
        k.line = m == NULL ? 0xA8A294u : chosen ? 0xBD1010u : out ? 0xB01838u : 0x5C5F66u;
        k.ink = chosen ? PL_PAPER : out ? 0x801028u : PL_INK;
        k.shadow = -1;
    } else {
        k.top = m == NULL ? 0x20232Eu : chosen ? PL_PAPER : out ? 0x8A2038u : 0x39416Eu;
        k.low = m == NULL ? 0x20232Eu : chosen ? 0xE2E7EDu : out ? 0x5E1426u : 0x232750u;
        k.line = m == NULL ? 0x3C414Eu : chosen ? BTL_OWN : out ? 0xE89AAAu : 0xDDE2F0u;
        k.ink = chosen ? PL_INK : PL_PAPER;
        k.shadow = chosen ? -1 : 0x14162C;
    }
    return k;
}

/* The card's shape d inside its line, from row y0 on. */
static void card_shape(EidosUiCtx *c, int leans, float x, float y, float d, float y0, u32 rgb)
{
    const float w = BTL_CARD_W, h = BTL_CARD_H, cut = 8.0f, k = h * 0.30f, l = x - 4.0f;
    const FxPoint point[6] = {
        { x + cut + d * 0.4f, y + d }, { x + w - d, y + d }, { x + w - d, y + h - cut - d * 0.4f }, { x + w - cut - d * 0.4f, y + h - d },
        { x + d, y + h - d }, { x + d, y + cut + d * 0.4f },
    };
    const FxPoint lean[4] = {
        { l + k + d * 0.75f, y + d }, { l + w + 8.0f - d * 1.35f, y + d }, { l + w + 8.0f - k - d * 0.75f, y + h - d }, { l + d * 1.35f, y + h - d },
    };
    const FxPoint under[4] = { { x - 20.0f, y0 }, { x + w + 20.0f, y0 }, { x + w + 20.0f, y + h + 3.0f }, { x - 20.0f, y + h + 3.0f } };
    FxPoint q[PL_POINTS];
    const int n = pl_inside(under, 4, leans ? lean : point, leans ? 4 : 6, q);

    pl_fill(c, q, n, rgb, 255);
}

static void draw_card(const Btl *b, const UiPageMon *m, float x, float y, int chosen)
{
    const CardLook k = card_look(b->s, m, chosen);
    const float w = BTL_CARD_W, fy = y + BTL_CARD_H * 0.62f;
    EidosUiCtx *c = b->c;
    char t[24];

    card_shape(c, b->leans, x, y, -1.4f, y - 3.0f, PL_INK);
    card_shape(c, b->leans, x, y, 0.0f, y - 3.0f, k.line);
    card_shape(c, b->leans, x, y, chosen ? 2.0f : 1.2f, y - 3.0f, k.top);
    if (m == NULL) {
        return;
    }
    card_shape(c, b->leans, x, y, chosen ? 2.0f : 1.2f, fy, k.low);
    pl_mon_icon(c, m, x + 2.0f, y - 2.4f, 0, 3);
    pl_text(c, x + 36.0f, y + (m->egg ? BTL_CARD_H / 2.0f : 10.5f), m->name, k.ink, k.shadow, pl_text_fit(c, m->name, w - 46.0f, 3));
    if (m->egg) {
        return;
    }
    if (m->gender < 2) {
        pl_picture(c, m->gender == 0 ? "sex-male" : "sex-female", x + (m->level > 99 ? 38.0f : 34.0f), fy - 0.9f);
    }
    pl_hp_bar(c, x + 37.0f, y + BTL_CARD_H * 0.46f, w - 50.0f, 4.0f, m->hp, m->maxhp);
    if (pl_has_state(m)) {
        pl_state(c, x + 8.0f, fy + 5.0f, m, chosen != b->s->light);
    } else {
        pl_picture(c, "lv-mark", x + 6.0f, fy + 6.0f);
        snprintf(t, sizeof t, "%d", m->level);
        pl_text(c, x + 15.0f, fy + 9.5f, t, k.ink, k.shadow, 3);
    }
    snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
    pl_text_right(c, x + w - 10.0f, fy + 9.5f, t, k.ink, k.shadow, 3);
}

void pb_card(const Btl *b, const UiPageMon *m, float x, float y, int chosen, int mark, UiSpot *spot)
{
    const float at[2] = { x, y };
    const int v[3] = { chosen, mark, b->s->light };
    const u32 key = fx_key(fx_key(m != NULL ? pl_mon_key(m, 0) : 1u, at, sizeof at), v, sizeof v);
    FxPart part;

    if (pl_part(b->c, &part, "battle card", (int)y, key, x - 14.0f, y - 6.0f, x + BTL_CARD_W + 6.0f, y + BTL_CARD_H)) {
        draw_card(b, m, x, y, chosen);
        if (mark != 0) {        /* it stands in the battle, its place can be taken, it is being moved */
            pb_sign(b, x + 1.0f, y + BTL_CARD_H / 2.0f, 1.0f, mark == 1 ? BTL_OWN : mark == 2 ? BTL_FOE : 0xF0B400u);
        }
        fx_part_end(b->c, &part);
    }
    if (spot != NULL) {
        *spot = (UiSpot){ { (int)(x - (b->leans ? 4.0f : 0.0f)), (int)y, (int)BTL_CARD_W + (b->leans ? 8 : 0), (int)BTL_CARD_H }, 0.0f, 0.0f, 0 };
        if (b->leans) {
            spot->r.x = (int)(x - 4.0f + BTL_CARD_H * 0.30f);
            spot->r.w = (int)(BTL_CARD_W + 8.0f - BTL_CARD_H * 0.30f);
            spot->lean_l = spot->lean_r = 0.30f;
        }
    }
}

#define LEVEL_H 136.0f

void pb_level(const Btl *b)
{
    const UiBattleLevel *l = &b->m->level;
    const PlSet *s = b->s;
    const float r = b->w - (float)b->m->in.safe_r, x = r - 164.0f, w = 156.0f, y = b->low - 177.0f;
    const float t = l->age < 7u ? 1.0f - (float)(l->age + 1u) / 8.0f : 0.0f;
    const int dx = (int)(t * t * t * 190.0f + 0.5f);
    const u32 ink = s->light ? PL_INK : PL_PAPER, up = s->light ? 0x0E7034u : 0x58E088u;
    const s32 shadow = s->light ? -1 : 0x14162C;
    EidosUiRect saved;
    int i;

    ui_push(b->c, dx, 0, &saved);
    pb_panel(b->c, s, b->leans, x, y, w, LEVEL_H);
    for (i = 0; i < 6; i++) {
        const float mid = y + 16.0f + 21.0f * (float)i, at = x + 14.0f + (b->leans ? 13.0f - 6.3f * (float)i : 0.0f);
        char v[16];

        snprintf(v, sizeof v, l->up == 1 ? "+%d" : "%d", l->value[i]);
        pl_text(b->c, at, mid, l->stat[i], ink, shadow, pl_text_fit(b->c, l->stat[i], x + w - 20.0f - fx_text_w(b->c, v, UI_FONT_LARGE, 4) - at, 4));
        pl_text_right(b->c, x + w - 12.0f, mid, v, l->up == 1 ? up : ink, shadow, 4);
    }
    if (!l->here) {             /* one that did not stand in the battle: who it is */
        pb_card(b, &l->mon, r - 168.0f, y - BTL_CARD_H - 5.0f, 0, 0, NULL);
    }
    ui_pop(b->c, dx, 0, &saved);
}
