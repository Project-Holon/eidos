/*
 * games/bw2/themes/achroma/medals.c -- the Medal Box: the Medals lie on the
 * paper, the chosen one is large on the black side; how they are shown, and
 * the manual that lies in the box.
 */
#include <math.h>
#include <string.h>

#include "achroma.h"

#define PAPER_X 186.0f
#define GOLD 0xF0B030u
#define GREY 0x909090u
#define CELL_W 51.0f
#define CELL_H 57.0f
#define CELLS_Y 44.0f
#define NAME_H 41.0f
#define NAMES_Y 40.0f
#define SHINES 20               /* frames */

typedef struct Page {
    EidosUiCtx *c;
    UiMedalsPage *m;
    AcSheet s;
    int light;
    float x;                    /* where the black side's words begin */
    float wide;                 /* dots more than 640 that the black side takes */
} Page;

static float edge(const Page *p, float y)
{
    return ac_edge(&p->s, y);
}

static void lean_box(EidosUiCtx *c, float x, float y, float w, float h, u32 top, u32 low)
{
    const float d = h * AC_LEAN;
    const FxPoint p[4] = { { x + d, y }, { x + w + d, y }, { x + w, y + h }, { x, y + h } };

    ac_shape(c, p, 4, top, low, 255, 0);
}

static void set_spot(UiSpot *s, float x, float y, float w, float h)
{
    s->r.x = (int)(x + h * AC_LEAN);
    s->r.y = (int)y;
    s->r.w = (int)w;
    s->r.h = (int)h;
    s->lean_l = s->lean_r = AC_LEAN;
}

/* ---- the Medals side by side ---- */

static void draw_bar(const Page *p, int first)
{
    const UiMedalsPage *m = p->m;
    const int lines = (m->total + m->cols - 1) / m->cols;
    const float x = (float)(m->in.w - m->in.safe_r - 7), h = (float)m->rows * CELL_H - 15.0f;

    if (lines > m->rows) {
        const float a = CELLS_Y + h * (float)first / (float)lines, b = CELLS_Y + h * (float)(first + m->rows) / (float)lines;

        ac_box(p->c, (int)x, (int)CELLS_Y, 3, (int)h, 0xB8B8B0u);
        ac_box(p->c, (int)x, (int)(a + 0.5f), 3, (int)(b - a + 0.5f), 0x303030u);
    }
}

static void draw_columns(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiMedalsPage *m = p->m;
    int j;

    for (j = 0; j < m->n && j < m->cols * m->rows; j++) {
        UiMedal *q = &m->medal[j];
        const float y = CELLS_Y + (float)(j / m->cols) * CELL_H, x = edge(p, y + 48.0f) + 18.0f + (float)(j % m->cols) * CELL_W;
        const int chosen = m->first + j == m->cur;

        lean_box(c, x - 1.0f, y, 45.0f, 48.0f, chosen ? AC_BLACK : 0xC8C8C0u, chosen ? AC_BLACK : 0xC8C8C0u);
        lean_box(c, x + 0.2f, y + 1.2f, 42.6f, 45.6f, chosen ? 0x404040u : 0xFCFCF8u, chosen ? 0x202020u : 0xE4E4DCu);
        if (chosen) {
            lean_box(c, x - 1.0f, y, 5.0f, 48.0f, GOLD, GOLD);
        }
        if (q->icon != NULL) {
            fx_image(c, floorf((x + 8.6f) * 3.0f) / 3.0f, y + 2.0f, q->icon, 4, 255, 0, 0);
        }
        if (q->is_new) {
            ac_box(c, (int)(x + 52.0f), (int)y + 4, 6, 6, AC_BLACK);
            ac_box(c, (int)(x + 53.0f), (int)y + 5, 4, 4, GOLD);
        }
        set_spot(&q->spot, x - 1.0f, y, 45.0f, 48.0f);
    }
    draw_bar(p, m->first / m->cols);
}

/* ---- the Medals with their names ---- */

