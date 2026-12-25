/*
 * engine/access/battle.c -- a battle: whether one is on, its messages, the
 * sides and their HP, what shows without words, and the keys.
 *
 * A turn's lines follow each other on their own, so they queue.  The first
 * message after a menu is the answer to the player's choice ("There's no PP
 * left"), so it cuts off what is left of the menu's line.
 */
#include "battle_acc.h"
#include "offsets.h"

#define SC_H 11

extern int bw_ui_ballbar_of(int side, int kinds[6], u32 *since) __attribute__((weak));
extern int ov094_BTLV_EFFECT_GetCompetitorType(void) __attribute__((weak));
extern s32 POKEGRA_GetPalArcIndex(u32 arcId, u32 monsNo, u32 formNo, u32 sex, u32 rare, u32 dir, u32 egg) __attribute__((weak));
extern int bw_battle_view_weather(void) __attribute__((weak));  /* sdk/battle_view.c */

static int g_on;                /* a battle is on: kept by the tick, since a message
                                 * can come while the game's records change */
static int g_said_something;    /* results were said since the last menu line */
static int g_menu_line;         /* a menu's line was the last thing said      */
static int g_turn_due;
static u32 g_known;             /* the Pokemon named once, by their battle id  */

int acc_battle_on(void)
{
    return g_on;
}

/* ------------------------------------------------------------------ */
/* Saying                                                              */
/* ------------------------------------------------------------------ */

/* A result: waits its turn. */
static void say_result(const AccLine *l)
{
    if (l->n > 0) {
        g_said_something = 1;
        acc_line_say(l, ACC_QUEUE);
    }
}

void ab_open(const AccLine *l)
{
    acc_line_say(l, g_said_something ? ACC_QUEUE : ACC_NOW);
    g_said_something = 0;
    g_menu_line = 1;
}

void ab_focus(const AccLine *l)
{
    acc_line_say(l, ACC_NOW);
    g_said_something = 0;
    g_menu_line = 1;
}

static int take_message(const AccMessage *m)
{
    if (!g_on) {
        return ab_catch_message(m);
    }
    acc_say(g_menu_line ? ACC_NOW : ACC_QUEUE, m->text);
    g_menu_line = 0;
    g_said_something = 1;
    return 1;
}

/* ------------------------------------------------------------------ */
/* Words                                                               */
/* ------------------------------------------------------------------ */

int ab_percent(int hp, int max)
{
    int p = max > 0 ? (hp * 100 + max / 2) / max : 0;

    if (hp > 0 && p == 0) {
        return 1;
    }
    return hp < max && p >= 100 ? 99 : p;
}

const char *ab_place(int rule, int vp)
{
    static const signed char k_double[8] = { 0, 0, 0, 2, 2, 0, 0, 0 };
    static const signed char k_triple[8] = { 0, 0, 0, 2, 1, 1, 2, 0 };
    static const char *const k[3] = { "left", "center", "right" };

    return ui_tr(k[(rule == 1 ? k_double : k_triple)[vp & 7]]);
}

static void side_name(int vp, const MonView *m, char *out, int cap)
{
    if ((vp & 1) != 0) {
        snprintf(out, (size_t)cap, ui_trf("Foe %s"), m->name);
    } else {
        snprintf(out, (size_t)cap, "%s", m->name);
    }
}

/* The same, with its place when another Pokemon of its side has the name. */
static void clear_name(const Bt *b, int vp, const MonView *m, char *out, int cap)
{
    int v, n;

    side_name(vp, m, out, cap);
    for (v = 2 + (vp & 1); (b->rule == 1 || b->rule == 2) && v <= 7; v += 2) {
        u8 *other = v != vp ? bt_poke_at_view(b, v) : NULL;
        MonView o;

        if (other == NULL) {
            continue;
        }
        bt_mon_view(other, &o);
        if (strcmp(o.name, m->name) == 0) {
            n = (int)strlen(out);
            snprintf(out + n, (size_t)(cap - n), ", %s", ab_place(b->rule, vp));
            return;
        }
    }
}

