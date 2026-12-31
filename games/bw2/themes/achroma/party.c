/*
 * games/bw2/themes/achroma/party.c -- the party: the six on their cards over
 * the black strip that asks, the chosen one on the paper with what can be
 * done with it.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "achroma.h"
#include "ui_lang.h"

#define PAPER_X 414.0f          /* the paper's edge on row 360, at 640 dots */
#define CARD_H 70.0f
#define ROW_STEP 91
#define STRIP_Y 312.0f
#define LEAF 0x30C0A0u          /* a move that is used in the field */
#define BACK_BLUE 0x28A0F8u
#define GREY 0x505050u          /* a label on the paper */

typedef struct Side {
    EidosUiCtx *c;
    UiPartyPage *m;
    AcSheet s;
    int light;
    float right;                /* where its lines end */
} Side;

static u32 cap_of(int kind)
{
    return kind == UI_ACT_BACK ? BACK_BLUE : kind == UI_ACT_FIELD_MOVE ? LEAF : AC_ORANGE;
}

/* ---- the six ---- */

/* A word in place of the HP: can it learn this, is it entered. */
static void note_card(EidosUiCtx *c, const UiPartyPlace *p, const AcMonCard *q)
{
    static const u32 col[2][7] = {
        { 0, 0x88F070u, 0xF89090u, 0xF8D840u, 0xF8D840u, 0xC0C0D0u, 0xF89090u },
        { 0, 0x88F070u, 0xF03028u, 0xF8D840u, 0xF8D840u, 0xC0C0D0u, 0xF03028u },
    };
    const int light = q->light && (q->paint == AC_REST || q->paint == AC_PARTY);
    const float x = q->x0 + (q->upright0 ? 0.0f : CARD_H * AC_LEAN / 2.0f) + 5.0f;
    const UiImage *icon = q->second && p->mon.icon2 != NULL ? p->mon.icon2 : p->mon.icon;
    AcCard k = { 0 };
    char t[24];

    k.x0 = q->x0;
    k.x1 = q->x1;
    k.y = q->y;
    k.h = q->h;
    k.paint = q->paint;
    k.upright0 = q->upright0;
    k.light = q->light;
    ac_card(c, &k, &ac_paper);
    if (icon != NULL) {
        fx_image(c, ac_floor(c, x), q->y + 8.0f, icon, 5, 255, 0, 0);
    }
    ac_text(c, x + 62.0f, q->y + 12.0f, p->mon.name, AC_WHITE, light, UI_FONT_LARGE,
            ac_size_for(c, p->mon.name, q->x1 - 26.0f - x - 62.0f, 5));
    ac_text_right(c, q->x1 - 34.0f, q->y + 38.0f, p->note_text, col[q->light][p->note], light, 4);
    if (!p->mon.egg) {
        snprintf(t, sizeof t, ui_tr("Lv.%d"), p->mon.level);
        ac_text(c, x - 14.0f, q->y + 48.0f, t, AC_WHITE, light, UI_FONT_LARGE, 3);
    }
}

static u32 card_key(const UiPartyPlace *p, const AcMonCard *q)
{
    const UiPageMon *m = &p->mon;
    const int v[] = { p->there, p->note, m->egg, m->gender, m->level, m->hp, m->maxhp, m->status, m->held, m->species, m->form,
                      (int)(size_t)m->icon, q->paint, q->second, (int)(q->x1 * 8.0f) };
    u32 key = fx_key(0, v, sizeof v);

    key = fx_key_text(key, m->name);
    return p->note != UI_NOTE_NONE ? fx_key_text(key, p->note_text) : key;
}

