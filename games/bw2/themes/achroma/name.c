/*
 * games/bw2/themes/achroma/name.c -- the name entry: who gets the name
 * stands on the page over a black strip with the question and the letters so
 * far; the pages of letters are folder tabs of the paper.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"

#define PAPER_X 172.0f
#define SHEET_Y 49.0f
#define STRIP_Y 238.0f
#define NAME_RGB 0x38C8A0u
#define KEY_BLUE 0xA8B8D8u
#define GREY 0x909090u
#define KEY_STEP 13.1f          /* half a key */
#define KEY_W 23.5f
#define FOOT_ROW 317.0f

typedef struct Page {
    EidosUiCtx *c;
    UiNamePage *m;
    AcSheet s;
    int   light;
    float up;                   /* the left side stands this much higher: the large bars need the room */
    float first, step;          /* the rows of keys */
} Page;

/* ---- the left side ---- */

/* The game's slanted light behind who stands there. */
static void slant_light(EidosUiCtx *c, const UiPageIn *in)
{
    static const int stop[4] = { 8, 18, 118, 128 }, a[3] = { 15, 31, 15 };
    const int sub = fx_sub(c);
    int y, i;

    for (i = 0; ac_fine(c) && i < 3; i++) {
        const float top = 360.0f * AC_LEAN + (float)(in->w - 640) / 2.0f, foot = (360.0f - (float)in->h) * AC_LEAN + (float)(in->w - 640) / 2.0f;
        const float l = (float)stop[i], r = (float)stop[i + 1], h = (float)in->h;
        const FxPoint p[4] = { { top + l, 0.0f }, { top + r, 0.0f }, { foot + r, h }, { foot + l, h } };

        ac_shape(c, p, 4, AC_WHITE, AC_WHITE, a[i], 0);
    }
    for (y = ac_fine(c) ? in->h * sub : 0; y < in->h * sub; y++) {
        const float x = (360.0f - ((float)y + 0.5f) / (float)sub) * AC_LEAN + (float)(in->w - 640) / 2.0f;

        for (i = 0; i < 3; i++) {
            fx_run_px(c, (int)((x + (float)stop[i]) * (float)sub), (int)((x + (float)stop[i + 1]) * (float)sub), y, AC_WHITE, a[i]);
        }
    }
}

static void draw_left_ground(const Page *p)
{
    AcSheet s = { 0 };

    ac_grid(p->c, &p->m->in);
    slant_light(p->c, &p->m->in);
    s.x = -90.0f;
    s.y = STRIP_Y - p->up;
    s.foot = 360;
    s.light = p->light;
    s.edge = AC_WHITE;
    ac_sheet(p->c, &s, &ac_paper);
}

static void draw_question(const Page *p, float x, float y)
{
    EidosUiCtx *c = p->c;
    const char *const q = p->m->question, *const cut = strchr(q, '\n');
    const float room = p->s.x + (360.0f - y - 34.0f) * AC_LEAN - 12.0f - x;
    char t[128];
    int i;

    for (i = 0; i < 2; i++) {
        const char *const from = i == 0 ? q : cut + 1;

        snprintf(t, sizeof t, "%.*s", i == 0 && cut != NULL ? (int)(cut - q) : (int)strcspn(from, "\n"), from);
        if (cut == NULL && fx_text_w(c, t, UI_FONT_LARGE, 3) > room) {
            const AcPara words = { NULL, x, y + 7.0f, x + room, 14.0f, 2, 3, 0, AC_WHITE, p->light };

            ac_para(c, &words, t);
            return;
        }
        ac_text(c, x, y + (cut == NULL ? 10.0f : 7.0f + 14.0f * (float)i), t, AC_WHITE, p->light, UI_FONT_LARGE,
                cut == NULL ? ac_size_for(c, t, room, 4) : 3);
        if (cut == NULL) {
            return;
        }
    }
}