void ab_name(const Bt *b, int vp, char *out, int cap)
{
    MonView m;
    u8 *poke = bt_poke_at_view(b, vp);

    out[0] = '\0';
    if (poke != NULL) {
        bt_mon_view(poke, &m);
        side_name(vp, &m, out, cap);
    }
}

/* ------------------------------------------------------------------ */
/* The sides                                                           */
/* ------------------------------------------------------------------ */

static int in_menu(const Bt *b)
{
    return b->in != NULL && b->screen >= 1 && b->screen <= 5;
}

static int is_wild(void)
{
    return ov094_BTLV_EFFECT_GetCompetitorType != NULL && ov094_BTLV_EFFECT_GetCompetitorType() == 0;
}

static int team_part(AccLine *l, const Bt *b, int side)
{
    int kinds[6], i, n = 0, able = 0;
    u32 t;

    if (is_wild() || !bt_balls_now(b, side, kinds, &t)) {
        return 0;
    }
    for (i = 0; i < 6; i++) {
        n += kinds[i] != 0;
        able += kinds[i] == 1 || kinds[i] == 3;
    }
    if (n > 0) {
        acc_part(l, ui_trf(side == 0 ? "Your team: %d of %d can battle" : "Foe's team: %d of %d can battle"), able, n);
    }
    return n > 0;
}

static void team_line(const Bt *b, int side)
{
    AccLine l;

    acc_line_start(&l);
    if (team_part(&l, b, side)) {
        say_result(&l);
    }
}

/* What the picture shows beside the name: a nickname's species, the form, "shiny".  From the
 * picture's own record, so an Illusion stays one and a Transform shows what it became.  Its
 * colours tell whether it is shiny: the record's mark for that stays on when an Illusion of a
 * shiny Pokemon ends (BTLV_MCSS_RefreshSpriteFromParty). */
static void look_part(const Bt *b, int vp, const MonView *m, AccLine *l)
{
    const u8 *work = rdp(b->eff, EFFECT_MCSS);
    int i;

    for (i = 0; gptr_ok(work) && i < MCSS_SPRITE_MAX; i++) {
        const u8 *s = work + MCSS_SPRITES + (u32)i * MCSS_SPRITE_SIZE;
        const u32 species = rd32(s, SPRITE_SPECIES), form = rd32(s, SPRITE_FORM);

        if (rdp(s, SPRITE_MCSS) == NULL || rds32(s, SPRITE_POS) != gauge_index(b, vp)) {
            continue;
        }
        acc_kind(l, m->name, (int)species, (int)form);
        if (POKEGRA_GetPalArcIndex != NULL && POKEGRA_GetPalArcIndex(rd32(s, SPRITE_ARCHIVE), species, form, 0, 1, 0, 0) == rds32(s, SPRITE_PALETTE)) {
            acc_part(l, "%s", ui_tr("shiny"));
        }
        return;
    }
}

