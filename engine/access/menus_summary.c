/*
 * engine/access/menus_summary.c -- the Pokemon summary (ov131), and choosing
 * a move to forget, which is one of its pages.
 *
 * A page is read a line at a time (lines.c).  Where the game has a cursor (the
 * moves), its focus is said like any other, and the lines are that move's.
 */
#include <stdio.h>
#include <string.h>

#include "menus_parts.h"
#include "party/party.h"

extern u32 POKE_TOOL_GetExpForLevel(u32 species, u32 form, u32 level) BW_WEAK;
extern u32 bw_ui_forget_refusal(u32 *serial) BW_WEAK;
extern unsigned int PLACE_NAME_GetBank(unsigned int id) BW_WEAK;
extern unsigned int PLACE_NAME_GetIndex(unsigned int id) BW_WEAK;

/* The pages as the player turns them: the game's own 0 to 2, and the
 * interface's EV and IV pages. */
enum { PG_INFO, PG_SKILLS, PG_RIBBONS, PG_FORGET, PG_EV, PG_IV, PG_MOVES, PG_STATUS, PG_ALL };      /* the last three: a style's tabs */

#define SK_MOVING 0x14           /* PStaSkillWork.isMoveHeld */

static MenuFocus g_u;
static int g_u_pos, g_u_page;
static int g_cursor, g_held;            /* the moves' cursor and the one picked up */
static u32 g_refused;                   /* refusals counted so far                 */

/* A label of the summary's bank and its value. */
static void fact(u32 label, const char *value)
{
    char name[48];

    (void)msg_text(BANK_SUMMARY, label, name, (int)sizeof name, 0);
    if (value[0] != '\0') {
        acc_lines_add("%s %s", name, value);
    }
}

static u32 move_at(const SummaryView *s, int slot)
{
    return slot < 4 ? pv(s->mon, P_MOVE1 + (u32)slot) : rd16(s->param, SP_NEWMOVE);
}

static int move_count(const SummaryView *s)
{
    int i, n = 0;

    for (i = 0; i < 4; i++) {
        n += move_at(s, i) != 0;
    }
    return n;
}

/* ---- the pages ---- */

/* "Snivy, level 8, male": beside every page. */
static void who_part(AccLine *l, const SummaryView *s)
{
    char name[48];

    menu_mon_name(s->mon, name, (int)sizeof name);
    acc_part(l, "%s", name);
    if (!s->egg) {
        acc_part(l, ui_trf("level %d"), (int)pv(s->mon, P_LEVEL));
        acc_part(l, "%s", acc_gender(gender_of(s->mon)));
        acc_part(l, "%s", mon_shiny(s->mon) ? ui_tr("shiny") : "");
    }
}

/* The panel under the picture, beside every page. */
static void lines_panel(const SummaryView *s)
{
    const u32 species = pv(s->mon, P_SPECIES), item = pv(s->mon, P_ITEM);
    const char *t1 = ui_type_name((int)pv(s->mon, P_TYPE1)), *t2 = ui_type_name((int)pv(s->mon, P_TYPE2));
    const void *info = rdp(s->work, SW_INFO);
    char v[96], nick[48];
    u32 dex = species;

    if (pv(s->mon, P_TYPE1) != pv(s->mon, P_TYPE2)) {
        snprintf(v, sizeof v, "%s, %s", t1 != NULL ? t1 : "", t2 != NULL ? t2 : "");
    } else {
        snprintf(v, sizeof v, "%s", t1 != NULL ? t1 : "");
    }
    fact(12, v);
    mon_nick(s->mon, nick, (int)sizeof nick);
    if (strcmp(nick, ui_game_line(2, BANK_SPECIES, species)) != 0) {
        fact(10, ui_game_line(2, BANK_SPECIES, species));       /* its nickname has been said */
    }
    if (rd32(s->param, SP_NATIONAL) == 0 && info != NULL) {
        const u16 *tab = (const u16 *)rdp(info, IW_DEXTABLE);

        if (tab != NULL && species < 650) {
            dex = tab[species];
        }
    }
    snprintf(v, sizeof v, "%u", (unsigned)dex);
    fact(8, v);
    mon_ot(s->mon, v, (int)sizeof v);
    fact(13, v);
    fact(4, item != 0 ? ui_item_name(item) : ui_game_line(2, BANK_SUMMARY, 6));
}

