/*
 * engine/ui/party/summary_page.c -- the summary as a theme's page
 * (theme_pages.h's summary).
 *
 * The game's page under STATUS and under MOVES is its SKILLS page, where a
 * move can be picked and put elsewhere; RIBBONS is its own.
 */

#include "../key_move.h"
#include "party.h"

extern void ov131_P_STATUS_RequestRefresh(void *wk) BW_WEAK;     /* the summary shows its page again */

#define BANK_PLACE_TOLD  90     /* the places of Pokemon that came from other games and people */
#define BANK_PLACE_FROM  91     /* an Egg's giver                              */
#define BANK_PLACE_EVENT 92

/* The game's text of the Info page (its bank 188): what a Pokemon is like, and how far an Egg is. */
#define BANK_MEMO        188
#define MSG_TRAIT        0x35   /* six stats, five lines each                  */
#define MSG_EGG_WATCH    0x57   /* four, from the nearest to the farthest      */

/* What is asked where a move goes for a new one. */
#define BANK_PARTY       157
#define MSG_WHICH        0x27   /* "Which move should be forgotten?"           */
#define BANK_ASK         204
#define MSG_FORGET       0x15   /* "Is it OK to forget the move ...?"         */

#define P_PERSONALITY    0x00
#define P_MARKINGS       0x0B
#define P_EGG_YEAR       0x8F
#define P_MET_YEAR       0x92
#define P_EGG_PLACE      0x95
#define P_POKERUS        0x97
#define P_BALL           0x98
#define P_OT_GENDER      0x9A

static UiSummaryPage g_m;
static int g_moves;             /* MOVES is open, not STATUS                   */
static int g_skills;            /* SKILLS is open, not INFO (a style with the two apart) */
static int g_no_ribbons;        /* RIBBONS is open for a Pokemon without one: a page of ours, the game has none */
static int g_on_ribbons;        /* the game's own page of them was open on the last frame */
static int g_drag_from = -1;
static u32 g_opened, g_seen, g_mon_at, g_cur_at;
static const void *g_work;

/* PLACE_NAME_GetBank and PLACE_NAME_GetIndex, by Black's banks (game_text.h finds another game's). */
static void place_name(u32 id, char *out, int n)
{
    int bank = BANK_PLACE;
    u32 at = id;

    if (id >= 60001u) {
        bank = BANK_PLACE_FROM;
        at = id - 60001u;
    } else if (id >= 40001u) {
        bank = BANK_PLACE_TOLD;
        at = id - 40001u;
    } else if (id >= 30001u) {
        bank = BANK_PLACE_EVENT;
        at = id - 30001u;
    }
    out[0] = '\0';
    (void)msg_text(bank, at, out, n, 0);
}

/* What it is like: its best value, looked for from the stat its personality names (P_STA_INFO_DrawMemo). */
static u32 trait_message(void *mon)
{
    static const u32 k_iv[6] = { P_IV_HP, P_IV_ATK, P_IV_DEF, P_IV_SPE, P_IV_SPA, P_IV_SPD };
    const u32 from = pv(mon, P_PERSONALITY) % 6u;
    u32 best = 0, stat = 0, i;

    for (i = 0; i < 6u; i++) {
        const u32 at = (from + i) % 6u, v = pv(mon, k_iv[at]);

        if (best < v) {
            best = v;
            stat = at;
        }
    }
    return MSG_TRAIT + stat * 5u + best % 5u;
}

extern void *GAMESYSTEM_GetGameData(const void *gs) __attribute__((weak));
extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
extern u32 ZUKAN_SAVE_IsNationalDexEnabled(void *zukan) __attribute__((weak));

/* The numbers of the National Pokedex are shown.  The page for a move to forget is opened without that word (the DS
 * shows no number there): it is the player's own then. */
