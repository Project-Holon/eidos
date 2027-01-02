/*
 * sdk/mod_rule/parse.c -- a rule file into its tree.
 */

#include "rule.h"
#include "../battle_more.h"

static void parse_error(BwRuleParse *p, int line, const char *fmt, ...)
{
    va_list ap;

    if (p->err[0] != '\0') {
        return;     /* the first error is the one that counts */
    }
    va_start(ap, fmt);
    vsnprintf(p->err, sizeof p->err, fmt, ap);
    va_end(ap);
    p->err_line = line;
}

/* A new node of the rule's tree. */
static int new_node(BwRuleParse *p, int op, int type)
{
    BwRule *r = p->rule;
    BwRuleNode *n;
    u32 cap;
    BwRuleNode *grown;

    if (r->node_count >= BW_RULE_NODES_MAX) {
        parse_error(p, p->err_line, "the rule has too many expressions");
        return -1;
    }
    if (r->node_count >= r->node_cap) {
        cap = r->node_cap == 0 ? 32u : r->node_cap * 2u;
        if (cap > BW_RULE_NODES_MAX) {
            cap = BW_RULE_NODES_MAX;
        }
        grown = (BwRuleNode *)realloc(r->nodes, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            parse_error(p, p->err_line, "no room for the rule's expressions");
            return -1;
        }
        r->nodes = grown;
        r->node_cap = cap;
    }
    n = &r->nodes[r->node_count];
    memset(n, 0, sizeof(*n));
    n->op = (u8)op;
    n->type = (u8)type;
    n->left = BW_RULE_NO_NODE;
    n->right = BW_RULE_NO_NODE;
    n->sub = BW_RULE_NO_NODE;
    n->text = NULL;
    return (int)r->node_count++;
}

/* The next token of the line. */
int rule_next_token(BwRuleParse *p)
{
    if (rule_scan_next(&p->scan, &p->tok, p->err, sizeof p->err) != 0) {
        if (p->err[0] == '\0') {
            snprintf(p->err, sizeof p->err, "the line could not be read");
        }
        p->err_line = p->err_line > 0 ? p->err_line : 0;
        return -1;
    }
    return 0;
}

/* The current token is an operator with this text. */
static int tok_is_op(const BwRuleParse *p, const char *op)
{
    return p->tok.kind == BW_RULE_TK_OP && strcmp(p->tok.text, op) == 0;
}

/* The current token is this identifier. */
static int tok_is_ident(const BwRuleParse *p, const char *id)
{
    return p->tok.kind == BW_RULE_TK_IDENT && strcmp(p->tok.text, id) == 0;
}

/*
 * The types that may be compared with each other.  The language document
 * says a comparison needs the same type on both sides; a bool reads as
 * its number, so a bool and a number may be compared too.
 */
static int types_comparable(int a, int b)
{
    if (a == b) {
        return 1;
    }
    if ((a == BW_RULE_T_BOOL && b == BW_RULE_T_INT) ||
        (a == BW_RULE_T_INT && b == BW_RULE_T_BOOL)) {
        return 1;
    }
    return 0;
}

/*
 * The subscript of a name: `[<expr>]`.  Returns the node, or
 * BW_RULE_NO_NODE when there is none.
 */
static int parse_subscripts(BwRuleParse *p, int *second);

static int parse_subscript(BwRuleParse *p)
{
    return parse_subscripts(p, NULL);
}

/* The same, with a second expression after a comma when `second` is given. */
static int parse_subscripts(BwRuleParse *p, int *second)
{
    int node;

    if (p->tok.kind != BW_RULE_TK_LBRACKET) {
        return BW_RULE_NO_NODE;
    }
    if (rule_next_token(p) != 0) {
        return BW_RULE_NO_NODE;
    }
    node = rule_parse_expr(p);
    if (node < 0) {
        return BW_RULE_NO_NODE;
    }
    if (second != NULL && p->tok.kind == BW_RULE_TK_COMMA) {
        if (rule_next_token(p) != 0 || (*second = rule_parse_expr(p)) < 0) {
            return BW_RULE_NO_NODE;
        }
    }
    if (p->tok.kind != BW_RULE_TK_RBRACKET) {
        parse_error(p, p->err_line, "the subscript is not closed");
        return BW_RULE_NO_NODE;
    }
    if (rule_next_token(p) != 0) {
        return BW_RULE_NO_NODE;
    }
    return node;
}

/*
 * A name: `event.<field>`, `state.<cell>` or a state field, each with an
 * optional subscript.  Returns the node, or -1.
 */
static int parse_min_max(BwRuleParse *p)
{
    const int op = tok_is_ident(p, "min") ? BW_RULE_OP_MIN : BW_RULE_OP_MAX;
    int a, b, node;

    if (rule_next_token(p) != 0) {
        return -1;
    }
    if (p->tok.kind != BW_RULE_TK_LPAREN) {
        parse_error(p, p->err_line, "min and max take two numbers: max(a, b)");
        return -1;
    }
    if (rule_next_token(p) != 0 || (a = rule_parse_expr(p)) < 0) {
        return -1;
    }
    if (p->tok.kind != BW_RULE_TK_COMMA || rule_next_token(p) != 0 || (b = rule_parse_expr(p)) < 0
        || p->tok.kind != BW_RULE_TK_RPAREN || !type_is_number(p->rule->nodes[a].type)
        || !type_is_number(p->rule->nodes[b].type)) {
        if (p->err[0] == '\0') {
            parse_error(p, p->err_line, "min and max take two numbers: max(a, b)");
        }
        return -1;
    }
    if ((node = new_node(p, op, BW_RULE_T_INT)) < 0) {
        return -1;
    }
    p->rule->nodes[node].left = (u16)a;
    p->rule->nodes[node].right = (u16)b;
    return rule_next_token(p) != 0 ? -1 : node;
}

/* A number node, and the next word. */
static int number_node(BwRuleParse *p, int value)
{
    const int node = new_node(p, BW_RULE_OP_NUM, BW_RULE_T_INT);

    if (node < 0) {
        return -1;
    }
    p->rule->nodes[node].ival = value;
    return rule_next_token(p) != 0 ? -1 : node;
}