static void lines_info(const SummaryView *s)
{
    const u32 species = pv(s->mon, P_SPECIES), form = pv(s->mon, P_FORM), level = pv(s->mon, P_LEVEL);
    const u32 exp = pv(s->mon, P_EXP), place = pv(s->mon, P_MET_LOC);
    char v[96];
    u32 next;

    lines_panel(s);
    acc_lines_add("%s", ui_game_line(2, BANK_MEMO, pv(s->mon, P_NATURE)));
    if (POKE_TOOL_GetExpForLevel != NULL) {
        next = level < 100 ? POKE_TOOL_GetExpForLevel(species, form, level + 1) : 0;
        snprintf(v, sizeof v, "%u", (unsigned)(next > exp ? next - exp : 0));
        fact(19, v);
    }
    snprintf(v, sizeof v, "%u", (unsigned)exp);
    fact(17, v);
    /* where it was met: a place's name is in one of four banks */
    if (PLACE_NAME_GetBank != NULL && PLACE_NAME_GetIndex != NULL) {
        snprintf(v, sizeof v, "%s", ui_game_line(2, (int)PLACE_NAME_GetBank(place), PLACE_NAME_GetIndex(place)));
    } else {
        snprintf(v, sizeof v, "%s", place < 30000u ? ui_game_line(2, BANK_PLACE, place) : "");
    }
    if (place != 0 && v[0] != '\0') {      /* (place 0 is a row of dashes) */
        acc_lines_add(ui_trf("Met at %s, Lv. %u."), v, (unsigned)pv(s->mon, P_MET_LEVEL));
    }
    snprintf(v, sizeof v, "%05u", (unsigned)(pv(s->mon, P_OT_ID) & 0xFFFFu));
    fact(15, v);
}

static void lines_skills(const SummaryView *s)
{
    static const u32 k_stat[5] = { P_ATK, P_DEF, P_SPA, P_SPD, P_SPE };
    const u32 hp = pv(s->mon, P_HP), ability = pv(s->mon, P_ABILITY);
    char v[96], delta[12];
    int i;

    acc_lines_section(ui_tr("SKILLS"));
    snprintf(v, sizeof v, ui_trf("%d of %d"), (int)hp, (int)pv(s->mon, P_MAXHP));
    fact(110, v);
    acc_lines_add("%s", menu_status(s->mon, hp));
    for (i = 0; i < 5; i++) {
        snprintf(v, sizeof v, "%u", (unsigned)pv(s->mon, k_stat[i]));
        /* the interface marks what the nature adds or takes beside the stat */
        if (eidos_ui_enabled() && ev_iv_enabled() && party_nature_delta_text(s->mon, i + 1, delta, (int)sizeof delta) != 0) {
            const size_t n = strlen(v);

            snprintf(v + n, sizeof v - n, ", ");
            snprintf(v + n + 2, sizeof v - n - 2, ui_trf("nature %s"), delta);
        }
        fact(111 + (u32)i, v);
    }
    acc_lines_section(ui_game_line(2, BANK_SUMMARY, 116));
    acc_lines_add("%s", ui_game_line(2, BANK_ABILITY, ability));
    acc_lines_text(ui_game_line(2, BANK_ABILITY_D, ability));
}

static void lines_moves(const SummaryView *s)
{
    int i;

    /* what a sighted player sees of the first move, and of each with the cursor */
    for (i = 0; i < 4; i++) {
        const u32 mv = move_at(s, i);

        if (mv != 0) {
            const char *type;
            MoveInfo m;
            AccLine l;

            party_move_info(mv, &m);
            type = ui_type_name(m.type);
            acc_lines_section(i == 0 ? ui_tr("Moves") : "");
            acc_lines_add(ui_trf("%s, %s, %d of %d PP"), menu_move_name(mv), type != NULL ? type : "",
                 (int)pv(s->mon, P_PP1 + (u32)i), (int)pv(s->mon, P_MAXPP1 + (u32)i));
            acc_line_start(&l);
            acc_move_strength(&l, m.klass, m.power, m.always ? 0 : m.accuracy);
            acc_lines_add("%s", l.s);
            acc_lines_text(menu_move_text(mv));
        }
    }
}

