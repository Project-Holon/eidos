/*
 * sdk/follow_table.c -- the walking pictures of the Pokemon that follows the
 * player (sdk/follow.h).
 *
 * The games keep a list of the Pokemon that have a walking picture, for the
 * Pokemon of the Entralink forest and the Hidden Hollows (GAME_ARC_FOLLOWERS,
 * read by arm9/tpoke_data.c): entries of four u16, the species, the sex (0
 * male, 1 female, 2 either), the form and the object code.  Black and White
 * have species 1 to 493; Black 2 and White 2 have those and 53 more.  Each game
 * uses its own list and nothing of another game.
 *
 * A mod's lines come first.  They name a picture (a PNG, which gets an object
 * code of its own, sdk/ow_sprites.h) or an object code: one of the game's, or
 * one of the mod's overworld.txt.  docs/game-tables.md has the format.
 */
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bw_limits.h"
#include "follow.h"
#include "follow_prints.h"
#include "game_numbers.h"
#include "ow_sprites.h"
#include "png.h"
#include "port.h"
#include "vfs.h"

#define ANY_FORM  0xFFFFu
#define NOBODY    0xFFFFu           /* a code: the species does not follow */

enum { AIR_UNSAID, AIR_FLIES, AIR_WALKS };

typedef struct Entry {
    u16 species, sex, form, code;
    u8  shiny;                      /* for a shiny one alone */
    u16 like;                       /* of a picture: the code it is made like */
    u8  air;                        /* AIR_*: how the line says it moves */
    u32 mod, line;
    char *png;                      /* the picture, or NULL: a code */
} Entry;

typedef struct List {
    Entry *e;
    u32 n, cap;
} List;

static List g_mods, g_game;
static int g_on;
static u32 g_mod, g_line;           /* of the line that is read */

static u32 rd16(const u8 *p) { return (u32)p[0] | ((u32)p[1] << 8); }

static Entry *add(List *l, u32 species, u32 sex, u32 form, u32 code)
{
    Entry *e;

    if (l->n == l->cap) {
        u32 cap = l->cap != 0 ? l->cap * 2u : 64u;

        e = (Entry *)realloc(l->e, cap * sizeof *e);
        if (e == NULL) {
            return NULL;
        }
        l->e = e;
        l->cap = cap;
    }
    e = &l->e[l->n++];
    memset(e, 0, sizeof *e);
    e->species = (u16)species;
    e->sex = (u16)sex;
    e->form = (u16)form;
    e->code = (u16)code;
    e->mod = g_mod;
    e->line = g_line;
    return e;
}

/* The last entry of each kind that fits: found[0] the form's for a shiny one,
 * [1] the form's, [2] form 0's for a shiny one, [3] form 0's.  A species that
 * is not to follow ends the search: 1, nothing before that line counts. */
static int find(const List *l, u32 species, u32 sex, u32 form, int shiny, u32 found[4])
{
    u32 i;

    memset(found, 0, 4 * sizeof found[0]);
    for (i = l->n; i > 0; i--) {
        const Entry *e = &l->e[i - 1u];
        u32 k;

        /* (one without a sex takes the picture of either) */
        if (e->species != species || e->code == 0 || (e->shiny && !shiny)
            || (e->sex != BW_FOLLOW_ANY && sex <= BW_FOLLOW_FEMALE && e->sex != sex)
            || (e->form != form && e->form != 0 && e->form != ANY_FORM)) {
            continue;
        }
        if (e->code == NOBODY) {
            if (e->form == ANY_FORM || e->form == form) {
                return 1;
            }
            continue;
        }
        k = (e->form == form ? 0u : 2u) + (e->shiny ? 0u : 1u);
        if (found[k] == 0) {
            found[k] = e->code;
        }
    }
    return 0;
}

int bw_follow_on(void)
{
    return g_on;
}