/* One line of text over its rule, with the caret: a longer one is shown from where the caret is in sight. */
static void draw_line(const Page *p, float x, float y)
{
    EidosUiCtx *c = p->c;
    const char *s = p->m->line, *const caret = s + p->m->line_at;
    const float room = p->s.x + (360.0f - y - 66.0f) * AC_LEAN - 14.0f - x;
    char t[200];
    float at;
    size_t n;

    for (;;) {
        snprintf(t, sizeof t, "%.*s", (int)(caret - s), s);
        at = fx_text_w(c, t, UI_FONT_LARGE, 4);
        if (at <= room - 6.0f || s >= caret) {
            break;
        }
        do {
            s++;
        } while (((u8)*s & 0xC0u) == 0x80u);
    }
    snprintf(t, sizeof t, "%s", s);
    for (n = strlen(t); n > 0 && fx_text_w(c, t, UI_FONT_LARGE, 4) > room; n = strlen(t)) {
        do {
            n--;
        } while (n > 0 && ((u8)t[n] & 0xC0u) == 0x80u);
        t[n] = '\0';
    }
    ac_box(c, (int)x, (int)y + 66, (int)room, 2, GREY);
    ac_text(c, x, y + 46.0f, t, AC_WHITE, p->light, UI_FONT_LARGE, 4);
    ac_box(c, (int)(x + at) + 1, (int)y + 46, 2, 18, p->light ? 0x10A8C8u : 0x40F0F8u);
}

static void draw_name(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiNamePage *m = p->m;
    const float x = (float)m->in.safe_l + 14.0f, y = STRIP_Y - p->up;
    char t[16];
    int i;

    draw_question(p, x, y);
    if (m->line != NULL) {
        draw_line(p, x, y);
    }
    for (i = 0; i < m->max && m->line == NULL; i++) {
        const float at = x + (float)i * 17.0f;

        ac_box(c, (int)at, (int)y + 66, 14, 2, i == m->at && !m->done ? (p->light ? 0x10A8C8u : 0x40F0F8u) : GREY);
        if (i < m->n) {
            ac_text(c, floorf(at + 7.0f - fx_text_w(c, m->letter[i], UI_FONT_LARGE, 6) / 2.0f), y + 38.0f, m->letter[i], AC_WHITE, p->light,
                    UI_FONT_LARGE, 6);
        }
    }
    snprintf(t, sizeof t, "%d/%d", m->n, m->max);
    ac_text(c, x, y + 76.0f, t, KEY_BLUE, p->light, UI_FONT_LARGE, 3);
}

/* ---- the keys ---- */

static float key_x(const Page *p, int col, float my)
{
    return ac_edge(&p->s, my) + 13.0f + (float)col * KEY_STEP;
}

static void draw_key(const Page *p, int col, int row, const char *word, int chosen, UiSpot *spot)
{
    EidosUiCtx *c = p->c;
    const float my = p->first + (float)row * p->step, h = p->step - 5.0f, x = key_x(p, col, my);
    const int light = p->light && !chosen;
    const UiImage *im = NULL;
    AcCard k = { 0 };

    k.x0 = x;
    k.x1 = x + KEY_W;
    k.y = my - h / 2.0f;
    k.h = h;
    k.paint = chosen ? AC_CHOSEN : AC_REST;
    k.light = p->light;
    /* a coloured end that lies outside: the face of the cards with one, dark and folded, without the wide light */
    k.cap = -8.0f;
    k.cap_rgb = AC_WHITE;
    ac_card(c, &k, &ac_paper);
    /* (the game's own letters for them are U+246D and U+246E) */
    if (strcmp(word, "\xE2\x99\x82") == 0 || strcmp(word, "\xE2\x91\xAD") == 0) {
        im = ac_picture("sex-male");
    } else if (strcmp(word, "\xE2\x99\x80") == 0 || strcmp(word, "\xE2\x91\xAE") == 0) {
        im = ac_picture("sex-female");
    }
    if (im != NULL) {
        fx_image(c, floorf(x + (KEY_W - (float)im->w) / 2.0f), my - (float)im->h / 2.0f, im, 3, 255, 0, 0);
    } else {
        ac_text(c, x + 12.0f - fx_text_w(c, word, UI_FONT_LARGE, 5) / 2.0f, my - 13.0f, word, AC_WHITE, light, UI_FONT_LARGE, 5);
    }
    if (spot != NULL) {
        spot->r.x = (int)(x + h / 2.0f * AC_LEAN);
        spot->r.y = (int)(my - p->step / 2.0f);
        spot->r.w = (int)(KEY_W + 3.0f);
        spot->r.h = (int)p->step;
        spot->lean_l = spot->lean_r = AC_LEAN;
    }
}

