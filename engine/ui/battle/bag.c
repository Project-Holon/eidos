/*
 * engine/ui/battle/bag.c -- the battle's Bag (overlay 197).
 */

#include "battle.h"

typedef struct BagV {
    u8 *p;
    int page;               /* 0 pockets, 1 list, 2 confirm               */
    int pocket;
    int cursor;             /* the game's cursor entry                    */
    int scroll;             /* page number of the list                    */
    int slot;               /* slot of the chosen item (0..5)             */
    int pages;              /* number of list pages of this pocket        */
    int count[4];
    int key_item, key_slot;
} BagV;

static void bag_read(u8 *p, BagV *v)
{
    u8 *menu = rdp(p, 0);
    u8 *cm = rdp(p, 0x144);
    int i;

    memset(v, 0, sizeof(*v));
    v->p = p;
    v->page = p[0x532];
    v->pocket = p[0x533] & 3;
    v->cursor = gptr_ok(cm) ? cm[0x0D] : 0;
    if (gptr_ok(menu)) {
        v->scroll = rds16(menu, 0x38 + 2 * (u32)v->pocket);
        v->slot = rds16(menu, 0x30 + 2 * (u32)v->pocket);
    }
    v->pages = p[0x539 + v->pocket] + 1;
    for (i = 0; i < 4; i++) {
        v->count[i] = p[0x535 + i];
    }
    v->key_item = (int)rd16(p, 0x540);
    v->key_slot = p[0x542] & 3;
}

static int bag_item(const BagV *v, int pocket, int n, int *qty)
{
    u32 off;

    if (n < 0 || n >= 36) {
        return 0;
    }
    off = 0x150 + (u32)((pocket * 36 + n) * 4);
    if (qty != NULL) {
        *qty = (int)rd16(v->p, off + 2);
    }
    return (int)rd16(v->p, off);
}

static int bag_qty_of(const BagV *v, int pocket, int item)
{
    int n, q;

    for (n = 0; n < 36; n++) {
        if (bag_item(v, pocket, n, &q) == item) {
            return q;
        }
    }
    return 0;
}

static int bag_match(void)
{
    Bt b;

    return bt_read(&b) && b.bag != NULL;
}

/* What stands between a pocket name's two words: nothing after a hyphen
 * (German ends the first word with one: "KP-/AP-" "ERHOLUNG"). */
static const char *word_gap(const char *first)
{
    size_t n = strlen(first);

    return n > 0 && first[n - 1] == '-' ? "" : " ";
}

/* The game's two words of a pocket's name as one. */
static const char *two_words(char *buf, int cap, u32 i1, const char *f1, u32 i2, const char *f2)
{
    char a[40], d[40];
    const char *w1 = label(MSG_BAG_UI, i1, f1, a, sizeof(a));
    const char *w2 = label(MSG_BAG_UI, i2, f2, d, sizeof(d));

    if (snprintf(buf, (size_t)cap, "%s%s%s", w1, word_gap(w1), w2) >= cap) {
        buf[cap - 1] = '\0';     /* cut to the buffer; the text stays terminated */
    }
    return buf;
}

static const char *pocket_name(int pocket, char *buf, int cap);

/* A pocket's name on two lines: the game's two words for the first two
 * pockets, the others broken at the space nearest their middle (l2 empty
 * when the name is one word). */
static void pocket_lines(int pocket, char *l1, char *l2, int cap)
{
    char a[40], whole[64];
    const char *nm;
    int n, i, best = -1;

    l1[0] = l2[0] = '\0';
    if (pocket == 0 || pocket == 1) {
        snprintf(l1, (size_t)cap, "%s", label(MSG_BAG_UI, pocket == 0 ? 22 : 24, pocket == 0 ? "HP/PP" : "STATUS", a, sizeof(a)));
        snprintf(l2, (size_t)cap, "%s", label(MSG_BAG_UI, pocket == 0 ? 23 : 25, "RESTORE", a, sizeof(a)));
        return;
    }
    nm = pocket_name(pocket, whole, sizeof(whole));
    n = (int)strlen(nm);
    for (i = 1; i < n - 1; i++) {
        if (nm[i] == ' ' && (best < 0 || abs(2 * i - n) < abs(2 * best - n))) {
            best = i;
        }
    }
    if (best < 0) {
        snprintf(l1, (size_t)cap, "%s", nm);
        return;
    }
    snprintf(l1, (size_t)cap, "%.*s", best, nm);
    snprintf(l2, (size_t)cap, "%s", nm + best + 1);
}

static const char *pocket_name(int pocket, char *buf, int cap)
{
    switch (pocket) {
    case 0:
        return two_words(buf, cap, 22, "HP/PP", 23, "RESTORE");
    case 1:
        return two_words(buf, cap, 24, "STATUS", 25, "RESTORE");
    case 2:
        return label(MSG_BAG_UI, 26, "POK\xC3\x89 BALLS", buf, cap);
    default:
        return label(MSG_BAG_UI, 27, "BATTLE ITEMS", buf, cap);
    }
}

static int pocket_icon_item(int pocket)
{
    static const int items[4] = { 17, 18, 4, 57 };     /* POTION, ANTIDOTE, POKE BALL, X ATTACK */

    return items[pocket & 3];
}

static u32 bag_sig(const BagV *v)
{
    return (3u << 24) | ((u32)v->page << 16) | ((u32)v->pocket << 12) | ((u32)(v->scroll & 15) << 8) |
           ((u32)(v->p[0x530]) & 0xFFu);
}

/* ---- a theme's pocket page (UiThemeOps.bag_pocket_page) ---- */

static int g_bag_hist[4];           /* the last items used in battle, newest first (the port's own list) */
static int g_bag_pick;              /* an item of that list being fetched: its pocket, its page, its place */
static u32 g_bag_pick_since;
static int g_bag_shown;             /* the place of the list whose words a theme's page shows */
/* The themed whole battle page keeps its pocket focus outside the game cursor. */
static struct {
    u32 frame;
    int row, item;
} g_full_pocket;
static const int k_pocket_order[4] = { 0, 2, 1, 3 };

static int g_bagp_cur, g_bagp_back; /* the interface's cursor on a theme's page (0-3 pockets, 4-7 list, 8 BACK) */
static u32 g_bagp_frame, g_bagp_seen;

/* Where an item is: its pocket and its place in it; its count (0: none left). */
static int bag_find(const BagV *v, int item, int *pocket, int *index)
{
    int pk, n, q;

    for (pk = 0; pk < 4; pk++) {
        for (n = 0; n < 36; n++) {
            if (bag_item(v, pk, n, &q) == item && q > 0) {
                *pocket = pk;
                *index = n;
                return q;
            }
        }
    }
    return 0;
}

