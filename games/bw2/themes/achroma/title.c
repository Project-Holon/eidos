/*
 * games/bw2/themes/achroma/title.c -- the title menu over the title's own
 * scene: the logo and the save as a card on the left, each row on a card of
 * its own on the right, eidos' buttons on the strip at the foot.  Between
 * them the scene stays free.  From the title the save's card comes from the
 * left and the rows from the right, one after the other.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "../logo.h"

#define CARD_Y   148.0f         /* the save's card, on a canvas of 360 rows */
#define NONE_Y   236.0f         /* the one that says there is none */
#define CARD_END 291.0f
#define CARD_X   214.0f         /* its right end on its first row */
#define ROWS_Y   38.0f
#define ROWS_X   489.0f         /* the first row's left end */
#define STRIP_Y  296.0f
#define CUT      352.0f         /* without a scene: where the paper ends on the foot row, at 640 dots */
#define COMES    18u            /* frames until all of it stands */

typedef struct Page {
    EidosUiCtx *c;
    UiTitlePage *m;
    int light;
    int up;                     /* all but the top bar stands on the foot of a taller window */
    int dx;                     /* how much wider than 640 the canvas is */
    float gone;                 /* 1: not there yet, 0: it stands */
    u32 accent;                 /* what is chosen: Black 2's blue, White 2's red */
    int sideways;               /* the saves change with left and right */
} Page;

/* ---- the ground, when there is no scene ---- */

static void draw_ground(const Page *p)
{
    const UiPageIn *in = &p->m->in;
    AcSheet s = { 0 };
    FxPart f;
    int k;

    if (!fx_part_begin(p->c, &f, "title ground", 0, 0, 0, in->w, in->h)) {
        return;
    }
    s.x = -500.0f;
    s.y = -60.0f;
    s.foot = in->h;
    s.paper = 1;
    s.edge = AC_ORANGE;
    ac_sheet(p->c, &s, &ac_paper);
    for (k = 0; k < 2; k++) {
        const float x = CUT + (float)(p->dx + 5 * k), top = x + (float)in->h * AC_LEAN, w = (float)in->w + 2.0f;
        const FxPoint q[4] = { { top, 0.0f }, { fmaxf(w, top), 0.0f }, { fmaxf(w, top), (float)in->h }, { x, (float)in->h } };

        ac_shape(p->c, q, 4, k == 0 ? AC_BLACK : p->light ? 0xD0D0C8u : 0x383838u, k == 0 ? AC_BLACK : p->light ? 0xC0C0B8u : 0x282828u, 255,
                 k != 0 && !p->light);
    }
    fx_part_end(p->c, &f);
}

/* ---- the save ---- */

/* The card's right end on a row. */
static float card_end(float y)
{
    return CARD_X - (y - CARD_Y) * AC_LEAN;
}

/* The card `in` dots smaller all round; it runs out at the canvas's left. */
static void card_shape(const Page *p, float y0, float in, u32 top, u32 low)
{
    const float a = y0 + in, b = CARD_END - in, x = -9.0f - (float)p->m->in.safe_l;
    const FxPoint q[4] = { { x, a }, { card_end(a) - in * 1.1f, a }, { card_end(b) - in * 1.1f, b }, { x, b } };

    ac_shape(p->c, q, 4, top, low, 255, 0);
}

static void leaning(EidosUiCtx *c, float x, float y, float w, float h, float side, u32 top, u32 low)
{
    const FxPoint q[4] = { { x, y }, { x + w, y }, { x + w - side, y + h }, { x - side, y + h } };

    ac_shape(c, q, 4, top, low, 255, 0);
}

static void draw_badges(EidosUiCtx *c, float x, float y, int won)
{
    int i;

    for (i = 0; i < UI_TITLE_BADGES; i++, x += 12.0f) {
        const int on = i < won;

        leaning(c, x + 4.0f, y, 10.0f, 11.0f, 4.0f, on ? AC_BLACK : 0xA0A098u, on ? AC_BLACK : 0xA0A098u);
        leaning(c, x + 5.0f, y + 1.2f, 7.5f, 8.6f, 3.4f, on ? 0xF8C840u : 0xD8D8D0u, on ? 0xC08010u : 0xD0D0C8u);
    }
}

