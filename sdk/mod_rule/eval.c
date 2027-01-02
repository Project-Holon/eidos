/*
 * sdk/mod_rule/eval.c -- an expression's value.
 */

#include "rule.h"

#include "../game_numbers.h"
#include "../mod_v6.h"

/* (sdk/mod_bw.c) the nickname of a Pokemon that has one of its own: its length, 0 for none */
extern int bw_mon_nickname(BwMonRef mon, char *out, size_t size) __attribute__((weak));

static char g_fill[BW_RULE_FILLS][BW_RULE_TEXT_MAX + 1u];
static u32  g_fill_next;

/* @<key> and @<key>(<value>, ...): the key's line in the game's language
 * (the key itself when the file lost the line since the rule was loaded),
 * with the values in its {1} to {9} places. */
static int eval_string(BwRuleVm *vm, const BwRuleNode *n, BwRuleValue *out)
{
    const char *line = n->ival != 0 ? n->text : bw_mod_strings_get(vm->rule->root, n->text);
    const char *values[BW_MOD_STRINGS_VALUES_MAX];
    char nums[BW_MOD_STRINGS_VALUES_MAX][16];
    u32 count = 0;
    u16 arg;
    char *buf;

    if (line == NULL) {
        line = n->text;
    }
    if (n->left == BW_RULE_NO_NODE) {
        out->text = line;
        return 0;
    }
    for (arg = n->left; arg != BW_RULE_NO_NODE && count < BW_MOD_STRINGS_VALUES_MAX;
         arg = vm->rule->nodes[arg].right) {
        BwRuleValue v;

        if (rule_eval_node(vm, vm->rule->nodes[arg].left, &v) != 0) {
            return -1;
        }
        if (v.type == BW_RULE_T_TEXT) {
            values[count] = v.text != NULL ? v.text : "";
        } else {
            snprintf(nums[count], sizeof nums[count], "%ld", (long)v.i);
            values[count] = nums[count];
        }
        count++;
    }
    buf = g_fill[g_fill_next++ % BW_RULE_FILLS];
    bw_mod_strings_fill(line, values, count, buf, sizeof g_fill[0]);
    out->text = buf;
    return 0;
}

/* A line of one of the game's text banks as UTF-8 into `out`: its length, 0 for none. */
static size_t bank_line(u32 bank, u32 entry, char *out, size_t size)
{
    u16 unit[64];
    int i, n = bw_mod_text_get(2, bank, entry, 0, unit, 64);
    size_t o = 0;

    for (i = 0; i < n && i < 64 && o + 4u < size && unit[i] != 0xFFFFu; i++) {
        const u32 c = unit[i];

        if (c == 0xF000u) {             /* (a control code: its kind, a count, that many values) */
            i += i + 2 < n ? 2 + unit[i + 2] : n;
        } else if (c < 0x80u) {
            out[o++] = (char)c;
        } else if (c < 0x800u) {
            out[o++] = (char)(0xC0u | c >> 6);
            out[o++] = (char)(0x80u | (c & 0x3Fu));
        } else if (c < 0xFFFEu) {
            out[o++] = (char)(0xE0u | c >> 12);
            out[o++] = (char)(0x80u | (c >> 6 & 0x3Fu));
            out[o++] = (char)(0x80u | (c & 0x3Fu));
        }
    }
    out[o] = '\0';
    return o;
}

/* {mon:...} and its like. */
static int eval_name(BwRuleVm *vm, const BwRuleNode *n, BwRuleValue *out)
{
    static const u16 k_bank[BW_RULE_NAMES] = { GAME_TEXT_SPECIES, GAME_TEXT_SPECIES, GAME_TEXT_MOVES, GAME_TEXT_ITEMS,
                                               GAME_TEXT_ABILITIES, GAME_TEXT_TYPES, GAME_TEXT_TRAINERS, 0, 0 };
    const BwModState *st = bw_mod_state_table();
    BwRuleValue v;
    BwMonRef mon;
    char *buf = g_fill[g_fill_next++ % BW_RULE_FILLS];
    u32 id = 0;

    if (rule_eval_node(vm, n->left, &v) != 0) {
        return -1;
    }
    out->text = buf;
    buf[0] = '\0';
    if (n->ival == BW_RULE_NAME_TEXT) {
        snprintf(buf, sizeof g_fill[0], "%s", v.type == BW_RULE_T_TEXT && v.text != NULL ? v.text : "");
        return 0;
    }
    if (n->ival == BW_RULE_NAME_MON || v.type == BW_RULE_T_MON) {
        if (rule_state_mon(&v, &mon) != 0 || st == NULL) {
            return 0;
        }
        if (n->ival == BW_RULE_NAME_MON && bw_mon_nickname != NULL && bw_mon_nickname(mon, buf, sizeof g_fill[0]) > 0) {
            return 0;
        }
        {
            int (*const get)(BwMonRef, u32, u32 *) = mon.place == BW_MON_PARTY ? st->party_get
                                                     : mon.place == BW_MON_BOX ? st->box_get : st->battle_get;

            if (get == NULL || get(mon, BW_MON_FIELD_SPECIES, &id) != 0) {
                return 0;
            }
        }
    } else {
        id = (u32)value_number(&v);
    }
    if (k_bank[n->ival] == 0 || (bank_line(k_bank[n->ival], id, buf, sizeof g_fill[0]) == 0)) {
        snprintf(buf, sizeof g_fill[0], "%ld", (long)(s32)id);
    }
    return 0;
}

