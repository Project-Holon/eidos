/*
 * games/bw2/themes/helix/party.c -- the party: a lane for every Pokemon,
 * and it stands in it; the chosen one's is wide.  What can be done with it
 * is a lane that opens beside it, and CONFIRM and CANCEL are the lane at
 * the end.
 */
#include <math.h>
#include <stdio.h>
#include <string.h>

#include "helix.h"

#include "ui_lang.h"

#define PLACES 6
#define FIRST 30.0f             /* the first lane's end is this far in, half way down */
#define FAR 105.0f              /* how far the outer lanes run on          */
#define SIGN_H 58.0f            /* a lane's foot with the name             */
#define FLOOR 64.0f             /* the feet, up from the page's foot       */
#define MENU_W 147.0f
#define BUTTONS_W 96.0f
#define MOVING 0x3088F0u

typedef struct Page {
    EidosUiCtx *c;
    const PlSet *s;
    UiPartyPage *m;
    PlLine line;
    float w, foot, sign;        /* the page's width and foot; the lanes' names begin here */
    float l[PLACES], r[PLACES]; /* the lanes, half way down                */
    float menu_l, menu_r;       /* the menu's lane                         */
    float buttons;              /* the last lane's left side, or the page's end */
    int open;                   /* the wide lane, or -1                    */
    int menu;                   /* rows in the menu's lane, 0: it is not there */
    u32 rgb;
} Page;

static const UiSpot k_nowhere;
static const PlType k_out = { 0x8A2038u, 0xA83450u, 0x4A0E1Eu };

static Page page_at(EidosUiCtx *c, UiPartyPage *m)
{
    const int open = m->cur >= 0 ? m->cur : m->stats != 0 || m->act.n > 0 ? m->detail : -1;
    Page p;
    float small, wide, x = FIRST + (float)m->in.safe_l, room;
    int i, last;

    p.c = c;
    p.open = open;
    p.s = pl_set(m->in.look);
    p.m = m;
    p.rgb = pl_entry_rgb(UI_ENTRY_POKEMON);
    p.w = (float)m->in.w;
    p.foot = (float)(m->in.h - pl_foot_h(&m->in));
    p.sign = p.foot - SIGN_H;
    p.line = pl_line(1, p.foot / 2.0f);
    p.menu = m->act.n > 0 ? m->act.n : m->stats != 0 ? UI_PARTY_STATS : 0;
    p.buttons = m->confirm.shown || m->cancel.shown ? p.w - BUTTONS_W - (float)m->in.safe_r : p.w + FAR;
    room = fminf(p.buttons, p.w - (float)m->in.safe_r) - x - (p.menu > 0 ? MENU_W : 0.0f);
    small = (p.menu > 0 ? 58.5f : p.buttons < p.w ? 63.0f : 73.5f) * fminf(1.0f, p.w / 640.0f);
    wide = open >= 0 ? room - small * (float)(PLACES - 1) : 0.0f;
    small = open >= 0 ? small : room / (float)PLACES;
    last = open == PLACES - 1;
    p.menu_l = p.menu_r = 0.0f;
    for (i = 0; i < PLACES; i++) {
        if (p.menu > 0 && last && i == open) {          /* there is no room at its right: the menu opens at its left */
            p.menu_l = x;
            x += MENU_W;
            p.menu_r = x;
        }
        p.l[i] = i == 0 ? -FAR : x;
        x += i == open ? wide : small;
        p.r[i] = i == PLACES - 1 ? p.buttons : x;
        if (p.menu > 0 && !last && i == open) {
            p.menu_l = x;
            x += MENU_W;
            p.menu_r = x;
        }
    }
    return p;
}

/* A kept part for a piece of a lane. */
static int lane_part(const Page *p, FxPart *part, const char *name, int i, u32 key, float l, float r, float y0, float y1)
{
    const float at[5] = { l, r, y0, y1, p->line.mid };
    const float x0 = l + pl_off(&p->line, y1), x1 = r + pl_off(&p->line, y0);

    return pl_part(p->c, part, name, i, fx_key(key, at, sizeof at), fmaxf(x0, 0.0f), y0, fminf(x1, p->w), y1);
}

/* ---- the lanes ---- */