/* The ribbon table (ov131, 16 bytes a row: name message 8, description 10). */
static void lines_ribbons(const SummaryView *s)
{
    const void *rb = rdp(s->work, SW_RIBBON);
    const u8 *tab = (const u8 *)bw_ds_try_ptr(RIBBON_TABLE_ADDR);
    const int n = rb != NULL ? (int)rd8(rb, RB_COUNT) : 0;
    int i;

    for (i = 0; tab != NULL && i < n && i < 81; i++) {
        const u32 no = rd8(rb, RB_OWNED + 8u * (u32)i + 4u);

        if (no < RIBBON_ROWS) {
            const u32 name = rd16(tab, 16u * no + 8u), text = rd16(tab, 16u * no + 10u);

            if (name <= 200 && text <= 200) {
                acc_lines_add("%s, %s", ui_game_line(2, BANK_RIBBON, name), ui_game_line(2, BANK_RIBBON, text));
            }
        }
    }
}

static void lines_points(const SummaryView *s, int iv)
{
    static const u32 k_ev[6] = { P_EV_HP, P_EV_ATK, P_EV_DEF, P_EV_SPA, P_EV_SPD, P_EV_SPE };
    static const u32 k_iv[6] = { P_IV_HP, P_IV_ATK, P_IV_DEF, P_IV_SPA, P_IV_SPD, P_IV_SPE };
    u32 total = 0;
    int i;

    acc_lines_section(iv ? "IV" : "EV");
    for (i = 0; i < 6; i++) {
        const u32 v = pv(s->mon, iv ? k_iv[i] : k_ev[i]);

        total += v;
        acc_lines_add("%s %s %u", iv ? "IV" : "EV", ui_game_line(2, BANK_SUMMARY, 110 + (u32)i), (unsigned)v);
    }
    acc_lines_add(ui_trf("Total %u of %u"), (unsigned)total, iv ? 186u : 510u);
    if (!iv) {
        acc_lines_add(ui_trf("Left %u"), total < 510u ? (unsigned)(510u - total) : 0u);
    }
    acc_lines_add("%s", ui_game_line(2, BANK_MEMO, pv(s->mon, P_NATURE)));
}

/* ---- which page, and its words ---- */

/* The tab of a style with a page of its own. */
static int style_tab(const SummaryView *s, int *apart)
{
    return eidos_ui_enabled() ? party_summary_tab(s, apart) : -1;
}

static int page_now(const SummaryView *s)
{
    int apart;

    if (s->mode == 2) {
        return PG_FORGET;
    }
    switch (style_tab(s, &apart)) {
    case UI_SUM_STATUS:  return apart != 0 ? PG_INFO : PG_STATUS;
    case UI_SUM_SKILLS:  return PG_SKILLS;
    case UI_SUM_MOVES:   return apart < 0 ? PG_ALL : PG_MOVES;
    case UI_SUM_RIBBONS: return PG_RIBBONS;
    default:             break;
    }
    if (eidos_ui_enabled() && ev_iv_enabled() && !s->egg && g_party_eviv_page != 0) {
        return g_party_eviv_page == 1 ? PG_EV : PG_IV;
    }
    return s->page <= 2 ? s->page : PG_SKILLS;
}

static int one_screen(const SummaryView *s)
{
    int apart;

    return eidos_ui_enabled() && g_party_one_screen && !s->egg && style_tab(s, &apart) < 0;
}

static const char *page_title(const SummaryView *s, int page)
{
    switch (page) {
    case PG_INFO:    return s->egg ? "" : ui_tr("INFO");
    case PG_SKILLS:  return one_screen(s) ? "" : ui_tr("SKILLS");
    case PG_RIBBONS: return ui_tr("RIBBONS");
    case PG_MOVES:   return ui_tr("MOVES");
    case PG_STATUS:
    case PG_ALL:     return ui_tr("STATUS");
    case PG_EV:      return one_screen(s) ? "EV, IV" : "EV";
    case PG_IV:      return "IV";
    default:         return "";
    }
}

