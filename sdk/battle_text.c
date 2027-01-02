/*
 * sdk/battle_text.c -- a mod's lines for the battle's message window
 * (battle_text.h).
 */
#include <stddef.h>

#include "battle_text.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "game_numbers.h"
#include "mod_strings.h"
#include "vfs.h"
#include "vfs_msg.h"

extern int bw_mod_table_path(char *out, size_t cap, const char *root, const char *name);

#define KEY_MAX   48
#define UNITS_MAX 400

typedef struct Text {
    char key[KEY_MAX];
    int  root, line;
    int  own;                           /* the text is the one of the game's language */
    u16 *units;
    u32  n;
} Text;

static Text *g_text;
static u32 g_n, g_cap;

void bw_btx_clear(void)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        free(g_text[i].units);
    }
    free(g_text);
    g_text = NULL;
    g_n = g_cap = 0;
}

static int no(char *why, int size, const char *text)
{
    snprintf(why, (size_t)size, "%s", text);
    return -1;
}

static int key_letter(char c)
{
    return isalnum((unsigned char)c) || c == '_';
}

static Text *find(int root, const char *key, size_t n)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        if (g_text[i].root == root && strlen(g_text[i].key) == n && memcmp(g_text[i].key, key, n) == 0) {
            return &g_text[i];
        }
    }
    return NULL;
}

/* The text in the game's letters: `\n` a new line, {mon} the Pokemon and {move} the move it is about, {{ one brace. */
static int units_of(const char *s, u16 *out, u32 *count, char *why, int why_size)
{
    u32 n = 0;

    while (*s != '\0' && *s != '\r' && *s != '\n') {
        const unsigned char *p = (const unsigned char *)s;
        u32 c;

        if (n + 5u > UNITS_MAX) {
            return no(why, why_size, "the text is too long");
        }
        if (s[0] == '\\' && s[1] == 'n') {
            out[n++] = 0xFFFE;
            s += 2;
            continue;
        }
        if (s[0] == '{' && s[1] != '{') {
            const int mon = strncmp(s, "{mon}", 5) == 0;

            if (!mon && strncmp(s, "{move}", 6) != 0) {
                return no(why, why_size, "{mon} and {move} are the names a battle text takes ({{ writes one brace)");
            }
            out[n++] = 0xF000;          /* (a tag with one argument: a Pokemon or a move, the message's value 0 or 1) */
            out[n++] = mon ? 0x0102 : 0x0107;
            out[n++] = 1;
            out[n++] = mon ? 0 : 1;
            s += mon ? 5 : 6;
            continue;
        }
        if (p[0] < 0x80u) {
            c = p[0];
            s += s[0] == '{' ? 2 : 1;
        } else if ((p[0] & 0xE0u) == 0xC0u && (p[1] & 0xC0u) == 0x80u) {
            c = (p[0] & 0x1Fu) << 6 | (p[1] & 0x3Fu);
            s += 2;
        } else if ((p[0] & 0xF0u) == 0xE0u && (p[1] & 0xC0u) == 0x80u && (p[2] & 0xC0u) == 0x80u) {
            c = (p[0] & 0x0Fu) << 12 | (p[1] & 0x3Fu) << 6 | (p[2] & 0x3Fu);
            s += 3;
        } else {
            return no(why, why_size, "a letter the game has not (or the file is not UTF-8)");
        }
        out[n++] = (u16)c;
    }
    while (n > 0 && out[n - 1] == ' ') {
        n--;
    }
    *count = n;
    return 0;
}