static void draw_keys(const Page *p)
{
    UiNamePage *m = p->m;
    unsigned char there[8][64];
    int i, row, col;

    memset(there, 0, sizeof there);
    for (i = 0; i < m->n_key; i++) {
        if (m->key[i].row < 8 && m->key[i].col < 64) {
            there[m->key[i].row][m->key[i].col] = 1;
        }
    }
    /* the empty places of the field: A types a space on them */
    for (row = 0; row < m->rows && row < 8 && m->cols == 26; row++) {
        for (col = 0; col + 1 < m->cols; col += 2) {
            if (!there[row][col] && !(row == m->cur_row && col == m->cur_col)) {
                const float my = p->first + (float)row * p->step, h = p->step - 8.0f, x = key_x(p, col, my) - h / 2.0f * AC_LEAN;
                const FxPoint q[4] = { { x + h * AC_LEAN, my - h / 2.0f }, { x + KEY_W + h * AC_LEAN, my - h / 2.0f }, { x + KEY_W, my + h / 2.0f }, { x, my + h / 2.0f } };

                ac_shape(p->c, q, 4, 0, 0, 18, 0);
            }
        }
    }
    for (i = 0; i < m->n_key; i++) {
        draw_key(p, m->key[i].col, m->key[i].row, m->key[i].word, i == m->cur || i == m->hot, &m->key[i].spot);
    }
    if (m->cur < 0 && m->cur_col >= 0) {
        draw_key(p, m->cur_col, m->cur_row, "", 1, NULL);
    }
}

static void draw_buttons(const Page *p)
{
    UiNamePage *m = p->m;
    UiPageButton *const b = m->button;
    UiPageButton *const foot[2] = { &b[UI_NAME_DELETE], &b[UI_NAME_OK] };
    const float y = ac_foot_row(&m->in, FOOT_ROW);
    float over = y - 41.0f;

    if (m->n_bar > 0) {             /* eidos' own, in its cursor's order: two and two, the last two at the foot */
        const int rows = (m->n_bar + 1) / 2;
        int i;

        for (i = 0; i < rows; i++) {
            const int first = i == 0 ? 0 : 2 * i - (m->n_bar & 1), alone = i == 0 && (m->n_bar & 1);
            UiPageButton *const two[2] = { &m->bar[first], alone ? NULL : &m->bar[first + 1] };
            const int shift = m->shift && m->bar_shift >= first && m->bar_shift < first + (alone ? 1 : 2);

            ac_pair(p->c, &p->s, &m->in, y - 41.0f * (float)(rows - 1 - i), two, shift ? 0xF8D840u : NAME_RGB);
        }
        return;
    }

    if (b[UI_NAME_DELETE].shown) {
        ac_pair(p->c, &p->s, &m->in, y, foot, NAME_RGB);
    }
    if (b[UI_NAME_SHIFT].shown) {
        UiPageButton *const two[2] = { &b[UI_NAME_SHIFT], &b[UI_NAME_SPACE] };
        const int lit = b[UI_NAME_SHIFT].lit;

        b[UI_NAME_SHIFT].lit |= m->shift;
        ac_pair(p->c, &p->s, &m->in, over, two, m->shift ? 0xF8D840u : NAME_RGB);
        b[UI_NAME_SHIFT].lit = lit;
        over -= 41.0f;
    }
    if (b[UI_NAME_BACK].shown) {
        UiPageButton *const one[2] = { &b[UI_NAME_BACK], NULL };

        ac_pair(p->c, &p->s, &m->in, over, one, NAME_RGB);
    }
}

