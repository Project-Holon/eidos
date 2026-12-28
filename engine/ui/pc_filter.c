/*
 * engine/ui/pc_filter.c -- the PC's filter, as Black 2 and White 2 have it
 * ("Filter Pokemon"), for the pages a theme draws: seven conditions, and
 * what does not meet them all is shown grey.  Names and counts are read
 * while the game runs, so what a mod adds is in the lists.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "assets.h"
#include "game_text.h"
#include "pc_box.h"
#include "pc_filter.h"
#include "ui_lang.h"
#include "bw_limits.h"
#include "type_chart.h"

#if defined(__GNUC__) || defined(__clang__)
#define PCF_WEAK __attribute__((weak))
#else
#define PCF_WEAK
#endif

extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) PCF_WEAK;
extern u32 ZUKAN_SAVE_IsCaught(void *save, u16 species) PCF_WEAK;

/* message banks of a/0/0/2 */
#define BANK_SPECIES 70
#define BANK_ABILITY 182
#define BANK_ABILITY_TEXT 183
#define BANK_NATURE  24

/* POKE_TOOL_GetBoxValue's parameters */
enum { P_SPECIES = 0x05, P_ITEM = 0x06, P_ABILITY = 0x0A, P_MARKS = 0x0B, P_EGG = 0x4C, P_GENDER = 0x6E, P_NATURE = 0x70,
       P_TYPE1 = 0xAE, P_TYPE2 = 0xAF };

#define NATURES 25
#define NOT_SET (-1)
#define LETTERS_MAX 128
#define BOXES   PCB_BOXES_MAX

static const char *const k_mark[6] = { "\xE2\x97\x8F", "\xE2\x96\xB2", "\xE2\x96\xA0", "\xE2\x99\xA5", "\xE2\x98\x85", "\xE2\x97\x86" };

static int g_want[UI_PC_CONDITIONS] = { NOT_SET, NOT_SET, NOT_SET, NOT_SET, NOT_SET, NOT_SET, 0 };
static int g_on;
static u8 g_hits[BOXES];
static int g_known;             /* g_hits is of the conditions as they are */
static int g_watched;           /* the box looked at last */

/* the open list */
static int g_of, g_letters, g_first, g_fresh;
static u32 g_letter;            /* the first letter whose names are listed */
static u16 *g_id;               /* the names' species or abilities */
static int g_n_id, g_cap_id;
static u16 g_sign[LETTERS_MAX]; /* the first letters */
static u8 g_sign_off[LETTERS_MAX];
static int g_n_sign;

/* ---- what is a hit ---- */

static int is_set(int row)
{
    return row == UI_PC_BY_MARK ? g_want[row] != 0 : g_want[row] != NOT_SET;
}

int pc_filter_set(void)
{
    int i;

    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        if (is_set(i)) {
            return 1;
        }
    }
    return 0;
}

int pc_filter_hit(int slot, int box)
{
    int i;

    if (pcbox_mon(slot, box) == NULL) {
        return 0;
    }
    if (is_set(UI_PC_BY_MARK) && ((int)pcbox_mon_value(slot, box, P_MARKS) & g_want[UI_PC_BY_MARK]) != g_want[UI_PC_BY_MARK]) {
        return 0;
    }
    for (i = 0; i < UI_PC_BY_MARK; i++) {
        int is;

        if (!is_set(i)) {
            continue;
        }
        if (pcbox_mon_value(slot, box, P_EGG) != 0) {
            return 0;           /* the filter tells nothing of what is in an Egg */
        }
        is = i == UI_PC_BY_NAME ? P_SPECIES : i == UI_PC_BY_TYPE ? P_TYPE1 : i == UI_PC_BY_NATURE ? P_NATURE
             : i == UI_PC_BY_ABILITY ? P_ABILITY : i == UI_PC_BY_GENDER ? P_GENDER : P_ITEM;
        is = (int)pcbox_mon_value(slot, box, (u32)is);
        if (i == UI_PC_BY_ITEM) {
            is = is == 0;       /* choice 1 holds one, choice 2 does not */
        }
        if (is != g_want[i] && !(i == UI_PC_BY_TYPE && (int)pcbox_mon_value(slot, box, P_TYPE2) == g_want[i])) {
            return 0;
        }
    }
    return 1;
}

static void count(int box)
{
    int i, n = 0;

    for (i = 0; i < PCB_SLOT_PARTY0; i++) {
        n += pc_filter_hit(i, box);
    }
    g_hits[box] = (u8)n;
}

