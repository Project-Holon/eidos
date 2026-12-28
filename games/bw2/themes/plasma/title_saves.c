/*
 * games/bw2/themes/plasma/title_saves.c -- the title's save files: the same
 * page as the title menu, the save at the left and the scene at the right,
 * with taking in and copying out in the middle and under them what happened.
 */
#include <math.h>
#include <string.h>

#include "title_parts.h"

#define OPEN_H 84.0f            /* the row at Horos' point                 */
#define REST_H 39.0f
#define EVEN_H 66.0f            /* Helix' rows                             */
#define INSET 19.5f             /* the words, from the line                */
#define END 12.0f               /* and from the list's other side          */
#define STEP 12.0f              /* from one line of small words to the next */
#define WHICH_Y 154.5f          /* the row of the save's name              */
#define SAY_LINES 9
#define BAD_DARK 0xFF8A80u
#define BAD_LIGHT 0xB3261Eu

typedef struct Saves {
    EidosUiCtx *c;
    const PlSet *s;
    UiSavesPage *m;
    PlLine line;
    float x, xr, foot;
    float w;                    /* the room of a line of words             */
    int open;
    float y[UI_SAVES_ROWS + 1];
    u32 rgb;
} Saves;

static const UiSpot k_nowhere;

static Saves saves_at(EidosUiCtx *c, int leans, UiSavesPage *m)
{
    Saves l;
    int i;

    l.c = c;
    l.s = pl_set(m->in.look);
    l.m = m;
    l.rgb = pl_entry_rgb(UI_ENTRY_SAVE);
    l.foot = (float)(m->in.h - pl_foot_h(&m->in));
    l.open = tl_sides(&m->in, leans, &l.x, &l.xr);
    l.y[0] = PL_TOP;
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        l.y[i + 1] = l.y[i] + (leans ? EVEN_H : i == m->cur ? OPEN_H : REST_H);
    }
    l.line = pl_line(leans, leans ? (PL_TOP + l.foot) / 2.0f : (l.y[m->cur] + l.y[m->cur + 1]) / 2.0f);
    l.w = (l.open ? l.xr : (float)(m->in.w - m->in.safe_r)) - l.x - INSET - END;
    if (!l.open) {
        float least, most;

        pl_off_ends(&l.line, PL_TOP, l.foot, &least, &most);
        l.w -= most;
    }
    return l;
}

/* How many bytes of s stand on one line: up to a blank or behind a stroke of a path, and a word that is wider
 * than the line is cut between two letters. */
static size_t line_end(EidosUiCtx *c, const char *s, float w)
{
    char t[PL_LINE];
    size_t n = 0, good = 0, last = 0;

    while (s[n] != '\0' && s[n] != '\n' && n + 5 < sizeof t) {
        const size_t was = n;

        do {
            n++;
        } while (((u8)s[n] & 0xC0u) == 0x80u);
        memcpy(t, s, n);
        t[n] = '\0';
        if (s[was] != ' ' && fx_text_w(c, t, UI_FONT_LARGE, 3) > w) {
            return good > 0 ? good : last > 0 ? last : 1;
        }
        last = n;
        if (s[was] == ' ' || s[was] == '/' || s[was] == '\\') {
            good = n;
        }
    }
    return n;
}

/* The words from row y down, each line from the page's line on; returns the row after them. */
static float words_down(const Saves *l, float y, const char *s, int most, u32 rgb, s32 shadow)
{
    while (*s != '\0' && most-- > 0 && y < l->foot - 6.0f) {
        const size_t n = line_end(l->c, s, l->w);
        char t[PL_LINE];

        memcpy(t, s, n);
        t[n] = '\0';
        pl_text(l->c, l->x + INSET + pl_off(&l->line, y), y, t, rgb, shadow, 3);
        s += n;
        s += *s == '\n';
        y += STEP;
    }
    return y;
}

static int line_count(const Saves *l, const char *s)
{
    int n = 0;

    while (*s != '\0') {
        s += line_end(l->c, s, l->w);
        s += *s == '\n';
        n++;
    }
    return n;
}

static void draw_row(const Saves *l, int i)
{
    const UiSavesRow *r = &l->m->row[i];
    const int on = i == l->m->cur, high = on && !l->line.leans;
    const u32 ink = r->off ? l->s->none : pl_row_ink(l->s, on);
    const s32 shadow = pl_row_shadow(l->s, on);
    const float mid = (l->y[i] + l->y[i + 1]) / 2.0f, tall = high ? 24.0f : 18.0f;
    int n = 0;
    float y = mid;

    if (high || l->line.leans) {        /* the label with its words under it, all of it in the middle of the row */
        n = ui_min(line_count(l, r->note), 3);
        y = mid - (tall + (float)n * STEP) / 2.0f + tall / 2.0f;
    }
    pl_text(l->c, l->x + INSET + pl_off(&l->line, y), y, r->label, ink, shadow, pl_text_fit(l->c, r->label, l->w, high ? 6 : 4));
    if (n > 0) {
        (void)words_down(l, y + tall / 2.0f + STEP / 2.0f, r->note, n, ink, shadow);
    }
}

