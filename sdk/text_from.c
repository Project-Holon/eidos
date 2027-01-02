/*
 * sdk/text_from.c -- a mod's move, item and Pokedex size lines in the game's language
 * (docs/game-tables.md, Text lines).
 *
 * Some of the game's lines about a move or an item are whole sentences with
 * the name inside: "{poke} used\nPound!" (bank 13, three a move: the
 * player's, a wild and a foe's Pokemon), the name in capitals (bank 286),
 * "a Potion" (bank 279, English only: the other languages leave it empty)
 * and "Potions" (bank 280).  A mod written in one language (its manifest's
 * `lang`, English when it has none) ships these in that language.  When the
 * game is in another one and the mod has no `<bank>.<lang>.msg` line for an
 * entry it adds, the line is made here from the game's own line of a source
 * entry, with the source's name swapped for the mod's name in the game's
 * language (banks 203 and 54, the mod's `.<lang>.msg` first):
 *
 *   - a move's source: eidos/tables/text_from.txt `move.<id> = <move>`, else
 *     the move it works like (move_handlers.txt), else Pound;
 *   - an item's: `item.<id> = <item>`, else TM95 for a TM, the Flame Plate
 *     for a plate, the Douse Drive for a drive (types.txt), else none.
 *
 * A Pokemon's Pokedex height and weight (banks 245 and 268, line = its
 * Pokedex record, 727 + slot - 715 for a stats slot a mod adds) are written
 * in the language's units: "2'04\"" and "15.2 lbs." in English, "0,7 m"
 * and "6,9 kg" in the others.  These lines are made from the height and
 * weight in the slot's stats record (a/0/1/6, as the mods leave it).
 *
 * Only the mod's own entries past the game's (moves from 560, items from
 * 627, Pokedex records from 727) are made, and only lines no later mod
 * changed.  A move, an item or a stats slot a mod adds with no such line at
 * all (in any language) gets one made the same way, in the port's own layer
 * after every mod's lines.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "battle_handlers.h"
#include "bw_limits.h"
#include "port.h"
#include "type_icons.h"
#include "types.h"
#include "game_numbers.h"
#include "vfs.h"
#include "vfs_msg.h"

extern int bw_mod_text_get(u32 archive, u32 file, u32 entry, u32 block, u16 *out, u32 max_units);
extern int bw_lang_language(void) __attribute__((weak));

#define TEXT_ARCHIVE "a/0/0/2"

#define GAME_MOVES  (GAME_MOVE_LAST + 1u)
#define GAME_ITEMS  (GAME_ITEM_LAST + 1u)
#define BANK_USED   GAME_TEXT_MOVE_USED             /* "{poke} used\n<move>!", three a move */
#define BANK_MNAME  GAME_TEXT_MOVES            /* move names */
#define BANK_MCAPS  GAME_TEXT_MOVES_CAPS            /* move names in capitals */
#define BANK_INAME  GAME_TEXT_ITEMS             /* item names */
#define BANK_ARTICLE GAME_TEXT_ITEM_ARTICLES           /* "a <item>" (English) */
#define BANK_PLURAL GAME_TEXT_ITEM_PLURALS            /* "<items>" */
#define SRC_POUND   1u
#define SRC_TM95    620u
#define SRC_PLATE   298u            /* Flame Plate */
#define SRC_DRIVE   116u            /* Douse Drive */
#define BANK_HEIGHT GAME_TEXT_DEX_HEIGHTS            /* a Pokedex record's height, "2'04\"" or "0,7 m" */
#define BANK_WEIGHT GAME_TEXT_DEX_WEIGHTS            /* its weight, "15.2 lbs." or "6,9 kg" */
#define GAME_RECORDS GAME_DEX_RECORDS   /* Pokedex records below are the game's */
#define FIRST_SLOT  GAME_FIRST_SLOT     /* the first stats slot a mod adds: record GAME_RECORDS */
#define HEIGHT_AT   0x24u           /* a stats record's height (0.1 m) */
#define WEIGHT_AT   0x26u           /* and weight (0.1 kg) */
#define MAX_UNITS   400u

typedef struct From {
    u32 id, src;
} From;

