/*
 * games/bw2/themes/plasma/cgear.c -- the C-Gear's menu at the right of the
 * field: the C-Gear as the player has set it, what it can do, and at the
 * foot its three buttons; the question of its power in their place.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"
#include "ui_lang.h"

#define GEAR_RGB 0x18B4B0u
#define ROWS 5
#define FIRST 91.5f             /* the rows stand from here to LAST over the foot */
#define LAST 37.5f
#define REST 34.5f
#define BIG 42.0f
#define GAP 6.75f
#define ANSWER_H 31.5f
#define BUTTON_H 22.5f
#define AWAY 345.0f             /* how far it is out before it comes in    */
#define COMES 8

/* The game's entries in the order they stand in: the rows, then the buttons. */
static const int k_row[ROWS] = { 4, 0, 1, 2, 3 };       /* TAG LOG, INFRARED, ONLINE, WIRELESS, SURVEY RADAR */
static const int k_button[3] = { 6, 5, 7 };             /* CUSTOMIZE, HELP, TURN OFF */

typedef struct Gear {
    EidosUiCtx *c;
    const PlSet *s;
    const PlGearShape *g;
    UiCgearMenu *m;
    float right, foot;          /* where words end, the menu's foot        */
} Gear;

static float edge(const Gear *p, float y)
{
    return p->g->edge(&p->m->in, y);
}

/* The C-Gear small: the edge, the rings from the fifth to the first, the buttons' shape in the middle. */
static void draw_disc(const Gear *p, float x, float y)
{
    static const u32 k_plain[3] = { GEAR_RGB, 0x2F7FE8u, 0xE0384Au };
    const UiCgearSet *set = &p->m->set;
    int i;

    if (!set->there || !p->m->gear_on) {
        for (i = 0; i < 3; i++) {
            pl_ring(p->c, x, y, 24.0f - (float)i * 7.5f, 3.0f, p->m->gear_on ? k_plain[i] : p->s->dim);
        }
        return;
    }
    pl_ring(p->c, x, y, 29.25f, 29.25f, PL_INK);
    for (i = 5; i >= 0; i--) {
        pl_ring(p->c, x, y, 8.625f + (float)i * 3.975f, 3.075f, i == 5 ? set->edge : set->ring[i]);
    }
    pl_ring(p->c, x, y, 6.75f, 6.75f, p->s->light ? 0xD2CCC0u : 0x98A0ACu);
    if (set->shape != NULL) {
        const float d = fx_dot(p->c, 2);

        fx_image(p->c, x - (float)set->shape->w * d / 2.0f, y - (float)set->shape->h * d / 2.0f, set->shape, 2, 255, 0, 0);
    }
}

static void draw_head(const Gear *p)
{
    const UiCgearMenu *m = p->m;
    const float x = edge(p, 82.5f) + p->g->head_x, at = x + 39.0f;
    const u32 rgb = m->gear_on ? GEAR_RGB : p->s->dim;
    u32 key = fx_key(fx_key(0, &x, sizeof x), &m->set.there, sizeof m->set.there);
    FxPart part;

    key = fx_key(fx_key(key, m->set.ring, sizeof m->set.ring), &m->set.edge, sizeof m->set.edge);
    key = fx_key(fx_key(key, &m->set.shape, sizeof m->set.shape), &m->gear_on, sizeof m->gear_on);
    if (pl_part(p->c, &part, "gear head", 0, key, x - 31.0f, 30.0f, (float)m->in.w, 91.0f)) {
        draw_disc(p, x, 60.75f);
        pl_text(p->c, at, 52.5f, ui_tr("C-GEAR"), m->gear_on ? p->s->ink : p->s->dim, pl_row_shadow(p->s, 0), pl_text_fit(p->c, ui_tr("C-GEAR"), p->right - at, 6));
        pl_text(p->c, at + 0.75f, 74.25f, ui_tr(m->gear_on ? "ON" : "OFF"), rgb, pl_row_shadow(p->s, 0), 4);
        fx_part_end(p->c, &part);
    }
}

static int state_of(const UiCgearMenu *m, int entry)
{
    return m->entry[entry].off ? PL_NONE : !m->shows && m->cur == entry ? PL_CHOSEN : PL_REST;
}

static u32 entry_key(const UiCgearEntry *e, const float at[4], int state)
{
    const int v[3] = { state, e->on, e->lit };

    return fx_key(fx_key_text(fx_key_text(fx_key(0, at, 4 * sizeof *at), e->label), e->state), v, sizeof v);
}