/* The place in the load order of the rule's mod, -1: none. */
static int rule_mod(const BwRuleParse *p)
{
    const char *const root = p->rule->ns[0] != '\0' ? bw_mod_strings_root(p->rule->ns) : NULL;
    u32 i;

    for (i = 0; root != NULL && i < bw_mod_count(); i++) {
        if (strcmp(bw_mod_root_at(i), root) == 0) {
            return (int)i;
        }
    }
    return -1;
}

/* terrain.<name>, weather.<name>, battle_text.<name>: the number a mod's own one got when the mods were loaded
 * (terrains.txt, weathers.txt, battle_text.txt), or eidos's and the game's. */
static int parse_named(BwRuleParse *p)
{
    const int terrain = tok_is_ident(p, "terrain"), weather = tok_is_ident(p, "weather");
    int v;

    if (rule_next_token(p) != 0) {
        return -1;
    }
    if (p->tok.kind != BW_RULE_TK_DOT) {
        parse_error(p, p->err_line, "a '.' and a name were expected");
        return -1;
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    v = p->tok.kind != BW_RULE_TK_IDENT ? -1
        : terrain ? bw_tt_named(p->tok.text, strlen(p->tok.text))
        : weather ? bw_bw_named(p->tok.text, strlen(p->tok.text))
                  : bw_btx_line(rule_mod(p), p->tok.text, strlen(p->tok.text));
    if (v < 0 && g_rule_look && p->tok.kind == BW_RULE_TK_IDENT) {
        v = 0;
    }
    if (v < 0) {
        parse_error(p, p->err_line, terrain ? "no terrain is called '%s' (terrains.txt)"
                    : weather ? "no weather is called '%s' (weathers.txt)" : "the mod has no battle text '%s' (battle_text.txt)",
                    p->tok.text);
        return -1;
    }
    return number_node(p, v);
}

static int parse_name(BwRuleParse *p)
{
    const BwRuleStateField *sf;
    const BwRuleField *f;
    int node;
    int sub;

    if (p->tok.kind != BW_RULE_TK_IDENT) {
        parse_error(p, p->err_line, "a name was expected");
        return -1;
    }
    if (tok_is_ident(p, "terrain") || tok_is_ident(p, "weather") || tok_is_ident(p, "battle_text")) {
        return parse_named(p);
    }

    if (tok_is_ident(p, "event")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'event'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a payload field's name was expected");
            return -1;
        }
        f = rule_field_by_name(p->event, p->tok.text);
        if (f == NULL) {
            parse_error(p, p->err_line,
                        "the event %s has no field '%s'",
                        p->event->name, p->tok.text);
            return -1;
        }
        if (f->kind == BW_RULE_FK_ARRAY) {
            parse_error(p, p->err_line,
                        "the field '%s' is a list, and a rule cannot read it",
                        f->name);
            return -1;
        }
        node = new_node(p, BW_RULE_OP_EVENT,
                        f->kind == BW_RULE_FK_MON ? BW_RULE_T_MON
                                                  : BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].field = (u8)(f - p->event->fields);
        p->rule->nodes[node].text = f->name;
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return node;
    }

    /* table.<name>[key]: a value of one of the mod's own data tables
     * (sdk/mod_table.h); a key the table does not have reads its
     * default. */
    if (tok_is_ident(p, "table")) {
        int sub;

        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'table'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a table's name was expected");
            return -1;
        }
        if (!bw_mod_table_exists(p->rule->ns, p->tok.text)) {
            parse_error(p, p->err_line, "the mod has no table '%s' (a "
                        "`table` line in its manifest)", p->tok.text);
            return -1;
        }
        node = new_node(p, BW_RULE_OP_TABLE, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].text = rule_string(p->rule, p->tok.text);
        if (p->rule->nodes[node].text == NULL) {
            parse_error(p, p->err_line, "no room for the table's name");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        sub = parse_subscript(p);
        if (p->err[0] != '\0') {
            return -1;
        }
        if (sub == BW_RULE_NO_NODE) {
            parse_error(p, p->err_line, "a table is read with a key: "
                        "table.<name>[key]");
            return -1;
        }
        if (!type_is_number(p->rule->nodes[sub].type)) {
            parse_error(p, p->err_line, "a table's key must be a number");
            return -1;
        }
        p->rule->nodes[node].sub = (u16)sub;
        return node;
    }

    /* setting.<key>: the value of one of the mod's own settings (the
     * settings declaration in its manifest), read when the rule runs. */
    if (tok_is_ident(p, "setting")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'setting'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a setting's key was expected");
            return -1;
        }
        if (p->rule->ns[0] == '\0') {
            parse_error(p, p->err_line,
                        "the rule has no namespace, so it has no settings");
            return -1;
        }
        node = new_node(p, BW_RULE_OP_SETTING, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        {
            /* A key may hold dots (`setting.nuzlocke.dupes`): the words
             * after the first are joined back with them. */
            char key[512];

            snprintf(key, sizeof key, "%s", p->tok.text);
            if (rule_next_token(p) != 0) {
                return -1;
            }
            while (p->tok.kind == BW_RULE_TK_DOT) {
                size_t n = strlen(key);

                if (rule_next_token(p) != 0) {
                    return -1;
                }
                if (p->tok.kind != BW_RULE_TK_IDENT) {
                    parse_error(p, p->err_line, "a word was expected after "
                                "'.' in the setting's key");
                    return -1;
                }
                snprintf(key + n, sizeof key - n, ".%s", p->tok.text);
                if (rule_next_token(p) != 0) {
                    return -1;
                }
            }
            p->rule->nodes[node].text = rule_string(p->rule, key);
        }
        if (p->rule->nodes[node].text == NULL) {
            parse_error(p, p->err_line, "no room for the setting's key");
            return -1;
        }
        return node;
    }

    if (tok_is_ident(p, "state")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'state'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a cell's name was expected");
            return -1;
        }
        if (p->rule->ns[0] == '\0') {
            parse_error(p, p->err_line,
                        "the rule has no state namespace, so it has no cells");
            return -1;
        }
        node = new_node(p, BW_RULE_OP_CELL, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->uses_cells = 1;
        p->rule->nodes[node].text = rule_string(p->rule, p->tok.text);
        if (p->rule->nodes[node].text == NULL) {
            parse_error(p, p->err_line, "no room for the cell's name");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        sub = parse_subscript(p);
        if (p->err[0] != '\0') {
            return -1;
        }
        if (sub != BW_RULE_NO_NODE) {
            if (p->rule->nodes[sub].type != BW_RULE_T_INT) {
                parse_error(p, p->err_line,
                            "a cell's key must be a number");
                return -1;
            }
            p->rule->nodes[node].sub = (u16)sub;
        }
        return node;
    }

    if (tok_is_ident(p, "min") || tok_is_ident(p, "max")) {
        return parse_min_max(p);
    }

    /* A state field. */
    sf = rule_state_by_name(p->tok.text);
    if (sf == NULL) {
        parse_error(p, p->err_line, "'%s' is not a name of the language",
                    p->tok.text);
        return -1;
    }
    if (sf->readable == 0) {
        /* The name is one of the language's, but the port cannot answer it
         * yet, so no rule may use it. */
        parse_error(p, p->err_line,
                    "the port cannot read '%s' yet, so no rule may use it",
                    sf->name);
        return -1;
    }
    if (sf->kind == BW_RULE_SK_PLAIN) {
        if (p->tok.kind == BW_RULE_TK_LBRACKET) {
            parse_error(p, p->err_line, "'%s' takes no subscript", sf->name);
            return -1;
        }
    }
    node = new_node(p, BW_RULE_OP_STATE, BW_RULE_T_INT);
    if (node < 0) {
        return -1;
    }
    p->rule->nodes[node].state = (u8)(sf - g_rule_state_fields);
    p->rule->nodes[node].text = sf->name;
    if (rule_next_token(p) != 0) {
        return -1;
    }
    {
        int second = -1;

        sub = parse_subscripts(p, sf->kind == BW_RULE_SK_MON_INT ? &second : NULL);
        if (p->err[0] != '\0') {
            return -1;
        }
        if (sf->kind == BW_RULE_SK_MON_INT) {
            if (second < 0 || !type_is_number(p->rule->nodes[second].type)) {
                parse_error(p, p->err_line, "'%s' takes two: a Pokemon and a number", sf->name);
                return -1;
            }
            p->rule->nodes[node].right = (u16)second;
        }
    }
    if (sf->kind == BW_RULE_SK_PLAIN) {
        if (sub != BW_RULE_NO_NODE) {
            parse_error(p, p->err_line, "'%s' takes no subscript", sf->name);
            return -1;
        }
    } else {
        if (sub == BW_RULE_NO_NODE) {
            parse_error(p, p->err_line, "'%s' needs a subscript", sf->name);
            return -1;
        }
        if (sf->kind == BW_RULE_SK_MON || sf->kind == BW_RULE_SK_MON_INT) {
            if (p->rule->nodes[sub].type != BW_RULE_T_MON &&
                p->rule->nodes[sub].type != BW_RULE_T_INT) {
                parse_error(p, p->err_line,
                            "'%s' takes a Pokemon or a party position",
                            sf->name);
                return -1;
            }
        } else if (p->rule->nodes[sub].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "'%s' takes a number", sf->name);
            return -1;
        }
        p->rule->nodes[node].sub = (u16)sub;
    }
    return node;
}

