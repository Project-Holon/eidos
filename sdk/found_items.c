/*
 * sdk/found_items.c -- the items of Pickup, the special spots and the Hidden
 * Grottoes, from a mod's tables (found_items.h).
 */

#include "found_items.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "vfs.h"

#define LIST_MOST 64u
#define ALL_GROTTOES BW_GROTTOES        /* the line for all of them */

typedef struct Found {
    u16 pickup[2][BW_PICKUP_COMMON];    /* 0: the game's */
    u16 list[BW_SPOT_LISTS][LIST_MOST];
    u32 listed[BW_SPOT_LISTS];
    int spot_steps, spot_chance, spot_times;    /* -1: the game's; the chance times spot_times / 100 */
    int grotto_steps, grotto_chance;
    u16 kinds[BW_GROTTOES + 1u][BW_GROTTO_KINDS];
    u8  has_kinds[BW_GROTTOES + 1u];
} Found;

static Found g_found = { .spot_steps = -1, .spot_chance = -1, .spot_times = -1, .grotto_steps = -1, .grotto_chance = -1 };

void bw_found_clear(void)
{
    memset(&g_found, 0, sizeof g_found);
    g_found.spot_steps = g_found.spot_chance = g_found.spot_times = g_found.grotto_steps = g_found.grotto_chance = -1;
}

/* ------------------------------------------------------------------ */
/* The lines                                                           */
/* ------------------------------------------------------------------ */

static int refuse(char *why, int size, const char *text)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, "%s", text);
    }
    return -1;
}

/* The whole numbers of `s`, lo to hi, blanks or commas between: how many (at
 * most `cap`), or -1. */
static int numbers(const char *s, long lo, long hi, long *out, u32 cap)
{
    u32 n = 0;

    for (;;) {
        char *end;
        long v;

        while (isspace((unsigned char)*s) || *s == ',') {
            s++;
        }
        if (*s == '\0') {
            return (int)n;
        }
        v = strtol(s, &end, 10);
        if (end == s || v < lo || v > hi || n == cap || (*end != '\0' && *end != ',' && !isspace((unsigned char)*end))) {
            return -1;
        }
        out[n++] = v;
        s = end;
    }
}

/* `key` is `<name>.<number>` with the number 1 to `most`: the number less 1, or -1. */
static int place_of(const char *key, const char *name, u32 most)
{
    const size_t n = strlen(name);
    char *end;
    long v;

    if (strncmp(key, name, n) != 0 || key[n] != '.' || !isdigit((unsigned char)key[n + 1u])) {
        return -1;
    }
    v = strtol(key + n + 1u, &end, 10);
    return *end == '\0' && v >= 1 && v <= (long)most ? (int)v - 1 : -1;
}

static int pickup_line(const char *key, const char *value, char *why, int size)
{
    int rare = 0, at = place_of(key, "common", BW_PICKUP_COMMON);
    long item;

    if (at < 0) {
        rare = 1;
        at = place_of(key, "rare", BW_PICKUP_RARE);
    }
    if (at < 0) {
        return refuse(why, size, "the keys are common.1 to common.18 and rare.1 to rare.11");
    }
    if (numbers(value, 1, 65535, &item, 1u) != 1) {
        return refuse(why, size, "expected one item, 1 to 65535");
    }
    g_found.pickup[rare][at] = (u16)item;
    return 0;
}

static int spot_line(const char *key, const char *value, char *why, int size)
{
    static const char *const k_lists[BW_SPOT_LISTS] = { "dust", "dust.rare", "dust.last", "shadow", "shadow.rare" };
    long v[LIST_MOST];
    int i, n;

    if (strcmp(key, "steps") == 0) {
        if (numbers(value, 0, 65535, v, 1u) != 1) {
            return refuse(why, size, "`steps` is 0 to 65535");
        }
        g_found.spot_steps = (int)v[0];
        return 0;
    }
    if (strcmp(key, "chance") == 0) {
        if (value[0] == 'x' && numbers(value + 1, 0, 10000, v, 1u) == 1) {
            g_found.spot_times = (int)v[0];
            g_found.spot_chance = -1;
            return 0;
        }
        if (numbers(value, 0, 100, v, 1u) != 1) {
            return refuse(why, size, "`chance` is 0 to 100, or x0 to x10000 for so many hundredths of the place's own");
        }
        g_found.spot_chance = (int)v[0];
        g_found.spot_times = -1;
        return 0;
    }
    for (i = 0; i < BW_SPOT_LISTS; i++) {
        if (strcmp(key, k_lists[i]) != 0) {
            continue;
        }
        n = numbers(value, 1, 65535, v, LIST_MOST);
        if (n < 1) {
            return refuse(why, size, "expected 1 to 64 items, each 1 to 65535");
        }
        g_found.listed[i] = (u32)n;
        while (n-- > 0) {
            g_found.list[i][n] = (u16)v[n];
        }
        return 0;
    }
    return refuse(why, size, "the keys are steps, chance, dust, dust.rare, dust.last, shadow and shadow.rare");
}