static int national_dex(const SummaryView *s)
{
    const void *const gs = ui_game_system();

    if (rd32(s->param, SP_NATIONAL) != 0 || s->mode != 2 || gs == NULL || GAMESYSTEM_GetGameData == NULL
        || ZUKAN_SAVE_GetFromGameData == NULL || ZUKAN_SAVE_IsNationalDexEnabled == NULL) {
        return rd32(s->param, SP_NATIONAL) != 0;
    }
    return ZUKAN_SAVE_IsNationalDexEnabled(ZUKAN_SAVE_GetFromGameData(GAMESYSTEM_GetGameData(gs))) != 0;
}

static void page_facts(const SummaryView *s)
{
    static char dex_l[24], dex[8], ot_l[24], ot[40], id_l[24], id[8], exp_l[32], exp_t[12], next_l[32], next_t[12], nature[32],
        trait[64], date[24], place[64], level[48], egg_title[48], egg_text[200];
    UiSummaryPage *m = &g_m;
    const u32 species = pv(s->mon, P_SPECIES), exp = pv(s->mon, P_EXP);
    const u32 day = s->egg ? P_EGG_YEAR : P_MET_YEAR;
    u32 no = species;
    const void *info = rdp(s->work, SW_INFO);

    (void)msg_text(BANK_SUMMARY, 8, dex_l, (int)sizeof dex_l, 0);
    (void)msg_text(BANK_SUMMARY, 13, ot_l, (int)sizeof ot_l, 0);
    (void)msg_text(BANK_SUMMARY, 15, id_l, (int)sizeof id_l, 0);
    (void)msg_text(BANK_SUMMARY, 17, exp_l, (int)sizeof exp_l, 0);
    (void)msg_text(BANK_SUMMARY, 19, next_l, (int)sizeof next_l, 0);
    if (!national_dex(s) && info != NULL) {
        const u16 *tab = (const u16 *)rdp(info, IW_DEXTABLE);

        no = tab != NULL && species < 650 ? tab[species] : 999u;
    }
    if (s->egg || no == 999u) {
        snprintf(dex, sizeof dex, "---");
    } else {
        snprintf(dex, sizeof dex, "%03u", (unsigned)no % 1000u);
    }
    mon_ot(s->mon, ot, (int)sizeof ot);
    snprintf(id, sizeof id, "%05u", (unsigned)(pv(s->mon, P_OT_ID) & 0xFFFFu));
    snprintf(exp_t, sizeof exp_t, "%u", (unsigned)exp);
    snprintf(next_t, sizeof next_t, "%u", (unsigned)party_exp_bar(s->mon, &m->exp_now, &m->exp_all));
    m->dex_label = dex_l;
    m->dex = dex;
    m->ot_label = ot_l;
    m->ot = ot;
    m->ot_girl = pv(s->mon, P_OT_GENDER) == 1u;
    m->id_label = id_l;
    m->id = id;
    m->exp_label = exp_l;
    m->exp = exp_t;
    m->next_label = next_l;
    m->next = next_t;
    m->ball = (int)pv(s->mon, P_BALL);
    m->markings = (int)pv(s->mon, P_MARKINGS);
    {
        const u32 v = pv(s->mon, P_POKERUS);

        m->pokerus = v == 0u ? 0 : (v & 15u) != 0u ? 1 : 2;
    }

    (void)msg_text(BANK_NATURE, pv(s->mon, P_NATURE), nature, (int)sizeof nature, 0);
    trait[0] = '\0';
    (void)msg_text(BANK_MEMO, trait_message(s->mon), trait, (int)sizeof trait, 0);
    place_name(pv(s->mon, s->egg ? P_EGG_PLACE : P_MET_LOC), place, (int)sizeof place);
    date[0] = '\0';
    if (pv(s->mon, day + 1u) != 0u) {
        ui_date(date, sizeof date, 2000u + (unsigned)pv(s->mon, day) % 100u, (unsigned)pv(s->mon, day + 1u) % 100u,
                (unsigned)pv(s->mon, day + 2u) % 100u, 1);
    }
    snprintf(level, sizeof level, ui_trf("Met at Lv. %u."), (unsigned)pv(s->mon, P_MET_LEVEL));
    m->nature = nature;
    m->trait = s->egg ? "" : trait;
    m->met_place = place;
    m->met_date = date;
    m->met_level = s->egg ? "" : level;
    egg_title[0] = egg_text[0] = '\0';
    if (s->egg) {
        const u32 far = pv(s->mon, P_FRIEND);
        char whole[256], *cut;

        (void)msg_text(BANK_MEMO, MSG_EGG_WATCH + (far <= 5u ? 0u : far <= 10u ? 1u : far <= 40u ? 2u : 3u), whole,
                       (int)sizeof whole, 1);
        cut = strchr(whole, '\n');
        if (cut != NULL) {
            *cut = '\0';
            snprintf(egg_title, sizeof egg_title, "%s", whole);
            snprintf(egg_text, sizeof egg_text, "%s", cut + 1);
            for (cut = egg_text; *cut != '\0'; cut++) {
                if (*cut == '\n') {
                    *cut = ' ';
                }
            }
        }
    }
    m->egg_title = egg_title;
    m->egg_text = egg_text;
}

