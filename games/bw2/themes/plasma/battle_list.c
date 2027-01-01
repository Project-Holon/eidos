/*
 * games/bw2/themes/plasma/battle_list.c -- what can be chosen in a battle:
 * rows at the right end that end over the key hints, the chosen one taller;
 * over them what they belong to: a pocket's tab, an item, one of the party,
 * a rotation battle's two that wait, the one button for a gimmick.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "../achroma/achroma.h"
#include "battle_parts.h"
#include "padglyph.h"
#include "ui_lang.h"

#define GREEN 0x58B820u
#define CARD_STEP 44.9f

static const u32 k_command[4] = { 0xE0261Eu, 0xF0B400u, GREEN, 0x1C90F0u };
static const u32 k_pocket[5] = { 0xE8408Cu, 0xF07810u, 0x28B050u, 0x1C90F0u, 0xF0B400u };
static const u32 k_tab[4] = { 0xD02878u, 0xC85808u, 0x1C8C3Cu, 0x1070C8u };

static PlChoice g_choice;
static int g_pocket;            /* the one that is open: POCKETS' cursor told it */

/* ---- where the rows are ---- */

typedef struct Sizes {
    float x, out, rest, big, gap;
} Sizes;

static Sizes sizes_of(const UiBattle *m)
{
    const int many = m->form != UI_BTL_SINGLE;

    switch (m->state) {
    case UI_BTL_COMMAND:
        return many ? (Sizes){ 166.0f, 0.0f, 26.0f, 32.0f, 3.0f } : (Sizes){ 166.0f, 0.0f, 30.0f, 42.0f, 5.0f };
    case UI_BTL_MOVES:
        return many ? (Sizes){ 166.0f, 0.0f, 26.0f, 32.0f, 3.0f } : (Sizes){ 166.0f, 0.0f, 32.0f, 42.0f, 5.0f };
    case UI_BTL_TARGET:
        return (Sizes){ 166.0f, 14.0f, 33.0f, 42.0f, 4.0f };
    case UI_BTL_CHOICE:
        return (Sizes){ 122.0f, 16.0f, 34.0f, 42.0f, 5.0f };
    case UI_BTL_ITEMS:
        return (Sizes){ 176.0f, 0.0f, 30.0f, 38.0f, 5.0f };
    case UI_BTL_ITEM:
    case UI_BTL_PARTY_MENU:
        return (Sizes){ 156.0f, 0.0f, 30.0f, 38.0f, 5.0f };
    case UI_BTL_SUMMARY:
    case UI_BTL_MON_MOVES:
    case UI_BTL_FORGET:
        return (Sizes){ 166.0f, 0.0f, 30.0f, 38.0f, 4.0f };
    default:
        return (Sizes){ 166.0f, 0.0f, 30.0f, 38.0f, 5.0f };
    }
}

static const UiBattleRow *row_at(const UiBattle *m, const BtlList *l, int i)
{
    return i == l->last ? &m->last : &m->row[i];
}

/* The wide letters of a command, or 0: it is written in the game's. */
static int wide(const UiBattle *m, const UiBattleRow *r)
{
    return m->state == UI_BTL_COMMAND && ac_word_known(r->words);
}

/* How far before the right end a row has to begin for its words, `most` at most. */
static float need(const Btl *b, const UiBattleRow *r, float most)
{
    const float count = r->right != NULL && r->right[0] != '\0' ? fx_text_w(b->c, r->right, UI_FONT_LARGE, 4) + 8.0f : 0.0f;
    float w;

    if (wide(b->m, r)) {
        return ac_word_w(b->c, r->words, 0, 4) + 40.0f;
    }
    if (r->words == NULL) {
        return 0.0f;
    }
    w = fx_text_w(b->c, r->words, UI_FONT_LARGE, 4) + count + (r->icon != NULL ? 56.0f : 36.0f);
    return fminf(w, most);
}