static void draw_ground(const Page *p, float l, float r, const PlType *t, int wide)
{
    const float low = p->foot, w = r - l, z = p->foot - FLOOR - 52.5f;

    if (t == NULL) {
        pl_band(p->c, &p->line, l, r, PL_TOP, low, p->s->ground, 255);
        pl_band_dots(p->c, &p->line, l, r, PL_TOP, low, p->s->ground_dot, 255, 4.5f, 1.125f);
        return;
    }
    pl_band(p->c, &p->line, l, r, PL_TOP, low, t->field, 255);
    pl_band(p->c, &p->line, l, l + w * (wide ? 0.30f : 0.34f), PL_TOP, low, t->stripe, 255);
    if (wide) {
        pl_band(p->c, &p->line, l + w * 0.46f, l + w * 0.56f, PL_TOP, low, pl_mix(t->field, t->stripe, 0.5f), 255);
    }
    pl_band_dots(p->c, &p->line, l, r, PL_TOP, low, t->foot, 61, 7.5f, 1.65f);
    pl_band(p->c, &p->line, l, r, z, low, t->foot, 255);
    pl_band_dots(p->c, &p->line, l, r, z, low, t->field, 89, 6.0f, 1.05f);
    pl_band(p->c, &p->line, l, r, z - 1.5f, z, t->stripe, 255);
}

/* Where the Pokemon of a lane stands: the middle of its feet.  *crop: the lane is narrower than it is. */
static float stand_x(const Page *p, const UiPageMon *q, float l, float r, int wide, int *crop)
{
    const float feet = p->foot - FLOOR, room = feet - PL_TOP - 4.5f;
    const float from = fmaxf(l, -pl_off(&p->line, feet)), to = fminf(r, p->w - pl_off(&p->line, 247.5f));
    float h, w = pl_mon_width(p->c, q, room, &h);

    *crop = !wide || w > to - from - 6.0f;
    if (!*crop) {
        return (from + to) / 2.0f + pl_off(&p->line, feet - h * 0.4f);
    }
    return (fmaxf(l, -pl_off(&p->line, feet - 30.0f)) + to) / 2.0f + pl_off(&p->line, feet - h * 0.6f)
           + pl_mon_shift(p->c, q, room, to - from - 7.5f);
}

static void clip_lane(const Page *p, float l, float r)
{
    fx_clip_left(p->c, l + 1.95f + pl_off(&p->line, 0.0f), 0.0f, HE_LEAN, 0.0f);
    fx_clip_right(p->c, r - 1.95f + pl_off(&p->line, 0.0f), 0.0f, HE_LEAN, 0.0f);
}

/* ---- the names at the lanes' feet ---- */

static void centred(const Page *p, float mid, float y, const char *s, u32 ink, float room)
{
    const int thirds = fx_text_w(p->c, s, UI_FONT_LARGE, 3) <= room ? 3 : 2;

    const float x = mid + pl_off(&p->line, y) - fx_text_w(p->c, s, UI_FONT_LARGE, thirds) / 2.0f;

    pl_text(p->c, fmaxf(x, (float)p->m->in.safe_l + 3.0f), y, s, ink, pl_row_shadow(p->s, 0), thirds);
}

static void draw_small_sign(const Page *p, int i, float l, float r)
{
    const UiPartyPlace *q = &p->m->place[i];
    const float y = p->sign, inner = r - fmaxf(l, FIRST + (float)p->m->in.safe_l), room = inner - 6.0f;
    const float mid = (fmaxf(l, FIRST + (float)p->m->in.safe_l) + fminf(r, p->w - 0.5f * pl_off(&p->line, y))) / 2.0f + (i == 0 ? 4.5f : 0.0f);
    int off;
    const u32 note = pl_note_ink(p->s, q->note, 0, &off);
    const u32 ink = p->menu > 0 || (q->note != UI_NOTE_NONE && off) ? p->s->dim : p->s->ink;
    const char *gap = strchr(q->note_text != NULL ? q->note_text : "", ' ');

    centred(p, mid, y + 15.0f, q->mon.name, ink, room);
    if (q->mon.egg) {
        return;
    }
    pl_state_or_level(p->c, &q->mon, fmaxf(mid + pl_off(&p->line, y + 27.75f) - 11.25f, (float)p->m->in.safe_l + 3.0f), y + 27.75f, ink, pl_row_shadow(p->s, 0), 3);
    if (q->note == UI_NOTE_NONE) {
        pl_hp_bar(p->c, mid + pl_off(&p->line, y + 45.0f) - 22.5f, y + 43.5f, 45.0f, 3.75f, q->mon.hp, q->mon.maxhp);
    } else if (gap != NULL && fx_text_w(p->c, q->note_text, UI_FONT_LARGE, 3) > room - 4.5f) {
        char first[32];

        snprintf(first, sizeof first, "%.*s", (int)(gap - q->note_text), q->note_text);
        centred(p, mid, y + 41.25f, first, note, room);
        centred(p, mid, y + 51.75f, gap + 1, note, room);
    } else {
        centred(p, mid, y + 45.0f, q->note_text, note, room);
    }
}

