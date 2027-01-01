/*
 * games/bw2/themes/achroma/mail.c -- the PC's Mailbox: the letters lie in two
 * leaning rows, each in its own paper; read, one has the page.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define MAIL 0xF08040u
#define ACROSS 5
#define FIRST_Y 36.0f           /* the first row's top */
#define UNDER 34.0f             /* from a letter's foot to the next row: the name */
#define GAP 10.0f               /* between two letters */
#define LIST_X 396.0f           /* the sheet's edge on the foot row */
#define READ_X 431.0f
#define PLATE_H 32.0f

typedef struct Lay {
    AcSheet s;
    float x, wide, step, high;  /* the lower row's first letter; a letter's width, from one to the next, its height */
} Lay;

static float leaf_y(const Lay *l, int i)
{
    return FIRST_Y + (float)(i / ACROSS) * (l->high + UNDER);
}

/* Its left end on its foot row. */
static float leaf_x(const Lay *l, int i)
{
    return l->x + (float)(i % ACROSS) * l->step + (float)(1 - i / ACROSS) * (l->high + UNDER) * AC_LEAN;
}

static AcSheet sheet(const UiPageIn *in, float x)
{
    AcSheet s = ac_page_sheet(in, x, MAIL);

    if (in->w < 640) {
        s.x += (float)(640 - in->w) * 0.3f;
    }
    return s;
}

static Lay lay(const UiMailPage *m)
{
    Lay l;

    l.s = sheet(&m->in, LIST_X);
    l.x = (float)m->in.safe_l + 8.0f;
    l.high = (float)(m->in.h - 360) / 2.0f + 118.0f;
    l.step = (ac_edge(&l.s, FIRST_Y + 2.0f * l.high + UNDER) - 5.0f - (float)m->in.safe_l) / (float)ACROSS;
    l.wide = l.step - GAP;
    return l;
}

/* A leaning field on its foot row from x on, `out` dots larger all round. */
static void leaf(EidosUiCtx *c, float x, float y, float w, float h, float out, u32 top, u32 low)
{
    const float d = (h + 2.0f * out) * AC_LEAN, l = x - out, r = x + w + out;
    const FxPoint p[4] = { { l + d, y - out }, { r + d, y - out }, { r, y + h + out }, { l, y + h + out } };

    ac_shape(c, p, 4, top, low, 255, 0);
}

static void ground(EidosUiCtx *c, const UiPageIn *in)
{
    const int light = in->look == AC_LOOK_WHITE2;
    const FxPoint p[4] = { { -4.0f, -4.0f }, { (float)in->w + 4.0f, -4.0f }, { (float)in->w + 4.0f, (float)in->h + 4.0f }, { -4.0f, (float)in->h + 4.0f } };

    ac_shape(c, p, 4, light ? 0xD0D0C8u : 0x383838u, light ? 0xC0C0B8u : 0x282828u, 255, !light);
}

/* A picture that fills the leaf, cut along the lean row by row. */
static void paper(EidosUiCtx *c, const UiImage *im, float x, float y, float w, float h)
{
    const float d = h * AC_LEAN;
    int thirds = 1, row;
    float dot, left, top;

    while (thirds < 12 && ((float)(im->h - 8) * fx_dot(c, thirds) < h || (float)(im->w - 10) * fx_dot(c, thirds) < w + d)) {
        thirds++;
    }
    dot = fx_dot(c, thirds);
    left = floorf(x + (w + d - (float)im->w * dot) / 2.0f);
    top = floorf(y - 2.0f * dot);         /* its upper border stays in sight */
    for (row = (int)y; (float)row < y + h; row++) {
        const float a = x + (y + h - (float)row - 0.5f) * AC_LEAN;
        EidosUiRect saved;

        ui_push(c, 0, 0, &saved);
        ui_clip(c, (int)floorf(a + 0.5f), row, (int)floorf(a + w + 0.5f) - (int)floorf(a + 0.5f), 1);
        fx_image(c, left, top, im, thirds, 255, 0, 0);
        ui_pop(c, 0, 0, &saved);
    }
}

