/*
 * engine/access/battle_menu.c -- the battle's menus: the commands, the moves
 * (a rotation battle's too), the targets, the yes / no questions.
 *
 * The screen is BtlvInput.screen (1 commands, 2 moves, 3 targets, 4 yes / no,
 * 5 a rotation battle's moves); the entry is the game's own cursor
 * (bt_input_cursor), or the interface's where it keeps one.
 */
#include "battle_acc.h"
#include "offsets.h"

extern u32 WAZA_TOOL_GetParam(u32 move, u32 param) __attribute__((weak));
extern int bw_rotation_preview_shown(void) __attribute__((weak));

static int on_screen(Bt *b, int screen)
{
    return acc_battle_on() && bt_read(b) && b->in != NULL && b->screen == screen;
}

/* A question or a title, then the focus: "What will Snivy do? Fight". */
static void lead(AccLine *l, const char *question, const char *focus)
{
    acc_part(l, "%s %s", question, focus);
}

/* ------------------------------------------------------------------ */
/* The commands                                                        */
/* ------------------------------------------------------------------ */

static struct { int cur; const void *who; } g_act;

static int action_match(void)
{
    Bt b;

    return on_screen(&b, 1);
}

static void action_poll(int entering)
{
    static const char *const names[4] = { "FIGHT", "BAG", "POK\xC3\x89MON", "RUN" };
    Bt b;
    AccLine l;
    char word[48], ask[96];
    int cur, starts = 0;
    const void *who;

    if (!on_screen(&b, 1)) {
        return;
    }
    cur = bt_input_cursor(&b);
    if (!entering && cur == g_act.cur) {
        return;
    }
    who = rdp(b.core, CORE_POKE);
    if (entering && ab_turn_starts()) {
        starts = 1;
        ab_sides(1, 1, 0, ACC_QUEUE);
    }
    acc_line_start(&l);
    if (cur >= 0 && cur < 4) {
        acc_word(ui_tr(cur == 3 && b.aux != NULL && b.aux[AUX_CAN_BACK] != 0 ? "BACK" : names[cur]), word, (int)sizeof word);
        if (entering && (starts || who != g_act.who)) {
            lead(&l, bt_prompt_choosing(&b, ask, (int)sizeof ask), word);
        } else {
            acc_part(&l, "%s", word);
        }
        if (b.in[IN_ENABLED + cur] == 0) {
            acc_part(&l, "%s", ui_tr("not available"));
        }
        acc_position(&l, cur + 1, 4);
    }
    if (entering) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    g_act.cur = cur;
    g_act.who = who;
}

const AccScreen ab_screen_action = { "battle_action", action_match, action_poll, NULL, ab_side_lines };

/* ------------------------------------------------------------------ */
/* The moves                                                           */
/* ------------------------------------------------------------------ */

typedef struct Move {
    int id, pp, max;
} Move;

/* The move as the menu shows it (BattleMoveSlot, 14 bytes from +0x104: the
 * second copy counts after a Transform or a Mimic). */
static void move_read(const u8 *poke, int i, Move *m)
{
    const u8 *slot = poke + BPP_MOVES + i * BPP_MOVE_SIZE;
    const u8 *use = slot[12] != 0 ? slot + 6 : slot;

    m->id = (int)rd16(use, 0);
    m->pp = use[2];
    m->max = use[3];
}

void ab_move_facts(AccLine *l, int id, int pp, int maxpp)
{
    char type[32];

    if (WAZA_TOOL_GetParam != NULL) {
        acc_part(l, "%s", acc_word(ui_type_name((int)WAZA_TOOL_GetParam((u32)id, 0)), type, (int)sizeof type));
    }
    if (pp == 0) {
        acc_part(l, "%s", ui_tr("no PP left"));
    } else {
        acc_part(l, ui_trf("%d of %d PP"), pp, maxpp);
    }
    if (WAZA_TOOL_GetParam != NULL) {
        acc_move_strength(l, (int)WAZA_TOOL_GetParam((u32)id, 2), (int)WAZA_TOOL_GetParam((u32)id, 3),
                          (int)WAZA_TOOL_GetParam((u32)id, 4));
    }
}