/* A Key of the Key System, .8 of a dot a part. */
static void draw_key(EidosUiCtx *c, float x, float y, u32 rgb)
{
    static const float part[3][8] = {
        { 4.0f, 0.0f, 12.0f, 0.0f, 9.0f, 8.0f, 1.0f, 8.0f },        /* the bow, the shaft, the bit */
        { 8.0f, 3.0f, 26.0f, 3.0f, 25.0f, 5.4f, 8.0f, 5.4f },
        { 19.0f, 5.0f, 22.0f, 5.0f, 21.0f, 8.6f, 18.0f, 8.6f },
    };
    static const FxPoint hole[4] = { { 5.4f, 2.4f }, { 8.6f, 2.4f }, { 7.6f, 5.6f }, { 4.4f, 5.6f } };
    FxPoint q[4];
    int k, i, j;

    for (k = 0; k < 2; k++) {
        const float g = k == 0 ? 1.4f : 0.0f;
        const u32 v = k == 0 ? AC_BLACK : rgb;

        for (i = 0; i < 3; i++) {
            for (j = 0; j < 4; j++) {
                const float left = i == 1 ? 0.0f : g, top = i == 2 ? 0.0f : g;

                q[j].x = x + part[i][2 * j] * 0.8f + (j == 1 || j == 2 ? g : -left);
                q[j].y = y + part[i][2 * j + 1] * 0.8f + (j >= 2 ? g : -top);
            }
            ac_shape(c, q, 4, v, v, 255, 0);
        }
    }
    for (j = 0; j < 4; j++) {
        q[j].x = x + hole[j].x * 0.8f;
        q[j].y = y + hole[j].y * 0.8f;
    }
    ac_shape(c, q, 4, AC_BLACK, AC_BLACK, 255, 0);
}

static u32 key_rgb(int kind, int look)
{
    switch (kind) {
    case UI_TITLE_KEY_EASY:      return 0x60C848u;
    case UI_TITLE_KEY_CHALLENGE: return 0xE84040u;
    case UI_TITLE_KEY_CITY:      return look == AC_LOOK_WHITE2 ? 0x686878u : 0xF0F0E8u;       /* the other version's: Tower, Treehollow */
    case UI_TITLE_KEY_CHAMBER_1: return 0x90A8B8u;
    default:                     return 0x78D0F0u;
    }
}

/* The place's name in the lines the game gives it, or in lines of its own where those are too long; returns how many. */
static int draw_place(EidosUiCtx *c, const char *name, float x, float y, float right)
{
    static char line[2][96];
    const char *cut = strchr(name, '\n');
    const AcPara q = { NULL, x, y, right, 13.0f, 2, 3, 1, 0, 0 };

    snprintf(line[0], sizeof line[0], "%.*s", cut != NULL ? (int)(cut - name) : (int)strlen(name), name);
    snprintf(line[1], sizeof line[1], "%s", cut != NULL ? cut + 1 : "");
    if (strchr(line[1], '\n') == NULL && fx_text_w(c, line[0], UI_FONT_LARGE, 3) <= right - x && fx_text_w(c, line[1], UI_FONT_LARGE, 3) <= right - x) {
        ac_ink(c, &ac_paper, x, y, line[0], UI_FONT_LARGE, 3);
        ac_ink(c, &ac_paper, x, y + q.step, line[1], UI_FONT_LARGE, 3);
        return line[1][0] != '\0' ? 2 : 1;
    }
    ac_join_lines(line[0], (int)sizeof line[0], name);
    return ac_para(c, &q, line[0]);
}