/* One Pokemon's line; `all`: what only the H keys say too. */
static int mon_part(const Bt *b, int vp, int all, AccLine *l)
{
    u8 *poke = bt_poke_at_view(b, vp);
    MonView m;
    GaugeView g;
    int gs, first;
    char name[96];

    if (poke == NULL) {
        return 0;
    }
    gs = bt_plate_read(b, vp, &g);
    if (gs <= 0 && !in_menu(b)) {
        return 0;               /* not sent out yet */
    }
    if (gs > 0) {
        poke = bt_gauge_poke(b, vp, poke);
    }
    bt_mon_view(poke, &m);
    if (gs > 0) {
        m.hp = g.hp;
        m.maxhp = g.maxhp;
        m.level = g.level;
        m.gender = g.gender;
    }
    if (m.hp <= 0) {
        return 0;
    }
    first = all || (g_known & (1u << (poke[BPP_ID] & 31u))) == 0;
    clear_name(b, vp, &m, name, (int)sizeof name);
    acc_part(l, "%s", name);
    if (first) {
        look_part(b, vp, &m, l);
    }
    acc_part(l, ui_trf("level %d"), m.level);
    if (b->rule == 3 && vp <= 3) {
        acc_part(l, "%s", ui_tr("in front"));
    }
    if (first && m.gender <= 1) {
        acc_part(l, "%s", acc_gender(m.gender));
    }
    if ((vp & 1) == 0) {
        acc_part(l, ui_trf("%d of %d HP"), m.hp, m.maxhp);
    } else {
        acc_part(l, ui_trf("%d%% HP"), ab_percent(m.hp, m.maxhp));
    }
    acc_part(l, "%s", acc_condition(bw_ui_gauge_status_of != NULL ? bw_ui_gauge_status_of(gauge_index(b, vp)) : 0));
    if ((vp & 1) != 0 && first && gs > 0 && g.caught && is_wild()) {
        acc_part(l, "%s", ui_tr("caught before"));
    }
    if ((vp & 1) == 0 && all && gs > 0 && g.expmax > 0 && m.level < 100) {
        acc_part(l, ui_trf("%d%% of the way to the next level"), g.exp * 100 / g.expmax);
    }
    g_known |= 1u << (poke[BPP_ID] & 31u);
    return 1;
}

/* The field's weather, which the battle's map goes on showing (engine/world/bweather.c).  What a move or an
 * Ability brings is one short film and a message, then nothing on the screen: not told here. */
static const char *weather_word(void)
{
    return bw_battle_view_weather != NULL ? acc_weather_word(bw_battle_view_weather()) : "";
}

void ab_sides(int own, int foe, int all, unsigned how)
{
    Bt b;
    int vp, side;

    if (!bt_read(&b)) {
        return;
    }
    for (side = 0; side < 2; side++) {
        if (side == 0 ? !own : !foe) {
            continue;
        }
        for (vp = 2 + side; vp <= 7; vp += 2) {
            AccLine l;

            acc_line_start(&l);
            if (mon_part(&b, vp, all, &l)) {
                acc_line_say(&l, how);
                how = ACC_QUEUE;
                g_said_something = 1;
                g_menu_line = 0;
            }
        }
        if (all) {
            team_line(&b, side);
        }
    }
    if (all) {
        AccLine l;

        acc_line_start(&l);
        acc_part(&l, "%s", weather_word());
        if (l.n > 0) {
            acc_line_say(&l, ACC_QUEUE);
        }
    }
}

/* Both sides, a Pokemon a line; a side is a section. */
void ab_side_lines(void)
{
    Bt b;
    int vp, side;

    if (!bt_read(&b)) {
        return;
    }
    for (side = 0; side < 2; side++) {
        acc_lines_section(side == 0 ? ui_tr("Your side") : ui_tr("The foe's side"));
        for (vp = 2 + side; vp <= 7; vp += 2) {
            AccLine l;

            acc_line_start(&l);
            if (mon_part(&b, vp, 1, &l)) {
                acc_lines_add("%s", l.s);
            }
        }
        (void)team_part(acc_lines_each(), &b, side);
    }
    if (weather_word()[0] != '\0') {
        acc_lines_section(ui_tr("Weather"));
        acc_lines_add("%s", weather_word());
    }
}

int ab_turn_starts(void)
{
    const int due = g_turn_due;

    g_turn_due = 0;
    return due;
}

/* BTL_CLIENT_InitActionSelection sets the client's prevSlotIndex (+0x11E) to
 * -1 when a turn's choices begin; the first question sets it. */
static void turn_tick(const Bt *b)
{
    const u8 *client = rdp(b->core, CORE_CLIENT);

    if (gptr_ok(client) && client[CLIENT_PREV_SLOT] == 0xFFu) {
        g_turn_due = 1;
    }
}

/* ------------------------------------------------------------------ */
/* What shows without words                                            */
/* ------------------------------------------------------------------ */

/* The HP each gauge is going to (BtlvGaugeSlot: hp +0x48, maxHp +0x4C,
 * hpDelta +0x68, flags +0x70: while bit 0 is set hp is still the old one). */
