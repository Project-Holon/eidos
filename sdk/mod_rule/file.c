/*
 * sdk/mod_rule/file.c -- a rule file's lines, sections and options.
 */

#include "rule.h"

/* ------------------------------------------------------------------ */
/* The file                                                           */
/* ------------------------------------------------------------------ */

/* Read a file into memory.  The caller frees it. */
char *rule_read_file(const char *path, u32 *out_len)
{
    FILE *f;
    long len;
    char *buf;
    size_t got;

    *out_len = 0;
    f = fopen(path, "rb");
    if (f == NULL) {
        return NULL;
    }
    if (fseek(f, 0, SEEK_END) != 0) {
        fclose(f);
        return NULL;
    }
    len = ftell(f);
    if (len < 0 || (u32)len > BW_RULE_FILE_MAX) {
        fclose(f);
        return NULL;
    }
    if (fseek(f, 0, SEEK_SET) != 0) {
        fclose(f);
        return NULL;
    }
    buf = (char *)malloc((size_t)len + 1u);
    if (buf == NULL) {
        fclose(f);
        return NULL;
    }
    got = fread(buf, 1u, (size_t)len, f);
    fclose(f);
    buf[got] = '\0';
    *out_len = (u32)got;
    return buf;
}

/* The next line of the text: its start, its end and its number. */
typedef struct BwRuleLines {
    const char *p;
    const char *end;
    int         line;
} BwRuleLines;

/* The start of the next line, or NULL at the end of the text. */
static const char *line_next(BwRuleLines *l, const char **out_end)
{
    const char *start;
    const char *q;

    if (l->p >= l->end) {
        return NULL;
    }
    start = l->p;
    q = start;
    while (q < l->end && *q != '\n') {
        q++;
    }
    *out_end = q;
    l->p = (q < l->end) ? q + 1 : l->end;
    l->line++;
    return start;
}

/*
 * The text of a line without its comment and without its spaces.  Returns
 * 0, or -1 when the line does not fit the buffer.
 */
static int line_trim(const char *start, const char *end, char *out,
                     size_t out_size)
{
    size_t n = 0;
    const char *q = start;

    while (q < end && *q != '#') {
        q++;
    }
    end = q;
    while (start < end && (*start == ' ' || *start == '\t')) {
        start++;
    }
    while (end > start && (end[-1] == ' ' || end[-1] == '\t' ||
                           end[-1] == '\r')) {
        end--;
    }
    if ((size_t)(end - start) + 1u > out_size) {
        return -1;
    }
    while (start < end) {
        out[n++] = *start++;
    }
    out[n] = '\0';
    return 0;
}

/* The word at the start of the line, and the rest of it. */
static int line_word(const char *line, char *word, size_t word_size,
                     const char **rest)
{
    size_t n = 0;

    while (*line == ' ' || *line == '\t') {
        line++;
    }
    if (*line == '\0') {
        return 0;
    }
    while (line[n] != '\0' && line[n] != ' ' && line[n] != '\t') {
        n++;
    }
    if (n + 1u > word_size) {
        return -1;
    }
    memcpy(word, line, n);
    word[n] = '\0';
    *rest = line + n;
    return 1;
}

/*
 * The dotted name at the start of the text.  The text is left after the
 * name, so the caller can read what follows.
 */
static int dotted_name(const char *text, char *out, size_t out_size,
                       const char **rest)
{
    size_t n = 0;

    while (*text == ' ' || *text == '\t') {
        text++;
    }
    while (*text != '\0' && *text != ' ' && *text != '\t') {
        if (n + 1u >= out_size) {
            return -1;
        }
        out[n++] = *text++;
    }
    out[n] = '\0';
    *rest = text;
    return n > 0 ? 0 : -1;
}

/*
 * Parse a rule file.  The rule is filled in: its name, its event, its
 * guards and its actions.  Returns 0, or -1 with the reason in the
 * parser's error.
 */