static void draw_places(EidosUiCtx *c, UiPartyPage *m, const AcSheet *s)
{
    static const char *const part[6] = { "party 1", "party 2", "party 3", "party 4", "party 5", "party 6" };
    int i;

    for (i = 0; i < 6; i++) {
        UiPartyPlace *p = &m->place[i];
        const float y = (float)(30 + i / 2 * ROW_STEP + i % 2 * 8), my = y + CARD_H / 2.0f;
        const float l = (float)m->in.safe_l + (360.0f - my) * AC_LEAN - 28.0f, r = ac_edge(s, my) - 7.0f, q = (l + r) / 2.0f;
        const int fainted = p->there && !p->mon.egg && p->mon.hp == 0;
        AcMonCard k = { i % 2 != 0 ? q + 3.0f : l, i % 2 != 0 ? r : q - 3.0f, y, CARD_H, 0, m->in.look == AC_LOOK_WHITE2, AC_PARTY, 5, 0 };
        FxPart f;
        int x0, w;

        if (k.x0 < 5.0f) {
            k.x0 = 5.0f;
            k.upright0 = 1;
        }
        k.paint = p->moving || (m->from >= 0 && i == m->from) ? AC_PARTY_CHOSEN : i == m->cur ? AC_CHOSEN : fainted ? AC_FAINTED : AC_PARTY;
        k.second = i == m->cur && !fainted && (m->cur_age / 8u) % 2u == 1u;     /* the chosen one hops */
        x0 = (int)k.x0 - 16;
        w = (int)k.x1 + 20 - x0;
        if (fx_part_begin(c, &f, part[i], card_key(p, &k), x0, (int)y - 6, w, (int)CARD_H + 12)) {
            if (p->there && p->note != UI_NOTE_NONE) {
                note_card(c, p, &k);
            } else {
                ac_mon_card(c, p->there ? &p->mon : NULL, &k);
            }
            fx_part_end(c, &f);
        }
        memset(&p->mon.spot, 0, sizeof p->mon.spot);
        p->mon.spot.r.x = (int)(k.x0 + (k.upright0 ? 0.0f : CARD_H / 2.0f * AC_LEAN));
        p->mon.spot.r.y = (int)y;
        p->mon.spot.r.w = (int)(k.x1 - k.x0);
        p->mon.spot.r.h = (int)CARD_H;
        p->mon.spot.lean_l = k.upright0 ? 0.0f : AC_LEAN;
        p->mon.spot.lean_r = AC_LEAN;
    }
}

/* ---- the strip that asks ---- */

static int said_lines(const UiSaid *t)
{
    int n = 0, i;

    for (i = 0; t->text != NULL && i < t->lines; i++) {
        float w = 0.0f;

        if (fx_said(NULL, t->text, i, 0.0f, 0.0f, 0, 0, 0, 3, &w) && w > 0.0f) {
            n = i + 1;
        }
    }
    return n;
}

static void draw_strip(EidosUiCtx *c, UiPartyPage *m, float cut)
{
    const int light = m->in.look == AC_LOOK_WHITE2, lines = said_lines(&m->said);
    const float x = (float)m->in.safe_l + 14.0f, base = m->in.large_bars ? STRIP_Y - 10.0f : STRIP_Y;
    const float top = lines > 1 ? base - (float)(6 + (lines - 1) * AC_SAY_LINE - 2) : base, y = top + 7.0f;
    float end = cut + (360.0f - base - 14.0f) * AC_LEAN - 12.0f;
    AcSheet s = { 0 };
    int i;

    s.x = -60.0f;
    s.y = top;
    s.foot = 360;
    s.light = light;
    s.edge = AC_WHITE;
    ac_sheet(c, &s, &ac_paper);
    memset(&m->leave.spot, 0, sizeof m->leave.spot);
    if (m->leave.shown) {
        const float w = fx_text_w(c, m->leave.label, UI_FONT_LARGE, 3) + 26.0f, at = end - w;
        u32 face = light ? AC_WHITE : 0x383838u;

        face = m->leave.lit ? ac_mix(face, light ? 0u : 0xFFFFFFu, 0.15f) : face;
        ac_small_card(c, at, w, base + 8.0f, 17.0f, BACK_BLUE, face);
        ac_text(c, at + 14.0f, base + 9.0f, m->leave.label, AC_WHITE, light, UI_FONT_LARGE, 3);
        m->leave.spot.r.x = (int)at + 4;
        m->leave.spot.r.y = (int)base + 5;
        m->leave.spot.r.w = (int)w;
        m->leave.spot.r.h = 23;
        m->leave.spot.lean_l = m->leave.spot.lean_r = AC_LEAN;
        end = at - 8.0f;
    }
    for (i = 0; i < lines; i++) {
        fx_said(c, m->said.text, i, x, y + (float)(i * AC_SAY_LINE), light ? AC_INK : AC_WHITE, light ? 0xB03010u : 0xF8D840u,
                light ? 0xB8B8B0u : AC_BLACK, 4, NULL);
    }
    if (lines == 0) {
        const int thirds = ac_size_for(c, m->prompt, end - x, 4);

        ac_text(c, x, y + (thirds == 3 ? 3.0f : 0.0f), m->prompt, AC_WHITE, light, UI_FONT_LARGE, thirds);
    } else if (m->said.more) {
        const float at = end - 12.0f, row = base + 14.0f;
        const FxPoint p[3] = { { at, row }, { at + 12.0f, row }, { at + 6.0f, row + 7.0f } };

        ac_shape(c, p, 3, light ? AC_INK : AC_WHITE, light ? AC_INK : AC_WHITE, 255, 0);
    }
}