static void draw_save(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiTitlePage *m = p->m;
    const UiTitleCard *d = &m->card;
    const u32 grey = 0x808078u, word = p->light ? 0xD82020u : 0x0060C0u;
    const float x = 58.0f;
    const char *word_of[4];
    float y, at;
    int i, font, lines = 0;

    ac_ink_in(c, 8.0f, 154.0f, d->label, word, 4);
    if (d->n_save > 1) {
        const float r = card_end(160.0f) - 14.0f;
        char t[24];

        snprintf(t, sizeof t, "%d / %d", d->save, d->n_save);
        ac_ink_in(c, r - 18.0f - fx_text_w(c, t, UI_FONT_LARGE, 3), 157.0f, t, 0x207838u, 3);
        ac_arrow(c, floorf(r - 12.0f), 163.0f, 4.0f, p->sideways ? 2 : 0, word);
        ac_arrow(c, floorf(r), 163.0f, 4.0f, p->sideways ? 3 : 1, word);
    }
    if (d->figure != NULL) {
        fx_image(c, 5.0f, 177.0f, d->figure, 5, 255, 0, 0);
    }
    ac_ink(c, &ac_paper, x, 170.0f, d->name, UI_FONT_LARGE, ac_size_for(c, d->name, card_end(186.0f) - x - 6.0f, 4));
    lines = draw_place(c, d->place, x, 187.0f, card_end(208.0f) - 10.0f);
    y = lines < 2 ? 202.0f : 214.0f;
    word_of[0] = d->time_label;
    word_of[1] = d->time;
    word_of[2] = d->seen[0] != '\0' ? d->seen_label : "";
    word_of[3] = d->seen;
    for (i = 0, at = x; i < 4; i++) {
        at += fx_text_w(c, word_of[i], UI_FONT_LARGE, 3) + (i == 1 ? 10.0f : i < 3 ? 5.0f : 0.0f);
    }
    font = at > card_end(y + 14.0f) + 2.0f ? UI_FONT_MEDIUM : UI_FONT_LARGE;
    for (i = 0, at = x; i < 4; i++) {
        if (i % 2 == 0) {
            fx_text(c, at, y, word_of[i], grey, (s32)ac_paper.ink_shadow, font, 3);
        } else {
            ac_ink(c, &ac_paper, at, y, word_of[i], font, 3);
        }
        at += fx_text_w(c, word_of[i], font, 3) + (i == 1 ? 10.0f : 5.0f);
    }
    ac_ink_in(c, 8.0f, 232.0f, d->badges_label, grey, 3);
    draw_badges(c, 14.0f + fx_text_w(c, d->badges_label, UI_FONT_LARGE, 3), 233.0f, d->n_badge);
    for (i = 0; i < d->n_mon && i < 6; i++) {
        const UiPageMon *q = &d->mon[i];
        const UiImage *im = d->lit && (m->in.frame / 8u) % 2u != 0u && q->icon2 != NULL ? q->icon2 : q->icon;

        if (im != NULL) {
            fx_image(c, 7.0f + 24.0f * (float)i, 248.0f, im, 2, 255, 0, 0);
        }
    }
    for (i = 0; i < d->n_key && i < UI_TITLE_KEYS; i++) {
        draw_key(c, 147.0f - (float)i * 3.4f, 249.0f + (float)i * 9.5f, key_rgb(d->key[i].kind, m->in.look));
    }
    ac_ink_in(c, 8.0f, 274.0f, fx_text_w(c, d->saved, UI_FONT_LARGE, 3) < card_end(286.0f) - 18.0f ? d->saved : d->date, 0x505048u, 3);
}