/* Evaluate a node's subscript. */
static int eval_sub(BwRuleVm *vm, const BwRuleNode *n, BwRuleValue *out)
{
    if (n->sub == BW_RULE_NO_NODE) {
        memset(out, 0, sizeof(*out));
        out->type = BW_RULE_T_INT;
        return 0;
    }
    return rule_eval_node(vm, n->sub, out);
}

/* Compare two values. */
static int values_equal(const BwRuleValue *a, const BwRuleValue *b)
{
    if (a->type == BW_RULE_T_TEXT || b->type == BW_RULE_T_TEXT) {
        const char *x = a->type == BW_RULE_T_TEXT ? a->text : "";
        const char *y = b->type == BW_RULE_T_TEXT ? b->text : "";

        return strcmp(x, y) == 0;
    }
    if (a->type == BW_RULE_T_MON || b->type == BW_RULE_T_MON) {
        if (a->type != b->type) {
            return 0;
        }
        return a->mon.handle == b->mon.handle &&
               a->mon.place == b->mon.place &&
               a->mon.side == b->mon.side &&
               a->mon.box == b->mon.box &&
               a->mon.slot == b->mon.slot;
    }
    return value_number(a) == value_number(b);
}

/* The order of two numbers. */
static int values_compare(const BwRuleValue *a, const BwRuleValue *b)
{
    s32 x = value_number(a);
    s32 y = value_number(b);

    if (x < y) {
        return -1;
    }
    if (x > y) {
        return 1;
    }
    return 0;
}

static s32 arith_mul(s32 a, s32 b)
{
    return as_s32((u32)a * (u32)b);
}

static s32 arith_div(s32 a, s32 b)
{
    if (b == 0) {
        return 0;       /* a division by zero gives 0 */
    }
    if (b == -1) {
        return as_s32(0u - (u32)a);
    }
    return a / b;
}

static s32 arith_mod(s32 a, s32 b)
{
    if (b == 0) {
        return 0;       /* a remainder by zero gives 0 */
    }
    if (b == -1) {
        return 0;
    }
    return a % b;
}