/* ---- the paper ---- */

static void level_right(const Side *d, const UiPageMon *p, float y)
{
    char t[24];

    if (!p->egg) {
        snprintf(t, sizeof t, ui_tr("Lv.%d"), p->level);
        ac_ink_right(d->c, d->right, y, t, 3);
    }
}

#define HEAD_TOP   24.0f            /* under the page's bar */
#define HEAD_FOOT  132.0f           /* where it stands: the same row whatever is listed below */

/* Whether the standing picture fits between the bar, the sheet's edge and the page's side with `k` pixels a dot, and the
 * place nearest to `want` where it does (else the one that keeps it off the side). */
static int head_fits(const Side *d, const UiImage *im, int dx, int dy, int k, float want, float *x)
{
    const float dot = (float)k / (float)ui_canvas_sub(d->c->canvas), end = d->right + 6.0f;
    float from = -1000.0f, to = 1000.0f;
    AcSheet s = d->s;
    int i, j, tall = 1;

    s.down = 0.0f;
    for (j = 0; j < im->h; j++) {
        const u8 *const row = &im->rgba[(size_t)j * (size_t)im->w * 4u];
        const float y = HEAD_FOOT + (float)(dy + j) * dot;
        int a = -1, b = -1;

        for (i = 0; i < im->w; i++) {
            if (row[4 * i + 3] != 0) {
                a = a < 0 ? i : a;
                b = i;
            }
        }
        if (a < 0) {
            continue;
        }
        tall = tall && y >= HEAD_TOP;
        from = fmaxf(from, ac_edge(&s, y) + 5.0f - (float)(dx + a) * dot);
        to = fminf(to, end - (float)(dx + b + 1) * dot);
    }
    *x = fminf(fmaxf(want, from), to);
    return tall && from <= to;
}

/* The chosen Pokemon as large as there is room for it, twice its size at most. */
static void head_mon(const Side *d, const UiPageMon *m)
{
    const u16 species = m->egg ? (u16)(m->species == 490 ? 651 : 650) : (u16)m->species;
    const u8 form = m->egg ? 0 : (u8)m->form;
    const float want = d->right - 46.0f;
    int dx, dy, w, h, thirds;
    float x = want;
    const UiImage *im = ui_mon_front_form_stand(species, form, m->gender, m->shiny, 0, &dx, &dy, &w, &h);

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    for (thirds = 6; thirds > 3 && !head_fits(d, im, dx, dy, fx_px(d->c, thirds), want, &x); thirds--) {
    }
    if (thirds == 3) {
        (void)head_fits(d, im, dx, dy, fx_px(d->c, 3), want, &x);
    }
    (void)fx_mon(d->c, x + (d->s.down != 0.0f ? d->s.down * AC_LEAN : 0.0f), HEAD_FOOT, species, form, m->gender, m->shiny, d->m->cur_age, thirds, 0, 0, NULL);
}