/* `glow = The field glows!`, `glow.de = Das Feld glüht!` */
int bw_btx_parse_line(const char *text, int root, const char *lang, char *why, int why_size)
{
    u16 units[UNITS_MAX];
    const char *key, *s = text;
    size_t len;
    Text *t;
    u32 n = 0;
    int own = 0;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (*s == '\0' || *s == '#') {
        return 0;
    }
    for (key = s; key_letter(*s); s++) {
    }
    len = (size_t)(s - key);
    if (len == 0 || len >= KEY_MAX || isdigit((unsigned char)*key)) {
        return no(why, why_size, "a text's name is a word of letters, digits and _ and begins with a letter");
    }
    if (*s == '.') {
        static const char *const k_lang[] = { "en", "fr", "de", "it", "es" };
        unsigned i;

        for (i = 0; i < 5u && (strncmp(s + 1, k_lang[i], 2) != 0 || key_letter(s[3])); i++) {
        }
        if (i == 5u) {
            return no(why, why_size, "the language after the name is .en, .fr, .de, .it or .es");
        }
        own = strcmp(k_lang[i], lang) == 0 ? 1 : -1;
        s += 3;
    }
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (*s != '=') {
        return no(why, why_size, "no = after the name");
    }
    for (s++; *s == ' ' || *s == '\t'; s++) {
    }
    if (units_of(s, units, &n, why, why_size) != 0) {
        return -1;
    }
    t = find(root, key, len);
    if (t == NULL) {
        if (g_n == BW_BATTLE_TEXT_MAX) {
            return no(why, why_size, "1024 battle texts are the most");
        }
        if (g_n == g_cap) {
            const u32 cap = g_cap == 0 ? 32 : g_cap * 2;
            Text *more = (Text *)realloc(g_text, cap * sizeof *more);

            if (more == NULL) {
                return no(why, why_size, "no memory");
            }
            g_text = more;
            g_cap = cap;
        }
        t = &g_text[g_n++];
        memset(t, 0, sizeof *t);
        memcpy(t->key, key, len);
        t->root = root;
        t->line = -1;
    }
    /* (the plain line, or the one of the game's language, which wins; another language's makes the name known only) */
    if (own < 0 || (own == 0 && t->own)) {
        return 1;
    }
    free(t->units);
    t->units = (u16 *)malloc((n + 1u) * sizeof *units);
    if (t->units == NULL) {
        t->n = 0;
        return no(why, why_size, "no memory");
    }
    memcpy(t->units, units, n * sizeof *units);
    t->n = n;
    t->own = own;
    return 1;
}

static int by_name(const void *a, const void *b)
{
    const Text *x = (const Text *)a, *y = (const Text *)b;
    const int c = strcmp(x->key, y->key);

    return c != 0 ? c : x->root - y->root;
}

void bw_btx_number(void)
{
    u32 i;

    if (g_n > 1u) {
        qsort(g_text, g_n, sizeof *g_text, by_name);
    }
    for (i = 0; i < g_n; i++) {
        g_text[i].line = BW_BATTLE_TEXT_FIRST + (int)i;
    }
}

void bw_btx_load(void)
{
    u32 m;

    bw_btx_clear();
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[2048], why[160];
        FILE *f;
        int n = 0;

        if (root == NULL || bw_mod_table_path(path, sizeof path, root, "battle_text.txt") != 0
            || (f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            const char *s = line;

            if (n++ == 0 && strncmp(s, "\xEF\xBB\xBF", 3) == 0) {
                s += 3;
            }
            if (bw_btx_parse_line(s, (int)m, bw_mod_lang_code(), why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
    bw_btx_number();
}

void bw_btx_apply(void)
{
    BwMsgLine *l;
    u32 i;

    if (g_n == 0) {
        return;
    }
    l = (BwMsgLine *)calloc(g_n, sizeof *l);
    for (i = 0; l != NULL && i < g_n; i++) {
        l[i].index = (u32)g_text[i].line;
        l[i].units = g_text[i].units;
        l[i].len = g_text[i].n;
    }
    if (l == NULL || bw_vfs_lines_set("", "a/0/0/2", GAME_TEXT_BATTLE_LINES, l, g_n) != 0) {
        fprintf(stderr, "eidos: battle_text.txt: the lines could not be added\n");
    }
    free(l);
}

int bw_btx_line(int root, const char *key, size_t n)
{
    const Text *t = find(root, key, n);

    return t != NULL ? t->line : -1;
}

int bw_btx_value(const char *s, size_t n, int root, int *out)
{
    char word[16], *end;
    long v;

    if (n > 1u && s[0] == '@') {
        *out = bw_btx_line(root, s + 1, n - 1u);
        return *out >= 0 ? 0 : -1;
    }
    if (n == 0 || n >= sizeof word) {
        return -1;
    }
    memcpy(word, s, n);
    word[n] = '\0';
    v = strtol(word, &end, 10);
    *out = (int)v;
    return *end == '\0' && v >= -2 && v <= 0x7FFF ? 0 : -1;
}