static void details_part(AccLine *l, int id, int pp, int maxpp)
{
    char name[40];

    bt_move_name(id, name, (int)sizeof name);
    acc_part(l, "%s", name);
    acc_part(l, "%s", ui_game_line(2, MSG_MOVE_DESC, (u32)id));
    ab_move_facts(l, id, pp, maxpp);
}

static struct {
    int cur, slot, focus, on;
    u32 kind;
} g_mv;

/* The Pokemon whose moves are up. */
static u8 *move_poke(const Bt *b, int *slot)
{
    u8 *poke;

    *slot = -1;
    if (b->screen == 5) {
        *slot = (int)((rd32(b->in, IN_FLAGS) >> 19) & 3u);
        poke = *slot < 3 ? rdp(b->in, IN_POKES + (u32)*slot * 4u) : NULL;
    } else {
        poke = rdp(b->core, CORE_POKE);
    }
    return gptr_ok(poke) ? poke : NULL;
}

static int move_match(void)
{
    Bt b;

    return on_screen(&b, 2) || on_screen(&b, 5);
}

/* A rotate button (entry 5 left, 6 right) and whom it brings: the places
 * turn with the choice shown (engine/ui/battle/rotation.c). */
static void rotate_part(const Bt *b, int cur, AccLine *l)
{
    static const int k_right[3] = { 4, 6, 2 }, k_left[3] = { 6, 2, 4 };
    int shown = bw_rotation_preview_shown != NULL ? bw_rotation_preview_shown() : 0;
    char name[64];

    shown = shown >= 0 && shown <= 2 ? shown : 0;
    ab_name(b, cur == 5 ? k_left[shown] : k_right[shown], name, (int)sizeof name);
    acc_part(l, "%s", ui_tr(cur == 5 ? "Rotate left" : "Rotate right"));
    acc_part(l, "%s", name);
    if (b->in[IN_ENABLED + cur] == 0) {
        acc_part(l, "%s", ui_tr("not available"));
    }
}

static const char *gimmick_name(u32 kind)
{
    static const char *const k[5] = { "", "Mega Evolution", "Z-Move", "Dynamax", "Terastallize" };

    return kind < 5 ? ui_tr(k[kind]) : "";
}

static void move_part(const Bt *b, const u8 *poke, int cur, AccLine *l)
{
    Move m[4];
    char name[40];
    int i, n = 0, nth = 0;

    if (rd32(b->in, IN_STRUGGLE) == 1u) {
        acc_word(ui_tr("Struggle"), name, (int)sizeof name);
        acc_part(l, "%s", name);
        return;
    }
    if (cur == 4) {
        acc_part(l, "%s", acc_word(ui_tr("BACK"), name, (int)sizeof name));
        return;
    }
    if (cur >= 5) {
        if (b->screen == 5) {
            rotate_part(b, cur, l);
        } else {
            acc_part(l, "%s", ui_tr("Shift to the middle"));    /* a triple battle's third button */
        }
        return;
    }
    for (i = 0; i < 4; i++) {
        move_read(poke, i, &m[i]);
        n += m[i].id != 0;
        nth += i <= cur && m[i].id != 0;
    }
    if (cur < 0 || m[cur].id == 0) {
        acc_part(l, "%s", ui_tr("empty"));
        return;
    }
    bt_move_name(m[cur].id, name, (int)sizeof name);
    acc_part(l, "%s", name);
    if (m[cur].pp != 0 && b->in[IN_ENABLED + cur] == 0) {
        acc_part(l, "%s", ui_tr("cannot be used now"));
    }
    ab_move_facts(l, m[cur].id, m[cur].pp, m[cur].max);
    acc_position(l, nth, n);
}