/* A light card on the paper; the chosen one is dark with a coloured tooth. */
static void name_card(EidosUiCtx *c, float x, float w, float y, float h, int chosen)
{
    if (chosen) {
        const float d = h * AC_LEAN;
        const FxPoint under[4] = { { x + d + 3.0f, y + 3.0f }, { x + w + d + 3.0f, y + 3.0f }, { x + w + 3.0f, y + h + 3.0f }, { x + 3.0f, y + h + 3.0f } };

        ac_shape(c, under, 4, 0x101018u, 0x101018u, 77, 0);
        lean_box(c, x, y, w, h, AC_BLACK, AC_BLACK);
        lean_box(c, x + 1.6f, y + 1.5f, w - 2.8f, h - 3.0f, 0x404040u, 0x202020u);
        lean_box(c, x + 1.6f, y + 1.5f, 9.0f, h - 3.0f, ac_mix(GOLD, 0xFFFFFFu, 0.2f), ac_mix(GOLD, 0u, 0.25f));
    } else {
        lean_box(c, x, y, w, h, 0x707068u, 0x707068u);
        lean_box(c, x + 1.3f, y + 1.2f, w - 2.5f, h - 2.4f, 0xFCFCF8u, 0xECECE4u);
    }
}

static void draw_names(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiMedalsPage *m = p->m;
    const float end = (float)(m->in.w - m->in.safe_r - 12), h = 36.0f, box = end - 28.0f;
    int j;

    for (j = 0; j < m->n && j < m->rows; j++) {
        UiMedal *q = &m->medal[j];
        const float y = NAMES_Y + (float)j * NAME_H, a = edge(p, y + h) + 16.0f, x = a + h * AC_LEAN * 0.5f;
        const int chosen = m->first + j == m->cur, thirds = ac_size_for(c, q->name, box - 8.0f - x - 54.0f, 4);

        name_card(c, a, end - a, y, h, chosen);
        if (q->icon != NULL) {
            fx_image(c, floorf((x + 14.0f) * 3.0f) / 3.0f, y + 2.0f, q->icon, 3, 255, 0, 0);
        }
        if (chosen) {
            ac_text(c, x + 54.0f, y + (thirds == 4 ? 9.0f : 12.0f), q->name, AC_WHITE, 0, UI_FONT_LARGE, thirds);
        } else {
            ac_ink(c, &ac_paper, x + 54.0f, y + (thirds == 4 ? 9.0f : 12.0f), q->name, UI_FONT_LARGE, thirds);
        }
        set_spot(&q->spot, a, y, end - a, h);
        if (!q->hint) {
            ac_box(c, (int)box, (int)y + 12, 12, 12, AC_BLACK);
            ac_box(c, (int)box + 1, (int)y + 13, 10, 10, q->id == m->favorite ? GOLD : 0xF0F0E8u);
            q->box.r.x = (int)box - 8;
            q->box.r.y = (int)y;
            q->box.r.w = 28;
            q->box.r.h = (int)h;
        }
        if (q->is_new) {
            ac_box(c, (int)box - 16, (int)y + 15, 6, 6, AC_BLACK);
            ac_box(c, (int)box - 15, (int)y + 16, 4, 4, GOLD);
        }
    }
    if (m->first > 0) {
        ac_arrow(c, end - 24.0f, 30.0f, 4.0f, 0, 0x606060u);
    }
    if (m->first + m->rows < m->total) {
        ac_arrow(c, end - 24.0f, fminf(NAMES_Y + (float)m->rows * NAME_H + 2.0f, (float)(m->in.h - AC_FOOT_H(m->in.large_bars) - 5)), 4.0f, 1, 0x606060u);
    }
}

/* ---- the black side ---- */

