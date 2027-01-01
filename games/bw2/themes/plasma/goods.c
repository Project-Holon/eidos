/*
 * games/bw2/themes/plasma/goods.c -- what the Bag and the shop share: the
 * chosen item on its pocket's colour at the left, its description under it,
 * a list's row, and the amount (plasma.h).
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "plasma.h"

#include "ui_lang.h"

#define ITEM_THIRDS 11          /* the item's picture                      */
#define NOTE_X 13.5f
#define NOTE_LEAST 43.5f        /* the description's piece, and how it grows */
#define NOTE_STEP 4.5f
#define NOTE_TALL 201.0f        /* higher than this: smaller letters       */

u32 pl_pocket_rgb(int pocket)
{
    static const u32 rgb[6] = { 0x8C98ACu, 0x38A850u, 0x8C54D0u, 0xE07C18u, 0xD83838u, 0xB89C10u };

    return rgb[pocket >= 0 && pocket < 6 ? pocket : 0];
}

PlType pl_field_type(u32 rgb)
{
    const PlType t = { pl_mix(rgb, 0x24262Bu, 0.16f), pl_mix(rgb, 0xFFFFFFu, 0.16f), pl_mix(rgb, 0x101216u, 0.56f) };

    return t;
}

/* ---- the description ---- */

static float note_row(float foot, float h, int thirds)
{
    return foot - h + (thirds == 4 ? 15.9375f : 12.75f);
}

/* The words' last row when the piece is h high: the lines are as wide as the line leaves them, so it depends on h. */
static float note_end(EidosUiCtx *c, const PlLine *l, float left, float x, const char *text, float foot, float h, int thirds, u32 ink, s32 shadow)
{
    const float step = thirds == 4 ? 18.75f : 15.0f;
    float y = note_row(foot, h, thirds);
    char line[1][PL_LINE];

    while (*text != '\0') {
        const float w = x + fminf(pl_off(l, y - 7.0f), pl_off(l, y + 7.0f)) - 9.0f - left;

        if (pl_lines(c, text, w, thirds, 1, line) == 0) {
            break;
        }
        if (ink != PL_MEASURE) {
            pl_text(c, left, y, line[0], ink, shadow, thirds);
        }
        text += strlen(line[0]);
        text += *text == ' ' || *text == '\n';
        y += step;
    }
    return y - step;
}

PlNote pl_note(EidosUiCtx *c, const PlLine *l, float left, float x, const char *text, float foot, int thirds)
{
    PlNote n = { text, 0.0f, thirds };
    float h;

    if (text == NULL || text[0] == '\0') {
        return n;
    }
    for (n.thirds = thirds; n.thirds >= 3; n.thirds--) {
        for (h = NOTE_LEAST; note_end(c, l, left + NOTE_X, x, text, foot, h, n.thirds, PL_MEASURE, -1) + 12.0f > foot && h < 260.0f; h += NOTE_STEP) {
        }
        n.h = h;
        if (h <= NOTE_TALL) {
            break;
        }
    }
    n.thirds = n.thirds < 3 ? 3 : n.thirds;
    return n;
}

void pl_note_draw(EidosUiCtx *c, const PlSet *s, const PlLine *l, float left, float x, const PlNote *n, float foot)
{
    const float at[4] = { l->mid, x, n->h, foot };
    float least, most;
    FxPart part;

    if (n->h <= 0.0f) {
        return;
    }
    pl_slab(c, s, l, x, foot - n->h, foot, 0, 0);
    pl_off_ends(l, foot - n->h, foot, &least, &most);
    if (pl_part(c, &part, "note", l->leans * 2 + s->light, fx_key(fx_key_text(fx_key(0, at, sizeof at), n->text), &n->thirds, sizeof n->thirds), left, foot - n->h, x + most,
                foot)) {
        (void)note_end(c, l, left + NOTE_X, x, n->text, foot, n->h, n->thirds, s->ink, pl_row_shadow(s, 0));
        fx_part_end(c, &part);
    }
}

/* ---- the item at the left ---- */

/* The box of a picture's own pixels. */
void pl_own_box(const UiImage *im, int *l, int *r, int *low)
{
    int x, y;

    *l = im->w;
    *r = *low = 0;
    for (y = 0; y < im->h; y++) {
        for (x = 0; x < im->w; x++) {
            if (im->rgba[(y * im->w + x) * 4 + 3] != 0) {
                *l = x < *l ? x : *l;
                *r = x > *r ? x : *r;
                *low = y;
            }
        }
    }
}

