/*
 * engine/ui/recipe_pc.c -- the one-screen interface of the PC boxes (#78).
 *
 * What it shows
 * -------------
 *
 * The "Desk": the party on the left (or the Battle Box), the box in the
 * middle (its name between two arrows, the 6 x 5 grid, a strip of every box
 * under it when the canvas is tall enough, a message line), and on the
 * right the Pokemon the player looks at with four buttons under it.  The
 * footer's key hints are buttons too.
 *
 * Who does what
 * -------------
 *
 * The box program (engine/ui/pc_box.c) runs on the game's thread in place
 * of the game's own box application and owns the data and the rules; this
 * recipe owns everything the player sees and does: the focus, the
 * selection, the Pokemon or item in the hand, the menus, the marking panel,
 * the questions.  A change is a request to the program (pcbox_request),
 * answered on a later frame; the rules are read before (pcbox_check_*), so
 * a refusal shows while the player aims, in the game's own words (message
 * banks 9 and 10).  The summary, the bag and the name entry are the game's
 * own screens, which the program runs and their own recipes draw.
 *
 * Input
 * -----
 *
 * One model for every device.  The focus is a place on the screen: a slot
 * of the party or the grid, a box arrow, the box name, a pip of the box
 * strip, one of the four buttons.  The selection is the Pokemon the
 * buttons and the details are about: the last slot the focus was on, or the
 * player clicked.  Neither follows the pointer passing over things, so the
 * buttons act on the Pokemon chosen, not on the one the pointer crossed on
 * its way to them.
 *
 *   keys, pad   the arrows walk the focus over every control (the party,
 *               the grid, the header, the strip, the buttons); A picks up,
 *               puts down or presses; B puts back, closes, then leaves;
 *               X the Pokemon's menu; Y its summary; L and R the boxes;
 *               SELECT the box list.
 *   mouse,      a click selects, a click on the selected Pokemon picks it
 *   touch       up, a drag carries it at once; a click with one in hand
 *               puts it down; the right button opens the menu (or puts
 *               back); the wheel turns the boxes; every button, arrow,
 *               pip and hint is a click target.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>

#include "ui.h"
#include "ui_lang.h"
#include "kit.h"
#include "textbox.h"
#include "theme.h"
#include "dsmem.h"
#include "input.h"
#include "port.h"
#include "pc_box.h"

#if defined(__GNUC__) || defined(__clang__)
#define PC_WEAK __attribute__((weak))
#else
#define PC_WEAK
#endif

extern u32 POKE_TOOL_GetBoxValue(void *boxMon, u32 paramId, uintptr_t arg) PC_WEAK;
extern u32 POKE_TOOL_GetPartyValue(void *partyMon, u32 paramId, uintptr_t arg) PC_WEAK;
extern u32 POKE_TOOL_IsBoxShiny(void *boxMon) PC_WEAK;

#define SLOT_PARTY0 PCB_SLOT_PARTY0
#define SLOT_COUNT  PCB_SLOT_COUNT

static u32 rd32(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8) | ((u32)p[2] << 16) | ((u32)p[3] << 24); }
static u16 rd16(const u8 *p) { return (u16)((u32)p[0] | ((u32)p[1] << 8)); }

/* ------------------------------------------------------------------ */
/* The game's texts (message archive a/0/0/2)                           */
/* ------------------------------------------------------------------ */

enum { TXT_SPECIES, TXT_MOVE, TXT_ABILITY, TXT_ITEM, TXT_BOX, TXT_PROMPT, TXT_PARTY, TXT_COUNT };

static const u32 k_bank_member[TXT_COUNT] = { 70, 203, 182, 54, 9, 10, 157 };

/* bank 157 (TXT_PARTY, the party list's): what the list says for the same */
enum { BP_DO_WHAT = 0x12, BP_HEALTHY = 0x33, BP_CHOOSE = 0x57 };

/* bank 9 (TXT_BOX) and bank 10 (TXT_PROMPT) entries this screen shows */
enum {
    B9_BOX1 = 6, B9_SWITCH_BOX = 31, B9_WALLPAPER = 32, B9_NAME = 33, B9_CANCEL = 34,
    B9_WALL0 = 41, B9_WALL_SPECIAL0 = 58, B9_SUMMARY = 74, B9_HELD_ITEMS = 75, B9_MARKING = 76,
    B9_RELEASE = 77, B9_TUCK_IN = 83, B9_BAG = 92, B9_GIVE = 93, B9_MOVE = 94
};
enum {
    B10_RELEASE_Q = 2, B10_RELEASED = 3, B10_BYE = 4, B10_PARTY_FULL = 5, B10_LAST = 6,
    B10_JUMP = 8, B10_WALLPAPER = 10, B10_BOX_FULL = 12, B10_BAG_FULL = 13, B10_TOOK = 14,
    B10_HELD = 15, B10_MAIL_NO_TAKE = 22, B10_CAN_HOLD = 26, B10_REMOVE_MAIL = 27,
    B10_EGG_RELEASE = 28, B10_EGG_ITEM = 31, B10_TOUCH_MARK = 32, B10_TITLE0 = 37,
    B10_MAIL_NO_MOVE = 43, B10_MAIL_HERE = 48, B10_EGG_SELECT = 49, B10_TUCK_Q = 50,
    B10_NOT_SLEEPY = 51, B10_LOCKED = 53, B10_LOCKED_ITEMS = 54, B10_PLACE = 17
};

typedef struct PcBank {
    u8   *data;
    u32   size;
    u32   count;
    char **cache;           /* one UTF-8 string per entry, made on first use */
    int   tried;
} PcBank;

static PcBank g_bank[TXT_COUNT];
static BwArcFile g_msg_arc;
static int g_msg_state;     /* 0 not tried, 1 open, -1 failed */

static int utf8_put(char *d, u32 cp)
{
    if (cp < 0x80) {
        d[0] = (char)cp;
        return 1;
    }
    if (cp < 0x800) {
        d[0] = (char)(0xC0 | (cp >> 6));
        d[1] = (char)(0x80 | (cp & 63));
        return 2;
    }
    d[0] = (char)(0xE0 | (cp >> 12));
    d[1] = (char)(0x80 | ((cp >> 6) & 63));
    d[2] = (char)(0x80 | (cp & 63));
    return 3;
}

static void bank_load(int b)
{
    PcBank *k = &g_bank[b];
    long n;

    k->tried = 1;
    if (g_msg_state == 0) {
        g_msg_state = bw_arc_open(&g_msg_arc, "a/0/0/2") == 0 ? 1 : -1;
    }
    if (g_msg_state != 1 || k_bank_member[b] >= g_msg_arc.count) {
        return;
    }
    n = bw_arc_member_size(&g_msg_arc, k_bank_member[b]);
    if (n < 20) {
        return;
    }
    k->data = (u8 *)malloc((size_t)n);
    if (k->data == NULL) {
        return;
    }
    if (bw_arc_read_member(&g_msg_arc, k_bank_member[b], k->data, (u32)n) != n) {
        free(k->data);
        k->data = NULL;
        return;
    }
    k->size = (u32)n;
    k->count = rd16(k->data + 2);
    k->cache = (char **)calloc(k->count != 0 ? k->count : 1, sizeof(char *));
}

static u16 rotl3(u16 k)
{
    return (u16)((k << 3) | (k >> 13));
}

/*
 * Entry idx of the bank as UTF-8; "" when it is missing.  A line break is a
 * space.  Of the control codes (F000, kind, count, arguments) the word-set
 * tags (kinds 0x01xx: a Pokemon's name, an item's) are kept as two bytes,
 * 0x01 and the kind's low byte plus one, which pc_fmt fills in; the others
 * are left out.
 */
static const char *pc_text(int b, u32 idx)
{
    static u32 gen;
    PcBank *k = &g_bank[b];
    u32 sect, off, len, i, o = 0;
    const u8 *e;
    u16 key;
    char *s;

    if (gen != eidos_ui_data_generation()) {
        /* another game's data: its own text, from its own archive */
        int q;

        gen = eidos_ui_data_generation();
        for (q = 0; q < TXT_COUNT; q++) {
            if (g_bank[q].cache != NULL) {
                for (i = 0; i < g_bank[q].count; i++) {
                    free(g_bank[q].cache[i]);
                }
                free(g_bank[q].cache);
            }
            free(g_bank[q].data);
            memset(&g_bank[q], 0, sizeof g_bank[q]);
        }
        if (g_msg_state == 1) {
            bw_arc_close(&g_msg_arc);
        }
        g_msg_state = 0;
    }
    if (!k->tried) {
        bank_load(b);
    }
    if (k->data == NULL || k->cache == NULL || idx >= k->count) {
        return "";
    }
    if (k->cache[idx] != NULL) {
        return k->cache[idx];
    }
    sect = rd32(k->data + 12);
    e = k->data + sect + 4 + 8 * idx;
    off = sect + rd32(e);
    len = rd16(e + 4);
    if ((u64)off + 2ull * len > k->size) {
        return "";
    }
    s = (char *)malloc(len * 3 + 1);
    if (s == NULL) {
        return "";
    }
    key = (u16)((idx + 3u) * 0x2983u);
    for (i = 0; i < len; i++) {
        u16 u = (u16)(rd16(k->data + off + 2 * i) ^ key);

        key = rotl3(key);
        if (u == 0xFFFF) {
            break;
        }
        if (u == 0xF000 && i + 2 < len) {
            /* a control code: the kind, the argument count, the arguments */
            u16 kind = (u16)(rd16(k->data + off + 2 * (i + 1)) ^ key), n;
            u32 skip, j;

            n = (u16)(rd16(k->data + off + 2 * (i + 2)) ^ rotl3(key));
            if ((kind & 0xFF00) == 0x0100) {
                s[o++] = 1;
                s[o++] = (char)((kind & 0xFF) + 1);
            }
            skip = 2 + n;
            for (j = 0; j < skip && i + 1 < len; j++) {
                key = rotl3(key);
                i++;
            }
            continue;
        }
        if (u == 0xFFFE) {
            s[o++] = ' ';
            continue;
        }
        o += (u32)utf8_put(s + o, u);
    }
    s[o] = '\0';
    k->cache[idx] = s;
    return s;
}

/* A text with its word-set tags filled: tag 0x0102 (a Pokemon's name) with
 * `name`, 0x0109 (an item's name) with `item`. */
static const char *pc_fmt(char *out, int cap, const char *src, const char *name, const char *item)
{
    int o = 0;

    while (*src != '\0' && o < cap - 1) {
        if (*src == 1 && src[1] != '\0') {
            const char *w = src[1] == 0x03 ? name : src[1] == 0x0A ? item : "";

            while (w != NULL && *w != '\0' && o < cap - 1) {
                out[o++] = *w++;
            }
            src += 2;
            continue;
        }
        out[o++] = *src++;
    }
    out[o] = '\0';
    return out;
}

static const char *prompt(char *out, int cap, int id, const char *name, const char *item)
{
    return pc_fmt(out, cap, pc_text(TXT_PROMPT, (u32)id), name, item);
}

/* ------------------------------------------------------------------ */
/* The Pokemon                                                          */
/* ------------------------------------------------------------------ */

typedef struct PcMon {
    int  exists;
    int  egg;
    int  species, form, gender, level;
    int  shiny;
    int  hp, maxhp;         /* party only                                 */
    int  item, ability, mark;
    int  moves[4];
    int  type1, type2;
    char nick[48];
} PcMon;

static void name_utf8(const u16 *u, int n, char *out, int cap)
{
    int i, o = 0;

    for (i = 0; i < n && u[i] != 0xFFFF && u[i] != 0 && o + 4 < cap; i++) {
        o += utf8_put(out + o, u[i]);
    }
    out[o] = '\0';
}

/* The Pokemon at a place (slots 0..29 of `box`, 30..35 the party); `full`
 * reads what the details need. */
static int pc_mon(int slot, int box, int full, PcMon *m)
{
    void *bm, *pp = NULL;
    u16 name[16];
    int i;

    memset(m, 0, sizeof(*m));
    bm = pcbox_mon(slot, box);
    if (bm == NULL || POKE_TOOL_GetBoxValue == NULL) {
        return 0;
    }
    if (slot >= SLOT_PARTY0) {
        pp = pcbox_party_mon(slot);
    }
    m->exists = 1;
    m->species = (int)POKE_TOOL_GetBoxValue(bm, 0x05, 0);
    m->egg = POKE_TOOL_GetBoxValue(bm, 0x4C, 0) != 0;
    m->form = (int)POKE_TOOL_GetBoxValue(bm, 0x6F, 0);
    m->shiny = POKE_TOOL_IsBoxShiny != NULL && POKE_TOOL_IsBoxShiny(bm) != 0;
    m->gender = (int)POKE_TOOL_GetBoxValue(bm, 0x6E, 0);
    m->level = (int)POKE_TOOL_GetBoxValue(bm, 0x9E, 0);
    m->item = (int)POKE_TOOL_GetBoxValue(bm, 0x06, 0);
    m->mark = (int)POKE_TOOL_GetBoxValue(bm, 0x0B, 0);
    memset(name, 0xFF, sizeof(name));
    (void)POKE_TOOL_GetBoxValue(bm, 0x74, (uintptr_t)name);
    name_utf8(name, 11, m->nick, (int)sizeof(m->nick));
    if (pp != NULL && POKE_TOOL_GetPartyValue != NULL) {
        m->hp = (int)POKE_TOOL_GetPartyValue(pp, 0xA0, 0);
        m->maxhp = (int)POKE_TOOL_GetPartyValue(pp, 0xA1, 0);
    }
    if (full) {
        m->ability = (int)POKE_TOOL_GetBoxValue(bm, 0x0A, 0);
        for (i = 0; i < 4; i++) {
            m->moves[i] = (int)POKE_TOOL_GetBoxValue(bm, 0x36u + (u32)i, 0);
        }
        m->type1 = (int)POKE_TOOL_GetBoxValue(bm, 0xAE, 0);
        m->type2 = (int)POKE_TOOL_GetBoxValue(bm, 0xAF, 0);
    }
    return 1;
}

static const char *mon_name(const PcMon *m)
{
    return m->egg ? ui_tr("Egg") : m->nick;
}

