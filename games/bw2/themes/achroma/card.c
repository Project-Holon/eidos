/*
 * games/bw2/themes/achroma/card.c -- the Trainer Card: a leaning card in
 * its stage's colour, the facts and the player on its front over the band of
 * the Badges, the records and the signature on its back.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

#define BAND_H    104.0f        /* the Badges' band, from the canvas's foot */
#define CUT       206.0f        /* where its paper begins on the foot row, at 640 dots */
#define BADGE_ROW 58.0f         /* the Badges' middle over the canvas's foot */
#define COLUMN    328.0f        /* the records' second column, at 640 dots */
/* 1: the player's class stands on the title's line and the greeting under the facts, and few records take the whole
 * room.  0: neither, as the page was first drawn. */
#ifndef SAYS
#define SAYS      1
#endif

typedef struct Colours {
    u32 top, low;               /* the card's face */
    u32 row, row_low, stripe;   /* every other fact's row; the thin lines */
    u32 line;                   /* inside the rim */
    u32 word;                   /* the wide letters' lower halves */
} Colours;

/* The card: x0 and x1 are its ends on its middle row. */
typedef struct Card {
    EidosUiCtx *c;
    UiCardPage *m;
    Colours col;
    float x0, x1, my, half;
    float dx;                   /* how far a place at 640 dots moves */
} Card;

/* The first card is blue; a later one takes its colour from the game's own card. */
static Colours colours_of(const UiCardPage *m)
{
    static const Colours blue = { 0x203C88u, 0x142C68u, 0x3058B8u, 0x2848A0u, 0x3058B0u, 0x1038A0u, 0xA8C8F8u };
    static const UiImage *seen;
    static u32 hue;
    const UiImage *im = m->picture[0];
    Colours k;

    if (m->stage <= 0 || im == NULL || im->rgba == NULL) {
        return blue;
    }
    if (seen != im || m->in.age == 0) {
        unsigned long sum[3] = { 0, 0, 0 }, n = 0;
        int i, j;

        for (i = 0; i < im->w * im->h; i++) {
            const u8 *p = im->rgba + (size_t)i * 4u;

            for (j = 0; p[3] != 0 && j < 3; j++) {
                sum[j] += p[j];
            }
            n += p[3] != 0;
        }
        n = n > 0 ? n : 1;
        hue = (u32)(sum[0] / n) << 16 | (u32)(sum[1] / n) << 8 | (u32)(sum[2] / n);
        seen = im;
    }
    k.top = ac_mix(hue, 0u, 0.38f);
    k.low = ac_mix(hue, 0u, 0.55f);
    k.row = ac_mix(hue, 0u, 0.16f);
    k.row_low = ac_mix(hue, 0u, 0.27f);
    k.stripe = ac_mix(hue, 0u, 0.18f);
    k.line = ac_mix(hue, 0u, 0.32f);
    k.word = ac_mix(hue, 0xFFFFFFu, 0.62f);
    return k;
}

/* How far a row's place lies right of the same place on the card's middle row. */
static float lean(const Card *k, float y)
{
    return (k->my - y) * AC_LEAN;
}

/* A strip on the card between two places of the middle row. */
static void strip(const Card *k, float a, float b, float y, float h, u32 top, u32 low, int alpha, int carbon)
{
    const FxPoint p[4] = { { a + lean(k, y), y }, { b + lean(k, y), y }, { b + lean(k, y + h), y + h }, { a + lean(k, y + h), y + h } };

    ac_shape(k->c, p, 4, top, low, alpha, carbon);
}

static void body(const Card *k, float d, u32 top, u32 low, int alpha)
{
    if (k->x1 - k->x0 > 2.12f * d) {
        strip(k, k->x0 + d * 1.06f, k->x1 - d * 1.06f, k->my - k->half + d, 2.0f * (k->half - d), top, low, alpha, 0);
    }
}