/* The value of one node. */
int rule_eval_node(BwRuleVm *vm, u32 index, BwRuleValue *out)
{
    const BwRuleNode *n;
    BwRuleValue a;
    BwRuleValue b;
    s32 x;
    s32 y;

    if (index >= vm->rule->node_count) {
        return -1;
    }
    if (vm_step(vm) != 0) {
        return -1;
    }
    n = &vm->rule->nodes[index];

    memset(out, 0, sizeof(*out));
    out->type = n->type;

    switch (n->op) {
    case BW_RULE_OP_NUM:
        out->i = n->ival;
        return 0;

    case BW_RULE_OP_BOOL:
        out->i = n->ival;
        return 0;

    case BW_RULE_OP_TEXT:
        out->text = n->text;
        return 0;

    case BW_RULE_OP_STRING:
        return eval_string(vm, n, out);

    case BW_RULE_OP_NAME:
        return eval_name(vm, n, out);

    case BW_RULE_OP_EVENT: {
        const BwRuleEvent *event = vm->rule->event;

        if (event == NULL || vm->event == NULL) {
            return -1;
        }
        rule_event_read(event, n->field, vm->event, out);
        return 0;
    }

    case BW_RULE_OP_STATE: {
        const BwRuleStateField *f = &g_rule_state_fields[n->state];
        BwRuleValue sub, second;

        if (eval_sub(vm, n, &sub) != 0 || (n->right != BW_RULE_NO_NODE && rule_eval_node(vm, n->right, &second) != 0)) {
            return -1;
        }
        if (f->readable == 0) {
            /* The port cannot answer the field yet; the rule reads 0. */
            out->i = 0;
            return 0;
        }
        (void)rule_state_read(f, f->kind == BW_RULE_SK_PLAIN ? NULL : &sub, n->right != BW_RULE_NO_NODE ? &second : NULL, &x);
        out->i = x;
        return 0;
    }

    case BW_RULE_OP_CELL: {
        BwRuleValue sub;
        int keyed;

        if (eval_sub(vm, n, &sub) != 0) {
            return -1;
        }
        keyed = n->sub != BW_RULE_NO_NODE;
        out->i = rule_cell_read(vm->owner, n->text, keyed, sub.i);
        return 0;
    }

    case BW_RULE_OP_TABLE: {
        BwRuleValue key;
        s32 v = 0;

        if (eval_sub(vm, n, &key) != 0) {
            return -1;
        }
        (void)bw_mod_table_get(vm->rule->ns, n->text, value_number(&key), &v);
        out->i = v;
        return 0;
    }

    case BW_RULE_OP_SETTING: {
        /* The settings model answers for the mod whose namespace is in
         * force; the rule's own is put in for the one read. */
        char saved[64];

        snprintf(saved, sizeof saved, "%s", bw_mod_menu_namespace());
        bw_mod_menu_set_namespace(vm->rule->ns);
        out->i = bw_mod_menu_setting_get(n->text);
        bw_mod_menu_set_namespace(saved);
        return 0;
    }

    case BW_RULE_OP_NEG:
        if (rule_eval_node(vm, n->left, &a) != 0) {
            return -1;
        }
        out->i = arith_sub(0, value_number(&a));
        return 0;

    case BW_RULE_OP_NOT:
        if (rule_eval_node(vm, n->left, &a) != 0) {
            return -1;
        }
        out->i = value_truth(&a) ? 0 : 1;
        return 0;

    case BW_RULE_OP_ADD:
    case BW_RULE_OP_SUB:
    case BW_RULE_OP_MUL:
    case BW_RULE_OP_DIV:
    case BW_RULE_OP_MOD:
    case BW_RULE_OP_MIN:
    case BW_RULE_OP_MAX:
        if (rule_eval_node(vm, n->left, &a) != 0 ||
            rule_eval_node(vm, n->right, &b) != 0) {
            return -1;
        }
        x = value_number(&a);
        y = value_number(&b);
        switch (n->op) {
        case BW_RULE_OP_ADD: out->i = arith_add(x, y); break;
        case BW_RULE_OP_SUB: out->i = arith_sub(x, y); break;
        case BW_RULE_OP_MUL: out->i = arith_mul(x, y); break;
        case BW_RULE_OP_DIV: out->i = arith_div(x, y); break;
        case BW_RULE_OP_MIN: out->i = x < y ? x : y; break;
        case BW_RULE_OP_MAX: out->i = x > y ? x : y; break;
        default:            out->i = arith_mod(x, y); break;
        }
        return 0;

    case BW_RULE_OP_EQ:
    case BW_RULE_OP_NE:
    case BW_RULE_OP_LT:
    case BW_RULE_OP_LE:
    case BW_RULE_OP_GT:
    case BW_RULE_OP_GE:
        if (rule_eval_node(vm, n->left, &a) != 0 ||
            rule_eval_node(vm, n->right, &b) != 0) {
            return -1;
        }
        switch (n->op) {
        case BW_RULE_OP_EQ:
            out->i = values_equal(&a, &b) ? 1 : 0;
            break;
        case BW_RULE_OP_NE:
            out->i = values_equal(&a, &b) ? 0 : 1;
            break;
        case BW_RULE_OP_LT:
            out->i = values_compare(&a, &b) < 0 ? 1 : 0;
            break;
        case BW_RULE_OP_LE:
            out->i = values_compare(&a, &b) <= 0 ? 1 : 0;
            break;
        case BW_RULE_OP_GT:
            out->i = values_compare(&a, &b) > 0 ? 1 : 0;
            break;
        default:
            out->i = values_compare(&a, &b) >= 0 ? 1 : 0;
            break;
        }
        return 0;

    case BW_RULE_OP_AND:
        if (rule_eval_node(vm, n->left, &a) != 0) {
            return -1;
        }
        if (!value_truth(&a)) {
            out->i = 0;
            return 0;
        }
        if (rule_eval_node(vm, n->right, &b) != 0) {
            return -1;
        }
        out->i = value_truth(&b) ? 1 : 0;
        return 0;

    case BW_RULE_OP_OR:
        if (rule_eval_node(vm, n->left, &a) != 0) {
            return -1;
        }
        if (value_truth(&a)) {
            out->i = 1;
            return 0;
        }
        if (rule_eval_node(vm, n->right, &b) != 0) {
            return -1;
        }
        out->i = value_truth(&b) ? 1 : 0;
        return 0;

    default:
        return -1;
    }
}