void pb_list_place(const Btl *b, BtlList *l)
{
    const UiBattle *m = b->m;
    const Sizes z = sizes_of(m);
    static int state = -1;
    float all;
    int i;

    memset(l, 0, sizeof *l);
    l->last = -1;
    l->top = b->low;
    if (m->state == UI_BTL_SAY || m->state == UI_BTL_PARTY) {
        l->x = m->state == UI_BTL_PARTY ? 178.0f : 0.0f;
        state = m->state;
        return;
    }
    for (i = 0; i < m->n_row && i < UI_BATTLE_ROWS; i++) {
        if (!m->row[i].empty) {
            l->n = i + 1;
        }
    }
    if (m->state == UI_BTL_POCKETS) {
        l->n = m->n_row;
        if (m->last_there) {
            l->last = l->n++;
        }
        if (m->cur >= 0 && m->cur < 4) {
            g_pocket = m->cur;
        }
    }
    if (l->n == 0) {
        l->x = m->state == UI_BTL_TARGET && m->can_back ? 120.0f : m->state == UI_BTL_TARGET ? 0.0f : z.x;
        state = m->state;
        return;
    }
    l->x = z.x;
    l->out = z.out;
    for (i = 0; i < l->n; i++) {
        l->x = fmaxf(l->x, need(b, row_at(m, l, i), m->state == UI_BTL_CHOICE ? 270.0f : 250.0f));
    }
    if (m->state == UI_BTL_CHOICE) {    /* (long answers: the chosen one comes out only up to the plate of the words) */
        l->out = fminf(l->out, fmaxf(4.0f, b->w - (float)m->in.safe_r - 362.0f - l->x));
    }
    if (m->in.age == 0u || state != m->state) {
        g_choice.from = -1;
        g_choice.cur = m->cur >= 0 && m->cur < l->n ? m->cur : 0;
    } else if (m->cur >= 0) {   /* (-1: the cursor is on the button over them, they stay as they are) */
        pl_choice(&g_choice, &m->in, m->cur, m->cur_age);
    }
    state = m->state;
    all = (float)(l->n - 1) * (z.rest + z.gap) + z.big;
    if (m->cur_age >= 3u) {
        g_choice.from = -1;
    }
    pl_rows(&g_choice, m->cur_age, l->n, z.rest, z.big, z.gap, b->low - all, b->low, l->y, l->h);
    l->top = b->low - all;
}

float pb_list_edge(const Btl *b, const BtlList *l)
{
    return b->w - (float)b->m->in.safe_r - l->x - l->out - 12.0f;
}

/* ---- a row ---- */

typedef struct Row {
    const UiBattleRow *r;
    float x, y, h;
    int state, wide, attack, move, size;        /* size: the largest its words may have, in thirds */
    u32 rgb, word;              /* its line, a command's letters               */
} Row;