static void draw_body(const Card *k, int stripes)
{
    /* front, back; Black 2, White 2 */
    static const u32 rim[2][2][2] = { { { 0x585858u, 0x202020u }, { 0xE8F0F8u, 0xA0B0C8u } }, { { 0xF8F8F8u, 0xC0D0E8u }, { 0x303848u, 0x182030u } } };
    const u32 *r = rim[k->m->face == UI_CARD_BACK][k->m->in.look == AC_LOOK_WHITE2];
    float y;

    body(k, -3.0f, 0x101018u, 0x101018u, 115);
    body(k, 0.0f, 0x101828u, 0x101828u, 255);
    body(k, 1.0f, r[0], r[1], 255);
    body(k, 4.0f, k->col.line, k->col.line, 255);
    body(k, 5.0f, k->col.top, k->col.low, 255);
    for (y = k->my - k->half + 7.0f; stripes && y < k->my + k->half - 5.0f; y += 4.0f) {
        strip(k, k->x0 + 9.5f, k->x1 - 9.5f, y, 1.0f, k->col.stripe, k->col.stripe, 71, 0);
    }
}

/* The ground the card lies on. */
static void ground(EidosUiCtx *c, const UiPageIn *in)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const u32 line = light ? 0xB0B0A8u : 0x505050u;
    int i;

    ac_box(c, 0, 0, in->w, in->h, light ? 0xC4C4BCu : 0x303030u);
    for (i = 0; i < in->w; i += 8) {
        ac_box(c, i, 0, 1, in->h, line);
    }
    for (i = 0; i < in->h; i += 8) {
        ac_box(c, 0, i, in->w, 1, line);
    }
}

/* ---- the front ---- */

/* What the player says, or "". */
static const char *says_of(const UiCardPage *m)
{
    static char says[200];

    ac_join_lines(says, (int)sizeof says, SAYS ? m->words : "");
    return says;
}

/* Is this the thing in hand to be changed? */
static int in_hand(const UiCardPage *m, int what)
{
#ifdef UI_CARD_CHANGES
    return m->change.cur == what && (m->change.can || m->change.on);
#else
    (void)m;
    (void)what;
    return 0;
#endif
}

enum { CHANGE_CLASS, CHANGE_NATURE, CHANGE_WORDS };     /* as UI_CHANGE_* */

/* The ground of a row in hand: black, with a white edge. */
static void draw_hand(const Card *k, float a, float b, float y, float h)
{
    strip(k, a, b, y - 1.0f, h + 2.0f, AC_WHITE, AC_WHITE, 255, 0);
    strip(k, a + 1.2f, b - 1.2f, y, h, 0x404040u, 0x202020u, 255, 0);
}

/* the page's order; a fact the game does not give leaves no gap */
static const u8 k_order[UI_CARD_FACTS] = { UI_CARD_NAME, UI_CARD_NATURE, UI_CARD_ID, UI_CARD_MONEY, UI_CARD_DEX, UI_CARD_TIME };

/* Where the facts stand; the greeting's line stands under them. */
typedef struct Facts {
    float left, right, first, step, h, says_y;
} Facts;

static Facts facts_of(const Card *k, int says)
{
    const float step = (says ? 156.0f : 170.0f) / (float)(k->m->n_fact > 5 ? k->m->n_fact : 5);
    const Facts f = { k->x0 + 16.0f, 400.0f + k->dx, k->my - 76.0f, step, step - 4.0f, k->my + 80.0f };

    return f;
}

static void draw_facts(const Card *k)
{
    EidosUiCtx *c = k->c;
    const UiCardPage *m = k->m;
    const char *says = says_of(m);
    const Facts q = facts_of(k, says[0] != '\0');
    const float h = q.h, left = q.left, right = q.right;
    int i, j, at = 0;

    for (i = 0; i < UI_CARD_FACTS; i++) {
        for (j = 0; j < m->n_fact; j++) {
            const UiCardFact *f = &m->fact[j];
            const float y = q.first + q.step * (float)at, my = y + h / 2.0f, x = left + lean(k, my);
            float value;
            int thirds;

            if (f->kind != k_order[i]) {
                continue;
            }
            at++;
            if (f->kind == UI_CARD_NATURE && in_hand(m, CHANGE_NATURE)) {
                draw_hand(k, left, right, y, h);
            } else if (at % 2 != 0) {
                strip(k, left, right, y, h, k->col.row, k->col.row_low, 255, 0);
            }
            strip(k, left, left + 5.0f, y, h, 0xF8D840u, 0xC89018u, 255, 0);
            thirds = ac_size_for(c, f->value, right - left - 40.0f - fx_text_w(c, f->label, UI_FONT_LARGE, 4), h >= 27.0f ? 6 : 4);
            value = ac_floor(c, right + lean(k, my) - 14.0f - fx_text_w(c, f->value, UI_FONT_LARGE, thirds));
            ac_text(c, x + 18.0f, my - 10.0f, f->label, AC_WHITE, 0, UI_FONT_LARGE, 4);
            ac_text(c, value, my - (thirds == 6 ? 14.0f : thirds == 4 ? 10.0f : 7.0f), f->value, AC_WHITE, 0, UI_FONT_LARGE, thirds);
        }
    }
    if (says[0] != '\0') {
        const float y = q.says_y, x = left + lean(k, y + 8.5f) + 18.0f;
        const int font = fx_text_w(c, says, UI_FONT_LARGE, 3) <= right - left - 24.0f ? UI_FONT_LARGE : UI_FONT_MEDIUM;

        if (in_hand(m, CHANGE_WORDS)) {
            draw_hand(k, left, right, y, 17.0f);
        } else if (at % 2 == 0) {
            strip(k, left, right, y, 17.0f, k->col.row, k->col.row_low, 255, 0);
        }
        strip(k, left, left + 5.0f, y, 17.0f, 0xF8D840u, 0xC89018u, 255, 0);
        ac_text(c, x, y + 1.0f, says, AC_WHITE, 0, font, 3);
    }
}