/* "@" <key> [ "(" <expr> { "," <expr> } ")" ]: a text, the line `key` of
 * the mod's strings.<lang>.txt or strings.txt.  A key neither file has is
 * a load error, as a table the mod does not declare is.  Each value is a
 * text or a number, at most BW_MOD_STRINGS_VALUES_MAX of them. */
static int parse_string(BwRuleParse *p)
{
    int node = new_node(p, BW_RULE_OP_STRING, BW_RULE_T_TEXT);
    int prev;
    int count = 0;

    if (node < 0) {
        return -1;
    }
    if (p->rule->root == NULL) {
        p->rule->root = rule_string(p->rule, p->rule->base != NULL ? p->rule->base : "");
    }
    p->rule->nodes[node].text = rule_string(p->rule, p->tok.text);
    if (p->rule->root == NULL || p->rule->nodes[node].text == NULL) {
        parse_error(p, p->err_line, "no room for the text");
        return -1;
    }
    if (bw_mod_strings_get(p->rule->root, p->tok.text) == NULL) {
        parse_error(p, p->err_line, "@%s is in neither strings.%s.txt nor strings.txt of the mod",
                    p->tok.text, bw_mod_lang_code());
        return -1;
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    if (p->tok.kind != BW_RULE_TK_LPAREN) {
        return node;
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    prev = node;
    for (;;) {
        int arg;
        int value = rule_parse_expr(p);

        if (value < 0) {
            return -1;
        }
        if (p->rule->nodes[value].type != BW_RULE_T_TEXT &&
            p->rule->nodes[value].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "a value of @%s must be a text or a number",
                        p->rule->nodes[node].text);
            return -1;
        }
        if (++count > BW_MOD_STRINGS_VALUES_MAX) {
            parse_error(p, p->err_line, "@%s takes at most %d values ({1} to {%d})",
                        p->rule->nodes[node].text, BW_MOD_STRINGS_VALUES_MAX,
                        BW_MOD_STRINGS_VALUES_MAX);
            return -1;
        }
        arg = new_node(p, BW_RULE_OP_ARG, BW_RULE_T_TEXT);
        if (arg < 0) {
            return -1;
        }
        p->rule->nodes[arg].left = (u16)value;
        if (prev == node) {
            p->rule->nodes[node].left = (u16)arg;
        } else {
            p->rule->nodes[prev].right = (u16)arg;
        }
        prev = arg;
        if (p->tok.kind == BW_RULE_TK_COMMA) {
            if (rule_next_token(p) != 0) {
                return -1;
            }
            continue;
        }
        if (p->tok.kind != BW_RULE_TK_RPAREN) {
            parse_error(p, p->err_line, "expected ',' or ')' after a value of @%s",
                        p->rule->nodes[node].text);
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return node;
    }
}

/* A text in quotes with names in it: "{mon:event.mon} can't use {item:event.item}!".  It becomes a line with {1}, {2} ... and
 * a value for each, as @<key>(...) has; {{ is one brace.  -2: it has none. */
static int parse_names(BwRuleParse *p)
{
    static const char *const k_name[BW_RULE_NAMES] = { "mon", "species", "move", "item", "ability", "type", "trainer", "number",
                                                       "text" };
    const char *const from = p->rule->nodes != NULL ? rule_string(p->rule, p->tok.text) : NULL;
    const BwRuleScan scan = p->scan;
    const BwRuleToken tok = p->tok;
    const char *s;
    char line[BW_RULE_TEXT_MAX + 1u];
    size_t n = 0;
    int node = -1, prev = -1, count = 0;

    if (from == NULL || strstr(from, ":") == NULL || strchr(from, '{') == NULL) {
        return -2;
    }
    for (s = from; *s != '\0' && n + 4u < sizeof line;) {
        const char *const colon = s[0] == '{' ? strchr(s, ':') : NULL;
        const char *const end = colon != NULL ? strchr(colon, '}') : NULL;
        int k, value, name, arg;

        if (s[0] == '{' && s[1] == '{') {
            line[n++] = *s++;
            line[n++] = *s++;
            continue;
        }
        for (k = 0; end != NULL && k < BW_RULE_NAMES
                    && (strlen(k_name[k]) != (size_t)(colon - s - 1) || strncmp(s + 1, k_name[k], strlen(k_name[k])) != 0); k++) {
        }
        if (end == NULL || k == BW_RULE_NAMES) {
            line[n++] = *s++;           /* (no name of ours: a letter as any other) */
            continue;
        }
        if (++count > BW_MOD_STRINGS_VALUES_MAX) {
            parse_error(p, p->err_line, "a text takes at most %d names", BW_MOD_STRINGS_VALUES_MAX);
            return -1;
        }
        if (node < 0) {
            node = new_node(p, BW_RULE_OP_STRING, BW_RULE_T_TEXT);
            if (node < 0) {
                return -1;
            }
            p->rule->nodes[node].ival = 1;      /* (`text` is the line itself, no key) */
        }
        p->scan.p = colon + 1;
        p->scan.end = end;
        if (rule_next_token(p) != 0 || (value = rule_parse_expr(p)) < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END
            || (p->rule->nodes[value].type == BW_RULE_T_MON ? k != BW_RULE_NAME_MON && k != BW_RULE_NAME_SPECIES
                : p->rule->nodes[value].type == BW_RULE_T_TEXT ? k != BW_RULE_NAME_TEXT : k == BW_RULE_NAME_TEXT)) {
            parse_error(p, p->err_line, "{%s:...} has a value it cannot show", k_name[k]);
            return -1;
        }
        name = new_node(p, BW_RULE_OP_NAME, BW_RULE_T_TEXT);
        arg = new_node(p, BW_RULE_OP_ARG, BW_RULE_T_TEXT);
        if (name < 0 || arg < 0) {
            return -1;
        }
        p->rule->nodes[name].ival = k;
        p->rule->nodes[name].left = (u16)value;
        p->rule->nodes[arg].left = (u16)name;
        if (prev < 0) {
            p->rule->nodes[node].left = (u16)arg;
        } else {
            p->rule->nodes[prev].right = (u16)arg;
        }
        prev = arg;
        line[n++] = '{';
        line[n++] = (char)('0' + count);
        line[n++] = '}';
        s = end + 1;
    }
    p->scan = scan;
    p->tok = tok;
    if (node < 0) {
        return -2;
    }
    line[n] = '\0';
    if ((p->rule->nodes[node].text = rule_string(p->rule, line)) == NULL) {
        parse_error(p, p->err_line, "no room for the text");
        return -1;
    }
    return rule_next_token(p) != 0 ? -1 : node;
}

/* <atom> */
static int parse_atom(BwRuleParse *p)
{
    int node;

    switch (p->tok.kind) {
    case BW_RULE_TK_NUMBER:
        node = new_node(p, BW_RULE_OP_NUM, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].ival = p->tok.ival;
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return node;

    case BW_RULE_TK_STRING:
        node = parse_names(p);
        if (node != -2) {
            return node;
        }
        node = new_node(p, BW_RULE_OP_TEXT, BW_RULE_T_TEXT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].text = rule_string(p->rule, p->tok.text);
        if (p->rule->nodes[node].text == NULL) {
            parse_error(p, p->err_line, "no room for the text");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return node;

    case BW_RULE_TK_AT:
        /* @<key> and @<key>(<value>, ...): the key's line of the mod's
         * strings files in the game's language, with the values in its {1}
         * to {9} places (docs/mod-strings.md) */
        return parse_string(p);

    case BW_RULE_TK_IDENT:
        if (strcmp(p->tok.text, "true") == 0) {
            node = new_node(p, BW_RULE_OP_BOOL, BW_RULE_T_BOOL);
            if (node < 0) {
                return -1;
            }
            p->rule->nodes[node].ival = 1;
            if (rule_next_token(p) != 0) {
                return -1;
            }
            return node;
        }
        if (strcmp(p->tok.text, "false") == 0) {
            node = new_node(p, BW_RULE_OP_BOOL, BW_RULE_T_BOOL);
            if (node < 0) {
                return -1;
            }
            p->rule->nodes[node].ival = 0;
            if (rule_next_token(p) != 0) {
                return -1;
            }
            return node;
        }
        return parse_name(p);

    case BW_RULE_TK_LPAREN:
        if (rule_next_token(p) != 0) {
            return -1;
        }
        node = rule_parse_expr(p);
        if (node < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_RPAREN) {
            parse_error(p, p->err_line, "the parenthesis is not closed");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return node;

    case BW_RULE_TK_END:
        parse_error(p, p->err_line, "a value was expected");
        return -1;

    default:
        parse_error(p, p->err_line, "a value was expected");
        return -1;
    }
}

/* <unary> */
static int parse_unary(BwRuleParse *p)
{
    int operand;
    int node;

    if (tok_is_op(p, "-")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        operand = parse_atom(p);
        if (operand < 0) {
            return -1;
        }
        if (p->rule->nodes[operand].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "'-' needs a number");
            return -1;
        }
        node = new_node(p, BW_RULE_OP_NEG, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].left = (u16)operand;
        return node;
    }
    return parse_atom(p);
}

/* <product> */
static int parse_product(BwRuleParse *p)
{
    int left;
    int right;
    int node;
    int op;

    left = parse_unary(p);
    if (left < 0) {
        return -1;
    }
    for (;;) {
        if (tok_is_op(p, "*")) {
            op = BW_RULE_OP_MUL;
        } else if (tok_is_op(p, "/")) {
            op = BW_RULE_OP_DIV;
        } else if (tok_is_op(p, "%")) {
            op = BW_RULE_OP_MOD;
        } else {
            break;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        right = parse_unary(p);
        if (right < 0) {
            return -1;
        }
        if (p->rule->nodes[left].type != BW_RULE_T_INT ||
            p->rule->nodes[right].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "arithmetic needs numbers");
            return -1;
        }
        node = new_node(p, op, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].left = (u16)left;
        p->rule->nodes[node].right = (u16)right;
        left = node;
    }
    return left;
}

/* <sum> */
static int parse_sum(BwRuleParse *p)
{
    int left;
    int right;
    int node;
    int op;

    left = parse_product(p);
    if (left < 0) {
        return -1;
    }
    for (;;) {
        if (tok_is_op(p, "+")) {
            op = BW_RULE_OP_ADD;
        } else if (tok_is_op(p, "-")) {
            op = BW_RULE_OP_SUB;
        } else {
            break;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        right = parse_product(p);
        if (right < 0) {
            return -1;
        }
        if (p->rule->nodes[left].type != BW_RULE_T_INT ||
            p->rule->nodes[right].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "arithmetic needs numbers");
            return -1;
        }
        node = new_node(p, op, BW_RULE_T_INT);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].left = (u16)left;
        p->rule->nodes[node].right = (u16)right;
        left = node;
    }
    return left;
}

/* <cmp> */
static int parse_cmp(BwRuleParse *p)
{
    int left;
    int right;
    int node;
    int op;

    left = parse_sum(p);
    if (left < 0) {
        return -1;
    }
    if (tok_is_op(p, "==")) {
        op = BW_RULE_OP_EQ;
    } else if (tok_is_op(p, "!=")) {
        op = BW_RULE_OP_NE;
    } else if (tok_is_op(p, "<")) {
        op = BW_RULE_OP_LT;
    } else if (tok_is_op(p, "<=")) {
        op = BW_RULE_OP_LE;
    } else if (tok_is_op(p, ">")) {
        op = BW_RULE_OP_GT;
    } else if (tok_is_op(p, ">=")) {
        op = BW_RULE_OP_GE;
    } else {
        return left;
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    right = parse_sum(p);
    if (right < 0) {
        return -1;
    }
    if (!types_comparable(p->rule->nodes[left].type,
                          p->rule->nodes[right].type)) {
        parse_error(p, p->err_line,
                    "the two sides of the comparison have different types");
        return -1;
    }
    node = new_node(p, op, BW_RULE_T_BOOL);
    if (node < 0) {
        return -1;
    }
    p->rule->nodes[node].left = (u16)left;
    p->rule->nodes[node].right = (u16)right;
    return node;
}

/* <not> */
static int parse_not(BwRuleParse *p)
{
    int operand;
    int node;

    if (!tok_is_op(p, "!")) {
        return parse_cmp(p);
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    operand = parse_cmp(p);
    if (operand < 0) {
        return -1;
    }
    if (!type_is_number(p->rule->nodes[operand].type)) {
        parse_error(p, p->err_line, "'!' needs true or false");
        return -1;
    }
    node = new_node(p, BW_RULE_OP_NOT, BW_RULE_T_BOOL);
    if (node < 0) {
        return -1;
    }
    p->rule->nodes[node].left = (u16)operand;
    return node;
}

/* <and> */
static int parse_and(BwRuleParse *p)
{
    int left;
    int right;
    int node;

    left = parse_not(p);
    if (left < 0) {
        return -1;
    }
    while (tok_is_op(p, "&&")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        right = parse_not(p);
        if (right < 0) {
            return -1;
        }
        if (!type_is_number(p->rule->nodes[left].type) ||
            !type_is_number(p->rule->nodes[right].type)) {
            parse_error(p, p->err_line, "'&&' needs true or false");
            return -1;
        }
        node = new_node(p, BW_RULE_OP_AND, BW_RULE_T_BOOL);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].left = (u16)left;
        p->rule->nodes[node].right = (u16)right;
        left = node;
    }
    return left;
}

/* <or> */
static int parse_or(BwRuleParse *p)
{
    int left;
    int right;
    int node;

    left = parse_and(p);
    if (left < 0) {
        return -1;
    }
    while (tok_is_op(p, "||")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        right = parse_and(p);
        if (right < 0) {
            return -1;
        }
        if (!type_is_number(p->rule->nodes[left].type) ||
            !type_is_number(p->rule->nodes[right].type)) {
            parse_error(p, p->err_line, "'||' needs true or false");
            return -1;
        }
        node = new_node(p, BW_RULE_OP_OR, BW_RULE_T_BOOL);
        if (node < 0) {
            return -1;
        }
        p->rule->nodes[node].left = (u16)left;
        p->rule->nodes[node].right = (u16)right;
        left = node;
    }
    return left;
}

/* <expr> */
int rule_parse_expr(BwRuleParse *p)
{
    int node;

    if (p->depth >= (int)BW_RULE_DEPTH_MAX) {
        parse_error(p, p->err_line, "the expression is too deep");
        return -1;
    }
    p->depth++;
    node = parse_or(p);
    p->depth--;
    return node;
}

/*
 * A target: `event.<field>`, `state.<cell>` or a state field, each with an
 * optional subscript.  The target must be one a rule may write.
 */
static int parse_target(BwRuleParse *p, BwRuleTarget *t)
{
    const BwRuleStateField *sf;
    const BwRuleField *f;
    int sub;

    memset(t, 0, sizeof(*t));
    t->sub = BW_RULE_NO_NODE;

    if (p->tok.kind != BW_RULE_TK_IDENT) {
        parse_error(p, p->err_line, "a target was expected");
        return -1;
    }

    if (tok_is_ident(p, "event")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'event'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a payload field's name was expected");
            return -1;
        }
        f = rule_field_by_name(p->event, p->tok.text);
        if (f == NULL) {
            parse_error(p, p->err_line, "the event %s has no field '%s'",
                        p->event->name, p->tok.text);
            return -1;
        }
        if ((f->flags & BW_RULE_FF_MOD) == 0) {
            parse_error(p, p->err_line,
                        "the field '%s' cannot be changed by a rule",
                        f->name);
            return -1;
        }
        t->kind = BW_RULE_TGT_EVENT;
        t->field = (u8)(f - p->event->fields);
        if (rule_next_token(p) != 0) {
            return -1;
        }
        return 0;
    }

    if (tok_is_ident(p, "state")) {
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_DOT) {
            parse_error(p, p->err_line, "a '.' was expected after 'state'");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_IDENT) {
            parse_error(p, p->err_line, "a cell's name was expected");
            return -1;
        }
        if (p->rule->ns[0] == '\0') {
            parse_error(p, p->err_line,
                        "the rule has no state namespace, so it has no cells");
            return -1;
        }
        t->kind = BW_RULE_TGT_CELL;
        t->cell = rule_string(p->rule, p->tok.text);
        if (t->cell == NULL) {
            parse_error(p, p->err_line, "no room for the cell's name");
            return -1;
        }
        p->rule->uses_cells = 1;
        if (rule_next_token(p) != 0) {
            return -1;
        }
        sub = parse_subscript(p);
        if (p->err[0] != '\0') {
            return -1;
        }
        if (sub != BW_RULE_NO_NODE) {
            if (p->rule->nodes[sub].type != BW_RULE_T_INT) {
                parse_error(p, p->err_line, "a cell's key must be a number");
                return -1;
            }
            t->sub = (u16)sub;
        }
        return 0;
    }

    sf = rule_state_by_name(p->tok.text);
    if (sf == NULL) {
        parse_error(p, p->err_line, "'%s' is not a name of the language",
                    p->tok.text);
        return -1;
    }
    if (sf->writable == 0) {
        parse_error(p, p->err_line, "'%s' cannot be changed by a rule",
                    sf->name);
        return -1;
    }
    if (sf->writable_ok == 0) {
        parse_error(p, p->err_line,
                    "the port cannot write '%s' yet, so no rule may write it",
                    sf->name);
        return -1;
    }
    t->kind = BW_RULE_TGT_STATE;
    t->state = (u8)(sf - g_rule_state_fields);
    if (rule_next_token(p) != 0) {
        return -1;
    }
    sub = parse_subscript(p);
    if (p->err[0] != '\0') {
        return -1;
    }
    if (sf->kind == BW_RULE_SK_PLAIN) {
        if (sub != BW_RULE_NO_NODE) {
            parse_error(p, p->err_line, "'%s' takes no subscript", sf->name);
            return -1;
        }
    } else {
        if (sub == BW_RULE_NO_NODE) {
            parse_error(p, p->err_line, "'%s' needs a subscript", sf->name);
            return -1;
        }
        if (sf->kind == BW_RULE_SK_MON) {
            if (p->rule->nodes[sub].type != BW_RULE_T_MON &&
                p->rule->nodes[sub].type != BW_RULE_T_INT) {
                parse_error(p, p->err_line,
                            "'%s' takes a Pokemon or a party position",
                            sf->name);
                return -1;
            }
        } else if (p->rule->nodes[sub].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "'%s' takes a number", sf->name);
            return -1;
        }
        t->sub = (u16)sub;
    }
    return 0;
}