static void draw_row(const Btl *b, const Row *w)
{
    const UiBattleRow *r = w->r;
    const float end = b->w - (float)b->m->in.safe_r, mid = w->y + w->h / 2.0f;
    const int on = w->state == BTL_CHOSEN || w->state == BTL_PRESSED, light = b->s->light;
    BtlPlate q = { .x = w->x, .y = w->y, .w = b->w + 20.0f - w->x, .h = w->h, .ends = BTL_LEFT, .state = w->state, .rgb = w->rgb };
    float x = w->x + (r->icon != NULL ? 46.0f : 26.0f), room;

    if (w->move) {
        const u32 a = pb_type_rgb(r->type);
        const int hit = w->state == BTL_PRESSED;

        q.state = BTL_CHOSEN;
        q.rgb = on ? 0xFFFFFFu : pl_mix(a, 0xFFFFFFu, 0.35f);
        q.own = 1;
        q.left = hit ? pl_mix(a, 0xFFFFFFu, 0.5f) : on ? pl_mix(a, 0xFFFFFFu, 0.10f) : pl_mix(a, PL_INK, r->off ? 0.55f : 0.16f);
        q.right = hit ? pl_mix(a, 0xFFFFFFu, 0.4f) : on ? pl_mix(a, PL_INK, 0.06f) : pl_mix(a, PL_INK, r->off ? 0.62f : 0.30f);
        pb_plate(b->c, b->s, b->leans, &q);
        room = end - 7.0f - fx_text_w(b->c, r->right, UI_FONT_LARGE, 3) - 6.0f - w->x - 22.0f;
        {
            const int size = pl_text_fit(b->c, r->words, room, 4);

            pl_text_lined(b->c, w->x + 22.0f, mid - 7.5f * fx_dot(b->c, size), r->words, r->off ? 0xB4BCC8u : 0xFFFFFFu, size);
        }
        pl_text_lined(b->c, end - 7.0f - fx_text_w(b->c, r->right, UI_FONT_LARGE, 3), mid - 7.5f, r->right, r->off ? 0xB4BCC8u : 0xFFFFFFu, 3);
        return;
    }
    pb_plate(b->c, b->s, b->leans, &q);
    if (w->wide) {
        const int hit = w->state == BTL_PRESSED, paper = w->state == BTL_OFF ? light : on != light || hit;
        const u32 full = w->state == BTL_OFF ? pb_ink(b->s, BTL_OFF) : hit ? 0xFFFFFFu : paper ? w->word : PL_PAPER;
        const u32 half = paper || w->state == BTL_OFF ? pl_mix(full, hit ? w->rgb : w->state == BTL_OFF ? PL_INK : PL_PAPER, light ? 0.18f : 0.35f) : 0xB0B8C4u;
        const char *const word = w->attack && strcmp(r->words, "FIGHT") == 0 ? "FIGHT!" : r->words;
        const float at = (w->x + 18.0f + end) / 2.0f - ac_word_w(b->c, word, w->attack, 4) / 2.0f;

        if (!paper) {
            ac_word(b->c, at + 1.33f, mid + 1.33f, word, PL_SHADOW, PL_SHADOW, w->attack, 4);
        }
        ac_word(b->c, at, mid, word, full, half, w->attack, 4);
        return;
    }
    if (r->icon != NULL) {
        fx_image(b->c, w->x + 18.0f, floorf(mid - (float)r->icon->h / 2.0f), r->icon, 3, w->state == BTL_OFF ? 128 : 255, 0, 0);
    }
    room = end - 8.0f - x;
    if (r->right != NULL && r->right[0] != '\0') {
        const float rw = fx_text_w(b->c, r->right, UI_FONT_LARGE, 4);

        pb_text(b->c, b->s, w->state, end - 8.0f - rw, mid, r->right, 4);
        room -= rw + 6.0f;
    }
    if (r->words != NULL) {
        pb_text(b->c, b->s, w->state, x, mid, r->words, pl_text_fit(b->c, r->words, room, w->size != 0 ? w->size : 4));
    }
}

/* Its place for a press, to the window's end; half of the gap belongs to it. */
static UiSpot spot_of(const Btl *b, float x, float y, float h)
{
    const float k = b->leans ? h * 0.30f : 0.0f;

    return (UiSpot){ { (int)(x + k), (int)(y - 1.5f), (int)(b->w - x - k), (int)(h + 3.0f) }, b->leans ? 0.30f : 0.0f, 0.0f, 0 };
}

static void put_row(const Btl *b, int i, const Row *w)
{
    const UiBattleRow *r = w->r;
    const u32 v[9] = { w->rgb, (u32)w->state, (u32)w->wide, (u32)w->move, w->word, (u32)r->off, (u32)r->type, (u32)b->s->light, (u32)w->size };
    const void *const icon = r->icon;
    u32 key = pl_row_key(r->words != NULL ? r->words : "", w->x, w->y, w->h, b->w, 0, 0, 0);
    FxPart part;

    key = fx_key(fx_key(fx_key_text(key, r->right != NULL ? r->right : ""), v, sizeof v), &icon, sizeof icon);
    if (pl_part(b->c, &part, "battle row", i, key, w->x - 2.0f, w->y - 2.0f, b->w, w->y + w->h + 4.0f)) {
        draw_row(b, w);
        fx_part_end(b->c, &part);
    }
}