static int grotto_line(const char *key, const char *value, char *why, int size)
{
    long v[BW_GROTTO_KINDS], sum = 0;
    u32 which, i;
    char *end;

    if (strcmp(key, "steps") == 0) {
        if (numbers(value, 1, 65535, v, 1u) != 1) {
            return refuse(why, size, "`steps` is 1 to 65535");
        }
        g_found.grotto_steps = (int)v[0];
        return 0;
    }
    if (strcmp(key, "chance") == 0) {
        if (numbers(value, 0, 100, v, 1u) != 1) {
            return refuse(why, size, "`chance` is 0 to 100");
        }
        g_found.grotto_chance = (int)v[0];
        return 0;
    }
    if (strcmp(key, "all") == 0) {
        which = ALL_GROTTOES;
    } else {
        which = isdigit((unsigned char)key[0]) ? (u32)strtoul(key, &end, 10) : BW_GROTTOES;
        if (which >= BW_GROTTOES || *end != '\0') {
            return refuse(why, size, "the keys are steps, chance, all and the grottoes 0 to 19");
        }
    }
    if (numbers(value, 0, 1000, v, BW_GROTTO_KINDS) != (int)BW_GROTTO_KINDS) {
        return refuse(why, size, "expected eleven weights, each 0 to 1000");
    }
    for (i = 0; i < BW_GROTTO_KINDS; i++) {
        sum += v[i];
    }
    if (sum == 0) {
        return refuse(why, size, "one of the eleven weights has to be more than 0");
    }
    for (i = 0; i < BW_GROTTO_KINDS; i++) {
        g_found.kinds[which][i] = (u16)v[i];
    }
    g_found.has_kinds[which] = 1;
    return 0;
}

static char *trimmed(char *s)
{
    char *e;

    while (isspace((unsigned char)*s)) {
        s++;
    }
    e = s + strlen(s);
    while (e > s && isspace((unsigned char)e[-1])) {
        *--e = '\0';
    }
    return s;
}

int bw_found_parse_line(int file, const char *line, char *why, int why_size)
{
    char text[1024], *p, *eq;

    if ((size_t)snprintf(text, sizeof text, "%s", line) >= sizeof text) {
        return refuse(why, why_size, "the line is too long");
    }
    if ((p = strchr(text, '#')) != NULL) {
        *p = '\0';
    }
    p = trimmed(text);
    if (*p == '\0') {
        return 1;
    }
    if ((eq = strchr(p, '=')) == NULL) {
        return refuse(why, why_size, "expected `<key> = <value>`");
    }
    *eq = '\0';
    p = trimmed(p);
    eq = trimmed(eq + 1);
    return file == BW_FOUND_PICKUP ? pickup_line(p, eq, why, why_size)
         : file == BW_FOUND_SPOTS ? spot_line(p, eq, why, why_size) : grotto_line(p, eq, why, why_size);
}

void bw_found_load(void)
{
    static const char *const k_files[BW_FOUND_FILES] = { "pickup.txt", "special_spots.txt", "grottoes.txt" };
    u32 m;
    int k;

    bw_found_clear();
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);

        for (k = 0; root != NULL && k < BW_FOUND_FILES; k++) {
            char path[1200], line[1024], why[160];
            FILE *f;
            int n = 0;

            if (bw_mod_table_path(path, sizeof path, root, k_files[k]) != 0 || (f = fopen(path, "rb")) == NULL) {
                continue;
            }
            while (fgets(line, sizeof line, f) != NULL) {
                n++;
                if (bw_found_parse_line(k, line, why, sizeof why) < 0) {
                    fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
                }
            }
            fclose(f);
        }
    }
}

/* ------------------------------------------------------------------ */
/* The answers                                                         */
/* ------------------------------------------------------------------ */

int bw_pickup_item(int rare, u32 place, int item)
{
    return place < (rare ? BW_PICKUP_RARE : BW_PICKUP_COMMON) && g_found.pickup[rare != 0][place] != 0u
               ? g_found.pickup[rare != 0][place] : item;
}

u32 bw_spot_steps(u32 own)
{
    return g_found.spot_steps >= 0 ? (u32)g_found.spot_steps : own;
}

u32 bw_spot_chance(u32 own)
{
    const u32 v = g_found.spot_chance >= 0 ? (u32)g_found.spot_chance
                : g_found.spot_times >= 0 ? own * (u32)g_found.spot_times / 100u : own;

    return v > 100u && v != own ? 100u : v;
}

u32 bw_spot_items(int list)
{
    return list >= 0 && list < BW_SPOT_LISTS ? g_found.listed[list] : 0u;
}

u32 bw_spot_item(int list, u32 i)
{
    return i < bw_spot_items(list) ? g_found.list[list][i] : 0u;
}

u32 bw_grotto_steps(u32 own)
{
    return g_found.grotto_steps > 0 ? (u32)g_found.grotto_steps : own;
}

u32 bw_grotto_chance(u32 own)
{
    return g_found.grotto_chance >= 0 ? (u32)g_found.grotto_chance : own;
}

u32 bw_grotto_kinds(u32 grotto, u32 w[BW_GROTTO_KINDS])
{
    const u32 which = grotto < BW_GROTTOES && g_found.has_kinds[grotto] ? grotto : ALL_GROTTOES;
    u32 i, sum = 0;

    for (i = 0; i < BW_GROTTO_KINDS; i++) {
        w[i] = g_found.has_kinds[which] ? g_found.kinds[which][i] : 0u;
        sum += w[i];
    }
    return sum;
}