static From *g_moves, *g_items;
static u32 g_nmoves, g_nitems, g_cmoves, g_citems;

static const char *game_code(void)
{
    switch (bw_lang_language != NULL ? bw_lang_language() : 2) {
    case 3: return "fr";
    case 4: return "it";
    case 5: return "de";
    case 7: return "es";
    }
    return "en";
}

static void put_from(From **list, u32 *n, u32 *cap, u32 id, u32 src)
{
    u32 i;

    for (i = 0; i < *n; i++) {
        if ((*list)[i].id == id) {
            (*list)[i].src = src;       /* a later mod's line wins */
            return;
        }
    }
    if (*n == *cap) {
        u32 c = *cap != 0 ? *cap * 2 : 16;
        From *g = (From *)realloc(*list, c * sizeof *g);

        if (g == NULL) {
            return;
        }
        *list = g;
        *cap = c;
    }
    (*list)[*n].id = id;
    (*list)[*n].src = src;
    (*n)++;
}

static u32 find_from(const From *list, u32 n, u32 id)
{
    u32 i;

    for (i = 0; i < n; i++) {
        if (list[i].id == id) {
            return list[i].src;
        }
    }
    return 0;
}

/* eidos/tables/text_from.txt of every mod: `move.<id> = <move>`,
 * `item.<id> = <item>`. */
static void read_text_from(void)
{
    u32 m;

    g_nmoves = g_nitems = 0;
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[160];
        FILE *f;
        int n = 0;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "text_from.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            unsigned id, src;
            char kind[8];

            n++;
            if (line[0] == '#' || line[0] == '\r' || line[0] == '\n' || line[0] == '\0') {
                continue;
            }
            if (sscanf(line, " %7[a-z].%u = %u", kind, &id, &src) == 3 && src != 0) {
                if (strcmp(kind, "move") == 0) {
                    put_from(&g_moves, &g_nmoves, &g_cmoves, id, src);
                    continue;
                }
                if (strcmp(kind, "item") == 0) {
                    put_from(&g_items, &g_nitems, &g_citems, id, src);
                    continue;
                }
            }
            fprintf(stderr, "eidos: %s:%d: expected `move.<id> = <move>` or `item.<id> = <item>`; left out\n",
                    path, n);
        }
        fclose(f);
    }
}

/* The language the mod's plain text is written in: its manifest's `lang`,
 * else English. */
static void mod_lang(const char *root, char out[3])
{
    char path[1200], line[256];
    FILE *f;

    strcpy(out, "en");
    if (strlen(root) + 20 > sizeof path) {
        return;
    }
    snprintf(path, sizeof path, "%s/eidos_mod.txt", root);
    if ((f = fopen(path, "rb")) == NULL) {
        return;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        char v[8];

        if (sscanf(line, " lang = %7s", v) == 1 && strlen(v) == 2) {
            out[0] = v[0];
            out[1] = v[1];
            out[2] = '\0';
        }
    }
    fclose(f);
}

/* A mod's line file (`<bank>.msg` or `<bank>.<lang>.msg`), 0 when read. */
static int read_lines(const char *root, u32 bank, const char *lang, BwMsgLines *out)
{
    char path[1200], rel[64];
    FILE *f;
    long size;
    char *text;
    int rc;

    memset(out, 0, sizeof *out);
    if (lang != NULL) {
        snprintf(rel, sizeof rel, "a/0/0/2/%u.%.8s.msg", (unsigned)bank, lang);
    } else {
        snprintf(rel, sizeof rel, "a/0/0/2/%u.msg", (unsigned)bank);
    }
    if (bw_mod_game_path(path, sizeof path, root, rel) != 0 || (f = fopen(path, "rb")) == NULL) {
        return -1;
    }
    fseek(f, 0, SEEK_END);
    size = ftell(f);
    fseek(f, 0, SEEK_SET);
    if (size < 0 || (text = (char *)malloc((size_t)size + 1)) == NULL) {
        fclose(f);
        return -1;
    }
    size = (long)fread(text, 1, (size_t)size, f);
    fclose(f);
    rc = bw_msg_parse(text, (size_t)size, out, NULL, 0);
    free(text);
    return rc;
}