static float class_y(const Card *k)
{
    return k->my - (k->m->in.large_bars ? 96.0f : 101.0f);
}

/* The player's class at the end of the title's line, over the picture's right edge. */
static void draw_class(const Card *k)
{
    const char *t = k->m->top.right;
    const float y = class_y(k), right = 586.0f + k->dx + lean(k, y + 7.0f);
    const float w = fx_text_w(k->c, t, UI_FONT_LARGE, 3), a = 586.0f + k->dx - w - 14.0f, b = 586.0f + k->dx + 8.0f;
    const int hand = in_hand(k->m, CHANGE_CLASS);

    if (hand) {
        draw_hand(k, a, b, y - 1.0f, 16.0f);
        strip(k, a + 1.2f, a + 6.0f, y - 1.0f, 16.0f, 0xF8D840u, 0xC89018u, 255, 0);
    }
    ac_text(k->c, ac_floor(k->c, right - w), y, t, hand ? AC_WHITE : k->col.word, 0, UI_FONT_LARGE, 3);
}

#ifdef UI_CARD_CHANGES
static void spot_at(const Card *k, UiSpot *s, float a, float b, float y, float h)
{
    s->r.x = (int)(a + lean(k, y + h / 2.0f));
    s->r.y = (int)y;
    s->r.w = (int)(b - a);
    s->r.h = (int)h;
    s->lean_l = s->lean_r = AC_LEAN;
}

/* What can be changed: the class, the nature, the greeting. */
static void change_spots(const Card *k)
{
    UiCardPage *m = k->m;
    const int says = says_of(m)[0] != '\0';
    const Facts q = facts_of(k, says);
    int i, j, at = 0;

    memset(m->change.spot, 0, sizeof m->change.spot);
    if (!m->change.can || !SAYS) {
        return;
    }
    if (m->top.right[0] != '\0') {
        const float w = fx_text_w(k->c, m->top.right, UI_FONT_LARGE, 3);

        spot_at(k, &m->change.spot[UI_CHANGE_CLASS], 586.0f + k->dx - w - 14.0f, 594.0f + k->dx, class_y(k) - 1.0f, 16.0f);
    }
    for (i = 0; i < UI_CARD_FACTS; i++) {
        for (j = 0; j < m->n_fact; j++) {
            if (m->fact[j].kind == k_order[i]) {
                if (k_order[i] == UI_CARD_NATURE) {
                    spot_at(k, &m->change.spot[UI_CHANGE_NATURE], q.left, q.right, q.first + q.step * (float)at, q.h);
                }
                at++;
            }
        }
    }
    if (says) {
        spot_at(k, &m->change.spot[UI_CHANGE_WORDS], q.left, q.right, q.says_y, 17.0f);
    }
}
#endif