u32 bw_follow_code(u32 species, u32 sex, u32 form, int shiny)
{
    u32 mod[4], game[4];
    int k, stop;

    if (!g_on || species == 0) {
        return 0;
    }
    stop = find(&g_mods, species, sex, form, shiny, mod);
    memset(game, 0, sizeof game);
    if (!stop) {
        (void)find(&g_game, species, sex, form, 0, game);
    }
    for (k = 0; k < 4; k += 2) {
        if (mod[k] != 0 || mod[k + 1] != 0) {
            return mod[k] != 0 ? mod[k] : mod[k + 1];
        }
        if (game[k + 1] != 0) {
            return game[k + 1];
        }
    }
    return 0;
}

void bw_follow_clear(void)
{
    u32 i;

    for (i = 0; i < g_mods.n; i++) {
        free(g_mods.e[i].png);
    }
    g_mods.n = 0;
    g_game.n = 0;
    g_on = 0;
}

/* ---- followers.txt ---- */

static int fail(char *why, int size, const char *text)
{
    if (why != NULL && size > 0) {
        snprintf(why, (size_t)size, "%s", text);
    }
    return -1;
}

static int number(const char *s, u32 last, u32 *out)
{
    char *end;
    unsigned long v = strtoul(s, &end, 0);

    if (!isdigit((unsigned char)s[0]) || *end != '\0' || v > last) {
        return -1;
    }
    *out = (u32)v;
    return 0;
}

/* A line taken apart: 1 blank, 0 taken, -1 refused. */
typedef struct Line {
    int turns;                      /* it is the `following` line */
    int on;
    u32 species, sex, form, code, like;
    int shiny, air;
    char png[200];
} Line;

static int take_apart(const char *text, Line *l, char *why, int why_size)
{
    char line[512], *hash, *eq, *w, *value;
    int form = 0;

    memset(l, 0, sizeof *l);
    l->sex = BW_FOLLOW_ANY;
    snprintf(line, sizeof line, "%s", text);
    if ((hash = strchr(line, '#')) != NULL) {
        *hash = '\0';
    }
    if (line[strspn(line, " \t\r\n")] == '\0') {
        return 1;
    }
    if ((eq = strchr(line, '=')) == NULL) {
        return fail(why, why_size, "expected `following = on` or `<species> = <picture.png>`");
    }
    *eq = '\0';
    value = strtok(eq + 1, " \t\r\n");
    if (value == NULL) {
        return fail(why, why_size, "nothing stands after the `=`");
    }
    while ((w = strtok(NULL, " \t\r\n")) != NULL) {
        if (l->air == AIR_UNSAID && (strcmp(w, "flies") == 0 || strcmp(w, "walks") == 0)) {
            l->air = w[0] == 'f' ? AIR_FLIES : AIR_WALKS;
        } else if (strcmp(w, "like") != 0 || l->like != 0 || (w = strtok(NULL, " \t\r\n")) == NULL
                   || number(w, 0x3EFFu, &l->like) != 0 || l->like == 0) {
            return fail(why, why_size, "after the picture: `like <object code>`, `flies` or `walks`");
        }
    }
    w = strtok(line, " \t\r\n");
    if (w != NULL && strcmp(w, "following") == 0) {
        if (strtok(NULL, " \t\r\n") != NULL || l->like != 0 || l->air != AIR_UNSAID
            || (strcmp(value, "on") != 0 && strcmp(value, "off") != 0)) {
            return fail(why, why_size, "`following` is `on` or `off`");
        }
        l->turns = 1;
        l->on = strcmp(value, "on") == 0;
        return 0;
    }
    if (w == NULL || number(w, 0xFFFEu, &l->species) != 0 || l->species == 0) {
        return fail(why, why_size, "the line starts with a species' number");
    }
    while ((w = strtok(NULL, " \t\r\n")) != NULL) {
        if (strcmp(w, "male") == 0 || strcmp(w, "female") == 0) {
            if (l->sex != BW_FOLLOW_ANY) {
                return fail(why, why_size, "`male` or `female`, once");
            }
            l->sex = w[0] == 'm' ? BW_FOLLOW_MALE : BW_FOLLOW_FEMALE;
        } else if (strcmp(w, "shiny") == 0) {
            l->shiny = 1;
        } else if (strcmp(w, "form") == 0) {
            w = strtok(NULL, " \t\r\n");
            if (w == NULL || number(w, 0xFFu, &l->form) != 0) {
                return fail(why, why_size, "`form` takes a number");
            }
            form = 1;
        } else {
            return fail(why, why_size, "after the species: `form <n>`, `male`, `female` or `shiny`");
        }
    }
    if (strcmp(value, "none") == 0) {
        if (l->air != AIR_UNSAID) {
            return fail(why, why_size, "`flies` and `walks` belong to a picture or a code");
        }
        l->code = NOBODY;
        l->form = form ? l->form : ANY_FORM;
    } else if (isdigit((unsigned char)value[0]) && strpbrk(value, "./") == NULL) {
        if (number(value, 0x3EFFu, &l->code) != 0 || l->code == 0) {
            return fail(why, why_size, "an object code is 1 to 0x3EFF");
        }
    } else if (strstr(value, "..") != NULL || value[0] == '/' || strpbrk(value, "\\:") != NULL) {
        return fail(why, why_size, "the picture must be inside the mod's folder");
    } else if (strlen(value) < 5 || strcmp(value + strlen(value) - 4, ".png") != 0) {
        return fail(why, why_size, "the picture is a .png file, an object code or `none`");
    } else if (strlen(value) >= sizeof l->png) {
        return fail(why, why_size, "the picture's path is too long");
    } else {
        snprintf(l->png, sizeof l->png, "%s", value);
        l->like = l->like != 0 ? l->like : BW_FOLLOW_LIKE;
        return 0;
    }
    return l->like != 0 ? fail(why, why_size, "`like` belongs to a picture") : 0;
}