void pc_filter_watch(int boxes)
{
    int i;

    if (!pc_filter_set()) {
        memset(g_hits, 0, sizeof g_hits);
        g_on = 0;
        g_known = 0;
        return;
    }
    boxes = ui_min(boxes, BOXES);
    if (!g_known) {
        memset(g_hits, 0, sizeof g_hits);
        for (i = 0; i < boxes; i++) {
            count(i);
        }
        g_known = 1;
        return;
    }
    if (boxes > 0) {
        g_watched = (g_watched + 1) % boxes;
        count(g_watched);
        count(ui_clamp(pcbox_current_box(), 0, boxes - 1));
    }
}

int pc_filter_box_hits(int box)
{
    return box >= 0 && box < BOXES ? g_hits[box] : 0;
}

int pc_filter_found(void)
{
    int i, n = 0;

    for (i = 0; i < BOXES; i++) {
        n += g_hits[i];
    }
    return n;
}

int pc_filter_next(int box, int way, int boxes)
{
    int i;

    for (i = 1; i <= boxes; i++) {
        const int b = (box + way * i % boxes + boxes) % boxes;

        if (pc_filter_box_hits(b) > 0) {
            return b;
        }
    }
    return -1;
}

int pc_filter_on(void)
{
    return g_on;
}

int pc_filter_turn(int on)
{
    if (on && !pc_filter_set()) {
        return 0;
    }
    g_on = on;
    return 1;
}

void pc_filter_clear(int row)
{
    g_want[row] = row == UI_PC_BY_MARK ? 0 : NOT_SET;
    g_known = 0;
}

void pc_filter_reset(void)
{
    int i;

    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        pc_filter_clear(i);
    }
    g_on = 0;
}

void pc_filter_end(void)
{
    if (g_on || pc_filter_set()) {
        pc_filter_reset();
    }
    free(g_id);
    g_id = NULL;
    g_n_id = g_cap_id = 0;
}

/* ---- the words ---- */

const char *pc_filter_name(int row)
{
    static const char *const k_name[UI_PC_CONDITIONS] = { "Name", "Type", "Nature", "Ability", "Gender", "Held Item", "Mark" };

    return ui_tr(k_name[row]);
}

static const char *species_name(int id)
{
    return ui_game_line(2, BANK_SPECIES, (u32)id);
}

static const char *ability_name(int id)
{
    return ui_game_line(2, BANK_ABILITY, (u32)id);
}

static const char *gender_name(int g)
{
    static char t[3][32];
    static const char *const k_name[3] = { "Male", "Female", "Unknown" };

    snprintf(t[g], sizeof t[g], "%s%s", ui_tr(k_name[g]), g == 0 ? " \xE2\x99\x82" : g == 1 ? " \xE2\x99\x80" : "");
    return t[g];
}

int pc_filter_marks(void)
{
    return g_want[UI_PC_BY_MARK];
}

const char *pc_filter_value(int row)
{
    static char marks[32];
    const int v = g_want[row];
    int i;

    if (!is_set(row)) {
        return "-";
    }
    switch (row) {
    case UI_PC_BY_NAME:    return species_name(v);
    case UI_PC_BY_TYPE:    return ui_type_name(v);
    case UI_PC_BY_NATURE:  return ui_game_line(2, BANK_NATURE, (u32)v);
    case UI_PC_BY_ABILITY: return ability_name(v);
    case UI_PC_BY_GENDER:  return gender_name(v);
    case UI_PC_BY_ITEM:    return v == 0 ? ui_tr("YES") : ui_tr("NO");
    default:
        marks[0] = '\0';
        for (i = 0; i < 6; i++) {
            if ((v >> i) & 1) {
                strcat(marks, k_mark[i]);
            }
        }
        return marks;
    }
}

/* ---- the lists ---- */

/* The letter a name is found under: a capital without its accent, a kana,
 * a Hangul syllable's first consonant. */