static void draw_leaf(EidosUiCtx *c, const UiMailPage *m, const Lay *l, int i)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float x = leaf_x(l, i), y = leaf_y(l, i);
    const UiMailRow *r = &m->row[i];
    const UiImage *im = r->paper != NULL ? r->paper : m->cover;

    if (!r->there) {
        leaf(c, x, y, l->wide, l->high, 0.0f, light ? 0xC4C4BCu : 0x343434u, light ? 0xBCBCB4u : 0x282828u);
        return;
    }
    leaf(c, x, y, l->wide, l->high, 1.4f, AC_BLACK, AC_BLACK);
    leaf(c, x, y, l->wide, l->high, 0.0f, 0xF8F8F8u, 0xE0E0D8u);
    if (im != NULL) {
        paper(c, im, x, y, l->wide, l->high);
    }
}

static void draw_name(EidosUiCtx *c, const UiMailPage *m, const Lay *l, int i)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    const float x = leaf_x(l, i), w = fx_text_w(c, m->row[i].name, UI_FONT_LARGE, 3);

    if (m->row[i].there) {
        ac_text(c, fmaxf(x + (l->wide - w) / 2.0f, (float)m->in.safe_l + 4.0f), leaf_y(l, i) + l->high + 5.0f, m->row[i].name, light ? 0x909090u : AC_WHITE, light, UI_FONT_LARGE, 3);
    }
}

/* The frame round a leaf, outside of its picture. */
static void ring(EidosUiCtx *c, const Lay *l, int i, float out, u32 rgb)
{
    const float x = leaf_x(l, i), y = leaf_y(l, i), w = l->wide, h = l->high, up = (h + out) * AC_LEAN;

    leaf(c, x - out + up, y - out, w + 2.0f * out, out, 0.0f, rgb, rgb);
    leaf(c, x - out - out * AC_LEAN, y + h, w + 2.0f * out, out, 0.0f, rgb, rgb);
    leaf(c, x - out, y, out, h, 0.0f, rgb, rgb);
    leaf(c, x + w, y, out, h, 0.0f, rgb, rgb);
}

/* What to do with the letter: a plate each. */
static void plates(EidosUiCtx *c, UiMailPage *m, const Lay *l)
{
    const float right = (float)(m->in.w - m->in.safe_r) - 8.0f;
    int i;

    for (i = 0; i < m->ask.n; i++) {
        const int on = i == m->ask.cur;
        const float y = 130.0f + (float)i * 42.0f, x = ac_edge(&l->s, y + PLATE_H) + 16.0f, w = right - x - PLATE_H * AC_LEAN;
        const int thirds = ac_size_for(c, m->ask.label[i], w - 12.0f, 4);
        const float at = (x + right) / 2.0f + 4.0f - fx_text_w(c, m->ask.label[i], UI_FONT_LARGE, thirds) / 2.0f;
        const UiSpot spot = { { (int)(x + PLATE_H * AC_LEAN), (int)y, (int)w, (int)PLATE_H }, AC_LEAN, AC_LEAN, 0 };

        leaf(c, x, y, w, PLATE_H, on ? 2.4f : 1.2f, on ? MAIL : AC_BLACK, on ? MAIL : AC_BLACK);
        leaf(c, x, y, w, PLATE_H, 0.0f, on ? 0x404040u : 0xF8F8F8u, on ? 0x242424u : 0xD8D8D0u);
        if (on) {
            ac_text(c, at, y + 7.0f, m->ask.label[i], AC_WHITE, 0, UI_FONT_LARGE, thirds);
        } else {
            ac_ink(c, &ac_paper, at, y + 7.0f, m->ask.label[i], UI_FONT_LARGE, thirds);
        }
        m->ask.spot[i] = spot;
    }
}