/* The marks at the foot of the open lane: types, state. */
static void draw_marks(const Page *p, const UiPageMon *q, float x, float y)
{
    if (p->m->type1 != UI_NO_VALUE) {
        pl_type(p->c, x, y, p->m->type1);
        x += 34.5f;
    }
    if (p->m->type2 != UI_NO_VALUE) {
        pl_type(p->c, x, y, p->m->type2);
        x += 34.5f;
    }
    if (pl_has_state(q)) {
        pl_state(p->c, x + 4.5f, y + 3.75f, q, 1);
        x += 25.5f;
    }
    if (p->m->held_icon != NULL) {
        fx_image(p->c, x + 3.0f, y - 3.75f, p->m->held_icon, 2, 255, 0, 0);
    }
}

static float wide_words(const Page *p, int i, float off, int *narrow, float *right)
{
    /* the first lane's edge is outside of the page, on a tall one its words' place too */
    const float x = i == 0 ? fmaxf(FIRST + 33.0f + off, 22.5f) + (float)p->m->in.safe_l : p->l[i] + 13.5f + off;
    const float end = fminf(p->r[i], p->w - (float)p->m->in.safe_r + (i == PLACES - 1 && p->buttons > p->w ? 0.0f : FAR)) + off - 10.5f;

    *narrow = end - x < 142.0f;
    if (right != NULL) {
        *right = end;
    }
    return x;
}

static void draw_wide_sign(const Page *p, int i)
{
    const UiPartyPlace *q = &p->m->place[i];
    const UiPageMon *m = &q->mon;
    const PlSet *s = p->s;
    const float y = p->sign, off = pl_off(&p->line, y + 18.0f);
    float right;
    int narrow;
    const float x = wide_words(p, i, off, &narrow, &right);
    const s32 shadow = pl_row_shadow(s, 1);
    const int size = pl_text_fit(p->c, m->name, right - x - (narrow ? 12.0f : 44.0f), narrow ? 4 : 6);
    char t[24];
    int none;

    pl_text(p->c, x, y + 17.25f, m->name, s->on_ink, shadow, size);
    if (m->egg) {
        return;
    }
    pl_sex(p->c, x + fx_text_w(p->c, m->name, UI_FONT_LARGE, size) + 6.0f, y + 17.25f, m->gender, 3);
    if (!narrow) {
        snprintf(t, sizeof t, "%d", m->level);
        pl_text_right(p->c, right, y + 17.25f, t, s->on_ink, shadow, 4);
        pl_picture(p->c, "lv-mark", right - fx_text_w(p->c, t, UI_FONT_LARGE, 4) - 9.75f, y + 15.0f);
    }
    if (q->note != UI_NOTE_NONE) {
        pl_text(p->c, x - 5.25f, y + 42.0f, q->note_text, pl_note_ink(s, q->note, 1, &none), shadow, 6);
        return;
    }
    pl_hp_bar(p->c, x - 5.25f, y + 33.0f, right - x, 5.25f, m->hp, m->maxhp);
    snprintf(t, sizeof t, "%d/%d", m->hp, m->maxhp);
    pl_text_right(p->c, right - 10.5f, y + 48.0f, t, s->on_ink, shadow, 4);
    if (narrow) {
        pl_state_or_level(p->c, m, x - 10.5f, y + 48.75f, s->on_ink, shadow, 3);
    }
}

/* What only the chosen one's page tells: its types and what it holds.  Not in the lane's kept part, which is drawn ahead. */
static void draw_wide_marks(const Page *p, int i)
{
    const UiPartyPlace *q = &p->m->place[i];
    const float off = pl_off(&p->line, p->sign + 18.0f);
    int narrow;
    const float x = wide_words(p, i, off, &narrow, NULL);

    if (!q->mon.egg && q->note == UI_NOTE_NONE && !narrow) {
        draw_marks(p, &q->mon, x - 13.5f, p->sign + 42.0f);
    }
}