static void bag_hist_note(int item)
{
    int i, at = 3;

    if (item == 0 || g_bag_hist[0] == item) {
        return;
    }
    for (i = 0; i < 4; i++) {
        if (g_bag_hist[i] == item) {
            at = i;
        }
    }
    for (i = at; i > 0; i--) {
        g_bag_hist[i] = g_bag_hist[i - 1];
    }
    g_bag_hist[0] = item;
}

/* A theme's pocket page: what its own cursor is on.  -1: the page is not up
 * (the game's cursor counts), 0 pocket *which, 1 item *which, 2 BACK.
 * position, when supplied, is the displayed row (zero based), or -1. */
int bt_bag_theme_focus(int *which, int *position)
{
    const UiThemeOps *t = ui_theme_active();
    int kind = t != NULL ? t->bag_pocket_page : 0;
    Bt b;
    BagV v;
    int i, n = 0, pk, at;

    *which = 0;
    if (position != NULL) {
        *position = -1;
    }
    if (!bt_read(&b) || b.bag == NULL) {
        return -1;
    }
    if (UI_THEME_PAGE(battle_bag) && !ui_theme_pages()->battle_lists
        && g_full_pocket.frame != 0u && bw_input_frame_number() - g_full_pocket.frame <= 2u) {
        if (g_full_pocket.row < 4) {
            *which = k_pocket_order[g_full_pocket.row];
            if (position != NULL) {
                *position = g_full_pocket.row;
            }
            return 0;
        }
        *which = g_full_pocket.item;
        return 1;
    }
    if ((kind != 1 && kind != 2) || bw_input_frame_number() - g_bagp_seen > 2u) {
        return -1;
    }
    if (g_bagp_cur < 4) {
        *which = kind == 2 ? k_pocket_order[g_bagp_cur] : g_bagp_cur;
        return 0;
    }
    if (g_bagp_cur == 8) {
        return 2;
    }
    bag_read(b.bag, &v);
    if (kind == 2) {
        *which = v.key_item;
        return 1;
    }
    for (i = 0; i < 4; i++) {
        if (g_bag_hist[i] != 0 && bag_find(&v, g_bag_hist[i], &pk, &at) > 0 && n++ == g_bagp_cur - 4) {
            *which = g_bag_hist[i];
        }
    }
    return 1;
}

