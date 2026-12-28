/*
 * tests/ui_page_samples_goods.c -- the Bag and the shop of ui_page_samples.c.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "ui_page_samples.h"

typedef struct Thing {
    const char *name;
    int id, price, count;
    const char *text;
} Thing;

static const Thing k_items[] = {
    { "Blue Flute", 65, 10, 8, "A toy flute made from blue glass. A maniac will buy it for a high price." },
    { "Yellow Flute", 66, 10, 5, "" },
    { "Black Flute", 68, 10, 3, "" },
    { "Shoal Shell", 71, 10, 2, "A pretty seashell that can be found deep inside the Shoal Cave. A maniac will buy it for a high price." },
    { "Red Shard", 72, 100, 6, "A small red shard. It appears to be from some sort of implement made long ago." },
    { "Blue Shard", 73, 100, 1, "" },
    { "Super Repel", 76, 250, 4, "An item that prevents weak wild Pok\xC3\xA9mon from appearing for 200 steps after its use." },
    { "Max Repel", 77, 350, 12, "" },
    { "Escape Rope", 78, 275, 8, "" },
    { "Repel", 79, 175, 5, "" },
    { "Sun Stone", 80, 1050, 3, "" },
    { "Fire Stone", 82, 1050, 2, "" },
    { "Thunderstone", 83, 1050, 6, "" },
    { "Water Stone", 84, 1050, 1, "" },
};
static const Thing k_medicine[] = {
    { "Potion", 17, 150, 8, "A spray-type medicine for wounds. It restores the HP of one Pok\xC3\xA9mon by just 20 points." },
    { "Super Potion", 26, 350, 5, "" },
    { "Hyper Potion", 25, 600, 3, "" },
    { "Max Potion", 24, 1250, 2, "" },
    { "Full Restore", 23, 1500, 6, "" },
    { "Antidote", 18, 50, 1, "" },
    { "Burn Heal", 19, 125, 4, "" },
    { "Ice Heal", 20, 125, 12, "" },
    { "Awakening", 21, 125, 8, "" },
};
static const Thing k_machines[] = {
    { "TM01  Hone Claws", 328, 0, UI_NO_VALUE, "The user sharpens its claws to boost its Attack stat and accuracy." },
    { "TM46  Thief", 373, 0, UI_NO_VALUE, "The user attacks and steals the target\xE2\x80\x99s held item simultaneously. It can\xE2\x80\x99t steal if the user holds an item." },
    { "HM01  Cut", 420, 0, UI_NO_VALUE, "" },
};
static const Thing k_keys[] = {
    { "Town Map", 442, 0, UI_NO_VALUE, "" },
    { "Dowsing MCHN", 471, 0, UI_NO_VALUE, "It checks for unseen items in the area and makes noise and lights when it finds something." },
    { "Xtransceiver", 621, 0, UI_NO_VALUE, "" },
};
static const Thing k_berries[] = {
    { "Cheri Berry", 149, 10, 8, "If held by a Pok\xC3\xA9mon, it recovers from paralysis." },
    { "Chesto Berry", 150, 10, 5, "" },
    { "Pecha Berry", 151, 10, 3, "" },
};
#define SOME(a) a, (int)(sizeof a / sizeof *a)
static const struct { const Thing *t; int n; } k_pocket[6] = {
    { SOME(k_items) }, { SOME(k_medicine) }, { SOME(k_machines) }, { SOME(k_berries) }, { SOME(k_keys) }, { NULL, 0 },
};
static const char *const k_pocket_name[6] = { "ITEMS", "MEDICINE", "TMs & HMs", "BERRIES", "KEY ITEMS", "FREE SPACE" };

static UiPageItem item_of(const Thing *t)
{
    UiPageItem q = { .id = t->id, .name = t->name, .icon = ui_item_icon((u16)t->id), .count = t->count, .text = t->text };

    q.move.name = q.move.text = "";
    if (t->id == 373) {
        q.move = (UiPageMove){ .there = 1, .name = "Thief", .type = 16, .kind = 0, .pp = 10, .maxpp = 10, .power = 40, .accuracy = 100, .text = "" };
    }
    return q;
}

static void answers(UiAnswers *a, const char *const *word, int n, int cur)
{
    int i;

    memset(a, 0, sizeof *a);
    a->n = a->total = n;
    a->cur = cur;
    a->longest = "";
    a->press_age = UI_NEVER;
    a->cur_age = 60;
    for (i = 0; i < n; i++) {
        a->label[i] = word[i];
    }
}

/* ---- the Bag.  own: 0 to 5 the pockets, 6 the actions of the seventh item (cur: the action), 7 the amount, 8 YES and NO,
 * 9 a sentence, 10 the amount of a sale, 11 its question, 12 an item is being moved, 13 the list between two rows ---- */