static struct { const void *poke; int hp, max; } g_hp[8];

static void hp_tick(const Bt *b)
{
    const u8 *work = rdp(b->eff, EFFECT_GAUGE);
    int vp;

    if (!gptr_ok(work)) {
        return;
    }
    for (vp = 2; vp <= 7; vp++) {
        const int gi = gauge_index(b, vp);
        const u8 *s = work + GAUGE_SLOTS + (u32)gi * GAUGE_SLOT_SIZE;
        const u32 fl = rd32(s, GAUGE_SLOT_FLAGS);
        u8 *place = bt_poke_at_view(b, vp), *poke;
        int hp, max;

        if (place == NULL || (fl & 8u) == 0) {
            g_hp[vp].poke = NULL;
            continue;
        }
        poke = bt_gauge_poke(b, vp, place);
        max = rds32(s, GAUGE_MAX_HP);
        hp = rds32(s, GAUGE_HP) - ((fl & 1u) != 0 ? rds32(s, GAUGE_HP_DELTA) : 0);
        hp = ui_clamp(hp, 0, max > 0 ? max : 0);
        if (g_hp[vp].poke == poke && g_hp[vp].max == max && g_hp[vp].hp != hp) {
            AccLine l;
            MonView m;
            char name[96];

            bt_mon_view(poke, &m);
            clear_name(b, vp, &m, name, (int)sizeof name);
            acc_line_start(&l);
            if (strchr(name, ',') != NULL) {
                strcat(name, ",");
            }
            if ((vp & 1) == 0) {
                acc_part(&l, ui_trf("%s %d of %d HP"), name, hp, max);
            } else {
                acc_part(&l, ui_trf("%s %d%% HP"), name, ab_percent(hp, max));
            }
            say_result(&l);
        }
        g_hp[vp].poke = poke;
        g_hp[vp].hp = hp;
        g_hp[vp].max = max;
    }
}

/* A trainer battle's teams, once each, when their balls come up. */
static void balls_tick(const Bt *b)
{
    static int told[2];
    int side, kinds[6];
    u32 since;

    if (b == NULL) {
        told[0] = told[1] = 0;
        return;
    }
    for (side = 0; side < 2; side++) {
        if (bw_ui_ballbar_of != NULL && !told[side] && bw_ui_ballbar_of(side, kinds, &since)) {
            told[side] = 1;
            team_line(b, side);
        }
    }
}

/* The plate with a Pokemon's name and Ability (BtlvScu.namePlates +0x90, 0x24
 * each: the Ability +0x08, the Pokemon's id +0x0C, isShown bit 0 of +0x22).
 * Its words were made in BtlvScu.wordBuf0 (+0x38), and again only when the
 * Pokemon or the Ability is another one. */
static void ability_tick(const Bt *b)
{
    static struct { u32 key; char text[96]; int shown; } st[2];
    const u8 *scu = b != NULL ? rdp(b->core, CORE_SCU) : NULL;
    int i;

    if (!gptr_ok(scu)) {
        memset(st, 0, sizeof st);
        return;
    }
    for (i = 0; i < 2; i++) {
        const u8 *pl = scu + SCU_PLATES + PLATE_SIZE * i;
        const u32 key = rd16(pl, PLATE_SPECIES) << 8 | pl[PLATE_POKE];
        const int shown = pl[PLATE_SHOWN] & 1u;

        if (key != st[i].key) {
            st[i].key = key;
            (void)strbuf_text(rdp(scu, SCU_WORDS), st[i].text, (int)sizeof st[i].text);
        }
        if (shown && !st[i].shown && st[i].text[0] != '\0') {
            AccLine l;

            acc_line_start(&l);
            acc_part(&l, "%s", st[i].text);
            say_result(&l);
        }
        st[i].shown = shown;
    }
}