static void draw_chosen(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiMedalsPage *m = p->m;
    const UiMedal *q = m->cur >= m->first && m->cur < m->first + m->n ? &m->medal[m->cur - m->first] : NULL;
    const float right = p->x + 142.0f + p->wide;
    AcPara words = { NULL, p->x, 0.0f, right, 15.0f, 8, 3, 0, AC_WHITE, p->light };
    float y;
    int n;

    if (q == NULL) {
        words.y = 142.0f;
        words.thirds = 4;
        words.step = 20.0f;
        ac_para(c, &words, m->total == 0 ? m->empty : "");
        return;
    }
    if (q->icon != NULL) {
        const int shine = m->turning >= 0 && m->turning < SHINES ? 170 - 170 * m->turning / SHINES : 0;

        fx_image(c, p->x + 8.0f, 38.0f, q->icon, 9, 255, AC_WHITE, shine);
    }
    if (q->id == m->favorite && !q->hint) {
        const AcPara fav = { NULL, p->x + 96.0f, 38.0f, p->x + 156.0f + p->wide, 14.0f, 2, 3, 0, GOLD, p->light };

        ac_para(c, &fav, m->favorite_label);
    }
    n = ac_text_wrapped(c, p->x, 142.0f, 186.0f + p->wide, 24, 2, q->name, AC_WHITE, p->light, ac_words_size(c, q->name, 186.0f + p->wide, 6));
    y = 146.0f + 24.0f * (float)n;
    ac_text(c, p->x, y, m->date_label, GREY, p->light, UI_FONT_LARGE, 3);
    ac_text(c, p->x, y + 14.0f, m->date, AC_WHITE, p->light, UI_FONT_LARGE, 3);
    words.y = y + 36.0f;
    ac_para(c, &words, m->text);
}

static void draw_menu(const Page *p)
{
    EidosUiCtx *c = p->c;
    UiMedalsPage *m = p->m;
    const AcPara ask = { NULL, p->x, 38.0f, p->x + 134.0f + p->wide, 14.0f, 3, 3, 0, AC_WHITE, p->light };
    int j;

    ac_para(c, &ask, m->question);
    for (j = 0; j < m->show.n; j++) {
        const float y = 78.0f + (float)j * 34.0f, r = edge(p, y + 27.0f) - 14.0f;
        const int chosen = j == m->show.cur, pale = chosen != p->light;
        const FxPoint q[4] = { { -9.0f, y }, { r + 27.0f * AC_LEAN, y }, { r, y + 27.0f }, { -9.0f, y + 27.0f } };
        const int thirds = ac_size_for(c, m->show.label[j], r - p->x - 14.0f, 4);

        ac_shape(c, q, 4, pale ? 0xF8F8F8u : 0x303030u, pale ? 0xD8D8D8u : 0x202020u, 255, 0);
        if (pale) {
            ac_ink(c, &ac_paper, p->x + 2.0f, y + (thirds == 4 ? 6.0f : 8.0f), m->show.label[j], UI_FONT_LARGE, thirds);
        } else {
            ac_text(c, p->x + 2.0f, y + (thirds == 4 ? 6.0f : 8.0f), m->show.label[j], AC_WHITE, 0, UI_FONT_LARGE, thirds);
        }
        memset(&m->show.spot[j], 0, sizeof m->show.spot[j]);
        m->show.spot[j].r.x = 0;
        m->show.spot[j].r.y = (int)y;
        m->show.spot[j].r.w = (int)(r + 27.0f * AC_LEAN);
        m->show.spot[j].r.h = 27;
        m->show.spot[j].lean_r = AC_LEAN;
    }
}

/* ---- the manual ---- */

static void draw_manual(const Page *p)
{
    EidosUiCtx *c = p->c;
    const UiMedalsPage *m = p->m;
    const AcPara note = { NULL, p->x, 0.0f, p->x + 125.0f + p->wide, 15.0f, 5, 3, 0, AC_WHITE, p->light };
    AcPara at = note;
    float y = 44.0f;
    int i;

    at.y = 44.0f + 26.0f * (float)ac_text_wrapped(c, p->x, 38.0f, 150.0f + p->wide, 26, 2, m->manual_title, AC_WHITE, p->light, 6);
    ac_para(c, &at, m->manual_note);
    for (i = 0; i < m->n_manual; i++) {
        AcPara words = { &p->s, 22.0f, 0.0f, (float)(m->in.w - m->in.safe_r - 44), 20.0f, 7, 4, 1, 0, 0 };

        if (m->manual[i].key[0] != '\0') {
            const float w = fx_text_w(c, m->manual[i].key, UI_FONT_LARGE, 4) + 22.0f;

            lean_box(c, edge(p, y + 22.0f) + 22.0f, y, w, 22.0f, AC_BLACK, AC_BLACK);
            ac_text(c, edge(p, y + 11.0f) + 33.0f, y + 2.0f, m->manual[i].key, AC_WHITE, 0, UI_FONT_LARGE, 4);
            y += 34.0f;
        }
        words.y = y;
        y += 20.0f * (float)ac_para(c, &words, m->manual[i].text) + 16.0f;
    }
}