int rule_parse_file(BwRule *rule, const char *text, u32 len,
                           const BwRuleEvent *event, int *out_line,
                           char *out_err, size_t out_err_size)
{
    BwRuleParse p;
    BwRuleLines lines;
    const char *line;
    const char *end;
    char buf[BW_RULE_LINE_MAX];
    char word[64];
    char name[64];
    const char *rest;
    int have_language = 0;
    int have_rule = 0;
    int rc;

    memset(&p, 0, sizeof p);
    p.rule = rule;
    p.event = event;
    p.err[0] = '\0';
    p.err_line = 0;
    *out_line = 0;

    lines.p = text;
    lines.end = text + len;
    lines.line = 0;

    while ((line = line_next(&lines, &end)) != NULL) {
        if (line_trim(line, end, buf, sizeof buf) != 0) {
            snprintf(p.err, sizeof p.err, "the line is too long");
            p.err_line = lines.line;
            goto fail;
        }
        if (buf[0] == '\0') {
            continue;
        }
        rc = line_word(buf, word, sizeof word, &rest);
        if (rc < 0) {
            snprintf(p.err, sizeof p.err, "the line is too long");
            p.err_line = lines.line;
            goto fail;
        }
        if (rc == 0) {
            continue;
        }

        if (!have_language) {
            long version;

            if (strcmp(word, "language") != 0) {
                snprintf(p.err, sizeof p.err,
                         "the file must start with 'language %u'",
                         (unsigned int)BW_RULE_LANGUAGE_VERSION);
                p.err_line = lines.line;
                goto fail;
            }
            if (sscanf(rest, "%ld", &version) != 1) {
                snprintf(p.err, sizeof p.err,
                         "the language version is not a number");
                p.err_line = lines.line;
                goto fail;
            }
            if (version != (long)BW_RULE_LANGUAGE_VERSION) {
                snprintf(p.err, sizeof p.err,
                         "the rule is written for the language version %ld, "
                         "and the port reads version %u", version,
                         (unsigned int)BW_RULE_LANGUAGE_VERSION);
                p.err_line = lines.line;
                goto fail;
            }
            have_language = 1;
            continue;
        }

        if (!have_rule) {
            char ename[64];
            const char *after;

            if (strcmp(word, "rule") != 0) {
                snprintf(p.err, sizeof p.err,
                         "the file must name its rule with 'rule <name> on "
                         "<event>'");
                p.err_line = lines.line;
                goto fail;
            }
            if (dotted_name(rest, name, sizeof name, &after) != 0) {
                snprintf(p.err, sizeof p.err, "the rule has no name");
                p.err_line = lines.line;
                goto fail;
            }
            rest = after;
            while (*rest == ' ' || *rest == '\t') {
                rest++;
            }
            if (strncmp(rest, "on", 2) != 0 ||
                (rest[2] != '\0' && rest[2] != ' ' && rest[2] != '\t')) {
                snprintf(p.err, sizeof p.err,
                         "the rule must name its event: 'rule <name> on "
                         "<event>'");
                p.err_line = lines.line;
                goto fail;
            }
            rest += 2;
            if (dotted_name(rest, ename, sizeof ename, &after) != 0) {
                snprintf(p.err, sizeof p.err, "the rule has no event");
                p.err_line = lines.line;
                goto fail;
            }
            if (rule_event_by_name(ename) == NULL) {
                snprintf(p.err, sizeof p.err,
                         "'%s' is not one of the port's events", ename);
                p.err_line = lines.line;
                goto fail;
            }
            if (strcmp(ename, event->name) != 0) {
                snprintf(p.err, sizeof p.err,
                         "the rule is written for the event %s, and the "
                         "manifest names %s", ename, event->name);
                p.err_line = lines.line;
                goto fail;
            }
            rule_copy_str(rule->name, sizeof rule->name, name);
            have_rule = 1;
            continue;
        }

        if (strcmp(word, "when") == 0) {
            int node;

            if (rule->guard_count >= BW_RULE_GUARDS_MAX) {
                snprintf(p.err, sizeof p.err, "the rule has too many guards");
                p.err_line = lines.line;
                goto fail;
            }
            p.err_line = lines.line;
            p.scan.p = rest;
            p.scan.end = rest + strlen(rest);
            p.depth = 0;
            if (rule_next_token(&p) != 0) {
                goto fail;
            }
            node = rule_parse_expr(&p);
            if (node < 0) {
                goto fail;
            }
            if (p.tok.kind != BW_RULE_TK_END) {
                snprintf(p.err, sizeof p.err,
                         "the guard has more than it needs");
                p.err_line = lines.line;
                goto fail;
            }
            if (!type_is_number(rule->nodes[node].type)) {
                snprintf(p.err, sizeof p.err,
                         "a guard must be true or false");
                p.err_line = lines.line;
                goto fail;
            }
            rule->guards[rule->guard_count++] = (u16)node;
            continue;
        }

        if (strcmp(word, "do") == 0) {
            char action[32];
            const char *rest2;

            p.err_line = lines.line;
            if (line_word(rest, action, sizeof action, &rest2) <= 0) {
                snprintf(p.err, sizeof p.err, "the action is missing");
                p.err_line = lines.line;
                goto fail;
            }
            p.scan.p = rest2;
            p.scan.end = rest2 + strlen(rest2);
            p.depth = 0;
            if (rule_next_token(&p) != 0) {
                goto fail;
            }
            if (rule_parse_action(&p, action) != 0) {
                goto fail;
            }
            continue;
        }

        snprintf(p.err, sizeof p.err,
                 "'%s' is not a line of a rule", word);
        p.err_line = lines.line;
        goto fail;
    }

    if (!have_language) {
        snprintf(p.err, sizeof p.err, "the file is empty");
        goto fail;
    }
    if (!have_rule) {
        snprintf(p.err, sizeof p.err, "the file names no rule");
        goto fail;
    }
    if (rule->action_count == 0) {
        snprintf(p.err, sizeof p.err, "the rule has no action");
        goto fail;
    }
    return 0;

fail:
    *out_line = p.err_line;
    rule_copy_str(out_err, out_err_size, p.err);
    return -1;
}