/* A lane's foot: what stands in it. */
static void draw_sign(const Page *p, int i, int out)
{
    const UiPartyPlace *q = &p->m->place[i];
    const PlSet *s = p->s;
    const int open = i == p->open;
    const float l = p->l[i], r = p->r[i], y = p->sign;

    pl_band(p->c, &p->line, l, r, y - 1.05f, p->foot, PL_INK, 255);
    pl_band(p->c, &p->line, l, r, y, y + 2.55f, !q->there ? s->dim : open ? p->rgb : out ? 0xE03058u : pl_mon_type(&q->mon)->field, 255);
    pl_band_shade(p->c, &p->line, l, r, y + 3.6f, p->foot, open ? s->on_top : s->row_top, open ? s->on_low : s->row_low);
    if (!open) {
        pl_band_dots(p->c, &p->line, l, r, y + 3.6f, p->foot, s->row_dot, 255, 3.0f, 0.75f);
    }
    if (q->there && open) {
        draw_wide_sign(p, i);
    } else if (q->there) {
        draw_small_sign(p, i, l, r);
    }
}

/* A lane with its foot and the seam at its left, kept; the open one's Pokemon moves in it. */
static void draw_lane(const Page *p, int i)
{
    const UiPartyPlace *q = &p->m->place[i];
    const UiPageMon *mon = &q->mon;
    const float feet = p->foot - FLOOR, room = feet - PL_TOP - 4.5f, l = p->l[i], r = p->r[i];
    const int open = i == p->open, out = q->there && !mon->egg && mon->hp == 0, says = p->m->said.text != NULL;
    const int by_menu = p->menu > 0 && (l == p->menu_r || l == p->menu_l);      /* the menu's lane draws that seam */
    const int lit = p->open >= 0 && (open || i == p->open + 1);
    int off = 0, crop = 0;
    float x = 0.0f;
    FxPart part;

    if (q->there) {
        (void)pl_note_ink(p->s, q->note, 0, &off);
        off = (q->note != UI_NOTE_NONE && off) || (p->menu > 0 && !open);
        x = stand_x(p, mon, l, r, open, &crop);
    }
    {
        const int v[5] = { open, off, says, by_menu, lit };

        if (lane_part(p, &part, "helix lane", i, fx_key(pl_place_key(q, p->menu > 0), v, sizeof v), l - 1.0f, r, PL_TOP, p->foot)) {
            draw_ground(p, l, r, !q->there ? NULL : out ? &k_out : pl_mon_type(mon), open && !crop);
            if (q->there) {
                clip_lane(p, l, r);
                pl_mon_shadow(p->c, mon, x, feet, room);
                if (!open) {
                    pl_mon_tinted(p->c, mon, x, feet, room, 0, out ? 0x2A0A14u : 0u, out ? 141 : 0);
                }
                fx_clip_open(p->c);
            }
            if (off) {
                pl_band(p->c, &p->line, l, r, PL_TOP, p->foot, p->s->light ? 0x202024u : 0x06080Cu, 130);
            }
            if (!says) {
                draw_sign(p, i, out);
            }
            if (i > 0 && !by_menu) {
                pl_seam_here(p->c, p->s, &p->line, l, PL_TOP, p->foot, lit);
            }
            fx_part_end(p->c, &part);
        }
    }
    if (open && q->there) {
        if (!says) {
            draw_wide_marks(p, i);
        }
        clip_lane(p, l, r);
        pl_mon(p->c, mon, x, feet, room, p->m->cur_age);
        fx_clip_open(p->c);
    }
}

/* ---- the menu's lane ---- */

static void draw_choice(const Page *p, int i, float y0, float y1)
{
    UiPartyPage *m = p->m;
    const int asks = m->act.n > 0, there = i >= 0, chosen = there && asks && i == m->act.cur;
    const char *word = !there ? "" : asks ? m->act.label[i] : m->stat[i].name;
    const float mid = (y0 + y1) / 2.0f, x = p->menu_l + 16.5f + pl_off(&p->line, mid), right = p->menu_r - 10.5f + pl_off(&p->line, mid);
    const s32 shadow = pl_row_shadow(p->s, chosen);
    const u32 ink = pl_row_ink(p->s, chosen);

    const int v[4] = { there, chosen, m->stats, there && !asks ? m->stat[i].value : 0 };
    FxPart part;

    if (there && asks) {
        m->act.spot[i] = pl_band_spot(&p->line, p->menu_l, p->menu_r, y0, y1);
    }
    if (!lane_part(p, &part, "helix choice", i, fx_key(fx_key_text(0, word), v, sizeof v), p->menu_l, p->menu_r, y0, y1)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, p->menu_l, p->menu_r, y0, y1, !there ? PL_NONE : chosen ? PL_CHOSEN : PL_REST, p->rgb);
    if (there) {
        pl_text(p->c, x, mid, word, ink, shadow, pl_text_fit(p->c, word, right - x, 4));
    }
    if (there && !asks) {
        char t[16];

        snprintf(t, sizeof t, m->stats == 1 ? "%+d" : "%d", m->stat[i].value);
        pl_text_right(p->c, right, mid, t, ink, shadow, 4);
    }
    if (chosen) {
        pl_band_frame(p->c, &p->line, p->menu_l + 3.75f, p->menu_r - 3.75f, y0 + 0.75f, y1 - 0.75f, 2.775f, p->rgb);
    }
    fx_part_end(p->c, &part);
}