/* The names that are ready to be taken: cards on the page's own ground, over the strip. */
static void draw_ready(const Page *p)
{
    UiNamePage *m = p->m;
    const float x = (float)m->in.safe_l + 14.0f, h = 36.0f, gap = 46.0f, first = STRIP_Y - p->up - 30.0f - gap * (float)(m->n_ready - 1);
    int i;

    for (i = 0; i < m->n_ready; i++) {
        UiPageButton *b = &m->ready[i];
        const float my = first + gap * (float)i, end = ac_edge(&p->s, my + h / 2.0f) - 14.0f;
        const int on = b->lit && !b->off;
        AcCard k = { 0 };

        k.x0 = x;
        k.x1 = end;
        k.y = my - h / 2.0f;
        k.h = h;
        k.tab = 42.0f;
        k.cap = 8.0f;
        k.cap_rgb = b->off ? 0x808080u : NAME_RGB;
        k.paint = on ? AC_CHOSEN : AC_REST;
        k.light = p->light;
        ac_card(p->c, &k, &ac_paper);
        ac_text(p->c, x + 34.0f, my - 10.0f, b->off ? "-" : b->label, b->off ? GREY : AC_WHITE, p->light && !on, UI_FONT_LARGE,
                ac_size_for(p->c, b->label, end - x - 48.0f, 4));
        memset(&b->spot, 0, sizeof b->spot);
        b->spot.r.x = (int)(x + h / 2.0f * AC_LEAN);
        b->spot.r.y = (int)k.y;
        b->spot.r.w = (int)(end - x);
        b->spot.r.h = (int)h;
        b->spot.lean_l = b->spot.lean_r = AC_LEAN;
    }
}

/* ---- the page ---- */

void ac_name(EidosUiCtx *c, UiNamePage *m)
{
    static const UiSpot none;
    const int light = m->in.look == AC_LOOK_WHITE2, tight = m->in.large_bars && m->in.h < 372;
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, NAME_RGB), light, tight ? 15.0f : 0.0f, 78.0f, 42.0f };
    const char *name[4];
    UiSpot spot[4];
    FxPart f;
    float at, foot;
    u32 key;
    int i;

    for (i = 0; i < UI_NAME_KEYS; i++) {
        m->key[i].spot = none;
    }
    for (i = 0; i < UI_NAME_BUTTONS; i++) {
        m->button[i].spot = none;
    }
    p.s.y = SHEET_Y + (tight ? 4.0f : 0.0f);
    /* more rows of buttons, or the large bars: the keys' rows are lower */
    p.first += p.s.y - SHEET_Y;
    {
        const int more = m->n_bar > 0 ? (m->n_bar - 1) / 2 : m->button[UI_NAME_SHIFT].shown + m->button[UI_NAME_BACK].shown;
        const float room = ac_foot_row(&m->in, FOOT_ROW) - 20.0f - 41.0f * (float)more - p.first + 18.0f;

        if (m->rows > 0 && (float)m->rows * p.step > room) {
            p.step = floorf(room / (float)m->rows);
        }
    }
    key = fx_key(fx_key(0, &light, sizeof light), &m->in.large_bars, sizeof m->in.large_bars);
    if (fx_part_begin(c, &f, "name ground", key, 0, 0, m->in.w, m->in.h)) {
        draw_left_ground(&p);
        fx_part_end(c, &f);
    }
    foot = STRIP_Y - 7.0f - p.up;
    at = (p.s.x + (360.0f - foot + 48.0f) * AC_LEAN) / 2.0f;
    if (m->mon.species != 0) {
        ac_mon_shadow(c, &m->mon, at, foot, m->in.age);
    }
    for (i = 0; i < 4; i++) {
        name[i] = m->tabs[i].label;
        key = i < m->n_tab ? fx_key_text(key, name[i]) : key;
        m->tabs[i].spot = none;
    }
    key = fx_key(fx_key(key, &m->tab, sizeof m->tab), &m->done, sizeof m->done);
    if (!m->done) {
        ac_tab_spots(&p.s, &m->in, 0.0f, m->n_tab, name, spot);
        for (i = 0; i < m->n_tab; i++) {
            m->tabs[i].spot = spot[i];
        }
    }
    if (fx_part_begin(c, &f, "name paper", key, 0, 0, m->in.w, m->in.h)) {
        if (m->done) {
            ac_sheet(c, &p.s, &ac_paper);
        } else {
            ac_tabs(c, &p.s, &ac_paper, &m->in, 0.0f, m->n_tab, name, m->tab);
        }
        fx_part_end(c, &f);
    }
    draw_name(&p);
    draw_keys(&p);
    draw_buttons(&p);
    draw_ready(&p);
    if (m->mon.species != 0) {
        ac_mon(c, &m->mon, at, foot, m->in.age);
    }
    ac_page_top(c, &m->in, &m->top, NAME_RGB, NAME_RGB);
    ac_hints(c, &m->in, &m->hints, NAME_RGB, light);
}