static void draw_front(const Card *k)
{
    const UiCardPage *m = k->m;
    const float a = 418.0f + k->dx, b = 588.0f + k->dx, y = k->my - 76.0f;
    const float word = k->my - (m->in.large_bars ? 91.0f : 96.0f);     /* the large bar's clock hangs lower */

    if (ac_word_known(m->top.title)) {
        ac_word(k->c, 100.0f + k->dx, word, m->top.title, AC_WHITE, k->col.word, 0, 6);
    } else {
        ac_text(k->c, 100.0f + k->dx, word - 7.0f, m->top.title, AC_WHITE, 0, UI_FONT_LARGE, 4);
    }
    if (SAYS) {
        draw_class(k);
    }
    draw_facts(k);
    strip(k, a, b, y, 166.0f, 0xF8F8F8u, 0xD8E8F8u, 255, 0);
    strip(k, a + 2.0f, b - 2.0f, y + 2.0f, 162.0f, ac_mix(k->col.top, 0u, 0.1f), ac_mix(k->col.low, 0u, 0.12f), 255, 1);
    if (m->player != NULL) {
        fx_image(k->c, 426.0f + k->dx, k->my - 72.0f, m->player, 6, 255, 0, 0);
    }
}

/* The chosen Badge's words on the band's black side. */
static void draw_badge_words(EidosUiCtx *c, const UiCardPage *m, const AcSheet *s, float top, int light)
{
    const float x = (float)m->in.safe_l + 12.0f, room = ac_edge(s, top + 40.0f) - x - 8.0f;
    const int cur = m->badge_cur;

    if (cur < 0 || cur >= UI_CARD_BADGES) {
        char t[16];

        snprintf(t, sizeof t, "%d", m->n_won);
        ac_text(c, x, top + 12.0f, m->badges_title, 0xF8D840u, light, UI_FONT_LARGE, ac_size_for(c, m->badges_title, room, 4));
        ac_text(c, x, top + 38.0f, t, AC_WHITE, light, UI_FONT_LARGE, 6);
        return;
    }
    if (!m->badge[cur].won) {
        ac_text(c, x, top + 8.0f, "-----", 0x909090u, light, UI_FONT_LARGE, 6);
        return;
    }
    ac_text(c, x, top + 8.0f, m->badge[cur].name, 0xF8D840u, light, UI_FONT_LARGE, ac_size_for(c, m->badge[cur].name, room, 6));
    ac_text(c, x, top + 42.0f, m->badge[cur].place, AC_WHITE, light, UI_FONT_LARGE, 3);
    ac_text(c, x, top + 60.0f, m->badge[cur].leader_name, AC_WHITE, light, UI_FONT_LARGE, 3);
}

/* The ends of a Badge's card on its middle row. */
static void badge_ends(const UiCardPage *m, float my, int i, float *x0, float *x1)
{
    *x0 = CUT + (float)(m->in.w - 640) + ((float)m->in.h - my) * AC_LEAN + 14.0f + (float)i * 50.5f;
    *x1 = i == UI_CARD_BADGES - 1 ? (float)(m->in.w - 6) : *x0 + 47.0f;
}

static void band_spots(UiCardPage *m, float my)
{
    int i;

    for (i = 0; i < UI_CARD_BADGES; i++) {
        const int last = i == UI_CARD_BADGES - 1;
        UiSpot *q = &m->badge[i].spot;
        float x0, x1;

        badge_ends(m, my, i, &x0, &x1);
        q->r.x = (int)(x0 + 36.0f * AC_LEAN);
        q->r.y = (int)my - 36;
        q->r.w = (int)(x1 - x0 - (last ? 36.0f * AC_LEAN : 0.0f));
        q->r.h = 72;
        q->lean_l = AC_LEAN;
        q->lean_r = last ? 0.0f : AC_LEAN;
    }
}

