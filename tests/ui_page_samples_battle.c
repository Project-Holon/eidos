/*
 * tests/ui_page_samples_battle.c -- the battle of ui_page_samples.c.
 */
#include <stdio.h>
#include <string.h>

#include "assets.h"
#include "fine.h"
#include "kit.h"
#include "theme.h"
#include "ui_page_samples.h"

/* own: what is up; the last digit of own / 20: 1 two a side, 2 three, 3 a rotation battle */
enum {
    SAY, COMMAND, MOVES, TARGET, CHOICE, POCKETS, ITEMS, ITEM, PARTY, PARTY_MENU, SUMMARY, MON_MOVES, FORGET, ABILITY, LEVEL, LEVEL_AWAY, GIMMICK,
    GIMMICK_ON, SUPER, BALLS
};

int ui_letters_line(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 shadow, int *w);
int ui_letters_line(EidosUiCtx *c, const void *bmp, int line, int x, int y, u32 ink, u32 shadow, int *w)
{
    const char *const *words = (const char *const *)bmp;        /* a sample's window: its lines */

    if (w != NULL) {
        *w = ui_text_w(words[line], UI_FONT_LARGE);
    }
    if (c != NULL) {
        (void)ui_text(c, x, y, words[line], ink, (s32)shadow, UI_FONT_LARGE, 1);
    }
    return words[line][0] != '\0';
}

/* A picture of words, white with a dark shadow, as the game prints an Ability. */
static const UiImage *print(EidosUiCtx *c, int i, const char *t)
{
    static u8 px[4][256 * 16 * 4];
    static UiImage im[4];
    const int w = ui_text_w(t, UI_FONT_LARGE) + 2;
    FxSheet sheet;

    if (fx_sheet_begin(c, &sheet, w, 16)) {
        (void)ui_text(c, 0, 0, t, UI_RAW(0xF8F8F8u), (s32)UI_RAW(0x383838u), UI_FONT_LARGE, 1);
        memcpy(px[i], c->canvas->rgba, (size_t)(w * 16 * 4));
        fx_sheet_end(c, &sheet, -1000.0f, 0.0f, 3, 0);
    }
    im[i] = (UiImage){ .w = w, .h = 16, .rgba = px[i] };
    return &im[i];
}

static UiBattleMon mon(const char *name, int species, int gender, int level, int hp, int maxhp, int status, int place)
{
    UiBattleMon m;

    memset(&m, 0, sizeof m);
    m.name = name;
    m.species = species;
    m.gender = gender;
    m.level = level;
    m.hp = hp;
    m.maxhp = maxhp;
    m.status = status;
    m.place = place;
    m.turn = place;
    m.icon = ui_mon_icon((u16)species, 0, gender, 0);
    m.icon2 = ui_mon_icon((u16)species, 0, gender, 1);
    return m;
}

static void rows(UiBattle *m, int n, const char *const *words)
{
    int i;

    m->n_row = n;
    for (i = 0; i < n; i++) {
        m->row[i].words = words[i];
        m->row[i].right = "";
        m->row[i].type = UI_NO_VALUE;
    }
    m->cur = n > 0 ? m->cur % n : -1;
}

static void moves(UiBattle *m, int n)
{
    static const char *const k_move[5] = { "Tackle", "Ember", "Odor Sleuth", "Defense Curl", "Flame Charge" };
    static const char *const k_pp[5] = { "35/35", "25/25", "40/40", "40/40", "20/20" };
    static const int k_type[5] = { 0, 9, 0, 0, 9 }, k_kind[5] = { 0, 1, 2, 2, 0 };
    int i;

    rows(m, n, k_move);
    for (i = 0; i < n; i++) {
        m->row[i].right = k_pp[i];
        m->row[i].type = k_type[i];
    }
    m->info.name = k_move[m->cur];
    m->info.type = k_type[m->cur];
    m->info.category = k_kind[m->cur];
    m->info.power = m->cur == 0 ? 50 : m->cur == 1 ? 40 : m->cur == 4 ? 50 : UI_NO_VALUE;
    m->info.accuracy = m->cur == 2 ? UI_NO_VALUE : 100;
    m->info.about = m->cur == 1 ? "The target is attacked with small flames. It may also leave the target with a burn."
        : m->cur == 2 ? "Enables a Ghost-type target to be hit with Normal- and Fighting-type attacks. It also enables an evasive target to be hit."
                      : "A physical attack in which the user charges and slams into the target with its whole body.";
}