/* The chosen Pokemon, its name and, where there is room, its types and what it holds. */
static void side_head(const Side *d, const UiPartyPlace *p, int types)
{
    const UiPartyPage *m = d->m;
    const float x = ac_edge(&d->s, 168.0f) + 18.0f, name = ac_edge(&d->s, 148.0f) + 12.0f;
    int n = 0;

    head_mon(d, &p->mon);
    ac_ink(d->c, &ac_paper, name, 134.0f, p->mon.name, UI_FONT_LARGE, ac_size_for(d->c, p->mon.name, d->right - 40.0f - name, 4));
    level_right(d, &p->mon, 140.0f);
    if (p->mon.egg || !types) {
        return;
    }
    if (m->type1 != UI_NO_VALUE) {
        ac_type(d->c, x, 162.0f, m->type1);
        n++;
    }
    if (m->type2 != UI_NO_VALUE) {
        ac_type(d->c, x + 36.0f, 162.0f, m->type2);
        n++;
    }
    ac_ink_right(d->c, d->right, fx_text_w(d->c, m->held, UI_FONT_LARGE, 3) > d->right - x - (float)(n * 36) ? 151.0f : 163.0f, m->held, 3);
}

static void side_moves(const Side *d)
{
    const UiPartyPage *m = d->m;
    const float x = ac_edge(&d->s, 198.0f) + 12.0f;
    const FxPoint p[4] = { { x, 190.0f }, { (float)m->in.w, 190.0f }, { (float)m->in.w, 206.0f }, { x - 16.0f * AC_LEAN, 206.0f } };
    char t[24];
    int i;

    ac_shape(d->c, p, 4, d->light ? 0xD0D0C8u : 0x383838u, d->light ? 0xC0C0B8u : 0x282828u, 255, !d->light);
    ac_text(d->c, x + 8.0f, 191.0f, ui_tr("MOVES"), AC_WHITE, d->light, UI_FONT_LARGE, 3);
    for (i = 0; i < 4; i++) {
        const UiPageMove *v = &m->move[i];
        const float my = 230.0f + (float)(i * 28), at = ac_edge(&d->s, my) + 24.0f;

        if (!v->there) {
            continue;
        }
        snprintf(t, sizeof t, "%d/%d", v->pp, v->maxpp);
        ac_ink(d->c, &ac_paper, at, my - 10.0f, v->name, UI_FONT_LARGE, ac_size_for(d->c, v->name, d->right - 38.0f - at, 4));
        ac_ink_right(d->c, d->right, my - 7.0f, t, 3);
    }
}

/* What can be done with it, a folder card a line, the last one on row `foot`; they stand closer when they do not fit under `top`. */
static void side_menu(const Side *d, float top, float foot, float wide)
{
    UiAnswers *a = &d->m->act;
    const float last = ac_foot_row(&d->m->in, foot);
    const float step = a->n > 1 ? fminf(wide, (last - top) / (float)(a->n - 1)) : wide, h = fminf(31.0f, step - 2.0f);
    int i;

    for (i = 0; i < a->n; i++) {
        const int chosen = i == a->cur;
        const float my = last - (float)(a->n - 1 - i) * step;
        const float x = ac_folder(d->c, &d->s, &d->m->in, my, h, 40.0f, chosen, cap_of(d->m->act_kind[i]), NULL, &a->spot[i]) + 24.0f;
        const int thirds = h < 25.0f ? 3 : ac_size_for(d->c, a->label[i], d->right - x, 4);

        ac_text(d->c, x, my - (thirds == 4 ? 7.0f : 5.0f), a->label[i], AC_WHITE, d->light && !chosen, UI_FONT_LARGE, thirds);
    }
}

