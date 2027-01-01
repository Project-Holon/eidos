/*
 * tests/ui_page_samples_pc.c -- the PC boxes of ui_page_samples.c.
 */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "kit.h"
#include "ui_page_samples.h"

/* own: what is open */
enum {
    LOOK, MENU, BOX_MENU, MARKS, WALLS, BOXES, RELEASE, EMPTY, HAND, HAND_ITEM, FILTER, BY_TYPE, BY_NATURE, BY_GENDER, BY_MARK, FILTER_ON, REFUSED, LONG, EGG,
    BY_LETTER, BY_ABILITY
};

#define WALLS_N 24
#define HERB 219
#define BELL 218

static const u16 k_box[UI_PC_PARTY] = { 504, 519, 509, 0,   506, 517, 535, 0, 524, 527, 529, 0,   532, 540, 543,
                                        546, 548, 0,   551, 0,   554, 557, 559, 568, 0, 572, 574, 577, 0,   0 };
static const u16 k_party[6] = { 498, 519, 509, 517, 506, 0 };
static const char *const k_wall_name[WALLS_N] = {
    "FOREST", "CITY", "DESERT", "SAVANNA", "CRAG", "VOLCANO", "SNOW", "CAVE", "BEACH", "SEAFLOOR", "RIVER", "SKY", "POK\xC3\x89 CENTER", "MACHINE", "CHECKS",
    "SIMPLE", "MONOCHROME", "TEAM PLASMA", "MOVIE", "PWT", "KYUREM 1", "KYUREM 2", "RESHIRAM", "ZEKROM"
};
static const char *const k_nature[25] = {
    "Hardy", "Lonely", "Brave", "Adamant", "Naughty", "Bold", "Docile", "Relaxed", "Impish", "Lax", "Timid", "Hasty", "Serious",
    "Jolly", "Naive", "Modest", "Mild", "Quiet", "Bashful", "Rash", "Calm", "Gentle", "Sassy", "Careful", "Quirky"
};
static const char *const k_ability[12] = {
    "Battle Armor", "Big Pecks", "Bad Dreams", "Blaze", "Compound Eyes", "Contrary", "Cute Charm", "Damp", "Effect Spore", "Gluttony", "Hustle", "Poison Point"
};
static UiPcPage g_pc;

/* The game's own wallpapers, as pc_page.c reads them. */
static const UiImage *wall(int n)
{
    static UiImage im[WALLS_N];
    int i;

    if (im[n].rgba == NULL) {
        im[n] = ui_arc_screen(UI_ARC_PCBOX, 14u + (u32)n, 13u, 38u + (u32)n, 168, 160);
        for (i = 3; im[n].rgba != NULL && i < 168 * 160 * 4; i += 4) {
            ((u8 *)im[n].rgba)[i] = 255;
        }
    }
    return im[n].rgba != NULL ? &im[n] : NULL;
}

static const char *species_name(int sp)
{
    static const struct {
        int species;
        const char *name;
    } k_name[] = { { 498, "Tepig" }, { 504, "Patrat" }, { 506, "Lillipup" }, { 509, "Purrloin" }, { 517, "Munna" }, { 519, "Pidove" }, { 524, "Roggenrola" },
                   { 527, "Woobat" }, { 529, "Drilbur" }, { 532, "Timburr" }, { 535, "Tympole" }, { 540, "Sewaddle" }, { 543, "Venipede" }, { 546, "Cottonee" },
                   { 548, "Petilil" }, { 551, "Sandile" }, { 554, "Darumaka" }, { 557, "Dwebble" }, { 559, "Scraggy" }, { 568, "Trubbish" }, { 572, "Minccino" },
                   { 574, "Gothita" }, { 577, "Solosis" } };
    size_t i;

    for (i = 0; i < sizeof k_name / sizeof k_name[0]; i++) {
        if (k_name[i].species == sp) {
            return k_name[i].name;
        }
    }
    return "";
}

static void places(UiPcPage *m, int own)
{
    int i;

    for (i = 0; i < UI_PC_PLACES; i++) {
        const int sp = i >= UI_PC_PARTY ? k_party[i - UI_PC_PARTY] : own == EMPTY ? 0 : k_box[i];

        m->place[i].name = "";
        m->place[i].gender = 2;
        if (sp != 0) {
            m->place[i].icon = ui_mon_icon((u16)sp, 0, 0, 0);
            m->place[i].level = 9;
            m->place[i].name = species_name(sp);
        }
    }
    if (own != EMPTY) {
        m->place[13].held = m->place[4].held = 1;
    }
}