static void page_stats(const SummaryView *s)
{
    static const u32 k_stat[6] = { P_MAXHP, P_ATK, P_DEF, P_SPA, P_SPD, P_SPE };
    static const u32 k_iv[6] = { P_IV_HP, P_IV_ATK, P_IV_DEF, P_IV_SPA, P_IV_SPD, P_IV_SPE };
    static const u32 k_ev[6] = { P_EV_HP, P_EV_ATK, P_EV_DEF, P_EV_SPA, P_EV_SPD, P_EV_SPE };
    static char name[6][32], ab_l[32], ab[48], ab_t[200];
    const u32 nature = pv(s->mon, P_NATURE), ability = pv(s->mon, P_ABILITY);
    const int more = ev_iv_enabled() && !s->egg;
    int i;

    g_m.hp = (int)pv(s->mon, P_HP);
    for (i = 0; i < 6; i++) {
        UiSummaryStat *t = &g_m.stat[i];

        if (i == 0) {
            snprintf(name[0], sizeof name[0], "%s", ui_tr("HP"));
        } else {
            (void)msg_text(BANK_SUMMARY, 110u + (u32)i, name[i], (int)sizeof name[i], 0);
        }
        t->name = name[i];
        t->value = (int)pv(s->mon, k_stat[i]);
        t->nature = party_nature_stat_sign(nature, i);
        t->base = (int)party_nature_stat_base((u32)t->value, t->nature);
        t->iv = more ? (int)pv(s->mon, k_iv[i]) : UI_NO_VALUE;
        t->ev = more ? (int)pv(s->mon, k_ev[i]) : UI_NO_VALUE;
    }
    snprintf(ab_l, sizeof ab_l, "%s", ui_tr("Ability"));
    ab[0] = ab_t[0] = '\0';
    (void)msg_text(BANK_ABILITY, ability, ab, (int)sizeof ab, 0);
    (void)msg_text(BANK_ABILITY_D, ability, ab_t, (int)sizeof ab_t, 0);
    g_m.ability_label = ab_l;
    g_m.ability = ab;
    g_m.ability_text = ab_t;
}

static void page_moves(const SummaryView *s)
{
    static PartyMoveWords words[5];
    static char pow_w[24], accuracy_w[24], refusal[120];
    const u32 newmove = s->mode == 2 ? rd16(s->param, SP_NEWMOVE) : 0;
    int i;

    for (i = 0; i < 5; i++) {
        const u32 mv = i < 4 ? bv(s->box, P_MOVE1 + (u32)i) : newmove;

        party_page_move(&g_m.move[i], mv, i < 4 ? (int)bv(s->box, P_PP1 + (u32)i) : party_move_pp(mv),
                        i < 4 ? (int)bv(s->box, P_MAXPP1 + (u32)i) : party_move_pp(mv), &words[i]);
    }
    (void)msg_text(BANK_SUMMARY, 147, pow_w, (int)sizeof pow_w, 0);
    (void)msg_text(BANK_SUMMARY, 148, accuracy_w, (int)sizeof accuracy_w, 0);
    g_m.power_label = pow_w;
    g_m.accuracy_label = accuracy_w;
    refusal[0] = '\0';
    if (g_party_forget_refused >= 0) {
        (void)msg_text(BANK_SUMMARY, MSG_CANT_FORGET, refusal, (int)sizeof refusal, 0);
    }
    g_m.refusal = refusal;
}