/* What happened, or the folders. */
static void draw_below(const Saves *l)
{
    const UiSavesPage *m = l->m;
    const s32 shadow = pl_row_shadow(l->s, 0);
    float y = l->y[UI_SAVES_ROWS] + 16.5f;
    int i;

    if (m->say[0] != '\0') {
        y = words_down(l, y, m->say, SAY_LINES, m->say_bad ? (l->s->light ? BAD_LIGHT : BAD_DARK) : l->s->ink, shadow) + 6.0f;
    }
    for (i = 0; i < m->n_folder && i < 2; i++) {
        y = words_down(l, y, m->folder_label[i], 1, l->s->dim, shadow);
        y = words_down(l, y, m->folder[i], 3, l->s->ink, shadow) + 6.0f;
    }
}

static u32 list_key(const Saves *l)
{
    const UiSavesPage *m = l->m;
    const int v[5] = { m->cur, m->busy, m->say_bad, m->n_folder, l->open };
    u32 key = fx_key(fx_key(0, v, sizeof v), &l->w, sizeof l->w);
    int i;

    for (i = 0; i < UI_SAVES_ROWS; i++) {
        key = fx_key_text(fx_key_text(key, m->row[i].label), m->row[i].note);
        key = fx_key(key, &m->row[i].off, sizeof m->row[i].off);
    }
    for (i = 0; i < m->n_folder && i < 2; i++) {
        key = fx_key_text(fx_key_text(key, m->folder_label[i]), m->folder[i]);
    }
    return fx_key_text(key, m->say);
}

static void draw_list(const Saves *l)
{
    EidosUiCtx *const c = l->c;
    const PlSet *const s = l->s;
    const float low = l->y[UI_SAVES_ROWS];
    float least, most;
    FxPart part;
    int i;

    pl_off_ends(&l->line, PL_TOP, l->foot, &least, &most);
    if (!pl_part(c, &part, "title saves", s->light, list_key(l), l->x + least, PL_TOP, fminf(l->xr + most, (float)l->m->in.w), l->foot)) {
        return;
    }
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        pl_band_row(c, s, &l->line, l->x, l->xr, l->y[i], l->y[i + 1], i == l->m->cur ? PL_CHOSEN : PL_REST, l->rgb);
    }
    pl_band_row(c, s, &l->line, l->x, l->xr, low, l->foot, PL_NONE, 0);
    for (i = 1; i <= UI_SAVES_ROWS; i++) {
        pl_band(c, &l->line, l->x, l->xr, l->y[i] - 0.675f, l->y[i] + 0.675f, s->dim, 255);
    }
    i = l->m->cur;
    pl_band_frame(c, &l->line, l->x + 3.75f, l->open ? l->xr - 3.75f : l->xr, l->y[i] + 0.75f, l->y[i + 1] - 0.75f, 2.775f, l->rgb);
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        draw_row(l, i);
    }
    draw_below(l);
    fx_part_end(c, &part);
}

static void place_spots(const Saves *l)
{
    UiSavesPage *m = l->m;
    int i;

    m->card.spot = m->card.before = m->card.after = k_nowhere;
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        if (l->open) {
            m->row[i].spot = pl_band_spot(&l->line, l->x, l->xr, l->y[i], l->y[i + 1]);
        } else {
            m->row[i].spot = pl_band_spot(&l->line, l->x, (float)m->in.w - pl_off(&l->line, l->y[i]), l->y[i], l->y[i + 1]);
            m->row[i].spot.lean_r = 0.0f;
        }
    }
}

void pl_title_saves(EidosUiCtx *c, int leans, UiSavesPage *m)
{
    const Saves l = saves_at(c, leans, m);
    const float left = (float)m->in.safe_l, which = l.x + pl_off(&l.line, WHICH_Y) - 18.0f;

    if (!m->scene) {
        tl_ground(c, l.s, &m->in, l.foot);
    } else {
        tl_scene(&m->in, l.open);
    }
    place_spots(&l);
    if (m->card.there) {
        tl_save(c, &m->in, &m->card, m->logo, m->logo_fine, &l.line, l.x, l.foot);
        if (m->card.n_save > 1) {
            tl_which(c, &m->card, which, WHICH_Y, PL_PAPER, (s32)PL_SHADOW, PL_PAPER);
            tl_which_spots(&m->card, which, WHICH_Y);
        }
    } else {
        bw2_logo_draw(c, m->logo, m->logo_fine, left + 10.5f, 30.0f, TL_LOGO);
        pl_text_lined(c, left + 13.5f, 147.0f, m->card.none, PL_PAPER, 4);
    }
    draw_list(&l);
    pl_seam(c, l.s, &l.line, l.x, PL_TOP, l.foot, 1);
    if (l.open) {
        pl_seam(c, l.s, &l.line, l.xr, PL_TOP, l.foot, 0);
    }
    pl_top_bar(c, l.s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_SAVE, m->top.title);
    pl_bar_count(c, l.s, &m->in, m->top.right);
    pl_hints(c, &m->in, &m->hints, l.s->accent);
}
