/*
 * sdk/terrain_table.c -- the lines of terrains.txt (terrain_table.h).
 */
#include <stddef.h>

#include "terrain_table.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_handlers.h"
#include "battle_text.h"
#include "vfs.h"

extern int bw_mod_table_path(char *out, size_t cap, const char *root, const char *name);

#define MOST (BW_TT_LAST + 1)

static const char *const k_own[] = { "none", "misty", "grassy", "electric", "psychic" };
static BwTerrain *g_terrain;            /* MOST of them, by their numbers */
static int g_n = BW_TT_FIRST;           /* the next free place */

void bw_tt_clear(void)
{
    free(g_terrain);
    g_terrain = NULL;
    g_n = BW_TT_FIRST;
}

const BwTerrain *bw_tt_get(int kind)
{
    return kind >= BW_TT_FIRST && kind < g_n && g_terrain[kind].used ? &g_terrain[kind] : NULL;
}

int bw_tt_named(const char *s, size_t n)
{
    int i;

    for (i = 0; i < BW_TT_FIRST; i++) {
        if (strlen(k_own[i]) == n && memcmp(k_own[i], s, n) == 0) {
            return i;
        }
    }
    for (; i < g_n; i++) {
        if (strlen(g_terrain[i].name) == n && memcmp(g_terrain[i].name, s, n) == 0) {
            return i;
        }
    }
    return -1;
}

static int no(char *why, int size, const char *word, const char *text)
{
    snprintf(why, (size_t)size, "%s%s%s", word, word[0] != '\0' ? ": " : "", text);
    return -1;
}

/* A whole number of `n` letters in lo to hi: 0, or -1. */
static int whole(const char *s, size_t n, int lo, int hi, int *out)
{
    char word[16], *end;
    long v;

    if (n == 0 || n >= sizeof word) {
        return -1;
    }
    memcpy(word, s, n);
    word[n] = '\0';
    v = strtol(word, &end, 10);
    *out = (int)v;
    return *end == '\0' && v >= lo && v <= hi ? 0 : -1;
}

/* `16` or `1/16`: the share of the HP. */
static int share(const char *s, u8 *out)
{
    int v;

    s += strncmp(s, "1/", 2) == 0 ? 2 : 0;
    if (whole(s, strlen(s), 1, 255, &v) != 0) {
        return -1;
    }
    *out = (u8)v;
    return 0;
}

/* A word of a list and its value after a colon: `fire:1.3,grass:0.5`. */
static int types_of(const char *s, BwTerrain *t, int what)
{
    while (*s != '\0') {
        const size_t n = strcspn(s, ","), k = what == 2 ? n : strcspn(s, ":,");
        int type, ratio = 0;

        if (bw_bh_key_word(BW_BH_KEY_TYPE, s, k, &type) != 0
            || (what != 2 && (k >= n || bw_bh_key_word(BW_BH_KEY_RATIO, s + k + 1, n - k - 1, &ratio) != 0))) {
            return -1;
        }
        if ((what == 0 ? t->n_power : what == 1 ? t->n_taken : t->n_spare) == BW_TT_TYPES) {
            return -1;
        }
        if (what == 2) {
            t->spare[t->n_spare++] = (u8)type;
        } else if (what == 0) {
            t->power[t->n_power].type = (u8)type;
            t->power[t->n_power++].ratio = (u16)ratio;
        } else {
            t->taken[t->n_taken].type = (u8)type;
            t->taken[t->n_taken++].ratio = (u16)ratio;
        }
        s += n;
        s += *s == ',';
    }
    return 0;
}

static int blocks_of(const char *s, u32 *out)
{
    while (*s != '\0') {
        const size_t n = strcspn(s, ",");
        int v;

        if (n == 6u && memcmp(s, "status", 6) == 0) {
            *out |= 0x3Eu;              /* (paralysis, sleep, freeze, burn, poison) */
        } else if (n == 6u && memcmp(s, "drowsy", 6) == 0) {
            *out |= 1u << 14;
        } else if (n == 8u && memcmp(s, "priority", 8) == 0) {
            *out |= BW_TT_PRIORITY;
        } else if (bw_bh_key_word(BW_BH_KEY_STATUS, s, n, &v) == 0) {
            *out |= 1u << v;
        } else {
            return -1;
        }
        s += n;
        s += *s == ',';
    }
    return 0;
}

static int line_of(const char *s, int root, s16 *out)
{
    int v;

    if (bw_btx_value(s, strlen(s), root, &v) != 0) {
        return -1;
    }
    *out = (s16)(v < 0 ? -1 : v);
    return 0;
}