static UiBagPage g_bag;

int sample_bag(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const act[5] = { "USE", "GIVE", "TRASH", "TO FREE SPACE", "CANCEL" }, *const yn[2] = { "YES", "NO" }, *const ok[2] = { "OK", "BACK" };
    static const char *const say[14] = { "", "", "", "", "", "", "Super Repel is selected.", "Throw away how many Blue Flute?", "Is it OK to throw away 3 Blue Flute?",
                                         "Sorted items by type!", "Potion? How many will you sell?", "I can pay $450. Would that be OK?", "", "" };
    static const int step[14] = { 0, 0, 0, 0, 0, 0, UI_BAG_ACTIONS, UI_BAG_AMOUNT, UI_BAG_ASK, UI_BAG_SAY, UI_BAG_AMOUNT, UI_BAG_ASK, UI_BAG_LIST, UI_BAG_LIST };
    UiBagPage *const m = &g_bag;
    const int pocket = own < 6 ? own : own == 10 || own == 11 ? 1 : 0, at = own == 6 ? 6 : own >= 7 && own <= 11 ? 0 : cur, seen = m->seen > 0 ? m->seen : 7;
    int i, n = 0;

    if (t->bag == NULL || own > 13) {
        return -1;
    }
    m->in = *in;
    m->top.title = "BAG";
    m->step = step[own];
    m->n_pocket = 6;
    m->pocket = pocket;
    for (i = 0; i < 6; i++) {
        m->pockets[i].name = k_pocket_name[i];
        m->pockets[i].n = k_pocket[i].n;
    }
    m->n = k_pocket[pocket].n;
    m->first = at - seen / 2;
    if (!m->middle) {
        m->first = m->first > m->n - seen ? m->n - seen : m->first;
        m->first = m->first < 0 ? 0 : m->first;
    }
    m->slide = own == 13 ? 96 : 0;
    m->n_row = own == 13 ? seen + 1 : seen;
    m->cur = m->n > 0 ? at - m->first : -1;
    m->cur_age = 60;
    memset(m->row, 0, sizeof m->row);
    memset(&m->shown, 0, sizeof m->shown);
    m->shown.name = m->shown.text = "";
    for (i = 0; i < m->n_row; i++) {
        const int k = m->first + i;

        m->row[i].item.name = "";
        if (k >= 0 && k < m->n) {
            m->row[i].item = item_of(&k_pocket[pocket].t[k]);
            m->row[i].can_register = pocket == 4;
            m->row[i].registered = pocket == 4 && k == 1;
        }
    }
    if (m->n > 0) {
        m->shown = item_of(&k_pocket[pocket].t[at]);
    }
    m->empty = "It\xE2\x80\x99s empty.";
    m->said = say[own];
    m->moving = own == 12;
    m->amount = (own == 7 || own == 10) && cur > 0 ? (cur == 98 ? 999 : cur) : 3;
    m->amount_max = 999;
    m->price = own == 10 || own == 11 ? 450 : UI_NO_VALUE;
    m->money = 4820;
    answers(&m->ask, own == 6 ? act : own == 8 || own == 11 ? yn : ok, own == 6 ? 5 : own == 7 || own == 8 || own == 10 || own == 11 ? 2 : 0, own == 9 || own == 7 || own == 10 ? 0 : cur);
    m->hints.right = "";
    m->hints.n = 4;
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = "Choose";
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = "Back";
    m->hints.hint[2].key = "Up Down";
    m->hints.hint[2].what = "Move";
    m->hints.hint[3].key = "L R";
    m->hints.hint[3].what = "Pocket";
    t->bag(c, m);
    for (i = 0; i < 6; i++) {
        n = sample_spot(s, n, "pocket", i, &m->pockets[i].spot);
    }
    for (i = 0; i < m->n_row; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
        n = sample_spot(s, n, "mark", i, &m->row[i].mark_spot);
    }
    for (i = 0; i < m->ask.n; i++) {
        n = sample_spot(s, n, "answer", i, &m->ask.spot[i]);
    }
    n = sample_spot(s, n, "-10", -1, &m->less10);
    n = sample_spot(s, n, "-1", -1, &m->less);
    n = sample_spot(s, n, "+1", -1, &m->more);
    n = sample_spot(s, n, "+10", -1, &m->more10);
    return sample_hints(s, n, &m->hints);
}