/* ------------------------------------------------------------------ */
/* The actions                                                        */
/* ------------------------------------------------------------------ */

/*
 * battle <verb> <values>: one of the battle services (docs/battle-code.md),
 * in a battle.code rule.  The verb's name, how many values it takes (and
 * field_add's event names after them).
 */
static const struct {
    const char *name;
    u8 verb, values;
} k_battle_verbs[] = {
    { "heal", BW_RULE_BV_HEAL, 2 },         { "damage", BW_RULE_BV_DAMAGE, 2 },
    { "stat", BW_RULE_BV_STAT, 3 },         { "status", BW_RULE_BV_STATUS, 3 },
    { "cure", BW_RULE_BV_CURE, 2 },         { "types", BW_RULE_BV_TYPES, 3 },
    { "weather", BW_RULE_BV_WEATHER, 2 },   { "flinch", BW_RULE_BV_FLINCH, 2 },
    { "counter", BW_RULE_BV_COUNTER, 3 },   { "item", BW_RULE_BV_ITEM, 2 },
    { "line", BW_RULE_BV_LINE, 3 },         { "banner", BW_RULE_BV_BANNER, 2 },
    { "field_add", BW_RULE_BV_FIELD_ADD, 3 }, { "field_remove", BW_RULE_BV_FIELD_REMOVE, 3 },
    { "terrain", BW_RULE_BV_TERRAIN, 4 },   { "terrain_end", BW_RULE_BV_TERRAIN_END, 0 }
};