static u32 card_key(const Page *p)
{
    const UiTitlePage *m = p->m;
    const UiTitleCard *d = &m->card;
    u32 key = fx_key(fx_key(fx_key(0, &d->there, sizeof d->there), &m->on_card, sizeof m->on_card), &d->figure, sizeof d->figure);
    const int step = d->lit ? (int)(m->in.frame / 8u) % 2 : 0;
    int i;

    key = fx_key(fx_key(fx_key(key, &step, sizeof step), &m->in.look, sizeof m->in.look), &p->sideways, sizeof p->sideways);
    if (d->figure != NULL && d->figure->rgba != NULL) {
        key = fx_key(key, d->figure->rgba, (size_t)(d->figure->w * d->figure->h) * 4u);
    }
    key = fx_key_text(fx_key_text(fx_key_text(fx_key_text(key, d->none), d->label), d->name), d->place);
    key = fx_key_text(fx_key_text(fx_key_text(fx_key_text(key, d->time_label), d->time), d->seen_label), d->seen);
    key = fx_key_text(fx_key_text(fx_key_text(key, d->badges_label), d->saved), d->date);
    key = fx_key(fx_key(fx_key(key, &d->n_badge, sizeof d->n_badge), &d->save, sizeof d->save), &d->n_save, sizeof d->n_save);
    for (i = 0; i < d->n_mon && i < 6; i++) {
        key = fx_key(fx_key(key, &d->mon[i].icon, sizeof d->mon[i].icon), &d->mon[i].icon2, sizeof d->mon[i].icon2);
    }
    for (i = 0; i < d->n_key && i < UI_TITLE_KEYS; i++) {
        key = fx_key(key, &d->key[i].kind, sizeof d->key[i].kind);
    }
    return key;
}

static void draw_card(const Page *p)
{
    UiTitleCard *d = &p->m->card;
    const float y0 = d->there ? CARD_Y : NONE_Y;
    const int x = p->m->in.safe_l - (int)(260.0f * p->gone);
    EidosUiRect saved;
    FxPart f;

    ui_push(p->c, x, p->up, &saved);
    if (fx_part_begin(p->c, &f, "title card", card_key(p), -p->m->in.safe_l, (int)CARD_Y - 2, 226 + p->m->in.safe_l, 150)) {
        const float a = y0 + 3.0f, b = CARD_END + 3.0f, left = -9.0f - (float)p->m->in.safe_l;
        const FxPoint q[4] = { { left, a }, { card_end(a) + 3.0f, a }, { card_end(b) + 3.0f, b }, { left, b } };

        ac_shape(p->c, q, 4, 0x101018u, 0x101018u, 89, 0);
        card_shape(p, y0, 0.0f, AC_BLACK, AC_BLACK);
        if (p->m->on_card) {
            card_shape(p, y0, 1.4f, p->accent, p->accent);
        }
        card_shape(p, y0, p->m->on_card ? 4.0f : 1.4f, 0xFCFCF8u, 0xE8E8E0u);
        if (d->there) {
            draw_save(p);
        } else if (d->none[0] != '\0') {
            const int thirds = ac_size_for(p->c, d->none, card_end(270.0f) - 18.0f, 6);

            ac_ink_in(p->c, 12.0f, 254.0f + 2.0f * (float)(6 - thirds), d->none, 0x707068u, thirds);
        }
        fx_part_end(p->c, &f);
    }
    ui_pop(p->c, x, p->up, &saved);
}

/* ---- the rows ---- */

typedef struct Rows {
    float y, step, h;
    int thirds;
} Rows;

static Rows measure(const Page *p)
{
    const UiTitlePage *m = p->m;
    const int large = m->in.large_bars != 0;
    Rows r;
    int i;

    r.y = large ? ROWS_Y + 4.0f : ROWS_Y;
    r.step = m->n_row < 7 ? 42.0f : fminf(36.0f, (STRIP_Y - 2.0f - r.y) / (float)m->n_row);
    r.step = large && m->n_row == 6 ? 41.0f : floorf(r.step);
    r.h = r.step - (r.step < 34.0f ? 4.0f : 6.0f);
    r.thirds = 4;
    for (i = 0; i < m->n_row; i++) {
        if (fx_text_w(p->c, m->row[i].label, UI_FONT_LARGE, 4) >= 122.0f + (float)i * r.step * AC_LEAN) {
            r.thirds = 3;
        }
    }
    return r;
}

static void draw_row(const Page *p, const Rows *r, int i, int press)
{
    const UiTitlePage *m = p->m;
    const float y = r->y + (float)i * r->step, mid = y + r->h / 2.0f;
    AcCard k = { 0 };

    k.x0 = ROWS_X - (y - ROWS_Y) * AC_LEAN;
    k.x1 = 634.0f;
    k.y = y;
    k.h = r->h;
    k.paint = i == m->cur ? AC_CHOSEN : AC_REST;
    k.upright1 = 1;
    k.light = p->light;
    k.flash = i == m->cur && press ? 255 : 0;
    ac_card(p->c, &k, &ac_paper);
    ac_text(p->c, k.x0 + 17.0f, mid - (r->thirds == 4 ? 9.0f : 7.0f), m->row[i].label, AC_WHITE, p->light && i != m->cur, UI_FONT_LARGE,
            r->thirds);
}