static void box_title(int box, char *out, int cap)
{
    u16 u[24];

    if (pcbox_box_name(box, u, 24)) {
        name_utf8(u, 20, out, cap);
    } else {
        out[0] = '\0';
    }
    if (out[0] == '\0') {
        snprintf(out, (size_t)cap, "%s", pc_text(TXT_BOX, (u32)(B9_BOX1 + box)));
    }
}

static const char *wallpaper_name(int wp)
{
    return pc_text(TXT_BOX, (u32)(wp < 16 ? B9_WALL0 + wp : B9_WALL_SPECIAL0 + wp - 16));
}

/* ------------------------------------------------------------------ */
/* Layout (the party, the box, the details)                             */
/* ------------------------------------------------------------------ */

typedef struct PcLay {
    int cw, ch;
    int y0, y1;             /* the panels' vertical range                 */
    int px, pw, py, row_h, row_gap;
    int bx, bw, by, bh, gx, gy, pitch, head_y, strip_y, msg_y, show_strip;
    int dx, dw, dh;         /* the details panel                          */
    int chip_y;
    int hint_y;
} PcLay;

static int clampi(int v, int lo, int hi)
{
    return v < lo ? lo : v > hi ? hi : v;
}

/*
 * The proportions at any size: the party about a quarter of the width, the
 * box as large as the height allows, the details a little less than a
 * third.  The grid's pitch grows with the canvas, and the party's six rows
 * fill the column's height.  A theme with its own frames has the party as
 * a slim tray of icon cells and the rest as a wide pane.
 */
static void pc_layout(PcLay *l, int cw, int ch, int bar_h)
{
    const int m = 6, gap = 5;
    int avail, ph, pw_want, dw_min, dw_max, spare;

    memset(l, 0, sizeof(*l));
    l->cw = cw;
    l->ch = ch;
    l->hint_y = ch - bar_h;
    l->y0 = 31;
    l->y1 = ch - 21;
    avail = cw - 2 * m - 2 * gap;
    l->bh = l->y1 - l->y0;
    pw_want = clampi(avail * 24 / 100, 104, 176);
    dw_min = clampi(avail * 27 / 100, 112, 220);
    dw_max = clampi(avail * 32 / 100, 112, 260);
    l->pitch = (avail - pw_want - dw_min - 12) / 6;
    ph = (l->bh - 4 - 18 - 3 - 20 - 3 - 25) / 5;
    l->show_strip = ph >= 28;
    if (!l->show_strip) {
        ph = (l->bh - 4 - 18 - 3 - 20 - 3 - 6) / 5;
    }
    if (ph < l->pitch) {
        l->pitch = ph;
    }
    l->pitch = clampi(l->pitch, 20, 48);
    l->bw = 6 * l->pitch + 12;
    l->pw = pw_want;
    l->dw = avail - l->pw - l->bw;
    if (l->dw > dw_max) {
        spare = l->dw - dw_max;
        l->dw = dw_max;
        l->pw += spare / 2;
        l->dw += spare - spare / 2;
    }
    if (ui_theme_active_has_frame()) {
        int tray = clampi(cw * 8 / 100, 40, 58), dmin = clampi(cw * 30 / 100, 150, 280);

        l->y1 = ch - bar_h - 5;
        l->bh = l->y1 - l->y0;
        ph = (l->bh - 4 - 18 - 3 - 20 - 3 - 25) / 5;
        l->show_strip = ph >= 28;
        if (!l->show_strip) {
            ph = (l->bh - 4 - 18 - 3 - 20 - 3 - 6) / 5;
        }
        l->pitch = (cw - 2 * m - 2 * gap - tray - dmin - 12) / 6;
        if (ph < l->pitch) {
            l->pitch = ph;
        }
        l->pitch = clampi(l->pitch, 22, 64);
        l->bw = 6 * l->pitch + 12;
        l->pw = tray;
        l->dw = cw - 2 * m - 2 * gap - tray - l->bw;
    }
    l->px = m;
    l->py = l->y0;
    l->bx = l->px + l->pw + gap;
    l->by = l->y0;
    l->head_y = l->by + 4;
    l->gx = l->bx + 6;
    l->gy = l->by + 4 + 18 + 3;
    l->strip_y = l->gy + 5 * l->pitch + 3;
    l->msg_y = l->by + l->bh - 22;
    l->dx = l->bx + l->bw + gap;
    l->dh = l->bh - 34;
    l->chip_y = l->y0 + l->dh + 4;
    l->row_h = clampi((l->bh - 5 * 4) / 6, 30, 46);
    l->row_gap = clampi((l->bh - 6 * l->row_h) / 5, 0, 10);
}

static int pc_row_y(const PcLay *l, int i)
{
    return l->py + i * (l->row_h + l->row_gap);
}

static int in_rect(int x, int y, int rx, int ry, int rw, int rh)
{
    return x >= rx && y >= ry && x < rx + rw && y < ry + rh;
}

/* The slot under a canvas position, or -1. */
static int pc_slot_at(const PcLay *l, int mx, int my)
{
    int i;

    if (mx < 0 || my < 0) {
        return -1;
    }
    for (i = 0; i < 6; i++) {
        if (in_rect(mx, my, l->px, pc_row_y(l, i), l->pw, l->row_h)) {
            return SLOT_PARTY0 + i;
        }
    }
    if (in_rect(mx, my, l->gx, l->gy, 6 * l->pitch, 5 * l->pitch)) {
        return ((my - l->gy) / l->pitch) * 6 + (mx - l->gx) / l->pitch;
    }
    return -1;
}

static int pip_w(const PcLay *l)
{
    return (6 * l->pitch) / 12;
}

/* The box strip's pip under a position (24 pips, 12 to a row), or -1. */
static int pc_pip_at(const PcLay *l, int limit, int mx, int my)
{
    int pw = pip_w(l), i;

    if (!l->show_strip) {
        return -1;
    }
    for (i = 0; i < limit && i < 24; i++) {
        if (in_rect(mx, my, l->gx + (i % 12) * pw, l->strip_y + (i / 12) * 9, pw, 9)) {
            return i;
        }
    }
    return -1;
}

typedef struct PcBoxHead { int hx, hw, hy; } PcBoxHead;

static void head_geom(const PcLay *l, PcBoxHead *h)
{
    h->hx = l->bx + 6;
    h->hw = l->bw - 12;
    h->hy = l->head_y;
}

static int chip_geom(const PcLay *l, int i, int *x, int *y, int *w)
{
    int cwid = (l->dw - 3) / 2;

    *x = l->dx + (i % 2) * (cwid + 3);
    *y = l->chip_y + (i / 2) * 16;
    *w = cwid;
    return 14;
}

/* ------------------------------------------------------------------ */
/* Small drawing pieces                                                 */
/* ------------------------------------------------------------------ */

static void fmt_int(char *d, const char *pre, int v)
{
    snprintf(d, 24, "%s%d", pre, v < 0 ? 0 : v);
}

static const UiImage *icon_of(const PcMon *m, int frame)
{
    if (m->exists && m->egg) {
        return ui_mon_icon(m->species == 490 ? 651 : 650, 0, frame);    /* the game's Egg icons, as the party list */
    }
    if (!m->exists || m->species <= 0) {
        return NULL;
    }
    return ui_mon_icon((u16)m->species, (u8)m->form, frame);
}

static void rect_outline(EidosUiCtx *c, int x, int y, int w, int h, u32 col, int a)
{
    ui_fill(c, x, y, w, 1, col, a);
    ui_fill(c, x, y + h - 1, w, 1, col, a);
    ui_fill(c, x, y, 1, h, col, a);
    ui_fill(c, x + w - 1, y, 1, h, col, a);
}

static void draw_cell(EidosUiCtx *c, int x, int y, int p, int hover, int selected)
{
    u32 edge = selected ? UI_SKY : 0x0B3A62u;
    int fx = x, fy = y, fw = p - 2, fh = hover ? -(p - 2) : p - 2;     /* a negative height: under the pointer */

    if (ui_app_window(c, "pc-cell", &fx, &fy, &fw, &fh)) {
        return;
    }
    ui_fill(c, x, y, p - 2, p - 2, hover ? 0x0E3A5Cu : 0x08243Eu, 235);
    rect_outline(c, x, y, p - 2, p - 2, edge, 255);
}

static void draw_chevron(EidosUiCtx *c, int x, int y, int dir)
{
    int i;

    for (i = 0; i < 5; i++) {
        int h = 9 - 2 * i;

        ui_fill(c, dir < 0 ? x + 5 - i : x + i, y + i, 1, h, UI_WHITE, 255);
    }
}

/* The six marks of the game: circle, triangle, square, heart, star, diamond. */
static void mark_shape(EidosUiCtx *c, int x, int y, int kind, u32 col)
{
    static const char *const pat[6][7] = {
        { "..###..", ".#####.", "#######", "#######", "#######", ".#####.", "..###.." },
        { "...#...", "..###..", "..###..", ".#####.", ".#####.", "#######", "#######" },
        { "#######", "#######", "#######", "#######", "#######", "#######", "#######" },
        { ".##.##.", "#######", "#######", "#######", ".#####.", "..###..", "...#..." },
        { "...#...", "...#...", "#######", ".#####.", "..###..", ".##.##.", ".#...#." },
        { "...#...", "..###..", ".#####.", "#######", ".#####.", "..###..", "...#..." } };
    int i, j;

    for (j = 0; j < 7; j++) {
        for (i = 0; i < 7; i++) {
            if (pat[kind][j][i] == '#') {
                ui_fill(c, x + i, y + j, 1, 1, col, 255);
            }
        }
    }
}

static void marks_small(EidosUiCtx *c, int x, int y, int bits)
{
    int i;

    for (i = 0; i < 6; i++) {
        mark_shape(c, x + i * 9, y, i, (bits >> i) & 1 ? UI_CYAN : UI_EDGE);
    }
}

static void chip(EidosUiCtx *c, int x, int y, int w, int h, const char *label, int sel, int enabled)
{
    int font = ui_text_w(label, UI_FONT_SMALL) <= w - 4 ? UI_FONT_SMALL : UI_FONT_SMALL;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 3, sel ? UI_CYAN2 : UI_BODY2,
             sel ? UI_CYAN_EDGE : UI_EDGE, 255);
    ui_text(c, x + (w - ui_text_w(label, font)) / 2, y + ui_text_y(h, font),
            label, enabled ? UI_WHITE : UI_EDGE2, enabled ? (s32)UI_EDGE : -1, font, 1);
}

static void item_dot(EidosUiCtx *c, int x, int y)
{
    ui_ellipse(c, x, y, 7, 7, UI_WHITE, UI_INK, 255);
    ui_fill(c, x + 1, y + 3, 5, 1, 0xDE184Au, 255);
}

/* The one line under the grid: what the hand would do, the game's own
 * words for a refusal, or the last thing that happened. */
static void msg_line(EidosUiCtx *c, int x, int y, int w, const char *text, u32 col)
{
    int font = ui_text_w(text, UI_FONT_LARGE) <= w - 12 ? UI_FONT_LARGE : UI_FONT_SMALL;

    ui_panel(c, x, y, w, 16, UI_CUT_TL | UI_CUT_BR, 3, 0x06182Cu, UI_NAVY2, 255);
    ui_text(c, x + 6, y + ui_text_y(16, font), text, col, UI_EDGE, font, 1);
}

static void ghost(EidosUiCtx *c, int x, int y, const PcMon *m, int item, int frame)
{
    const UiImage *ic = item ? ui_item_icon((u16)m->item) : icon_of(m, (frame / 12) & 1);

    if (ic != NULL) {
        ui_fill(c, x - 14, y + 12, 28, 3, 0x000000u, 90);
        ui_image(c, x - ic->w / 2, y - ic->h / 2 - 4, ic, 1);
    }
}