static int bag_pockets_theme(EidosUiCtx *c, const EidosUiFrame *in, const BagV *v, u32 sig, int ix, int iy, int iw,
                             int ih, const int *pocket_x, const int *pocket_y)
{
    int kind = ui_theme_active() != NULL ? ui_theme_active()->bag_pocket_page : 0;
    int i, n_hist = 0, hist[4], hq[4], usable = v->key_item != 0;
    u32 pressed = eidos_ui_keys_pressed();
    char buf[64], name[48], cnt[16];
    int act = -1;                       /* what A or a click chose this frame */
    EidosUiRect r[8];

    if (kind != 1 && kind != 2) {
        return 0;
    }
    if (in->frame - g_bagp_frame > 2u) {
        g_bagp_cur = 0;                 /* the page opens on the first pocket */
    }
    g_bagp_frame = in->frame;
    g_bagp_seen = bw_input_frame_number();
    memset(r, 0, sizeof r);
    if (kind == 1) {
        int ph = (ih - 3 * 5) / 4, cwid = iw * 47 / 100, lx = ix + cwid + 8, lw = iw - cwid - 8, lh = ih - 24;

        for (i = 0; i < 4; i++) {
            int pk, at;

            if (g_bag_hist[i] != 0 && (hq[n_hist] = bag_find(v, g_bag_hist[i], &pk, &at)) > 0) {
                hist[n_hist++] = g_bag_hist[i];
            }
        }
        for (i = 0; i < 4; i++) {
            r[i].x = ix;
            r[i].y = iy + i * (ph + 5);
            r[i].w = cwid;
            r[i].h = ph;
        }
        for (i = 0; i < n_hist; i++) {
            r[4 + i].x = lx + 5;
            r[4 + i].y = iy + 18 + i * 34;
            r[4 + i].w = lw - 10;
            r[4 + i].h = 30;
        }
        /* the keys: up and down in a column, left and right between the two, down from the list to BACK */
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
        if (g_bagp_cur < 4) {
            g_bagp_cur += (pressed & BW_KEY_DOWN) && g_bagp_cur < 3 ? 1 : (pressed & BW_KEY_UP) && g_bagp_cur > 0 ? -1 : 0;
            if (pressed & BW_KEY_RIGHT) {
                g_bagp_cur = n_hist > 0 ? 4 + (g_bagp_cur < n_hist ? g_bagp_cur : n_hist - 1) : 8;
            }
        } else if (g_bagp_cur < 8) {
            if (pressed & BW_KEY_LEFT) {
                g_bagp_cur -= 4;
            } else if (pressed & BW_KEY_DOWN) {
                g_bagp_cur = g_bagp_cur - 4 < n_hist - 1 ? g_bagp_cur + 1 : 8;
            } else if ((pressed & BW_KEY_UP) && g_bagp_cur > 4) {
                g_bagp_cur--;
            }
            if (g_bagp_cur < 8 && g_bagp_cur - 4 >= n_hist) {
                g_bagp_cur = n_hist > 0 ? 4 + n_hist - 1 : 0;
            }
        } else if (pressed & (BW_KEY_UP | BW_KEY_LEFT)) {
            g_bagp_cur = (pressed & BW_KEY_UP) && n_hist > 0 ? 4 + n_hist - 1 : 3;
        }
        for (i = 0; i < 4 + n_hist; i++) {
            int st = hit(c, r[i].x, r[i].y, r[i].w, r[i].h);

            if (st & EIDOS_UI_HOVER) {
                g_bagp_cur = i;
            }
            if (st & EIDOS_UI_CLICK) {
                act = i;
            }
        }
        if ((pressed & BW_KEY_A) && act < 0) {
            act = g_bagp_cur;
        }
        for (i = 0; i < 4; i++) {
            int sel = g_bagp_cur == i;
            const UiImage *icon = ui_item_icon((u16)pocket_icon_item(i));

            ui_panel(c, r[i].x, r[i].y, r[i].w, r[i].h, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            if (icon != NULL) {
                ui_image(c, r[i].x + 8, r[i].y + (ph - icon->h) / 2, icon, 1);
            }
            ui_text(c, r[i].x + 40, r[i].y + ui_text_y(ph, UI_FONT_LARGE), pocket_name(i, buf, sizeof(buf)), UI_WHITE,
                    UI_RED2, UI_FONT_LARGE, 1);
            put_num(cnt, sizeof(cnt), v->count[i]);
            ui_text(c, r[i].x + cwid - 10 - ui_text_w(cnt, UI_FONT_SMALL), r[i].y + ui_text_y(ph, UI_FONT_SMALL), cnt,
                    UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
        }
        ui_panel(c, lx, iy, lw, lh, UI_CUT_TL | UI_CUT_BR, 6, 0x3C0A1Au, UI_RED, 255);
        ui_text(c, lx + 8, iy + 4, label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)), UI_PINK, UI_RED2,
                UI_FONT_SMALL, 1);
        for (i = 0; i < n_hist; i++) {
            const EidosUiRect *q = &r[4 + i];
            const UiImage *icon = ui_item_icon((u16)hist[i]);
            int sel = g_bagp_cur == 4 + i;
            char qty[24];

            ui_panel(c, q->x, q->y, q->w, q->h, UI_CUT_TL | UI_CUT_BR, 4, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            if (icon != NULL) {
                ui_image(c, q->x + 6, q->y + (q->h - icon->h) / 2, icon, 1);
            }
            item_name(hist[i], name, sizeof(name));
            ui_text(c, q->x + 34, q->y + ui_text_y(q->h, UI_FONT_LARGE), name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            snprintf(qty, sizeof(qty), "\xC3\x97%d", hq[i]);
            ui_text(c, q->x + q->w - 8 - ui_text_w(qty, UI_FONT_LARGE), q->y + ui_text_y(q->h, UI_FONT_LARGE), qty,
                    UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
        }
        if (n_hist == 0) {
            const char *none = ui_tr("No item used yet");

            ui_text(c, lx + (lw - ui_text_w(none, UI_FONT_LARGE)) / 2, iy + ui_text_y(lh, UI_FONT_LARGE), none, UI_GREY,
                    UI_RED2, UI_FONT_LARGE, 1);
        }
        if (act >= 4 && act < 4 + n_hist) {
            if (hist[act - 4] == v->key_item) {
                bt_tap_request(107, 171, sig, in->frame);      /* the game's own last item */
            } else {
                g_bag_pick = hist[act - 4];
                g_bag_pick_since = in->frame;
            }
        }
    } else {
        /* one row of four leaning plates, no gaps; under it the last item, leaning too */
        static const int of_row[4] = { 0, 2, 1, 3 };
        int ph = ih - 72 - 26, lean = ph / 5, pw = (iw - lean) / 4, row_font = UI_FONT_LARGE, two = 0;
        char ln1[4][40], ln2[4][40];

        /* one type for the four names.  Every name on one line in the large
         * type when they fit; else the names on two lines (the DS's pocket
         * buttons have them so), in the largest type every line fits in */
        for (i = 0; i < 4; i++) {
            pocket_lines(i, ln1[i], ln2[i], 40);
            if (ui_text_w(pocket_name(i, buf, sizeof(buf)), UI_FONT_LARGE) > pw - 6) {
                two = 1;
            }
        }
        for (i = 0; two && i < 4; i++) {
            while (row_font != UI_FONT_SMALL
                   && (ui_text_w(ln1[i], row_font) > pw - 6 || ui_text_w(ln2[i], row_font) > pw - 6)) {
                row_font = row_font == UI_FONT_LARGE ? UI_FONT_MEDIUM : UI_FONT_SMALL;
            }
        }

        for (i = 0; i < 4; i++) {
            r[i].x = ix + i * pw;
            r[i].y = iy;
            r[i].w = pw;
            r[i].h = ph;
        }
        r[4].x = ix;
        r[4].y = iy + ph + 6;
        r[4].w = iw - 80;
        r[4].h = ih - ph - 6 - 4;
        eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
        if (g_bagp_cur < 4) {
            g_bagp_cur += (pressed & BW_KEY_RIGHT) && g_bagp_cur < 3 ? 1 : (pressed & BW_KEY_LEFT) && g_bagp_cur > 0 ? -1 : 0;
            if (pressed & BW_KEY_DOWN) {
                g_bagp_cur = usable ? 4 : 8;
            }
        } else if (g_bagp_cur == 4) {
            g_bagp_cur = (pressed & BW_KEY_UP) ? 0 : (pressed & BW_KEY_RIGHT) ? 8 : 4;
        } else if (pressed & (BW_KEY_UP | BW_KEY_LEFT)) {
            g_bagp_cur = (pressed & BW_KEY_LEFT) && usable ? 4 : 3;
        }
        for (i = 0; i < 5; i++) {
            int st = hit(c, r[i].x + (i < 4 ? lean / 2 : 0), r[i].y, r[i].w, r[i].h);

            if ((st & EIDOS_UI_HOVER) && (i < 4 || usable)) {
                g_bagp_cur = i;
            }
            if ((st & EIDOS_UI_CLICK) && (i < 4 || usable)) {
                act = i;
            }
        }
        if ((pressed & BW_KEY_A) && act < 0) {
            act = g_bagp_cur;
        }
        for (i = 0; i < 5; i++) {
            UiPart plate = { r[i], g_bagp_cur == i, 0, 0, 0 };
            int ln, mid;
            u32 ink;

            (void)ui_part(c, "bag-plate", &plate);
            ln = plate.lean;            /* the plate's lean, as the theme drew it */
            ink = plate.light ? 0x181818u : 0xF8F8F8u;
            mid = r[i].x + r[i].w / 2 + ln / 2;
            if (i < 4) {
                int pk = of_row[i], font = row_font;
                const UiImage *icon = ui_item_icon((u16)pocket_icon_item(pk));
                const char *nm = pocket_name(pk, buf, sizeof(buf));

                if (icon != NULL) {
                    ui_image(c, mid + ln / 6 - icon->w, r[i].y + ph * 36 / 100 - icon->h, icon, 2);
                }
                if (two && ln2[pk][0] != '\0') {
                    /* two lines, each at the leaning plate's middle at its own height */
                    int y1 = r[i].y + ph * 72 / 100 - 7, y2 = y1 + 13;
                    int c1 = r[i].x + r[i].w / 2 + ln * (r[i].y + ph - (y1 + 6)) / ph;
                    int c2 = r[i].x + r[i].w / 2 + ln * (r[i].y + ph - (y2 + 6)) / ph;

                    ui_text(c, c1 - ui_text_w(ln1[pk], font) / 2, y1, ln1[pk], UI_RAW(ink), -1, font, 1);
                    ui_text(c, c2 - ui_text_w(ln2[pk], font) / 2, y2, ln2[pk], UI_RAW(ink), -1, font, 1);
                } else {
                    /* the plate's middle at the name's height (78% of the way down: 0.22 of the lean) */
                    ui_text(c, mid - ln * 28 / 100 - ui_text_w(nm, font) / 2, r[i].y + ph * 72 / 100, nm, UI_RAW(ink), -1, font,
                            1);
                }
                put_num(cnt, sizeof(cnt), v->count[pk]);
                ui_text(c, r[i].x + r[i].w + ln - 10 - ui_text_w(cnt, UI_FONT_SMALL), r[i].y + 6, cnt, UI_RAW(ink), -1,
                        UI_FONT_SMALL, 1);
            } else {
                ui_text(c, r[4].x + ln + 10, r[4].y + 5, label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)),
                        UI_RAW(plate.light ? 0xB02050u : 0xF06088u), -1, UI_FONT_SMALL, 1);
                if (usable) {
                    const UiImage *icon = ui_item_icon((u16)v->key_item);
                    char qty[24];
                    int tw;

                    item_name(v->key_item, name, sizeof(name));
                    snprintf(qty, sizeof(qty), "\xC3\x97%d", bag_qty_of(v, v->key_slot, v->key_item));
                    tw = ui_text_w(name, UI_FONT_LARGE);
                    if (icon != NULL) {
                        ui_image(c, mid - tw / 2 - icon->w - 8, r[4].y + 8 + (r[4].h - 8 - icon->h) / 2, icon, 1);
                    }
                    ui_text(c, mid - tw / 2, r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE), name, UI_RAW(ink), -1,
                            UI_FONT_LARGE, 1);
                    ui_text(c, r[4].x + r[4].w - 12 - ui_text_w(qty, UI_FONT_LARGE),
                            r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE), qty, UI_RAW(ink), -1, UI_FONT_LARGE, 1);
                } else {
                    const char *none = ui_tr("No item used yet");

                    ui_text(c, mid - ui_text_w(none, UI_FONT_LARGE) / 2, r[4].y + 8 + ui_text_y(r[4].h - 8, UI_FONT_LARGE),
                            none, UI_RAW(0x9A9AA0u), -1, UI_FONT_LARGE, 1);
                }
            }
        }
        if (act >= 0 && act < 4) {
            act = of_row[act];
        } else if (act == 4) {
            bt_tap_request(107, 171, sig, in->frame);
            act = -1;
        }
    }
    if (act >= 0 && act < 4) {
        bt_tap_request(pocket_x[act], pocket_y[act], sig, in->frame);
    } else if (act == 8) {
        bt_tap_request(235, 171, sig, in->frame);
    }
    g_bagp_back = g_bagp_cur == 8;
    return 1;
}

