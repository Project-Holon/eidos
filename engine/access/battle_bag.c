/*
 * engine/access/battle_bag.c -- the battle's Bag (overlay 197): the pockets,
 * the items of one, and the page that asks whether to use one.
 *
 * BagWork: the state +0x530, the page +0x532 (0 pockets, 1 items, 2 use), the
 * pocket +0x533, the counts +0x535, the last item used +0x540, the cursor's
 * object +0x144 (its entry +0x0D), the items +0x150.
 */
#include "battle_acc.h"
#include "offsets.h"

typedef struct Bag {
    const u8 *p, *menu;
    int page, pocket, cur, scroll, slot, state;
} Bag;

static struct { int up, page, pocket, cur, scroll, focus, item; } g_bag;

static int bag_read(Bag *v)
{
    Bt b;
    const u8 *cm;

    if (!acc_battle_on() || !bt_read(&b) || b.bag == NULL) {
        return 0;
    }
    v->p = b.bag;
    v->menu = rdp(b.bag, BAG_MENU);
    cm = rdp(b.bag, BAG_CURSOR);
    v->state = b.bag[BAG_STATE];
    v->page = b.bag[BAG_PAGE];
    v->pocket = b.bag[BAG_POCKET] & 3;
    v->cur = gptr_ok(cm) ? cm[CM_CUR] : -1;
    v->scroll = gptr_ok(v->menu) ? rds16(v->menu, BM_POCKET_PAGE + 2u * (u32)v->pocket) : 0;
    v->slot = gptr_ok(v->menu) ? rds16(v->menu, BM_POCKET_SLOT + 2u * (u32)v->pocket) : 0;
    return 1;
}

static int item_at(const Bag *v, int pocket, int n, int *count)
{
    const u32 off = BAG_ROWS + (u32)(pocket * 36 + n) * 4u;

    *count = 0;
    if (n < 0 || n >= 36) {
        return 0;
    }
    *count = (int)rd16(v->p, off + 2);
    return (int)rd16(v->p, off);
}

static int count_of(const Bag *v, int item)
{
    int pk, n, q;

    for (pk = 0; pk < 4; pk++) {
        for (n = 0; n < 36; n++) {
            if (item_at(v, pk, n, &q) == item) {
                return q;
            }
        }
    }
    return 0;
}

/* The pockets' names (the Bag's own labels; the first two are two words). */
static void pocket_name(int pocket, char *out, int cap)
{
    char a[40], d[40], whole[96];

    if (pocket < 2) {
        const char *w1 = label(MSG_BAG_UI, pocket == 0 ? 22 : 24, pocket == 0 ? "HP/PP" : "STATUS", a, (int)sizeof a);
        const char *w2 = label(MSG_BAG_UI, pocket == 0 ? 23 : 25, "RESTORE", d, (int)sizeof d);
        const size_t n = strlen(w1);

        /* (German ends the first word with a hyphen) */
        snprintf(whole, sizeof whole, "%s%s%s", w1, n > 0 && w1[n - 1] == '-' ? "" : " ", w2);
    } else {
        snprintf(whole, sizeof whole, "%s", label(MSG_BAG_UI, pocket == 2 ? 26 : 27,
                                                  pocket == 2 ? "POK\xC3\x89 BALLS" : "BATTLE ITEMS", a, (int)sizeof a));
    }
    acc_word(whole, out, cap);
}

static void item_part(AccLine *l, int item, int count, int help)
{
    char name[48];
    const char *desc = help ? ui_item_desc(item) : NULL;

    acc_part(l, "%s", item_name(item, name, (int)sizeof name));
    acc_part(l, "%d", count);
    acc_part(l, "%s", desc != NULL ? desc : "");
}

static int bag_match(void)
{
    Bag v;

    return bag_read(&v);
}

/* The item the focus is on, 0 none. */
static int focus_item(const Bag *v)
{
    int which = 0, q;

    if (v->page == 0) {
        const int f = bt_bag_theme_focus(&which, NULL);

        if (f >= 0) {
            return f == 1 ? which : 0;
        }
        return v->cur == 4 ? (int)rd16(v->p, BAG_KEY_ITEM) : 0;
    }
    if (v->page == 1) {
        return v->cur >= 0 && v->cur < 6 ? item_at(v, v->pocket, v->scroll * 6 + v->cur, &q) : 0;
    }
    return item_at(v, v->pocket, v->scroll * 6 + v->slot, &q);
}

static void back_part(AccLine *l)
{
    char w[48];

    acc_part(l, "%s", acc_word(ui_tr("BACK"), w, (int)sizeof w));
}