/* From the title: each row on its own, the first one first. */
static void rows_come(const Page *p, const Rows *r)
{
    UiTitlePage *m = p->m;
    int i;

    for (i = 0; i < m->n_row; i++) {
        const float from = 0.24f + 0.28f * (float)i / (float)ui_max(m->n_row - 1, 1);
        const int x = p->dx - m->in.safe_r + (int)((270.0f + (float)m->in.safe_r) * bw2_title_away(m, from, from + 0.48f)), on = i == m->cur;
        EidosUiRect saved;
        FxPart f;
        char name[24];

        snprintf(name, sizeof name, "title row %d", i);
        ui_push(p->c, x, p->up, &saved);
        if (fx_part_begin(p->c, &f, name, fx_key_text(fx_key(fx_key(fx_key(0, r, sizeof *r), &on, sizeof on), &m->in.look, sizeof m->in.look), m->row[i].label),
                          380, (int)(r->y + (float)i * r->step) - 3, 260, (int)r->step + 6)) {
            draw_row(p, r, i, 0);
            fx_part_end(p->c, &f);
        }
        ui_pop(p->c, x, p->up, &saved);
    }
}

static void draw_rows(const Page *p)
{
    UiTitlePage *m = p->m;
    const Rows r = measure(p);
    const int x = p->dx - m->in.safe_r + (int)(260.0f * p->gone), press = m->press_age < 4u;
    EidosUiRect saved;
    FxPart f;
    u32 key = fx_key(fx_key(0, &r, sizeof r), &m->cur, sizeof m->cur);
    int i;

    key = fx_key(fx_key(key, &press, sizeof press), &m->in.look, sizeof m->in.look);
    for (i = 0; i < m->n_row; i++) {
        key = fx_key_text(key, m->row[i].label);
    }
    if (m->come < 1.0f) {
        rows_come(p, &r);
    } else {
        ui_push(p->c, x, p->up, &saved);
        if (fx_part_begin(p->c, &f, "title rows", key, 380, (int)r.y - 3, 260, (int)(STRIP_Y - r.y) + 3)) {
            for (i = 0; i < m->n_row; i++) {
                draw_row(p, &r, i, press);
            }
            fx_part_end(p->c, &f);
        }
        ui_pop(p->c, x, p->up, &saved);
    }
    for (i = 0; i < m->n_row; i++) {
        UiSpot *s = &m->row[i].spot;
        const float y = r.y + (float)i * r.step, x0 = ROWS_X - (y - ROWS_Y) * AC_LEAN + r.h / 2.0f * AC_LEAN;

        s->r.x = (int)x0 + p->dx - m->in.safe_r;
        s->r.y = (int)y + p->up;
        s->r.w = (int)(634.0f - x0);
        s->r.h = (int)r.h;
        s->lean_l = AC_LEAN;
        s->lean_r = 0.0f;
        s->turn = 0;
    }
}

/* ---- eidos' buttons ---- */

static float chip_needs(const Page *p, const UiTitleChip *k)
{
    return fx_text_w(p->c, k->label, UI_FONT_LARGE, 3) + fx_text_w(p->c, k->value, UI_FONT_LARGE, 3) + 34.0f;
}

