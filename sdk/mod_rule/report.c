/*
 * sdk/mod_rule/report.c -- what a faulty rule says, and the words a rule keeps.
 */

#include "rule.h"

/* ------------------------------------------------------------------ */
/* The reports                                                         */
/* ------------------------------------------------------------------ */

/*
 * The shape the port uses for every manifest problem: one line on the
 * error stream, naming the mod, the rule and the line.
 */
void rule_report(const char *label, const char *name, int line,
                         const char *fmt, ...)
{
    va_list ap;

    fputs("eidos: ", stderr);
    if (label != NULL && *label != '\0') {
        fprintf(stderr, "mod %s: ", label);
    }
    if (name != NULL && *name != '\0') {
        fprintf(stderr, "rule %s: ", name);
    }
    if (line > 0) {
        fprintf(stderr, "line %d: ", line);
    }
    va_start(ap, fmt);
    vfprintf(stderr, fmt, ap);
    va_end(ap);
    fputc('\n', stderr);
}

/* Copy a string into a fixed buffer, cutting it at the buffer's end. */
void rule_copy_str(char *dst, size_t size, const char *src)
{
    size_t n;

    if (size == 0) {
        return;
    }
    if (src == NULL) {
        dst[0] = '\0';
        return;
    }
    n = strlen(src);
    if (n >= size) {
        n = size - 1;
    }
    memcpy(dst, src, n);
    dst[n] = '\0';
}

/*
 * A copy of a string the rule keeps: a cell's name or a text literal.
 * The parser's own buffers are gone when the rule runs, so the strings
 * the compiled form points at are copied into the rule.
 */
const char *rule_string(BwRule *r, const char *text)
{
    char *copy;
    char **grown;
    u32 cap;

    if (text == NULL) {
        return NULL;
    }
    copy = (char *)malloc(strlen(text) + 1u);
    if (copy == NULL) {
        return NULL;
    }
    memcpy(copy, text, strlen(text) + 1u);
    if (r->string_count >= r->string_cap) {
        cap = r->string_cap == 0 ? 8u : r->string_cap * 2u;
        grown = (char **)realloc(r->strings, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            free(copy);
            return NULL;
        }
        r->strings = grown;
        r->string_cap = cap;
    }
    r->strings[r->string_count++] = copy;
    return copy;
}

/* A block from malloc the rule keeps from now on (a `gift` action's card):
 * it is freed with the rule's strings.  NULL, and the block freed, when
 * there is no room. */
char *rule_keep_block(BwRule *r, char *block)
{
    char **grown;
    u32 cap;

    if (block == NULL) {
        return NULL;
    }
    if (r->string_count >= r->string_cap) {
        cap = r->string_cap == 0 ? 8u : r->string_cap * 2u;
        grown = (char **)realloc(r->strings, (size_t)cap * sizeof(*grown));
        if (grown == NULL) {
            free(block);
            return NULL;
        }
        r->strings = grown;
        r->string_cap = cap;
    }
    r->strings[r->string_count++] = block;
    return block;
}