static void page_mon(const SummaryView *s, const EidosUiFrame *in)
{
    static char nick[40], item_name[64], none[32];
    static int species = -1, pos = -1;
    UiPageMon *p = &g_m.mon;
    const int sp = (int)pv(s->mon, P_SPECIES), form = (int)pv(s->mon, P_FORM), t2 = kit_type((int)pv(s->mon, P_TYPE2));
    const u32 item = s->egg ? 0u : pv(s->mon, P_ITEM), hp = pv(s->mon, P_HP);
    const u16 pic = s->egg ? (u16)(sp == 490 ? 651 : 650) : (u16)sp;

    if (sp != species || s->pos != pos || g_mon_at == 0u) {
        species = sp;
        pos = s->pos;
        g_mon_at = in->frame;
    }
    g_m.mon_age = in->frame - g_mon_at;
    if (s->egg) {
        (void)msg_text(BANK_SPECIES, 650, nick, (int)sizeof nick, 0);
    } else {
        mon_nick(s->mon, nick, (int)sizeof nick);
    }
    p->name = nick;
    p->species = sp;
    p->form = form;
    p->gender = s->egg ? 2 : gender_of(s->mon);
    p->shiny = !s->egg && mon_shiny(s->mon);
    p->egg = s->egg;
    p->level = (int)pv(s->mon, P_LEVEL);
    p->hp = (int)hp;
    p->maxhp = (int)pv(s->mon, P_MAXHP);
    p->status = s->egg || mon_status(s->mon, hp) < 0 ? UI_NO_VALUE : mon_status(s->mon, hp);
    p->held = ui_held_kind(item);
    p->icon = ui_mon_icon(pic, s->egg ? 0 : (u8)form, p->gender, 0);
    p->icon2 = ui_mon_icon(pic, s->egg ? 0 : (u8)form, p->gender, 1);
    g_m.front = ui_mon_front_form_anim(pic, s->egg ? 0 : (u8)form, p->gender, p->shiny, g_m.mon_age, &g_m.front_ox, &g_m.front_oy);
    g_m.type1 = kit_type((int)pv(s->mon, P_TYPE1));
    g_m.type2 = t2 != g_m.type1 ? t2 : UI_NO_VALUE;
    (void)msg_text(BANK_SUMMARY, 6, none, (int)sizeof none, 0);
    g_m.no_item = none;
    memset(&g_m.item, 0, sizeof g_m.item);
    g_m.item.id = (int)item;
    g_m.item.count = UI_NO_VALUE;
    g_m.item.name = g_m.item.text = "";
    g_m.item.move.name = g_m.item.move.text = "";
    if (item != 0) {
        g_m.item.name = ui_item_full_name(item, item_name, (int)sizeof item_name);
        g_m.item.icon = ui_item_icon((u16)item);
        g_m.item.text = ui_item_desc(item);
    }
}

static void page_ribbons(const SummaryView *s)
{
    static char name[UI_RIBBONS_MAX][48], text[UI_RIBBONS_MAX][160];
    static u8 known[UI_RIBBONS_MAX];
    const void *rw = rdp(s->work, SW_RIBBON);
    const u8 *tab = party_ribbon_table();
    int n = rw != NULL && tab != NULL && g_m.page == UI_SUM_RIBBONS ? (int)rd8(rw, RB_COUNT) : 0, i;

    n = n > UI_RIBBONS_MAX ? UI_RIBBONS_MAX : n;
    for (i = 0; i < n; i++) {
        const u32 no = rd8(rw, RB_OWNED + 8u * (u32)i + 4u);

        if (no >= RIBBON_ROWS) {
            n = i;
            break;
        }
        if (known[i] != no + 1u) {
            known[i] = (u8)(no + 1u);
            (void)msg_text(BANK_RIBBON, rd16(tab, 16u * no + 8u), name[i], (int)sizeof name[i], 0);
            (void)msg_text(BANK_RIBBON, rd16(tab, 16u * no + 10u), text[i], (int)sizeof text[i], 0);
        }
        g_m.ribbon[i].name = name[i];
        g_m.ribbon[i].text = text[i];
        g_m.ribbon[i].icon = ui_ribbon_icon((int)no, (int)rd16(tab, 16u * no + 4u), (int)rd16(tab, 16u * no + 6u));
    }
    g_m.n_ribbon = n;
    if (g_m.cur_ribbon >= n) {
        g_m.cur_ribbon = 0;
    }
}