/* ---- the page ---- */

static void ground(const Page *p)
{
    const UiPageIn *in = &p->m->in;
    const FxPoint q[4] = { { -20.0f, 0.0f }, { (float)in->w + 20.0f, 0.0f }, { (float)in->w + 20.0f, (float)in->h }, { -20.0f, (float)in->h } };

    ac_shape(p->c, q, 4, p->light ? 0xD0D0C8u : 0x383838u, p->light ? 0xC0C0B8u : 0x282828u, 255, !p->light);
    ac_sheet(p->c, &p->s, &ac_paper);
}

/* How many there are room for; the edge moves right only as far as another column does not need the dots. */
static void measure(Page *p)
{
    UiMedalsPage *m = p->m;
    const int rows_end = m->in.h - AC_FOOT_H(m->in.large_bars) - 4, over = m->in.w - m->in.safe_l - m->in.safe_r - 640;

    if (m->view == UI_MEDALS_NAMES) {
        m->cols = 1;
        m->rows = (int)(((float)rows_end - NAMES_Y + 5.0f) / NAME_H);
        p->wide = over > 0 ? (float)over / 3.0f : 0.0f;
    } else {
        const int more = over > 0 ? over / (int)CELL_W : 0;

        m->cols = 6 + (more + 1) / 2;
        m->rows = (int)(((float)rows_end - CELLS_Y + 9.0f) / CELL_H);
        while (m->cols * m->rows > UI_MEDALS_VIEW) {
            m->rows--;
        }
        p->wide = over > 0 ? (float)over - (float)(m->cols - 6) * CELL_W : 0.0f;
    }
    if (m->n_manual > 0) {
        p->wide = over > 0 ? (float)over / 3.0f : 0.0f;
    }
    m->across = 1;
}

void ac_medals(EidosUiCtx *c, UiMedalsPage *m)
{
    Page p = { c, m, ac_page_sheet(&m->in, PAPER_X, GOLD), m->in.look == AC_LOOK_WHITE2, (float)m->in.safe_l + 16.0f, 0.0f };
    FxPart f;
    int i;
    u32 key;

    measure(&p);
    p.s.x = PAPER_X + (float)m->in.safe_l + p.wide;
    key = fx_key(fx_key(0, &p.light, sizeof p.light), &p.s.x, sizeof p.s.x);
    if (fx_part_begin(c, &f, "medals ground", key, 0, 0, m->in.w, m->in.h)) {
        ground(&p);
        fx_part_end(c, &f);
    }
    for (i = 0; i < UI_MEDALS_VIEW; i++) {
        memset(&m->medal[i].spot, 0, sizeof m->medal[i].spot);
        memset(&m->medal[i].box, 0, sizeof m->medal[i].box);
    }
    memset(&m->up, 0, sizeof m->up);
    memset(&m->down, 0, sizeof m->down);
    memset(&m->list, 0, sizeof m->list);
    if (m->n_manual > 0) {
        draw_manual(&p);
    } else {
        m->list.r.x = (int)edge(&p, (float)m->in.h);
        m->list.r.y = AC_BAR_H(m->in.large_bars);
        m->list.r.w = m->in.w - m->list.r.x;
        m->list.r.h = m->in.h - AC_FOOT_H(m->in.large_bars) - m->list.r.y;
        if (m->view == UI_MEDALS_NAMES) {
            draw_names(&p);
        } else {
            draw_columns(&p);
        }
        if (m->show.n > 0) {
            draw_menu(&p);
        } else {
            draw_chosen(&p);
        }
    }
    ac_page_top(c, &m->in, &m->top, GOLD, GOLD);
    ac_say(c, &m->in, &m->say, GOLD);
    ac_hints(c, &m->in, &m->hints, GOLD, p.light);
}