static void pockets_line(const Bag *v, AccLine *l)
{
    char name[96], buf[64];
    int which = 0, position, f = bt_bag_theme_focus(&which, &position);

    if (f < 0) {
        f = v->cur >= 0 && v->cur < 4 ? 0 : v->cur == 4 ? 1 : 2;
        which = f == 0 ? v->cur : 0;
    }
    if (f == 0) {
        const int n = v->p[BAG_COUNTS + which];

        pocket_name(which, name, (int)sizeof name);
        acc_part(l, "%s", name);
        acc_part(l, ui_trf(n == 1 ? "%d item" : "%d items"), n);
        acc_position(l, (position >= 0 ? position : which) + 1, 4);
    } else if (f == 1) {
        const int item = focus_item(v);

        acc_word(label(MSG_BAG_UI, 8, "LAST USED ITEM", buf, (int)sizeof buf), name, (int)sizeof name);
        acc_part(l, "%s", name);
        if (item != 0) {
            item_part(l, item, count_of(v, item), 0);
        } else {
            acc_part(l, "%s", ui_tr("No item used yet"));
        }
    } else {
        back_part(l);
    }
}

static void items_line(const Bag *v, AccLine *l)
{
    const int pages = v->p[BAG_PAGES + v->pocket] + 1;
    int q, item;

    if (v->cur < 0 || v->cur == 6 || v->cur > 8) {
        back_part(l);
        return;
    }
    if (v->cur >= 7) {
        acc_part(l, "%s", ui_tr(v->cur == 7 ? "Previous page" : "Next page"));
        acc_part(l, ui_trf("page %d of %d"), v->scroll + 1, pages);
        return;
    }
    item = item_at(v, v->pocket, v->scroll * 6 + v->cur, &q);
    if (item == 0) {
        acc_part(l, "%s", ui_tr("empty"));
        return;
    }
    item_part(l, item, q, 1);
    acc_position(l, v->scroll * 6 + v->cur + 1, (int)v->p[BAG_COUNTS + v->pocket]);
}

static void bag_poll(int entering)
{
    Bag v;
    AccLine l;
    char w[96], buf[64];
    int page_new, which = 0, focus, item;

    if (!bag_read(&v)) {
        return;
    }
    /* only while the game takes a choice: between two pages the cursor is
     * already the new page's and the page still the old one's */
    if (v.state < 4 || v.state > 6 || v.state != v.page + 4) {
        if (entering) {
            g_bag.up = 0;
            g_bag.page = -1;
        }
        return;
    }
    focus = v.page == 0 ? bt_bag_theme_focus(&which, NULL) * 8 + which : 0;
    item = focus_item(&v);
    page_new = !g_bag.up || v.page != g_bag.page || (v.page == 1 && v.pocket != g_bag.pocket);
    if (!page_new && v.cur == g_bag.cur && v.scroll == g_bag.scroll && focus == g_bag.focus && item == g_bag.item) {
        return;
    }
    acc_line_start(&l);
    if (v.page == 0) {
        if (page_new) {
            acc_part(&l, "%s", acc_word(ui_tr("BAG"), w, (int)sizeof w));
        }
        pockets_line(&v, &l);
    } else if (v.page == 1) {
        if (page_new) {
            pocket_name(v.pocket, w, (int)sizeof w);
            acc_part(&l, "%s", w);
        } else if (v.scroll != g_bag.scroll) {
            acc_part(&l, ui_trf("page %d of %d"), v.scroll + 1, v.p[BAG_PAGES + v.pocket] + 1);
        }
        items_line(&v, &l);
    } else {
        if (v.cur == 0) {
            acc_part(&l, "%s", acc_word(label(MSG_BAG_UI, 31, "USE", buf, (int)sizeof buf), w, (int)sizeof w));
        } else {
            back_part(&l);
        }
        if (page_new && item != 0) {
            char name[48];

            acc_part(&l, "%s", item_name(item, name, (int)sizeof name));
        }
        acc_position(&l, v.cur == 0 ? 1 : 2, 2);
    }
    if (page_new) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    g_bag.up = 1;
    g_bag.page = v.page;
    g_bag.pocket = v.pocket;
    g_bag.cur = v.cur;
    g_bag.scroll = v.scroll;
    g_bag.focus = focus;
    g_bag.item = item;
}

static void bag_leave(void)
{
    g_bag.up = 0;
}

static void bag_lines(void)
{
    Bag v;
    const int item = bag_read(&v) ? focus_item(&v) : 0;

    if (item != 0) {
        AccLine l;

        acc_line_start(&l);
        item_part(&l, item, count_of(&v, item), 0);
        acc_lines_add("%s", l.s);
        acc_lines_text(ui_item_desc(item));
    }
}

const AccScreen ab_screen_bag = { "battle_bag", bag_match, bag_poll, bag_leave, bag_lines };