static void rows(const Btl *b, const BtlList *l)
{
    static const u32 word[2][4] = { { 0xD01C16u, 0xA87400u, 0x38840Cu, 0x0A6CC8u }, { 0xD01C16u, 0x7A5000u, 0x38840Cu, 0x0A6CC8u } };
    UiBattle *m = b->m;
    const int plain_bag = m->state == UI_BTL_POCKETS;
    int i, size = 0;

    for (i = 0; i < l->n && m->state == UI_BTL_CHOICE; i++) {       /* the answers have one size, the longest one's */
        const int fits = pl_text_fit(b->c, m->row[i].words, l->x - 34.0f, 4);

        size = size == 0 || fits < size ? fits : size;
    }
    for (i = 0; i < l->n; i++) {
        UiBattleRow *r = i == l->last ? &m->last : &m->row[i];
        const int on = i == m->cur, hit = on && m->press_age < 4u;
        Row w = { 0 };

        if (r->empty && i != l->last) {
            continue;
        }
        w.r = r;
        w.y = l->y[i];
        w.h = l->h[i];
        w.x = b->w - (float)m->in.safe_r - l->x - l->out * (m->cur < 0 ? 0.0f : pl_share(&g_choice, i, m->cur_age));
        w.state = r->off && !on ? BTL_OFF : hit ? BTL_PRESSED : on ? BTL_CHOSEN : plain_bag ? BTL_COLOUR : BTL_REST;
        w.wide = wide(m, r);
        w.attack = w.wide && i == 0 && ac_attack_known(r->words);
        w.size = size;
        w.move = m->state != UI_BTL_COMMAND && m->state != UI_BTL_TARGET && (r->type >= 0 || m->state == UI_BTL_MOVES);
        w.word = r->rgb != 0u ? pl_mix(r->rgb, 0u, 0.3f) : word[b->s->light ? 1 : 0][i & 3];
        w.rgb = r->rgb != 0u ? r->rgb : m->state == UI_BTL_COMMAND ? k_command[i & 3] : plain_bag ? k_pocket[i < 5 ? i : 4] : m->state == UI_BTL_ITEMS || m->state == UI_BTL_ITEM
            ? k_pocket[g_pocket] : m->state == UI_BTL_CHOICE && i > 0 ? k_command[0] : m->state == UI_BTL_TARGET ? BTL_FOE : GREEN;
        if (r->empty) {         /* no item was used yet */
            static const UiBattleRow none = { .words = "", .right = "" };

            w.r = &none;
            w.state = on ? BTL_CHOSEN : BTL_OFF;
        }
        put_row(b, i, &w);
        r->spot = spot_of(b, w.x, w.y, w.h);
    }
}

/* ---- what stands over the rows ---- */

static u32 dark_word(const Btl *b, u32 rgb)
{
    return b->s->light ? pl_mix(rgb, PL_INK, 0.42f) : 0xFFFFFFu;
}

/* The list's name on a small tab, its line on to the end of the rows. */
static void tab(const Btl *b, float x, float y, const char *t, u32 rgb)
{
    EidosUiCtx *c = b->c;
    const float end = b->w, w = fmaxf(62.0f, fx_text_w(c, t, UI_FONT_LARGE, 3) + 20.0f);
    const s32 shadow = b->s->light ? -1 : (s32)PL_SHADOW;

    if (b->leans) {
        int i;

        for (i = 0; i < (b->s->light ? 3 : 2); i++) {
            const float d = i == 0 ? -1.4f : i == 1 ? 0.0f : 1.3f;

            pl_lean(c, x + 4.2f + d * 0.75f, x + w + 8.0f - d * 1.35f, y + d, x + d * 1.35f, x + w + 3.8f - d * 0.75f, y + 14.0f - d,
                    i == 0 ? PL_INK : i == 1 ? rgb : 0xF8F8F2u, 255);
        }
    } else {
        const FxPoint line[5] = { { x - 1.4f, y - 1.4f }, { x + w + 0.6f, y - 1.4f }, { x + w + 9.6f, y + 7.0f }, { x + w + 3.6f, y + 15.4f }, { x - 1.4f, y + 15.4f } };
        const FxPoint face[5] = { { x, y }, { x + w, y }, { x + w + 7.8f, y + 7.0f }, { x + w + 2.6f, y + 14.0f }, { x, y + 14.0f } };
        const FxPoint in[5] = { { x + 1.4f, y + 1.3f }, { x + w - 0.8f, y + 1.3f }, { x + w + 6.0f, y + 7.0f }, { x + w + 1.8f, y + 12.7f }, { x + 1.4f, y + 12.7f } };

        pl_fill(c, line, 5, PL_INK, 255);
        pl_fill(c, face, 5, rgb, 255);
        if (b->s->light) {
            pl_fill(c, in, 5, 0xF8F8F2u, 255);
        }
    }
    pl_text(c, x + (b->leans ? 11.0f : 8.0f), y + 7.1f, t, dark_word(b, rgb), shadow, 3);
    pl_box(c, x + w + 2.6f, y + 10.6f, end, y + 15.4f, PL_INK, 255);
    pl_box(c, x + w + 2.0f, y + 12.0f, end, y + 14.0f, rgb, 255);
}