/* ---- the shop.  own: 0 the goods, 1 how many, 2 YES and NO, 3 a sentence, 4 and 5 a shop for Battle Points and its question,
 * 6 and 7 the same with TMs, 8 and 9 a move tutor, 10 the list between two rows, 11 how many, cur is the amount ---- */

#include "ui_page_shop.inc"

static UiPageItem goods_of(const Thing *t)
{
    UiPageItem q = item_of(t);

    if (t->id >= 1000) {
        q.icon = NULL;
        q.move = (UiPageMove){ .there = 1, .name = t->name, .type = t->id - 1000, .text = t->text };
    }
    q.move.there |= t->id >= 328 && t->id < 428;
    return q;
}

static UiShopPage g_shop;

int sample_shop(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const struct { const Thing *t; int n; } goods[4] = { { SOME(k_mart) }, { SOME(k_points) }, { SOME(k_discs) }, { SOME(k_moves) } };
    static const int step[4] = { UI_SHOP_LIST, UI_SHOP_AMOUNT, UI_SHOP_ASK, UI_SHOP_SAY };
    static const char *const yn[2] = { "YES", "NO" }, *const ok[2] = { "OK", "BACK" }, *const title[4] = { "MART", "BATTLE POINTS", "BATTLE POINTS", "MOVE TUTOR" };
    const int kind = own < 4 || own >= 10 ? 0 : own / 2 - 1, seen = g_shop.seen > 0 ? g_shop.seen : 7;
    const int st = own < 4 ? own : own >= 10 ? own - 10 : (own & 1) * 2, asks = st == 1 || st == 2;
    const int amount = own == 11 ? cur : 0;
    static char say[160];
    UiShopPage *const m = &g_shop;
    const Thing *g;
    int i, n = 0;

    if (t->shop == NULL || own > 11) {
        return -1;
    }
    cur = own == 11 ? 3 : cur;
    g = goods[kind].t + cur;
    m->in = *in;
    m->top.title = title[kind];
    m->step = step[st];
    m->n = goods[kind].n + 1;
    m->first = cur - seen / 2;
    if (!m->middle) {
        m->first = m->first > m->n - seen ? m->n - seen : m->first;
        m->first = m->first < 0 ? 0 : m->first;
    }
    m->slide = own == 10 ? 96 : 0;
    m->n_row = own == 10 ? seen + 1 : seen;
    m->cur = cur - m->first;
    m->cur_age = 60;
    memset(m->row, 0, sizeof m->row);
    for (i = 0; i < m->n_row; i++) {
        const int k = m->first + i;

        m->row[i].item.name = "";
        m->row[i].item.count = m->row[i].price = UI_NO_VALUE;
        if (k >= 0 && k < m->n - 1) {
            m->row[i].item = goods_of(&goods[kind].t[k]);
            m->row[i].price = goods[kind].t[k].price;
        } else if (k == m->n - 1) {
            m->row[i].item.name = "Cancel";
        }
    }
    memset(&m->shown, 0, sizeof m->shown);
    m->shown.name = m->shown.text = "";
    m->shown.count = UI_NO_VALUE;
    if (cur < m->n - 1) {
        m->shown = goods_of(g);
    }
    m->pay = kind == 0 ? UI_PAY_MONEY : kind == 3 ? UI_PAY_ITEM : UI_PAY_POINTS;
    m->with = item_of(&(Thing){ "Red Shard", 72, 0, 12, "" });
    m->purse = amount > 0 ? 98760 : kind == 0 ? 4820 : kind == 3 ? 12 : 148;
    m->amount = amount > 0 ? amount : kind == 0 ? 12 : 1;
    m->amount_max = 999;
    m->price = cur < m->n - 1 ? g->price : 0;
    say[0] = '\0';
    if (st == 1) {
        snprintf(say, sizeof say, "%s? Certainly. How many would you like?", g->name);
    } else if (st == 2 && kind == 0) {
        snprintf(say, sizeof say, "%s, and you want %d. That will be $%d. OK?", g->name, m->amount, g->price * m->amount);
    } else if (st == 2) {
        snprintf(say, sizeof say, kind == 1 ? "%s will cost %d BP. Is that OK?" : kind == 2 ? "No. %s? That will be %d BP. OK?" : "%s. Got it. That will be %d Red Shards, OK?", g->name, g->price);
    } else if (st == 3) {
        snprintf(say, sizeof say, "Here you are! Thank you!");
    }
    m->said = say;
    m->more = st == 3;
    answers(&m->ask, st == 1 ? ok : yn, asks ? 2 : 0, 0);
    m->hints.right = "";
    m->hints.n = 3;
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = st == 1 ? "OK" : asks ? "Choose" : "Buy";
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = asks ? "Back" : "Leave";
    m->hints.hint[2].key = "+Pad";
    m->hints.hint[2].what = st == 1 ? "Amount" : "Move";
    t->shop(c, m);
    for (i = 0; i < m->n_row; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    for (i = 0; i < m->ask.n; i++) {
        n = sample_spot(s, n, "answer", i, &m->ask.spot[i]);
    }
    n = sample_spot(s, n, "-10", -1, &m->less10);
    n = sample_spot(s, n, "-1", -1, &m->less);
    n = sample_spot(s, n, "+1", -1, &m->more1);
    n = sample_spot(s, n, "+10", -1, &m->more10);
    return sample_hints(s, n, &m->hints);
}

/* The logo for any ground as the game would make it (engine/ui/title/logo_edge.c), read from the file SAMPLE_LOGO names:
 * its width and height, 32 bits each, then its dots.  Without one the pages have no logo. */
static const UiImage *sample_logo(void)
{
    static UiImage im;
    const char *name = getenv("SAMPLE_LOGO");
    FILE *f = im.rgba == NULL && name != NULL ? fopen(name, "rb") : NULL;
    u32 size[2];
    u8 *px;

    if (f != NULL) {
        if (fread(size, 4, 2, f) == 2 && size[0] <= 1024u && size[1] <= 1024u && (px = (u8 *)malloc((size_t)size[0] * size[1] * 4u)) != NULL) {
            if (fread(px, 4, (size_t)size[0] * size[1], f) == (size_t)size[0] * size[1]) {
                im.w = (int)size[0];
                im.h = (int)size[1];
                im.rgba = px;
            }
        }
        fclose(f);
    }
    return im.rgba != NULL ? &im : NULL;
}

/* ---- the title menu.  cur: the row, the save is 0; own: 0 all rows, 1 no save, 2 the third of five saves and the key system's settings,
 * 3 no scene behind it, 4 an update, 5 nothing is chosen, 6 long words ---- */

int sample_title(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static UiTitlePage page;
    static const char *const word[9] = { "", "NEW GAME", "MYSTERY GIFT", "BATTLE COMPETITION", "GAME SYNC SETTINGS", "NINTENDO WFC SETTINGS", "UNOVA LINK", "MULTIPLAYER", "SETTINGS" };
    static const char *const german[9] = { "", "NEUES SPIEL", "GEHEIMGESCHEHEN", "KAMPFTURNIER", "GAME-SYNC-EINSTELLUNGEN", "NINTENDO WFC-EINSTELLUNGEN", "EINALL-LINK", "MEHRSPIELER", "EINSTELLUNGEN" };
    static const char *const chip[UI_TITLE_CHIPS] = { "Style", "Version", "Mods", "Saves", "Update" }, *const key[UI_TITLE_CHIPS] = { "SELECT", "X", "Y", "R", "L" };
    UiTitlePage *const m = &page;
    int i, n = 0;

    if (t->title_menu == NULL || own > 6) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->version = in->look == 2 ? "WHITE 2" : "BLACK 2";
    m->top.title = "EIDOS";
    m->top.right = "";
    m->scene = own != 3;
    m->logo_fine = sample_logo();
    m->card.there = own != 1;
    m->card.none = "NO SAVES";
    m->card.label = own == 6 ? "WEITER" : "CONTINUE";
    m->card.name = own == 6 ? "Wintermoon" : "Nate";
    m->card.place = own == 6 ? "Unterirdische Ruinen\nZwei\xC3\xA4hniges Tor" : "Castelia City";
    m->card.time_label = "TIME";
    m->card.time = own == 6 ? "999:59" : "24:37";
    m->card.seen_label = own == 6 ? "GESEHEN" : "Pok\xC3\xA9" "dex";
    m->card.seen = own == 6 ? "649" : "34";
    m->card.badges_label = own == 6 ? "ORDEN" : "Badges";
    m->card.badges = "3";
    m->card.n_badge = 3;
    m->card.player = ui_trainer_front((u16)(own == 2));
    m->card.n_mon = 5;
    sample_party(m->card.mon);
    m->card.saved = m->card.date = "";
    m->card.keys_label = "Key System Settings";
    m->card.save = 3;
    m->card.n_save = own == 2 || own == 6 ? 5 : 1;
    m->card.n_key = own == 2 ? 3 : 0;
    m->card.key[0].name = "Challenge Mode";
    m->card.key[1].name = "White Forest";
    m->card.key[2].name = "Iron Chamber";
    for (i = 1; i < 9; i++) {
        if (own == 1 && (i == 3 || i == 4)) {
            continue;
        }
        m->row[m->n_row++].label = own == 6 ? german[i] : word[i];
    }
    m->on_card = m->card.there && cur == 0 && own != 5;
    m->cur = own == 5 ? -1 : cur - m->card.there;
    m->press_age = 100;
    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        m->chip[i].shown = i < UI_TITLE_UPDATE || own == 4;
        m->chip[i].lit = own == 4 && i == 2;
        m->chip[i].label = chip[i];
        m->chip[i].value = "";
        m->chip[i].key = key[i];
    }
    m->hints.right = "";
    m->hints.hint[0].key = "A";
    m->hints.hint[0].what = "Choose";
    m->hints.hint[1].key = "B";
    m->hints.hint[1].what = "Back";
    m->hints.n = 2;
    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        if (m->chip[i].shown) {
            m->hints.hint[m->hints.n].key = key[i];
            m->hints.hint[m->hints.n++].what = chip[i];
        }
    }
    t->title_menu(c, m);
    n = sample_spot(s, n, "save", -1, &m->card.spot);
    n = sample_spot(s, n, "before", -1, &m->card.before);
    n = sample_spot(s, n, "after", -1, &m->card.after);
    for (i = 0; i < m->n_row; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    for (i = 0; i < UI_TITLE_CHIPS; i++) {
        n = sample_spot(s, n, "chip", i, &m->chip[i].spot);
    }
    return sample_hints(s, n, &m->hints);
}