/* The band, `down` dots under its place. */
static void draw_band(EidosUiCtx *c, UiCardPage *m, int down)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float dx = (float)(m->in.w - 640), foot = (float)m->in.h, top = foot - BAND_H - (m->in.large_bars ? 8.0f : 0.0f);
    const float my = top + 46.0f;
    const int y = (int)top - 16;        /* the folder's tab stands over it */
    AcSheet s = { 0 };
    FxPart f;
    u32 key;
    int i;

    key = fx_key(fx_key(0, &light, sizeof light), &m->badge_cur, sizeof m->badge_cur);
    key = fx_key_text(fx_key(key, &m->n_won, sizeof m->n_won), m->badges_title);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        key = fx_key(fx_key(key, &m->badge[i].won, sizeof m->badge[i].won), &m->badge[i].badge, sizeof m->badge[i].badge);
    }
    if (m->badge_cur >= 0 && m->badge_cur < UI_CARD_BADGES) {
        key = fx_key_text(fx_key_text(fx_key_text(key, m->badge[m->badge_cur].name), m->badge[m->badge_cur].place),
                          m->badge[m->badge_cur].leader_name);
    }
    band_spots(m, my);
    if (!fx_part_begin(c, &f, "card band", key, 0, y + down, m->in.w, m->in.h - y)) {
        return;
    }
    ui_push(c, 0, down, NULL);
    s.x = -90.0f;
    s.y = top;
    s.foot = m->in.h;
    s.light = light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, &ac_paper);
    s.x = CUT + dx;
    draw_badge_words(c, m, &s, top, light);
    s.tab = 92.0f;
    s.paper = 1;
    s.edge = AC_GOLD;
    ac_sheet(c, &s, &ac_paper);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        const UiCardBadge *b = &m->badge[i];
        AcCard k = { 0 };

        badge_ends(m, my, i, &k.x0, &k.x1);
        k.y = my - 36.0f;
        k.h = 72.0f;
        k.paint = i == m->badge_cur ? AC_CHOSEN : AC_REST;
        k.upright1 = i == UI_CARD_BADGES - 1;
        k.light = light;
        ac_card(c, &k, &ac_paper);
        if (b->badge != NULL) {
            fx_image(c, floorf(k.x0 + 23.5f) - floorf((float)b->badge->w / 2.0f), floorf(my) - floorf((float)b->badge->h / 2.0f), b->badge, 3,
                     255, 0x181818u, b->won ? 0 : 256);
        }
    }
    ui_pop(c, 0, down, NULL);
    fx_part_end(c, &f);
}

/* ---- the back ---- */

/* The rows that end over the row `foot`, spread over `room`. */
static void draw_records(const Card *k, float room, float foot)
{
    EidosUiCtx *c = k->c;
    UiCardPage *m = k->m;
    const int n = m->records.total, rows = (n + 1) / 2;
    const float most = SAYS && rows < 10 ? 26.0f : 18.6f;       /* few rows stand further apart */
    const float step = rows > 0 ? fminf(most, room / (float)rows) : most, first = k->my - 129.0f, down = fmaxf(step - 18.6f, 0.0f) / 2.0f;
    int i;

    for (i = 0; i < n && i < UI_CARD_RECORDS; i++) {
        const UiCardFact *f = &m->records.row[i];
        const int right = i >= rows;
        const float y = first + (float)(i % rows) * step, mid = y + down + 8.0f;
        const float a = (right ? COLUMN + k->dx : k->x0 + 12.0f), b = (right ? k->x1 - 12.0f : COLUMN - 16.0f + k->dx);
        const float vw = fx_text_w(c, f->value, UI_FONT_LARGE, 3);
        const int font = (float)ui_text_w(f->label, UI_FONT_LARGE) < b - a - vw - 6.0f ? UI_FONT_LARGE : UI_FONT_MEDIUM;

        if (y + step - 1.6f > foot) {
            continue;                           /* the large paper lies there */
        }
        if (i % rows % 2 == 0) {
            strip(k, a - 4.0f, b + 4.0f, y, step - 1.6f, AC_WHITE, AC_WHITE, 28, 0);
        }
        ac_text(c, a + lean(k, mid), y + down + 1.0f, f->label, 0xE0ECFFu, 0, font, 3);
        ac_text(c, b + lean(k, mid) - vw, y + down + 1.0f, f->value, AC_WHITE, 0, UI_FONT_LARGE, 3);
    }
}

#define PAPER_H 66.0f           /* the signature's paper */
#define PAPER_LARGE_H 131.0f    /* and with its dots twice as large */

/* Where the paper stands: its top row, its height, the corner of its dots, how large they are. */
typedef struct Paper {
    float y, h, x, top;
    int scale;
} Paper;

static Paper paper_of(const Card *k)
{
    const float a = k->x0 + 14.0f, b = k->x1 - 12.0f, mid = (a + b) / 2.0f;
    Paper p = { k->my + 64.0f, PAPER_H, 0.0f, 0.0f, 1 };

#ifdef UI_CARD_SIGNING
    if (k->m->sign.on && k->m->sign.large) {
        p.y = k->my - 30.0f;                    /* five rows of records stay over it, the buttons stand under it */
        p.h = PAPER_LARGE_H;
        p.scale = 2;
        p.x = floorf(mid - 192.0f + lean(k, p.y + p.h / 2.0f));
        p.top = floorf(p.y + 1.5f);
        return p;
    }
#endif
    p.x = floorf(mid + lean(k, p.y + 20.0f) - 8.0f - 96.0f);
    p.top = floorf(p.y + 1.0f);
    return p;
}