static void stand(EidosUiCtx *c, const UiImage *im, float x, float y)
{
    const float d = fx_dot(c, ITEM_THIRDS);
    int l, r, low;
    float w;

    if (im == NULL || im->rgba == NULL) {
        return;
    }
    pl_own_box(im, &l, &r, &low);
    w = (float)(r - l) * d;
    pl_lean(c, x - w * 0.42f, x + w * 0.5f + 25.5f, y - 2.25f, x - w * 0.42f - 4.5f, x + w * 0.5f + 12.0f, y + 5.25f, 0x000000u, 77);
    fx_image(c, x - (float)(l + r + 1) * d / 2.0f, y - (float)(low + 1) * d, im, ITEM_THIRDS, 255, 0, 0);
}

static void words_of(EidosUiCtx *c, const PlLine *l, const UiPageItem *q, float left, float x)
{
    const s32 shadow = (s32)PL_SHADOW;
    const float at = left + 15.0f, room = x + pl_off(l, 43.5f) - 9.0f - at;
    float y = 68.25f;
    char t[96], power[16], accuracy[16];

    pl_text(c, at, 43.5f, q->name, PL_PAPER, shadow, pl_text_fit(c, q->name, room, 6));
    if (q->count != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%s %d", ui_tr("In Bag"), q->count);
        pl_text(c, at, y, t, PL_PAPER, shadow, 4);
        y += 18.75f;
    }
    if (q->move.there) {
        const char *gap = "   ";
        int i;

        pl_move_marks(c, left + 12.0f, y, &q->move);
        y += 18.0f;
        for (i = 0; i < 2; i++, gap = " ") {            /* closer together where it is narrow */
            snprintf(t, sizeof t, "%s %s%s%s %s%s%s %d", ui_tr("Power"), pl_move_figure(q->move.power, power), gap, ui_tr("Accuracy"),
                     pl_move_figure(q->move.accuracy, accuracy), gap, ui_tr("PP"), q->move.maxpp);
            if (at + fx_text_w(c, t, UI_FONT_LARGE, 3) < x + pl_off(l, y) - 9.0f) {
                break;
            }
        }
        pl_text(c, at, y, t, PL_PAPER, shadow, pl_text_fit(c, t, x + pl_off(l, y) - 9.0f - at, 3));
    }
}

void pl_goods(EidosUiCtx *c, const UiPageIn *in, const PlLine *l, float x, u32 rgb, const UiPageItem *q, float floor_y)
{
    const float left = (float)in->safe_l, foot = (float)(in->h - pl_foot_h(in));
    const float at = l->leans ? (left + x + 23.0f) / 2.0f : left + 142.5f;
    const float v[5] = { l->mid, x, floor_y, left, (float)in->h };
    const int n[2] = { q->id, q->count };
    const PlType t = pl_field_type(rgb);
    float least, most;
    FxPart part;

    pl_off_ends(l, PL_TOP, foot, &least, &most);
    pl_field(c, in, &t, floor_y, x + most);
    if (q->id == 0) {
        return;
    }
    if (fx_part_begin(c, &part, "goods", pl_move_key(fx_key_text(fx_key(fx_key(0, v, sizeof v), n, sizeof n), q->name), &q->move), 0, 0, (int)(x + most) + 4, in->h)) {
        stand(c, q->icon, at, floor_y + 7.5f);
        words_of(c, l, q, left, x);
        fx_part_end(c, &part);
    }
}

/* ---- a list's pieces ---- */

void pl_goods_icon(EidosUiCtx *c, const UiImage *im, float x, float y, int thirds)
{
    if (im != NULL) {
        const float d = fx_dot(c, thirds) / 2.0f;

        fx_image(c, x - (float)im->w * d, y - (float)im->h * d, im, thirds, 255, 0, 0);
    }
}

/* The sign of a registered item. */
void pl_y_mark(EidosUiCtx *c, const PlSet *s, float x, float y, int chosen, UiSpot *spot)
{
    const float w = fx_text_w(c, "Y", UI_FONT_LARGE, 4);

    pl_box(c, x - 8.25f, y - 8.25f, x + 8.25f, y + 8.25f, pl_row_ink(s, chosen), 255);
    pl_text(c, x - w / 2.0f, y, "Y", chosen ? s->on_top : s->row_top, -1, 4);
    if (spot != NULL) {
        *spot = (UiSpot){ { (int)x - 12, (int)y - 12, 24, 24 }, 0.0f, 0.0f, 0 };
    }
}

