/*
 * games/bw2/themes/achroma/taglog.c -- the Tag Log: the region's map with
 * the chosen passer-by where they passed, who they are on the paper, and
 * all of them on the strip below, the newest first.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "theme.h"
#include "ui_lang.h"
#include "pages/cgear_apps.h"

#define EDGE_X  300.0f          /* the paper's edge on row 360, at 640 dots */
#define CARD_W  89.0f           /* the least a passer-by's card takes, with its gap */
#define CARD_H  44.0f
#define WORDS   0x505050u       /* what a value is */
#define SOFT    0x606058u
#define LOG     0xF8C028u       /* the page's own colour */
#define CITY_X  132             /* nobody has passed: the map's middle, Castelia City */
#define CITY_Y  130

typedef struct Page {
    EidosUiCtx *c;
    UiTagLogPage *m;
    AcSheet s;
    int   light;
    float right;                /* where the values end */
    float strip;                /* the strip's top */
} Page;

/* "Label: value" of the game in two; without a colon all of it is the label. */
static void halves(const char *t, char *label, char *value, size_t size)
{
    const char *cut = strchr(t, ':'), *wide = strstr(t, "\xEF\xBC\x9A");
    size_t n, skip = 1;
    char *p;

    if (wide != NULL && (cut == NULL || wide < cut)) {
        cut = wide;
        skip = 3;
    }
    n = cut != NULL ? (size_t)(cut - t) : strlen(t);
    snprintf(label, size, "%.*s", (int)n, t);
    snprintf(value, size, "%s", cut != NULL ? cut + skip : "");
    n = strspn(value, " \n");
    memmove(value, value + n, strlen(value + n) + 1);
    for (p = value; *p != '\0'; p++) {
        *p = *p == '\n' ? ' ' : *p;
    }
    for (n = strlen(label); n > 0 && (label[n - 1] == ' ' || label[n - 1] == '\n'); n--) {
        label[n - 1] = '\0';
    }
}

/* A picture standing on row `foot`, its middle at x. */
static void stand(EidosUiCtx *c, const UiImage *im, float x, float foot, int thirds)
{
    if (im != NULL) {
        const float k = fx_dot(c, thirds);

        fx_image(c, floorf((x - (float)im->w * k / 2.0f) * 3.0f + 0.5f) / 3.0f, floorf((foot - (float)im->h * k) * 3.0f + 0.5f) / 3.0f, im, thirds, 255, 0, 0);
    }
}

/* ---- the map ---- */

static float between(float v, float lo, float hi)
{
    return fmaxf(lo, fminf(v, hi));
}

/* The map covers what the paper leaves; gives back where the passer-by is on it. */
static int draw_map(const Page *p, float *mx, float *my)
{
    EidosUiCtx *c = p->c;
    const UiTagLogPage *m = p->m;
    const UiImage *const map = ac_sea_map(m->map, m->in.age == 0);
    const int there = map != NULL && m->cur >= 0 && m->map_x != UI_NO_VALUE, nobody = m->count == 0;
    const int at_x = there ? m->map_x : CITY_X, at_y = there ? m->map_y : CITY_Y;
    /* (without a paper the map is larger, its city right of the middle) */
    const float wide = nobody ? (float)m->in.w + 222.0f : ac_edge(&p->s, 22.0f), mid = nobody ? (float)m->in.w + 165.0f : ac_edge(&p->s, 180.0f);
    const float low = p->strip - 1.0f, middle = (22.0f + p->strip) / 2.0f + 1.0f;
    int thirds = nobody ? 8 : 6;
    float x = 0.0f, y = 0.0f, k;
    EidosUiRect saved;
    FxPart f;
    u32 key;

    /* (its own width, without the sea that is ours) */
    while (map != NULL && thirds < 24 && (256.0f * fx_dot(c, thirds) < wide || (float)map->h * fx_dot(c, thirds) < low - 22.0f)) {
        thirds++;
    }
    k = fx_dot(c, thirds);
    if (map != NULL) {
        x = fminf(0.0f, fmaxf(mid - 40.0f / 3.0f - 256.0f * k, mid / 2.0f - (float)at_x * k));
        y = between(middle - (float)at_y * k, low - (float)map->h * k, 22.0f);
        x = floorf(x * 3.0f + 0.5f) / 3.0f;
        y = floorf(y * 3.0f + 0.5f) / 3.0f;
    }
    key = fx_key(fx_key(fx_key(fx_key(0, &m->map, sizeof m->map), &p->light, sizeof p->light), &x, sizeof x), &y, sizeof y);
    key = fx_key(fx_key(key, &thirds, sizeof thirds), &nobody, sizeof nobody);
    if (fx_part_begin(c, &f, "tag log ground", key, 0, 0, m->in.w, m->in.h)) {
        ac_grid(c, &m->in);
        if (map != NULL) {
            ui_push(c, 0, 0, &saved);
            ui_clip(c, 0, 0, m->in.w, (int)p->strip + 1);
            fx_image(c, x, y, map, thirds, 255, 0, 0);
            ui_pop(c, 0, 0, &saved);
        }
        if (!nobody) {
            ac_sheet(c, &p->s, &ac_paper);
        }
        fx_part_end(c, &f);
    }
    *mx = x + (float)at_x * k;
    *my = y + (float)at_y * k;
    return there;
}