/* What is written, in blue ink. */
static void draw_ink(const Card *k, const Paper *p)
{
    const UiImage *im = k->m->signature;

    if (im == NULL) {
        return;
    }
#ifdef UI_CARD_SIGNING
    if (k->m->sign.moving) {                    /* one half at a time, in the middle */
        const float half = (float)(UI_SIGN_W / 2 * p->scale), x = p->x + half / 2.0f;

        fx_clip_left(k->c, x, p->top, 0.0f, 0.0f);
        fx_clip_right(k->c, x + half, p->top, 0.0f, 0.0f);
        fx_image(k->c, x - (k->m->sign.half ? half : 0.0f), p->top, im, 3 * p->scale, 255, 0x2040A0u, 256);
        fx_clip_open(k->c);
        return;
    }
#endif
    fx_image(k->c, p->x, p->top, im, 3 * p->scale, 255, 0x2040A0u, 256);
}

static void draw_paper(const Card *k, const Paper *p)
{
    const UiCardPage *m = k->m;
    const float a = k->x0 + 14.0f, b = k->x1 - 12.0f, mid = (a + b) / 2.0f + lean(k, p->y + 20.0f);
#ifdef UI_CARD_SIGNING
    const int empty = m->signature == NULL && !m->sign.on;
#else
    const int empty = m->signature == NULL;
#endif

    strip(k, a, b, p->y, p->h, 0x101828u, 0x101828u, 255, 0);
    strip(k, a + 1.4f, b - 1.4f, p->y + 1.4f, p->h - 2.8f, 0xFCFCF8u, 0xF0F0E8u, 255, 0);
    if (empty) {
        ac_ink_in(k->c, mid - 8.0f - fx_text_w(k->c, m->unsigned_words, UI_FONT_LARGE, 4) / 2.0f, p->y + 24.0f, m->unsigned_words, 0x909088u, 4);
    }
}

#ifdef UI_CARD_SIGNING
/* ---- signing ---- */

/* A button's place on the middle row, its width and its top. */
static void button_at(const Card *k, const Paper *p, int i, float *x, float *w, float *y)
{
    /* beside the dots: the tools at the left end, the paper's own at the right one; under the large paper: a row */
    static const signed char col[UI_SIGN_BUTTONS] = { 0, 0, 1, 1, 2, 2 }, row[UI_SIGN_BUTTONS] = { 0, 1, 0, 1, 1, 0 };
    const float a = k->x0 + 14.0f, b = k->x1 - 12.0f;

    if (p->scale == 2) {
        *w = (b - a - 5.0f * 6.0f) / 6.0f;
        *x = a + (float)i * (*w + 6.0f);
        *y = p->y + p->h + 6.0f;
        return;
    }
    *w = col[i] == 2 ? 74.0f : 62.0f;
    *x = col[i] == 2 ? b - 83.3f : a + 0.7f + 65.0f * (float)col[i];
    *y = p->y + 8.0f + 26.0f * (float)row[i];
}

static int lit(const UiCardSign *s, int i)
{
    return (i == s->tool && !s->moving) || (i == UI_SIGN_ENLARGE && s->large) || (i == UI_SIGN_MOVING && s->moving);
}

static void draw_buttons(const Card *k, const Paper *p)
{
    const UiCardSign *s = &k->m->sign;
    int i;

    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        const u32 face = lit(s, i) ? 0xF0B030u : 0xE0E0D8u;
        float x, w, y, tw;

        if (s->button[i].word == NULL) {
            continue;
        }
        button_at(k, p, i, &x, &w, &y);
        tw = fx_text_w(k->c, s->button[i].word, UI_FONT_LARGE, 3);
        strip(k, x, x + w, y, 22.0f, 0x101010u, 0x101010u, 255, 0);
        strip(k, x + 1.4f, x + w - 1.4f, y + 1.4f, 19.2f, face, face, 255, 0);
        ac_ink_in(k->c, x + (w - tw) / 2.0f + lean(k, y + 11.0f), y + 4.0f, s->button[i].word, s->button[i].off ? 0xA8A8A0u : AC_INK, 3);
    }
}