/* The list's other page. */
static void turn(EidosUiCtx *c, UiMailPage *m)
{
    const float right = (float)(m->in.w - m->in.safe_r) - 16.0f, y = (float)(m->in.h - AC_FOOT_H(m->in.large_bars)) - 19.0f;
    char t[32];
    float w;

    snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
    w = fx_text_w(c, t, UI_FONT_LARGE, 4);
    ac_ink(c, &ac_paper, right - 14.0f - w, y - 10.0f, t, UI_FONT_LARGE, 4);
    ac_arrow(c, right - 28.0f - w, y, 5.0f, 2, m->page > 0 ? AC_INK : 0xB0B0A8u);
    ac_arrow(c, right, y, 5.0f, 3, m->page + 1 < m->pages ? AC_INK : 0xB0B0A8u);
    if (m->page > 0) {
        m->prev.r = ui_rect((int)(right - 44.0f - w), (int)y - 14, (int)(w / 2.0f) + 34, 28);
    }
    if (m->page + 1 < m->pages) {
        m->next.r = ui_rect((int)(right - 10.0f - w / 2.0f), (int)y - 14, (int)(w / 2.0f) + 26, 28);
    }
}

static void draw_list(EidosUiCtx *c, UiMailPage *m)
{
    const Lay l = lay(m);
    const float right = (float)(m->in.w - m->in.safe_r) - 10.0f;
    FxPart part;
    u32 key = fx_key(fx_key(fx_key(0, &m->in.look, sizeof m->in.look), &l, sizeof l), &m->page, sizeof m->page);
    int i;

    for (i = 0; i < UI_MAIL_ROWS; i++) {
        key = fx_key(key, &m->row[i].there, sizeof m->row[i].there);
        key = fx_key(key, &m->row[i].paper, sizeof m->row[i].paper);
        key = fx_key(key, m->row[i].name, m->row[i].there ? strlen(m->row[i].name) : 0);
    }
    key = fx_key(key, &m->cover, sizeof m->cover);
    if (fx_part_begin(c, &part, "mailbox", key, 0, 0, m->in.w, m->in.h)) {
        ground(c, &m->in);
        for (i = 0; i < UI_MAIL_ROWS; i++) {
            draw_leaf(c, m, &l, i);
            draw_name(c, m, &l, i);
        }
        ac_sheet(c, &l.s, &ac_paper);
        fx_part_end(c, &part);
    }
    for (i = 0; i < UI_MAIL_ROWS; i++) {
        ring(c, &l, i, i == m->cur ? 2.8f : 1.4f, i == m->cur ? MAIL : m->row[i].hover ? AC_WHITE : AC_BLACK);
        if (!m->row[i].there && i != m->cur) {
            continue;
        }
        m->row[i].spot.r = ui_rect((int)(leaf_x(&l, i) + l.high * AC_LEAN), (int)leaf_y(&l, i), (int)l.wide, (int)l.high);
        m->row[i].spot.lean_l = m->row[i].spot.lean_r = AC_LEAN;
    }
    m->list.r = ui_rect(0, (int)FIRST_Y, (int)ac_edge(&l.s, 180.0f), m->in.h - 60);
    if (m->who[0] != '\0') {
        const float x = ac_edge(&l.s, 52.0f) + 20.0f, y = ac_edge(&l.s, 80.0f) + 20.0f;
        const int thirds = ac_size_for(c, m->who, right - x, 6);

        ac_ink(c, &ac_paper, x, 38.0f, m->who, UI_FONT_LARGE, thirds);
        ac_ink(c, &ac_paper, y, 72.0f, m->design, UI_FONT_LARGE, ac_size_for(c, m->design, right - y, 4));
        if (m->step == UI_MAIL_MENU) {
            plates(c, m, &l);
        }
    }
    if (m->pages > 1 && m->step == UI_MAIL_LIST) {
        turn(c, m);
    }
}