/* The Bag's own cursor put on entry `to` (a CursorMove: +0x0D now, +0x0E before). */
static void bag_set_cursor(const BagV *v, int to)
{
    u8 *cm = rdp(v->p, 0x144);

    if (gptr_ok(cm)) {
        eidos_ui_sound(0x552);
        cm[0x0E] = cm[0x0D];
        cm[0x0D] = (u8)to;
    }
}

static void page_item(UiBattle *m, int item, int qty)
{
    char name[48], desc[300], *p;

    if (item == 0) {
        return;
    }
    m->info.name = bt_page_keep(item_name(item, name, sizeof name));
    if (msg_line(MSG_DESC, (u32)item, desc, sizeof desc)) {
        for (p = desc; *p != '\0'; p++) {
            *p = *p == '\n' ? ' ' : *p;
        }
        m->info.about = bt_page_keep(desc);
    }
    m->info.icon = ui_item_icon((u16)item);
    m->info.count = qty;
}

static void page_item_row(UiBattleRow *r, int item, int qty)
{
    char name[48], count[16];

    r->words = r->right = "";
    r->type = UI_NO_VALUE;
    r->empty = item == 0;
    if (item != 0) {
        snprintf(count, sizeof count, "x%d", qty);
        r->words = bt_page_keep(item_name(item, name, sizeof name));
        r->right = bt_page_keep(count);
        r->icon = ui_item_icon((u16)item);
    }
}

/* The items used lately and what the pockets hold, for any theme's page. */
static void page_lasts(UiBattle *m, const BagV *v, const int *hist, const int *count, int n, const int *pocket_of)
{
    char buf[48];
    int i;

    m->last_label = bt_page_keep(label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof buf));
    m->n_last = n;
    for (i = 0; i < n; i++) {
        page_item_row(&m->lasts[i], hist[i], count[i]);
    }
    for (i = 0; i < 4; i++) {
        m->pocket_n[i] = v->count[pocket_of[i]];
    }
}

/* The pockets of a theme that draws only the lists (UiThemePages.battle_lists).  Entries: 0 to 3 the pockets, 4 to 7
 * the items used lately, 8 BACK; the cursor is the one the speech reads (bt_bag_theme_focus).  The keys are those of
 * the theme's plain arrangement (bag_pockets_theme), whatever side the parts stand on.  Pockets in a column
 * (bag_pocket_page 1): UP and DOWN go through them, RIGHT to the items used lately, there UP and DOWN go to a newer and
 * an older one, after the oldest to BACK, and LEFT back to the pockets; as the items stand on the left here, LEFT leads
 * to them too and RIGHT back.  In a row (2): LEFT and RIGHT go through them, DOWN to the newest item, UP back. */
