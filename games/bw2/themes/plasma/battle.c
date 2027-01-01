/*
 * games/bw2/themes/plasma/battle.c -- a battle in the Horos and the Helix
 * style: plates with a point, or leaning ones; the words come in from the
 * left at the foot, what can be chosen stands at the right end over it, and
 * the field shows between them.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../pictures.h"
#include "battle_parts.h"
#include "ui_lang.h"

/* ---- a plate ---- */

/* Its outline: `in` dots further in at its ends, `v` at the top and the foot. */
static void outline(const BtlPlate *q, int leans, float in, float v, FxPoint out[6])
{
    const float x = q->x, r = q->x + q->w, y = q->y, h = q->h, x0 = x + in, x1 = r - in;
    const int left = q->ends & BTL_LEFT, right = q->ends & BTL_RIGHT;

    if (leans) {
        const float k = h * 0.30f, d = v * 0.30f;

        out[0] = (FxPoint){ left ? x0 + k - d : x, y + v };
        out[1] = (FxPoint){ right ? x1 - d : r, y + v };
        out[2] = (FxPoint){ right ? x1 - k / 2.0f : r, y + h / 2.0f };
        out[3] = (FxPoint){ right ? x1 - k + d : r, y + h - v };
        out[4] = (FxPoint){ left ? x0 + d : x, y + h - v };
        out[5] = (FxPoint){ left ? x0 + k / 2.0f : x, y + h / 2.0f };
        return;
    }
    out[0] = (FxPoint){ left ? x0 + h * 0.36f : x, y + v };
    out[1] = (FxPoint){ right ? x1 - h * 0.22f : r, y + v };
    out[2] = (FxPoint){ right ? x1 : r, y + h * 0.38f };
    out[3] = (FxPoint){ right ? x1 - h * 0.36f : r, y + h - v };
    out[4] = (FxPoint){ left ? x0 + h * 0.22f : x, y + h - v };
    out[5] = (FxPoint){ left ? x0 : x, y + h * 0.62f };
}

typedef struct Shades {
    u32 left, right, line;
} Shades;

static Shades shades_of(const PlSet *s, const BtlPlate *q)
{
    static const Shades dark[5] = {
        { 0x303640u, 0x262A32u, 0xB4BCC8u }, { 0xF6F8FAu, 0xE2E7EDu, 0 }, { 0, 0, 0 }, { 0x24272Du, 0x1F2227u, 0x5A616Cu }, { 0x303640u, 0x262A32u, 0 },
    };
    static const Shades light[5] = {
        { 0xF8F8F2u, 0xE4E4DCu, 0x5C5F66u }, { 0x2C2F35u, 0x1C1E23u, 0 }, { 0, 0, 0 }, { 0xD2CABEu, 0xCBC2B6u, 0xA09A90u }, { 0xF8F8F2u, 0xE4E4DCu, 0 },
    };
    Shades h = (s->light ? light : dark)[q->state];

    if (q->state == BTL_PRESSED) {
        h.left = q->rgb;
        h.right = pl_mix(q->rgb, 0, 0.12f);
    }
    if (h.line == 0 || q->own) {
        h.line = q->rgb;
    }
    if (q->own) {
        h.left = q->left;
        h.right = q->right;
    }
    return h;
}

void pb_plate(EidosUiCtx *c, const PlSet *s, int leans, const BtlPlate *q)
{
    const Shades h = shades_of(s, q);
    const float bar = q->h > 36.0f ? 7.0f : q->h > 28.0f ? 6.0f : 5.0f;
    const float at = q->x + q->w * (q->ends == BTL_RIGHT ? 0.45f : 0.62f), end = q->x + q->w + 9.0f;
    const FxPoint part[4] = {
        { at, q->y - 4.0f }, { end, q->y - 4.0f }, { end, q->y + q->h + 4.0f }, { at - (q->h + 8.0f) * 0.5f, q->y + q->h + 4.0f },
    };
    BtlPlate low = *q;
    FxPoint p[6], cut[PL_POINTS];
    int n;

    low.y += 2.0f;
    outline(&low, leans, -1.6f, -1.4f, p);
    pl_fill(c, p, 6, 0, 56);
    outline(q, leans, -1.6f, -1.4f, p);
    pl_fill(c, p, 6, PL_INK, 255);
    outline(q, leans, 0.0f, 0.0f, p);
    pl_fill(c, p, 6, h.line, 255);
    outline(q, leans, bar, 1.3f, p);
    pl_fill(c, p, 6, PL_INK, 255);
    outline(q, leans, bar + 1.7f, 1.3f, p);
    pl_fill(c, p, 6, h.left, 255);
    n = pl_inside(part, 4, p, 6, cut);
    if (n >= 3) {
        pl_fill(c, cut, n, h.right, 255);
    }
}