int sample_battle(EidosUiCtx *c, const UiThemePages *t, const UiPageIn *in, int cur, int own, SampleSpot *s)
{
    static const char *const k_command[4] = { "FIGHT", "BAG", "POK\xC3\x89MON", "RUN" };
    static const char *const k_answer[2] = { "YES", "NO" };
    static const char *const k_pocket[4] = { "HP/PP RESTORE", "POK\xC3\x89 BALLS", "STATUS RESTORE", "BATTLE ITEMS" };
    static const char *const k_item[6] = { "Potion", "Super Potion", "Fresh Water", "Soda Pop", "Lemonade", "Moomoo Milk" };
    static const int k_item_id[6] = { 17, 26, 30, 31, 32, 33 };
    static const char *const k_use[2] = { "USE", "CANCEL" };
    static const char *const k_what[3] = { "SHIFT", "SUMMARY", "CHECK MOVES" };
    static const char *const k_stat[6] = { "Max. HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    static const char *const k_used[2] = { "Tepig used Ember!", "" }, *const k_super[2] = { "It\xE2\x80\x99s super effective!", "" },
                      *const k_grew[2] = { "Tepig grew to", "Lv. 15!" }, *const k_quit[2] = { "Would you like to forfeit the match", "and quit now?" };
    static const char *const k_h[4][2] = { { "A", "Select" }, { "B", "Back" }, { "R", "Terastallize" }, { "Arrows", "Move" } };
    static UiBattle g_m;
    UiBattle *m = &g_m;
    const int form = own / 20 % 4, what = own % 20;
    int i, n = 0;

    if (t->battle == NULL) {
        return -1;
    }
    memset(m, 0, sizeof *m);
    m->in = *in;
    m->form = form;
    m->cur = cur;
    m->cur_age = in->age;
    m->press_age = UI_NEVER;
    m->title = m->held = m->refusal = "";
    m->info.name = m->info.about = "";
    m->say.words = "";
    m->say.matchup = m->say.move_type = UI_NO_VALUE;
    m->turn_cur = -1;
    m->ability[0].gone = m->ability[1].gone = UI_NEVER;
    m->state = what >= ABILITY ? UI_BTL_SAY : what;
    m->state_before = UI_BTL_SAY;
    m->n_mon = 6;
    sample_party(m->mon);
    m->mon_mark[0] = 1;
    for (i = 0; i < 5; i++) {
        m->balls[0][i] = m->mon[i].hp > 0 ? 1 : 2;
    }
    m->n_foe = form == UI_BTL_SINGLE ? 1 : form == UI_BTL_DOUBLE ? 2 : 3;
    m->n_mine = m->n_foe;
    m->foe[0] = form == UI_BTL_SINGLE ? mon("Venipede", 543, 1, 16, 40, 40, cur == 9 ? 2 : UI_NO_VALUE, 0) : mon("Zebstrika", 523, 1, 27, 70, 70, UI_NO_VALUE, 0);
    m->foe[0].caught = 1;
    m->foe[1] = mon("Krokorok", 552, 0, 27, 40, 74, 2, 1);
    m->foe[2] = mon("Basculin", 550, 1, 27, 66, 66, UI_NO_VALUE, 2);
    m->mine[0] = mon("Tepig", 498, 0, 14, 13, 46, what == ABILITY ? 0 : UI_NO_VALUE, 0);
    m->mine[1] = mon("Pidove", 519, 1, 13, 21, 36, UI_NO_VALUE, 1);
    m->mine[2] = mon("Purrloin", 509, 1, 13, 19, 36, 1, 2);
    for (i = 0; i < 3; i++) {
        m->mine[i].exp = 60 - 20 * i;
        m->mine[i].expmax = 100;
    }
    m->mine[0].chooses = form == UI_BTL_DOUBLE || form == UI_BTL_TRIPLE;
    m->can_back = 1;
    switch (what) {
    case SAY:
        m->say.letters = k_used;
        m->say.lines = 1;
        m->say.move_type = 9;
        m->say.move_x = ui_text_w("Tepig used ", UI_FONT_LARGE);
        m->say.move_w = ui_text_w("Ember", UI_FONT_LARGE);
        m->say.wait = 1;
        break;
    case COMMAND:
        rows(m, 4, k_command);
        m->say.words = "What will Tepig do?";
        break;
    case GIMMICK:
    case GIMMICK_ON:
        m->gimmick.kind = 1 + cur / 10 % 4;
        m->gimmick.name = m->gimmick.kind == 1 ? "Mega Evolution" : m->gimmick.kind == 2 ? "Z-Move" : m->gimmick.kind == 3 ? "Dynamax" : "Terastallize";
        m->gimmick.on = what == GIMMICK_ON;
        m->gimmick.icon = ui_gimmick_icon((u32)m->gimmick.kind, m->gimmick.on);
        m->gimmick.accent = ui_gimmick_accent((u32)m->gimmick.kind);
        m->state = UI_BTL_MOVES;
        m->cur = cur % 10;
        moves(m, 4);
        if (cur % 10 == 9) {
            m->cur = -1;
            m->gimmick.hover = 1;
        }
        break;
    case MOVES:
        moves(m, 4);
        m->moves_from = form == UI_BTL_ROTATION ? cur / 10 % 3 : 0;
        break;
    case TARGET:
        m->say.words = "Use Ember on which?";
        m->foe[1].aimed = 2;
        m->foe[1].at = (EidosUiRect){ 398, 142, 96, 92 };
        m->cur = -1;
        break;
    case CHOICE:
        rows(m, 2, k_answer);
        m->say.letters = k_quit;
        m->say.lines = 2;
        break;
    case POCKETS:
        rows(m, 4, k_pocket);
        m->cur = cur % 5;
        m->title = "BAG";
        m->last_there = 1;
        m->last.words = "X Attack";
        m->last.right = "";
        m->last.type = UI_NO_VALUE;
        m->last.icon = ui_item_icon(57);
        m->last.empty = cur >= 5;
        m->say.words = m->cur == 4 ? "Uses the same item again." : "Items that restore HP or PP.";
        break;
    case ITEMS:
    case ITEM:
        rows(m, what == ITEM ? 2 : 6, what == ITEM ? k_use : k_item);
        for (i = 0; what == ITEMS && i < 6; i++) {
            m->row[i].icon = ui_item_icon((u16)k_item_id[i]);
            m->row[i].right = i == 0 ? "x12" : "x3";
            m->row[i].empty = i >= (cur >= 10 ? 2 : 6);
        }
        m->title = "HP/PP RESTORE";
        m->page = 0;
        m->pages = cur >= 10 ? 1 : 3;
        m->info.name = k_item[what == ITEM ? 1 : m->cur];
        m->info.about = "A spray-type medicine for treating wounds. It restores the HP of one Pok\xC3\xA9mon by 50 points.";
        m->info.icon = ui_item_icon(26);
        m->info.count = 3;
        m->say.words = what == ITEM ? "Use the Super Potion?" : "";
        break;
    case PARTY:
        m->cur = cur % 6;
        m->say.words = "Choose a Pok\xC3\xA9mon.";
        break;
    case PARTY_MENU:
        rows(m, 3, k_what);
        m->chosen = 1;
        m->say.words = "Do what with Pidove?";
        break;
    case SUMMARY:
        rows(m, 1, k_what + 2);
        m->title = "Tepig";
        m->held = "Oran Berry";
        m->turns = 1;
        for (i = 0; i < 5; i++) {
            m->figure_name[i] = k_stat[i + 1];
            m->figure[i] = 18 + 7 * i % 9;
        }
        break;
    case MON_MOVES:
        moves(m, 4);
        m->turns = 1;
        m->turn_cur = 1;
        m->title = "Tepig";
        break;
    case FORGET:
        moves(m, 5);
        m->row[4].fresh = 1;
        m->title = "Tepig";
        break;
    case ABILITY:
        for (i = 0; i < 2; i++) {
            m->ability[i].up = 1;
            m->ability[i].age = in->age;
            m->ability[i].who = print(c, i, i == 0 ? "Tepig\xE2\x80\x99s" : "Venipede\xE2\x80\x99s");
            m->ability[i].name = print(c, i + 2, i == 0 ? "Blaze" : "Poison Point");
        }
        m->say.words = "Tepig was poisoned!";
        break;
    case LEVEL:
    case LEVEL_AWAY:
        m->say.letters = k_grew;
        m->say.lines = 2;
        m->say.wait = 1;
        m->level.up = 1 + cur % 2;
        m->level.age = in->age;
        m->level.here = what == LEVEL;
        m->level.mon = m->mon[1];
        m->level.level = 15;
        for (i = 0; i < 6; i++) {
            m->level.stat[i] = k_stat[i];
            m->level.value[i] = m->level.up == 1 ? 3 - i % 3 : 18 + 5 * i % 7;
        }
        break;
    case SUPER:
        m->say.letters = k_super;
        m->say.lines = 1;
        m->say.matchup = cur % 6;
        break;
    default:
        m->n_foe = 0;
        m->balls_up[0] = m->balls_up[1] = 1;
        m->balls_age[1] = in->age;
        for (i = 0; i < 6; i++) {
            m->balls[1][i] = i < 4 ? 1 + (i == 3) : 0;
        }
        m->say.words = "You are challenged by Pok\xC3\xA9mon Trainer Hugh!";
        break;
    }
    m->hints.right = "";
    for (i = 0; i < 4; i++) {
        if (i == 2 && m->gimmick.kind == 0) {
            continue;
        }
        m->hints.hint[m->hints.n].key = k_h[i][0];
        m->hints.hint[m->hints.n++].what = i == 2 ? m->gimmick.name : k_h[i][1];
    }
    t->battle(c, m);
    for (i = 0; i < m->n_row; i++) {
        n = sample_spot(s, n, "row", i, &m->row[i].spot);
    }
    n = sample_spot(s, n, "last", -1, &m->last.spot);
    n = sample_spot(s, n, "back", -1, &m->back);
    n = sample_spot(s, n, "gimmick", -1, &m->gimmick.spot);
    n = sample_spot(s, n, "prev", -1, &m->prev);
    n = sample_spot(s, n, "next", -1, &m->next);
    for (i = 0; i < 6; i++) {
        n = sample_spot(s, n, "mon", i, &m->mon[i].spot);
    }
    for (i = 0; i < m->n_mine; i++) {
        n = sample_spot(s, n, "waits", i, &m->mine[i].spot);
    }
    return sample_hints(s, n, &m->hints);
}