static int page_pockets_lists(UiBattle *m, const UiBattle *was, const BagV *v, u32 sig, const EidosUiFrame *in)
{
    static const int k_pocket[2][4] = { { 0, 1, 2, 3 }, { 0, 2, 1, 3 } };
    static const int px[4] = { 63, 63, 191, 191 }, py[4] = { 39, 111, 39, 111 };
    const int row = ui_theme_active()->bag_pocket_page == 2, *of = k_pocket[row];
    const u32 k = eidos_ui_keys_pressed();
    int hist[4], count[4], n = 0, i, cur, at, take = -1;
    char buf[64];

    if (row) {
        if (v->key_item != 0) {
            hist[0] = v->key_item;
            count[0] = bag_qty_of(v, v->key_slot, v->key_item);
            n = 1;
        }
    } else {
        for (i = 0; i < 4; i++) {
            int pk, place;

            if (g_bag_hist[i] != 0 && (count[n] = bag_find(v, g_bag_hist[i], &pk, &place)) > 0) {
                hist[n++] = g_bag_hist[i];
            }
        }
    }
    if (in->frame - g_bagp_frame > 2u) {
        g_bagp_cur = 0;                 /* the page opens on the first pocket */
    }
    g_bagp_frame = in->frame;
    g_bagp_seen = bw_input_frame_number();
    at = cur = g_bagp_cur >= 4 && g_bagp_cur < 8 && g_bagp_cur - 4 >= n ? 0 : g_bagp_cur;
    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT | BW_KEY_A);
    if (cur < 4) {
        const int on = (k & (row ? BW_KEY_RIGHT : BW_KEY_DOWN)) != 0, back = (k & (row ? BW_KEY_LEFT : BW_KEY_UP)) != 0;

        cur += on && cur < 3 ? 1 : back && cur > 0 ? -1 : 0;
        if (row && (k & BW_KEY_DOWN)) {
            cur = n > 0 ? 4 : 8;
        } else if (!row && (k & (BW_KEY_LEFT | BW_KEY_RIGHT))) {
            cur = n > 0 ? 4 + ui_min(cur, n - 1) : 8;
        }
    } else if (row) {
        cur = cur == 4 ? ((k & BW_KEY_UP) ? 0 : (k & BW_KEY_RIGHT) ? 8 : 4)
                       : (k & BW_KEY_LEFT) ? (n > 0 ? 4 : 3) : (k & BW_KEY_UP) ? 3 : 8;
    } else if (cur < 8) {
        cur = (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) ? cur - 4 : (k & BW_KEY_DOWN) ? (cur - 4 < n - 1 ? cur + 1 : 8)
              : (k & BW_KEY_UP) && cur > 4 ? cur - 1 : cur;
    } else {
        cur = (k & BW_KEY_UP) && n > 0 ? 4 + n - 1 : (k & (BW_KEY_UP | BW_KEY_LEFT | BW_KEY_RIGHT)) ? 3 : 8;
    }
    if (cur != at) {
        eidos_ui_sound(0x552);
    }
    m->n_row = 4;
    for (i = 0; i < 4; i++) {
        m->row[i].words = bt_page_keep(pocket_name(of[i], buf, sizeof buf));
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].icon = ui_item_icon((u16)pocket_icon_item(of[i]));
    }
    page_lasts(m, v, hist, count, n, of);
    for (i = 0; i < 4 + n; i++) {
        const int st = ui_spot_hit(i < 4 ? &was->row[i].spot : &was->lasts[i - 4].spot);

        cur = (st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit() ? i : cur;
        take = (st & EIDOS_UI_CLICK) ? i : take;
    }
    if ((ui_spot_hit(&was->back) & EIDOS_UI_HOVER) && !eidos_ui_keys_lit()) {
        cur = 8;
    }
    cur = take >= 0 ? take : cur;
    if ((k & BW_KEY_A) && take < 0) {
        take = cur;
    }
    if (take >= 0 && take < 4) {
        bt_tap_request(px[of[take]], py[of[take]], sig, in->frame);
    } else if (take == 8) {
        bt_tap_request(235, 171, sig, in->frame);
    } else if (take >= 4 && hist[take - 4] == v->key_item) {
        bt_tap_request(107, 171, sig, in->frame);       /* the game's own last item */
    } else if (take >= 4) {
        g_bag_pick = hist[take - 4];
        g_bag_pick_since = in->frame;
    }
    g_bagp_cur = cur;
    m->last_there = 1;
    m->last_cur = cur >= 4 && cur < 8 ? cur - 4 : 0;
    page_item_row(&m->last, n > 0 ? hist[m->last_cur] : 0, n > 0 ? count[m->last_cur] : 0);
    m->back_hover = cur == 8;
    if (cur < 4) {
        m->info.name = m->row[cur].words;
        m->info.icon = m->row[cur].icon;
    } else if (cur < 8) {
        page_item(m, hist[cur - 4], count[cur - 4]);
    }
    return cur < 4 ? cur : cur < 8 ? 4 : -1;
}

/* The pockets: four rows and the item used last, which L and R change. */
static int page_pockets(UiBattle *m, const UiBattle *was, const BagV *v, u32 sig, const EidosUiFrame *in)
{
    static int cur, last;
    const u32 k = eidos_ui_keys_pressed();
    int hist[4], count[4], n = 0, i, to, take = -1, en[5] = { 1, 1, 1, 1, 0 };
    EidosUiRect at[5];
    char buf[64];

    if (m->in.age == 0 && m->state_before != UI_BTL_ITEMS && m->state_before != UI_BTL_ITEM) {
        cur = last = 0;
    }
    for (i = 0; i < 4; i++) {
        int pk, place;

        if (g_bag_hist[i] != 0 && (count[n] = bag_find(v, g_bag_hist[i], &pk, &place)) > 0) {
            hist[n++] = g_bag_hist[i];
        }
    }
    eidos_ui_take_keys(BW_KEY_A | BW_KEY_L | BW_KEY_R);
    if (n > 1 && (k & (BW_KEY_L | BW_KEY_R))) {
        last = (last + ((k & BW_KEY_R) ? 1 : n - 1)) % n;
        cur = 4;
        eidos_ui_sound(0x552);
    }
    last = last < n ? last : 0;
    en[4] = n > 0;
    m->n_row = 4;
    for (i = 0; i < 4; i++) {
        m->row[i].words = bt_page_keep(pocket_name(k_pocket_order[i], buf, sizeof buf));
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
        m->row[i].icon = ui_item_icon((u16)pocket_icon_item(k_pocket_order[i]));
        at[i] = bt_page_box(&was->row[i].spot);
    }
    m->last_there = 1;
    page_item_row(&m->last, n > 0 ? hist[last] : 0, n > 0 ? count[last] : 0);
    page_lasts(m, v, hist, count, n, k_pocket_order);
    m->last_cur = last;
    at[4] = bt_page_box(&was->last.spot);
    to = bt_page_step(at, en, 5, cur);
    if (to >= 0) {
        eidos_ui_sound(0x552);
        cur = to;
    }
    for (i = 0; i < 5; i++) {
        const int st = en[i] ? ui_spot_hit(i < 4 ? &was->row[i].spot : &was->last.spot) : 0;

        if ((st & EIDOS_UI_HOVER) && !eidos_ui_keys_lit()) {
            cur = i;
        }
        if (st & EIDOS_UI_CLICK) {
            take = cur = i;
        }
    }
    cur = en[cur] ? cur : 0;
    if ((k & BW_KEY_A) && take < 0) {
        take = cur;
    }
    if (take >= 0 && take < 4) {
        static const int px[4] = { 63, 63, 191, 191 }, py[4] = { 39, 111, 39, 111 };

        bt_tap_request(px[k_pocket_order[take]], py[k_pocket_order[take]], sig, in->frame);
    } else if (take == 4) {
        g_bag_pick = hist[last];        /* (fetched as the player's own taps: bag_run) */
        g_bag_pick_since = in->frame;
    }
    if (cur < 4) {
        m->info.name = m->row[cur].words;
        m->info.icon = m->row[cur].icon;
    } else {
        page_item(m, hist[last], count[last]);
    }
    g_full_pocket.frame = bw_input_frame_number();
    g_full_pocket.row = cur;
    g_full_pocket.item = cur == 4 ? hist[last] : 0;
    return cur;
}