/* A small sign on the map. */
static void sign(EidosUiCtx *c, float x, float y, float room, const char *text)
{
    const int thirds = ac_size_for(c, text, room - 30.0f, 4);
    const float w = fx_text_w(c, text, UI_FONT_LARGE, thirds) + 30.0f;
    const FxPoint in[4] = { { x + 20.0f * AC_LEAN, y }, { x + w + 20.0f * AC_LEAN, y }, { x + w, y + 20.0f }, { x, y + 20.0f } };

    ac_slab(c, x - 1.4f, y - 1.4f, w + 2.8f, 22.8f, AC_BLACK);
    ac_shape(c, in, 4, 0xF8F8F8u, 0xE0E0D8u, 255, 0);
    ac_ink(c, &ac_paper, x + 15.0f, y + (thirds == 4 ? 1.0f : 4.0f), text, UI_FONT_LARGE, thirds);
}

static void draw_signs(const Page *p, float room)
{
    EidosUiCtx *c = p->c;
    const UiTagLogPage *m = p->m;
    const float left = (float)m->in.safe_l, y = p->strip - 30.0f;
    char t[256];

    if (m->count == 0) {
        sign(c, left + 16.0f, y, room, ui_tr("No one has passed by yet."));
    } else if (m->doing != NULL && m->doing[0] != '\0') {
        ac_join_lines(t, (int)sizeof t, m->doing);
        sign(c, left + 14.0f, y, room, t);
    }
    if (m->news != NULL && m->news[0] != '\0') {
        const float top = y - 26.0f, begin = -20.0f;
        int thirds;
        float end;

        ac_join_lines(t, (int)sizeof t, m->news);
        thirds = ac_size_for(c, t, room - 20.0f, 4);
        end = left + 36.0f + fx_text_w(c, t, UI_FONT_LARGE, thirds);
        ac_slab(c, begin, top, end - begin, 22.0f, AC_BLACK);
        ac_slab(c, begin, top + 1.4f, end - begin - 1.4f, 19.2f, 0xF8D840u);
        ac_ink_in(c, left + 16.0f, top + (thirds == 4 ? 4.0f : 6.0f), t, AC_BLACK, thirds);
    }
}

/* ---- who they are ---- */

static void draw_fact(const Page *p, float y, const char *label, const char *value, int thirds)
{
    EidosUiCtx *c = p->c;
    const float x = ac_edge(&p->s, y) + 16.0f, to = p->right;
    const int small = ac_size_for(c, label, (to - x) * 0.7f, 3);
    const float begin = x + fx_text_w(c, label, UI_FONT_LARGE, small) + 10.0f;

    ac_ink_in(c, x, y - (small == 3 ? 7.0f : 5.0f), label, WORDS, small);
    thirds = ac_size_for(c, value, to - begin, thirds);
    ac_ink_right(c, to, y - (thirds == 4 ? 10.0f : 7.0f), value, thirds);
}

static void draw_who(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiTagLogPage *m = p->m;
    const UiTagRow *r = &m->row[m->cur];
    const float x = ac_edge(&p->s, 52.0f) + 16.0f, mark = m->rank_mark != NULL ? (float)m->rank_mark->w * 4.0f / 3.0f + 8.0f : 0.0f;
    const char *says = m->sentence != NULL && m->sentence[0] != '\0' ? m->sentence : r->greeting;
    const int size = ac_size_for(c, r->name, p->right - x - mark, 9);
    char label[160], value[160];
    float at;
    int i;

    for (i = 0; i < 4; i += 2) {
        ac_shade(c, &p->s, &m->in, 100.0f + 24.0f * (float)i, 124.0f + 24.0f * (float)i);
    }
    ac_ink(c, &ac_paper, x, size == 9 ? 38.0f : 46.0f, r->name, UI_FONT_LARGE, size);
    if (m->rank_mark != NULL) {
        fx_image(c, floorf(p->right - mark + 8.0f), 44.0f, m->rank_mark, 4, 255, 0, 0);
    }
    at = ac_edge(&p->s, 86.0f) + 16.0f;
    i = ac_size_for(c, says, p->right - at, 4);
    ac_ink_in(c, at, i == 4 ? 80.0f : 83.0f, says, SOFT, i);
    if (!m->has_profile) {
        return;
    }
    for (i = UI_TAG_WORK; i < UI_TAG_FACTS; i++) {
        draw_fact(p, 112.0f + 24.0f * (float)(i - UI_TAG_WORK), m->fact[i].label, m->fact[i].value, 4);
    }
    for (i = 0; i < 2; i++) {
        halves(m->count_of[i].label, label, value, sizeof label);
        draw_fact(p, 214.0f + 20.0f * (float)i, label, m->count_of[i].value, 3);
    }
    halves(m->came, label, value, sizeof label);
    draw_fact(p, 262.0f, label, value, 3);
}