static void draw_strip(const Page *p)
{
    UiTitlePage *m = p->m;
    const int large = m->in.large_bars != 0, down = (int)(43.0f * p->gone);
    const float top = STRIP_Y + (float)p->up, y = top + (large ? 5.0f : 11.0f), h = large ? 24.0f : 26.0f;
    float x = 8.0f + (float)m->in.safe_l, room, lo = 0.0f, hi;
    AcSheet s = { 0 };
    EidosUiRect saved;
    FxPart f;
    u32 key = fx_key(fx_key(0, &m->in.look, sizeof m->in.look), &large, sizeof large);
    int i, n = 0;

    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        const UiTitleChip *k = &m->chip[i];

        n += k->shown != 0;
        key = fx_key_text(fx_key_text(fx_key(fx_key(key, &k->shown, sizeof k->shown), &k->lit, sizeof k->lit), k->label), k->value);
    }
    room = (float)(m->in.w - m->in.safe_l - m->in.safe_r) - 20.0f - 5.0f * (float)(n - 1);
    hi = n < 4 ? room / 4.0f : room;    /* (few of them stand at the left) */
    for (i = 0; i < 30; i++) {          /* all of one width, but one with long words takes room from the others */
        const float mid = (lo + hi) / 2.0f;
        float sum = 0.0f;
        int j;

        for (j = 0; j < UI_TITLE_CHIPS; j++) {
            sum += m->chip[j].shown ? fmaxf(mid, chip_needs(p, &m->chip[j])) : 0.0f;
        }
        if (sum < room) {
            lo = mid;
        } else {
            hi = mid;
        }
    }
    ui_push(p->c, 0, down, &saved);
    i = fx_part_begin(p->c, &f, "title strip", key, 0, (int)top - 5, m->in.w, m->in.h - (int)top + 5);
    if (i) {
        s.x = -90.0f;
        s.y = top;
        s.foot = m->in.h;
        s.light = p->light;
        s.edge = AC_WHITE;
        ac_sheet(p->c, &s, &ac_paper);
    }
    for (n = 0; n < UI_TITLE_CHIPS; n++) {
        UiTitleChip *k = &m->chip[n];
        const float w = fmaxf(lo, chip_needs(p, k));

        memset(&k->spot, 0, sizeof k->spot);
        if (!k->shown) {
            continue;
        }
        if (i) {
            const int light = p->light && !k->lit;
            AcCard q = { 0 };

            q.x0 = x + 5.0f;
            q.x1 = x + 5.0f + w;
            q.y = y;
            q.h = h;
            q.paint = k->lit ? AC_CHOSEN : AC_REST;
            q.light = p->light;
            ac_card(p->c, &q, &ac_paper);
            ac_text(p->c, x + 17.0f, y + 5.0f, k->label, k->lit ? AC_WHITE : light ? 0x909090u : 0xB8C0C8u, light, UI_FONT_LARGE, 3);
            ac_text(p->c, ac_floor(p->c, x + w - 5.0f - fx_text_w(p->c, k->value, UI_FONT_LARGE, 3)), y + 5.0f, k->value,
                    n != UI_TITLE_UPDATE ? AC_WHITE : light ? 0xB05000u : 0xF8B838u, light, UI_FONT_LARGE, 3);
        }
        k->spot.r.x = (int)(x + 5.0f + h / 2.0f * AC_LEAN);
        k->spot.r.y = (int)y;
        k->spot.r.w = (int)w;
        k->spot.r.h = (int)h;
        k->spot.lean_l = k->spot.lean_r = AC_LEAN;
        x += w + 5.0f;
    }
    if (i) {
        fx_part_end(p->c, &f);
    }
    ui_pop(p->c, 0, down, &saved);
}

/* ---- the page ---- */

static void spot_at(UiSpot *s, float x, float y, float w, float h, float lean_r)
{
    memset(s, 0, sizeof *s);
    s->r.x = (int)x;
    s->r.y = (int)y;
    s->r.w = (int)w;
    s->r.h = (int)h;
    s->lean_r = lean_r;
}

static void card_spots(const Page *p)
{
    UiTitlePage *m = p->m;
    const float left = (float)m->in.safe_l, up = (float)p->up;

    spot_at(&m->card.spot, 0.0f, up + (m->card.there ? CARD_Y : NONE_Y), left + (m->card.there ? CARD_X : card_end(NONE_Y)),
            CARD_END - (m->card.there ? CARD_Y : NONE_Y), AC_LEAN);
    memset(&m->card.before, 0, sizeof m->card.before);
    memset(&m->card.after, 0, sizeof m->card.after);
    if (m->card.there && m->card.n_save > 1) {
        const float r = left + floorf(card_end(160.0f) - 14.0f);

        spot_at(&m->card.before, r - 20.0f, up + 153.0f, 14.0f, 20.0f, 0.0f);
        spot_at(&m->card.after, r - 6.0f, up + 153.0f, 14.0f, 20.0f, 0.0f);
    }
}