/* share: how far it is on its way to be the chosen one. */
static void draw_row(const Gear *p, int i, float y, float h, float share)
{
    UiCgearEntry *e = &p->m->entry[k_row[i]];
    const float mid = y + h / 2.0f, from = edge(p, mid), x = from + p->g->plate_x - p->g->grow * share, w = (float)p->m->in.w + 18.0f - x;
    const int state = state_of(p->m, k_row[i]), on = state == PL_CHOSEN, two = e->state[0] != '\0';
    const float at[4] = { x, y, h, w }, word = from + p->g->word_x, mark = from + p->g->mark_x;
    const u32 rgb = state == PL_NONE ? p->s->dim : i == 0 || i == ROWS - 1 ? GEAR_RGB : e->rgb, ink = state == PL_NONE ? p->s->dim : pl_row_ink(p->s, on);
    const s32 shadow = pl_row_shadow(p->s, on);
    FxPart part;

    p->g->plate(NULL, p->s, x, y, w, h, 0, state, rgb, &e->spot);
    if (!pl_part(p->c, &part, "gear entry", i, entry_key(e, at, state), x - 9.0f, y, (float)p->m->in.w, y + h)) {
        return;
    }
    p->g->plate(p->c, p->s, x, y, w, h, 0, state, rgb, &e->spot);
    pl_ring(p->c, mark, mid, 9.75f, 3.0f, rgb);
    pl_ring(p->c, mark, mid, 4.5f, 2.25f, state == PL_NONE ? rgb : pl_mix(rgb, 0xFFFFFFu, 0.3f));
    pl_text(p->c, word, mid - (two ? 6.75f : 0.0f), e->label, ink, shadow, pl_text_fit(p->c, e->label, p->right - word, 4));
    if (two) {
        pl_text(p->c, word, mid + 8.25f, e->state, on ? pl_mix(ink, 0x808890u, 0.4f) : p->s->dim, shadow, pl_text_fit(p->c, e->state, p->right - word, 3));
    }
    fx_part_end(p->c, &part);
}

static void draw_buttons(const Gear *p)
{
    const float y = p->foot - 30.0f, mid = y + BUTTON_H / 2.0f, right = (float)(p->m->in.w - p->m->in.safe_r) - 7.5f;
    float x = edge(p, mid + 2.0f) + p->g->foot_x, pad, sum;
    int i, thirds = 4;

    do {
        thirds--;
        for (i = 0, sum = 0.0f; i < 3; i++) {
            sum += fx_text_w(p->c, p->m->entry[k_button[i]].label, UI_FONT_LARGE, thirds);
        }
        pad = (right - x - 9.0f - sum) / 3.0f;
    } while (pad < 18.0f && thirds > 2);
    for (i = 0; i < 3; i++) {
        UiCgearEntry *e = &p->m->entry[k_button[i]];
        const float words = fx_text_w(p->c, e->label, UI_FONT_LARGE, thirds), w = words + pad, at[4] = { x, y, w, (float)thirds };
        const int state = state_of(p->m, k_button[i]), on = state == PL_CHOSEN;
        const u32 rgb = on ? GEAR_RGB : p->s->dim;
        FxPart part;

        p->g->plate(NULL, p->s, x, y, w, BUTTON_H, 1, state, rgb, &e->spot);
        if (pl_part(p->c, &part, "gear button", i, entry_key(e, at, state), x - 9.0f, y, x + w + 9.0f, y + BUTTON_H)) {
            p->g->plate(p->c, p->s, x, y, w, BUTTON_H, 1, state, rgb, &e->spot);
            pl_text(p->c, x + pad / 2.0f + p->g->button_x, mid, e->label, state == PL_NONE ? p->s->dim : pl_row_ink(p->s, on), pl_row_shadow(p->s, on), thirds);
            fx_part_end(p->c, &part);
        }
        x += w + 4.5f;
    }
}

/* Words beside the edge, every line as long as the menu has room there; the row after them.  Where the edge
 * has a point they stand straight under each other. */
static float draw_words(const Gear *p, const char *t, float y, float step, int thirds)
{
    char line[1][PL_LINE];
    const float left = fmaxf(edge(p, y - 6.0f), edge(p, y + 2.0f * step + 6.0f));

    while (*t != '\0') {
        const float x = (p->g->pointed ? left : fmaxf(edge(p, y - 6.0f), edge(p, y + 6.0f))) + p->g->say_x;

        if (pl_lines(p->c, t, p->right - x, thirds, 1, line) < 1 || line[0][0] == '\0') {
            break;
        }
        pl_text(p->c, x, y, line[0], p->s->ink, pl_row_shadow(p->s, 0), thirds);
        t += strlen(line[0]);
        t += *t == ' ';
        y += step;
    }
    return y;
}