/* One `key=value`: 0, or -1 with the reason. */
static int key_of(BwTerrain *t, const char *word, char *why, int why_size)
{
    const char *const v = strchr(word, '=') != NULL ? strchr(word, '=') + 1 : "";
    const size_t k = strcspn(word, "=");
    int a;

#define IS(name) (k == sizeof(name) - 1 && memcmp(word, name, k) == 0)
    if (IS("turns")) {
        if (whole(v, strlen(v), 0, 63, &a) != 0) {
            return no(why, why_size, word, "0 to 63 turns, 0 for no end");
        }
        t->turns = (u8)a;
    } else if (IS("start") || IS("end") || IS("blocked") || IS("hurts")) {
        if (line_of(v, t->root, IS("start") ? &t->start : IS("end") ? &t->end : IS("hurts") ? &t->hurts : &t->blocked) != 0) {
            return no(why, why_size, word, "a line is @ and a name of the mod's battle_text.txt, or a number");
        }
    } else if (IS("background")) {
        if (bw_bh_key_word(BW_BH_KEY_BACKGROUND, v, strlen(v), &t->background) != 0) {
            return no(why, why_size, word, "the first of a picture's three files in a/0/9/5");
        }
    } else if (IS("scroll")) {
        const size_t n = strcspn(v, ",");
        int b = 0;

        if (whole(v, n, -120, 120, &a) != 0 || (v[n] == ',' && whole(v + n + 1, strlen(v + n + 1), -120, 120, &b) != 0)) {
            return no(why, why_size, word, "pixels a second to the left and up, -120 to 120");
        }
        t->scroll[0] = (s8)a;
        t->scroll[1] = (s8)b;
    } else if (IS("affects")) {
        if (strcmp(v, "all") != 0 && strcmp(v, "grounded") != 0) {
            return no(why, why_size, word, "grounded or all");
        }
        t->all = v[0] == 'a';
    } else if (IS("power") || IS("taken")) {
        if (types_of(v, t, IS("taken")) != 0) {
            return no(why, why_size, word, "up to 8 types and their factor of 0.1 to 4, like fire:1.3,grass:0.5");
        }
    } else if (IS("spare")) {
        if (types_of(v, t, 2) != 0) {
            return no(why, why_size, word, "up to 8 types");
        }
    } else if (IS("heal") || IS("hurt")) {
        if (share(v, IS("heal") ? &t->heal : &t->hurt) != 0) {
            return no(why, why_size, word, "a share of the HP, 16 for 1/16");
        }
    } else if (IS("block")) {
        if (blocks_of(v, &t->block) != 0) {
            return no(why, why_size, word, "sleep, freeze, burn, paralysis, poison, status (those five), confusion, "
                      "infatuation, drowsy, priority");
        }
    } else {
        return no(why, why_size, word, "turns, start, end, blocked, hurts, background, scroll, affects, power, taken, heal, "
                  "hurt, spare, block or code");
    }
#undef IS
    return 0;
}

int bw_tt_parse_line(const char *text, int root, char *why, int why_size)
{
    BwTerrain t;
    char word[256];
    const char *s = text, *name;
    size_t len;
    int n, code = 0, at;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    if (*s == '\0' || *s == '#') {
        return 0;
    }
    for (name = s; isalnum((unsigned char)*s) || *s == '_'; s++) {
    }
    len = (size_t)(s - name);
    while (*s == ' ' || *s == '\t') {
        s++;
    }
    if (len == 0 || len >= BW_TT_NAME_MAX || isdigit((unsigned char)*name) || *s != '=') {
        return no(why, why_size, "", "a terrain's name (letters, digits and _, a letter first), then =");
    }
    at = bw_tt_named(name, len);
    if (at >= 0 && at < BW_TT_FIRST) {
        return no(why, why_size, "", "eidos's own terrain has this name");
    }
    s++;
    memset(&t, 0, sizeof t);
    memcpy(t.name, name, len);
    t.used = 1;
    t.turns = 5;
    t.start = t.end = t.blocked = t.hurts = -1;
    t.background = -1;
    t.root = root;
    while (sscanf(s, " %255[^ \t\r\n#]%n", word, &n) == 1) {
        s += n;
        if (code) {
            const int k = bw_bh_point_by_name(word, strlen(word));

            if (k <= 0 || t.n_code >= BW_TT_CODE_MAX) {
                return no(why, why_size, word, k <= 0 ? "no battle event has this name" : "12 events are the most");
            }
            t.code[t.n_code++] = (u16)k;
        } else if (strcmp(word, "code") == 0) {
            code = 1;
        } else if (key_of(&t, word, why, why_size) != 0) {
            return -1;
        }
    }
    if (code && t.n_code == 0) {
        return no(why, why_size, "", "`code` names no battle event");
    }
    if (g_terrain == NULL && (g_terrain = (BwTerrain *)calloc(MOST, sizeof *g_terrain)) == NULL) {
        return no(why, why_size, "", "no memory");
    }
    if (at < 0) {
        if (g_n == MOST) {
            return no(why, why_size, "", "59 terrains are the most");
        }
        at = g_n++;
    }
    g_terrain[at] = t;
    return 1;
}

static int by_name(const void *a, const void *b)
{
    return strcmp(((const BwTerrain *)a)->name, ((const BwTerrain *)b)->name);
}

void bw_tt_number(void)
{
    if (g_n > BW_TT_FIRST + 1) {
        qsort(&g_terrain[BW_TT_FIRST], (size_t)(g_n - BW_TT_FIRST), sizeof g_terrain[0], by_name);
    }
}

/* The mods' tables, a later mod's line in the place of an earlier one's. */
void bw_tt_load(void)
{
    u32 m;

    bw_tt_clear();
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[1024], why[240];
        FILE *f;
        int n = 0;

        if (root == NULL || bw_mod_table_path(path, sizeof path, root, "terrains.txt") != 0
            || (f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            n++;
            if (bw_tt_parse_line(line, (int)m, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
    bw_tt_number();
}