static const BwMsgLine *line_at(const BwMsgLines *l, u32 index)
{
    u32 i;
    const BwMsgLine *found = NULL;

    for (i = 0; i < l->count; i++) {
        if (l->lines[i].index == index) {
            found = &l->lines[i];       /* (a later line in the file wins) */
        }
    }
    return found;
}

/* The line of a bank as the game reads it now: its units, or -1. */
static int text_now(u32 bank, u32 entry, u16 *out)
{
    return bw_mod_text_get(2, bank, entry, 0, out, MAX_UNITS);
}

/* `tmpl` with the first `from` in it swapped for `to`: the count, or -1
 * when `from` is not in it. */
static int swap_name(const u16 *tmpl, int nt, const u16 *from, int nf, const u16 *to, int nto, u16 *out)
{
    int i;

    if (nt == 0) {
        return 0;                       /* (an empty line stays empty: the article in a non-English game) */
    }
    for (i = 0; nf > 0 && i + nf <= nt; i++) {
        if (memcmp(tmpl + i, from, (size_t)nf * sizeof(u16)) == 0) {
            if (nt - nf + nto > (int)MAX_UNITS) {
                return -1;
            }
            memcpy(out, tmpl, (size_t)i * sizeof(u16));
            memcpy(out + i, to, (size_t)nto * sizeof(u16));
            memcpy(out + i + nto, tmpl + i + nf, (size_t)(nt - i - nf) * sizeof(u16));
            return nt - nf + nto;
        }
    }
    return -1;
}

static u16 upper(u16 c)
{
    if (c >= 'a' && c <= 'z') {
        return (u16)(c - 0x20);
    }
    if (c >= 0xE0 && c <= 0xFE && c != 0xF7) {
        return (u16)(c - 0x20);         /* (é É, ü Ü, ñ Ñ: Latin-1's capitals) */
    }
    return c;
}

static u32 move_source(u32 move)
{
    u32 src = find_from(g_moves, g_nmoves, move);
    int base;

    if (src != 0) {
        return src;
    }
    base = bw_bh_base(BW_BH_MOVE, (int)move);
    return base >= 1 && (u32)base < GAME_MOVES ? (u32)base : SRC_POUND;
}

static u32 item_source(u32 item)
{
    u32 src = find_from(g_items, g_nitems, item), t, f;

    if (src != 0) {
        return src;
    }
    if (bw_machine_bit_of_item(item) >= 0) {
        return SRC_TM95;
    }
    if (bw_type_of_plate(item) != 0) {
        return SRC_PLATE;
    }
    if (bw_type_of_drive(item, &t, &f)) {
        return SRC_DRIVE;
    }
    return 0;
}

static int dex_bank(u32 bank)
{
    return bank == BANK_HEIGHT || bank == BANK_WEIGHT;
}

/* A Pokedex height or weight line in the game's units, from the value in
 * tenths (of a metre or a kilogram), as the game writes every species's:
 * feet and inches and pounds in English, metres and kilograms with a decimal
 * comma in the other languages.  Inches and tenths of a pound are rounded
 * to the nearest (kenon makes a mod's plain line the same way). */
static int size_line(u32 bank, u32 tenths, u16 *out)
{
    char text[32];
    int n, k;

    if (strcmp(game_code(), "en") != 0) {
        n = snprintf(text, sizeof text, bank == BANK_HEIGHT ? "%u,%u m" : "%u,%u kg", (unsigned)(tenths / 10u),
                     (unsigned)(tenths % 10u));
    } else if (bank == BANK_HEIGHT) {
        u32 inches = (tenths * 2000u + 254u) / 508u;            /* tenths * 10 / 2.54 */

        n = snprintf(text, sizeof text, "%u'%02u\"", (unsigned)(inches / 12u), (unsigned)(inches % 12u));
    } else {
        u64 lb = ((u64)tenths * 200000000u + 45359237u) / 90718474u; /* tenths / 0.45359237 */

        n = snprintf(text, sizeof text, "%u.%u lbs.", (unsigned)(lb / 10u), (unsigned)(lb % 10u));
    }
    for (k = 0; k < n; k++) {
        out[k] = (u8)text[k];
    }
    return n;
}

static BwArcFile g_stats;           /* a/0/1/6 while the lines are made */
static int g_stats_open;