/* A party row: the slot number, the icon, name, level and HP bar. */
static void party_chip(EidosUiCtx *c, int x, int y, int w, int h, int slot, const PcMon *m,
                       int sel, int hover, int dim, int frame)
{
    char lv[24], n[2];
    int nx;

    n[0] = (char)('1' + slot);
    n[1] = '\0';
    if (w < 70) {
        /* a tray's cell: the icon, the HP under it */
        const UiImage *ic = dim ? NULL : icon_of(m, (frame / 24) & 1);

        if (!m->exists) {
            ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, 0x06182Cu, UI_NAVY, hover ? 255 : 170);
            ui_text(c, x + 4, y + 3, n, UI_EDGE2, -1, UI_FONT_SMALL, 1);
            return;
        }
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel || hover ? UI_NAVY2 : UI_NAVY,
                 sel ? UI_SKY : 0x084A73u, 240);
        if (ic != NULL) {
            ui_image(c, x + (w - ic->w) / 2, y + (h - 6 - ic->h) / 2, ic, 1);
        }
        if (!m->egg) {
            ui_bar(c, x + 5, y + h - 8, w - 10, 4, m->hp, m->maxhp);
        }
        return;
    }
    if (!m->exists) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, 0x06182Cu, UI_NAVY, hover ? 255 : 200);
        ui_text(c, x + 3, y + ui_text_y(h, UI_FONT_SMALL), n, UI_EDGE2, -1, UI_FONT_SMALL, 1);
        return;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 5, sel || hover ? UI_NAVY2 : UI_NAVY,
             sel ? UI_SKY : 0x084A73u, 235);
    ui_fill(c, x + 2, y + 2, 9, h - 4, 0x04182Cu, 255);
    ui_text(c, x + 3, y + ui_text_y(h, UI_FONT_SMALL), n, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
    if (!dim) {
        const UiImage *ic = icon_of(m, (frame / 24) & 1);

        if (ic != NULL) {
            ui_image(c, x + 11 + (22 - ic->w) / 2, y + (h - ic->h) / 2, ic, 1);
        }
    }
    if (h >= 40) {
        /* a tall row (a large canvas): the name in the large font */
        int top = y + (h - 36) / 2;

        nx = ui_text(c, x + 34, top, mon_name(m), UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        if (!m->egg) {
            ui_gender(c, nx + 2, top, m->gender, UI_FONT_LARGE);
            fmt_int(lv, ui_tr("Lv."), m->level);
            ui_text(c, x + 34, top + 17, lv, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
            ui_bar(c, x + 34, top + 29, w - 34 - 6, 5, m->hp, m->maxhp);
        }
        return;
    }
    {
        int top = y + (h - 30) / 2;

        nx = ui_text(c, x + 34, top + 1, mon_name(m), UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
        if (!m->egg) {
            ui_gender(c, nx + 2, top + 1, m->gender, UI_FONT_SMALL);
            fmt_int(lv, ui_tr("Lv."), m->level);
            ui_text(c, x + 34, top + 11, lv, UI_LIGHT, UI_EDGE, UI_FONT_SMALL, 1);
            ui_bar(c, x + 34, top + 22, w - 34 - 6, 4, m->hp, m->maxhp);
        }
    }
}

/* A theme's wide pane: the Pokemon's picture large, its name and level over
 * it, its types under it, then its ability, item and moves. */
static void details_wide(EidosUiCtx *c, int x, int y, int w, int h, const PcMon *m, int frame)
{
    int ix = x + 8, iw = w - 16, iy = y + 6, i, foot, room, k = 1;
    const UiImage *pic = NULL;
    int fx = x, fy = y, fw = w, fh = h;

    if (!ui_app_window(c, "pc-detail", &fx, &fy, &fw, &fh)) {
        ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 225);
    }
    if (!m->exists) {
        ui_text(c, ix, iy, ui_tr("Empty"), UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
        return;
    }
    {
        char lv[24];
        int nx = ui_text(c, ix, iy, mon_name(m), UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);

        if (!m->egg) {
            ui_gender(c, nx + 3, iy, m->gender, UI_FONT_LARGE);
            fmt_int(lv, ui_tr("Lv."), m->level);
            ui_text(c, x + w - 8 - ui_text_w(lv, UI_FONT_LARGE), iy, lv, UI_LIGHT, UI_EDGE, UI_FONT_LARGE, 1);
        }
    }
    iy += 18;
    foot = m->egg ? 0 : 18 + 2 * 17 + 2 * 14 + 6;
    room = y + h - foot - iy;
    if (!m->egg && m->species > 0) {
        pic = ui_mon_front((u16)m->species, (u8)m->form, m->shiny);
    }
    if (pic == NULL) {
        pic = icon_of(m, (frame / 24) & 1);
        k = 2;
    }
    if (pic != NULL) {
        while (k > 1 && pic->h * k > room) {
            k--;
        }
        while (pic->h * (k + 1) <= room + 6 && pic->w * (k + 1) <= iw && k < 3) {
            k++;
        }
        ui_ellipse(c, x + w / 2 - pic->w * k * 3 / 10, iy + (room + pic->h * k) / 2 - pic->h * k / 8 - 3,
                   pic->w * k * 6 / 10, pic->h * k / 8 + 4, UI_INK, UI_NONE, 70);
        ui_image(c, x + (w - pic->w * k) / 2, iy + (room - pic->h * k) / 2, pic, k);
    }
    if (m->egg) {
        return;
    }
    iy = y + h - foot;
    ui_type_tag(c, ix, iy, 46, m->type1);
    if (m->type2 != m->type1) {
        ui_type_tag(c, ix + 50, iy, 46, m->type2);
    }
    marks_small(c, x + w - 8 - 48, iy + 3, m->mark);
    iy += 18;
    ui_info_row(c, ix, iy, iw, ui_tr("Ability"), pc_text(TXT_ABILITY, (u32)m->ability));
    iy += 17;
    ui_info_row(c, ix, iy, iw, ui_tr("Item"), m->item > 0 ? pc_text(TXT_ITEM, (u32)m->item) : ui_tr("None"));
    iy += 19;
    for (i = 0; i < 4; i++) {
        int mw = (iw - 4) / 2, mx = ix + (i & 1) * (mw + 4), my = iy + (i >> 1) * 14;

        ui_panel(c, mx, my, mw, 12, UI_CUT_TL | UI_CUT_BR, 2, UI_BODY2, UI_EDGE, 255);
        ui_text(c, mx + 4, my + ui_text_y(12, UI_FONT_SMALL),
                m->moves[i] > 0 ? pc_text(TXT_MOVE, (u32)m->moves[i]) : "-----",
                m->moves[i] > 0 ? UI_WHITE : UI_EDGE2, UI_EDGE, UI_FONT_SMALL, 1);
    }
}

static void details_panel(EidosUiCtx *c, int x, int y, int w, int h, const PcMon *m, int frame)
{
    int ix = x + 5, iw = w - 10, iy = y + 4, well = 38, i;
    const UiImage *ic;

    if (ui_theme_active_has_frame() && w >= 150) {
        details_wide(c, x, y, w, h, m, frame);
        return;
    }
    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_EDGE, 225);
    if (!m->exists) {
        ui_text(c, ix, iy, ui_tr("Empty"), UI_GREY, UI_EDGE, UI_FONT_LARGE, 1);
        return;
    }
    {
        char lv[24];
        int nx = ui_text(c, ix, iy, mon_name(m), UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);

        if (!m->egg) {
            ui_gender(c, nx + 3, iy, m->gender, UI_FONT_LARGE);
            fmt_int(lv, ui_tr("Lv."), m->level);
            ui_text(c, x + w - 5 - ui_text_w(lv, UI_FONT_SMALL), iy + 2, lv, UI_LIGHT, UI_EDGE,
                    UI_FONT_SMALL, 1);
        }
    }
    iy += 17;
    ui_panel(c, ix, iy, well, well, UI_CUT_TL | UI_CUT_BR, 4, 0x0B1E34u, UI_EDGE, 255);
    ic = icon_of(m, (frame / 24) & 1);
    if (ic != NULL) {
        ui_image(c, ix + (well - ic->w) / 2, iy + (well - ic->h) / 2, ic, 1);
    }
    if (m->egg) {
        return;
    }
    {
        int tx = ix + well + 4, tw = iw - well - 4;

        if (tw > 46) {
            tw = 46;
        }
        if (tw >= 30) {
            ui_type_tag(c, tx, iy + 1, tw, m->type1);
            if (m->type2 != m->type1) {
                ui_type_tag(c, tx, iy + 1 + 14, tw, m->type2);
            }
        }
        marks_small(c, tx, iy + well - 8, m->mark);
    }
    iy += well + 3;
    ui_info_row(c, ix, iy, iw, ui_tr("Ability"), pc_text(TXT_ABILITY, (u32)m->ability));
    iy += 17;
    ui_info_row(c, ix, iy, iw, ui_tr("Item"), m->item > 0 ? pc_text(TXT_ITEM, (u32)m->item) : ui_tr("None"));
    iy += 19;
    for (i = 0; i < 4; i++) {
        if (iy + 13 > y + h - 3) {
            break;
        }
        ui_panel(c, ix, iy, iw, 12, UI_CUT_TL | UI_CUT_BR, 2, UI_BODY2, UI_EDGE, 255);
        ui_text(c, ix + 4, iy + ui_text_y(12, UI_FONT_SMALL),
                m->moves[i] > 0 ? pc_text(TXT_MOVE, (u32)m->moves[i]) : "-----",
                m->moves[i] > 0 ? UI_WHITE : UI_EDGE2, UI_EDGE, UI_FONT_SMALL, 1);
        iy += 13;
    }
}

static void mini_box(EidosUiCtx *c, int x, int y, int w, int h, const char *name, int n, int cur,
                     int target, int hover)
{
    char cnt[24], nm[48];
    int i, k, rows = h >= 28 ? 3 : 0;

    ui_panel(c, x, y, w, h, UI_CUT_TL | UI_CUT_BR, 3,
             target ? UI_CYAN2 : (cur || hover ? UI_NAVY2 : UI_BODY2),
             target ? UI_CYAN : (cur ? UI_SKY : UI_EDGE), 255);
    snprintf(nm, sizeof(nm), "%s", name);
    k = (int)strlen(nm);
    while (k > 1 && ui_text_w(nm, UI_FONT_SMALL) > w - 22) {
        nm[--k] = '\0';
    }
    ui_text(c, x + 4, y + 2, nm, UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
    fmt_int(cnt, "", n);
    ui_text(c, x + w - 4 - ui_text_w(cnt, UI_FONT_SMALL), y + 2, cnt, n >= 30 ? UI_HP_Y : UI_LIGHT,
            UI_EDGE, UI_FONT_SMALL, 1);
    for (i = 0; rows != 0 && i < 30; i++) {
        int dx = x + 5 + (i % 6) * ((w - 10) / 6), dy = y + 14 + (i / 6) * 4;

        ui_fill(c, dx, dy, (w - 10) / 6 - 1, 3, i < n ? (target ? UI_WHITE : UI_CYAN) : 0x0B3A62u, 255);
    }
}

/* ------------------------------------------------------------------ */
/* The state of the screen                                              */
/* ------------------------------------------------------------------ */

enum { FOC_BOX_PREV = 100, FOC_BOX_NAME, FOC_BOX_NEXT, FOC_CHIP0 = 110, FOC_PIP0 = 120 };
enum { OV_NONE, OV_BOXES, OV_LIST, OV_MARK };

/* what a list entry or a button does */
enum {
    LA_NONE, LA_SUMMARY, LA_ITEM, LA_MARK, LA_RELEASE, LA_TUCK_IN, LA_CANCEL,
    LA_SWITCH_BOX, LA_WALLPAPER, LA_NAME, LA_GIVE, LA_TAKE, LA_ITEM_MOVE,
    LA_YES, LA_NO, LA_RESTORE, LA_MORE, LA_CONFIRM, LA_WALL0 = 100, LA_MON0 = 1000
};

/* what a question answers */
enum { Q_NONE, Q_RELEASE, Q_TUCK_IN, Q_EGG };

#define LIST_MAX 26

static PcBoxView g_v;
static PcLay g_l;

static int g_focus;             /* the keys' focus: a slot or a FOC_*        */
static int g_sel;               /* the selected slot: the buttons act on it  */
static int g_hand = -1;         /* the place carried from; -1 nothing        */
static int g_hand_box;
static int g_hand_item;         /* the hand carries the Pokemon's item       */
static PcMon g_hand_mon;
static int g_press = -1, g_press_x, g_press_y;
static int g_dragging;
static int g_ov, g_ov_cur;
static int g_boxes_place;       /* the box list places the hand's Pokemon    */

/* the list overlay: a menu, a question, the box menu, the wallpapers */
static int g_list_n, g_list_act[LIST_MAX], g_list_en[LIST_MAX];
static char g_list_label[LIST_MAX][40];
static char g_list_title[160];
static int g_list_slot, g_list_box, g_q;
static int g_list_x = -1, g_list_y = -1;    /* where it opens, -1 centred */
static int g_egg_first, g_egg_pick;         /* a Bad Egg's species: the first listed, the one picked */

/* the message line */
static char g_msg[160], g_msg_next[160];
static u32 g_msg_until, g_msg_next_at;
static int g_msg_bad;

/* the request sent and what it was for */
static u32 g_req_seq;
static int g_req_kind, g_req_slot, g_req_box;
static char g_req_name[48], g_req_item[48];
static u32 g_subs_seen, g_session_seen;
static int g_give_slot = -1, g_give_box, g_give_before;

static u32 g_vkey;              /* a hint the player clicked                 */
static u32 g_wheel_at, g_step_at;
static int g_last_hover = -1;

#define SE_CURSOR   0x548u
#define SE_DECIDE   0x54Cu
#define SE_CANCEL   0x551u
#define SE_REFUSE   0x557u
#define SE_PICK     0x666u
#define SE_PUT      0x667u

static int pc_debug_on(void)
{
    static int on = -1;

    if (on < 0) {
        on = getenv("EIDOS_PC_DEBUG") != NULL;
    }
    return on;
}

static void pc_say(const char *text, int bad, u32 frame)
{
    if (bad) {
        eidos_ui_sound(SE_REFUSE);
    }
    snprintf(g_msg, sizeof(g_msg), "%s", text);
    g_msg_until = frame + 200;
    g_msg_bad = bad;
    g_msg_next[0] = '\0';
    if (pc_debug_on()) {
        fprintf(stderr, "pc: say \"%s\"%s\n", text, bad ? " (refused)" : "");
    }
}

/* two lines one after the other ("X was released." "Bye-bye, X!") */
static void pc_say2(const char *a, const char *b, u32 frame)
{
    pc_say(a, 0, frame);
    snprintf(g_msg_next, sizeof(g_msg_next), "%s", b);
    g_msg_next_at = frame + 90;
}

static int cur_box(void)
{
    return pcbox_current_box();
}

static int box_of(int slot)
{
    return slot >= SLOT_PARTY0 ? 0 : cur_box();
}

/* The game's words for a refusal (message bank 10), for a move, a release
 * or an item. */
enum { CTX_MOVE, CTX_RELEASE, CTX_ITEM };

static const char *code_text(char *buf, int cap, int code, int ctx, const char *name, const char *item)
{
    switch (code) {
    case PCB_NO_BOX_FULL:       return prompt(buf, cap, B10_BOX_FULL, name, item);
    case PCB_NO_MAIL:           return prompt(buf, cap, ctx == CTX_RELEASE ? B10_REMOVE_MAIL : B10_MAIL_NO_MOVE,
                                              name, item);
    case PCB_NO_LAST:           return prompt(buf, cap, B10_LAST, name, item);
    case PCB_NO_EGG_BATTLE_BOX: return prompt(buf, cap, B10_EGG_SELECT, name, item);
    case PCB_NO_LOCKED:         return prompt(buf, cap, B10_LOCKED, name, item);
    case PCB_NO_PARTY_FULL:     return prompt(buf, cap, B10_PARTY_FULL, name, item);
    case PCB_NO_EGG:            return prompt(buf, cap, ctx == CTX_ITEM ? B10_EGG_ITEM : B10_EGG_RELEASE, name, item);
    case PCB_NO_BAG_FULL:       return prompt(buf, cap, B10_BAG_FULL, name, item);
    case PCB_NO_MAIL_TAKE:      return prompt(buf, cap, B10_MAIL_NO_TAKE, name, item);
    case PCB_NO_MAIL_HERE:      return prompt(buf, cap, B10_MAIL_HERE, name, item);
    case PCB_NO_LOCKED_ITEMS:   return prompt(buf, cap, B10_LOCKED_ITEMS, name, item);
    case PCB_NO_NOT_SLEEPY:     return prompt(buf, cap, B10_NOT_SLEEPY, name, item);
    case PCB_NO_ITEM:
        snprintf(buf, (size_t)cap, ui_trf("%s holds no item."), name);
        return buf;
    case PCB_NO_MOD:            return ui_tr("A mod stopped this.");
    case PCB_NO_BUSY:           return ui_tr("Wait a moment.");
    default:                    return "";
    }
}

static int send(int kind, int a, int b, int c, int d, u32 frame)
{
    u32 seq;

    if (g_req_seq != 0) {
        pc_say(ui_tr("Wait a moment."), 1, frame);
        return 0;
    }
    seq = pcbox_request(kind, a, b, c, d);
    if (seq == 0) {
        pc_say(ui_tr("Wait a moment."), 1, frame);
        return 0;
    }
    if (pc_debug_on()) {
        fprintf(stderr, "pc: request %d (%d %d %d %d) at frame %u\n", kind, a, b, c, d, (unsigned)frame);
    }
    g_req_seq = seq;
    g_req_kind = kind;
    return 1;
}

static void pc_reset(void)
{
    g_focus = 0;
    g_sel = 0;
    g_hand = -1;
    g_hand_item = 0;
    g_press = -1;
    g_dragging = 0;
    g_ov = OV_NONE;
    g_msg[0] = g_msg_next[0] = '\0';
    g_req_seq = 0;

    g_give_slot = -1;
    g_vkey = 0;
    g_last_hover = -1;
}

/* ------------------------------------------------------------------ */
/* The hand                                                             */
/* ------------------------------------------------------------------ */

static void hand_clear(void)
{
    g_hand = -1;
    g_hand_item = 0;
    g_dragging = 0;
}

static void put_back(void)
{
    if (g_hand >= 0) {
        eidos_ui_sound(SE_CANCEL);
    }
    hand_clear();
}

/* Lift the Pokemon at a slot of the box shown (or the party), or its item. */
static void pick_up(int slot, int item, u32 frame)
{
    PcMon m;
    char buf[160];
    int code;

    if (!pc_mon(slot, box_of(slot), 0, &m)) {
        return;
    }
    if (item) {
        code = pcbox_check_item(slot, box_of(slot), 1);
        if (code != PCB_OK) {
            pc_say(code_text(buf, sizeof(buf), code, CTX_ITEM, mon_name(&m), pc_text(TXT_ITEM, (u32)m.item)), 1,
                   frame);
            return;
        }
    } else if (g_v.mode == PCB_MODE_TUCK_IN) {
        return;
    } else if (g_v.locked) {
        pc_say(prompt(buf, sizeof(buf), B10_LOCKED, "", ""), 1, frame);
        return;
    }
    eidos_ui_sound(SE_PICK);
    g_hand = slot;
    g_hand_box = box_of(slot);
    g_hand_item = item;
    g_hand_mon = m;
    g_msg[0] = '\0';
}

static int hand_here(int slot)
{
    return g_hand >= 0 && slot == g_hand && (slot >= SLOT_PARTY0 || g_hand_box == cur_box());
}

/* Put the hand down on a slot of the box shown, or into a box (slot < 0). */
static void put_down(int slot, int box, u32 frame)
{
    char buf[160];
    int code;

    if (g_hand < 0) {
        return;
    }
    if (g_hand_item) {
        PcMon t;

        if (slot < 0) {
            pcbox_set_current_box(box);         /* go there, still carrying */
            return;
        }
        if (hand_here(slot)) {
            put_back();
            return;
        }
        if (!pc_mon(slot, box_of(slot), 0, &t)) {
            pc_say(ui_tr("Only a Pokemon can hold it."), 1, frame);
            return;
        }
        code = pcbox_check_item(slot, box_of(slot), 0);
        if (code != PCB_OK) {
            pc_say(code_text(buf, sizeof(buf), code == PCB_NO_MAIL_TAKE ? PCB_NO_MAIL : code, CTX_ITEM,
                             mon_name(&t), ""), 1, frame);
            return;
        }
        snprintf(g_req_name, sizeof(g_req_name), "%s", mon_name(&t));
        snprintf(g_req_item, sizeof(g_req_item), "%s", pc_text(TXT_ITEM, (u32)g_hand_mon.item));
        g_req_slot = slot;
        g_req_box = box_of(slot);
        (void)send(PCB_REQ_ITEM_MOVE, g_hand, g_hand_box, slot, box_of(slot), frame);
        return;
    }
    if (slot >= 0 ? hand_here(slot) : (g_hand < SLOT_PARTY0 && box == g_hand_box)) {
        put_back();
        return;
    }
    code = slot >= 0 ? pcbox_check_move(g_hand, g_hand_box, slot, box_of(slot))
                     : pcbox_check_move(g_hand, g_hand_box, -1, box);
    if (code != PCB_OK) {
        pc_say(code_text(buf, sizeof(buf), code, CTX_MOVE, mon_name(&g_hand_mon), ""), 1, frame);
        return;
    }
    snprintf(g_req_name, sizeof(g_req_name), "%s", mon_name(&g_hand_mon));
    g_req_slot = slot;
    g_req_box = slot >= 0 ? box_of(slot) : box;
    (void)send(PCB_REQ_MOVE, g_hand, g_hand_box, slot, slot >= 0 ? box_of(slot) : box, frame);
}

/* ------------------------------------------------------------------ */
/* The lists: a Pokemon's menu, the item menu, the box menu, the       */
/* wallpapers, a question                                               */
/* ------------------------------------------------------------------ */

static void list_begin(const char *title, int slot, int box)
{
    g_list_n = 0;
    snprintf(g_list_title, sizeof(g_list_title), "%s", title);
    g_list_slot = slot;
    g_list_box = box;
    g_q = Q_NONE;
    g_list_x = g_list_y = -1;
}

static void list_add(const char *label, int act, int enabled)
{
    if (g_list_n < LIST_MAX) {
        snprintf(g_list_label[g_list_n], sizeof(g_list_label[0]), "%s", label);
        g_list_act[g_list_n] = act;
        g_list_en[g_list_n] = enabled;
        g_list_n++;
    }
}

static void list_open(void)
{
    int i;

    g_ov = OV_LIST;
    g_ov_cur = 0;
    for (i = 0; i < g_list_n; i++) {
        if (g_list_en[i]) {
            g_ov_cur = i;
            break;
        }
    }
}

/* The four buttons of a mode: the game's own words (bank 9) */
static int chip_act(int i)
{
    static const int k_main[4] = { LA_SUMMARY, LA_ITEM, LA_MARK, LA_RELEASE };

    if (i == 1 && g_v.mode == PCB_MODE_TUCK_IN) {
        return LA_TUCK_IN;
    }
    return k_main[i];
}

static const char *act_label(int act)
{
    switch (act) {
    case LA_SUMMARY:    return pc_text(TXT_BOX, B9_SUMMARY);
    case LA_ITEM:       return pc_text(TXT_BOX, B9_HELD_ITEMS);
    case LA_MARK:       return pc_text(TXT_BOX, B9_MARKING);
    case LA_RELEASE:    return pc_text(TXT_BOX, B9_RELEASE);
    case LA_TUCK_IN:    return pc_text(TXT_BOX, B9_TUCK_IN);
    case LA_CANCEL:     return pc_text(TXT_BOX, B9_CANCEL);
    case LA_SWITCH_BOX: return pc_text(TXT_BOX, B9_SWITCH_BOX);
    case LA_WALLPAPER:  return pc_text(TXT_BOX, B9_WALLPAPER);
    case LA_NAME:       return pc_text(TXT_BOX, B9_NAME);
    case LA_GIVE:       return pc_text(TXT_BOX, B9_GIVE);
    case LA_TAKE:       return pc_text(TXT_BOX, B9_BAG);
    case LA_ITEM_MOVE:  return pc_text(TXT_BOX, B9_MOVE);
    case LA_YES:        return ui_tr("YES");
    case LA_NO:         return ui_tr("NO");
    case LA_RESTORE:    return ui_tr("RESTORE");
    case LA_MORE:       return ui_tr("MORE");
    case LA_CONFIRM:    return ui_tr("CONFIRM");
    default:            return "";
    }
}

/* Whether an action can be chosen for the Pokemon at a slot of the box shown */
static int act_enabled(int act, int slot)
{
    PcMon m;

    if (act == LA_CANCEL || act == LA_SWITCH_BOX || act == LA_WALLPAPER || act == LA_NAME) {
        return 1;
    }
    if (slot < 0 || slot >= SLOT_COUNT || !pc_mon(slot, box_of(slot), 0, &m)) {
        return 0;
    }
    switch (act) {
    case LA_RELEASE:
        return g_v.mode != PCB_MODE_BATTLE_BOX && g_v.mode != PCB_MODE_TUCK_IN && g_v.mode != PCB_MODE_ITEMS;
    case LA_ITEM:
        return g_v.mode != PCB_MODE_TUCK_IN;
    case LA_TUCK_IN:
        return g_v.mode == PCB_MODE_TUCK_IN && slot < SLOT_PARTY0;
    default:
        return 1;
    }
}

static void open_menu(int slot)
{
    PcMon m;
    int i;

    if (slot < 0 || !pc_mon(slot, box_of(slot), 0, &m)) {
        return;
    }
    list_begin(mon_name(&m), slot, box_of(slot));
    for (i = 0; i < 4; i++) {
        int act = chip_act(i);

        if (act_enabled(act, slot)) {
            list_add(act_label(act), act, 1);
        }
    }
    if (g_v.mode <= PCB_MODE_MOVE && pcbox_egg(slot, box_of(slot))) {
        list_add(act_label(LA_RESTORE), LA_RESTORE, 1);
    }
    list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
    list_open();
}

/* The species that fit the Bad Egg, the most evolved first, from
 * g_egg_first: as many as the list holds, then MORE */
static void open_egg_list(int slot, int box)
{
    const u16 *fit;
    int n = pcbox_egg_fits(&fit), page = LIST_MAX - 2, i;

    if (g_egg_first >= n) {
        g_egg_first = 0;
    }
    list_begin(pc_text(TXT_PARTY, BP_CHOOSE), slot, box);
    for (i = g_egg_first; i < n && i < g_egg_first + page; i++) {
        list_add(pc_text(TXT_SPECIES, fit[i]), LA_MON0 + fit[i], 1);
    }
    if (n > page) {
        list_add(act_label(LA_MORE), LA_MORE, 1);
    }
    list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
    list_open();
}

static void open_item_menu(int slot, u32 frame)
{
    PcMon m;
    char buf[160];
    int hold, mail, take_ok, give_ok;

    if (!pc_mon(slot, box_of(slot), 0, &m)) {
        return;
    }
    hold = m.item > 0;
    mail = hold && pcbox_check_item(slot, box_of(slot), 1) == PCB_NO_MAIL_TAKE;
    take_ok = pcbox_check_item(slot, box_of(slot), 1);
    give_ok = pcbox_check_item(slot, box_of(slot), 0);
    if (!hold && give_ok != PCB_OK) {
        pc_say(code_text(buf, sizeof(buf), give_ok, CTX_ITEM, mon_name(&m), ""), 1, frame);
        return;
    }
    if (hold) {
        snprintf(buf, sizeof(buf), "%s", pc_text(TXT_ITEM, (u32)m.item));
    } else {
        prompt(buf, sizeof(buf), B10_CAN_HOLD, mon_name(&m), "");
    }
    list_begin(buf, slot, box_of(slot));
    list_add(act_label(LA_GIVE), LA_GIVE, !hold && give_ok == PCB_OK);
    list_add(act_label(LA_TAKE), LA_TAKE, hold && !mail && take_ok == PCB_OK);
    list_add(act_label(LA_ITEM_MOVE), LA_ITEM_MOVE, hold && !mail && take_ok == PCB_OK);
    list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
    list_open();
    (void)mail;
}

static void open_box_menu(void)
{
    char nm[48];

    box_title(cur_box(), nm, (int)sizeof(nm));
    list_begin(nm, -1, cur_box());
    list_add(act_label(LA_SWITCH_BOX), LA_SWITCH_BOX, 1);
    list_add(act_label(LA_WALLPAPER), LA_WALLPAPER, 1);
    list_add(act_label(LA_NAME), LA_NAME, 1);
    list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
    list_open();
}

static void open_wallpapers(void)
{
    int i, n = pcbox_wallpaper_count(), now = pcbox_wallpaper(cur_box());
    char t[160];

    list_begin(prompt(t, sizeof(t), B10_WALLPAPER, "", ""), -1, cur_box());
    for (i = 0; i < n; i++) {
        list_add(wallpaper_name(i), LA_WALL0 + i, 1);
    }
    list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
    list_open();
    g_ov_cur = now < n ? now : 0;
}

static void open_question(int q, const char *text, int slot, int box)
{
    list_begin(text, slot, box);
    list_add(act_label(LA_YES), LA_YES, 1);
    list_add(act_label(LA_NO), LA_NO, 1);
    g_q = q;
    list_open();
}

static void open_boxes(int place)
{
    g_ov = OV_BOXES;
    g_ov_cur = cur_box();
    g_boxes_place = place;
}

/* An action on the Pokemon at a slot of the box shown */
static void act_on(int act, int slot, u32 frame)
{
    PcMon m;
    char buf[160];
    int code, box = box_of(slot);

    if (!act_enabled(act, slot)) {
        return;
    }
    (void)pc_mon(slot, box, 0, &m);
    switch (act) {
    case LA_SUMMARY:
        eidos_ui_sound(SE_DECIDE);
        g_req_slot = slot;
        g_req_box = box;
        (void)send(PCB_REQ_SUMMARY, slot, box, 0, 0, frame);
        break;
    case LA_ITEM:
        eidos_ui_sound(SE_DECIDE);
        open_item_menu(slot, frame);
        break;
    case LA_MARK:
        eidos_ui_sound(SE_DECIDE);
        g_ov = OV_MARK;
        g_ov_cur = 0;
        g_list_slot = slot;
        g_list_box = box;
        break;
    case LA_RELEASE:
        code = pcbox_check_release(slot, box);
        if (code != PCB_OK) {
            pc_say(code_text(buf, sizeof(buf), code, CTX_RELEASE, mon_name(&m), ""), 1, frame);
            break;
        }
        eidos_ui_sound(SE_DECIDE);
        open_question(Q_RELEASE, prompt(buf, sizeof(buf), B10_RELEASE_Q, mon_name(&m), ""), slot, box);
        break;
    case LA_TUCK_IN:
        if (m.egg) {
            pc_say(prompt(buf, sizeof(buf), B10_EGG_SELECT, "", ""), 1, frame);
            break;
        }
        if (!pcbox_sleepy(slot, box)) {
            pc_say(prompt(buf, sizeof(buf), B10_NOT_SLEEPY, "", ""), 1, frame);
            break;
        }
        eidos_ui_sound(SE_DECIDE);
        open_question(Q_TUCK_IN, prompt(buf, sizeof(buf), B10_TUCK_Q, mon_name(&m), ""), slot, box);
        break;
    default:
        break;
    }
}

/* A list entry was chosen */
static void list_choose(int i, u32 frame)
{
    int act = i >= 0 && i < g_list_n ? g_list_act[i] : LA_CANCEL, slot = g_list_slot, box = g_list_box, q = g_q;
    PcMon m;

    if (i >= 0 && i < g_list_n && !g_list_en[i]) {
        eidos_ui_sound(SE_REFUSE);
        return;
    }
    g_ov = OV_NONE;
    (void)pc_mon(slot, box, 0, &m);
    if (act >= LA_MON0) {
        char t[160];

        /* (a wrong one cannot be taken back once the game is saved) */
        eidos_ui_sound(SE_DECIDE);
        g_egg_pick = act - LA_MON0;
        list_begin(pc_fmt(t, sizeof(t), pc_text(TXT_PARTY, BP_DO_WHAT), pc_text(TXT_SPECIES, (u32)g_egg_pick), ""),
                   slot, box);
        list_add(act_label(LA_CONFIRM), LA_CONFIRM, 1);
        list_add(act_label(LA_CANCEL), LA_CANCEL, 1);
        g_q = Q_EGG;
        list_open();
        return;
    }
    if (act >= LA_WALL0) {
        eidos_ui_sound(SE_DECIDE);
        (void)send(PCB_REQ_WALLPAPER, box, act - LA_WALL0, 0, 0, frame);
        return;
    }
    switch (act) {
    case LA_CANCEL:
    case LA_NO:
        eidos_ui_sound(SE_CANCEL);
        if (q == Q_EGG) {
            open_egg_list(slot, box);       /* a step back */
        }
        break;
    case LA_RESTORE:
        eidos_ui_sound(SE_DECIDE);
        g_req_slot = slot;
        g_req_box = box;
        g_egg_first = 0;
        (void)send(PCB_REQ_EGG_FITS, slot, box, 0, 0, frame);
        break;
    case LA_MORE:
        eidos_ui_sound(SE_DECIDE);
        g_egg_first += LIST_MAX - 2;
        open_egg_list(slot, box);
        break;
    case LA_CONFIRM:
        eidos_ui_sound(SE_DECIDE);
        g_req_slot = slot;
        g_req_box = box;
        snprintf(g_req_name, sizeof(g_req_name), "%s", pc_text(TXT_SPECIES, (u32)g_egg_pick));
        (void)send(PCB_REQ_EGG_AS, slot, box, g_egg_pick, 0, frame);
        break;
    case LA_YES:
        eidos_ui_sound(SE_DECIDE);
        snprintf(g_req_name, sizeof(g_req_name), "%s", mon_name(&m));
        g_req_slot = slot;
        g_req_box = box;
        if (q == Q_RELEASE) {
            (void)send(PCB_REQ_RELEASE, slot, box, 0, 0, frame);
        } else if (q == Q_TUCK_IN) {
            (void)send(PCB_REQ_TUCK_IN, slot, box, 0, 0, frame);
        }
        break;
    case LA_SWITCH_BOX:
        eidos_ui_sound(SE_DECIDE);
        open_boxes(0);
        break;
    case LA_WALLPAPER:
        eidos_ui_sound(SE_DECIDE);
        open_wallpapers();
        break;
    case LA_NAME:
        eidos_ui_sound(SE_DECIDE);
        (void)send(PCB_REQ_NAME, box, 0, 0, 0, frame);
        break;
    case LA_GIVE:
        eidos_ui_sound(SE_DECIDE);
        g_give_slot = slot;
        g_give_box = box;
        g_give_before = m.item;
        (void)send(PCB_REQ_ITEM_GIVE, slot, box, 0, 0, frame);
        break;
    case LA_TAKE:
        eidos_ui_sound(SE_DECIDE);
        snprintf(g_req_item, sizeof(g_req_item), "%s", pc_text(TXT_ITEM, (u32)m.item));
        snprintf(g_req_name, sizeof(g_req_name), "%s", mon_name(&m));
        (void)send(PCB_REQ_ITEM_TAKE, slot, box, 0, 0, frame);
        break;
    case LA_ITEM_MOVE:
        pick_up(slot, 1, frame);
        break;
    default:
        act_on(act, slot, frame);
        break;
    }
}

/* ------------------------------------------------------------------ */
/* Answers from the box program                                         */
/* ------------------------------------------------------------------ */

static void poll_answers(u32 frame)
{
    char buf[160], buf2[160];
    int code;

    /* a new opening of the box starts the screen afresh: nothing in hand,
     * no menu, no request of the last visit */
    if (g_v.session != g_session_seen) {
        pc_reset();
        g_session_seen = g_v.session;
        g_subs_seen = g_v.subs_done;
    }
    if (g_msg_next[0] != '\0' && frame >= g_msg_next_at) {
        snprintf(g_msg, sizeof(g_msg), "%s", g_msg_next);
        g_msg_until = frame + 200;
        g_msg_bad = 0;
        g_msg_next[0] = '\0';
    }
    /* back from the game's own screen (the summary, the bag, the name
     * entry): the program counts the ones that ended, as this recipe does
     * not run while one is up */
    if (g_v.subs_done != g_subs_seen && !g_v.sub) {
        g_subs_seen = g_v.subs_done;
        if (g_give_slot >= 0) {
            PcMon m;

            if (pc_mon(g_give_slot, g_give_box, 0, &m) && m.item > 0 && m.item != g_give_before) {
                eidos_ui_sound(SE_PUT);
                pc_say(prompt(buf, sizeof(buf), B10_HELD, mon_name(&m), pc_text(TXT_ITEM, (u32)m.item)), 0, frame);
            }
            g_give_slot = -1;
        }
        if (g_v.summary_pos >= 0 && g_v.summary_pos < SLOT_COUNT) {
            g_focus = g_sel = g_v.summary_pos;
        }
    }
    if (g_req_seq == 0 || g_v.done_seq != g_req_seq) {
        return;
    }
    g_req_seq = 0;
    code = g_v.done_code;
    if (pc_debug_on()) {
        fprintf(stderr, "pc: request %d answered %d at frame %u\n", g_req_kind, code, (unsigned)frame);
    }
    switch (g_req_kind) {
    case PCB_REQ_MOVE:
        if (code == PCB_OK) {
            eidos_ui_sound(SE_PUT);
            if (g_req_slot >= SLOT_PARTY0 && g_hand < SLOT_PARTY0) {
                snprintf(buf, sizeof(buf), ui_trf("%s joins the party."), g_req_name);
            } else {
                snprintf(buf, sizeof(buf), ui_trf("%s is stored."), g_req_name);
            }
            pc_say(buf, 0, frame);
            if (g_req_slot >= 0) {
                g_focus = g_sel = g_req_slot;
            }
            hand_clear();
        } else {
            pc_say(code_text(buf, sizeof(buf), code, CTX_MOVE, g_req_name, ""), 1, frame);
        }
        break;
    case PCB_REQ_ITEM_MOVE:
        if (code == PCB_OK) {
            eidos_ui_sound(SE_PUT);
            pc_say(prompt(buf, sizeof(buf), B10_HELD, g_req_name, g_req_item), 0, frame);
            g_focus = g_sel = g_req_slot;
            hand_clear();
        } else {
            pc_say(code_text(buf, sizeof(buf), code, CTX_ITEM, g_req_name, g_req_item), 1, frame);
        }
        break;
    case PCB_REQ_ITEM_TAKE:
        if (code == PCB_OK) {
            eidos_ui_sound(SE_PUT);
            pc_say(prompt(buf, sizeof(buf), B10_TOOK, g_req_name, g_req_item), 0, frame);
        } else {
            pc_say(code_text(buf, sizeof(buf), code, CTX_ITEM, g_req_name, g_req_item), 1, frame);
        }
        break;
    case PCB_REQ_RELEASE:
        if (code == PCB_OK) {
            pc_say2(prompt(buf, sizeof(buf), B10_RELEASED, g_req_name, ""),
                    prompt(buf2, sizeof(buf2), B10_BYE, g_req_name, ""), frame);
        } else {
            pc_say(code_text(buf, sizeof(buf), code, CTX_RELEASE, g_req_name, ""), 1, frame);
        }
        break;
    case PCB_REQ_EGG_FITS:
        if (code == PCB_OK) {
            open_egg_list(g_req_slot, g_req_box);
        } else {
            eidos_ui_sound(SE_REFUSE);
            pc_say(pc_text(TXT_PARTY, 0x51), 1, frame);     /* It won't have any effect. */
        }
        break;
    case PCB_REQ_EGG_AS:
        if (code == PCB_OK) {
            eidos_ui_cry((u32)g_egg_pick);
            pc_say(pc_fmt(buf, sizeof(buf), pc_text(TXT_PARTY, BP_HEALTHY), g_req_name, ""), 0, frame);
        } else {
            eidos_ui_sound(SE_REFUSE);
        }
        break;
    case PCB_REQ_TUCK_IN:
    case PCB_REQ_SUMMARY:
    case PCB_REQ_ITEM_GIVE:
        if (code != PCB_OK) {
            pc_say(code_text(buf, sizeof(buf), code, CTX_ITEM, g_req_name, ""), 1, frame);
            g_give_slot = -1;
        }
        break;
    default:
        break;
    }
}

/* ------------------------------------------------------------------ */
/* The mouse                                                            */
/* ------------------------------------------------------------------ */

typedef struct PcMouse {
    int x, y;               /* canvas pixels, -1 outside                  */
    int down, pressed;
    int up;                 /* the button went up (a click or a drop)     */
    int right;
    int wheel;
} PcMouse;

/*
 * EIDOS_PC_DRAG="frame:x1:y1:x2:y2:frames[,...]" (window pixels) scripts drags
 * for checks: the button goes down at x1,y1 on `frame`, moves in a line to
 * x2,y2 and goes up `frames` later.  The real mouse (or EIDOS_UI_MOUSE) is
 * used otherwise.
 */
static void pc_get_mouse(const EidosUiFrame *in, int k, int cw, int ch, PcMouse *m)
{
    static int loaded, have;
    static unsigned long d[8][6];
    int i, mx = -1, my = -1;
    EidosUiRect all;

    memset(m, 0, sizeof(*m));
    if (!loaded) {
        const char *s = getenv("EIDOS_PC_DRAG");

        loaded = 1;
        while (s != NULL && have < 8 &&
               sscanf(s, "%lu:%lu:%lu:%lu:%lu:%lu", &d[have][0], &d[have][1], &d[have][2],
                      &d[have][3], &d[have][4], &d[have][5]) == 6) {
            have++;
            s = strchr(s, ',');
            s = s != NULL ? s + 1 : NULL;
        }
    }
    for (i = 0; i < have; i++) {
        unsigned long sf = d[i][0], sd = d[i][5];

        if (in->frame >= sf && in->frame <= sf + sd) {
            unsigned long t = in->frame - sf;
            long x = (long)d[i][1] + ((long)d[i][3] - (long)d[i][1]) * (long)t / (long)(sd ? sd : 1);
            long y = (long)d[i][2] + ((long)d[i][4] - (long)d[i][2]) * (long)t / (long)(sd ? sd : 1);

            m->x = (int)(x / k);
            m->y = (int)(y / k);
            m->down = in->frame < sf + sd;
            m->pressed = in->frame == sf;
            m->up = in->frame == sf + sd;
            return;
        }
    }
    {
        /* the interface layer's own pointer: the mouse, a finger, or a
         * test script, alike */
        int pr = 0, rl = 0;

        m->down = eidos_ui_pointer(&mx, &my, &pr, &rl);
        m->pressed = pr;
        (void)eidos_ui_mouse_pos(&mx, &my);
        m->x = mx;
        m->y = my;
        all.x = 0;
        all.y = 0;
        all.w = cw;
        all.h = ch;
        m->up = rl || (eidos_ui_hit(all) & EIDOS_UI_CLICK) != 0;
    }
    m->right = eidos_ui_right_click();
    m->wheel = in->mouse.wheel;
}

/* ------------------------------------------------------------------ */
/* The keys' focus                                                      */
/* ------------------------------------------------------------------ */

/*
 * One step of the focus, over every control: the party column, the grid,
 * the box header above it, the strip under it, the four buttons beside it.
 */
static void pc_nav(int key)
{
    const PcLay *l = &g_l;
    int f = g_focus, limit = g_v.box_limit > 0 ? g_v.box_limit : 24;
    int pips = l->show_strip ? (limit < 24 ? limit : 24) : 0;

    if (f >= 0 && f < SLOT_PARTY0) {
        int r = f / 6, c = f % 6;

        if (key == BW_KEY_UP) {
            f = r > 0 ? f - 6 : (c < 2 ? FOC_BOX_PREV : c < 4 ? FOC_BOX_NAME : FOC_BOX_NEXT);
        } else if (key == BW_KEY_DOWN) {
            f = r < 4 ? f + 6 : pips > 0 ? FOC_PIP0 + clampi(cur_box() / 12 * 12 + c * 2, 0, pips - 1) : f;
        } else if (key == BW_KEY_LEFT) {
            f = c > 0 ? f - 1 : SLOT_PARTY0 + r;
        } else if (key == BW_KEY_RIGHT) {
            f = c < 5 ? f + 1 : FOC_CHIP0 + (r < 3 ? 0 : 2);
        }
    } else if (f >= SLOT_PARTY0 && f < SLOT_COUNT) {
        int p = f - SLOT_PARTY0;

        if (key == BW_KEY_UP) {
            f = p > 0 ? f - 1 : FOC_BOX_PREV;
        } else if (key == BW_KEY_DOWN && p < 5) {
            f++;
        } else if (key == BW_KEY_RIGHT) {
            f = (p < 5 ? p : 4) * 6;
        }
    } else if (f >= FOC_BOX_PREV && f <= FOC_BOX_NEXT) {
        if (key == BW_KEY_LEFT) {
            f = f > FOC_BOX_PREV ? f - 1 : SLOT_PARTY0;
        } else if (key == BW_KEY_RIGHT) {
            f = f < FOC_BOX_NEXT ? f + 1 : FOC_CHIP0;
        } else if (key == BW_KEY_DOWN) {
            f = f == FOC_BOX_PREV ? 0 : f == FOC_BOX_NAME ? 2 : 5;
        }
    } else if (f >= FOC_CHIP0 && f < FOC_CHIP0 + 4) {
        int ci = f - FOC_CHIP0;

        if (key == BW_KEY_LEFT) {
            f = ci % 2 == 1 ? f - 1 : (ci < 2 ? 2 * 6 + 5 : 4 * 6 + 5);
        } else if (key == BW_KEY_RIGHT && ci % 2 == 0) {
            f++;
        } else if (key == BW_KEY_DOWN && ci < 2) {
            f += 2;
        } else if (key == BW_KEY_UP) {
            f = ci >= 2 ? f - 2 : FOC_BOX_NEXT;
        }
    } else if (f >= FOC_PIP0 && f < FOC_PIP0 + 24) {
        int i = f - FOC_PIP0;

        if (key == BW_KEY_LEFT && i > 0) {
            f--;
        } else if (key == BW_KEY_RIGHT && i + 1 < pips) {
            f++;
        } else if (key == BW_KEY_UP) {
            f = i >= 12 ? f - 12 : 4 * 6 + clampi((i % 12) / 2, 0, 5);
        } else if (key == BW_KEY_DOWN && i + 12 < pips) {
            f += 12;
        }
    }
    g_focus = f;
    if (f >= 0 && f < SLOT_COUNT) {
        g_sel = f;
    }
}

static int focus_slot(void)
{
    return g_focus >= 0 && g_focus < SLOT_COUNT ? g_focus : -1;
}

/* ------------------------------------------------------------------ */
/* The footer: the hints are buttons                                    */
/* ------------------------------------------------------------------ */

static void pc_hints(EidosUiCtx *c, int y, int w, const char *const *pairs, const u32 *keys, int n,
                     const PcMouse *m)
{
    int i, x = 6, gap = 10, total = 0;

    for (i = 0; i < n; i++) {
        int kw = ui_keycap_w(pairs[2 * i]);

        total += (kw < 13 ? 13 : kw) + 4 + ui_text_w(ui_tr(pairs[2 * i + 1]), UI_FONT_SMALL) + gap;
    }
    if (n > 1 && x + total - gap > w) {
        gap -= (x + total - gap - w + n - 2) / (n - 1);
        gap = gap < 3 ? 3 : gap;
    }
    if (!ui_hint_ground(c, 0, y, w, 17)) {
        ui_fill(c, 0, y, w, 17, UI_BODY2, 235);
        ui_fill(c, 0, y, w, 1, UI_EDGE, 255);
    }
    for (i = 0; i < n; i++) {
        const char *key = pairs[2 * i], *what = ui_tr(pairs[2 * i + 1]);
        int kw = ui_keycap_w(key), aw = ui_text_w(what, UI_FONT_SMALL), rw;

        if (kw < 13) {
            kw = 13;
        }
        if (x + kw + 4 + aw > w - 2) {
            break;
        }
        rw = kw + 4 + aw + 4;
        if (m->x >= 0 && in_rect(m->x, m->y, x - 2, y, rw, 17)) {
            ui_fill(c, x - 2, y + 1, rw, 15, UI_EDGE, 255);
            if (m->up && keys[i] != 0) {
                g_vkey |= keys[i];
            }
        }
        ui_keycap(c, x, y + 2, key);
        x += kw + 4;
        x = ui_text(c, x, y + 2 + ui_text_y(13, UI_FONT_SMALL), what, UI_LIGHT, UI_EDGE,
                    UI_FONT_SMALL, 1) + gap;
    }
}

/* ------------------------------------------------------------------ */
/* The overlays' places                                                 */
/* ------------------------------------------------------------------ */

static void boxes_geom(const PcLay *l, int limit, int *x, int *y, int *w, int *h, int *cols,
                       int *mw, int *mh)
{
    int rows;

    *cols = 6;
    rows = (limit + *cols - 1) / *cols;
    *w = l->cw - 60 > 340 ? 340 : l->cw - 60;
    *x = (l->cw - *w) / 2;
    *y = 34;
    *h = l->ch - 70;
    *mw = (*w - 16 - (*cols - 1) * 4) / *cols;
    *mh = (*h - 34 - (rows - 1) * 4) / (rows > 0 ? rows : 1);
    if (*mh > 40) {
        *mh = 40;
    }
}

/* The list overlay: a column of rows, two columns when long (the
 * wallpapers); centred, or beside the slot or button it is about. */
static void list_geom(const PcLay *l, int *x, int *y, int *w, int *bh, int *cols, int *rows)
{
    int i, lw = ui_text_w(g_list_title, UI_FONT_LARGE) + 16;

    *bh = 16;
    *cols = g_list_n > 16 ? 3 : g_list_n > 8 ? 2 : 1;
    *rows = (g_list_n + *cols - 1) / *cols;
    for (i = 0; i < g_list_n; i++) {
        int tw = ui_text_w(g_list_label[i], UI_FONT_LARGE) + 18;

        if (tw * *cols + 4 > lw) {
            lw = tw * *cols + 4;
        }
    }
    *w = clampi(lw, 96, l->cw - 24);
    *x = (l->cw - *w) / 2;
    *y = clampi((l->hint_y - (*rows * (*bh + 2) + 26)) / 2, 20, l->hint_y - 40);
    if (g_list_x >= 0) {
        *x = clampi(g_list_x, 6, l->cw - *w - 6);
        *y = clampi(g_list_y, 20, l->hint_y - (*rows * (*bh + 2) + 26) - 4);
    }
}

/* ------------------------------------------------------------------ */
/* The recipe                                                           */
/* ------------------------------------------------------------------ */

static int pc_match(void)
{
    pcbox_view(&g_v);
    return g_v.active && !g_v.sub;
}

static void pc_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    PcLay *l = &g_l;
    PcMon mon[SLOT_COUNT], det;
    PcMouse mouse;
    PcBoxHead hd;
    int cw = c->canvas->w, ch = c->canvas->h, k = c->canvas->k;
    int i, hover = -1, hover_pip = -1, limit, frame = (int)in->frame, mouse_in, mouse_live;
    int over_prev = 0, over_next = 0, over_name = 0, hover_chip = -1, items = 0, keys_on, busy;
    int ov_start = g_ov;            /* a panel opened this frame takes no click until the next */
    u32 keys, vk, f = in->frame;
    char boxname[48], line[160];

    view->mode = EIDOS_VIEW_WORLD;
    view->world_screen = 0;
    view->zoom = 1.0f;
    view->blur = 1;
    view->hold_world = 1;     /* an app: the field is not running */
    view->hide_2d = 1;
    pcbox_view(&g_v);
    poll_answers(f);
    items = g_v.mode == PCB_MODE_ITEMS;
    busy = g_req_seq != 0;
    pc_layout(l, cw, ch, ui_bar_h(c));
    if (pc_debug_on()) {
        /* where the controls are, in canvas pixels, for scripted pointers */
        static int said_w, said_h, said_px;

        if (said_w != cw || said_h != ch || said_px != l->pw) {
            int cx, cy, cwid;

            said_w = cw;
            said_h = ch;
            said_px = l->pw;
            (void)chip_geom(l, 0, &cx, &cy, &cwid);
            fprintf(stderr, "pc: layout canvas %d %d party %d %d %d %d %d grid %d %d %d head %d %d %d "
                    "chips %d %d %d 16 strip %d %d\n", cw, ch, l->px, l->py, l->pw, l->row_h, l->row_gap,
                    l->gx, l->gy, l->pitch, l->bx + 6, l->bw - 12, l->head_y, cx, cy, cwid,
                    l->show_strip ? l->strip_y : -1, pip_w(l));
        }
    }
    pc_get_mouse(in, k, cw, ch, &mouse);
    {
        /* a press is the button going down, however the frame reports it */
        static int was_down;

        if (mouse.down && !was_down) {
            mouse.pressed = 1;
        }
        was_down = mouse.down;
    }
    head_geom(l, &hd);
    limit = g_v.box_limit > 0 ? g_v.box_limit : 24;
    mouse_in = mouse.x >= 0 && mouse.y >= 0;
    /* the keys used last: the pointer resting over the screen marks nothing
     * until it moves or clicks again (nor a finger that has lifted) */
    mouse_live = mouse_in && (eidos_ui_hover_live() || mouse.pressed || mouse.down || mouse.up);
    /* (a press, a hold or a release is the pointer's own, even right after
     * the keys: a finger's tap has no hover before it) */

    vk = g_vkey;
    g_vkey = 0;
    keys = eidos_ui_keys_pressed() | vk;
    eidos_ui_take_keys(BW_KEY_GAME);
    if (busy) {
        keys = 0;
    }

    /* what is under the pointer */
    if (mouse_live && g_ov == OV_NONE) {
        hover = pc_slot_at(l, mouse.x, mouse.y);
        hover_pip = pc_pip_at(l, limit, mouse.x, mouse.y);
        over_prev = in_rect(mouse.x, mouse.y, hd.hx, hd.hy, 16, 18);
        over_next = in_rect(mouse.x, mouse.y, hd.hx + hd.hw - 16, hd.hy, 16, 18);
        over_name = in_rect(mouse.x, mouse.y, hd.hx + 19, hd.hy, hd.hw - 38, 18);
        for (i = 0; i < 4; i++) {
            int cx, cy, cwid, chh = chip_geom(l, i, &cx, &cy, &cwid);

            if (in_rect(mouse.x, mouse.y, cx, cy, cwid, chh)) {
                hover_chip = i;
            }
        }
        /* several devices at once share one cursor: the pointer moving onto
         * a control puts the keys' focus there (a key pressed next starts
         * from it), not the selection, which only a click or a key step
         * changes */
        {
            static int last_over = -1;
            int over = hover >= 0 ? hover : hover_pip >= 0 ? FOC_PIP0 + hover_pip : over_prev ? FOC_BOX_PREV
                     : over_next ? FOC_BOX_NEXT : over_name ? FOC_BOX_NAME : hover_chip >= 0 ? FOC_CHIP0 + hover_chip : -1;

            if (over >= 0 && over != last_over) {
                g_focus = over;
            }
            last_over = over;
        }
    }

    /* the pointer: a click selects, a click on the selection picks up, a
     * drag carries at once */
    if (g_ov == OV_NONE && !busy) {
        if (mouse.right && mouse_in) {
            if (g_hand >= 0) {
                put_back();
            } else if (hover >= 0) {
                g_focus = g_sel = hover;
                open_menu(hover);
                g_list_x = mouse.x + 4;
                g_list_y = mouse.y;
            }
        }
        if (mouse.wheel != 0 && mouse_in && in_rect(mouse.x, mouse.y, l->bx, l->by, l->bw, l->bh) &&
            f >= g_wheel_at + 12) {
            g_wheel_at = f;
            pcbox_set_current_box((cur_box() + (mouse.wheel > 0 ? limit - 1 : 1)) % limit);
            eidos_ui_sound(SE_CURSOR);
        }
        if (mouse.pressed) {
            g_press = -1;
            if (hover >= 0 && g_hand < 0 && pc_mon(hover, box_of(hover), 0, &det)) {
                g_press = hover;
                g_press_x = mouse.x;
                g_press_y = mouse.y;
            }
        }
        if (mouse.down && g_press >= 0 && !g_dragging && g_hand < 0) {
            int dx = mouse.x - g_press_x, dy = mouse.y - g_press_y;

            if (dx * dx + dy * dy >= 16) {
                g_focus = g_sel = g_press;
                pick_up(g_press, items, f);
                g_dragging = g_hand >= 0;
            }
        }
        /* carried over an arrow: the boxes turn */
        if (g_hand >= 0 && g_dragging && (over_prev || over_next) && f >= g_step_at + 30) {
            g_step_at = f;
            pcbox_set_current_box((cur_box() + (over_prev ? limit - 1 : 1)) % limit);
            eidos_ui_sound(SE_CURSOR);
        }
        if (mouse.up) {
            if (g_dragging) {
                g_dragging = 0;
                if (hover >= 0) {
                    put_down(hover, 0, f);
                } else if (hover_pip >= 0) {
                    put_down(-1, hover_pip, f);
                } else if (!over_prev && !over_next) {
                    put_back();
                }
            } else if (mouse_in) {
                if (over_prev || over_next) {
                    pcbox_set_current_box((cur_box() + (over_prev ? limit - 1 : 1)) % limit);
                    eidos_ui_sound(SE_CURSOR);
                    g_focus = over_prev ? FOC_BOX_PREV : FOC_BOX_NEXT;
                } else if (over_name && g_hand < 0) {
                    g_focus = FOC_BOX_NAME;
                    eidos_ui_sound(SE_DECIDE);
                    open_box_menu();
                } else if (over_name) {
                    open_boxes(1);
                } else if (hover_chip >= 0) {
                    g_focus = FOC_CHIP0 + hover_chip;
                    if (g_hand < 0) {
                        act_on(chip_act(hover_chip), g_sel, f);
                    }
                } else if (hover_pip >= 0) {
                    if (g_hand >= 0 && !g_hand_item) {
                        put_down(-1, hover_pip, f);
                    } else {
                        pcbox_set_current_box(hover_pip);
                        eidos_ui_sound(SE_CURSOR);
                    }
                } else if (hover >= 0) {
                    if (g_hand >= 0) {
                        put_down(hover, 0, f);
                    } else if (g_sel == hover && g_focus == hover && pc_mon(hover, box_of(hover), 0, &det)) {
                        if (g_v.mode == PCB_MODE_TUCK_IN) {
                            act_on(LA_TUCK_IN, hover, f);
                        } else {
                            pick_up(hover, items, f);
                        }
                    } else {
                        g_focus = g_sel = hover;
                        eidos_ui_sound(SE_CURSOR);
                    }
                } else if (g_hand >= 0 && in_rect(mouse.x, mouse.y, l->px, l->y0, cw, l->y1 - l->y0)) {
                    put_back();
                }
            }
            g_press = -1;
        }
    }
    if (g_hand < 0) {
        g_dragging = 0;
    }

    /* the keys */
    {
        int was_ov = g_ov, was_cur = g_ov_cur, was_focus = g_focus;

        if (g_ov == OV_BOXES) {
            int step = 0;

            if (keys & BW_KEY_LEFT) { step = -1; }
            if (keys & BW_KEY_RIGHT) { step = 1; }
            if (keys & BW_KEY_UP) { step = -6; }
            if (keys & BW_KEY_DOWN) { step = 6; }
            if (step != 0 && g_ov_cur + step >= 0 && g_ov_cur + step < limit) {
                g_ov_cur += step;
            }
            if (keys & BW_KEY_A) {
                g_ov = OV_NONE;
                if (g_hand >= 0 && g_boxes_place && !g_hand_item) {
                    put_down(-1, g_ov_cur, f);
                } else {
                    pcbox_set_current_box(g_ov_cur);
                }
            } else if (keys & (BW_KEY_B | BW_KEY_SELECT)) {
                g_ov = OV_NONE;
            }
        } else if (g_ov == OV_LIST) {
            int cols = g_list_n > 16 ? 3 : g_list_n > 8 ? 2 : 1, rows = (g_list_n + cols - 1) / cols;

            if ((keys & BW_KEY_UP) && g_ov_cur % rows > 0) { g_ov_cur--; }
            if ((keys & BW_KEY_DOWN) && g_ov_cur % rows < rows - 1 && g_ov_cur + 1 < g_list_n) { g_ov_cur++; }
            if ((keys & BW_KEY_LEFT) && g_ov_cur >= rows) { g_ov_cur -= rows; }
            if ((keys & BW_KEY_RIGHT) && g_ov_cur + rows < g_list_n) { g_ov_cur += rows; }
            if (keys & BW_KEY_A) {
                list_choose(g_ov_cur, f);
            } else if (keys & (BW_KEY_B | BW_KEY_X)) {
                g_ov = OV_NONE;
                if (g_q == Q_NONE) {
                    eidos_ui_sound(SE_CANCEL);
                } else {
                    list_choose(-1, f);
                }
            }
        } else if (g_ov == OV_MARK) {
            if ((keys & BW_KEY_LEFT) && g_ov_cur > 0) { g_ov_cur--; }
            if ((keys & BW_KEY_RIGHT) && g_ov_cur < 6) { g_ov_cur++; }
            if (keys & BW_KEY_A) {
                if (g_ov_cur == 6) {
                    g_ov = OV_NONE;
                } else {
                    (void)send(PCB_REQ_MARK, g_list_slot, g_list_box,
                               (int)pcbox_mon_value(g_list_slot, g_list_box, 0x0B) ^ (1 << g_ov_cur), 0, f);
                }
            } else if (keys & (BW_KEY_B | BW_KEY_X)) {
                g_ov = OV_NONE;
            }
        } else if (keys != 0) {
            int dir = (keys & BW_KEY_UP) ? BW_KEY_UP : (keys & BW_KEY_DOWN) ? BW_KEY_DOWN
                    : (keys & BW_KEY_LEFT) ? BW_KEY_LEFT : (keys & BW_KEY_RIGHT) ? BW_KEY_RIGHT : 0;

            if (keys & BW_KEY_L) {
                pcbox_set_current_box((cur_box() + limit - 1) % limit);
            }
            if (keys & BW_KEY_R) {
                pcbox_set_current_box((cur_box() + 1) % limit);
            }
            if (keys & BW_KEY_SELECT) {
                open_boxes(g_hand >= 0);
            }
            if ((keys & BW_KEY_X) && g_hand < 0) {
                if (focus_slot() >= 0 && pc_mon(focus_slot(), box_of(focus_slot()), 0, &det)) {
                    open_menu(focus_slot());
                } else if (g_focus >= FOC_BOX_PREV && g_focus <= FOC_BOX_NEXT) {
                    open_box_menu();
                }
            }
            if ((keys & BW_KEY_Y) && g_hand < 0 && g_sel >= 0) {
                act_on(LA_SUMMARY, g_sel, f);
            }
            if (dir != 0) {
                pc_nav(dir);
            }
            if (keys & BW_KEY_A) {
                int s = focus_slot();

                if (s >= 0) {
                    if (g_hand >= 0) {
                        put_down(s, 0, f);
                    } else if (g_v.mode == PCB_MODE_TUCK_IN) {
                        act_on(LA_TUCK_IN, s, f);
                    } else if (pc_mon(s, box_of(s), 0, &det)) {
                        pick_up(s, items, f);
                    }
                } else if (g_focus == FOC_BOX_PREV || g_focus == FOC_BOX_NEXT) {
                    pcbox_set_current_box((cur_box() + (g_focus == FOC_BOX_PREV ? limit - 1 : 1)) % limit);
                } else if (g_focus == FOC_BOX_NAME) {
                    if (g_hand >= 0) {
                        open_boxes(1);
                    } else {
                        open_box_menu();
                    }
                } else if (g_focus >= FOC_CHIP0 && g_focus < FOC_CHIP0 + 4 && g_hand < 0) {
                    act_on(chip_act(g_focus - FOC_CHIP0), g_sel, f);
                } else if (g_focus >= FOC_PIP0 && g_focus < FOC_PIP0 + 24) {
                    if (g_hand >= 0 && !g_hand_item) {
                        put_down(-1, g_focus - FOC_PIP0, f);
                    } else {
                        pcbox_set_current_box(g_focus - FOC_PIP0);
                    }
                }
            }
            if (keys & BW_KEY_B) {
                if (g_hand >= 0) {
                    put_back();
                } else {
                    eidos_ui_sound(SE_CANCEL);
                    (void)send(PCB_REQ_LEAVE, 0, 0, 0, 0, f);
                }
            }
        }
        /* the keys' sounds: a panel opening or taking a choice, closing,
         * the cursor moving in it or on the screen */
        if (keys != 0) {
            if (g_ov != was_ov) {
                if (g_ov != OV_NONE) {
                    eidos_ui_sound(SE_DECIDE);
                }
            } else if (g_ov != OV_NONE && g_ov_cur != was_cur) {
                eidos_ui_sound(SE_CURSOR);
            } else if (g_focus != was_focus || (keys & (BW_KEY_L | BW_KEY_R))) {
                eidos_ui_sound(SE_CURSOR);
            }
        }
    }
    /* the pointer onto another slot: the cursor sound, as a key step */
    if (hover >= 0 && hover != g_last_hover) {
        eidos_ui_sound(SE_CURSOR);
    }
    g_last_hover = hover;

    /* ------------------------------ drawing ------------------------------ */
    keys_on = eidos_ui_keys_lit() && g_ov == OV_NONE;
    box_title(cur_box(), boxname, (int)sizeof(boxname));
    {
        int fx = 0, fy = 0, fw = cw, fh = ch - ui_bar_h(c);

        (void)ui_app_window(c, "pc", &fx, &fy, &fw, &fh);
    }
    ui_header(c, 6, 5, cw - 12, ui_tr("POKEMON STORAGE"),
              g_v.mode >= 0 && g_v.mode <= 5 ? pc_text(TXT_PROMPT, (u32)(B10_TITLE0 + g_v.mode)) : "", NULL, UI_SKY);
    {
        int carry_from_box = g_hand >= 0 && g_hand < SLOT_PARTY0 && cur_box() == g_hand_box;
        int tgt = hover >= 0 ? hover : (!mouse_in || eidos_ui_keys_lit()) ? focus_slot() : -1;
        int ds = hover >= 0 ? hover : g_sel;
        int tgt_bad = 0;
        const char *carry = NULL;

        /* what the hand would do over its target, and whether it may */
        if (g_hand >= 0) {
            int code = PCB_OK;
            PcMon t;

            memset(&t, 0, sizeof(t));
            if (tgt >= 0) {
                (void)pc_mon(tgt, box_of(tgt), 0, &t);
            }
            if (g_hand_item) {
                const char *it = pc_text(TXT_ITEM, (u32)g_hand_mon.item);

                if (tgt < 0 || hand_here(tgt)) {
                    snprintf(line, sizeof(line), ui_trf("Carrying %s."), it);
                } else if (!t.exists) {
                    snprintf(line, sizeof(line), "%s", ui_tr("Only a Pokemon can hold it."));
                    tgt_bad = 1;
                } else if ((code = pcbox_check_item(tgt, box_of(tgt), 0)) != PCB_OK) {
                    code_text(line, sizeof(line), code == PCB_NO_MAIL_TAKE ? PCB_NO_MAIL : code, CTX_ITEM,
                              mon_name(&t), "");
                    tgt_bad = 1;
                } else if (t.item > 0) {
                    snprintf(line, sizeof(line), ui_trf("%s will swap with %s's %s."), it, mon_name(&t),
                             pc_text(TXT_ITEM, (u32)t.item));
                } else {
                    snprintf(line, sizeof(line), ui_trf("%s will hold %s."), mon_name(&t), it);
                }
            } else if (hover_pip >= 0 || (g_ov == OV_BOXES && g_boxes_place)) {
                int bx = hover_pip >= 0 ? hover_pip : g_ov_cur;

                code = bx == g_hand_box && g_hand < SLOT_PARTY0 ? PCB_OK : pcbox_check_move(g_hand, g_hand_box, -1, bx);
                if (code != PCB_OK) {
                    code_text(line, sizeof(line), code, CTX_MOVE, mon_name(&g_hand_mon), "");
                    tgt_bad = 1;
                } else {
                    snprintf(line, sizeof(line), ui_trf("Carrying %s."), mon_name(&g_hand_mon));
                }
            } else if (tgt >= 0 && !hand_here(tgt)) {
                code = pcbox_check_move(g_hand, g_hand_box, tgt, box_of(tgt));
                if (code != PCB_OK) {
                    code_text(line, sizeof(line), code, CTX_MOVE, mon_name(&g_hand_mon), "");
                    tgt_bad = 1;
                } else if (t.exists) {
                    snprintf(line, sizeof(line), ui_trf("%s will swap with %s."), mon_name(&g_hand_mon), mon_name(&t));
                } else {
                    snprintf(line, sizeof(line), ui_trf("%s goes there."), mon_name(&g_hand_mon));
                }
            } else {
                snprintf(line, sizeof(line), ui_trf("Carrying %s."), mon_name(&g_hand_mon));
            }
            carry = line;
        }

        /* the party */
        for (i = 0; i < 6; i++) {
            int slot = SLOT_PARTY0 + i, y = pc_row_y(l, i);

            (void)pc_mon(slot, 0, 0, &mon[slot]);
            party_chip(c, l->px, y, l->pw, l->row_h, i, &mon[slot], g_sel == slot && g_hand < 0,
                       hover == slot, g_hand == slot && !g_hand_item, frame);
            if (mon[slot].exists && mon[slot].item > 0 && !(g_hand == slot && g_hand_item)) {
                item_dot(c, l->px + 26, y + l->row_h / 2 + 4);
            }
            if (g_hand >= 0 && tgt == slot) {
                ui_cursor_corners(c, l->px - 1, y - 1, l->pw + 2, l->row_h + 2, tgt_bad ? UI_HP_R : UI_LIME);
            } else if (keys_on && g_focus == slot) {
                ui_cursor_corners(c, l->px - 1, y - 1, l->pw + 2, l->row_h + 2, UI_CYAN);
            }
        }

        /* the box */
        {
            int fx = l->bx, fy = l->by, fw = l->bw, fh = l->bh;

            if (!ui_app_window(c, "pc-box", &fx, &fy, &fw, &fh)) {
                ui_panel(c, l->bx, l->by, l->bw, l->bh, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_SKY, 225);
            }
        }
        {
            char cnt[24];

            ui_panel(c, hd.hx, hd.hy, 16, 18, UI_CUT_TL | UI_CUT_BR, 3,
                     over_prev || (keys_on && g_focus == FOC_BOX_PREV) ? UI_NAVY2 : UI_NAVY, UI_SKY, 255);
            draw_chevron(c, hd.hx + 5, hd.hy + 4, -1);
            ui_panel(c, hd.hx + hd.hw - 16, hd.hy, 16, 18, UI_CUT_TL | UI_CUT_BR, 3,
                     over_next || (keys_on && g_focus == FOC_BOX_NEXT) ? UI_NAVY2 : UI_NAVY, UI_SKY, 255);
            draw_chevron(c, hd.hx + hd.hw - 16 + 5, hd.hy + 4, 1);
            ui_panel(c, hd.hx + 19, hd.hy, hd.hw - 38, 18, UI_CUT_TL | UI_CUT_BR, 3,
                     over_name || (keys_on && g_focus == FOC_BOX_NAME) ? UI_WHITE : UI_LIGHT, UI_GREY, 255);
            ui_text(c, hd.hx + 24, hd.hy + ui_text_y(18, UI_FONT_LARGE), boxname, UI_INK, -1, UI_FONT_LARGE, 1);
            snprintf(cnt, sizeof(cnt), "%d/30", pcbox_box_count(cur_box()));
            ui_text(c, hd.hx + hd.hw - 19 - 5 - ui_text_w(cnt, UI_FONT_SMALL),
                    hd.hy + ui_text_y(18, UI_FONT_SMALL), cnt, 0x404040u, -1, UI_FONT_SMALL, 1);
            if (keys_on && g_focus >= FOC_BOX_PREV && g_focus <= FOC_BOX_NEXT) {
                int fx = g_focus == FOC_BOX_PREV ? hd.hx : g_focus == FOC_BOX_NEXT ? hd.hx + hd.hw - 16 : hd.hx + 19;
                int fw = g_focus == FOC_BOX_NAME ? hd.hw - 38 : 16;

                ui_cursor_corners(c, fx - 1, hd.hy - 1, fw + 2, 20, UI_CYAN);
            }
        }
        for (i = 0; i < 30; i++) {
            int cx = l->gx + (i % 6) * l->pitch, cy = l->gy + (i / 6) * l->pitch, p = l->pitch;
            int hide = carry_from_box && g_hand == i, hide_mon = hide && !g_hand_item;
            const UiImage *ic;

            (void)pc_mon(i, cur_box(), 0, &mon[i]);
            draw_cell(c, cx, cy, p, hover == i, g_sel == i && g_hand < 0);
            if (!mon[i].exists && ui_theme_active_has_frame() == 0) {
                ui_ellipse(c, cx + p / 2 - 5, cy + p / 2 - 5, 9, 9, UI_NONE, 0x0B3A62u, 255);
            }
            ic = icon_of(&mon[i], (frame / 24) & 1);
            if (ic != NULL && !hide_mon) {
                ui_image(c, cx + (p - 2 - ic->w) / 2, cy + (p - 2 - ic->h) / 2 - 1, ic, 1);
            } else if (mon[i].egg && !hide_mon) {
                ui_text(c, cx + 3, cy + p / 2 - 6, ui_tr("Egg"), UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
            }
            if (mon[i].exists && mon[i].item > 0 && !(hide && g_hand_item)) {
                item_dot(c, cx + p - 10, cy + p - 10);
            }
            if (g_hand >= 0 && tgt == i) {
                ui_cursor_corners(c, cx - 1, cy - 1, p, p, tgt_bad ? UI_HP_R : UI_LIME);
            } else if (keys_on && g_focus == i) {
                ui_cursor_corners(c, cx - 1, cy - 1, p, p, UI_CYAN);
            } else if (!keys_on && g_sel == i && g_hand < 0 && g_ov == OV_NONE) {
                ui_cursor_corners(c, cx - 1, cy - 1, p, p, UI_SKY);
            }
        }
        if (l->show_strip) {
            int pw = pip_w(l);

            /* every box, as a gauge of how full it is (yellow when full);
             * the box on show is outlined */
            for (i = 0; i < limit && i < 24; i++) {
                int x = l->gx + (i % 12) * pw, yy = l->strip_y + (i / 12) * 9, n = pcbox_box_count(i);
                int fw = n > 0 ? 1 + (pw - 4) * (n > 30 ? 30 : n) / 30 : 0;

                ui_fill(c, x, yy, pw - 1, 7, i == cur_box() ? 0x0E3A5Cu : 0x08243Eu, 255);
                if (fw > 0) {
                    ui_fill(c, x + 1, yy + 1, fw, 5, n >= 30 ? UI_HP_Y : UI_CYAN2, 255);
                }
                if (i == cur_box()) {
                    rect_outline(c, x - 1, yy - 1, pw + 1, 9, UI_WHITE, 255);
                }
                if ((i == hover_pip && g_hand >= 0) || (keys_on && g_focus == FOC_PIP0 + i)) {
                    rect_outline(c, x - 1, yy - 1, pw + 1, 9, keys_on && g_hand < 0 ? UI_CYAN : tgt_bad ? UI_HP_R : UI_LIME,
                                 255);
                }
            }
        }
        /* the message line */
        if (carry != NULL && g_ov == OV_NONE) {
            msg_line(c, l->bx + 6, l->msg_y, l->bw - 12, carry, tgt_bad ? UI_HP_R : UI_WHITE);
        } else if (g_msg[0] != '\0' && f < g_msg_until) {
            msg_line(c, l->bx + 6, l->msg_y, l->bw - 12, g_msg, g_msg_bad ? UI_HP_R : UI_WHITE);
        } else {
            msg_line(c, l->bx + 6, l->msg_y, l->bw - 12, "", UI_WHITE);
        }

        /* the details: the Pokemon under the pointer, else the selection */
        if (ds >= 0 && ds < SLOT_COUNT) {
            (void)pc_mon(ds, box_of(ds), 1, &det);
        } else {
            memset(&det, 0, sizeof(det));
        }
        details_panel(c, l->dx, l->y0, l->dw, l->dh, &det, frame);
        for (i = 0; i < 4; i++) {
            int cx, cy, cwid, chh = chip_geom(l, i, &cx, &cy, &cwid);
            int en = g_hand < 0 && act_enabled(chip_act(i), g_sel);

            chip(c, cx, cy, cwid, chh, act_label(chip_act(i)), hover_chip == i && en, en);
            if (keys_on && g_focus == FOC_CHIP0 + i) {
                ui_cursor_corners(c, cx - 1, cy - 1, cwid + 2, chh + 2, UI_CYAN);
            }
        }

        /* the hand follows the pointer, or sits on its target */
        if (g_hand >= 0) {
            int hx = mouse.x, hy = mouse.y;

            if (!g_dragging || !mouse_in) {
                if (tgt >= 0 && tgt < SLOT_PARTY0) {
                    hx = l->gx + (tgt % 6) * l->pitch + l->pitch / 2;
                    hy = l->gy + (tgt / 6) * l->pitch + l->pitch / 2 - 2;
                } else if (tgt >= SLOT_PARTY0) {
                    hx = l->px + l->pw - 22;
                    hy = pc_row_y(l, tgt - SLOT_PARTY0) + l->row_h / 2;
                } else {
                    hx = l->gx + 3 * l->pitch;
                    hy = l->gy + 2 * l->pitch;
                }
            }
            ghost(c, hx, hy, &g_hand_mon, g_hand_item, frame);
        }
    }

    /* the overlays (the click that opened one is not a click in it) */
    if (g_ov != ov_start) {
        mouse.up = 0;
    }
    if (g_ov == OV_BOXES) {
        int x, y, bw, bh, cols, mw, mh;

        boxes_geom(l, limit, &x, &y, &bw, &bh, &cols, &mw, &mh);
        ui_fill(c, 0, 0, cw, ch - ui_bar_h(c), 0x000000u, 150);
        ui_panel(c, x, y, bw, bh, UI_CUT_TL | UI_CUT_BR, 8, UI_BODY, UI_SKY, 250);
        ui_text(c, x + 8, y + 5, prompt(line, sizeof(line), g_hand >= 0 && g_boxes_place ? B10_PLACE : B10_JUMP, "", ""),
                UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        for (i = 0; i < limit; i++) {
            int tx = x + 8 + (i % cols) * (mw + 4), ty = y + 26 + (i / cols) * (mh + 4);
            int hov = mouse_in && in_rect(mouse.x, mouse.y, tx, ty, mw, mh);
            char nm[48];

            box_title(i, nm, (int)sizeof(nm));
            if (hov && eidos_ui_hover_live()) {
                g_ov_cur = i;
            }
            if (hov && mouse.up) {
                g_ov = OV_NONE;
                if (g_hand >= 0 && g_boxes_place && !g_hand_item) {
                    put_down(-1, i, f);
                } else {
                    pcbox_set_current_box(i);
                    eidos_ui_sound(SE_DECIDE);
                }
            }
            mini_box(c, tx, ty, mw, mh, nm, pcbox_box_count(i), i == cur_box(), i == g_ov_cur, hov);
        }
        if (g_hand >= 0) {
            ghost(c, x + bw - 20, y + 14, &g_hand_mon, g_hand_item, frame);
        }
        if (mouse.up && mouse_in && g_ov == OV_BOXES && !in_rect(mouse.x, mouse.y, x, y, bw, bh)) {
            g_ov = OV_NONE;
            eidos_ui_sound(SE_CANCEL);
        }
    } else if (g_ov == OV_LIST) {
        int x, y, w, bh, cols, rows, cwid;

        list_geom(l, &x, &y, &w, &bh, &cols, &rows);
        cwid = (w - 8 - (cols - 1) * 4) / cols;
        ui_fill(c, 0, 0, cw, ch - ui_bar_h(c), 0x000000u, 150);
        ui_panel(c, x - 4, y - 4, w + 8, rows * (bh + 2) + 30, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_SKY, 250);
        ui_text(c, x + 4, y + 2, g_list_title, UI_WHITE, UI_EDGE,
                ui_text_w(g_list_title, UI_FONT_LARGE) <= w - 8 ? UI_FONT_LARGE : UI_FONT_SMALL, 1);
        for (i = 0; i < g_list_n; i++) {
            int rx = x + 4 + (i / rows) * (cwid + 4), ry = y + 22 + (i % rows) * (bh + 2);
            int hov = mouse_in && in_rect(mouse.x, mouse.y, rx, ry, cwid, bh);

            if (hov && eidos_ui_hover_live()) {
                g_ov_cur = i;
            }
            ui_row(c, rx, ry, cwid, bh, i == g_ov_cur, hov, &UI_THEME_PARTY);
            ui_row_label(c, rx, ry + ui_text_y(bh, UI_FONT_LARGE), g_list_label[i], i == g_ov_cur || hov,
                         g_list_en[i], UI_FONT_LARGE);
            if (g_list_act[i] >= LA_WALL0 && g_list_act[i] - LA_WALL0 == pcbox_wallpaper(g_list_box)) {
                ui_text(c, rx + cwid - 12, ry + ui_text_y(bh, UI_FONT_LARGE), "*", UI_CYAN, UI_EDGE, UI_FONT_LARGE, 1);
            }
            if (hov && mouse.up) {
                list_choose(i, f);
                break;
            }
        }
        if (mouse.up && mouse_in && g_ov == OV_LIST &&
            !in_rect(mouse.x, mouse.y, x - 4, y - 4, w + 8, rows * (bh + 2) + 30)) {
            g_ov = OV_NONE;
            if (g_q != Q_NONE) {
                list_choose(-1, f);
            } else {
                eidos_ui_sound(SE_CANCEL);
            }
        }
    } else if (g_ov == OV_MARK) {
        static const char *const nm[6] = { "Circle", "Triangle", "Square", "Heart", "Star", "Diamond" };
        int marks = (int)pcbox_mon_value(g_list_slot, g_list_box, 0x0B);
        int mw = 7 * 20 + 12, mh = 56, mx, my;

        mx = clampi(cw / 2 - mw / 2, 0, cw - mw);
        my = clampi(l->gy + 2 * l->pitch - 8, 20, l->hint_y - mh - 4);
        ui_fill(c, 0, 0, cw, ch - ui_bar_h(c), 0x000000u, 150);
        ui_panel(c, mx, my, mw, mh, UI_CUT_TL | UI_CUT_BR, 6, UI_BODY, UI_SKY, 250);
        ui_text(c, mx + 6, my + 3, pc_text(TXT_BOX, B9_MARKING), UI_WHITE, UI_EDGE, UI_FONT_LARGE, 1);
        for (i = 0; i < 7; i++) {
            int on = i < 6 && ((marks >> i) & 1), bx = mx + 6 + i * 20;
            int hov = mouse_in && in_rect(mouse.x, mouse.y, bx, my + 20, 18, 18);

            if (hov && eidos_ui_hover_live()) {
                g_ov_cur = i;
            }
            ui_panel(c, bx, my + 20, 18, 18, UI_CUT_TL | UI_CUT_BR, 3, on ? UI_CYAN2 : UI_BODY2,
                     i == g_ov_cur ? UI_CYAN_EDGE : UI_EDGE, 255);
            if (i < 6) {
                mark_shape(c, bx + 5, my + 25, i, on ? UI_WHITE : UI_EDGE2);
            } else {
                ui_text(c, bx + 5, my + 22, "x", UI_WHITE, UI_EDGE, UI_FONT_SMALL, 1);
            }
            if (hov && mouse.up) {
                if (i == 6) {
                    g_ov = OV_NONE;
                    eidos_ui_sound(SE_CANCEL);
                } else {
                    eidos_ui_sound(SE_DECIDE);
                    (void)send(PCB_REQ_MARK, g_list_slot, g_list_box, marks ^ (1 << i), 0, f);
                }
            }
        }
        ui_text(c, mx + 6, my + 41, g_ov_cur < 6 ? ui_tr(nm[g_ov_cur]) : pc_text(TXT_BOX, B9_CANCEL),
                UI_GREY, UI_EDGE, UI_FONT_SMALL, 1);
        if (mouse.up && mouse_in && g_ov == OV_MARK && !in_rect(mouse.x, mouse.y, mx, my, mw, mh)) {
            g_ov = OV_NONE;
        }
    }

    /* the footer */
    {
        static const char *const h_main[] = { "A", "Pick up", "B", "Leave", "X", "Menu", "Y", "Summary",
                                              "L", "Prev", "R", "Next", "SELECT", "Boxes" };
        static const u32 k_main[] = { BW_KEY_A, BW_KEY_B, BW_KEY_X, BW_KEY_Y, BW_KEY_L, BW_KEY_R, BW_KEY_SELECT };
        static const char *const h_items[] = { "A", "Move item", "B", "Leave", "X", "Menu", "Y", "Summary",
                                               "L", "Prev", "R", "Next", "SELECT", "Boxes" };
        static const char *const h_tuck[] = { "A", "Tuck in", "B", "Leave", "X", "Menu", "Y", "Summary",
                                              "L", "Prev", "R", "Next", "SELECT", "Boxes" };
        static const char *const h_carry[] = { "A", "Put down", "B", "Put back", "L", "Prev", "R", "Next",
                                               "SELECT", "Boxes" };
        static const u32 k_carry[] = { BW_KEY_A, BW_KEY_B, BW_KEY_L, BW_KEY_R, BW_KEY_SELECT };
        static const char *const h_ov[] = { "A", "Choose", "B", "Close" };
        static const u32 k_ov[] = { BW_KEY_A, BW_KEY_B };

        if (g_ov != OV_NONE) {
            pc_hints(c, l->hint_y, cw, h_ov, k_ov, 2, &mouse);
        } else if (g_hand >= 0) {
            pc_hints(c, l->hint_y, cw, h_carry, k_carry, 5, &mouse);
        } else {
            pc_hints(c, l->hint_y, cw, items ? h_items : g_v.mode == PCB_MODE_TUCK_IN ? h_tuck : h_main, k_main, 7,
                     &mouse);
        }
    }
}

static const EidosUiRecipe recipe_pc = {
    "pc", pc_match, pc_run, pc_reset, 1
};

const EidosUiRecipe *const ui_recipes_pc[] = { &recipe_pc };
const u32 ui_recipes_pc_count = 1;