int bw_follow_parse_line(const char *text, char *why, int why_size)
{
    Line l;
    Entry *e;
    int rc = take_apart(text, &l, why, why_size);

    if (rc != 0) {
        return rc;
    }
    if (l.turns) {
        g_on = l.on;
        return 0;
    }
    if ((e = add(&g_mods, l.species, l.sex, l.form, l.code)) == NULL
        || (l.png[0] != '\0' && (e->png = (char *)malloc(strlen(l.png) + 1u)) == NULL)) {
        return fail(why, why_size, "no memory");
    }
    e->shiny = (u8)l.shiny;
    e->like = (u16)l.like;
    e->air = (u8)l.air;
    if (e->png != NULL) {
        strcpy(e->png, l.png);
    }
    return 0;
}

/* Is there such a species?  650 to 714 are the archives' eggs and forms. */
static int no_species(u32 species, u32 last)
{
    return species > last || (species > GAME_SPECIES_LAST && species < 715u);
}

int bw_follow_check_line(const char *text, const char *root, char *why, int why_size)
{
    char path[1400], what[200];
    BwPng png;
    Line l;
    int rc = take_apart(text, &l, why, why_size);

    if (rc != 0 || l.turns) {
        return rc;
    }
    if (no_species(l.species, 2047u)) {
        snprintf(why, (size_t)why_size, "there is no species %u", (unsigned)l.species);
        return -1;
    }
    if (l.png[0] == '\0') {
        return 0;
    }
    (void)bw_mod_own_path(path, sizeof path, root, l.png);
    if (bw_png_load(path, &png, what, sizeof what) != 0) {
        snprintf(why, (size_t)why_size, "%s: %s", l.png, what);
        return -1;
    }
    if (l.like == BW_FOLLOW_LIKE && (png.width % 32u != 0 || png.height % 32u != 0
                                     || (png.width / 32u) * (png.height / 32u) != 6u)) {
        snprintf(why, (size_t)why_size, "%s is %ux%u; it must hold 6 frames of 32x32, so 192x32", l.png,
                 (unsigned)png.width, (unsigned)png.height);
        rc = -1;
    }
    bw_png_free(&png);
    return rc;
}