/* The stats after a level: what each gained, then the new ones. */
static void level_part(AccLine *l, const Bt *b, int phase)
{
    static const char *const names[6] = { "HP", "Attack", "Defense", "Sp. Atk", "Sp. Def", "Speed" };
    const u8 *scu = rdp(b->core, CORE_SCU), *poke = rdp(scu, SCU_LEVEL_POKE);
    MonView m;
    int i;

    if (phase == LV_GAINS && gptr_ok(poke)) {
        bt_mon_view((u8 *)(uintptr_t)poke, &m);
        acc_part(l, "%s", m.own);
    }
    for (i = 0; i < 6; i++) {
        acc_part(l, phase == LV_GAINS ? "%s +%d" : "%s %d", ui_tr(names[i]), (int)rd16(scu, SCU_LEVEL_STATS + (u32)i * 2u));
    }
}

static void level_tick(const Bt *b)
{
    static int last;
    int phase = b != NULL ? bt_levelup_phase(b) : LV_NONE;
    AccLine l;

    if (phase == last) {
        return;
    }
    last = phase;
    if (phase != LV_GAINS && phase != LV_TOTALS) {
        return;
    }
    acc_line_start(&l);
    level_part(&l, b, phase);
    acc_lines_top();
    say_result(&l);
}

static void tick(void)
{
    static const void *main_now;
    Bt b;
    int on;

    acc_message_taker(take_message);
    ab_catch_tick();
    on = bt_read(&b);
    if (!on || b.main != main_now) {
        main_now = on ? b.main : NULL;
        g_known = 0;
        g_turn_due = 0;
        g_said_something = g_menu_line = 0;
        memset(g_hp, 0, sizeof g_hp);
        balls_tick(NULL);
        ability_tick(NULL);
        level_tick(NULL);
    }
    g_on = on;
    if (!on) {
        return;
    }
    turn_tick(&b);
    balls_tick(&b);
    ability_tick(&b);
    hp_tick(&b);
    level_tick(&b);
}

/* ------------------------------------------------------------------ */
/* The battle with no menu: messages and animations                    */
/* ------------------------------------------------------------------ */

static int plain_match(void)
{
    return g_on;
}

static int g_plain_up;

static void plain_poll(int entering)
{
    if (entering && g_plain_up) {
        acc_say(ACC_NOW, acc_message_last());
    }
    g_plain_up = 1;
}

static void plain_leave(void)
{
    g_plain_up = 0;
}

/* The message, or a level's stats; then both sides. */
static void plain_lines(void)
{
    Bt b;
    const int phase = bt_read(&b) ? bt_levelup_phase(&b) : LV_NONE;

    if (phase == LV_GAINS || phase == LV_TOTALS) {
        level_part(acc_lines_each(), &b, phase);
        return;
    }
    acc_lines_section("");
    acc_lines_text(acc_message_last());
    ab_side_lines();
}

static const AccScreen plain_screen = { "battle", plain_match, plain_poll, plain_leave, plain_lines };

/* ------------------------------------------------------------------ */
/* The keys                                                            */
/* ------------------------------------------------------------------ */

static int key(int sc, unsigned mods)
{
    if (!g_on || (mods & (ACC_MOD_CTRL | ACC_MOD_ALT)) != 0) {
        return 0;
    }
    if (sc == SC_H) {
        const int foe = (mods & ACC_MOD_SHIFT) != 0;

        acc_hush();
        ab_sides(!foe, foe, 1, ACC_NOW);
        g_said_something = 0;           /* a menu that opens now cuts it off */
        return 1;
    }
    return 0;
}

static const char *help(void)
{
    return g_on ? ui_tr("In a battle: H: your side's HP and condition. Shift H: the foe's side.")
                : NULL;
}

static unsigned at(void)
{
    return g_on ? ACC_AT_BATTLE : 0u;
}

static const AccScreen *const screens[] = {
    &ab_screen_bag, &ab_screen_party, &ab_screen_action, &ab_screen_move, &ab_screen_target,
    &ab_screen_choice, &plain_screen, &ab_screen_catch, NULL
};

const AccGroup acc_group_battle = { "battle", screens, tick, key, help, NULL, at };
