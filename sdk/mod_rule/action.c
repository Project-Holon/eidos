/*
 * sdk/mod_rule/action.c -- what a rule does when its condition holds.
 */

#include "rule.h"
#include "../battle_code.h"
#include "../battle_more.h"

/*
 * The saved-data layer's namespace seam.
 *
 * The layer has no header of its own yet, so the prototypes are here (the
 * session service does the same, sdk/mod_net.c).  The namespace is the mod
 * that is calling: the loader sets it around every call it makes into a
 * mod, and the session service keys a message by it.
 */
extern void        bw_mod_savedata_set_namespace(const char *ns);
extern const char *bw_mod_savedata_namespace(void);

/* ------------------------------------------------------------------ */
/* The actions                                                        */
/* ------------------------------------------------------------------ */

/* Read a target's value. */
static int target_read(BwRuleVm *vm, const BwRuleTarget *t,
                       const BwRuleValue *sub, BwRuleValue *out)
{
    memset(out, 0, sizeof(*out));
    out->type = BW_RULE_T_INT;
    switch (t->kind) {
    case BW_RULE_TGT_EVENT: {
        const BwRuleEvent *event = vm->rule->event;

        if (event == NULL || vm->event == NULL) {
            return -1;
        }
        rule_event_read(event, t->field, vm->event, out);
        return 0;
    }
    case BW_RULE_TGT_STATE: {
        const BwRuleStateField *f = &g_rule_state_fields[t->state];
        s32 value = 0;

        if (f->readable == 0) {
            return -1;
        }
        (void)rule_state_read(f, f->kind == BW_RULE_SK_PLAIN ? NULL : sub, NULL, &value);
        out->i = value;
        return 0;
    }
    default: {
        int keyed = t->sub != BW_RULE_NO_NODE;

        out->i = rule_cell_read(vm->owner, t->cell, keyed, sub->i);
        return 0;
    }
    }
}

/* EIDOS_RULE_LOG=1 (docs/test-switches.md): each value a rule writes. */
static void log_write(const BwRuleVm *vm, const BwRuleTarget *t, const BwRuleValue *sub, s32 value)
{
    static int on = -1;
    const char *name = t->kind == BW_RULE_TGT_EVENT && vm->rule->event != NULL
                           ? vm->rule->event->fields[t->field].name
                       : t->kind == BW_RULE_TGT_STATE ? g_rule_state_fields[t->state].name : "state";

    if (on < 0) {
        const char *s = getenv("EIDOS_RULE_LOG");

        on = s != NULL && s[0] == '1';
    }
    if (on) {
        fprintf(stderr, "eidos: rule %s: %s[%ld] = %ld\n", vm->rule->name, name, (long)(sub != NULL ? sub->i : 0), (long)value);
    }
}

/* Write a target's value. */
static int target_write(BwRuleVm *vm, const BwRuleTarget *t,
                        const BwRuleValue *sub, s32 value)
{
    log_write(vm, t, sub, value);
    switch (t->kind) {
    case BW_RULE_TGT_EVENT: {
        const BwRuleEvent *event = vm->rule->event;

        if (event == NULL || vm->event == NULL) {
            return -1;
        }
        return rule_event_write(event, t->field, vm->event, value);
    }
    case BW_RULE_TGT_STATE: {
        const BwRuleStateField *f = &g_rule_state_fields[t->state];

        if (f->writable_ok == 0) {
            return -1;
        }
        return rule_state_write(f, f->kind == BW_RULE_SK_PLAIN ? NULL : sub, value);
    }
    default: {
        int keyed = t->sub != BW_RULE_NO_NODE;

        if (rule_cell_write(vm->owner, t->cell, keyed, sub->i, value) != 0) {
            return -1;
        }
        /* (in memory: the cells' file is written with the game's save,
         * bw_mod_rule_save_cells) */
        return 0;
    }
    }
}

/* The text of a value, for the message and the send. */
static const char *value_text(const BwRuleValue *v, char *buf, size_t size)
{
    if (v->type == BW_RULE_T_TEXT) {
        return v->text;
    }
    snprintf(buf, size, "%ld", (long)v->i);
    return buf;
}