/* The page's tabs, and the way to one: STATUS, SKILLS and MOVES by our own marks (the game's
 * page 1 stands under all three), RIBBONS by the game's button. */
static void page_tabs(const SummaryView *s)
{
    int n = 0;

    if (s->egg) {
        g_m.tab[n].label = ui_tr("EGG");
        g_m.tab[n++].page = UI_SUM_EGG;
    } else if (s->mode == 2) {
        g_m.tab[n].label = ui_tr("MOVES");
        g_m.tab[n++].page = UI_SUM_FORGET;
    } else {
        if (g_m.apart >= 0) {
            g_m.tab[n].label = g_m.apart ? ui_tr("INFO") : ui_tr("STATUS");
            g_m.tab[n++].page = UI_SUM_STATUS;
        }
        if (g_m.apart > 0) {
            g_m.tab[n].label = ui_tr("SKILLS");
            g_m.tab[n++].page = UI_SUM_SKILLS;
        }
        g_m.tab[n].label = g_m.apart < 0 ? ui_tr("STATUS") : ui_tr("MOVES");
        g_m.tab[n++].page = UI_SUM_MOVES;
        if (s->has_ribbon || ui_theme_pages()->empty_ribbons) {
            g_m.tab[n].label = ui_tr("RIBBONS");
            g_m.tab[n++].page = UI_SUM_RIBBONS;
        }
    }
    g_m.n_tab = n;
}

int party_summary_tab(const SummaryView *s, int *apart)
{
    *apart = g_m.apart;
    return UI_THEME_PAGE(summary) && s->work == g_work ? g_m.page : -1;
}

static void page_open(const SummaryView *s, int page)
{
    if (page == g_m.page) {
        return;
    }
    g_no_ribbons = page == UI_SUM_RIBBONS && !s->has_ribbon;
    if (page == UI_SUM_RIBBONS && s->has_ribbon) {
        eidos_ui_tap(100, 180, 3);
        return;
    }
    g_moves = page == UI_SUM_MOVES;
    g_skills = page == UI_SUM_SKILLS;
    if (s->page == 2) {
        eidos_ui_tap(60, 180, 3);
    } else {
        eidos_ui_sound(0x548);
    }
}

static void move_input(const SummaryView *s)
{
    int px, py, pressed, released, i;

    /* Once A opens the move cursor, the game steps through a vertical list. */
    if (g_m.moves_in_row && !s->input_enabled) {
        const u32 key = ui_key_row(1, 1);

        if (key) eidos_ui_press(key, 1);
    }
    (void)eidos_ui_pointer(&px, &py, &pressed, &released);
    for (i = 0; i < 4; i++) {
        const int hit = g_m.move[i].there ? ui_spot_hit(&g_m.move[i].spot) : 0;

        if (hit == 0) {
            continue;
        }
        if (pressed) {
            g_drag_from = i;
        }
        if (released && g_drag_from >= 0 && g_drag_from != i && s->seq == 4) {
            eidos_ui_drag(76, k_party_slot_tap_y[g_drag_from], 76, k_party_slot_tap_y[i]);      /* they change places */
            g_drag_from = -1;
            return;
        }
        if ((hit & EIDOS_UI_CLICK) && s->seq == 4) {
            eidos_ui_tap(76, k_party_slot_tap_y[i], 3);
        }
    }
    if (released || !eidos_ui_held()) {
        g_drag_from = -1;
    }
}