/* Two signs at the right end for what lies before and after, and words between them; their middle on row y. */
static void turn_signs(const Btl *b, float y, const char *t, int lit)
{
    UiBattle *m = b->m;
    const float end = b->w - (float)m->in.safe_r - 8.0f, w = t[0] != '\0' ? fx_text_w(b->c, t, UI_FONT_LARGE, 3) + 10.0f : 14.0f;
    const u32 rgb = PL_PAPER;

    pb_sign(b, end, y, 1.0f, lit == 1 ? b->s->accent : rgb);
    pb_sign(b, end - 22.0f - w, y, -1.0f, lit == 0 ? b->s->accent : rgb);
    if (t[0] != '\0') {
        pl_text_lined(b->c, end - 11.0f - w + 5.0f, y - 7.5f, t, PL_PAPER, 3);
    }
    m->next = (UiSpot){ { (int)(end - 16.0f), (int)(y - 12.0f), (int)(b->w - end + 16.0f), 24 }, 0.0f, 0.0f, 0 };
    m->prev = (UiSpot){ { (int)(end - 29.0f - w), (int)(y - 12.0f), 24, 24 }, 0.0f, 0.0f, 0 };
}

static void the_bag(const Btl *b, const BtlList *l, float right)
{
    UiBattle *m = b->m;
    const int open = g_pocket;
    float y = l->top;
    char t[24];

    if (m->state == UI_BTL_POCKETS) {
        tab(b, right - l->x + 8.0f, y - 22.0f, m->title, b->s->light ? 0x7A5000u : 0xC08400u);
        return;
    }
    if (m->state == UI_BTL_ITEM) {
        const UiBattleRow item = { .words = m->info.name, .right = "", .type = UI_NO_VALUE, .icon = m->info.icon };
        char count[12] = "";
        Row w = { 0 };

        y -= 37.0f;
        w.r = &item;
        if (m->info.count > 0) {
            snprintf(count, sizeof count, "x%d", m->info.count);
        }
        w.x = right - fmaxf(176.0f, need(b, &item, 250.0f) + (count[0] != '\0' ? 30.0f : 0.0f));
        {
            UiBattleRow counted = item;

            counted.right = count;
            w.r = &counted;
            w.y = y;
            w.h = 32.0f;
            w.state = BTL_COLOUR;
            w.rgb = k_pocket[open];
            put_row(b, UI_BATTLE_ROWS + 1, &w);
        }
        tab(b, w.x + 6.0f, y - 22.0f, m->title, k_tab[open]);
        return;
    }
    tab(b, right - l->x + 6.0f, y - 22.0f, m->title, k_tab[open]);
    if (m->pages > 1) {
        snprintf(t, sizeof t, "%d/%d", m->page + 1, m->pages);
        turn_signs(b, y - 23.0f, t, -1);
    }
}