static void who(UiPcPage *m, int at, int own)
{
    static char number[16];
    const int sp = at < 0 ? 0 : at >= UI_PC_PARTY ? k_party[at - UI_PC_PARTY] : own == EMPTY ? 0 : k_box[at];
    int i;

    m->who.name = m->who.number = m->who.level = m->who.nature = m->who.ability = m->who.item = m->who.item_text = m->who.met = "";
    m->who.gender = 2;
    for (i = 0; i < 4; i++) {
        m->who.move[i] = "";
    }
    m->who.there = sp != 0;
    m->who.egg = own == EGG;
    if (sp == 0 || own == EGG) {
        m->who.name = own == EGG ? "Egg" : "";
        return;
    }
    snprintf(number, sizeof number, "No.%d", sp);
    m->who.name = species_name(sp);
    m->who.number = number;
    m->who.level = "Lv.9";
    m->who.gender = 1;
    m->who.type[0] = sp == 540 ? 6 : 0;
    m->who.type[1] = sp == 540 ? 11 : 0;
    m->who.picture = ui_mon_front((u16)sp, 0, 1, 0);
    m->who.nature = "Jolly";
    m->who.ability = "Swarm";
    m->who.item = at == 13 ? "Mental Herb" : "None";
    m->who.marks = 18;
}

static void rows(UiPcPage *m, int n, const char *const *label, int cur)
{
    int i;

    m->n_row = n;
    m->row_cur = cur;
    for (i = 0; i < n; i++) {
        m->row[i].label = label[i];
    }
}

static void choices(UiPcPage *m, int own, int cur)
{
    static char letter[36][4];
    const int n = own == BY_TYPE ? 18 : own == BY_NATURE ? 26 : own == BY_GENDER ? 4 : own == BY_MARK ? 7 : own == BY_LETTER ? 27 : 13;
    const int seen = m->choice.seen > 0 ? m->choice.seen : UI_PC_CHOICES;
    int i;

    m->choice.of = own == BY_TYPE ? UI_PC_BY_TYPE : own == BY_NATURE ? UI_PC_BY_NATURE : own == BY_GENDER ? UI_PC_BY_GENDER : own == BY_MARK ? UI_PC_BY_MARK
                   : own == BY_LETTER ? UI_PC_BY_NAME : UI_PC_BY_ABILITY;
    m->choice.letters = own == BY_LETTER;
    m->choice.n = n;
    m->choice.cur = cur % n;
    m->choice.first = m->choice.cur >= seen ? m->choice.cur - seen + 1 : 0;
    m->choice.ask = own == BY_TYPE ? "Choose a type." : own == BY_GENDER ? "Choose a gender." : own == BY_LETTER ? "Choose the first letter." : "Choose a mark.";
    m->choice.note = own == BY_NATURE ? "Attack goes up, Defense goes down." : own == BY_ABILITY ? "Contact with the Pok\xC3\xA9mon may poison the attacker." : "";
    m->choice.what = m->choice.letter = "";
    for (i = 0; i < UI_PC_CHOICES; i++) {
        const int k = m->choice.first + i;

        m->choice.row[i].label = "";
        m->choice.row[i].type = UI_NO_VALUE;
        if (k >= n) {
            continue;
        }
        letter[i][0] = (char)('A' + k - 1);
        m->choice.row[i].label = k == 0 ? "-" : own == BY_NATURE ? k_nature[k - 1] : own == BY_GENDER ? "Unknown" : own == BY_LETTER ? letter[i]
                                 : own == BY_ABILITY ? k_ability[k - 1] : "";
        m->choice.row[i].type = own == BY_TYPE && k > 0 ? k - 1 : UI_NO_VALUE;
        m->choice.row[i].set = own == BY_MARK ? k == 2 || k == 5 : own == BY_TYPE && k == 7;
        m->choice.row[i].off = own == BY_LETTER && (k == 17 || k == 24);
    }
}