void bw_follow_read(void)
{
    u32 m, i;

    bw_follow_clear();
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[512], why[200];
        FILE *f;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "followers.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        g_mod = m;
        for (g_line = 1; fgets(line, sizeof line, f) != NULL; g_line++) {
            if (bw_follow_parse_line(line, why, sizeof why) < 0) {
                fprintf(stderr, "eidos: %s:%u: %s; left out\n", path, (unsigned)g_line, why);
            }
        }
        fclose(f);
    }
    for (i = 0; g_on && i < g_mods.n; i++) {
        Entry *e = &g_mods.e[i];

        if (e->png != NULL) {
            bw_ow_sprites_add(e->mod, e->line, "followers.txt", e->png, e->like, &e->code);
        }
    }
}

/* ---- the game's own list ---- */

static u8 *read_member(const char *arc_path, u32 member, u32 *size, u32 *count)
{
    BwArcFile arc;
    long n;
    u8 *buf = NULL;

    *size = 0;
    if (bw_arc_open(&arc, arc_path) != 0) {
        return NULL;
    }
    if (count != NULL) {
        *count = arc.count;
    }
    n = member < arc.count ? bw_arc_member_size(&arc, member) : -1;
    if (n > 0 && (buf = (u8 *)malloc((size_t)n)) != NULL && bw_arc_read_member(&arc, member, buf, (u32)n) != n) {
        free(buf);
        buf = NULL;
    }
    bw_arc_close(&arc);
    *size = buf != NULL ? (u32)n : 0;
    return buf;
}

#define ROW          0x1Cu

static const u8 *row_of(const u8 *t, u32 size, u32 code)
{
    u32 i;

    for (i = 4; i + ROW <= size; i += ROW) {
        if (rd16(t + i) == code) {
            return t + i;
        }
    }
    return NULL;
}

static void take_list(const u8 *d, u32 size)
{
    u32 i;

    for (i = 0; i + 8u <= size; i += 8u) {
        (void)add(&g_game, rd16(d + i), rd16(d + i + 2), rd16(d + i + 4), rd16(d + i + 6));
    }
}

/* The mods' lines whose species or object code there is not. */
static void check_mods(void)
{
    u32 size = 0, i;
    u8 *t = read_member(GAME_ARC_MMDL_TABLE, 0, &size, NULL);

    for (i = 0; i < g_mods.n; i++) {
        Entry *e = &g_mods.e[i];
        const u8 *row = e->code != 0 && e->code != NOBODY && t != NULL ? row_of(t, size, e->code) : NULL;
        char path[1200], why[80] = "";

        if (no_species(e->species, bw_limit_get(BW_PORT_LIMIT_SPECIES_LAST))) {
            snprintf(why, sizeof why, "there is no species %u", (unsigned)e->species);
        } else if (e->png == NULL && e->code != NOBODY && (row == NULL || row[2] != 1)) {
            snprintf(why, sizeof why, "object code 0x%X is not there, or is no picture", (unsigned)e->code);
        }
        if (why[0] != '\0') {
            (void)bw_mod_table_path(path, sizeof path, bw_mod_root_at(e->mod), "followers.txt");
            fprintf(stderr, "eidos: %s:%u: %s; left out\n", path, (unsigned)e->line, why);
            e->code = 0;
        }
    }
    free(t);
}

/* ---- in the air or on its feet ---- */

/* HACK, by number: read off the games' walking pictures, which no table describes.  A battle's sprite says whether it is
 * in the air, and these walk or fly in the field otherwise than there.  A mod's picture says it on its line. */
static const u16 k_flies[] = { 18, 144, 164, 165, 207, 227, 277, 329, 334, 343, 397, 398, 519, 520, 521, 581, 603, 604, 630, 643, 644 };
static const u16 k_walks[] = { 70, 71, 174, 567, 587, 618 };

static int listed(const u16 *k, u32 n, u32 species)
{
    while (n > 0) {
        if (k[--n] == species) {
            return 1;
        }
    }
    return 0;
}