/* ------------------------------------------------------------------ */
/* The peer send                                                       */
/* ------------------------------------------------------------------ */

/*
 * The `send` action: the value goes to the peers of the current session
 * (the language document, section 2; docs/mod-services.md, "Peer
 * sessions").
 *
 * The key is the mod's namespace.  The session service keys a message by
 * the mod that is calling (sdk/mod_net.c reads the namespace the
 * saved-data layer has in force), so the rule layer sets that namespace
 * to the rule's own around the send and puts back what was there.  The
 * mod with the same namespace on the other side is then the one that
 * receives the message, so the two sides agree as long as they use the
 * same namespace for the mod.
 *
 * The value is the text of the expression: a text goes as it is, and a
 * number as its digits.  A message is up to 4 KB of the mod's own bytes
 * (docs/mod-services.md), so a value that is longer is not sent.
 *
 * The action never fails the rule: a rule cannot fail while it runs (the
 * language document, section 4), so the port says what it could not do,
 * once, and the rule goes on.
 */

/* The send call the rule layer uses when the port has installed none: the
 * session service's own call, the one the services table carries
 * (sdk/mod_net.h). */
static int rule_send_default(const char *value)
{
    return bw_mod_net_session_send(0u, value, (u32)strlen(value));
}

/* The send's own report: once per rule, and the rule goes on. */
static void send_problem(BwRuleVm *vm, const char *what)
{
    if (vm->rule->send_reported) {
        return;
    }
    vm->rule->send_reported = 1;
    rule_report(vm->rule->label, vm->rule->name, 0, "%s", what);
}

/* The send action. */
static void action_send(BwRuleVm *vm, const BwRuleValue *value)
{
    int (*send)(const char *value);
    const char *text;
    const char *saved;
    char buf[32];
    size_t len;
    int rc;

    text = value_text(value, buf, sizeof buf);
    len = strlen(text);
    if (len > (size_t)BW_MOD_NET_MESSAGE_MAX) {
        send_problem(vm, "the value is longer than a session message, so it "
                         "was not sent");
        return;
    }
    if (vm->rule->ns[0] == '\0') {
        send_problem(vm, "the rule has no namespace, so the value could not "
                         "be keyed for the peers");
        return;
    }
    send = (g_rule_send != NULL) ? g_rule_send : rule_send_default;

    /* The key: the namespace of the mod the rule belongs to, for the time
     * the send takes. */
    saved = bw_mod_savedata_namespace();
    bw_mod_savedata_set_namespace(vm->rule->ns);
    if (strcmp(bw_mod_savedata_namespace(), vm->rule->ns) != 0) {
        /* The layer refused the name, so the message would carry no key
         * and no mod on the other side would take it. */
        bw_mod_savedata_set_namespace(saved);
        send_problem(vm, "the mod's namespace is not usable, so the value "
                         "could not be keyed for the peers");
        return;
    }
    rc = send(text);
    bw_mod_savedata_set_namespace(saved);
    if (rc != 0) {
        if (rc == BW_MOD_NET_E_NO_SESSION) {
            send_problem(vm, "there is no peer session, so the value was not "
                             "sent");
        } else {
            send_problem(vm, "the peer session did not take the value");
        }
    }
}

/* A battle action's value, 0 for one its verb has not: 0, or -1. */
static int battle_value(BwRuleVm *vm, u16 node, s32 *out)
{
    BwRuleValue v;

    *out = 0;
    if (node == BW_RULE_NO_NODE) {
        return 0;
    }
    if (rule_eval_node(vm, node, &v) != 0) {
        return -1;
    }
    *out = value_number(&v);
    return 0;
}

/* battle <verb> <values>: the battle service of the verb (sdk/battle_code.c),
 * which refuses when no battle code runs.  `second` was evaluated already. */