/* An item on its own: its picture and name. */
static void item_head(const Side *d, const UiPageItem *t, float my)
{
    const float x = ac_edge(&d->s, my) + 10.0f, name = x + 44.0f;
    char n[16];

    if (t->icon != NULL) {
        fx_image(d->c, x, my - 26.0f, t->icon, 4, 255, 0, 0);
    }
    ac_ink(d->c, &ac_paper, name, my - 18.0f, t->name, UI_FONT_LARGE, ac_size_for(d->c, t->name, d->right - name, 4));
    if (t->count != UI_NO_VALUE) {
        snprintf(n, sizeof n, "x%d", t->count);
        ac_ink_right(d->c, d->right, my - 30.0f, n, 3);
    }
}

/* The bar of the HP, the two DS colours of its state. */
static void hp_line(const Side *d, const UiPageMon *p, float y)
{
    const float x = ac_edge(&d->s, y) + 20.0f, w = d->right - 6.0f - x;
    const u32 rgb = p->hp * 2 > p->maxhp ? 0x28D050u : p->hp * 5 > p->maxhp ? 0xF8B000u : 0xF83040u;

    ac_slab(d->c, x - 2.0f, y - 1.0f, w + 4.0f, 10.0f, AC_BLACK);
    ac_slab(d->c, x, y, w, 8.0f, 0xB8B8B0u);
    if (p->hp > 0 && p->maxhp > 0) {
        ac_slab(d->c, x, y, fmaxf(2.0f, w * (float)p->hp / (float)p->maxhp), 8.0f, rgb);
    }
}

/* An item is used or given: what it does, and whom it is for. */
static void side_item(const Side *d, const UiPartyPlace *p)
{
    const UiPartyPage *m = d->m;
    const AcPara words = { NULL, ac_edge(&d->s, 96.0f) + 18.0f, 76.0f, d->right, 14.0f, 4, 3, 1, 0, 0 };
    float down, held;
    char t[24];

    item_head(d, &m->item, 60.0f);
    /* a text of more than four lines moves what stands below it */
    down = 14.0f * (float)ui_clamp(ac_para(d->c, &words, m->item.text) - words.max, 0, 6);
    if (p == NULL) {
        return;
    }
    ac_panel(d->c, &d->s, &m->in, 142.0f + down, 158.0f + down, 7.0f);
    ac_text(d->c, ac_edge(&d->s, 150.0f + down) + 18.0f, 143.0f + down, p->mon.name, AC_WHITE, d->light, UI_FONT_LARGE, 3);
    if (p->mon.egg) {
        return;
    }
    ac_shade(d->c, &d->s, &m->in, 170.0f + down, 196.0f + down);
    ac_ink_in(d->c, ac_edge(&d->s, 183.0f + down) + 18.0f, 173.0f + down, ui_tr("HP"), GREY, 4);
    snprintf(t, sizeof t, "%d/%d", p->mon.hp, p->mon.maxhp);
    ac_ink_right(d->c, d->right - 2.0f, 173.0f + down, t, 4);
    hp_line(d, &p->mon, 212.0f + down);
    held = fminf(240.0f + down, ac_foot_row(&m->in, 317.0f) - 3.0f);
    ac_ink(d->c, &ac_paper, ac_edge(&d->s, held + 10.0f) + 18.0f, held, m->held, UI_FONT_LARGE,
           ac_size_for(d->c, m->held, d->right - ac_edge(&d->s, held + 10.0f) - 18.0f, 4));
}