static void draw_logo(const Page *p, const UiImage *logo, const UiImage *fine, float gone)
{
    const UiPageIn *in = &p->m->in;
    const float x = (float)in->safe_l + 5.0f, y = (float)p->up + (in->large_bars ? 25.0f : 23.0f);

    if (p->m->come < 1.0f) {
        bw2_logo_way(p->c, p->m, x, y, 1.0f);
    } else {
        bw2_logo_draw(p->c, logo, fine, x - floorf(260.0f * gone), y, 1.0f);
    }
}

void ac_title_page(EidosUiCtx *c, UiTitlePage *m)
{
    const int way = m->come < 1.0f;     /* from the title, or back to it */
    const float t = !way && m->in.age < COMES ? 1.0f - ((float)m->in.age + 1.0f) / (float)COMES : 0.0f;
    Page p = { c, m, m->in.look == AC_LOOK_WHITE2, m->in.h - 360, m->in.w - 640, t * t * t, 0, 0 };
    EidosUiRect saved;
    int k, foot = 0;

    p.accent = p.light ? 0xE82020u : 0x60A0F8u;
    m->one_list = 0;
    if (!m->scene) {
        draw_ground(&p);
    }
    if (way) {
        p.gone = bw2_title_away(m, 0.14f, 0.74f);
        draw_card(&p);
        draw_logo(&p, m->logo, m->logo_fine, 0.0f);
        draw_rows(&p);
        p.gone = bw2_title_away(m, 0.30f, 0.86f);
        foot = (int)((float)(m->in.h - (int)STRIP_Y - p.up + 6) * p.gone);
        ui_push(c, 0, foot, &saved);
        p.gone = 0.0f;
        draw_strip(&p);
        ui_pop(c, 0, foot, &saved);
        p.gone = bw2_title_away(m, 0.14f, 0.62f);
    } else {
        draw_logo(&p, m->logo, m->logo_fine, p.gone);
        draw_card(&p);
        draw_rows(&p);
        draw_strip(&p);
    }
    k = -(int)(37.0f * p.gone);
    ui_push(c, 0, k, &saved);
    ac_page_top(c, &m->in, &m->top, AC_ORANGE, AC_ORANGE);
    ui_pop(c, 0, k, &saved);
    ui_push(c, 0, foot, &saved);
    ac_hints(c, &m->in, &m->hints, AC_ORANGE, p.light);
    ui_pop(c, 0, foot, &saved);

    card_spots(&p);
}

/* ---- the save files ---- */

#define FILE_H    46.0f
#define FILE_STEP 52.0f