static void draw_letter(EidosUiCtx *c, UiMailPage *m)
{
    const AcSheet s = sheet(&m->in, READ_X);
    const float right = (float)(m->in.w - m->in.safe_r) - 10.0f, x = ac_edge(&s, 168.0f) + 18.0f;
    int thirds = 9;

    while (thirds > 3 && (20.0f + UI_LETTER_H * fx_dot(c, thirds) > (float)(m->in.h - AC_FOOT_H(m->in.large_bars) + 1) + (m->in.large_bars ? 6.0f : 0.0f)
                          || UI_LETTER_W * fx_dot(c, thirds) > ac_edge(&s, 20.0f + UI_LETTER_H * fx_dot(c, thirds)) - (float)m->in.safe_l)) {
        thirds--;
    }
    ground(c, &m->in);
    if (m->letter != NULL) {
        const float w = UI_LETTER_W * fx_dot(c, thirds), h = UI_LETTER_H * fx_dot(c, thirds), space = (float)(m->in.h - AC_FOOT_H(m->in.large_bars)) - 20.0f - h;
        const float over = ac_edge(&s, 20.0f + h) - w - (float)m->in.safe_l - 8.0f;

        fx_image(c, (float)m->in.safe_l + floorf(fmaxf(0.0f, over / 2.0f)), 20.0f + floorf(fmaxf(0.0f, space / 2.0f)), m->letter, thirds, 255, 0, 0);
    }
    ac_sheet(c, &s, &ac_paper);
    if (fx_text_w(c, m->design, UI_FONT_LARGE, 4) < right - ac_edge(&s, 58.0f) - 5.0f) {
        ac_ink_right(c, right, 58.0f, m->design, 4);
    } else {                            /* a narrow window: under the name, where the paper is wider */
        const float low = ac_edge(&s, 190.0f) + 18.0f;

        ac_ink(c, &ac_paper, low, 179.0f, m->design, UI_FONT_LARGE, ac_size_for(c, m->design, right + 2.0f - low, 4));
    }
    ac_ink_in(c, ac_edge(&s, 150.0f) + 18.0f, 136.0f, ui_tr("From"), 0x606058u, 3);
    ac_ink(c, &ac_paper, x, 150.0f, m->who, UI_FONT_LARGE, ac_size_for(c, m->who, right + 2.0f - x, 6));
}

void ac_mail(EidosUiCtx *c, UiMailPage *m)
{
    int i;

    memset(&m->prev, 0, sizeof m->prev);
    m->next = m->prev;
    for (i = 0; i < UI_MAIL_ROWS; i++) {
        memset(&m->row[i].spot, 0, sizeof m->row[i].spot);
    }
    for (i = 0; i < UI_ANSWERS_MAX; i++) {
        memset(&m->ask.spot[i], 0, sizeof m->ask.spot[i]);
    }
    m->column = 2;
    m->across = 0;
    if (m->step == UI_MAIL_READ) {
        draw_letter(c, m);
    } else {
        draw_list(c, m);
    }
    if (m->said[0] != '\0' && (m->step == UI_MAIL_SAY || m->step == UI_MAIL_ASK)) {
        UiSay say;

        memset(&say, 0, sizeof say);
        say.words = m->said;
        ac_say(c, &m->in, &say, MAIL);
        if (m->ask.n > 0 && m->step == UI_MAIL_ASK) {
            ac_answers(c, &m->in, &m->ask, (float)say.top, MAIL);
            /* the strip's edge lies over the answers' foot */
            ac_say(c, &m->in, &say, MAIL);
        }
    }
    ac_page_all(&m->in, &m->panel);
    ac_page_top(c, &m->in, &m->top, MAIL, MAIL);
    ac_hints(c, &m->in, &m->hints, MAIL, m->in.look == AC_LOOK_WHITE2);
}