/* The height or weight of stats slot `slot` (its record as the mods leave
 * it), or -1 when no mod ships a record for it. */
static int slot_size(u32 bank, u32 slot)
{
    u8 rec[GAME_STATS_BYTES];
    u32 at = bank == BANK_HEIGHT ? HEIGHT_AT : WEIGHT_AT;

    if (!g_stats_open || slot >= g_stats.count
        || bw_arc_read_member(&g_stats, slot, rec, sizeof rec) != (long)sizeof rec) {
        return -1;
    }
    return rec[at] | rec[at + 1u] << 8;
}

/* Line `entry` of `bank` for `id` (a move or an item a mod adds), made from
 * its source's game line with the name swapped (bank 286: the name in
 * capitals; banks 245 and 268: from stats slot `id`'s record): the count,
 * or -1 when there is nothing to make it from. */
static int made_line(u32 bank, u32 entry, u32 id, u16 *out)
{
    u16 tmpl[MAX_UNITS], from[MAX_UNITS], to[MAX_UNITS];
    u32 src, name_bank;
    int nt, nf, nto, k;

    if (dex_bank(bank)) {
        int v = slot_size(bank, id);

        return v < 0 ? -1 : size_line(bank, (u32)v, out);
    }
    if (bank == BANK_MCAPS) {
        nto = text_now(BANK_MNAME, id, to);
        if (nto <= 0) {
            return -1;
        }
        for (k = 0; k < nto; k++) {
            out[k] = upper(to[k]);
        }
        return nto;
    }
    src = bank == BANK_USED ? move_source(id) : item_source(id);
    if (src == 0) {
        return -1;                      /* (an item with no source) */
    }
    name_bank = bank == BANK_USED ? BANK_MNAME : BANK_INAME;
    nt = text_now(bank, bank == BANK_USED ? src * 3u + entry % 3u : src, tmpl);
    nf = text_now(name_bank, src, from);
    nto = text_now(name_bank, id, to);
    if (nt < 0 || nf <= 0 || nto <= 0) {
        return -1;
    }
    k = swap_name(tmpl, nt, from, nf, to, nto, out);
    if (k < 0) {
        fprintf(stderr, "eidos: text: bank %u line %u: the source line does not name its entry; "
                "the line stays\n", (unsigned)bank, (unsigned)entry);
    }
    return k;
}

/* One bank of one mod: every line of its plain file for an entry it adds,
 * with no line in the game's language and unchanged since, made again. */
static void make_bank(const char *root, u32 bank, const char *code)
{
    BwMsgLines plain, local;
    BwMsgLine *made;
    u32 n = 0, i;
    int have_local;

    if (read_lines(root, bank, NULL, &plain) != 0 || plain.count == 0) {
        bw_msg_lines_free(&plain);
        return;
    }
    have_local = read_lines(root, bank, code, &local) == 0;
    made = (BwMsgLine *)calloc(plain.count, sizeof *made);
    for (i = 0; made != NULL && i < plain.count; i++) {
        const BwMsgLine *l = &plain.lines[i];
        u16 now[MAX_UNITS], out[MAX_UNITS];
        int nnow, no;
        u32 id = bank == BANK_USED ? l->index / 3u
                 : dex_bank(bank)  ? l->index - (GAME_RECORDS - FIRST_SLOT)
                                   : l->index;

        if (line_at(&plain, l->index) != l || (have_local && line_at(&local, l->index) != NULL)) {
            continue;                   /* (a later line of the file, or translated) */
        }
        if (dex_bank(bank) ? l->index < GAME_RECORDS
            : (bank == BANK_USED || bank == BANK_MCAPS) ? id < GAME_MOVES : id < GAME_ITEMS) {
            continue;                   /* (the game's own entries keep their lines) */
        }
        nnow = text_now(bank, l->index, now);
        if (nnow != (int)l->len || (l->len != 0 && memcmp(now, l->units, l->len * sizeof(u16)) != 0)) {
            continue;                   /* (a later mod changed it) */
        }
        no = made_line(bank, l->index, id, out);
        if (no < 0) {
            continue;                   /* (nothing to make it from: the mod's own line stays) */
        }
        made[n].units = (u16 *)malloc(((size_t)no + 1) * sizeof(u16));
        if (made[n].units == NULL) {
            continue;
        }
        memcpy(made[n].units, out, (size_t)no * sizeof(u16));
        made[n].index = l->index;
        made[n].len = (u32)no;
        n++;
    }
    if (n > 0 && bw_vfs_lines_set(root, TEXT_ARCHIVE, bank, made, n) != 0) {
        fprintf(stderr, "eidos: text: bank %u: the game-language lines could not be made\n", (unsigned)bank);
    }
    for (i = 0; made != NULL && i < n; i++) {
        free(made[i].units);
    }
    free(made);
    bw_msg_lines_free(&plain);
    if (have_local) {
        bw_msg_lines_free(&local);
    }
}