/* The Bag for a theme that draws the battle whole. */
static void bag_page(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in, const Bt *b, const BagV *v, u32 sig)
{
    static const int list_x[6] = { 63, 191, 63, 191, 63, 191 };
    static const int list_y[6] = { 31, 31, 79, 79, 127, 127 };
    UiBattle *m = bt_page_begin(c, in, b, v->page == 0 ? UI_BTL_POCKETS : v->page == 1 ? UI_BTL_ITEMS : UI_BTL_ITEM);
    const UiBattle *was = bt_page_was();
    const u32 k = eidos_ui_keys_pressed();
    const int lists = ui_theme_pages()->battle_lists;
    int i, cur = v->cursor, to, hovered = -1, en[6];
    EidosUiRect at[6];
    char buf[64];

    m->say.letters = NULL;
    m->can_back = 1;
    if (v->page == 0) {
        m->title = ui_tr("BAG");
        cur = (lists ? page_pockets_lists : page_pockets)(m, was, v, sig, in);
    } else {
        m->title = bt_page_keep(pocket_name(v->pocket, buf, sizeof buf));
        m->page = v->scroll;
        m->pages = v->pages;
        m->n_row = v->page == 1 ? 6 : 2;
        for (i = 0; i < m->n_row; i++) {
            const int st = ui_spot_hit(&was->row[i].spot);
            int qty = 0;

            if (v->page == 1) {
                const int item = bag_item(v, v->pocket, v->scroll * 6 + i, &qty);

                page_item_row(&m->row[i], item, qty);
            } else {
                m->row[i].words = i == 0 ? bt_page_keep(label(MSG_BAG_UI, 31, "USE", buf, sizeof buf)) : ui_tr("BACK");
                m->row[i].right = "";
                m->row[i].type = UI_NO_VALUE;
            }
            en[i] = !m->row[i].empty;
            at[i] = bt_page_box(&was->row[i].spot);
            hovered = (st & EIDOS_UI_HOVER) && en[i] ? i : hovered;
            if ((st & EIDOS_UI_CLICK) && en[i]) {
                bt_tap_request(v->page == 1 ? list_x[i] : i == 0 ? 107 : 235, v->page == 1 ? list_y[i] : 171, sig, in->frame);
            }
        }
        if (v->page == 1 && v->pages > 1) {
            const int wheel = lists ? hit_wheel(c, 0, 0, m->in.w, m->in.h) : 0;

            if (((k & BW_KEY_LEFT) && !lists) || wheel > 0 || (ui_spot_hit(&was->prev) & EIDOS_UI_CLICK)) {
                bt_tap_request(19, 171, sig, in->frame);
            } else if (((k & BW_KEY_RIGHT) && !lists) || wheel < 0 || (ui_spot_hit(&was->next) & EIDOS_UI_CLICK)) {
                bt_tap_request(59, 171, sig, in->frame);
            }
        }
        to = -1;
        if (!lists) {
            to = (k & (BW_KEY_LEFT | BW_KEY_RIGHT)) ? -1 : bt_page_step(at, en, m->n_row, cur);
            eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        }
        /* (the game's cursor can rest on an empty place, or on its own arrows and BACK) */
        if (!lists && to < 0 && (cur < 0 || cur >= m->n_row || !en[cur])) {
            for (i = m->n_row - 1; i >= 0; i--) {
                to = en[i] ? i : to;
            }
        }
        if (to >= 0 && to != cur) {
            bag_set_cursor(v, to);
            cur = to;
        }
        cur = hovered >= 0 && !eidos_ui_keys_lit() ? hovered : cur;
        if (lists && v->page == 1 && cur >= 6) {
            m->back_hover = 1;                  /* the game's entry 6 */
            cur = -1;
        }
        /* (on BACK the words of the item the cursor came from stay) */
        g_bag_shown = v->page == 1 && cur >= 0 ? cur : g_bag_shown;
        i = v->scroll * 6 + (v->page != 1 ? v->slot : cur >= 0 ? cur : g_bag_shown);
        {
            int qty = 0;
            const int item = bag_item(v, v->pocket, i, &qty);

            page_item(m, item, qty);
        }
    }
    bt_page_cursor(m, cur, g_bt_pend);
    if (ui_spot_hit(&was->back) & EIDOS_UI_CLICK) {
        bt_tap_request(235, 171, sig, in->frame);
    }
    if (eidos_ui_right_click()) {
        eidos_ui_press(BW_KEY_B, 2);
    }
    bt_tap_service(sig, in->frame);
    m->back_hover |= !eidos_ui_keys_lit() && (ui_spot_hit(&was->back) & EIDOS_UI_HOVER) != 0;
    bt_page_hint(m, "A", (v->page == 0 && cur < 4) || (lists && v->page < 2) ? "Select" : "Use");
    bt_page_hint(m, "B", "Back");
    if (v->page == 0 && !lists) {
        bt_page_hint(m, "L R", "Last items");
    }
    if (!lists) {
        bt_page_hint(m, "Arrows", "Move");
    }
    bt_page_draw(c, view, m, ui_theme_pages()->battle_bag);
}

