/*
 * sdk/battle_weather.c -- the weathers mods make (battle_weather.h).
 */
#include "battle_weather.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_code.h"
#include "battle_text.h"
#include "mod_api.h"
#include "vfs.h"

extern int bw_mod_table_path(char *out, size_t cap, const char *root, const char *name);      /* sdk/mod_game.c */
extern int bw_bh_point_by_name(const char *s, size_t n);       /* sdk/battle_handlers.c */

static const char *const k_base[] = { "none", "sun", "rain", "hail", "sand" };
static BwWeather g_weather[BW_WEATHER_LAST + 1];
static char g_name[BW_WEATHER_LAST + 1][BW_WEATHER_NAME_MAX];   /* by its number, "" for one that has none */
static u8 g_taken[BW_WEATHER_LAST + 1];                         /* a line has this number */
static char g_noted[BW_WEATHER_LAST + 1][BW_WEATHER_NAME_MAX];
static u32 g_noted_n;
static u32 g_now, g_shown;

void bw_bw_clear(void)
{
    memset(g_weather, 0, sizeof g_weather);
    memset(g_name, 0, sizeof g_name);
    memset(g_taken, 0, sizeof g_taken);
    g_noted_n = 0;
    g_now = g_shown = 0;
}

const BwWeather *bw_bw_get(u32 id)
{
    return id >= BW_WEATHER_FIRST && id <= BW_WEATHER_LAST && g_weather[id].used ? &g_weather[id] : NULL;
}

static int no(char *why, int size, const char *text)
{
    snprintf(why, (size_t)size, "%s", text);
    return -1;
}

/* The name a line begins with: its letters, 0 when it begins with something else. */
static size_t line_name(const char **s)
{
    size_t n = 0;

    while (isspace((unsigned char)**s)) {
        ++*s;
    }
    if (isalpha((unsigned char)**s)) {
        while (isalnum((unsigned char)(*s)[n]) || (*s)[n] == '_') {
            n++;
        }
    }
    return n;
}

int bw_bw_named(const char *s, size_t n)
{
    int i;

    for (i = 0; i <= BW_WEATHER_LAST && n > 0u; i++) {
        const char *name = i < BW_WEATHER_FIRST ? k_base[i] : g_name[i];

        if (strlen(name) == n && memcmp(name, s, n) == 0) {
            return i;
        }
    }
    return -1;
}

void bw_bw_note_line(const char *text)
{
    const size_t n = line_name(&text);
    const unsigned long id = n == 0u ? strtoul(text, NULL, 10) : 0u;
    u32 i;

    if (id >= BW_WEATHER_FIRST && id <= BW_WEATHER_LAST) {
        g_taken[id] = 1;
    }
    if (n == 0u || n >= BW_WEATHER_NAME_MAX || bw_bw_named(text, n) >= 0) {
        return;
    }
    for (i = 0; i < g_noted_n; i++) {
        if (strlen(g_noted[i]) == n && memcmp(g_noted[i], text, n) == 0) {
            return;
        }
    }
    if (g_noted_n <= BW_WEATHER_LAST) {
        memset(g_noted[g_noted_n], 0, sizeof g_noted[0]);
        memcpy(g_noted[g_noted_n++], text, n);
    }
}

static int by_name(const void *a, const void *b)
{
    return strcmp((const char *)a, (const char *)b);
}

void bw_bw_number(void)
{
    u32 i, id = BW_WEATHER_FIRST;

    if (g_noted_n > 1u) {
        qsort(g_noted, g_noted_n, sizeof g_noted[0], by_name);
    }
    for (i = 0; i < g_noted_n; i++) {
        while (id <= BW_WEATHER_LAST && g_taken[id]) {
            id++;
        }
        if (id > BW_WEATHER_LAST) {
            break;
        }
        memcpy(g_name[id++], g_noted[i], sizeof g_name[0]);
    }
}