static void draw_menu(const Page *p, float foot)
{
    const int rows = p->menu > PLACES ? p->menu : PLACES;
    const float h = (foot - PL_TOP) / (float)rows;
    int i;

    for (i = 0; i < rows; i++) {
        const float y = PL_TOP + (float)i * h;

        draw_choice(p, i - (rows - p->menu), y, y + h);
        if (i > 0) {
            pl_band(p->c, &p->line, p->menu_l, p->menu_r, y - 0.675f, y + 0.675f, p->s->dim, 255);
        }
    }
    pl_seam(p->c, p->s, &p->line, p->menu_l, PL_TOP, foot, 1);
    pl_seam(p->c, p->s, &p->line, p->menu_r, PL_TOP, foot, 0);
}

static void draw_button(const Page *p, int i, UiPageButton *b, float y, float h)
{
    const float l = p->buttons, end = p->w + FAR, mid = y + h / 2.0f;
    const u32 key = fx_key(fx_key_text(0, b->label), &b->lit, sizeof b->lit);
    FxPart part;

    if (b->shown) {
        b->spot = pl_band_spot(&p->line, l, end, y, y + h);
    }
    if (!lane_part(p, &part, "helix button", i, b->shown ? key : 1u, l, end, y, y + h)) {
        return;
    }
    pl_band_row(p->c, p->s, &p->line, l, end, y, y + h, !b->shown ? PL_NONE : b->lit ? PL_CHOSEN : PL_REST, p->rgb);
    if (b->shown) {
        const int thirds = fx_text_w(p->c, b->label, UI_FONT_LARGE, 4) > p->w - l + 30.0f ? 3 : 4;
        const float x = (l + p->w) / 2.0f + pl_off(&p->line, mid) / 2.0f + (i == 0 ? 1.5f : 3.0f);

        pl_text(p->c, x - fx_text_w(p->c, b->label, UI_FONT_LARGE, thirds) / 2.0f, mid, b->label, pl_row_ink(p->s, b->lit),
                pl_row_shadow(p->s, b->lit), thirds);
        if (b->lit) {
            pl_band_frame(p->c, &p->line, l + 3.75f, end, y + 0.75f, y + h - 0.75f, 3.0f, p->rgb);
        }
    }
    fx_part_end(p->c, &part);
}

static void draw_buttons(const Page *p)
{
    const float half = (p->foot - PL_TOP) / 2.0f, middle = PL_TOP + half;

    draw_button(p, 0, &p->m->confirm, PL_TOP, half);
    draw_button(p, 1, &p->m->cancel, middle, half);
    pl_band(p->c, &p->line, p->buttons, p->w + FAR, middle - 0.675f, middle + 0.675f, p->s->dim, 255);
    pl_seam(p->c, p->s, &p->line, p->buttons, PL_TOP, p->foot, 1);
}

/* ---- what the game says, over the names ---- */