static void bag_run(EidosUiCtx *c, EidosUiView *view, const EidosUiFrame *in)
{
    static const char *const h0[] = { "A", "Select", "B", "Back" };
    static const char *const h2[] = { "A", "Use", "B", "Back" };
    static const u32 keys[] = { BW_KEY_A, BW_KEY_B };
    static const int list_x[6] = { 63, 191, 63, 191, 63, 191 };
    static const int list_y[6] = { 31, 31, 79, 79, 127, 127 };
    static const int pocket_x[4] = { 63, 63, 191, 191 };
    static const int pocket_y[4] = { 39, 111, 39, 111 };
    Bt b;
    BagV v;
    Modal m;
    EidosUiRect saved;
    char buf[64], desc[300];
    u32 sig;
    int i, ix, iy, iw, ih;

    if (!bt_read(&b) || b.bag == NULL) {
        return;
    }
    cursor_wake(rdp(b.bag, 0x144));
    bag_read(b.bag, &v);
    sig = bag_sig(&v);
    bag_hist_note(v.key_item);
    {
        /* the item on the confirm page, and its count then: used when the
         * Bag is next seen with fewer of it */
        static int ask_item, ask_qty;
        int q = 0;

        if (v.page == 2) {
            ask_item = bag_item(&v, v.pocket, v.scroll * 6 + v.slot, &q);
            ask_qty = q;
        } else if (ask_item != 0) {
            int pk, at;

            if (bag_find(&v, ask_item, &pk, &at) < ask_qty) {
                bag_hist_note(ask_item);
            }
            ask_item = 0;
        }
    }
    g_bagp_back = 0;
    if (g_bag_pick != 0) {
        /* an item of the last-used list: its pocket, its page, its place, as the player's own taps */
        int pk = 0, at = 0;

        if (bag_find(&v, g_bag_pick, &pk, &at) == 0 || v.page == 2 || in->frame - g_bag_pick_since > 240u) {
            g_bag_pick = 0;
        } else if (!g_bt_pend) {
            if (v.page == 0) {
                bt_tap_request(pocket_x[pk], pocket_y[pk], sig, in->frame);
            } else if (v.pocket != pk) {
                bt_tap_request(235, 171, sig, in->frame);
            } else if (v.scroll != at / 6) {
                bt_tap_request(v.scroll < at / 6 ? 59 : 19, 171, sig, in->frame);
            } else {
                bt_tap_request(list_x[at % 6], list_y[at % 6], sig, in->frame);
            }
        }
    }
    if (bt_debug_on()) {
        static u32 last_sig;

        if (sig != last_sig) {
            fprintf(stderr, "battle ui: bag page %d pocket %d state %d cursor %d scroll %d slot %d frame %u\n",
                    v.page, v.pocket, v.p[0x530], v.cursor, v.scroll, v.slot, (unsigned)in->frame);
            last_sig = sig;
        }
    }
    view->mode = EIDOS_VIEW_WORLD;
    if (UI_THEME_PAGE(battle_bag)) {
        view->hide_2d = 1;
        (void)bt_held_view(view);
        if (ui_theme_pages()->battle_lists) {
            bt_plates_under(c, &b);
        }
        bag_page(c, view, in, &b, &v, sig);
        return;
    }
    view->blur = 1;
    (void)bt_held_view(view);
    m = bt_modal_rect(c, 80, 300, 440, 82, 180, 250);
    bt_modal_frame(c, &m, ui_tr("BAG"), ui_tr("BATTLE"), "", UI_PINK, 0x3C0A1Au, UI_RED);
    ui_push(c, m.x, m.y, &saved);
    ix = 6;
    iy = 28;
    iw = m.w - 12;
    ih = m.h - iy - 6;

    if (v.page == 0 && bag_pockets_theme(c, in, &v, sig, ix, iy, iw, ih, pocket_x, pocket_y)) {
        /* a theme's own arrangement of the page (above) */
    } else if (v.page == 0) {
        /* the four pockets, column by column as the game lays them out */
        int pw = (iw - 6) / 2, ph = 30;
        int last_y, last_h;

        if (ui_theme_active_has_frame()) {
            /* a theme's window: the pockets are large buttons, the last
             * used item a bar under them */
            ph = ui_clamp((ih - 52 - 8) / 2, 30, 64);
        }

        for (i = 0; i < 4; i++) {
            int px = ix + (i / 2) * (pw + 6);
            int py = iy + (i % 2) * (ph + 4);
            int st = hit(c, px, py, pw, ph);
            int sel = (st & EIDOS_UI_HOVER) ? 1 : (v.cursor == i && eidos_ui_keys_lit());
            const UiImage *icon = ui_item_icon((u16)pocket_icon_item(i));
            char cnt[16];

            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(pocket_x[i], pocket_y[i], sig, in->frame);
            }
            ui_panel(c, px, py, pw, ph, UI_CUT_TL | UI_CUT_BR, 5, sel ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            ui_text(c, px + 8, py + ui_text_y(ph, UI_FONT_LARGE), pocket_name(i, buf, sizeof(buf)),
                    UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            if (icon != NULL) {
                ui_image(c, px + pw - icon->w - 5, py + (ph - icon->h) / 2, icon, 1);
            }
            put_num(cnt, sizeof(cnt), v.count[i]);
            ui_text(c, px + pw - 32 - ui_text_w(cnt, UI_FONT_SMALL), py + ui_text_y(ph, UI_FONT_SMALL),
                    cnt, UI_LIGHT, UI_RED2, UI_FONT_SMALL, 1);
        }
        last_y = iy + 2 * (ph + 4);
        last_h = ih - (last_y - iy);
        {
            /* LAST ITEM USED: everything that is left, the item's icon centred */
            int lw = iw - 60;
            int st = hit(c, ix, last_y, lw, last_h);
            int sel = (st & EIDOS_UI_HOVER) ? 1 : (v.cursor == 4 && eidos_ui_keys_lit());
            const UiImage *icon = v.key_item != 0 ? ui_item_icon((u16)v.key_item) : NULL;
            char name[48];
            int usable = v.key_item != 0;

            if (usable && (st & EIDOS_UI_CLICK)) {
                bt_tap_request(107, 171, sig, in->frame);
            }
            ui_panel(c, ix, last_y, lw, last_h, UI_CUT_TL | UI_CUT_BR, 6, sel && usable ? UI_PINK2 : 0x3C0A1Au,
                     sel ? UI_WHITE : UI_RED, 255);
            ui_text(c, ix + 10, last_y + 4,
                    label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, sizeof(buf)), UI_PINK, UI_RED2,
                    UI_FONT_SMALL, 1);
            if (icon != NULL) {
                int room = last_h - 18, tw, total, gx, scale, ty;
                char q[24];

                scale = ui_clamp(room / icon->h, 1, 4);
                item_name(v.key_item, name, sizeof(name));
                snprintf(q, sizeof(q), "\xC3\x97%d", bag_qty_of(&v, v.key_slot, v.key_item));
                tw = ui_text_w(name, UI_FONT_LARGE);
                total = icon->w * scale + 10 + tw;
                gx = ix + (lw - total) / 2;
                ty = last_y + 14 + (room - 15) / 2;
                ui_image(c, gx, last_y + 14 + (room - icon->h * scale) / 2, icon, scale);
                ui_text(c, gx + icon->w * scale + 10, ty, name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
                ui_text(c, ix + lw - 12 - ui_text_w(q, UI_FONT_LARGE), ty, q, UI_WHITE, UI_RED2,
                        UI_FONT_LARGE, 1);
            } else {
                /* no item used yet in this battle: say so, centred */
                const char *none = ui_tr("No item used yet");

                ui_text(c, ix + (lw - ui_text_w(none, UI_FONT_LARGE)) / 2,
                        last_y + 14 + ui_text_y(last_h - 18, UI_FONT_LARGE), none, UI_GREY,
                        UI_RED2, UI_FONT_LARGE, 1);
            }
        }
    } else if (v.page == 1) {
        /* the item list: six slots, two columns, as the game lays them out */
        int colw = (iw - 6) / 2, rowh = 30;
        int detail_y, nav_y;
        int shown = v.cursor;
        int hov = -1;

        if (shown < 0 || shown > 5) {
            shown = 0;
        }
        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + 3);
            int st = hit(c, px, py, colw, rowh);
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + i, &qty);

            if (item == 0) {
                continue;
            }
            if (st & EIDOS_UI_HOVER) {
                hov = i;
            }
            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(list_x[i], list_y[i], sig, in->frame);
            }
        }
        if (hov >= 0) {
            shown = hov;
        }
        for (i = 0; i < 6; i++) {
            int px = ix + (i % 2) * (colw + 6);
            int py = iy + (i / 2) * (rowh + 3);
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + i, &qty);
            char name[48];

            if (item == 0) {
                ui_panel(c, px, py, colw, rowh, UI_CUT_TL | UI_CUT_BR, 4, 0x2A0814u, 0x5A1424u, 160);
                /* the game's cursor rests on empty slots too (a page turned
                 * from slot 4 keeps it there, B_BAG_MAIN_StateSelectItem):
                 * shown as the DS shows it, so it is never nowhere (#50: a
                 * last page with one item) */
                if (hov < 0 && v.cursor == i) {
                    ui_cursor_corners(c, px, py, colw, rowh, UI_WHITE);
                }
                continue;
            }
            item_name(item, name, sizeof(name));
            ui_item_row(c, px, py, colw, ui_item_icon((u16)item), name, qty,
                        hov >= 0 ? hov == i : v.cursor == i);
        }
        detail_y = iy + 3 * (rowh + 3) + 1;
        nav_y = m.h - 6 - 18;
        {
            int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + shown, &qty);

            ui_panel(c, ix, detail_y, iw, nav_y - detail_y - 3, UI_CUT_TL | UI_CUT_BR, 4, 0x2A0814u, UI_RED, 255);
            if (item != 0 && msg_line(MSG_DESC, (u32)item, desc, sizeof(desc))) {
                draw_wrapped(c, ix + 6, detail_y + 3, iw - 12, desc, UI_FONT_SMALL, 11, 3, UI_LIGHT,
                             UI_RED2);
            }
        }
        /* page arrows and the page count */
        {
            char pg[24];
            int has = v.pages > 1;
            int st;

            st = push_button(c, ix, nav_y, 22, 18, "<", UI_PINK, has);
            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(19, 171, sig, in->frame);
            }
            st = push_button(c, ix + 26, nav_y, 22, 18, ">", UI_PINK, has);
            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(59, 171, sig, in->frame);
            }
            snprintf(pg, sizeof(pg), "%d/%d", v.scroll + 1, v.pages);
            ui_text(c, ix + 54, nav_y + ui_text_y(18, UI_FONT_LARGE), pg, UI_LIGHT, UI_RED2,
                    UI_FONT_LARGE, 1);
            if (has) {
                int wh = hit_wheel(c, 0, 0, m.w, m.h);

                if (wh > 0) {
                    bt_tap_request(19, 171, sig, in->frame);
                } else if (wh < 0) {
                    bt_tap_request(59, 171, sig, in->frame);
                }
            }
        }
    } else {
        /* confirm: the chosen item and USE */
        int qty = 0, item = bag_item(&v, v.pocket, v.scroll * 6 + v.slot, &qty);
        const UiImage *icon = item != 0 ? ui_item_icon((u16)item) : NULL;
        char name[48], q[24];
        int btn_y = m.h - 6 - 22, nx;

        ui_panel(c, ix, iy, iw, btn_y - iy - 4, UI_CUT_TL | UI_CUT_BR, 6, 0x3C0A1Au, UI_RED, 255);
        if (item != 0) {
            int scale = 2;
            int boxh = btn_y - iy - 4;

            item_name(item, name, sizeof(name));
            if (icon != NULL) {
                ui_image(c, ix + 12, iy + 12, icon, scale);
            }
            nx = ix + 12 + (icon != NULL ? icon->w * scale : 0) + 12;
            ui_text(c, nx, iy + 10, name, UI_WHITE, UI_RED2, UI_FONT_LARGE, 1);
            snprintf(q, sizeof(q), "\xC3\x97%d", qty);
            ui_text(c, ix + iw - 12 - ui_text_w(q, UI_FONT_LARGE), iy + 10, q, UI_WHITE, UI_RED2,
                    UI_FONT_LARGE, 1);
            if (msg_line(MSG_DESC, (u32)item, desc, sizeof(desc))) {
                draw_wrapped(c, nx, iy + 28, iw - (nx - ix) - 12, desc, UI_FONT_SMALL, 11,
                             (boxh - 30) / 11, UI_LIGHT, UI_RED2);
            }
        }
        {
            int bw2 = (iw - 6) / 2;
            int st = push_button(c, ix, btn_y, bw2, 22, label(MSG_BAG_UI, 31, "USE", buf, sizeof(buf)),
                                 UI_PINK, 1);

            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(107, 171, sig, in->frame);
            }
            if (v.cursor == 0 && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                ui_cursor_corners(c, ix, btn_y, bw2, 22, UI_WHITE);
            }
            st = push_button(c, ix + bw2 + 6, btn_y, bw2, 22, ui_tr("BACK"), UI_GREY, 1);
            if (st & EIDOS_UI_CLICK) {
                bt_tap_request(235, 171, sig, in->frame);
            }
            if (v.cursor == 1 && (st & EIDOS_UI_HOVER) == 0 && eidos_ui_keys_lit()) {
                ui_cursor_corners(c, ix + bw2 + 6, btn_y, bw2, 22, UI_WHITE);
            }
        }
    }
    ui_pop(c, m.x, m.y, &saved);
    if (v.page != 2) {
        /* BACK: bottom right, where the game has it, so the arrows reach it
         * from the same side (the game's cursor: 5 on the pockets, 6 on the
         * list) */
        int bwid = back_w();
        int bx = m.x + m.w - 6 - bwid;
        int by = m.y + m.h - 6 - 18;
        int bh = 18;
        int st = hit(c, bx, by, bwid, bh);
        int keyed = (eidos_ui_keys_lit() && v.cursor == (v.page == 0 ? 5 : 6)) || (v.page == 0 && g_bagp_back);

        ui_cmd_button(c, bx, by, bwid, bh, ui_tr("BACK"), UI_GREY, (st & EIDOS_UI_HOVER) != 0 || keyed);
        if (st & EIDOS_UI_CLICK) {
            bt_tap_request(235, 171, sig, in->frame);
        }
    }
    bt_tap_service(sig, in->frame);
    modal_back(c, &m, in, 1);
    bt_draw_hint_strip(c, 0, c->canvas->w, v.page == 2 ? h2 : h0, 2, keys);
}

const EidosUiRecipe bt_recipe_bag = { "battle_bag", bag_match, bag_run, NULL, 0 };