/* The square the pen or the eraser would draw. */
static void draw_pen(const Card *k, const Paper *p)
{
    const UiCardSign *s = &k->m->sign;
    const int w = s->dot_w * p->scale;
    const int x = (int)(p->x + 0.5f) + (s->dot_x - s->dot_w / 2) * p->scale, y = (int)(p->top + 0.5f) + (s->dot_y - s->dot_w / 2) * p->scale;

    if (s->moving || s->dot_x < 0 || s->dot_y < 0 || w <= 0) {
        return;
    }
    if (s->tool == UI_SIGN_ERASER) {
        ac_box(k->c, x, y, w, w, AC_WHITE);
    }
    ac_box(k->c, x - 1, y - 1, w + 2, 1, 0xE02020u);
    ac_box(k->c, x - 1, y + w, w + 2, 1, 0xE02020u);
    ac_box(k->c, x - 1, y, 1, w, 0xE02020u);
    ac_box(k->c, x + w, y, 1, w, 0xE02020u);
}

static void sign_spots(const Card *k, const Paper *p)
{
    UiCardSign *s = &k->m->sign;
    int i;

    s->paper.r.x = (int)(p->x + 0.5f);
    s->paper.r.y = (int)(p->top + 0.5f);
    s->paper.r.w = UI_SIGN_W * p->scale;
    s->paper.r.h = UI_SIGN_H * p->scale;
    for (i = 0; s->on && i < UI_SIGN_BUTTONS; i++) {
        UiSpot *q = &s->button[i].spot;
        float x, w, y;

        if (s->button[i].word != NULL) {
            button_at(k, p, i, &x, &w, &y);
            q->r.x = (int)(x + lean(k, y + 11.0f));
            q->r.y = (int)y;
            q->r.w = (int)w;
            q->r.h = 22;
            q->lean_l = q->lean_r = AC_LEAN;
        }
    }
}
#endif

/* ---- the page ---- */

/* The name in capitals, as a page's title. */
static const char *title_of(const UiCardPage *m)
{
    static char t[64];
    size_t i;

    snprintf(t, sizeof t, "%s", m->n_fact > 0 && m->fact[0].kind == UI_CARD_NAME ? m->fact[0].value : m->top.title);
    for (i = 0; t[i] != '\0'; i++) {
        const u8 a = (u8)t[i], before = i > 0 ? (u8)t[i - 1] : 0u;

        if ((a >= 'a' && a <= 'z') || (before == 0xC3u && a >= 0xA0u && a < 0xBFu && a != 0xB7u)) {
            t[i] = (char)(a - 0x20u);
        }
    }
    return ac_word_known(t) ? t : m->n_fact > 0 ? m->fact[0].value : t;
}

/* Everything the standing card shows. */
static u32 card_key(const UiCardPage *m)
{
    u32 key = fx_key(fx_key(0, &m->face, sizeof m->face), &m->stage, sizeof m->stage);
    int i;

    key = fx_key(fx_key(key, &m->in.look, sizeof m->in.look), &m->in.large_bars, sizeof m->in.large_bars);
    if (m->face == UI_CARD_BACK) {
        const int is_signed = m->signature != NULL;

        key = fx_key(fx_key_text(key, m->unsigned_words), &is_signed, sizeof is_signed);
#ifdef UI_CARD_SIGNING
        key = fx_key(fx_key(fx_key(key, &m->sign.on, sizeof m->sign.on), &m->sign.tool, sizeof m->sign.tool), &m->sign.large, sizeof m->sign.large);
        key = fx_key(key, &m->sign.moving, sizeof m->sign.moving);
        for (i = 0; m->sign.on && i < UI_SIGN_BUTTONS; i++) {
            key = fx_key_text(fx_key(key, &m->sign.button[i].off, sizeof m->sign.button[i].off), m->sign.button[i].word != NULL ? m->sign.button[i].word : "");
        }
#endif
        for (i = 0; i < m->records.total && i < UI_CARD_RECORDS; i++) {
            key = fx_key_text(fx_key_text(key, m->records.row[i].label), m->records.row[i].value);
        }
        return key;
    }
    key = fx_key_text(fx_key(fx_key(key, &m->player, sizeof m->player), &m->picture[0], sizeof m->picture[0]), m->top.title);
    key = fx_key_text(fx_key_text(key, m->top.right), m->words);
#ifdef UI_CARD_CHANGES
    i = m->change.can || m->change.on ? m->change.cur : -1;
    key = fx_key(key, &i, sizeof i);
#endif
    for (i = 0; i < m->n_fact; i++) {
        key = fx_key_text(fx_key_text(fx_key(key, &m->fact[i].kind, sizeof m->fact[i].kind), m->fact[i].label), m->fact[i].value);
    }
    return key;
}