static u32 first_letter(const char *s)
{
    static const char k_plain[] = "AAAAAAACEEEEIIIIDNOOOOO*OUUUUYTS";     /* U+00C0 on */
    static const u16 k_jamo[19] = { 0x3131, 0x3132, 0x3134, 0x3137, 0x3138, 0x3139, 0x3141, 0x3142, 0x3143, 0x3145, 0x3146,
                                    0x3147, 0x3148, 0x3149, 0x314A, 0x314B, 0x314C, 0x314D, 0x314E };
    const u8 *p = (const u8 *)s;
    u32 u = p[0];

    if (u >= 0xE0 && u < 0xF0 && p[1] != 0 && p[2] != 0) {
        u = (u & 15u) << 12 | (p[1] & 63u) << 6 | (p[2] & 63u);
    } else if (u >= 0xC0 && u < 0xE0 && p[1] != 0) {
        u = (u & 31u) << 6 | (p[1] & 63u);
    }
    if (u >= 'a' && u <= 'z') {
        u -= 32u;
    } else if (u >= 0xE0 && u <= 0xFE) {
        u -= 32u;
    } else if (u >= 0xAC00 && u <= 0xD7A3) {
        u = k_jamo[(u - 0xAC00u) / 588u];
    }
    return u >= 0xC0 && u <= 0xDF && k_plain[u - 0xC0] != '*' ? (u32)k_plain[u - 0xC0] : u;
}

static int caught(int species)
{
    PcBoxView v;
    void *save;

    pcbox_view(&v);
    save = v.game_data != NULL && ZUKAN_SAVE_GetFromGameData != NULL ? ZUKAN_SAVE_GetFromGameData(v.game_data) : NULL;
    return save != NULL && ZUKAN_SAVE_IsCaught != NULL && ZUKAN_SAVE_IsCaught(save, (u16)species) != 0;
}

/* The last species or ability there is a name for. */
static int last_id(void)
{
    int n;

    if (g_of == UI_PC_BY_NAME) {
        return (int)bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST);
    }
    for (n = 1; n < 0xFFFF && ability_name(n)[0] != '\0'; n++) {
    }
    return n - 1;
}

static const char *id_name(int id)
{
    return g_of == UI_PC_BY_NAME ? species_name(id) : ability_name(id);
}

static int sign_order(const void *a, const void *b)
{
    return (int)*(const u16 *)a - (int)*(const u16 *)b;
}

static int find_sign(u32 u)
{
    int i;

    for (i = 0; i < g_n_sign; i++) {
        if (g_sign[i] == u) {
            return i;
        }
    }
    return -1;
}

static void add_sign(u32 u)
{
    if (u != 0 && u < 0x10000u && g_n_sign < LETTERS_MAX && find_sign(u) < 0) {
        g_sign[g_n_sign++] = (u16)u;
    }
}

/* The first letters of all names; grey the ones the player has nothing for. */
static void list_letters(void)
{
    const int last = last_id();
    int i, latin = 0;

    g_letters = 1;
    g_n_sign = 0;
    for (i = 1; i <= last; i++) {
        add_sign(first_letter(id_name(i)));
    }
    for (i = 0; i < g_n_sign; i++) {
        latin |= g_sign[i] >= 'A' && g_sign[i] <= 'Z';
    }
    for (i = 'A'; latin && i <= 'Z'; i++) {
        add_sign((u32)i);
    }
    qsort(g_sign, (size_t)g_n_sign, sizeof g_sign[0], sign_order);
    memset(g_sign_off, 1, sizeof g_sign_off);
    for (i = 1; i <= last; i++) {
        const int at = find_sign(first_letter(id_name(i)));

        if (at >= 0 && g_sign_off[at] && (g_of != UI_PC_BY_NAME || caught(i))) {
            g_sign_off[at] = 0;
        }
    }
}

static int name_order(const void *a, const void *b)
{
    const int d = strcmp(id_name(*(const u16 *)a), id_name(*(const u16 *)b));

    return d != 0 ? d : (int)*(const u16 *)a - (int)*(const u16 *)b;
}

static void list_names(u32 letter)
{
    const int last = last_id();
    int i;

    g_letters = 0;
    g_letter = letter;
    g_n_id = 0;
    for (i = 1; i <= last; i++) {
        if (first_letter(id_name(i)) != letter || (g_of == UI_PC_BY_NAME && !caught(i))) {
            continue;
        }
        if (g_n_id == g_cap_id) {
            u16 *more = (u16 *)realloc(g_id, (size_t)(g_cap_id + 64) * sizeof *more);

            if (more == NULL) {
                break;
            }
            g_id = more;
            g_cap_id += 64;
        }
        g_id[g_n_id++] = (u16)i;
    }
    if (g_n_id > 0) {
        qsort(g_id, (size_t)g_n_id, sizeof g_id[0], name_order);
    }
}

static int by_letter(void)
{
    return g_of == UI_PC_BY_NAME || g_of == UI_PC_BY_ABILITY;
}