/* ---- the save files.  cur: the row; own: 0 the second of three saves, 1 no save, 2 long words and a long path, 3 no scene,
 * 4 a file is being chosen, 5 it did not work, 6 a system without a file dialog, 7 one save ---- */

int sample_saves(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static UiSavesPage page;
    UiSavesPage *const m = &page;
    int i, n = 0;

    if (t->saves == NULL || own > 7 || cur >= UI_SAVES_ROWS || (own == 1 && cur == 1)) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->top.title = own == 2 ? "SPEICHERST\xC3\x84NDE" : "SAVES";
    m->top.right = own == 1 ? "NO SAVES" : own == 2 ? "12 SPEICHERST\xC3\x84NDE" : own == 7 ? "1 SAVE" : "3 SAVES";
    m->scene = own != 3;
    m->logo_fine = sample_logo();
    m->card.there = own != 1;
    m->card.none = "No save yet.";
    m->card.label = own == 2 ? "WEITER" : "CONTINUE";
    m->card.name = own == 2 ? "Wintermoon" : "Rosa";
    m->card.place = own == 2 ? "Unterirdische Ruinen\nZwei\xC3\xA4hniges Tor" : "Route 19";
    m->card.time_label = "TIME";
    m->card.time = own == 2 ? "999:59" : "2:40";
    m->card.seen_label = own == 2 ? "GESEHEN" : "SEEN";
    m->card.seen = own == 2 ? "649" : "23";
    m->card.badges_label = own == 2 ? "ORDEN" : "BADGES";
    m->card.badges = own == 2 ? "8" : "1";
    m->card.n_badge = own == 2 ? 8 : 1;
    m->card.player = ui_trainer_front(1);
    m->card.n_mon = own == 2 ? 6 : 5;
    sample_party(m->card.mon);
    m->card.saved = "Last saved: 12/28/2026  16:00";
    m->card.date = "12/28/2026  16:00";
    m->card.keys_label = "Key System Settings";
    m->card.save = own == 2 ? 11 : own == 7 ? 1 : 2;
    m->card.n_save = own == 2 ? 12 : own == 7 ? 1 : 3;
    m->row[0].label = own == 2 ? "IMPORTIEREN" : "IMPORT";
    m->row[0].note = own == 6 ? "Add from the import folder." : own == 2 ? "Eine Speicherdatei als neuen Spielstand anlegen." : "Add a save file as a new save.";
    m->row[1].label = own == 2 ? "EXPORTIEREN" : "EXPORT";
    m->row[1].note = own == 6 ? "Copy to the export folder." : own == 2 ? "Diesen Spielstand in eine Datei kopieren." : "Copy this save to a file.";
    m->row[1].off = own == 1;
    m->cur = cur;
    m->cur_age = 100;
    m->busy = own == 4;
    m->say_bad = own == 5;
    m->say = own == 4 ? "Waiting for the file dialog..." : own == 5 ? "The file could not be written."
             : own == 2 ? "Gespeichert unter E:/Eigene Dateien/Spiele/Sicherungen/Pok\xC3\xA9mon/Schwarze Edition 2/Wintermoon 999-59.sav" : "";
    m->n_folder = own == 6 ? 2 : 0;
    m->folder_label[0] = "Import folder:";
    m->folder_label[1] = "Export folder:";
    m->folder[0] = "ux0:data/eidos/import/black2";
    m->folder[1] = "ux0:data/eidos/export/black2";
    m->hints.right = "";
    if (own != 4) {
        m->hints.hint[0].key = "A";
        m->hints.hint[0].what = cur == 0 ? "Import" : "Export";
        m->hints.hint[1].key = "Left Right";
        m->hints.hint[1].what = "Save";
        m->hints.hint[2].key = "B";
        m->hints.hint[2].what = "Back";
        m->hints.n = 3;
    }
    t->saves(c, m);
    n = sample_spot(s, n, "before", -1, &m->card.before);
    n = sample_spot(s, n, "after", -1, &m->card.after);
    for (i = 0; i < UI_SAVES_ROWS; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    return sample_hints(s, n, &m->hints);
}