/* One of the party, its figures on a panel, over what can be done with it. */
static void one_mon(const Btl *b, const BtlList *l, float right)
{
    UiBattle *m = b->m;
    const u32 ink = b->s->light ? PL_INK : PL_PAPER;
    const s32 shadow = b->s->light ? -1 : 0x14162C;
    const int held = m->state == UI_BTL_SUMMARY && m->held != NULL && m->held[0] != '\0';
    float y = l->top - 6.0f;
    int i;

    if (m->state == UI_BTL_SUMMARY) {
        const float h = held ? 122.0f : 98.0f, x = right - 164.0f, w = 156.0f;

        y -= h;
        pb_panel(b->c, b->s, b->leans, x, y, w, h);
        for (i = 0; i < 5 + held; i++) {
            const float mid = y + 14.0f + 17.6f * (float)i + (i == 5 ? 5.0f : 0.0f), at = x + 17.0f + (b->leans ? 11.0f - 5.3f * (float)i : 0.0f);
            char v[16];

            if (i == 5) {
                pl_box(b->c, at, mid - 11.0f, x + w - 12.0f, mid - 10.2f, b->s->light ? 0xB4AEA2u : 0x6A74A8u, 255);
                pl_text(b->c, at, mid, m->held, ink, shadow, pl_text_fit(b->c, m->held, x + w - 12.0f - at, 4));
                break;
            }
            snprintf(v, sizeof v, "%d", m->figure[i]);
            pl_text(b->c, at, mid, m->figure_name[i], ink, shadow,
                    pl_text_fit(b->c, m->figure_name[i], x + w - 20.0f - fx_text_w(b->c, v, UI_FONT_LARGE, 4) - at, 4));
            pl_text_right(b->c, x + w - 12.0f, mid, v, ink, shadow, 4);
        }
        y -= 6.0f;
    }
    if (m->chosen >= 0 && m->chosen < 6 && m->mon[m->chosen].species != 0) {
        y -= BTL_CARD_H;
        pb_card(b, &m->mon[m->chosen], right - 164.0f, y, 1, m->mon_mark[m->chosen], NULL);
    }
    if (m->turns) {
        turn_signs(b, y - 13.0f, "", m->turn_cur);
    }
}

static void cap(const Btl *b, float end, float y, const char *ds, int light)
{
    const char *const label = ui_key_label(ds);

    if (b->m->in.device != UI_DEV_KEYS && b->m->in.device != UI_DEV_PAD) {
        return;
    }
    if (label[0] == UI_PAD_TOKEN) {
        (void)pl_pad_cap(b->c, end, y, label[1] - 'A', light);
    } else {
        (void)pl_key_cap(b->c, end, y, label);
    }
}

/* The two that wait: whose moves the list has comes from one of them. */
static float waiting(const Btl *b, const BtlList *l, float right)
{
    UiBattle *m = b->m;
    const float y = l->top - 28.0f;
    int i;

    for (i = 0; i < m->n_mine; i++) {
        UiBattleMon *w = &m->mine[i];
        const int second = w->turn == 1, on = w->hover || (w->turn != 0 && w->turn == m->moves_from);
        const BtlPlate q = {
            .x = second ? right - 74.0f : right - 166.0f, .y = y, .w = second ? b->w + 20.0f - right + 74.0f : 84.0f, .h = 25.0f,
            .ends = second ? BTL_LEFT : BTL_LEFT | BTL_RIGHT, .state = on ? BTL_CHOSEN : BTL_REST, .rgb = b->s->accent,
        };

        if (w->turn == 0) {
            continue;
        }
        pb_plate(b->c, b->s, b->leans, &q);
        if (w->icon != NULL) {
            fx_image(b->c, q.x + (second ? 16.0f : 36.0f), y - 6.0f, w->icon, 3, 255, 0, 0);
        }
        cap(b, second ? right - 9.0f : q.x + 32.0f, y + 12.5f, second ? "R" : "L", on != b->s->light);
        w->spot = (UiSpot){ { (int)q.x, (int)y - 1, second ? (int)(b->w - q.x) : 84, 27 }, 0.0f, 0.0f, 0 };
    }
    return y;
}