/* The lines no mod wrote at all for the moves, items and stats slots mods
 * add (an added move with no "used" line, an item with no plural, a
 * Pokemon with no height): made the same way, in the port's own layer,
 * after every mod's lines. */
static void fill_blanks(const u32 *banks, u32 nbanks)
{
    u32 b, moves_end = (u32)bw_limit_get(BW_PORT_LIMIT_MOVE_LAST) + 1u;
    u32 items_end = (u32)bw_limit_get(BW_PORT_LIMIT_ITEM_LAST) + 1u;
    u32 slots_end = g_stats_open ? g_stats.count : 0u;

    for (b = 0; b < nbanks; b++) {
        u32 bank = banks[b], move = bank == BANK_USED || bank == BANK_MCAPS;
        u32 first = dex_bank(bank) ? FIRST_SLOT : move ? GAME_MOVES : GAME_ITEMS;
        u32 end = dex_bank(bank) ? slots_end : move ? moves_end : items_end;
        u32 per = bank == BANK_USED ? 3u : 1u, id, k, n = 0;
        BwMsgLine *made;

        if (end <= first) {
            continue;
        }
        made = (BwMsgLine *)calloc((size_t)(end - first) * per, sizeof *made);
        for (id = first; made != NULL && id < end; id++) {
            for (k = 0; k < per; k++) {
                u32 entry = bank == BANK_USED ? id * 3u + k
                            : dex_bank(bank) ? id + (GAME_RECORDS - FIRST_SLOT)
                                             : id;
                u16 now[MAX_UNITS], out[MAX_UNITS];
                int no;

                if (text_now(bank, entry, now) > 0) {
                    continue;           /* (a line a mod wrote, or made above) */
                }
                no = made_line(bank, entry, id, out);
                if (no <= 0 || (made[n].units = (u16 *)malloc((size_t)no * sizeof(u16))) == NULL) {
                    continue;
                }
                memcpy(made[n].units, out, (size_t)no * sizeof(u16));
                made[n].index = entry;
                made[n].len = (u32)no;
                n++;
            }
        }
        if (n > 0 && bw_vfs_lines_set("", TEXT_ARCHIVE, bank, made, n) != 0) {
            fprintf(stderr, "eidos: text: bank %u: the missing lines could not be made\n", (unsigned)bank);
        }
        for (k = 0; made != NULL && k < n; k++) {
            free(made[k].units);
        }
        free(made);
    }
}

void bw_text_from_apply(void)
{
    static const u32 banks[] = { BANK_USED, BANK_MCAPS, BANK_ARTICLE, BANK_PLURAL, BANK_HEIGHT, BANK_WEIGHT };
    const char *code = game_code();
    u32 nbanks = sizeof banks / sizeof banks[0], m, b;

    bw_vfs_lines_clear();
    read_text_from();
    g_stats_open = bw_arc_open(&g_stats, "a/0/1/6") == 0;
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char lang[3];

        if (root == NULL) {
            continue;
        }
        mod_lang(root, lang);
        if (strcmp(lang, code) == 0) {
            continue;                   /* (written in the game's language) */
        }
        for (b = 0; b < nbanks; b++) {
            make_bank(root, banks[b], code);
        }
    }
    if (bw_mod_count() > 0) {
        fill_blanks(banks, nbanks);
    }
    if (g_stats_open) {
        bw_arc_close(&g_stats);
        g_stats_open = 0;
    }
}