static void ribbon_keys(void)
{
    const u32 k = eidos_ui_keys_pressed();
    const int cols = g_m.ribbon_cols > 0 ? g_m.ribbon_cols : 1;
    int to = g_m.cur_ribbon;

    eidos_ui_take_keys(BW_KEY_UP | BW_KEY_DOWN | BW_KEY_LEFT | BW_KEY_RIGHT);
    if (k & BW_KEY_LEFT) to--;
    if (k & BW_KEY_RIGHT) to++;
    if (k & BW_KEY_UP) to -= cols;
    if (k & BW_KEY_DOWN) to += cols;
    if (to != g_m.cur_ribbon && to >= 0 && to < g_m.n_ribbon) {
        g_m.cur_ribbon = to;
        eidos_ui_sound(0x548);
    }
}

void party_summary_page(EidosUiCtx *c, const SummaryView *s, const EidosUiFrame *in, u32 edge)
{
    static char right[24], clock[8], prompt[160];
    UiSummaryPage *m = &g_m;
    PartyForget f;
    const int idle = s->seq == 4 && s->input_enabled;
    int i, cur = -1, hint, hover = -1;

    memset(&f, 0, sizeof f);
    f.held = -1;
    if (s->work != g_work || in->frame - g_seen > 2u) {
        const int apart = m->apart;             /* (the style's, the same for every Pokemon) */

        memset(m, 0, sizeof *m);
        m->apart = apart;
        g_work = s->work;
        g_opened = g_cur_at = in->frame;
        g_mon_at = 0u;
        g_moves = g_skills = g_no_ribbons = g_on_ribbons = 0;
        g_drag_from = -1;
        m->cur_move = -1;
    }
    g_seen = in->frame;
    /* the RIBBONS tab stays open from one Pokemon to the next, whether the game has a page for it or not */
    if (g_no_ribbons && s->has_ribbon && idle) {
        g_no_ribbons = 0;
        eidos_ui_tap(100, 180, 3);
    } else if (g_on_ribbons && !s->has_ribbon && !s->egg && s->mode != 2 && ui_theme_pages()->empty_ribbons) {
        g_no_ribbons = 1;
    }
    if (s->mode == 2) {
        f.column = m->page == UI_SUM_FORGET && m->move[1].spot.r.y > m->move[0].spot.r.y;   /* (as it was drawn last) */
        party_forget_keys(s, in->frame, &f);
    } else if (!s->egg && s->page == 0 && idle && rd32(s->work, SW_PAGE + 4) == 0 && ov131_P_STATUS_RequestRefresh != NULL) {
        /* (summary_run has the reason) */
        const u32 skills = 1;

        memcpy((u8 *)(uintptr_t)s->work + SW_PAGE, &skills, 4);
        ov131_P_STATUS_RequestRefresh((void *)(uintptr_t)s->work);
    }
    ui_page_in(c, in, &m->in);
    m->in.age = in->frame - g_opened;
    m->in.closing = UI_NEVER;
    m->page = s->mode == 2 ? UI_SUM_FORGET : s->egg ? UI_SUM_EGG : s->page == 2 || g_no_ribbons ? UI_SUM_RIBBONS
              : g_moves || m->apart < 0 || !s->input_enabled ? UI_SUM_MOVES : g_skills && m->apart ? UI_SUM_SKILLS : UI_SUM_STATUS;
    right[0] = '\0';
    if (s->max > 1 && s->mode != 2) {
        snprintf(right, sizeof right, "%d/%d", s->pos + 1, s->max);
    }
    g_on_ribbons = m->page == UI_SUM_RIBBONS && s->has_ribbon;
    ui_page_top(&m->top, ui_tr("POK\xC3\x89MON INFO"), right, clock, (int)sizeof clock);
    page_tabs(s);
    page_mon(s, in);
    page_facts(s);
    page_stats(s);
    page_moves(s);
    page_ribbons(s);

    m->hot_tab = -1;
    for (i = 0; i < m->n_tab; i++) {
        if (ui_spot_hit(&m->tab[i].spot) & EIDOS_UI_HOVER) {
            m->hot_tab = i;
        }
    }
    m->held_move = -1;
    if (m->page == UI_SUM_MOVES || m->page == UI_SUM_FORGET) {
        const void *sk = rdp(s->work, SW_SKILL);

        for (i = 0; i < 5; i++) {
            if (m->move[i].there && (ui_spot_hit(&m->move[i].spot) & EIDOS_UI_HOVER)) {
                hover = i;
            }
        }
        if (m->page == UI_SUM_FORGET) {
            cur = hover >= 0 ? hover : f.picking ? f.held : g_party_forget_to >= 0 ? g_party_forget_to : s->cursor < 5 ? s->cursor : 4;
            m->held_move = f.picking ? f.held : -1;
        } else {
            cur = hover >= 0 ? hover : !s->input_enabled && s->cursor < 4 ? s->cursor : 0;
            if (!s->input_enabled && sk != NULL && rds32(sk, SK_ISMOVEHELD) != 0) {
                m->held_move = (int)rd8(sk, SK_HELD);
            }
            if (g_drag_from >= 0 && eidos_ui_held()) {
                m->held_move = g_drag_from;
            }
        }
        g_party_move_hover = hover;
    }
    if (cur != m->cur_move) {
        g_cur_at = in->frame;
    }
    if (cur != g_party_forget_refused) {
        g_party_forget_refused = -1;
    }
    m->cur_move = cur;
    m->cur_age = in->frame - g_cur_at;
    m->yes.label = ui_tr("FORGET");
    m->no.label = ui_tr(f.picking ? "BACK" : "GIVE UP");
    m->yes.shown = m->no.shown = m->page == UI_SUM_FORGET;
    m->yes.off = !f.picking;
    m->no.off = f.busy;
    m->yes.lit = (ui_spot_hit(&m->yes.spot) & EIDOS_UI_HOVER) != 0;
    m->no.lit = (ui_spot_hit(&m->no.spot) & EIDOS_UI_HOVER) != 0;

    {
        UiPageHint *h = m->hints.hint;
        int n = 0;

        if (m->page == UI_SUM_FORGET) {
            h[n].key = "A"; h[n++].what = ui_tr(f.picking ? "Forget" : "Choose");
            h[n].key = "B"; h[n++].what = ui_tr(f.picking ? "Back" : "Give up");
        } else {
            if (m->page == UI_SUM_MOVES) {
                h[n].key = "A"; h[n++].what = ui_tr(m->held_move >= 0 ? "Switch" : "Choose");
            }
            h[n].key = "B"; h[n++].what = ui_tr("Back");
            if (m->page == UI_SUM_RIBBONS && !g_no_ribbons) {
                h[n].key = "Arrows"; h[n++].what = ui_tr("Move");
                h[n].key = "L R"; h[n++].what = ui_tr("Page");
            } else if (s->max > 1 && m->n_tab > 1 && s->input_enabled) {
                h[n].key = "L R"; h[n++].what = ui_tr("Page");
                h[n].key = "Up Down"; h[n++].what = ui_tr("Pok\xC3\xA9mon");
            } else if (s->max > 1 && s->input_enabled) {
                h[n].key = "Up Down"; h[n++].what = ui_tr("Pok\xC3\xA9mon");
            } else if (m->n_tab > 1 && s->input_enabled) {
                h[n].key = "L R"; h[n++].what = ui_tr("Page");
            }
        }
        m->hints.n = n;
        m->hints.right = "";
    }
    m->prompt = "";
    if (m->page == UI_SUM_FORGET && m->held_move >= 0) {
        m->top.title = ui_tr("NEW MOVE");
    }
    if (m->page == UI_SUM_FORGET && f.picking && m->held_move >= 0) {
        const char *const name = m->move[m->held_move].name, *const slot[4] = { name, name, name, name };

        ui_game_text_fill(2, BANK_ASK, MSG_FORGET, slot, 4, prompt, (int)sizeof prompt);
        m->prompt = prompt;
    } else if (m->page == UI_SUM_FORGET) {
        m->prompt = ui_game_text(2, BANK_PARTY, MSG_WHICH);
    }
    m->no_ribbons = ui_tr("No Ribbons yet.");
    m->apart = 0;
    m->moves_in_row = 0;
    ui_theme_pages()->summary(c, m);
    hint = ui_page_hints_input(&m->hints);

    if (m->page == UI_SUM_FORGET) {
        for (i = 0; i < 5 && !f.busy; i++) {
            if (m->move[i].there && (ui_spot_hit(&m->move[i].spot) & EIDOS_UI_CLICK)) {
                party_forget_click(&f, i);
            }
        }
        if (f.picking && !f.busy && (ui_spot_hit(&m->yes.spot) & EIDOS_UI_CLICK)) {
            eidos_ui_press(BW_KEY_A, 3);
        } else if (!f.busy && ((ui_spot_hit(&m->no.spot) & EIDOS_UI_CLICK) || eidos_ui_right_click())) {
            eidos_ui_press(BW_KEY_B, 3);
        }
        return;
    }
    if (m->page == UI_SUM_STATUS || m->page == UI_SUM_SKILLS || g_no_ribbons) {
        eidos_ui_take_keys(BW_KEY_A);           /* (the game under it would pick up a move nobody sees) */
    } else if (m->page == UI_SUM_MOVES) {
        move_input(s);
    } else if (m->page == UI_SUM_RIBBONS && s->seq == 4) {
        ribbon_keys();
        for (i = 0; i < m->n_ribbon; i++) {
            if (ui_spot_hit(&m->ribbon[i].spot) & EIDOS_UI_CLICK) {
                m->cur_ribbon = i;
                eidos_ui_sound(0x548);
            }
        }
    }
    if (idle) {
        int at = 0, step = (edge & BW_KEY_R) != 0 ? 1 : (edge & BW_KEY_L) != 0 ? -1 : 0;

        if (step == 0 && (m->page != UI_SUM_RIBBONS || g_no_ribbons)) {
            /* the game's own keys for it (among the ribbons they go from one to the next) */
            const u32 k = eidos_ui_keys_pressed();

            step = (k & BW_KEY_RIGHT) != 0 ? 1 : (k & BW_KEY_LEFT) != 0 ? -1 : 0;
        }
        eidos_ui_take_keys(BW_KEY_LEFT | BW_KEY_RIGHT);
        for (i = 0; i < m->n_tab; i++) {
            if (m->tab[i].page == m->page) {
                at = i;
            }
        }
        if (hint >= 0 && strcmp(m->hints.hint[hint].key, "Left Right") == 0) {
            step = 1;
        }
        if (step != 0) {
            page_open(s, m->tab[(at + step + m->n_tab) % m->n_tab].page);
        }
        for (i = 0; i < m->n_tab; i++) {
            if (ui_spot_hit(&m->tab[i].spot) & EIDOS_UI_CLICK) {
                page_open(s, m->tab[i].page);
            }
        }
        if (s->max > 1) {
            const EidosUiRect whole = { 0, 0, m->in.w, m->in.h };
            const int wheel = m->page != UI_SUM_RIBBONS || g_no_ribbons ? eidos_ui_wheel(whole) : 0;

            if (wheel > 0 || (ui_spot_hit(&m->prev) & EIDOS_UI_CLICK)) {
                eidos_ui_tap(156, 180, 3);
            } else if (wheel < 0 || (ui_spot_hit(&m->next_mon) & EIDOS_UI_CLICK)
                       || (hint >= 0 && strcmp(m->hints.hint[hint].key, "Up Down") == 0)) {
                eidos_ui_tap(180, 180, 3);
            }
        }
    }
    if (s->seq == 4 && (eidos_ui_right_click() || ui_page_beside(&m->in, &m->panel, &m->hints))) {
        eidos_ui_tap(244, 180, 3);
    }
}