/* The row its floor is on: over the words.  In one pocket their piece only grows, so that the item does not hop. */
float pl_goods_floor(const UiPageIn *in, int pocket, PlNote *n, int speaks, float most)
{
    static float high;
    static int of = -1;
    static u32 age;
    const float foot = (float)(in->h - pl_foot_h(in));

    if (of != pocket || in->age < age) {
        high = 0.0f;
        of = pocket;
    }
    age = in->age;
    if (!speaks) {
        high = fmaxf(high, n->h);
    }
    n->h = n->h > 0.0f || !speaks ? fmaxf(high, n->h) : 0.0f;
    return fminf(most + foot - 340.0f, foot - n->h - 7.5f);
}

void pl_bag_tabs(EidosUiCtx *c, const PlSet *s, const PlLine *l, UiBagPage *m)
{
    const float head = pl_page_head(c, &m->in, UI_ENTRY_BAG, m->top.title);
    float right = (float)(m->in.w - m->in.safe_r) - 6.0f;
    const char *word[UI_BAG_POCKETS];
    UiSpot spot[UI_BAG_POCKETS];
    char t[32];
    int i;

    if (m->price != UI_NO_VALUE) {
        snprintf(t, sizeof t, "%s $%d", ui_tr("Money"), m->money);
        pl_text_right(c, right - 3.0f, 11.625f, t, s->ink, pl_row_shadow(s, 0), 4);
        right -= fx_text_w(c, t, UI_FONT_LARGE, 4) + 16.5f;
    }
    for (i = 0; i < m->n_pocket; i++) {
        word[i] = m->pockets[i].name;
    }
    pl_bar_words(c, s, l->leans, fmaxf((float)m->in.safe_l + 99.0f, head + 9.0f), right, word, m->n_pocket, m->pocket, pl_entry_rgb(UI_ENTRY_OPTIONS), spot);
    for (i = 0; i < m->n_pocket; i++) {
        m->pockets[i].spot = spot[i];
    }
}

/* ---- prices ---- */

#define RED_SHARD 72            /* Red, Blue, Yellow and Green Shard      */

void pl_price(const UiShopPage *m, int v, char *t, size_t n)
{
    if (m->pay == UI_PAY_MONEY) {
        snprintf(t, n, "$%d", v);
    } else if (m->pay == UI_PAY_POINTS) {
        snprintf(t, n, ui_trf("%u BP"), (unsigned)v);
    } else if (m->with.id >= RED_SHARD && m->with.id <= RED_SHARD + 3) {
        snprintf(t, n, ui_trf("%d Shards"), v);
    } else {
        snprintf(t, n, "x%d", v);
    }
}

const char *pl_price_left(const UiShopPage *m, int v, char *value, size_t n)
{
    if (m->pay == UI_PAY_ITEM) {
        snprintf(value, n, "%d", v);
        return ui_tr("Shards after");
    }
    pl_price(m, v, value, n);
    return m->pay == UI_PAY_MONEY ? ui_tr("Money after") : ui_tr("BP after");
}

/* The top bar: the shop's name, and what the player has at the right. */
void pl_shop_bar(EidosUiCtx *c, const PlSet *s, const UiShopPage *m)
{
    char t[80], v[32];

    pl_top_bar(c, s, &m->in);
    (void)pl_page_head(c, &m->in, UI_ENTRY_BAG, m->top.title);
    pl_price(m, m->purse, v, sizeof v);
    if (m->pay == UI_PAY_MONEY) {
        snprintf(t, sizeof t, "%s %s", ui_tr("Money"), v);
    } else if (m->pay == UI_PAY_POINTS) {
        snprintf(t, sizeof t, "%s", v);
    } else {
        snprintf(t, sizeof t, "%s  %d", m->with.name, m->purse);
    }
    pl_bar_thing(c, s, &m->in, t, m->pay == UI_PAY_ITEM ? m->with.icon : NULL);
}

const char *pl_shop_words(const UiShopPage *m)
{
    if (m->said[0] != '\0') {
        return m->said;
    }
    return m->shown.id != 0 ? m->shown.text : m->step == UI_SHOP_LIST ? ui_tr("Leave the shop.") : "";
}

void pl_say(EidosUiCtx *c, const PlSet *s, const PlLine *l, float left, float x, const char *text, float foot)
{
    const PlNote note = pl_note(c, l, left, x, text, foot, 4);

    pl_note_draw(c, s, l, left, x, &note, foot);
}