void ac_card_page(EidosUiCtx *c, UiCardPage *m)
{
    const int back = m->face == UI_CARD_BACK, turning = m->turn_age < UI_CARD_TURN;
    /* it turns about its middle: narrow, then the other face wide again */
    const float t = turning ? fabsf(1.0f - 2.0f * ((float)m->turn_age + 1.0f) / (float)(UI_CARD_TURN + 1)) : 1.0f;
    const float middle = (back ? 321.0f : 320.0f) + (float)(m->in.w - 640) / 2.0f, half = back ? 257.0f : 274.0f;
    const int band = (int)((1.0f - t) * BAND_H);
    const int has_paper = m->signature != NULL || m->unsigned_words[0] != '\0';
    UiPageTop top = m->top;
    Card k = { c, m, colours_of(m), 0.0f, 0.0f, 0.0f, back ? 140.0f : 109.0f, (float)(m->in.w - 640) / 2.0f };
    FxPart f;
    Paper paper;
    int i;

    if (turning) {
        m->records.seen = 0;
    }
    k.x0 = middle - half * t;
    k.x1 = middle + half * t;
    k.my = (back ? 172.0f : 138.0f) + (float)(m->in.h - 360) / 2.0f - (m->in.large_bars ? 2.0f : 0.0f);
    memset(&m->card, 0, sizeof m->card);
    m->picks_badge = 1;
    memset(&m->records.list, 0, sizeof m->records.list);
    for (i = 0; i < UI_CARD_BADGES; i++) {
        memset(&m->badge[i].spot, 0, sizeof m->badge[i].spot);
    }
    paper = paper_of(&k);
#ifdef UI_CARD_SIGNING
    memset(&m->sign.paper, 0, sizeof m->sign.paper);
    for (i = 0; i < UI_SIGN_BUTTONS; i++) {
        memset(&m->sign.button[i].spot, 0, sizeof m->sign.button[i].spot);
    }
#endif
    if (turning) {
        ground(c, &m->in);
        draw_body(&k, 0);
    } else if (fx_part_begin(c, &f, "card", card_key(m), 0, 0, m->in.w, m->in.h)) {
        ground(c, &m->in);
        draw_body(&k, !back);
        if (back) {
            draw_records(&k, has_paper ? 189.0f : 260.0f, paper.y - 4.0f);
            if (has_paper) {
                draw_paper(&k, &paper);
#ifdef UI_CARD_SIGNING
                if (m->sign.on) {
                    draw_buttons(&k, &paper);
                }
#endif
            }
        } else {
            draw_front(&k);
        }
        fx_part_end(c, &f);
    }
    if (!turning && back) {
        draw_ink(&k, &paper);
#ifdef UI_CARD_SIGNING
        if (m->sign.on) {
            draw_pen(&k, &paper);
        }
        if (m->sign.can || m->sign.on) {
            sign_spots(&k, &paper);
        }
#endif
    }
    if (!turning) {
        m->records.seen = back ? m->records.total : 0;      /* all of them, there is nothing to scroll */
        m->card.r.x = (int)(k.x0 + k.half * AC_LEAN);
        m->card.r.y = (int)(k.my - k.half);
        m->card.r.w = (int)(k.x1 - k.x0);
        m->card.r.h = (int)(2.0f * k.half);
        m->card.lean_l = m->card.lean_r = AC_LEAN;
    }
    if (!back) {
        draw_band(c, m, band);
        top.title = title_of(m);
        top.right = m->n_won_words[0] != '\0' ? m->n_won_words : m->top.right;
    } else {
        top.right = m->records_title;
    }
    ac_page_top(c, &m->in, &top, AC_GOLD, AC_GOLD);
    ac_hints(c, &m->in, &m->hints, AC_GOLD, m->in.look == AC_LOOK_WHITE2);
#ifdef UI_CARD_CHANGES
    if (!back && !turning) {
        change_spots(&k);
        ac_answers(c, &m->in, &m->change.ask, (float)(m->in.h - AC_FOOT_H(m->in.large_bars) - 4), AC_GOLD);
    }
#endif
}