int bw_follow_flies(u32 species, u32 code)
{
    enum { TYPE_WATER = 10, EGG_BIRD = 4 };
    u32 size = 0, cells, i;
    int hovers = 0, swims = 0;
    u8 *d;

    for (i = g_mods.n; i > 0; i--) {
        const Entry *e = &g_mods.e[i - 1u];

        if (e->species == species && e->code == code && e->air != AIR_UNSAID) {
            return e->air == AIR_FLIES;
        }
    }
    if (listed(k_flies, sizeof k_flies / sizeof k_flies[0], species)) {
        return 1;
    }
    if (listed(k_walks, sizeof k_walks / sizeof k_walks[0], species)) {
        return 0;
    }
    /* the battle sprite's cell file: a table stands after the cells, its second byte says that it is in the air */
    if ((d = read_member(GAME_ARC_BATTLE_SPRITES, species * 20u + 8u, &size, NULL)) != NULL && size >= 4u) {
        cells = rd16(d);
        i = ((0x30u * cells + 0xCu) & ~3u) + 1u;
        hovers = i < size && d[i] != 0;
    }
    free(d);
    /* a fish hovers in a battle too, and is in the water here (the same rule: engine/world/sunk/rule.h) */
    if (hovers && (d = read_member(GAME_ARC_PERSONAL, species, &size, NULL)) != NULL) {
        swims = size > 0x17u && (d[6] == TYPE_WATER || d[7] == TYPE_WATER) && d[0x16] != EGG_BIRD && d[0x17] != EGG_BIRD;
        free(d);
    }
    return hovers && !swims;
}

/* ---- its marks on the ground (docs/footprints.md) ---- */

typedef struct Marks {
    u32 species;                    /* 0: `all` */
    int form;                       /* -1: every form */
    u32 mod, line;
    char text[256];
} Marks;

static Marks *g_marks;
static u32 g_marks_n, g_marks_cap;
static int g_marks_off;

/* Nintendo's LZ77 (type 0x10), as the footprints are packed. */
static u8 *unpack(const u8 *d, u32 n, u32 *size)
{
    u32 want, got = 0, i = 4;
    u8 *out;

    if (d == NULL || n < 4 || d[0] != 0x10 || (want = d[1] | (u32)d[2] << 8 | (u32)d[3] << 16) == 0 || want > 0x10000u
        || (out = (u8 *)calloc(1, want)) == NULL) {
        return NULL;
    }
    while (got < want && i < n) {
        const u32 flags = d[i++];
        int k;

        for (k = 7; k >= 0 && got < want && i < n; k--) {
            if ((flags >> k & 1u) == 0) {
                out[got++] = d[i++];
            } else if (i + 1u < n) {
                u32 len = (d[i] >> 4) + 3u;
                const u32 back = ((d[i] & 15u) << 8 | d[i + 1]) + 1u;

                i += 2;
                for (; len > 0 && got < want && back <= got; len--, got++) {
                    out[got] = out[got - back];
                }
            } else {
                i = n;
            }
        }
    }
    *size = want;
    return out;
}

/* A species' footprint: the tiles 4 and 5 over 0 and 1.  1 when any of it is pressed. */
static int footprint(u32 species, u8 print[256])
{
    static const u8 k_tile[4] = { 4, 5, 0, 1 };
    u32 n = 0, size = 0, i, x, y;
    u8 *packed = read_member(GAME_ARC_FOOTPRINTS, species + 5u, &n, NULL);
    u8 *d = packed != NULL && n > 0 && packed[0] == 'R' ? packed : unpack(packed, n, &size);
    int any = 0;

    size = d == packed ? n : size;
    memset(print, 0, 256);
    for (i = 0; d != NULL && i < 4u; i++) {
        for (y = 0; y < 8u; y++) {
            for (x = 0; x < 8u; x++) {
                const u32 at = 0x30u + k_tile[i] * 32u + y * 4u + x / 2u;
                const int on = at < size && (d[at] >> (4u * (x & 1u)) & 15u) != 0;

                print[((i & 2u) * 4u + y) * 16u + (i & 1u) * 8u + x] = (u8)on;
                any |= on;
            }
        }
    }
    if (d != packed) {
        free(d);
    }
    free(packed);
    return any;
}