static void move_poll(int entering)
{
    Bt b;
    AccLine l;
    int slot, cur, offered, on = 0, rule = 0, focus, turned;
    u32 kind = 0;
    u8 *poke;

    if (!move_match() || !bt_read(&b) || (poke = move_poke(&b, &slot)) == NULL) {
        return;
    }
    if (b.screen == 5 && !entering && (rd32(b.in, IN_FLAGS) & (0xFu | 1u << 13 | 1u << 31)) != 0) {
        return;                 /* the Pokemon are turning: the cursor is not placed yet */
    }
    cur = bt_input_cursor(&b);
    offered = eidos_ui_ds_gimmick(0, &kind, &on, &rule);
    kind = offered ? kind : 0;
    on = offered && on;
    focus = offered && bt_gimmick_focus();
    turned = !entering && slot != g_mv.slot;
    if (!entering && !turned && cur == g_mv.cur && focus == g_mv.focus && on == g_mv.on && kind == g_mv.kind) {
        return;
    }
    acc_line_start(&l);
    if (!entering && !turned && (on != g_mv.on || (on && kind != g_mv.kind))) {
        acc_part(&l, "%s", gimmick_name(on ? kind : g_mv.kind));
        acc_part(&l, "%s", ui_tr(on ? "on" : "off"));
        ab_focus(&l);
    } else if (focus && !entering && !turned) {
        acc_part(&l, "%s", gimmick_name(kind));
        acc_part(&l, "%s", ui_tr(on ? "on" : "off"));
        ab_focus(&l);
    } else {
        if (slot >= 0 && (entering || turned)) {
            /* a rotation battle: whose moves these are */
            MonView m;

            bt_mon_view(poke, &m);
            acc_part(&l, "%s", m.own);
            if (m.hp > 0) {
                acc_part(&l, ui_trf("%d of %d HP"), m.hp, m.maxhp);
            } else {
                acc_part(&l, "%s", ui_tr("fainted"));
            }
        }
        move_part(&b, poke, cur, &l);
        if (entering && offered) {
            acc_part(&l, "%s: %s", acc_keys("{R}"), gimmick_name(kind));
            if (on) {
                acc_part(&l, "%s", ui_tr("on"));
            }
        }
        if (entering && bt_can_shift(&b)) {
            acc_part(&l, "%s: %s", acc_keys("{SELECT}"), ui_tr("Shift to the middle"));
        }
        if (entering) {
            ab_open(&l);
        } else {
            ab_focus(&l);
        }
    }
    g_mv.cur = cur;
    g_mv.slot = slot;
    g_mv.focus = focus;
    g_mv.on = on;
    g_mv.kind = kind;
}

/* The move under the cursor. */
static int move_now(Move *m)
{
    Bt b;
    int slot, cur;
    u8 *poke;

    if (!move_match() || !bt_read(&b) || (poke = move_poke(&b, &slot)) == NULL) {
        return 0;
    }
    cur = bt_input_cursor(&b);
    if (cur < 0 || cur > 3) {
        return 0;
    }
    move_read(poke, cur, m);
    return m->id != 0;
}

/* The move, then both sides: what a choice is made by. */
static void move_lines(void)
{
    Move m;

    if (move_now(&m)) {
        acc_lines_section("");
        details_part(acc_lines_each(), m.id, m.pp, m.max);
    }
    ab_side_lines();
}

const AccScreen ab_screen_move = { "battle_move", move_match, move_poll, NULL, move_lines };

/* ------------------------------------------------------------------ */
/* The targets                                                         */
/* ------------------------------------------------------------------ */

static struct { int up, cur; } g_tg;

static int target_match(void)
{
    Bt b;

    return on_screen(&b, 3) && b.aux != NULL;
}

/* The living targets in the interface's order, foes first; `group`: the move
 * takes them all (BtlvTargetSet: count, altCount, altKind, slots). */
static int targets(const Bt *b, int vp[6], int *group)
{
    static const int k_order[6] = { 3, 5, 7, 2, 4, 6 };
    const u8 *t = b->aux + AUX_TARGETS;
    int i, j, n = 0, count = t[0];

    *group = count == 0 && t[1] != 0;
    count = *group ? t[1] : count;
    for (i = 0; i < 6; i++) {
        const u8 *poke = bt_poke_at_view(b, k_order[i]);
        const int slot = bt_view_slot(b, k_order[i]);

        if (poke == NULL || rd16(poke, BPP_HP) == 0) {
            continue;
        }
        for (j = 0; j < count && j < 6; j++) {
            if (t[3 + j] == slot) {
                vp[n++] = k_order[i];
                break;
            }
        }
    }
    return n;
}