static void lines_page(const SummaryView *s, int page)
{
    AccLine who;
    int apart;

    acc_line_start(&who);
    who_part(&who, s);
    if (page == PG_INFO || page == PG_STATUS || page == PG_ALL || (page == PG_SKILLS && one_screen(s))) {
        acc_lines_section(ui_tr("INFO"));
    } else if (page == PG_RIBBONS) {
        acc_lines_section(ui_tr("RIBBONS"));
    }
    acc_lines_add("%s", who.s);
    if (s->egg) {
        acc_lines_text(ui_tr("What will hatch from this Egg? It will take some time."));
        return;
    }
    switch (page) {
    case PG_INFO:
        lines_info(s);
        break;
    case PG_SKILLS:
        if (one_screen(s)) {
            lines_info(s);
        }
        lines_skills(s);
        if (style_tab(s, &apart) < 0) {
            lines_moves(s);
        }
        break;
    case PG_MOVES:
        lines_moves(s);
        break;
    case PG_STATUS:
    case PG_ALL:
        lines_info(s);
        lines_skills(s);
        if (page == PG_ALL) {
            lines_moves(s);
        }
        break;
    case PG_RIBBONS:
        lines_ribbons(s);
        break;
    case PG_EV:
        lines_points(s, 0);
        if (one_screen(s)) {
            lines_points(s, 1);
        }
        break;
    case PG_IV:
        lines_points(s, 1);
        break;
    default:
        break;
    }
    if (page != PG_INFO && page != PG_STATUS && page != PG_ALL && !(page == PG_SKILLS && one_screen(s))) {
        acc_lines_section(ui_tr("INFO"));
        lines_panel(s);
    }
}

static void say_page(const SummaryView *s, int page)
{
    const int whole = g_u.fresh || s->pos != g_u_pos;
    AccLine l;

    acc_line_start(&l);
    if (g_u.fresh) {
        acc_part(&l, "%s", ui_tr("Summary"));
    }
    if (whole) {
        who_part(&l, s);
        if (s->max > 1) {
            acc_position(&l, s->pos + 1, s->max);
        }
    }
    acc_part(&l, "%s", page_title(s, page));
    acc_line_say(&l, ACC_NOW);
    acc_lines_hint();
}

/* ---- the moves' cursor ---- */

static void move_line(AccLine *l, const SummaryView *s, int slot, int n)
{
    const u32 mv = move_at(s, slot);

    acc_part(l, "%s", menu_move_name(mv));
    if (slot == 4) {
        acc_part(l, "%s", ui_tr("new move"));
        acc_part(l, ui_trf("%d PP"), (int)menu_move_pp(mv));
    } else {
        acc_part(l, ui_trf("%d of %d PP"), (int)pv(s->mon, P_PP1 + (u32)slot), (int)pv(s->mon, P_MAXPP1 + (u32)slot));
    }
    menu_move_facts(l, mv);
    acc_part(l, "%s", menu_move_text(mv));
    acc_position(l, slot + 1, n);
}

/* The skills page's cursor (A): 0xFF while the page itself is on show. */
static int poll_moves(const SummaryView *s)
{
    const void *sk = rdp(s->work, SW_SKILL);
    const int at = !s->input_enabled && s->cursor < 4 ? s->cursor : 0xFF;
    const int held = sk != NULL && rds32(sk, SK_MOVING) != 0 ? (int)rd8(sk, SK_HELD) : 0xFF;
    AccLine l;

    if (at == 0xFF) {
        if (g_cursor != 0xFF) {
            g_cursor = g_held = 0xFF;
            acc_say(ACC_NOW, one_screen(s) ? ui_tr("Summary") : page_title(s, page_now(s)));
        }
        return 0;
    }
    if (at == g_cursor && held == g_held && !g_u.fresh) {
        return 1;
    }
    if (move_at(s, at) == 0) {
        return 1;
    }
    acc_line_start(&l);
    if (held != 0xFF && g_held == 0xFF) {
        acc_part(&l, ui_trf("Moving %s"), menu_move_name(move_at(s, held)));
        acc_position(&l, at + 1, move_count(s));
    } else if (held != 0xFF) {
        acc_part(&l, ui_trf("switch with %s"), menu_move_name(move_at(s, at)));
        acc_position(&l, at + 1, move_count(s));
    } else if (g_held != 0xFF) {
        acc_part(&l, "%s", menu_move_name(move_at(s, at)));
        acc_position(&l, at + 1, move_count(s));
    } else {
        move_line(&l, s, at, move_count(s));
    }
    acc_line_say(&l, ACC_NOW);
    g_cursor = at;
    g_held = held;
    g_u.fresh = 0;
    return 1;
}