void pc_filter_open(int row)
{
    g_of = row;
    g_letters = 0;
    g_letter = 0;
    g_first = 0;
    g_fresh = 1;
    if (by_letter()) {
        list_letters();
    }
}

int pc_filter_choices(void)
{
    return 1 + (g_letters ? g_n_sign : by_letter() ? g_n_id : g_of == UI_PC_BY_TYPE ? (int)bw_type_count()
                : g_of == UI_PC_BY_NATURE ? NATURES : g_of == UI_PC_BY_GENDER ? 3 : g_of == UI_PC_BY_ITEM ? 2 : 6);
}

int pc_filter_choice_now(void)
{
    const int v = g_want[g_of];
    int i;

    if (g_letters && g_letter != 0) {
        return 1 + find_sign(g_letter);         /* back from its names */
    }
    if (!is_set(g_of)) {
        return by_letter() && !g_letters && g_n_id > 0 ? 1 : 0;
    }
    if (g_letters) {
        return 1 + find_sign(first_letter(id_name(v)));
    }
    if (by_letter()) {
        for (i = 0; i < g_n_id; i++) {
            if (g_id[i] == v) {
                return 1 + i;
            }
        }
        return g_n_id > 0;
    }
    if (g_of == UI_PC_BY_MARK) {
        for (i = 0; !((v >> i) & 1); i++) {
        }
        return 1 + i;
    }
    return 1 + v;
}

const char *pc_filter_choice(int i)
{
    static char sign[8];

    if (i <= 0 || i >= pc_filter_choices()) {
        return "-";
    }
    i--;
    if (g_letters) {
        sign[ui_utf8_put(sign, 0, (int)sizeof sign, g_sign[i])] = '\0';
        return sign;
    }
    switch (g_of) {
    case UI_PC_BY_TYPE:   return ui_type_name(i);
    case UI_PC_BY_NATURE: return ui_game_line(2, BANK_NATURE, (u32)i);
    case UI_PC_BY_GENDER: return gender_name(i);
    case UI_PC_BY_ITEM:   return i == 0 ? ui_tr("Holding Item") : ui_tr("Not Holding Item");
    case UI_PC_BY_MARK:   return k_mark[i];
    default:              return id_name(g_id[i]);
    }
}

int pc_filter_choice_off(int i)
{
    return g_letters && i > 0 && i <= g_n_sign && g_sign_off[i - 1];
}

int pc_filter_choice_set(int i)
{
    return g_of == UI_PC_BY_MARK ? i > 0 && ((g_want[g_of] >> (i - 1)) & 1) : !g_letters && is_set(g_of) && i == pc_filter_choice_now();
}

int pc_filter_take(int i)
{
    if (i < 0 || i >= pc_filter_choices() || pc_filter_choice_off(i)) {
        return PC_FILTER_REFUSED;
    }
    if (i == 0) {
        pc_filter_clear(g_of);
        return PC_FILTER_DONE;
    }
    if (g_letters) {
        list_names(g_sign[i - 1]);
        g_first = 0;
        g_fresh = 1;
        return PC_FILTER_NAMES;
    }
    g_known = 0;
    if (g_of == UI_PC_BY_MARK) {
        g_want[g_of] ^= 1 << (i - 1);
        return PC_FILTER_STAYS;
    }
    g_want[g_of] = by_letter() ? g_id[i - 1] : i - 1;
    return PC_FILTER_DONE;
}

int pc_filter_back(void)
{
    if (!by_letter() || g_letters) {
        return 0;
    }
    g_letters = 1;
    g_first = 0;
    g_fresh = 1;
    return 1;
}

/* ---- the page's fields ---- */

/* The first choice to show, so that the cursor is among them. */
static int window(const UiPcPage *m, int cur)
{
    const int n = pc_filter_choices(), seen = ui_clamp(m->choice.seen, 1, UI_PC_CHOICES), step = ui_max(1, m->choice.across);
    int first = g_first;

    if (m->choice.seen <= 0 || n <= seen) {
        return 0;
    }
    if (m->choice.paged) {
        return cur / seen * seen;
    }
    if (g_fresh) {
        first = cur < seen ? 0 : cur - seen / 2;
    } else if (cur < first) {
        first = cur;
    } else if (cur >= first + seen) {
        first = cur - seen + step;
    }
    first = first / step * step;
    return ui_clamp(first, 0, (n - seen + step - 1) / step * step);
}

int pc_filter_window(UiPcPage *m, int cur)
{
    const int first = window(m, cur);
    const int other = first != m->choice.first;

    g_first = first;
    g_fresh = 0;
    return other;
}