static void target_poll(int entering)
{
    Bt b;
    AccLine l;
    int vp[6], n, i, group, cur;
    char ask[128] = "", name[64];

    if (!target_match() || !bt_read(&b)) {
        return;
    }
    cur = bt_target_lit();
    cur = cur >= 0 ? cur : bt_input_cursor(&b) + 2;
    if (!entering && cur == g_tg.cur) {
        return;
    }
    n = targets(&b, vp, &group);
    if (!entering && group && g_tg.up) {
        g_tg.cur = cur;                 /* one choice, whoever is lit */
        return;
    }
    acc_line_start(&l);
    if (entering) {
        u32 raw = rd32(b.aux, AUX_ACTION) != 0 ? rd32(rdp(b.aux, AUX_ACTION), 0) : 0;
        char move[40];

        if (bt_move_name((int)((raw >> 7) & 0xFFFFu), move, (int)sizeof move)) {
            snprintf(ask, sizeof ask, ui_trf(group ? "%s hits all of these:" : "Use %s on which?"), move);
        }
    }
    if (group) {
        for (i = 0; i < n; i++) {
            ab_name(&b, vp[i], name, (int)sizeof name);
            if (i == 0) {
                lead(&l, ask, name);
            } else {
                acc_part(&l, "%s", name);
            }
        }
    } else {
        for (i = 0; i < n && vp[i] != cur; i++) {
        }
        if (i < n) {
            MonView m;
            u8 *poke = bt_poke_at_view(&b, cur);

            ab_name(&b, cur, name, (int)sizeof name);
            bt_mon_view(poke, &m);
            if (entering) {
                lead(&l, ask, name);
            } else {
                acc_part(&l, "%s", name);
            }
            acc_part(&l, "%s", ab_place(b.rule, cur));
            if ((cur & 1) != 0) {
                acc_part(&l, ui_trf("%d%% HP"), ab_percent(m.hp, m.maxhp));
            } else {
                acc_part(&l, ui_trf("%d of %d HP"), m.hp, m.maxhp);
            }
            acc_position(&l, i + 1, n);
        } else {
            acc_part(&l, "%s", ask);    /* the cursor is on no target yet */
        }
    }
    if (entering) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    g_tg.up = 1;
    g_tg.cur = cur;
}

static void target_leave(void)
{
    g_tg.up = 0;
}

const AccScreen ab_screen_target = { "battle_target", target_match, target_poll, target_leave, ab_side_lines };

/* ------------------------------------------------------------------ */
/* Yes / no                                                            */
/* ------------------------------------------------------------------ */

static struct { int cur; } g_ch;

static int choice_match(void)
{
    Bt b;

    return on_screen(&b, 4);
}

static void choice_poll(int entering)
{
    Bt b;
    AccLine l;
    char text[64], word[64];
    int cur;

    if (!on_screen(&b, 4)) {
        return;
    }
    cur = bt_input_cursor(&b);
    if (!entering && cur == g_ch.cur) {
        return;
    }
    /* the two answers are the choice's own (BtlvYesNoWork, the core's task work) */
    if (!strbuf_text(rdp(b.core, cur == 1 ? CORE_NO : CORE_YES), text, (int)sizeof text)) {
        snprintf(text, sizeof text, "%s", ui_tr(cur == 1 ? "NO" : "YES"));
    }
    acc_word(text, word, (int)sizeof word);
    acc_line_start(&l);
    acc_part(&l, "%s", word);               /* the question came as a message */
    acc_position(&l, cur == 1 ? 2 : 1, 2);
    if (entering) {
        ab_open(&l);
    } else {
        ab_focus(&l);
    }
    g_ch.cur = cur;
}

const AccScreen ab_screen_choice = { "battle_choice", choice_match, choice_poll, NULL };