/* ---- all of them ---- */

static void slab(EidosUiCtx *c, float x, float y, float w, float h, u32 top, u32 low)
{
    const FxPoint q[4] = { { x + h * AC_LEAN, y }, { x + w + h * AC_LEAN, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, q, 4, top, low, 255, 0);
}

static void draw_lane(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiTagLogPage *m = p->m;
    const float left = (float)m->in.safe_l, w = ((float)(m->in.w - m->in.safe_r) - left - 14.0f) / (float)m->shown, y = p->strip + 4.0f;
    const int dark = p->light;          /* the cards are light on the dark strip, dark on the light one */
    char label[160], when[160] = "";
    int i;

    if (m->has_profile) {
        halves(m->came, label, when, sizeof when);
    }
    for (i = 0; i < m->n; i++) {
        UiTagRow *r = &m->row[i];
        const int on = i == m->cur;
        const float x = left + 2.0f + (float)i * w, g = on ? 2.6f : 1.2f, name = x + 43.2f, room = w - 54.0f;
        const int timed = on && when[0] != '\0' && fx_text_w(c, when, UI_FONT_LARGE, 3) < room + 8.0f;
        const int thirds = ac_size_for(c, r->name, room, 4);
        const float at = y + (timed ? 8.0f : 14.0f);

        memset(&r->spot, 0, sizeof r->spot);
        if (i >= m->shown) {
            continue;
        }
        slab(c, x - g, y - g, w - 6.0f + 2.0f * g, CARD_H + 2.0f * g, on ? LOG : AC_BLACK, on ? LOG : AC_BLACK);
        slab(c, x, y, w - 6.0f, CARD_H, dark ? 0x484848u : 0xF8F8F8u, dark ? 0x2C2C2Cu : 0xDCDCD4u);
        stand(c, r->face, x + 25.2f, y + 39.0f, 3);
        if (dark) {
            ac_text(c, name, at, r->name, AC_WHITE, 0, UI_FONT_LARGE, thirds);
        } else {
            ac_ink(c, &ac_paper, name, at, r->name, UI_FONT_LARGE, thirds);
        }
        if (timed && dark) {
            ac_text(c, name - 4.0f, y + 27.0f, when, 0xC0C0C0u, 0, UI_FONT_LARGE, 3);
        } else if (timed) {
            ac_ink_in(c, name - 4.0f, y + 27.0f, when, SOFT, 3);
        }
        r->spot.r.x = (int)(x + CARD_H * AC_LEAN);
        r->spot.r.y = (int)y;
        r->spot.r.w = (int)w;
        r->spot.r.h = (int)CARD_H;
        r->spot.lean_l = r->spot.lean_r = AC_LEAN;
    }
    if (m->first > 0) {
        ac_arrow(c, left + 6.0f, y + CARD_H / 2.0f, 4.0f, 2, LOG);
    }
    if (m->first + m->shown < m->count) {
        ac_arrow(c, (float)(m->in.w - m->in.safe_r) - 6.0f, y + CARD_H / 2.0f, 4.0f, 3, LOG);
    }
}

/* ---- the page ---- */

void ac_taglog(EidosUiCtx *c, UiTagLogPage *m)
{
    Page p = { c, m, ac_page_sheet(&m->in, EDGE_X, LOG), m->in.look == AC_LOOK_WHITE2, (float)(m->in.w - m->in.safe_r - 10), ac_say_top(&m->in, 2) };
    UiPageTop top = m->top;
    char right[128];
    float x = 0.0f, y = 0.0f;
    int there;

    m->strip = 1;
    m->shown = ui_max(1, ui_min(UI_TAG_ROWS, (int)((float)(m->in.w - m->in.safe_l - m->in.safe_r - 14) / CARD_W)));
    if (m->in.w < 640) {
        p.s.x += (float)(640 - m->in.w) * 0.3f;
    }
    there = draw_map(&p, &x, &y);
    if (there) {
        ac_corners(c, x, y, 22.0f, 24.0f);
        stand(c, m->doing_mark, x - 40.0f, y + 12.0f, 4);
        stand(c, m->row[m->cur].face, x, y + 22.0f, 4);
    }
    if (m->cur >= 0) {
        draw_who(&p);
    }
    draw_signs(&p, m->cur >= 0 ? ac_edge(&p.s, p.strip - 9.0f) - 26.0f - (float)m->in.safe_l : (float)m->in.w - 60.0f);
    ac_say_strip(c, &m->in, p.strip);
    draw_lane(&p);
    snprintf(right, sizeof right, "%s   %s", m->people, m->total);
    top.right = right;
    ac_page_top(c, &m->in, &top, LOG, LOG);
    ac_hints(c, &m->in, &m->hints, LOG, p.light);
}