void pc_filter_scrolled(int first)
{
    g_first = first;
}

static const char *nature_note(int nature)
{
    static const char *const k_stat[5] = { "Attack", "Defense", "Speed", "Sp. Atk", "Sp. Def" };
    static char t[80];

    if (nature / 5 == nature % 5) {
        return ui_tr("No stat changes");
    }
    snprintf(t, sizeof t, ui_trf("%s up, %s down"), ui_tr(k_stat[nature / 5]), ui_tr(k_stat[nature % 5]));
    return t;
}

static void fill_choices(UiPcPage *m, int cur)
{
    static char label[UI_PC_CHOICES][64], what[80];
    static const char *const k_ask[UI_PC_CONDITIONS] = {
        "Choose a Pok\xC3\xA9mon.", "Choose a type.", "Choose a nature.", "Choose an ability.", "Choose a gender.",
        "With or without a held item?", "Choose a mark."
    };
    static char sign[8];
    int i;

    g_first = window(m, cur);
    m->choice.of = g_of;
    m->choice.letters = g_letters;
    m->choice.n = pc_filter_choices();
    m->choice.cur = cur;
    m->choice.first = g_first;
    m->choice.ask = g_letters ? ui_tr("Choose the first letter.") : ui_tr(k_ask[g_of]);
    m->choice.note = m->choice.what = m->choice.letter = "";
    if (cur > 0 && g_of == UI_PC_BY_NATURE) {
        m->choice.note = nature_note(cur - 1);
    } else if (cur > 0 && g_of == UI_PC_BY_ABILITY && !g_letters && cur <= g_n_id) {
        m->choice.note = ui_game_line(2, BANK_ABILITY_TEXT, g_id[cur - 1]);
    }
    if (by_letter() && !g_letters) {
        sign[ui_utf8_put(sign, 0, (int)sizeof sign, g_letter)] = '\0';
        snprintf(what, sizeof what, g_of == UI_PC_BY_NAME ? ui_trf("Pok\xC3\xA9mon whose name starts with %s")
                                                          : ui_trf("Abilities whose name starts with %s"), sign);
        m->choice.what = what;
        m->choice.letter = sign;
    }
    for (i = 0; i < UI_PC_CHOICES; i++) {
        UiPcChoice *r = &m->choice.row[i];
        const int k = g_first + i;

        r->label = "";
        r->type = UI_NO_VALUE;
        r->off = r->set = 0;
        if (k < m->choice.n) {
            snprintf(label[i], sizeof label[i], "%s", pc_filter_choice(k));
            r->label = label[i];
            r->type = g_of == UI_PC_BY_TYPE && k > 0 ? k - 1 : UI_NO_VALUE;
            r->off = pc_filter_choice_off(k);
            r->set = pc_filter_choice_set(k);
        }
    }
}

void pc_filter_fill(UiPcPage *m, int cur)
{
    static char all[96], brief[64];
    const int found = pc_filter_found(), set = pc_filter_set();
    const int open = m->open == UI_PC_FILTER || m->open == UI_PC_CHOICE;
    int i;

    m->filter.on = g_on;
    m->filter.shows = set && (g_on || open);
    m->filter.sign.label = ui_tr("FILTER");
    m->filter.turn.label = g_on ? ui_tr("OFF") : ui_tr("ON");
    m->filter.turn.off = !set;
    m->filter.reset.label = ui_tr("RESET");
    m->filter.reset.off = !set;
    m->filter.cur = m->open == UI_PC_CHOICE ? g_of : cur;
    all[0] = brief[0] = '\0';
    if (set) {
        if (found == 1) {
            snprintf(all, sizeof all, "%s", ui_tr("1 Pok\xC3\xA9mon in your Boxes matches."));
        } else {
            snprintf(all, sizeof all, ui_trf("%d Pok\xC3\xA9mon in your Boxes match."), found);
        }
        snprintf(brief, sizeof brief, ui_trf("%d match in all Boxes"), found);
    }
    m->filter.found = all;
    m->filter.found_brief = brief;
    for (i = 0; i < UI_PC_CONDITIONS; i++) {
        UiPcCondition *r = &m->filter.row[i];

        r->label = pc_filter_name(i);
        r->value = pc_filter_value(i);
        r->set = is_set(i);
        r->type = i == UI_PC_BY_TYPE && r->set ? g_want[i] : UI_NO_VALUE;
    }
    if (m->open == UI_PC_CHOICE) {
        fill_choices(m, cur);
    }
}