/* Choosing the move to forget for a new one: the cursor over five moves;
 * A picks one, and the game asks for A again (P_STA_SKILL_HandleKeysForget). */
static void poll_forget(const SummaryView *s)
{
    const void *sk = rdp(s->work, SW_SKILL);
    const int picking = sk != NULL && rds32(sk, SK_PICKING) != 0 && rd8(sk, SK_HELD) < 4;
    /* the interface walks the cursor over several slots: the one it goes to */
    const int at = picking ? (int)rd8(sk, SK_HELD)
                   : eidos_ui_enabled() && g_party_forget_to >= 0 ? g_party_forget_to : s->cursor;
    u32 serial = 0, why = 0;
    AccLine l;

    if (bw_ui_forget_refusal != NULL) {
        why = bw_ui_forget_refusal(&serial);
        if (g_u.fresh) {
            g_refused = serial;             /* an earlier visit's */
        } else if (serial != g_refused) {
            g_refused = serial;
            if (why == 1) {
                acc_say(ACC_NOW, ui_game_line(2, BANK_SUMMARY, MSG_CANT_FORGET));
            }
        }
    }
    if (sk == NULL || rds32(sk, SK_CONFIRMED) != 0 || at > 4 || move_at(s, at) == 0
        || (!g_u.fresh && at == g_cursor && picking == g_held)) {
        return;
    }
    acc_line_start(&l);
    if (picking) {
        acc_part(&l, ui_trf("Forget %s?"), menu_move_name(move_at(s, at)));
        acc_part(&l, "%s", acc_keys(ui_tr("{A} for yes, {B} for back")));
    } else {
        if (g_u.fresh) {
            char name[48];

            menu_mon_name(s->mon, name, (int)sizeof name);
            acc_part(&l, "%s", name);
            acc_part(&l, "%s", ui_tr("choose a move to forget"));
        }
        move_line(&l, s, at, 5);
    }
    acc_line_say(&l, ACC_NOW);
    g_cursor = at;
    g_held = picking;
    g_u.fresh = 0;
}

static int with_moves(int page)
{
    return page == PG_SKILLS || page == PG_MOVES || page == PG_ALL;
}

static int u_match(void)
{
    SummaryView s;

    return party_summary_now(&s) && s.page >= 0 && s.page <= 3;
}

static void u_poll(int entering)
{
    SummaryView s;
    int page;

    if (entering) {
        g_u.fresh = 1;
        g_cursor = g_held = 0xFF;
    }
    if (!party_summary_now(&s) || s.seq != 4) {
        return;                 /* it fades in, or builds the next Pokemon */
    }
    if (s.mode == 2) {
        poll_forget(&s);
        return;
    }
    page = page_now(&s);
    if (one_screen(&s) && page == PG_INFO) {
        return;                 /* the interface turns it to its one page */
    }
    if (with_moves(page) && !g_u.fresh && s.pos == g_u_pos && page == g_u_page && poll_moves(&s)) {
        return;
    }
    if (!g_u.fresh && s.pos == g_u_pos && page == g_u_page) {
        return;
    }
    say_page(&s, page);
    g_u.fresh = 0;
    g_u_pos = s.pos;
    g_u_page = page;
}

/* The page; with the cursor on a move, that move. */
static void u_lines(void)
{
    SummaryView s;
    int page;

    if (!party_summary_now(&s) || s.seq != 4) {
        return;
    }
    page = page_now(&s);
    if (page == PG_FORGET || (with_moves(page) && !s.input_enabled && s.cursor < 4)) {
        if (g_cursor != 0xFF && move_at(&s, g_cursor) != 0) {
            move_line(acc_lines_each(), &s, g_cursor, 0);
        }
        return;
    }
    lines_page(&s, page);
}

const AccScreen menu_screen_summary = { "summary", u_match, u_poll, NULL, u_lines };