static int run_battle(BwRuleVm *vm, const BwRuleAction *a, const BwRuleValue *second)
{
    s32 x, y = value_number(second), z, w;

    if (battle_value(vm, a->expr, &x) != 0 || battle_value(vm, a->third, &z) != 0
        || battle_value(vm, a->fourth, &w) != 0) {
        return -1;
    }
    /* (a Pokemon can be a battle id, or `battler[id]`, `ally[id]` and their like, which are 256 more: as the actions below) */
    switch (a->verb) {
    case BW_RULE_BV_LINE:
        z -= z >= 256 ? 256 : 0;
        break;
    case BW_RULE_BV_HEAL: case BW_RULE_BV_DAMAGE: case BW_RULE_BV_STAT: case BW_RULE_BV_STATUS: case BW_RULE_BV_CURE:
    case BW_RULE_BV_TYPES: case BW_RULE_BV_FLINCH: case BW_RULE_BV_COUNTER: case BW_RULE_BV_ITEM: case BW_RULE_BV_BANNER:
        x -= x >= 256 ? 256 : 0;
        break;
    default:
        break;
    }
    if (a->verb >= BW_RULE_BV_MORE) {
        return bw_bm_do((u32)(a->verb - BW_RULE_BV_MORE), x, y, z) == 0 ? 0 : -1;
    }
    if (x < 0 || y < 0 || w < 0 || (z < 0 && a->verb != BW_RULE_BV_STAT)) {
        return -1;      /* (only a stat change goes down) */
    }
    switch (a->verb) {
    case BW_RULE_BV_HEAL:      return bw_bc_heal((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_DAMAGE:    return bw_bc_damage((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_STAT:      return bw_bc_stat((u32)x, (u32)y, z) == 0 ? 0 : -1;
    case BW_RULE_BV_STATUS:    return bw_bc_status((u32)x, (u32)y, (u32)z) == 0 ? 0 : -1;
    case BW_RULE_BV_CURE:      return bw_bc_cure((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_TYPES:     return bw_bc_types((u32)x, (u32)y, (u32)z) == 0 ? 0 : -1;
    case BW_RULE_BV_WEATHER:   return bw_bc_weather((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_FLINCH:    return bw_bc_flinch((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_COUNTER:   return bw_bc_counter((u32)x, (u32)y, (u32)z) == 0 ? 0 : -1;
    case BW_RULE_BV_ITEM:      return bw_bc_item((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_LINE:      return bw_bc_line((u32)x, (u32)y, (u32)z) == 0 ? 0 : -1;
    case BW_RULE_BV_BANNER:    return bw_bc_banner((u32)x, (u32)y) == 0 ? 0 : -1;
    case BW_RULE_BV_FIELD_ADD:
        return bw_bc_field_add((u32)x, (u32)y, (u32)z, a->points, a->npoints) == 0 ? 0 : -1;
    case BW_RULE_BV_FIELD_REMOVE:
        return bw_bc_field_remove((u32)x, (u32)y, (u32)z) == 0 ? 0 : -1;
    case BW_RULE_BV_TERRAIN:   return bw_bc_terrain_start((u32)x, (u32)y, (u32)z, (u32)w) == 0 ? 0 : -1;
    case BW_RULE_BV_TERRAIN_END: return bw_bc_terrain_end() == 0 ? 0 : -1;
    default:
        return -1;
    }
}

/* Run one action. */
int rule_do_action(BwRuleVm *vm, const BwRuleAction *a)
{
    BwRuleTarget t;
    BwRuleValue sub;
    BwRuleValue value;
    char buf[32];

    memset(&t, 0, sizeof t);
    t.kind = a->tkind;
    t.field = a->field;
    t.state = a->state;
    t.sub = a->sub;
    t.cell = a->cell;

    memset(&sub, 0, sizeof sub);
    sub.type = BW_RULE_T_INT;
    if (a->sub != BW_RULE_NO_NODE) {
        if (rule_eval_node(vm, a->sub, &sub) != 0) {
            return -1;
        }
    }

    switch (a->op) {
    case BW_RULE_ACT_REFUSE:
        vm->refused = 1;
        g_rule_quiet |= a->tkind != 0;
        return 0;

    case BW_RULE_ACT_SET:
    case BW_RULE_ACT_ADD:
    case BW_RULE_ACT_SUB:
        if (rule_eval_node(vm, a->expr, &value) != 0) {
            return -1;
        }
        if (a->op == BW_RULE_ACT_SET) {
            if (target_write(vm, &t, &sub, value_number(&value)) != 0) {
                return -1;
            }
            return 0;
        }
        {
            BwRuleValue current;
            s32 sum;

            if (target_read(vm, &t, &sub, &current) != 0) {
                return -1;
            }
            sum = a->op == BW_RULE_ACT_ADD
                      ? arith_add(value_number(&current), value_number(&value))
                      : arith_sub(value_number(&current), value_number(&value));
            if (target_write(vm, &t, &sub, sum) != 0) {
                return -1;
            }
        }
        return 0;

    case BW_RULE_ACT_MESSAGE:
        if (rule_eval_node(vm, a->expr, &value) != 0) {
            return -1;
        }
        bw_mod_message_show(value_text(&value, buf, sizeof buf));
        return 0;

    case BW_RULE_ACT_SEND:
        if (rule_eval_node(vm, a->expr, &value) != 0) {
            return -1;
        }
        action_send(vm, &value);
        return 0;

    case BW_RULE_ACT_ASK:
        {
            u32 ticket;

            if (rule_eval_node(vm, a->expr, &value) != 0) {
                return -1;
            }
            /* the question is the rule's mod's: its answer goes to that
             * mod's rules only (run_rule).  A full queue is not a fault
             * of the rule: the question is not asked, as a message past
             * the queue is not shown. */
            (void)bw_mod_message_confirm_ask_as(vm->rule->ns,
                                                value_text(&value, buf, sizeof buf),
                                                (u32)value_number(&sub), &ticket);
            return 0;
        }

    case BW_RULE_ACT_RELEASE:
        {
            const BwModState *st = bw_mod_state_table();
            BwMonRef mon;

            if (rule_eval_node(vm, a->expr, &value) != 0) {
                return -1;
            }
            if (st == NULL || st->mon_release == NULL ||
                rule_state_mon(&value, &mon) != 0) {
                return -1;
            }
            return st->mon_release(mon) == 0 ? 0 : -1;
        }

    case BW_RULE_ACT_GIVE:
        {
            const BwModState *st = bw_mod_state_table();
            s32 item, count;

            if (rule_eval_node(vm, a->expr, &value) != 0) {
                return -1;
            }
            item = value_number(&value);
            count = value_number(&sub);     /* evaluated above */
            if (st == NULL || st->item_add == NULL || item <= 0 ||
                item > 0xFFFF || count <= 0 || count > 0xFFFF) {
                return -1;
            }
            return st->item_add((u16)item, (u16)count) == 0 ? 0 : -1;
        }

    case BW_RULE_ACT_GIFT:
        {
            const BwModState *st = bw_mod_state_table();
            s32 slot;

            if (st == NULL || st->mystery_card_add == NULL || a->card == NULL) {
                return -1;
            }
            /* A card the save has already is not a fault: the rule
             * runs at every load. */
            slot = st->mystery_card_add(a->card, BW_MYSTERY_CARD_SIZE);
            return slot >= 0 || slot == BW_MYSTERY_ADD_KNOWN ? 0 : -1;
        }

    case BW_RULE_ACT_BOX:
    case BW_RULE_ACT_WITHDRAW:
        {
            const BwModState *st = bw_mod_state_table();
            s32 second = value_number(&sub);    /* evaluated above */

            if (st == NULL || rule_eval_node(vm, a->expr, &value) != 0 || second < 0) {
                return -1;
            }
            if (a->op == BW_RULE_ACT_BOX) {
                BwMonRef mon;

                if (st->mon_to_box_n == NULL || rule_state_mon(&value, &mon) != 0) {
                    return -1;
                }
                return st->mon_to_box_n(mon, (u32)second) == 0 ? 0 : -1;
            }
            if (st->mon_from_box == NULL || value_number(&value) < 0) {
                return -1;
            }
            return st->mon_from_box((u32)value_number(&value), (u32)second) == 0
                       ? 0 : -1;
        }

    case BW_RULE_ACT_BATTLE:
        return run_battle(vm, a, &sub);

    default:
        return -1;
    }
}