/* A move is taught: the machine and what the move does. */
static void side_teach(const Side *d)
{
    const UiPartyPage *m = d->m;
    const UiPageMove *v = &m->item.move;
    static const char *const name[3] = { "PP", "POWER", "ACCURACY" };
    const int value[3] = { v->maxpp, v->power, v->accuracy };
    const AcPara words = { &d->s, 20.0f, 198.0f, d->right - 2.0f, 16.0f, 7, 3, 1, 0, 0 };
    const float x = ac_edge(&d->s, 100.0f);
    int i;

    if (m->item.icon != NULL) {
        fx_image(d->c, ac_edge(&d->s, 56.0f) + 10.0f, 30.0f, m->item.icon, 4, 255, 0, 0);
    }
    if (m->item.id != 0) {
        const float at = ac_edge(&d->s, 46.0f) + 52.0f;

        ac_ink_in(d->c, at, 38.0f, m->item.name, GREY, ac_size_for(d->c, m->item.name, d->right - at, 4));
    }
    ac_ink_right(d->c, d->right, 66.0f, v->name, ac_size_for(d->c, v->name, d->right - x - 12.0f, 4));
    ac_type(d->c, x + 18.0f, 92.0f, v->type);
    ac_kind(d->c, x + 54.0f, 92.0f, v->kind);
    for (i = 0; i < 3; i++) {
        const float y = 126.0f + (float)(i * 25);
        char t[16];

        if (i % 2 == 0) {
            ac_shade(d->c, &d->s, &m->in, y - 11.0f, y + 13.0f);
        }
        ac_number(t, sizeof t, value[i]);
        ac_ink_in(d->c, ac_edge(&d->s, y) + 18.0f, y - 7.0f, ui_tr(name[i]), GREY, 3);
        ac_ink_right(d->c, d->right - 2.0f, y - 10.0f, t, 4);
    }
    ac_para(d->c, &words, v->text);
}

/* Entering a battle: who is in, in what order. */
static void side_order(const Side *d)
{
    UiPartyPage *m = d->m;
    const int n = m->order_max < 1 ? 1 : m->order_max > 6 ? 6 : m->order_max;
    const float last = m->act.n > 0 ? 180.0f : 282.0f, step = fminf(46.0f, (last - 42.0f) / (float)n), h = fminf(34.0f, step - 3.0f);
    UiPageButton *const b[2] = { &m->confirm, &m->cancel };
    int i;

    for (i = 0; i < n; i++) {
        const int in = i < m->n_order && m->order[i] >= 0 && m->order[i] < 6 && m->place[m->order[i]].there;
        const UiPageMon *p = in ? &m->place[m->order[i]].mon : NULL;
        const float my = 39.0f + step / 2.0f + (float)i * step, x = ac_edge(&d->s, my) + 58.0f;
        const int thirds = h < 22.0f ? 3 : 4;

        ac_list_row(d->c, &d->s, &m->in, my, h, 50.0f, 0.0f, in ? 0xF8D840u : 0x909088u, NULL);
        if (in && h > 25.0f) {
            ac_fit(d->c, ac_edge(&d->s, my), my, my, 50.0f, 8.0f, p->icon);
        }
        ac_ink_in(d->c, x, my - (thirds == 4 ? 10.0f : 7.0f), in ? p->name : "-----", in ? AC_INK : 0x909088u, thirds);
    }
    if (m->act.n > 0) {
        side_menu(d, 205.0f, 205.0f + (float)(m->act.n - 1) * 34.0f, 34.0f);
    } else if (m->confirm.shown) {
        ac_pair(d->c, &d->s, &m->in, ac_foot_row(&m->in, 317.0f), b, AC_ORANGE);
    }
}

/* Two change places. */
static void side_switch(const Side *d)
{
    const UiPartyPage *m = d->m;
    const int who[2] = { m->from, m->cur };
    int i;

    for (i = 0; i < 2; i++) {
        const float y = (float)(i * 100);
        const UiPageMon *p = who[i] >= 0 && who[i] < 6 && m->place[who[i]].there ? &m->place[who[i]].mon : NULL;

        if (p == NULL || (i == 1 && who[0] == who[1])) {
            continue;
        }
        ac_ink(d->c, &ac_paper, ac_edge(&d->s, y + 60.0f) + 18.0f, y + 48.0f, p->name, UI_FONT_LARGE, 4);
        if (p->icon != NULL) {
            fx_image(d->c, ac_floor(d->c, ac_edge(&d->s, y + 100.0f) + 18.0f), y + 70.0f, p->icon, 5, 255, 0, 0);
        }
    }
    ac_arrow(d->c, d->right - 72.0f, 128.0f, 6.0f, 1, 0x505050u);
}