static void filter(UiPcPage *m, int own, int cur)
{
    static const char *const label[UI_PC_CONDITIONS] = { "Name", "Type", "Nature", "Ability", "Gender", "Held Item", "Mark" };
    const int any = own == BY_TYPE || own == BY_NATURE || own == BY_GENDER || own == BY_MARK || own == FILTER_ON || (own == FILTER && cur > 0);
    int i;

    m->filter.sign.label = "FILTER";
    m->filter.turn.label = own == FILTER_ON ? "OFF" : "ON";
    m->filter.reset.label = "RESET";
    m->filter.turn.off = m->filter.reset.off = !any;
    m->filter.on = own == FILTER_ON;
    m->filter.here = 1;
    m->filter.shows = any;
    m->filter.cur = own == FILTER ? cur % 9 : own == BY_TYPE ? 1 : own == BY_NATURE ? 2 : own == BY_ABILITY ? 3 : own == BY_GENDER ? 4 : own == BY_MARK ? 6 : 0;
    m->filter.found = any ? "7 Pok\xC3\xA9mon in your Boxes match." : "";
    m->filter.found_brief = any ? "7 match in all Boxes" : "";
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        m->filter.row[i].label = label[i];
        m->filter.row[i].value = any && i == 1 ? "BUG" : any && i == 2 ? "Jolly" : "-";
        m->filter.row[i].set = any && (i == 1 || i == 2);
        m->filter.row[i].type = any && i == 1 ? 6 : UI_NO_VALUE;
    }
    for (i = 0; i < UI_PC_PLACES; i++) {
        m->place[i].miss = any && i != 13 && i != 21;
    }
}

static void what(UiPcPage *m, int own, int cur)
{
    static const char *const menu[5] = { "SUMMARY", "HELD ITEMS", "MARKING", "RELEASE", "CANCEL" };
    static const char *const box[5] = { "BOX LIST", "WALLPAPER", "NAME", "FILTER POK\xC3\x89MON", "CANCEL" }, *const yes[2] = { "YES", "NO" };
    static const char *const species[12] = { "Emboar", "Samurott", "Watchog", "Stoutland", "Liepard", "Unfezant", "Zebstrika", "Gigalith", "Swoobat", "Excadrill", "MORE", "CANCEL" };
    static const int k_open[21] = { UI_PC_LOOK, UI_PC_MENU, UI_PC_MENU, UI_PC_MARK, UI_PC_WALLPAPERS, UI_PC_BOXLIST, UI_PC_ASK, UI_PC_LOOK, UI_PC_LOOK, UI_PC_LOOK,
                                    UI_PC_FILTER, UI_PC_CHOICE, UI_PC_CHOICE, UI_PC_CHOICE, UI_PC_CHOICE, UI_PC_LOOK, UI_PC_LOOK, UI_PC_MENU, UI_PC_LOOK, UI_PC_CHOICE, UI_PC_CHOICE };
    int i;

    m->open = k_open[own % 21];
    switch (own) {
    case MENU:
    case MARKS:
        rows(m, 5, menu, 0);
        m->words = own == MARKS ? "Touch the Mark!" : "Sewaddle is selected.";
        m->marks = 18;
        m->mark_cur = cur % 8;
        break;
    case BOX_MENU:
        rows(m, 5, box, cur % 5);
        m->at = UI_PC_AT_NAME;
        m->words = "What do you want to do with this Box?";
        break;
    case LONG:
        rows(m, 12, species, cur % 12);
        m->row_first = m->row_cur > 7 ? m->row_cur - 7 : 0;
        m->words = "Choose a Pok\xC3\xA9mon.";
        break;
    case RELEASE:
        rows(m, 2, yes, 1);
        m->words = "Release this Pok\xC3\xA9mon?";
        break;
    case WALLS:
        rows(m, WALLS_N, k_wall_name, cur % 25);
        for (i = 0; i < WALLS_N; i++) {
            m->row[i].wall = wall(i);
        }
        m->row[WALLS_N].label = "CANCEL";
        m->n_row = WALLS_N + 1;
        m->words = "Pick the wallpaper.";
        break;
    case BOXES:
        m->box_cur = cur % 24;
        m->words = "Jump to which Box?";
        break;
    case HAND:
    case HAND_ITEM:
        m->hand.on = 1;
        m->hand.item = own == HAND_ITEM;
        m->hand.over = cur;
        m->hand.icon = own == HAND ? ui_mon_icon(540, 0, 0, 0) : ui_item_icon(BELL);
        m->words = own == HAND ? "Carrying Sewaddle." : "Venipede will hold Soothe Bell.";
        if (own == HAND) {
            m->place[13].icon = NULL;
        }
        break;
    case REFUSED:
        m->words = "That's your last Pok\xC3\xA9mon!";
        m->words_bad = 1;
        break;
    default:
        break;
    }
}