/* "Warning!" on a line of its own; what follows as the menu has room for it. */
static void draw_warning(const Gear *p, float y)
{
    char text[400], *s;
    size_t i;

    snprintf(text, sizeof text, "%s", p->m->warning);
    s = strchr(text, '\n');
    if (s != NULL) {
        *s++ = '\0';
    }
    pl_text(p->c, edge(p, y) + p->g->say_x, y, text, p->s->light ? 0xC01818u : 0xFF6A6Au, pl_row_shadow(p->s, 0), 4);
    for (i = 0; s != NULL && s[i] != '\0'; i++) {
        s[i] = s[i] == '\n' ? ' ' : s[i];
    }
    if (s != NULL) {
        (void)draw_words(p, s, y + 18.75f, 16.5f, 3);
    }
}

static void draw_question(const Gear *p)
{
    static const UiSpot nowhere;
    UiAnswers *a = &p->m->ask;
    float y = fmaxf(draw_words(p, p->m->question, 112.5f, 17.25f, 3) + 6.0f, 153.0f);
    int i;

    a->up = a->down = a->panel = nowhere;
    for (i = 0; i < a->n; i++) {
        const float mid = y + ANSWER_H / 2.0f, x = edge(p, mid) + p->g->plate_x - (i == a->cur ? p->g->grow : 0.0f), word = edge(p, mid) + p->g->plate_x + p->g->word_x - p->g->mark_x + 6.0f;
        const int on = i == a->cur;

        p->g->plate(p->c, p->s, x, y, (float)p->m->in.w + 18.0f - x, ANSWER_H, 0, on ? PL_CHOSEN : PL_REST, GEAR_RGB, &a->spot[i]);
        pl_text(p->c, word, mid, a->label[i], pl_row_ink(p->s, on), pl_row_shadow(p->s, on), pl_text_fit(p->c, a->label[i], p->right - word, 4));
        y += ANSWER_H + GAP;
    }
    if (p->m->warning[0] != '\0') {
        draw_warning(p, fmaxf(y + 7.5f, 240.0f));
    }
}

static void draw_entries(const Gear *p)
{
    static PlChoice choice;
    const UiCgearMenu *m = p->m;
    float y[ROWS], h[ROWS];
    int i, cur = -1;

    for (i = 0; i < ROWS; i++) {
        cur = !m->shows && m->cur == k_row[i] ? i : cur;
    }
    pl_choice(&choice, &m->in, cur, m->cur_age);
    pl_rows(&choice, m->cur_age, ROWS, REST, BIG, GAP, FIRST, p->foot - LAST, y, h);
    for (i = 0; i < ROWS; i++) {
        draw_row(p, i, y[i], h[i], pl_share(&choice, i, m->cur_age));
    }
    draw_buttons(p);
}

void pl_cgear(EidosUiCtx *c, const PlGearShape *g, UiCgearMenu *m)
{
    static const UiSpot nowhere;
    const int key[3] = { m->in.look, m->in.w, m->in.h }, out = m->shows ? 0 : (int)((1.0f - pl_open(&m->in)) * AWAY + 0.5f);
    EidosUiRect saved;
    float last;
    int i;
    Gear p;
    FxPart part;

    p.c = c;
    p.s = pl_set(m->in.look);
    p.g = g;
    p.m = m;
    p.right = (float)(m->in.w - m->in.safe_r) - 9.0f;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    m->way = COMES;
    m->foot = m->in.h;
    for (i = 0; i < m->n; i++) {
        m->entry[i].spot = nowhere;
    }
    ui_push(c, out, 0, &saved);
    if (pl_part(c, &part, "gear ground", 0, fx_key(0, key, sizeof key), fminf(edge(&p, p.foot * 0.64f), edge(&p, p.foot)) - 12.0f, 0.0f, (float)m->in.w, (float)m->in.h)) {
        g->ground(c, p.s, &m->in, GEAR_RGB);
        fx_part_end(c, &part);
    }
    draw_head(&p);
    if (m->question[0] != '\0') {
        draw_question(&p);
    } else if (m->n > 7) {
        draw_entries(&p);
    }
    ui_pop(c, out, 0, &saved);
    last = g->pointed ? 0.5f * (float)m->in.h : p.foot;
    ui_page_world_right(0.0f, edge(&p, 0.0f) + (float)out, last, edge(&p, last) + (float)out);
    if (!m->shows && m->in.closing == UI_NEVER) {
        pl_hints(c, &m->in, &m->hints, 0);
    }
}