/* What a level brought: the gains, then the new values. */
static void side_stats(const Side *d)
{
    const UiPartyPage *m = d->m;
    int i;

    for (i = 0; i < UI_PARTY_STATS; i++) {
        const float my = 212.0f + (float)(i * 21), x = ac_edge(&d->s, my) + 18.0f;
        const float w = d->right - 2.0f;
        char t[16];

        if (i % 2 == 0) {
            ac_shade(d->c, &d->s, &m->in, my - 10.0f, my + 11.0f);
        }
        ac_ink(d->c, &ac_paper, x, my - 7.0f, m->stat[i].name, UI_FONT_LARGE, 3);
        snprintf(t, sizeof t, m->stats == 1 ? "%+d" : "%d", m->stat[i].value);
        if (m->stats == 1) {
            ac_ink_in(d->c, w - fx_text_w(d->c, t, UI_FONT_LARGE, 4), my - 10.0f, t, 0x207838u, 4);
        } else {
            ac_ink_right(d->c, w, my - 10.0f, t, 4);
        }
    }
}

static void draw_side(const Side *d)
{
    UiPartyPage *m = d->m;
    const UiPartyPlace *p = m->detail >= 0 && m->detail < 6 && m->place[m->detail].there ? &m->place[m->detail] : NULL;

    if (m->order_max > 0) {
        side_order(d);
    } else if (m->stats != 0 && p != NULL) {
        side_head(d, p, 1);
        side_stats(d);
    } else if (m->from >= 0) {
        side_switch(d);
    } else if (m->act.n > 0) {
        if (m->item.id != 0) {
            item_head(d, &m->item, 60.0f);
        } else if (p != NULL) {
            side_head(d, p, m->act.n <= 4);
        }
        if (m->act.n > 4) {
            side_menu(d, m->item.id != 0 ? 96.0f : 169.0f, 318.0f, 34.0f);
        } else {
            side_menu(d, m->item.id != 0 ? 96.0f : 200.0f, 217.0f + (float)(m->act.n - 1) * 33.0f, 33.0f);
        }
    } else if (m->item.move.there) {
        side_teach(d);
    } else if (m->item.id != 0) {
        side_item(d, p);
    } else if (p != NULL) {
        side_head(d, p, 1);
        if (!p->mon.egg) {
            side_moves(d);
        }
    }
}

void ac_party(EidosUiCtx *c, UiPartyPage *m)
{
    const int light = m->in.look == AC_LOOK_WHITE2;
    Side d = { c, m, ac_page_sheet(&m->in, PAPER_X, AC_ORANGE), light, (float)(m->in.w - m->in.safe_r - 8) };
    FxPart f;
    int i;

    m->column = UI_PARTY_GRID;
    ac_page_all(&m->in, &m->panel);
    memset(&m->confirm.spot, 0, sizeof m->confirm.spot);
    memset(&m->cancel.spot, 0, sizeof m->cancel.spot);
    for (i = 0; i < UI_ANSWERS_MAX; i++) {
        memset(&m->act.spot[i], 0, sizeof m->act.spot[i]);
    }
    memset(&m->act.up, 0, sizeof m->act.up);
    memset(&m->act.down, 0, sizeof m->act.down);
    m->act.panel = m->panel;
    if (fx_part_begin(c, &f, "party ground", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        ac_grid(c, &m->in);
        ac_black_side(c, -34.0f, 360, light);
        fx_part_end(c, &f);
    }
    draw_places(c, m, &d.s);
    draw_strip(c, m, d.s.x);
    if (fx_part_begin(c, &f, "party paper", fx_key(0, &light, sizeof light), 0, 0, m->in.w, m->in.h)) {
        ac_sheet(c, &d.s, &ac_paper);
        fx_part_end(c, &f);
    }
    draw_side(&d);
    ac_page_top(c, &m->in, &m->top, AC_ORANGE, AC_ORANGE);
    ac_hints(c, &m->in, &m->hints, AC_ORANGE, light);
}