/* One line of footprints.txt: 1 blank, 0 taken, 2 taken but for a setting this eidos does not know, -1 left out. */
static int marks_line(const char *text, Marks *out, int *off, char *why, int why_size)
{
    const BwMarksBody any = { 25, 9, 1, 0, 2.5f, 10, 12 };
    char left[128], *w, *end;
    const char *eq = strchr(text, '='), *hash = strchr(text, '#');
    BwMarks m;
    size_t n;

    memset(out, 0, sizeof *out);
    out->form = -1;
    *off = -1;
    if (text[strspn(text, " \t\r\n")] == '\0' || text[strspn(text, " \t")] == '#') {
        return 1;
    }
    if (eq == NULL || (hash != NULL && hash < eq) || (n = (size_t)(eq - text)) >= sizeof left) {
        return fail(why, why_size, "expected `<species> = <style> <setting>=<value> ...`");
    }
    memcpy(left, text, n);
    left[n] = '\0';
    snprintf(out->text, sizeof out->text, "%s", eq + 1);
    w = strtok(left, " \t");
    if (w == NULL) {
        return fail(why, why_size, "the line starts with a species' number, `all` or `footprints`");
    }
    if (strcmp(w, "footprints") == 0) {
        char v[8] = "", more[8] = "";

        if (sscanf(out->text, "%7s %7s", v, more) < 1 || (more[0] != '\0' && more[0] != '#') || (strcmp(v, "on") != 0 && strcmp(v, "off") != 0)) {
            return fail(why, why_size, "`footprints` is `on` or `off`");
        }
        *off = v[1] == 'f';
        return 0;
    }
    if (strcmp(w, "all") != 0) {
        out->species = (u32)strtoul(w, &end, 10);
        if (*end != '\0' || out->species == 0 || out->species > 0xFFFEu) {
            return fail(why, why_size, "the line starts with a species' number, `all` or `footprints`");
        }
        if ((w = strtok(NULL, " \t")) != NULL) {
            char *number = strtok(NULL, " \t");

            out->form = number != NULL ? (int)strtoul(number, &end, 10) : 0;
            if (strcmp(w, "form") != 0 || number == NULL || *end != '\0' || out->form > 255 || strtok(NULL, " \t") != NULL) {
                return fail(why, why_size, "after the species: `form <n>`");
            }
        }
    } else if (strtok(NULL, " \t") != NULL) {
        return fail(why, why_size, "nothing stands between `all` and the `=`");
    }
    bw_marks_default(&m, &any);
    n = (size_t)bw_marks_apply(&m, &any, out->text, why, why_size);
    return (int)n < 0 ? -1 : n != 0 ? 2 : 0;
}

int bw_prints_check_line(const char *line, char *why, int why_size)
{
    Marks m;
    int off;

    return marks_line(line, &m, &off, why, why_size);
}

void bw_prints_load(void)
{
    u32 i;

    g_marks_n = 0;
    g_marks_off = 0;
    for (i = 0; i < bw_mod_count(); i++) {
        const char *root = bw_mod_root_at(i);
        char path[1200], line[512], why[200];
        u32 at;
        FILE *f;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "footprints.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        for (at = 1; fgets(line, sizeof line, f) != NULL; at++) {
            Marks m;
            int off;
            const int rc = marks_line(line, &m, &off, why, sizeof why);

            if (rc < 0) {
                fprintf(stderr, "eidos: %s:%u: %s; left out\n", path, (unsigned)at, why);
            } else if (rc == 2) {
                fprintf(stderr, "eidos: %s:%u: %s\n", path, (unsigned)at, why);
            }
            if (rc == 0 && off >= 0) {
                g_marks_off = off;
            } else if (rc == 0 || rc == 2) {
                if (g_marks_n == g_marks_cap) {
                    const u32 cap = g_marks_cap != 0 ? g_marks_cap * 2u : 64u;
                    Marks *to = (Marks *)realloc(g_marks, cap * sizeof *to);

                    if (to == NULL) {
                        break;
                    }
                    g_marks = to;
                    g_marks_cap = cap;
                }
                m.mod = i;
                m.line = at;
                g_marks[g_marks_n++] = m;
            }
        }
        fclose(f);
    }
}

