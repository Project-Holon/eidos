/*
 * sdk/mod_rule/scan.c -- a rule file's words.
 */

#include "rule.h"

static int is_space(int c)
{
    return c == ' ' || c == '\t' || c == '\r';
}

static int is_digit(int c)
{
    return c >= '0' && c <= '9';
}

static int is_ident_start(int c)
{
    return (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || c == '_';
}

static int is_ident_char(int c)
{
    return is_ident_start(c) || is_digit(c);
}

/*
 * The next token of the line.  Returns 0, or -1 with the reason in
 * `err` (the caller adds the line number).
 */
int rule_scan_next(BwRuleScan *s, BwRuleToken *t, char *err, size_t err_size)
{
    int c;

    t->kind = BW_RULE_TK_END;
    t->ival = 0;
    t->text[0] = '\0';

    while (s->p < s->end && is_space((unsigned char)*s->p)) {
        s->p++;
    }
    if (s->p >= s->end) {
        return 0;
    }
    c = (unsigned char)*s->p;

    if (is_ident_start(c)) {
        size_t n = 0;

        while (s->p < s->end && is_ident_char((unsigned char)*s->p)) {
            if (n + 1u >= sizeof t->text) {
                snprintf(err, err_size, "the name is too long");
                return -1;
            }
            t->text[n++] = *s->p++;
        }
        t->text[n] = '\0';
        t->kind = BW_RULE_TK_IDENT;
        return 0;
    }

    if (is_digit(c)) {
        unsigned long v = 0;

        while (s->p < s->end && is_digit((unsigned char)*s->p)) {
            v = v * 10ul + (unsigned long)(*s->p - '0');
            if (v > 2147483647ul) {
                snprintf(err, err_size, "the number is out of range");
                return -1;
            }
            s->p++;
        }
        t->ival = (s32)v;
        t->kind = BW_RULE_TK_NUMBER;
        return 0;
    }

    if (c == '"') {
        size_t n = 0;

        s->p++;
        while (s->p < s->end && *s->p != '"') {
            char ch = *s->p++;

            if (ch == '\\' && s->p < s->end) {
                char esc = *s->p++;

                switch (esc) {
                case 'n': ch = '\n'; break;
                case 't': ch = '\t'; break;
                case '"': ch = '"'; break;
                case '\\': ch = '\\'; break;
                default: ch = esc; break;
                }
            }
            if (n + 1u >= sizeof t->text) {
                snprintf(err, err_size, "the text is too long");
                return -1;
            }
            t->text[n++] = ch;
        }
        if (s->p >= s->end) {
            snprintf(err, err_size, "the text is not closed");
            return -1;
        }
        s->p++;    /* the closing quote */
        t->text[n] = '\0';
        t->kind = BW_RULE_TK_STRING;
        return 0;
    }

    if (c == '@') {
        /* `@<key>`: a key of the mod's strings files (docs/mod-strings.md),
         * letters, digits, '.', '_' and '-' */
        size_t n = 0;

        s->p++;
        while (s->p < s->end &&
               (is_ident_char((unsigned char)*s->p) || *s->p == '.' || *s->p == '-')) {
            if (n + 1u >= BW_MOD_STRINGS_KEY_MAX) {
                snprintf(err, err_size, "the key after '@' is longer than %d",
                         BW_MOD_STRINGS_KEY_MAX - 1);
                return -1;
            }
            t->text[n++] = *s->p++;
        }
        t->text[n] = '\0';
        if (n == 0) {
            snprintf(err, err_size, "'@' needs a key of the mod's strings files");
            return -1;
        }
        t->kind = BW_RULE_TK_AT;
        return 0;
    }

    switch (c) {
    case '(': s->p++; t->kind = BW_RULE_TK_LPAREN; return 0;
    case ')': s->p++; t->kind = BW_RULE_TK_RPAREN; return 0;
    case '[': s->p++; t->kind = BW_RULE_TK_LBRACKET; return 0;
    case ']': s->p++; t->kind = BW_RULE_TK_RBRACKET; return 0;
    case '.': s->p++; t->kind = BW_RULE_TK_DOT; return 0;
    case ',': s->p++; t->kind = BW_RULE_TK_COMMA; return 0;
    default:
        break;
    }

    /* The operators. */
    {
        char op[3];
        size_t n = 0;

        while (s->p < s->end && n + 1u < sizeof op) {
            char ch = *s->p;

            if (ch == '+' || ch == '-' || ch == '*' || ch == '/' || ch == '%' ||
                ch == '<' || ch == '>' || ch == '=' || ch == '!' || ch == '&' ||
                ch == '|') {
                op[n++] = ch;
                s->p++;
                continue;
            }
            break;
        }
        op[n] = '\0';
        if (n == 0) {
            snprintf(err, err_size, "the character '%c' is not in the language",
                     c);
            return -1;
        }
        if (n == 2) {
            if (strcmp(op, "==") == 0 || strcmp(op, "!=") == 0 ||
                strcmp(op, "<=") == 0 || strcmp(op, ">=") == 0 ||
                strcmp(op, "&&") == 0 || strcmp(op, "||") == 0) {
                t->kind = BW_RULE_TK_OP;
                memcpy(t->text, op, n + 1u);
                return 0;
            }
            /* Not a pair the language has: the first character is an
             * operator on its own and the second starts the next token, so
             * `x*-1` and `a<-1` read as they look. */
            s->p--;
            n = 1u;
            op[1] = '\0';
        }
        if (strcmp(op, "=") == 0) {
            snprintf(err, err_size,
                     "'=' is not an operator; the language has '=='");
            return -1;
        }
        if (strcmp(op, "&") == 0 || strcmp(op, "|") == 0) {
            snprintf(err, err_size,
                     "'%s' is not an operator; the language has '%s%s'",
                     op, op, op);
            return -1;
        }
        t->kind = BW_RULE_TK_OP;
        memcpy(t->text, op, n + 1u);
        return 0;
    }
}