int sample_pc(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const keys[7][2] = { { "A", "Pick up" }, { "B", "Leave" }, { "X", "Menu" }, { "Y", "Summary" }, { "L R", "Box" }, { "SELECT", "Box list" },
                                            { "Arrows", "Move" } };
    static char name[UI_PC_BOXES][16];
    UiPcPage *const m = &g_pc;
    const int seen = m->choice.seen;
    int i, n = 0;

    if (t->pc == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->choice.seen = seen;
    m->in = *in;
    m->top.title = own >= FILTER && own != FILTER_ON ? "FILTER POK\xC3\x89MON" : "MOVE POK\xC3\x89MON";
    m->top.right = "";
    m->words = "";
    m->at = own == LOOK || own == EMPTY || own == EGG ? (cur >= 90 ? UI_PC_AT_ACT + cur - 90 : cur) : 13;
    m->at_lit = 1;
    m->chosen = own == HAND || own == HAND_ITEM ? UI_NO_VALUE : m->at;
    m->n_box = UI_PC_BOXES;
    for (i = 0; i < UI_PC_BOXES; i++) {
        snprintf(name[i], sizeof name[i], "BOX %d", i + 1);
        m->boxes[i].name = name[i];
        m->boxes[i].n = i == 0 ? own == EMPTY ? 0 : 22 : i == 1 ? 30 : i == 2 ? 11 : 0;
        m->boxes[i].wall_name = k_wall_name[i];
        m->boxes[i].hue = 0x70B870u;
        m->boxes[i].miss = own == FILTER_ON && i > 2;
    }
    m->wall = wall(own == EMPTY ? 15 : 0);
    m->label.nature = "NATURE";
    m->label.ability = "ABILITY";
    m->label.item = "ITEM";
    m->label.moves = "MOVES";
    m->label.met = "";
    m->close.label = "CANCEL";
    m->mark[6].label = "OK";
    m->mark[7].label = "CANCEL";
    m->hints.n = 7;
    m->hints.right = "";
    for (i = 0; i < 7; i++) {
        m->hints.hint[i].key = keys[i][0];
        m->hints.hint[i].what = keys[i][1];
    }
    places(m, own);
    who(m, own == HAND || own == HAND_ITEM ? cur : m->at < UI_PC_PLACES ? m->at : 13, own);
    what(m, own, cur);
    filter(m, own, cur);
    m->n_act = 3;
    m->act[0].label = "Box list";
    m->act[1].label = "Wallpaper";
    m->act[2].label = "Name";
    if (m->open == UI_PC_CHOICE) {
        choices(m, own, cur);
    }
    if (m->open != UI_PC_LOOK) {
        m->hints.n = 2;
        m->hints.hint[0].what = "Choose";
        m->hints.hint[1].what = "Back";
    }
    t->pc(c, m);
    for (i = 0; i < UI_PC_PLACES; i++) {
        n = sample_spot(s, n, "place", i, &m->place[i].spot);
    }
    for (i = 0; i < UI_PC_BOXES; i++) {
        n = sample_spot(s, n, "sign", i, &m->boxes[i].spot);
        n = sample_spot(s, n, "box", i, &m->boxes[i].file);
    }
    for (i = 0; i < UI_PC_ROWS; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    for (i = 0; i < UI_PC_MARKS; i++) {
        n = sample_spot(s, n, "mark", i, &m->mark[i].spot);
    }
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        n = sample_spot(s, n, "condition", i, &m->filter.row[i].spot);
    }
    for (i = 0; i < UI_PC_CHOICES; i++) {
        n = sample_spot(s, n, "choice", i, &m->choice.row[i].spot);
    }
    for (i = 0; i < m->n_act; i++) {
        n = sample_spot(s, n, "act", i, &m->act[i].spot);
    }
    n = sample_spot(s, n, "back", -1, &m->row_back);
    n = sample_spot(s, n, "on", -1, &m->row_on);
    n = sample_spot(s, n, "turn", -1, &m->filter.turn.spot);
    n = sample_spot(s, n, "reset", -1, &m->filter.reset.spot);
    n = sample_spot(s, n, "sign", -1, &m->filter.sign.spot);
    n = sample_spot(s, n, "prev", -1, &m->prev);
    n = sample_spot(s, n, "name", -1, &m->name);
    n = sample_spot(s, n, "next", -1, &m->next);
    return sample_hints(s, n, &m->hints);
}