/* A mod's picture of a print: what is not see-through is pressed. */
static void print_png(u32 mod, const char *png, u8 print[256])
{
    const char *root = bw_mod_root_at(mod);
    char path[1200], why[120];
    BwPng p;
    u32 i;

    if (root == NULL || snprintf(path, sizeof path, "%s/%s", root, png) >= (int)sizeof path) {
        return;
    }
    if (bw_png_load(path, &p, why, sizeof why) != 0) {
        fprintf(stderr, "eidos: %s: %s\n", path, why);
        return;
    }
    if (p.width == 16 && p.height == 16) {
        for (i = 0; i < 256u; i++) {
            print[i] = p.indexed ? p.index[i] != 0 && p.palette[p.index[i]][3] != 0 : p.rgba[4u * i + 3u] >= 128;
        }
    } else {
        fprintf(stderr, "eidos: %s: a footprint is 16 x 16\n", path);
    }
    bw_png_free(&p);
}

void bw_prints_of(u32 species, u32 form, u32 code, BwMarks *m, u8 print[256])
{
    enum { TYPE_FLYING = 2, LEVITATE = 26 };
    BwMarksBody b;
    u32 size = 0, i, png_mod = 0;
    char why[200];
    int rank;
    u8 *d;

    memset(&b, 0, sizeof b);
    b.species = species;
    b.form = 9;                     /* (two legs: a mod's species says its own on a line) */
    if ((d = read_member(GAME_ARC_BODY_FORMS, 2, &size, NULL)) != NULL && species < size && species <= GAME_SPECIES_LAST) {
        b.form = d[species];
    }
    free(d);
    b.has_print = footprint(species, print);
    b.in_air = bw_follow_flies(species, code);
    if ((d = read_member(GAME_ARC_PERSONAL, species, &size, NULL)) != NULL && size > 0x1Au) {
        b.in_air |= d[6] == TYPE_FLYING || d[7] == TYPE_FLYING || d[0x18] == LEVITATE || d[0x19] == LEVITATE || d[0x1A] == LEVITATE;
    }
    free(d);
    (void)bw_ow_sprite_feet(code, &b.foot, &b.wide, &b.deep);
    bw_marks_default(m, &b);
    for (rank = 0; rank < 3; rank++) {          /* every species', the species', the form's */
        for (i = 0; i < g_marks_n; i++) {
            const Marks *l = &g_marks[i];

            if ((l->species == 0 ? 0 : l->form < 0 ? 1 : 2) == rank && (l->species == 0 || l->species == species)
                && (l->form < 0 || (u32)l->form == form)) {
                (void)bw_marks_apply(m, &b, l->text, why, sizeof why);         /* (what is wrong was said as it was read) */
                png_mod = strstr(l->text, ".png") != NULL ? l->mod : png_mod;
            }
        }
    }
    if (g_marks_off) {
        m->style = BW_MARKS_NONE;
    }
    if (m->png[0] != '\0') {
        print_png(png_mod, m->png, print);
    } else if (m->print == 0) {
        memset(print, 0, 256);
    } else if (m->print != species) {
        (void)footprint(m->print, print);
    }
}

void bw_follow_load(void)
{
    u32 size;
    u8 *d;

    g_game.n = 0;
    if (!g_on) {
        return;
    }
    check_mods();
    bw_prints_load();
    d = read_member(GAME_ARC_FOLLOWERS, 0, &size, NULL);
    if (d != NULL) {
        take_list(d, size);
        free(d);
    }
    fprintf(stderr, "eidos: following: on, %u walking pictures, %u from mods\n", (unsigned)(g_game.n + g_mods.n),
            (unsigned)g_mods.n);
}