#define BATTLE_POINTS_MAX 24    /* (sdk/battle_handlers.c's MAX_POINTS) */

extern int bw_bh_point_by_name(const char *s, size_t n);

static int parse_battle(BwRuleParse *p, BwRuleAction *a)
{
    BwRule *r = p->rule;
    u16 *nodes[4];
    u32 i, k, values = 0;
    int verb = -1, code = -1, more;        /* (the table's row; the action's number) */

    if (p->event->kind != BW_EVENT_BATTLE_CODE) {
        parse_error(p, p->err_line, "'battle' is an action of battle.code rules only");
        return -1;
    }
    if (p->tok.kind == BW_RULE_TK_IDENT) {
        for (k = 0; k < sizeof k_battle_verbs / sizeof k_battle_verbs[0]; k++) {
            if (strcmp(p->tok.text, k_battle_verbs[k].name) == 0) {
                verb = (int)k;
                code = k_battle_verbs[k].verb;
                values = k_battle_verbs[k].values;
                break;
            }
        }
        if (verb < 0 && (more = bw_bm_verb_by_name(p->tok.text, &values)) >= 0) {
            verb = code = BW_RULE_BV_MORE + more;        /* (sdk/battle_more.h's) */
        }
    }
    if (verb < 0) {
        parse_error(p, p->err_line, "'%s' is not an action of 'battle' (docs/battle-code.md lists them)", p->tok.text);
        return -1;
    }
    if (rule_next_token(p) != 0) {
        return -1;
    }
    a->expr = a->sub = a->third = a->fourth = BW_RULE_NO_NODE;
    nodes[0] = &a->expr;
    nodes[1] = &a->sub;         /* (the second value rides in the subscript slot, as give's count) */
    nodes[2] = &a->third;
    nodes[3] = &a->fourth;
    for (i = 0; i < values; i++) {
        int e, named = -1;

        /* `terrain volcanic` and `weather snow`: the name alone; the numbers after it can be left out */
        if (i == 0 && p->tok.kind == BW_RULE_TK_IDENT) {
            named = code == BW_RULE_BV_TERRAIN ? bw_tt_named(p->tok.text, strlen(p->tok.text))
                    : code == BW_RULE_BV_WEATHER ? bw_bw_named(p->tok.text, strlen(p->tok.text)) : -1;
            if (named < 0 && g_rule_look && (code == BW_RULE_BV_TERRAIN || code == BW_RULE_BV_WEATHER)) {
                BwRuleParse next = *p;

                /* (a name alone: nothing follows that makes it a longer one) */
                named = rule_next_token(&next) == 0 && (next.tok.kind == BW_RULE_TK_END || next.tok.kind == BW_RULE_TK_COMMA) ? 0 : -1;
            }
        }
        if (i > 0 && p->tok.kind == BW_RULE_TK_END && (code == BW_RULE_BV_TERRAIN || code == BW_RULE_BV_WEATHER)) {
            break;
        }
        e = named >= 0 ? number_node(p, named) : rule_parse_expr(p);
        if (e < 0) {
            return -1;
        }
        if (!type_is_number(r->nodes[e].type)) {
            parse_error(p, p->err_line, "the action takes %u numbers", (unsigned int)values);
            return -1;
        }
        *nodes[i] = (u16)e;
        /* (a comma may part the values: `stat 0, 1, -1`, where `1 -1` would be 1 - 1) */
        if (p->tok.kind == BW_RULE_TK_COMMA && i + 1 < values &&
            rule_next_token(p) != 0) {
            return -1;
        }
    }
    if (code == BW_RULE_BV_FIELD_ADD) {
        u16 *points = (u16 *)malloc(BATTLE_POINTS_MAX * sizeof(u16));

        if (points == NULL) {
            parse_error(p, p->err_line, "no room for the events");
            return -1;
        }
        while (p->tok.kind == BW_RULE_TK_IDENT && a->npoints < BATTLE_POINTS_MAX) {
            int point = bw_bh_point_by_name(p->tok.text, strlen(p->tok.text));

            if (point <= 0) {
                free(points);
                parse_error(p, p->err_line, "'%s' is not a battle event (docs/battle-code.md)", p->tok.text);
                return -1;
            }
            points[a->npoints++] = (u16)point;
            if (rule_next_token(p) != 0) {
                free(points);
                return -1;
            }
        }
        if (a->npoints == 0) {
            free(points);
            parse_error(p, p->err_line, "'battle field_add' names the events it answers after its three values");
            return -1;
        }
        if ((a->points = (const u16 *)rule_keep_block(r, (char *)points)) == NULL) {
            parse_error(p, p->err_line, "no room for the events");
            return -1;
        }
    }
    if (p->tok.kind != BW_RULE_TK_END) {
        parse_error(p, p->err_line, "the action has more than it needs");
        return -1;
    }
    a->op = BW_RULE_ACT_BATTLE;
    a->verb = (u8)code;
    r->action_count++;
    return 0;
}