/* Whether a plate in that state is dark. */
static int is_dark(const PlSet *s, int state)
{
    return state == BTL_PRESSED || (state == BTL_CHOSEN) == s->light;
}

u32 pb_ink(const PlSet *s, int state)
{
    if (state == BTL_OFF) {
        return s->light ? 0x8A8478u : 0x6A717Eu;
    }
    return state == BTL_PRESSED ? 0xFFFFFFu : is_dark(s, state) ? PL_PAPER : PL_INK;
}

void pb_text(EidosUiCtx *c, const PlSet *s, int state, float x, float y, const char *t, int thirds)
{
    if (is_dark(s, state)) {
        pl_text_deep(c, x, y - 7.5f * fx_dot(c, thirds), t, pb_ink(s, state), thirds);
    } else {
        pl_text(c, x, y, t, pb_ink(s, state), -1, thirds);
    }
}

/* ---- the words at the foot ---- */

#define WORDS_X 14.0f
#define WORDS_END 30.0f         /* from the last letter to the plate's end    */
#define WORDS_LEAST 216.0f
#define LETTERS_LEAST 360.0f

/* The plate they stand on, w dots from the safe edge; the row it begins on. */
static float words_plate(const Btl *b, float w, float h, int state, u32 rgb)
{
    const float l = (float)b->m->in.safe_l;
    const BtlPlate q = { .x = -20.0f, .y = b->low - h, .w = l + w + 20.0f, .h = h, .ends = BTL_RIGHT, .state = state, .rgb = rgb };
    const float at[3] = { q.w, q.y, h };
    const u32 v[3] = { rgb, (u32)state, (u32)b->s->light };
    FxPart part;

    if (pl_part(b->c, &part, "battle words", 0, fx_key(fx_key(0, at, sizeof at), v, sizeof v), 0.0f, q.y - 2.0f, l + w + 2.0f, b->low + 4.0f)) {
        pb_plate(b->c, b->s, b->leans, &q);
        fx_part_end(b->c, &part);
    }
    return q.y;
}

static s32 plain_shadow(const PlSet *s)
{
    return s->light ? -1 : (s32)PL_SHADOW;
}

/* The interface's own: one line, or up to three smaller ones. */
static void say_words(const Btl *b, const char *t, float edge)
{
    const float l = (float)b->m->in.safe_l, room = edge - l - WORDS_X - WORDS_END;
    const u32 ink = b->s->light ? PL_INK : PL_PAPER;
    const s32 shadow = plain_shadow(b->s);
    char line[3][PL_LINE];
    float w = fx_text_w(b->c, t, UI_FONT_LARGE, 4), y;
    int i, n;

    if (t[0] == '\0') {
        return;
    }
    if (w <= room && strchr(t, '\n') == NULL) {
        y = words_plate(b, fmaxf(w + WORDS_X + WORDS_END, WORDS_LEAST), 32.0f, BTL_REST, 0);
        pl_text(b->c, l + WORDS_X, y + 16.0f, t, ink, shadow, 4);
        return;
    }
    n = pl_lines(b->c, t, fminf(room, 300.0f), 3, 3, line);
    if (n > 2) {
        n = pl_lines(b->c, t, room, 3, 3, line);
    }
    for (w = 0.0f, i = 0; i < n; i++) {
        w = fmaxf(w, fx_text_w(b->c, line[i], UI_FONT_LARGE, 3));
    }
    y = words_plate(b, fmaxf(w + WORDS_X + WORDS_END, WORDS_LEAST), n > 2 ? 46.0f : 32.0f, BTL_REST, 0);
    for (i = 0; i < n; i++) {
        pl_text(b->c, l + WORDS_X, y + (n == 1 ? 16.0f : 8.4f + 14.2f * (float)i), line[i], ink, shadow, 3);
    }
}

/* What a message says of a hit, in its colour (UiBattleSay.matchup); 0: a plain one. */
static u32 matchup_rgb(const PlSet *s, int matchup)
{
    static const u32 dark[6] = { 0xE8DCC0u, 0xD9485Au, 0xFFB3C1u, 0, 0x7FD98Cu, 0x7DB3FFu };
    static const u32 light[6] = { 0x8A6A10u, 0x861523u, 0xC00A3Au, 0, 0x14702Au, 0x0048B0u };

    return matchup < 0 || matchup > 5 ? 0 : (s->light ? light : dark)[matchup];
}