/* `5 = hail calm start=300 end=301 code turn_end power_ratio`, `snow = hail calm start=@falls` */
int bw_bw_parse_line(const char *text, int root, char *why, int why_size)
{
    BwWeather w;
    char word[64], *end;
    const char *s = text;
    unsigned long id;
    int n, k, code = 0, have = 0;
    const size_t name = line_name(&s);

    if (*s == '\0' || *s == '#') {
        return 0;
    }
    if (name != 0u) {
        k = bw_bw_named(s, name);
        if (k < BW_WEATHER_FIRST) {
            return no(why, why_size, k >= 0 ? "the game's own weather has this name"
                      : "no number is left for it (59 weathers are the most), or its name is over 31 letters");
        }
        id = (unsigned long)k;
        end = (char *)s + name;
    } else {
        id = strtoul(s, &end, 10);
        if (end == s || id < BW_WEATHER_FIRST || id > BW_WEATHER_LAST) {
            return no(why, why_size, "a weather is a name, or a number of 5 to 63");
        }
    }
    for (s = end; isspace((unsigned char)*s); s++) {
    }
    if (*s != '=') {
        return no(why, why_size, "no = after the weather's name or number");
    }
    s++;
    memset(&w, 0, sizeof w);
    w.used = 1;
    w.hurts = 1;
    w.start = w.end = -1;
    w.root = root;
    while (sscanf(s, " %63[^ \t\r\n#]%n", word, &n) == 1) {
        s += n;
        if (code) {
            k = bw_bh_point_by_name(word, strlen(word));
            if (k <= 0 || w.code_n >= BW_WEATHER_CODE_MAX) {
                snprintf(why, (size_t)why_size, k <= 0 ? "no battle event is called %s" : "too many events (%s)", word);
                return -1;
            }
            w.code[w.code_n++] = (u16)k;
            continue;
        }
        if (!have) {
            for (k = 0; k < 5 && strcmp(word, k_base[k]) != 0; k++) {
            }
            if (k == 5) {
                return no(why, why_size, "the weather it stands on is sun, rain, hail, sand or none");
            }
            w.base = (u8)k;
            have = 1;
        } else if (strcmp(word, "strong") == 0) {
            w.strong = 1;
        } else if (strcmp(word, "calm") == 0) {
            w.hurts = 0;
        } else if (strncmp(word, "start=", 6) == 0 && bw_btx_value(word + 6, strlen(word + 6), root, &k) == 0) {
            w.start = (s16)k;
        } else if (strncmp(word, "end=", 4) == 0 && bw_btx_value(word + 4, strlen(word + 4), root, &k) == 0) {
            w.end = (s16)k;
        } else if (strcmp(word, "code") == 0) {
            code = 1;
        } else {
            snprintf(why, (size_t)why_size, "%s: strong, calm, start=, end= or code (a line is a number, or @ and a name of battle_text.txt)", word);
            return -1;
        }
    }
    if (!have) {
        return no(why, why_size, "the weather it stands on is missing");
    }
    if (code && w.code_n == 0) {
        return no(why, why_size, "`code` names no battle event");
    }
    g_weather[id] = w;
    return 1;
}

void bw_bw_battle_begins(void)
{
    g_now = g_shown = 0;
}

/* The game's own record ends a weather by itself (its turns are over, or a
 * form of its own code): ours is over with it. */
u32 bw_bw_now(u32 game)
{
    const BwWeather *w = bw_bw_get(g_now);

    if (w != NULL && w->base != game) {
        g_now = game;
    } else if (w == NULL) {
        g_now = game;
    }
    return g_now;
}

void bw_bw_set(u32 id)
{
    g_now = id;
}

int bw_bw_may(u32 id, u32 turns, u32 game, u32 count)
{
    const BwWeather *to = bw_bw_get(id), *up = bw_bw_get(bw_bw_now(game));

    if (id == BW_WEATHER_END) {
        return g_now != 0u;
    }
    if (id >= BW_WEATHER_FIRST && to == NULL) {
        return 0;
    }
    if (up != NULL && up->strong && !(to != NULL && to->strong)) {
        return 0;
    }
    return id != g_now || (turns == 255u && count != 255u);     /* (the game's: the same again only when it then has no end) */
}

int bw_bw_hurts(u32 game)
{
    const BwWeather *w = bw_bw_get(bw_bw_now(game));

    return w == NULL || w->hurts;
}

u32 bw_bw_shown(void)
{
    return g_shown;
}

void bw_bw_show(u32 id)
{
    g_shown = id;
}

u32 bw_bw_base(u32 id)
{
    const BwWeather *w = bw_bw_get(id);

    return w != NULL ? w->base : id < BW_WEATHER_FIRST ? id : 0u;
}

int bw_bw_line(u32 id, int end, int game)
{
    const BwWeather *w = bw_bw_get(id);
    const int own = w == NULL ? -1 : end ? w->end : w->start;

    return own == -1 ? game : own == -2 ? -1 : own;
}

u32 bw_bw_over(u32 id)
{
    return bw_bw_get(g_shown) != NULL && (g_shown == id || g_weather[g_shown].base == id) ? g_shown : id;
}

void bw_bw_code_start(u32 id, void *flow)
{
    const BwWeather *w = bw_bw_get(id);

    if (w != NULL && w->code_n != 0u) {
        (void)bw_bc_state_add(flow, BW_BC_WEATHER, 0, id, w->root, w->code, w->code_n);
    }
}

/* The mods' tables, the later mod's line in the place of an earlier one's: first which weathers there are. */
static void read_files(int names)
{
    u32 m;

    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[1024], why[160];
        FILE *f;
        int n = 0;

        if (root == NULL || bw_mod_table_path(path, sizeof path, root, "weathers.txt") != 0
            || (f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            n++;
            if (names) {
                bw_bw_note_line(line);
            } else if (bw_bw_parse_line(line, (int)m, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            }
        }
        fclose(f);
    }
}

void bw_bw_load(void)
{
    bw_bw_clear();
    read_files(1);
    bw_bw_number();
    read_files(0);
}