/*
 * One action of a rule: `refuse`, `set`, `add`, `sub`, `message`,
 * `send`, ... or `battle`.  The line's text starts after the keyword.
 */
int rule_parse_action(BwRuleParse *p, const char *keyword)
{
    BwRule *r = p->rule;
    BwRuleAction *a;
    BwRuleTarget t;
    int expr;

    if (r->action_count >= BW_RULE_ACTIONS_MAX) {
        parse_error(p, p->err_line, "the rule has too many actions");
        return -1;
    }
    a = &r->actions[r->action_count];
    memset(a, 0, sizeof(*a));
    a->expr = BW_RULE_NO_NODE;
    a->sub = BW_RULE_NO_NODE;

    if (strcmp(keyword, "refuse") == 0) {
        if (p->tok.kind == BW_RULE_TK_IDENT && strcmp(p->tok.text, "quiet") == 0) {
            if (strcmp(p->event->name, "item.use") != 0 && strcmp(p->event->name, "mon.cure") != 0
                && strcmp(p->event->name, "catch.attempt") != 0) {
                parse_error(p, p->err_line, "'refuse quiet' is for item.use, mon.cure and catch.attempt: the game says nothing of its "
                            "own at %s", p->event->name);
                return -1;
            }
            a->tkind = 1;
            if (rule_next_token(p) != 0) {
                return -1;
            }
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "'refuse' takes nothing, or 'quiet'");
            return -1;
        }
        if (p->event->refusable == 0) {
            parse_error(p, p->err_line,
                        "the event %s cannot be refused", p->event->name);
            return -1;
        }
        a->op = BW_RULE_ACT_REFUSE;
        r->action_count++;
        return 0;
    }

    if (strcmp(keyword, "set") == 0 || strcmp(keyword, "add") == 0 ||
        strcmp(keyword, "sub") == 0) {
        if (parse_target(p, &t) != 0) {
            return -1;
        }
        expr = rule_parse_expr(p);
        if (expr < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        if (!type_is_number(r->nodes[expr].type)) {
            parse_error(p, p->err_line, "the value must be a number");
            return -1;
        }
        a->op = strcmp(keyword, "set") == 0 ? BW_RULE_ACT_SET :
                (strcmp(keyword, "add") == 0 ? BW_RULE_ACT_ADD
                                             : BW_RULE_ACT_SUB);
        a->tkind = t.kind;
        a->field = t.field;
        a->state = t.state;
        a->sub = t.sub;
        a->cell = t.cell;
        a->expr = (u16)expr;
        r->action_count++;
        return 0;
    }

    /* ask <text> [<tag>]: a question with the game's yes/no menu; the
     * answer is the event confirm.done, with the tag (0 when none). */
    if (strcmp(keyword, "ask") == 0) {
        int tag = -1;

        expr = rule_parse_expr(p);
        if (expr < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            tag = rule_parse_expr(p);
            if (tag < 0) {
                return -1;
            }
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        if (r->nodes[expr].type != BW_RULE_T_TEXT &&
            r->nodes[expr].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "the question must be a text or a "
                        "number");
            return -1;
        }
        if (tag >= 0 && !type_is_number(r->nodes[tag].type)) {
            parse_error(p, p->err_line, "the question's tag must be a "
                        "number");
            return -1;
        }
        a->op = BW_RULE_ACT_ASK;
        a->expr = (u16)expr;
        a->sub = tag >= 0 ? (u16)tag : (u16)BW_RULE_NO_NODE;
        r->action_count++;
        return 0;
    }

    if (strcmp(keyword, "message") == 0 || strcmp(keyword, "send") == 0) {
        expr = rule_parse_expr(p);
        if (expr < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        if (r->nodes[expr].type != BW_RULE_T_TEXT &&
            r->nodes[expr].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "the value must be a text or a "
                        "number");
            return -1;
        }
        a->op = strcmp(keyword, "message") == 0 ? BW_RULE_ACT_MESSAGE
                                                 : BW_RULE_ACT_SEND;
        a->expr = (u16)expr;
        r->action_count++;
        return 0;
    }

    if (strcmp(keyword, "release") == 0) {
        expr = rule_parse_expr(p);
        if (expr < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        if (r->nodes[expr].type != BW_RULE_T_MON &&
            r->nodes[expr].type != BW_RULE_T_INT) {
            parse_error(p, p->err_line, "the value must be a Pokemon or a "
                        "party position");
            return -1;
        }
        a->op = BW_RULE_ACT_RELEASE;
        a->expr = (u16)expr;
        r->action_count++;
        return 0;
    }

    /* The two-value actions: give <item> <count>, box <mon> <box>,
     * withdraw <box> <slot>. */
    if (strcmp(keyword, "give") == 0 || strcmp(keyword, "box") == 0 ||
        strcmp(keyword, "withdraw") == 0) {
        int count;
        int first_mon = strcmp(keyword, "box") == 0;

        expr = rule_parse_expr(p);
        if (expr < 0) {
            return -1;
        }
        count = rule_parse_expr(p);
        if (count < 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        if ((first_mon ? (r->nodes[expr].type != BW_RULE_T_MON &&
                          r->nodes[expr].type != BW_RULE_T_INT)
                       : !type_is_number(r->nodes[expr].type)) ||
            !type_is_number(r->nodes[count].type)) {
            parse_error(p, p->err_line, first_mon
                        ? "'box' takes a Pokemon or a party position, then a "
                          "box number"
                        : "the action's two values must be numbers");
            return -1;
        }
        a->op = strcmp(keyword, "give") == 0 ? BW_RULE_ACT_GIVE :
                (first_mon ? BW_RULE_ACT_BOX : BW_RULE_ACT_WITHDRAW);
        a->expr = (u16)expr;
        a->sub = (u16)count;    /* the count rides in the subscript slot */
        r->action_count++;
        return 0;
    }

    /* gift "<card file>": the file is read and checked now, so a rule
     * with a missing or wrong file is refused when it loads. */
    if (strcmp(keyword, "gift") == 0) {
        char path[1024];
        char *bytes;
        u32 len = 0;
        int n;

        if (p->tok.kind != BW_RULE_TK_STRING || p->tok.text[0] == '\0') {
            parse_error(p, p->err_line, "'gift' takes the card file's name "
                        "in quotes");
            return -1;
        }
        if (strstr(p->tok.text, "..") != NULL || p->tok.text[0] == '/' ||
            p->tok.text[0] == '\\' || strchr(p->tok.text, ':') != NULL) {
            parse_error(p, p->err_line, "the card file %s is not inside "
                        "the mod's folder", p->tok.text);
            return -1;
        }
        n = snprintf(path, sizeof path, "%s%s%s",
                     r->base != NULL ? r->base : "",
                     r->base != NULL && r->base[0] != '\0' ? "/" : "",
                     p->tok.text);
        if (n < 0 || (size_t)n >= sizeof path) {
            parse_error(p, p->err_line, "the card file's path is too long");
            return -1;
        }
        bytes = rule_read_file(path, &len);
        if (bytes == NULL) {
            parse_error(p, p->err_line, "the card file %s could not be "
                        "read", p->tok.text);
            return -1;
        }
        if (!bw_mod_v7_mystery_card_ok(bytes, len)) {
            free(bytes);
            parse_error(p, p->err_line, "%s is not a Wonder Card (a .pgf "
                        "file of %u bytes)", p->tok.text,
                        (unsigned int)BW_MYSTERY_CARD_SIZE);
            return -1;
        }
        a->card = (const u8 *)rule_keep_block(r, bytes);
        if (a->card == NULL) {
            parse_error(p, p->err_line, "no room for the card");
            return -1;
        }
        if (rule_next_token(p) != 0) {
            return -1;
        }
        if (p->tok.kind != BW_RULE_TK_END) {
            parse_error(p, p->err_line, "the action has more than it needs");
            return -1;
        }
        a->op = BW_RULE_ACT_GIFT;
        r->action_count++;
        return 0;
    }

    if (strcmp(keyword, "battle") == 0) {
        return parse_battle(p, a);
    }

    parse_error(p, p->err_line, "'%s' is not an action of the language",
                keyword);
    return -1;
}