static void gimmick(const Btl *b, float top, float right)
{
    UiBattleGimmick *g = &b->m->gimmick;
    const float y = top - 36.0f, h = 31.0f, all = fx_text_w(b->c, g->name, UI_FONT_LARGE, 4), x = right - (g->hover ? 170.0f : 154.0f);
    const int state = g->hover && !g->on ? BTL_CHOSEN : BTL_COLOUR;
    const BtlPlate q = {
        .x = x, .y = y, .w = b->w + 20.0f - x, .h = h, .ends = BTL_LEFT, .state = state, .rgb = g->on ? 0xFFFFFFu : g->accent, .own = g->on,
        .left = pl_mix(g->accent, PL_INK, 0.42f), .right = pl_mix(g->accent, PL_INK, 0.55f),
    };

    pb_plate(b->c, b->s, b->leans, &q);
    if (g->icon != NULL) {
        fx_image(b->c, x + 16.0f, y + h / 2.0f - (float)g->icon->h * fx_dot(b->c, 2) / 2.0f, g->icon, 2, 255, 0, 0);
    }
    pb_text(b->c, b->s, g->on ? BTL_PRESSED : state, x + 42.0f, y + h / 2.0f, g->name, all > 92.0f ? 3 : 4);
    cap(b, right - 6.0f, y + h / 2.0f, "R", !g->on && (state == BTL_CHOSEN) != b->s->light);
    g->spot = spot_of(b, x, y, h);
}

static void back_plate(const Btl *b, float right)
{
    UiBattle *m = b->m;
    const UiBattleRow back = { .words = ui_tr("BACK"), .right = "", .type = UI_NO_VALUE };
    Row w = { 0 };

    w.r = &back;
    w.x = right - fmaxf(120.0f, need(b, &back, 200.0f));
    w.h = 30.0f;
    w.y = b->low - w.h;
    w.state = m->back_hover ? BTL_CHOSEN : BTL_REST;
    w.rgb = GREEN;
    put_row(b, 0, &w);
    m->back = spot_of(b, w.x, w.y, w.h);
}

static void party(const Btl *b, float right)
{
    UiBattle *m = b->m;
    const float first = b->low - BTL_CARD_H - 5.0f * CARD_STEP;
    int i;

    for (i = 0; i < 6; i++) {
        pb_card(b, m->mon[i].species != 0 ? &m->mon[i] : NULL, right - 168.0f, first + CARD_STEP * (float)i, i == m->cur, m->mon_mark[i], &m->mon[i].spot);
    }
}

void pb_list_draw(const Btl *b, const BtlList *l)
{
    UiBattle *m = b->m;
    const float right = b->w - (float)m->in.safe_r;
    const int first = m->state_before == UI_BTL_SAY && m->state == UI_BTL_COMMAND;
    const u32 frames = first ? 7u : 4u;
    const float left = m->in.age < frames ? 1.0f - (float)(m->in.age + 1u) / (float)frames : 0.0f;
    const int dx = m->state == m->state_before ? 0 : (int)(left * left * (first ? 40.0f : 22.0f) + 0.5f);
    float top = l->top;
    EidosUiRect saved;

    if (m->state == UI_BTL_SAY) {
        return;
    }
    ui_push(b->c, dx, 0, &saved);
    if (m->state == UI_BTL_PARTY) {
        party(b, right);
    } else if (l->n == 0) {
        if (m->state == UI_BTL_TARGET && m->can_back) {
            back_plate(b, right);
        }
    } else {
        rows(b, l);
    }
    if (m->state == UI_BTL_POCKETS || m->state == UI_BTL_ITEMS || m->state == UI_BTL_ITEM) {
        the_bag(b, l, right);
    } else if (m->state == UI_BTL_PARTY_MENU || m->state == UI_BTL_SUMMARY || m->state == UI_BTL_MON_MOVES || m->state == UI_BTL_FORGET) {
        one_mon(b, l, right);
    } else if (m->state == UI_BTL_MOVES) {
        if (m->form == UI_BTL_ROTATION) {
            top = waiting(b, l, right);
        }
        if (m->gimmick.kind != 0) {
            gimmick(b, top, right);
        }
    }
    ui_pop(b->c, dx, 0, &saved);
}