static void draw_said(const Page *p)
{
    const UiPartyPage *m = p->m;
    const UiPageMon *q = m->detail >= 0 ? &m->place[m->detail].mon : NULL;
    const float left = (float)m->in.safe_l, y = p->sign, w = p->w;
    PlWords words;
    FxPart part;

    pl_words(p->c, &m->said, "", w - 200.0f - left, &words);
    if (pl_part(p->c, &part, "helix said", 0, 1u, 0.0f, y, w, p->foot)) {
        const FxPoint body[4] = { { 0.0f, y + 3.6f }, { w, y + 3.6f }, { w, p->foot }, { 0.0f, p->foot } };

        pl_box(p->c, 0.0f, y - 1.05f, w, p->foot, PL_INK, 255);
        pl_box(p->c, 0.0f, y, w, y + 2.55f, p->s->accent, 255);
        pl_shade(p->c, body, 4, p->s->row_top, p->s->row_low);
        pl_dots(p->c, body, 4, p->s->row_dot, 255, 3.0f, 0.75f);
        fx_part_end(p->c, &part);
    }
    pl_words_draw(p->c, p->s, &words, left + 16.5f, words.n > 1 ? y + 5.0f : y + 14.1f);
    if (m->said.more) {
        pl_arrow(p->c, w - (float)m->in.safe_r - 9.0f, p->foot - 9.0f, 1.0f, 3.75f, p->s->accent);
    }
    if (q != NULL && !q->egg && m->item.id != 0) {
        const float right = w - (float)m->in.safe_r - 13.5f, x = right - 145.5f;
        const s32 shadow = pl_row_shadow(p->s, 0);
        char t[24];

        pl_hp_bar(p->c, x, y + 20.25f, 145.5f, 5.25f, q->hp, q->maxhp);
        snprintf(t, sizeof t, "%d/%d", q->hp, q->maxhp);
        pl_text_right(p->c, right, y + 38.25f, t, p->s->ink, shadow, 5);
        pl_text(p->c, x + 1.5f, y + 38.25f, ui_tr("HP"), p->s->dim, shadow, 4);
    }
}

static void draw_moving(const Page *p)
{
    const int i = p->m->from;
    FxPart part;

    if (i < 0 || i >= PLACES || !lane_part(p, &part, "helix moving", i, 1u, p->l[i], p->r[i], PL_TOP, p->foot)) {
        return;
    }
    pl_band_frame(p->c, &p->line, i > 0 ? p->l[i] + 3.75f : p->l[i], p->r[i] - 3.75f, PL_TOP + 3.0f, p->foot - 2.25f, 3.0f, MOVING);
    if (i == 0) {
        pl_box(p->c, 0.0f, PL_TOP + 3.0f, 3.0f, p->foot - 2.25f, MOVING, 255);
    }
    fx_part_end(p->c, &part);
}

/* The question in the bar, between the page's sign and the item. */
static void draw_prompt(const Page *p, float x)
{
    const UiPartyPage *m = p->m;
    const char *thing = m->item.id == 0 && !m->item.move.there ? "" : m->item.name[0] != '\0' ? m->item.name : m->item.move.name;
    const float room = p->w - (float)m->in.safe_r - 15.0f - x - (thing[0] != '\0' ? fx_text_w(p->c, thing, UI_FONT_LARGE, 4) + 37.5f : 0.0f);

    if (thing[0] != '\0') {
        pl_bar_thing(p->c, p->s, &m->in, thing, m->item.icon);
    }
    pl_text(p->c, x, 11.625f, m->prompt, p->s->ink, pl_row_shadow(p->s, 0), pl_text_fit(p->c, m->prompt, room, 4));
}

static void draw_page(EidosUiCtx *c, UiPartyPage *m)
{
    const Page p = page_at(c, m);
    const int says = m->said.text != NULL;
    float x;
    int i;

    m->column = UI_PARTY_ACROSS;
    m->panel = k_nowhere;
    m->panel.r = (EidosUiRect){ 0, 0, m->in.w, m->in.h };
    m->act.panel = m->panel;
    m->act.up = m->act.down = m->confirm.spot = m->cancel.spot = k_nowhere;
    memset(m->act.spot, 0, sizeof m->act.spot);
    for (i = 0; i < PLACES; i++) {
        draw_lane(&p, i);
        m->place[i].mon.spot = pl_band_spot(&p.line, p.l[i], p.r[i], PL_TOP, p.foot);
    }
    draw_moving(&p);
    if (p.menu > 0) {
        draw_menu(&p, says ? p.sign : p.foot);
    }
    if (m->confirm.shown || m->cancel.shown) {
        draw_buttons(&p);
    }
    if (says) {
        draw_said(&p);
    }
    pl_top_bar(c, p.s, &m->in);
    x = pl_page_head(c, &m->in, UI_ENTRY_POKEMON, m->top.title);
    draw_prompt(&p, fmaxf(x + 16.0f, 121.5f + (float)m->in.safe_l));
    pl_hints_button(c, &m->in, &m->hints, &m->leave);
}

void he_party(EidosUiCtx *c, UiPartyPage *m)
{
    draw_page(c, m);
    pl_party_ahead(c, m, draw_page);
}