/* IMPORT and EXPORT, each with what it does under its name. */
static void draw_files(const Page *p, UiSavesPage *m)
{
    const float right = 634.0f + (float)(p->dx - m->in.safe_r);
    float need = 145.0f, left;
    int i;

    for (i = 0; i < UI_SAVES_ROWS; i++) {
        need = fmaxf(need, fmaxf(fx_text_w(p->c, m->row[i].label, UI_FONT_LARGE, 4), fx_text_w(p->c, m->row[i].note, UI_FONT_LARGE, 3)) + 40.0f);
    }
    left = fmaxf(right - need, (float)m->in.safe_l + CARD_X + 30.0f) + floorf(260.0f * p->gone);
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        UiSavesRow *w = &m->row[i];
        const float y = ROWS_Y + (float)p->up + FILE_STEP * (float)i;
        const int chosen = !m->busy && (i == m->cur || w->lit), light = p->light && !chosen;
        const u32 off = p->light ? 0xA8A8A0u : 0x808088u;
        AcCard k = { 0 };
        float x;

        k.x0 = left - FILE_STEP * (float)i * AC_LEAN;
        k.x1 = right + floorf(260.0f * p->gone);
        k.y = y;
        k.h = FILE_H;
        k.paint = chosen ? AC_CHOSEN : AC_REST;
        k.upright1 = 1;
        k.light = p->light;
        ac_card(p->c, &k, &ac_paper);
        x = k.x0 + 20.0f;
        ac_text(p->c, x, y + 6.0f, w->label, w->off || m->busy ? off : AC_WHITE, light && !w->off && !m->busy, UI_FONT_LARGE, 4);
        ac_text(p->c, x - 4.0f, y + 26.0f, w->note, w->off || m->busy ? off : chosen ? 0xE0E8F0u : light ? 0x909090u : 0xB8C0C8u,
                light && !w->off && !m->busy, UI_FONT_LARGE, ac_size_for(p->c, w->note, right - x, 3));
        spot_at(&w->spot, k.x0 + FILE_H / 2.0f * AC_LEAN, y, right - k.x0 - FILE_H / 2.0f * AC_LEAN, FILE_H, 0.0f);
        w->spot.lean_l = AC_LEAN;
    }
}

/* What happened, or where the files are, on the strip at the foot. */
static void draw_told(const Page *p, const UiSavesPage *m)
{
    const float top = STRIP_Y + (float)p->up, x = 14.0f + (float)m->in.safe_l, right = (float)(m->in.w - m->in.safe_r) - 12.0f;
    const int large = m->in.large_bars != 0;
    AcSheet s = { 0 };
    int i;

    if (m->say[0] == '\0' && m->n_folder == 0) {
        return;
    }
    s.x = -90.0f;
    s.y = top;
    s.foot = m->in.h;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(p->c, &s, &ac_paper);
    if (m->say[0] != '\0') {
        const int one = fx_text_w(p->c, m->say, UI_FONT_LARGE, 3) <= right - x;
        const AcPara q = { NULL, x, top + (one ? 16.0f : 8.0f) - (large ? 4.0f : 0.0f), right, 14.0f, 2, 3, 0,
                           !m->say_bad ? AC_WHITE : p->light ? 0xC02020u : 0xF87070u, p->light };

        (void)ac_para(p->c, &q, m->say);
        return;
    }
    for (i = 0; i < m->n_folder && i < 2; i++) {
        const float y = top + (large ? 4.0f : 8.0f) + 14.0f * (float)i;
        const float at = ac_text(p->c, x, y, m->folder_label[i], p->light ? 0x909090u : 0xB8C0C8u, p->light, UI_FONT_LARGE, 3) + 8.0f;

        ac_text(p->c, at, y, m->folder[i], AC_WHITE, p->light, UI_FONT_LARGE, ac_size_for(p->c, m->folder[i], right - at, 3));
    }
}

/* The title menu's saves: its card stays where it is, the rows make room for what can be done with the save. */
void ac_saves_page(EidosUiCtx *c, UiSavesPage *m)
{
    static UiTitlePage as;
    const float t = m->in.age < COMES / 2u ? 1.0f - ((float)m->in.age + 1.0f) / (float)(COMES / 2u) : 0.0f;
    Page p = { c, &as, m->in.look == AC_LOOK_WHITE2, m->in.h - 360, m->in.w - 640, 0.0f, 0, 1 };

    as.in = m->in;
    as.scene = m->scene;
    as.come = 1.0f;
    as.card = m->card;
    p.accent = p.light ? 0xE82020u : 0x60A0F8u;
    if (!m->scene) {
        draw_ground(&p);
    }
    draw_logo(&p, m->logo, m->logo_fine, 0.0f);
    draw_card(&p);
    p.gone = t * t * t;
    draw_files(&p, m);
    draw_told(&p, m);
    ac_page_top(c, &m->in, &m->top, AC_ORANGE, AC_ORANGE);
    ac_hints(c, &m->in, &m->hints, AC_ORANGE, p.light);
    card_spots(&p);
    m->card.spot = as.card.spot;
    m->card.before = as.card.before;
    m->card.after = as.card.after;
}