u32 pb_type_rgb(int type)
{
    return type == 0 ? 0xA09684u : type > 0 && type != UI_TYPE_UNKNOWN ? pl_type_colours(type)->field : 0x707680u;
}

static int luma(u32 rgb)
{
    return (int)((rgb >> 16 & 0xFF) * 3 + (rgb >> 8 & 0xFF) * 6 + (rgb & 0xFF)) / 10;
}

/* A type's colour as letters on the words' plate: as far from the plate as it takes to be read (Dark's own is a deep grey). */
static u32 type_letters(int type, int light)
{
    const u32 field = pb_type_rgb(type), away = light ? PL_INK : 0xFFFFFFu;
    float t = 0.32f;
    u32 rgb = pl_mix(field, away, t);

    while (t < 0.8f && (light ? luma(rgb) > 105 : luma(rgb) < 150)) {
        t += 0.08f;
        rgb = pl_mix(field, away, t);
    }
    return rgb;
}

/* The game's own, as it prints them. */
static void say_letters(const Btl *b)
{
    const UiBattleSay *q = &b->m->say;
    const u32 told = matchup_rgb(b->s, q->matchup), ink = told != 0 ? told : b->s->light ? PL_INK : PL_PAPER, shadow = b->s->light ? 0xF0F0EAu : PL_SHADOW;
    const float dot = fx_dot(b->c, 4), x = (float)b->m->in.safe_l + WORDS_X;
    const int n = q->lines > 1 ? 2 : 1;
    float w = 0.0f, y;
    int i;

    for (i = 0; i < n; i++) {
        float is = 0.0f;

        (void)fx_letters(NULL, q->letters, i, 0.0f, 0.0f, 0, 0, 3, &is, NULL);
        w = fmaxf(w, is * dot);
    }
    y = words_plate(b, fmaxf(w + WORDS_X + WORDS_END + 8.0f, LETTERS_LEAST), n > 1 ? 44.0f : 32.0f, BTL_REST, 0);
    for (i = 0; i < n; i++) {
        const float top = y + (n > 1 ? 1.5f + 19.0f * (float)i : 5.5f);

        (void)fx_letters(b->c, q->letters, i, x, top, ink, shadow, 4, NULL, NULL);
        if (q->move_type >= 0 && q->move_line == i && q->move_w > 0) {      /* the move it names, in its type's colour */
            const float from = x + (float)q->move_x * dot;
            const u32 rgb = type_letters(q->move_type, b->s->light);
            EidosUiRect saved;

            ui_push(b->c, 0, 0, &saved);
            ui_clip(b->c, (int)from, (int)top - 2, (int)((float)q->move_w * dot) + 2, 26);
            (void)fx_letters(b->c, q->letters, i, x, top, rgb, shadow, 4, NULL, NULL);
            ui_pop(b->c, 0, 0, &saved);
        }
    }
    if (q->wait) {
        pl_arrow(b->c, (float)b->m->in.safe_l + fmaxf(w + WORDS_X + WORDS_END + 8.0f, LETTERS_LEAST) - 28.0f, y + (n > 1 ? 32.0f : 20.0f), 1.0f, 4.5f,
                 b->s->light ? PL_INK : PL_PAPER);
    }
}

/* ---- a move's facts ---- */

#define FACTS_LEAST 250.0f

/* While one list is open the piece only grows, so that it does not jump from row to row. */
static struct {
    int state;
    u32 age;
    float w;
    int n;
} g_facts;

static float fact(const Btl *b, float x, float y, const char *name, int value)
{
    const s32 shadow = plain_shadow(b->s);
    char t[16];

    pl_text(b->c, x, y, name, b->s->dim, shadow, 3);
    x += fx_text_w(b->c, name, UI_FONT_LARGE, 3) + 6.0f;
    pl_text(b->c, x, y, pl_move_figure(value, t), b->s->light ? PL_INK : PL_PAPER, shadow, 4);
    return x + fx_text_w(b->c, "100", UI_FONT_LARGE, 4);
}

static void move_facts(const Btl *b, float edge)
{
    static const char *const kind[3] = { "kind-physical", "kind-special", "kind-status" };
    const UiBattleInfo *q = &b->m->info;
    const float l = (float)b->m->in.safe_l, room = edge - l - WORDS_X - WORDS_END;
    const char *const power = ui_tr("Power"), *const accuracy = ui_tr("Accuracy");
    const float head = 110.0f + fx_text_w(b->c, power, UI_FONT_LARGE, 3) + fx_text_w(b->c, accuracy, UI_FONT_LARGE, 3) + 2.0f * fx_text_w(b->c, "100", UI_FONT_LARGE, 4)
        + 26.0f + 26.0f;
    char line[3][PL_LINE];
    float w = fmaxf(head, FACTS_LEAST), y, x;
    int i, n = pl_lines(b->c, q->about, fminf(room, 280.0f), 3, 3, line);

    if (n > 2) {
        n = pl_lines(b->c, q->about, room, 3, 3, line);
    }
    for (i = 0; i < n; i++) {
        w = fmaxf(w, fx_text_w(b->c, line[i], UI_FONT_LARGE, 3) + WORDS_X + WORDS_END);
    }
    if (g_facts.state != b->m->state || b->m->in.age < g_facts.age) {
        g_facts.w = 0.0f;
        g_facts.n = 2;
    }
    g_facts.state = b->m->state;
    g_facts.age = b->m->in.age;
    g_facts.w = fmaxf(g_facts.w, w);
    g_facts.n = n > g_facts.n ? n : g_facts.n;
    y = words_plate(b, g_facts.w, 26.0f + 14.0f * (float)g_facts.n, BTL_COLOUR, pb_type_rgb(q->type));
    pl_type_sized(b->c, l + 12.0f, y + 1.0f, q->type, 4);
    if (q->category >= 0 && q->category < 3) {
        fx_image(b->c, l + 58.0f, y + 1.0f, bw2_picture(kind[q->category]), 4, 255, 0, 0);
    }
    x = fact(b, l + 110.0f, y + 11.0f, power, q->power);
    (void)fact(b, x + 14.0f, y + 11.0f, accuracy, q->accuracy);
    pl_box(b->c, 0.0f, y + 21.6f, l + g_facts.w - 26.0f, y + 22.4f, b->s->light ? 0xB4AEA2u : 0x4A505Cu, 255);
    for (i = 0; i < n; i++) {
        pl_text(b->c, l + WORDS_X, y + 29.9f + 14.0f * (float)i, line[i], b->s->light ? PL_INK : PL_PAPER, plain_shadow(b->s), 3);
    }
}

static int is_a_move(const UiBattle *m)
{
    return m->state == UI_BTL_MOVES || m->state == UI_BTL_MON_MOVES || m->state == UI_BTL_FORGET;
}

static void words(const Btl *b, float edge)
{
    const UiBattle *m = b->m;
    const int item = m->state == UI_BTL_ITEMS || m->state == UI_BTL_POCKETS;

    if (m->refusal != NULL && m->refusal[0] != '\0') {
        say_words(b, m->refusal, edge);
    } else if (is_a_move(m) && m->info.name != NULL && m->info.name[0] != '\0') {
        move_facts(b, edge);
    } else if (item && m->info.about != NULL && m->info.about[0] != '\0') {
        say_words(b, m->info.about, edge);
    } else if (m->say.letters != NULL && m->state != UI_BTL_PARTY && m->state != UI_BTL_PARTY_MENU) {
        say_letters(b);
    } else if (m->say.words != NULL) {
        say_words(b, m->say.words, edge);
    }
}

/* ---- the page ---- */

/* The Balls stand at the right end of the key hints: these keep clear of them. */
static void hints(const Btl *b)
{
    UiPageIn in = b->m->in;
    int i, n = 0;

    for (i = 0; i < 6; i++) {
        n += b->m->balls[0][i] != 0;
    }
    if (n > 0) {
        in.safe_r += 10 + (int)(6.0f * pb_ball_step(b->c));
    }
    pl_hints(b->c, &in, &b->m->hints, b->s->accent);
}

void pl_battle(EidosUiCtx *c, int leans, UiBattle *m)
{
    Btl b = { 0 };
    BtlList list;

    if (m->state == UI_BTL_STORY) {
        pl_story(c, leans, m);
        return;
    }
    b.c = c;
    b.s = pl_set(m->in.look);
    b.m = m;
    b.leans = leans;
    b.w = (float)m->in.w;
    m->foot_h = pl_foot_h(&m->in);
    b.foot = (float)(m->in.h - m->foot_h);
    b.low = b.foot - 6.0f;
    pb_list_place(&b, &list);
    if (m->state == UI_BTL_TARGET) {
        pb_aims(&b);
    }
    pb_hp_plates(&b);
    pb_abilities(&b);
    if (m->level.up) {
        pb_level(&b);
    }
    words(&b, pb_list_edge(&b, &list));
    pb_list_draw(&b, &list);
    hints(&b);
    pb_balls(&b);
}
