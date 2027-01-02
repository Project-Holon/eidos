/*
 * sdk/battle_gimmick.c -- battle gimmicks (sdk/battle_gimmick.h,
 * docs/battle-gimmicks.md).
 */
#include "battle_gimmick.h"
#include "vfs.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ */
/* The action word                                                     */
/* ------------------------------------------------------------------ */

#define WORD_KIND_FIGHT 1u
#define WORD_LOW_SHIFT  23u     /* bits 23-25 */
#define WORD_LOW_MASK   (7u << WORD_LOW_SHIFT)
#define WORD_HIGH_SHIFT 27u     /* bits 27-31 */
#define WORD_HIGH_MASK  (31u << WORD_HIGH_SHIFT)

u32 bw_gimmick_word_kind(u32 word)
{
    if ((word & 15u) != WORD_KIND_FIGHT) {
        return 0;
    }
    return ((word & WORD_LOW_MASK) >> WORD_LOW_SHIFT) | (((word & WORD_HIGH_MASK) >> WORD_HIGH_SHIFT) << 3);
}

u32 bw_gimmick_word_set(u32 word, u32 kind)
{
    if ((word & 15u) != WORD_KIND_FIGHT) {
        return word;
    }
    word &= ~(WORD_LOW_MASK | WORD_HIGH_MASK);
    return word | ((kind & 7u) << WORD_LOW_SHIFT) | (((kind >> 3) & 31u) << WORD_HIGH_SHIFT);
}

/* ------------------------------------------------------------------ */
/* The tables                                                          */
/* ------------------------------------------------------------------ */

#define ANY_FORM 0xFFFFu

/* One line of mega.txt or z_moves.txt. */
typedef struct Line {
    u16 species;        /* 0 for a type line */
    u16 form;           /* the form it applies to, ANY_FORM for any */
    u8  by_type;        /* a type line (`type <type>`), or BY_GUARD (max_moves.txt `guard`) */
    u8  type;           /* the type of a type line, or max_moves.txt's type= */
    u16 gmax;           /* max_moves.txt: the Gigantamax form, 0 none */
    u16 target;         /* mega.txt: the Mega form */
    u16 item;           /* the item it holds, 0 none */
    u16 move;           /* the move it knows (mega.txt) or uses (z_moves.txt), 0 none */
    u16 zmove;          /* z_moves.txt: the Z-Move */
    u16 power;          /* z_moves.txt: the Z-Move's power, 0 from the later games' table */
    u16 anim, anim_end; /* the start and end animations, 0 the kind's */
    u16 size;           /* max_moves.txt: the size of the Pokemon, 4096ths, 0 the kind's */
} Line;

/* The kinds' own lines: `anim <move>`, and in max_moves.txt `anim_end <move>`
 * and `size <4096ths>`; a later line (a later mod's) wins. */
typedef struct Look {
    u16 anim, anim_end, size;
} Look;

static Look g_look[BW_GIMMICK_TERA + 1];

typedef struct Table {
    Line *rows;
    u32 count, room;
} Table;

static Table g_megas, g_zs, g_maxes, g_teras;

/* One line of gimmick_items.txt. */
typedef struct ItemLine {
    u16 item;
    u8  has_tera, tera;
    u8  dynamax;            /* levels added, 0 none */
    u8  gmax;               /* 0 none, 1 on, 2 off, 3 switch */
    u8  ability;            /* 0 none, 1 switch, 2 hidden */
} ItemLine;

static ItemLine *g_items;
static u32 g_item_count, g_item_room;
static int g_tera_on;           /* a mod has a tera.txt (empty or not) */

enum {
    KEY_FORM = 1, KEY_ITEM = 2, KEY_MOVE = 4, KEY_ZMOVE = 8, KEY_POWER = 16, KEY_GMAX = 32, KEY_TYPE = 64,
    KEY_ANIM = 128, KEY_ANIM_END = 256, KEY_SIZE = 512
};

#define SIZE_LAST 16384u        /* four times its size */

#define BY_GUARD 2
#define BY_STATUS 3     /* z_moves.txt `status <move>`: move the move, target the effect, type the stat, power the stages */

static const char *skip_space(const char *p)
{
    while (*p == ' ' || *p == '\t') {
        p++;
    }
    return p;
}

/* A number at *p (decimal or 0x hex), up to `hi`. */
static int read_number(const char **p, u32 hi, u32 *out)
{
    char *end;
    unsigned long v = strtoul(*p, &end, 0);

    if (end == *p || v > hi) {
        return -1;
    }
    *p = end;
    *out = (u32)v;
    return 0;
}

/* `<species>[.<form>] = key=value ...` or, with `types`, `type <type> = ...`;
 * the keys in `allowed`, and `*have` the keys given. */
static int parse_line(const char *line, int types, int allowed, Line *m, int *have, const char **why)
{
    static const struct { const char *name; int key; u32 hi; } keys[] = {
        { "form", KEY_FORM, 255 }, { "item", KEY_ITEM, 0xFFFF }, { "move", KEY_MOVE, 0xFFFF },
        { "zmove", KEY_ZMOVE, 0xFFFF }, { "power", KEY_POWER, 999 }, { "gmax", KEY_GMAX, 255 },
        { "type", KEY_TYPE, 255 }, { "anim", KEY_ANIM, 0x7FFF }, { "anim_end", KEY_ANIM_END, 0x7FFF },
        { "size", KEY_SIZE, SIZE_LAST },
    };
    const char *p = skip_space(line);
    u32 v, k;

    memset(m, 0, sizeof *m);
    m->form = ANY_FORM;
    *have = 0;
    if (types == 2 && strncmp(p, "guard", 5) == 0 && (p[5] == ' ' || p[5] == '\t' || p[5] == '=')) {
        p += 5;
        m->by_type = BY_GUARD;
    } else if (types && strncmp(p, "type", 4) == 0 && (p[4] == ' ' || p[4] == '\t')) {
        p = skip_space(p + 4);
        if (read_number(&p, 255, &v) < 0) {
            *why = "a type number follows `type`";
            return -1;
        }
        m->by_type = 1;
        m->type = (u8)v;
    } else {
        if (read_number(&p, 0xFFFF, &v) < 0 || v == 0) {
            *why = types ? "a species number or `type <type>` comes first" : "a species number comes first";
            return -1;
        }
        m->species = (u16)v;
        if (*p == '.') {
            p++;
            if (read_number(&p, 255, &v) < 0) {
                *why = "a form number follows the dot";
                return -1;
            }
            m->form = (u16)v;
        }
    }
    p = skip_space(p);
    if (*p != '=') {
        *why = "'=' follows the species";
        return -1;
    }
    p = skip_space(p + 1);
    while (*p != '\0' && *p != '#' && *p != '\r' && *p != '\n') {
        const char *key = p;
        size_t n;

        while (*p != '=' && *p != '\0' && *p != ' ' && *p != '\t') {
            p++;
        }
        n = (size_t)(p - key);
        for (k = 0; k < sizeof keys / sizeof keys[0]; k++) {
            if (strlen(keys[k].name) == n && memcmp(key, keys[k].name, n) == 0 && (allowed & keys[k].key)) {
                break;
            }
        }
        if (k == sizeof keys / sizeof keys[0] || *p != '=') {
            *why = (allowed & KEY_GMAX)    ? "the keys are move, gmax, type, anim, anim_end and size"
                   : (allowed & KEY_ZMOVE) ? "the keys are item, move, zmove, power and anim"
                   : (allowed & KEY_FORM)  ? "the keys are form, item, move and anim"
                                           : "the keys are type and anim";
            return -1;
        }
        p++;
        if (read_number(&p, keys[k].hi, &v) < 0) {
            *why = "a key's value is a number in its range";
            return -1;
        }
        *have |= keys[k].key;
        switch (keys[k].key) {
        case KEY_FORM:  m->target = (u16)v; break;
        case KEY_ITEM:  m->item = (u16)v; break;
        case KEY_MOVE:  m->move = (u16)v; break;
        case KEY_ZMOVE: m->zmove = (u16)v; break;
        case KEY_GMAX:  m->gmax = (u16)v; break;
        case KEY_TYPE:  m->type = (u8)v; break;
        case KEY_ANIM:  m->anim = (u16)v; break;
        case KEY_ANIM_END: m->anim_end = (u16)v; break;
        case KEY_SIZE:  m->size = (u16)v; break;
        default:        m->power = (u16)v; break;
        }
        p = skip_space(p);
    }
    return 0;
}

static int parse_mega(const char *line, Line *m, const char **why)
{
    int have;

    if (parse_line(line, 0, KEY_FORM | KEY_ITEM | KEY_MOVE | KEY_ANIM, m, &have, why) < 0) {
        return -1;
    }
    if (!(have & KEY_FORM)) {
        *why = "form=<the Mega form> is missing";
        return -1;
    }
    if (((have & KEY_ITEM) != 0) == ((have & KEY_MOVE) != 0)) {
        *why = "one of item=<item> or move=<move>";
        return -1;
    }
    return 0;
}

/* `status <move> = effect=<n> [stat=<n>] [stages=<n>]`: the Z-Power effect
 * of a status move (battle_gimmick.h BW_Z_*). */
static int parse_z_status(const char *p, Line *m, const char **why)
{
    static const struct { const char *name; u32 hi; } keys[3] = { { "effect", BW_Z_CURSE }, { "stat", 7 },
                                                                  { "stages", 3 } };
    u32 v, value[3] = { 0, 0, 1 }, k;

    memset(m, 0, sizeof *m);
    m->form = ANY_FORM;
    m->by_type = BY_STATUS;
    p = skip_space(p);
    if (read_number(&p, 0xFFFF, &v) < 0 || v == 0) {
        *why = "a move number follows `status`";
        return -1;
    }
    m->move = (u16)v;
    p = skip_space(p);
    if (*p != '=') {
        *why = "'=' follows the move";
        return -1;
    }
    p = skip_space(p + 1);
    while (*p != '\0' && *p != '#' && *p != '\r' && *p != '\n') {
        for (k = 0; k < 3u; k++) {
            size_t n = strlen(keys[k].name);

            if (strncmp(p, keys[k].name, n) == 0 && p[n] == '=') {
                p += n + 1;
                break;
            }
        }
        if (k == 3u || read_number(&p, keys[k].hi, &value[k]) < 0) {
            *why = "the keys are effect (0 to 8), stat (1 to 7) and stages (1 to 3)";
            return -1;
        }
        p = skip_space(p);
    }
    if (value[0] == BW_Z_BOOST && (value[1] == 0 || value[2] == 0)) {
        *why = "effect=1 (a stat rises) names its stat=";
        return -1;
    }
    m->target = (u16)value[0];
    m->type = (u8)value[1];
    m->power = (u16)value[2];
    return 0;
}

static int parse_z(const char *line, Line *m, const char **why)
{
    int have;
    const char *p = skip_space(line);

    if (strncmp(p, "status", 6) == 0 && (p[6] == ' ' || p[6] == '\t')) {
        return parse_z_status(p + 6, m, why);
    }
    if (parse_line(line, 1, KEY_ITEM | KEY_MOVE | KEY_ZMOVE | KEY_POWER | KEY_ANIM, m, &have, why) < 0) {
        return -1;
    }
    if (!(have & KEY_ITEM) || !(have & KEY_ZMOVE) || m->item == 0 || m->zmove == 0) {
        *why = "item=<the Z-Crystal> and zmove=<the Z-Move> are needed";
        return -1;
    }
    if (m->by_type == (have & KEY_MOVE ? 1 : 0)) {
        *why = m->by_type ? "a type line takes no move=" : "a species line names its move=";
        return -1;
    }
    return 0;
}

static int parse_tera(const char *line, Line *m, const char **why)
{
    int have;

    if (parse_line(line, 0, KEY_TYPE | KEY_ANIM, m, &have, why) < 0) {
        return -1;
    }
    if (!(have & KEY_TYPE)) {
        *why = "type=<the Tera type> is needed";
        return -1;
    }
    return 0;
}

static int parse_max(const char *line, Line *m, const char **why)
{
    int have;

    if (parse_line(line, 2, KEY_MOVE | KEY_GMAX | KEY_TYPE | KEY_ANIM | KEY_ANIM_END | KEY_SIZE, m, &have, why) < 0) {
        return -1;
    }
    if (!(have & KEY_MOVE) || m->move == 0) {
        *why = "move=<the Max Move> is needed";
        return -1;
    }
    if (m->by_type == 0 && (!(have & KEY_GMAX) || !(have & KEY_TYPE))) {
        *why = "a species line gives gmax=<form> and type=<type>";
        return -1;
    }
    if (m->by_type != 0 && (have & (KEY_GMAX | KEY_TYPE | KEY_ANIM | KEY_ANIM_END | KEY_SIZE))) {
        *why = "a type or guard line takes move= alone";
        return -1;
    }
    return 0;
}

static void add_line(Table *t, const Line *m)
{
    if (t->count == t->room) {
        u32 room = t->room != 0 ? t->room * 2 : 64;
        Line *grown = (Line *)realloc(t->rows, room * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        t->rows = grown;
        t->room = room;
    }
    t->rows[t->count++] = *m;
}

/* A kind's own line, `anim <move>`, `anim_end <move>` or `size <4096ths>`
 * (the last two in max_moves.txt); 0 when the line is no such line. */
static int parse_look(const char *p, u32 kind, const char **why)
{
    static const struct { const char *name; u32 hi; } words[3] = { { "anim", 0x7FFF }, { "anim_end", 0x7FFF },
                                                                   { "size", SIZE_LAST } };
    u16 *at[3];
    u32 k, v;

    at[0] = &g_look[kind].anim;
    at[1] = &g_look[kind].anim_end;
    at[2] = &g_look[kind].size;
    for (k = 0; k < (kind == BW_GIMMICK_DYNAMAX ? 3u : 1u); k++) {
        size_t n = strlen(words[k].name);

        if (strncmp(p, words[k].name, n) == 0 && (p[n] == ' ' || p[n] == '\t')) {
            p = skip_space(p + n);
            if (read_number(&p, words[k].hi, &v) < 0 || v == 0) {
                *why = k == 2 ? "size is the Pokemon's size in 4096ths, 1 to 16384" : "a move with a script follows";
                return -1;
            }
            p = skip_space(p);
            if (*p != '\0' && *p != '#' && *p != '\r' && *p != '\n') {
                *why = "one value on the line";
                return -1;
            }
            *at[k] = (u16)v;
            return 1;
        }
    }
    return 0;
}

/* Reads the table file `name` of mod `root`, of the gimmick `kind`; answers 1
 * when the mod has it. */
static int load_table(const char *root, const char *name, Table *t, u32 kind,
                      int (*parse)(const char *, Line *, const char **))
{
    char path[1200], line[512];
    FILE *f;
    int n = 0;

    if (strlen(root) + strlen(name) + 24 > sizeof path) {
        return 0;
    }
    (void)bw_mod_table_path(path, sizeof path, root, name);
    if ((f = fopen(path, "rb")) == NULL) {
        return 0;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        const char *p = skip_space(line), *why = NULL;
        Line m;
        int look;

        n++;
        if (*p == '#' || *p == '\r' || *p == '\n' || *p == '\0') {
            continue;
        }
        if ((look = parse_look(p, kind, &why)) > 0) {
            continue;
        }
        if (look < 0 || parse(line, &m, &why) < 0) {
            fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            continue;
        }
        add_line(t, &m);
    }
    fclose(f);
    return 1;
}

/* `<item> = [tera=<type>] [dynamax=<1..10>] [gigantamax=on|off|switch]` */
static int parse_item_line(const char *line, ItemLine *out, const char **why)
{
    const char *p = skip_space(line);
    u32 v;

    memset(out, 0, sizeof *out);
    if (read_number(&p, 0xFFFE, &v) < 0 || v == 0) {
        *why = "an item number comes first";
        return -1;
    }
    out->item = (u16)v;
    p = skip_space(p);
    if (*p != '=') {
        *why = "'=' follows the item";
        return -1;
    }
    p = skip_space(p + 1);
    while (*p != '\0' && *p != '#' && *p != '\r' && *p != '\n') {
        if (strncmp(p, "tera=", 5) == 0) {
            p += 5;
            if (read_number(&p, 30, &v) < 0) {
                *why = "tera is a type id, 0 to 30";
                return -1;
            }
            out->has_tera = 1;
            out->tera = (u8)v;
        } else if (strncmp(p, "dynamax=", 8) == 0) {
            p += 8;
            if (read_number(&p, 10, &v) < 0 || v == 0) {
                *why = "dynamax is the levels the item adds, 1 to 10";
                return -1;
            }
            out->dynamax = (u8)v;
        } else if (strncmp(p, "gigantamax=", 11) == 0) {
            p += 11;
            if (strncmp(p, "switch", 6) == 0) {
                out->gmax = 3;
                p += 6;
            } else if (strncmp(p, "off", 3) == 0) {
                out->gmax = 2;
                p += 3;
            } else if (strncmp(p, "on", 2) == 0) {
                out->gmax = 1;
                p += 2;
            } else {
                *why = "gigantamax is on, off or switch";
                return -1;
            }
        } else if (strncmp(p, "ability=switch", 14) == 0) {
            out->ability = 1;
            p += 14;
        } else if (strncmp(p, "ability=hidden", 14) == 0) {
            out->ability = 2;
            p += 14;
        } else {
            *why = "the keys are tera, dynamax, gigantamax and ability (switch or hidden)";
            return -1;
        }
        if (*p != '\0' && *p != ' ' && *p != '\t' && *p != '#' && *p != '\r' && *p != '\n') {
            *why = "a space goes between keys";
            return -1;
        }
        p = skip_space(p);
    }
    if (!out->has_tera && out->dynamax == 0 && out->gmax == 0 && out->ability == 0) {
        *why = "the line gives the item no effect";
        return -1;
    }
    return 0;
}

static void load_items(const char *root)
{
    char path[1200], line[512];
    FILE *f;
    int n = 0;

    if (strlen(root) + 48 > sizeof path) {
        return;
    }
    (void)bw_mod_table_path(path, sizeof path, root, "gimmick_items.txt");
    if ((f = fopen(path, "rb")) == NULL) {
        return;
    }
    while (fgets(line, sizeof line, f) != NULL) {
        const char *p = skip_space(line), *why = NULL;
        ItemLine it;
        u32 i;

        n++;
        if (*p == '#' || *p == '\r' || *p == '\n' || *p == '\0') {
            continue;
        }
        if (parse_item_line(line, &it, &why) < 0) {
            fprintf(stderr, "eidos: %s:%d: %s; the line is left out\n", path, n, why);
            continue;
        }
        for (i = 0; i < g_item_count; i++) {
            if (g_items[i].item == it.item) {
                break;                  /* a later line (a later mod's) wins */
            }
        }
        if (i == g_item_count) {
            if (g_item_count == g_item_room) {
                u32 room = g_item_room != 0 ? g_item_room * 2 : 16;
                ItemLine *grown = (ItemLine *)realloc(g_items, room * sizeof *grown);

                if (grown == NULL) {
                    continue;
                }
                g_items = grown;
                g_item_room = room;
            }
            g_item_count++;
        }
        g_items[i] = it;
    }
    fclose(f);
}

int bw_gimmick_item(u32 item)
{
    u32 i;

    for (i = 0; i < g_item_count; i++) {
        if (g_items[i].item == item) {
            return 1;
        }
    }
    return 0;
}

u32 bw_gimmick_item_apply(u32 item, u32 spare)
{
    u32 i;

    for (i = 0; i < g_item_count; i++) {
        const ItemLine *it = &g_items[i];

        if (it->item != item) {
            continue;
        }
        if (it->has_tera) {
            spare = bw_gimmick_spare_set_tera(spare, it->tera);
        }
        if (it->dynamax != 0) {
            spare = bw_gimmick_spare_set_dynamax(spare, bw_gimmick_mon_dynamax(spare) + it->dynamax);
        }
        if (it->gmax != 0) {
            spare = bw_gimmick_spare_set_gmax(spare, it->gmax == 1 || (it->gmax == 3 && !bw_gimmick_mon_gmax(spare)));
        }
        break;
    }
    return spare;
}

/*
 * The lines, by language (the game's ids: 2 English, 3 French, 4 Italian, 5
 * German, 7 Spanish): `@` the Pokemon's name, `#` the type's name, `%` the
 * number, `|` a new line.  The wording is the later games' own: the Tera
 * type's from Scarlet and Violet, the Dynamax level's (one level, and
 * several) and Gigantamax's from Sword and Shield.
 */
enum { LINE_TERA, LINE_DYNAMAX, LINE_DYNAMAX_MANY, LINE_GMAX_ON, LINE_GMAX_OFF, LINE_COUNT };

static const char *const k_item_lines[5][LINE_COUNT] = {
    { "Now @'s Tera Type|is #!", "Its Dynamax Level|increased by %!", "Its Dynamax Level|increased by %!",
      "@ is now capable|of Gigantamaxing!", "@ is now capable|of Dynamaxing!" },
    { "@ a désormais|le type Téracristal # !", "Le niveau Dynamax|augmente de % point.",
      "Le niveau Dynamax|augmente de % points.", "@ est à présent capable|de se gigamaxer !",
      "@ a perdu sa faculté|à se gigamaxer." },
    { "@ è ora|di teratipo #!", "Il Livello Dynamax|è aumentato di %.", "Il Livello Dynamax|è aumentato di %.",
      "Ora @ può|gigamaxizzarsi!", "@ non è più in grado|di gigamaxizzarsi!" },
    { "Der Tera-Typ von @|wurde zu # geändert!", "Der Dynamax-Level wurde|um % Stufe angehoben!",
      "Der Dynamax-Level wurde|um % Stufen angehoben!", "@ kann sich nun|gigadynamaximieren!",
      "@ kann sich nun|dynamaximieren!" },
    { "¡@ es ahora|de teratipo #!", "El nivel Dinamax|ha aumentado % punto.",
      "El nivel Dinamax|ha aumentado % puntos.", "¡Ahora @ puede|gigamaxizarse!",
      "¡Ahora @ puede|dinamaxizarse!" },
};

#define TEXT_NEW_LINE   0xFFFEu
#define TEXT_TAG        0xF000u     /* a control block: the tag, its kind, its argument count */
#define TEXT_NEW_PAGE   0xBE01u     /* kind: waits for a button, then clears the window */

/* The game's page break (src/game/arm9/printsys.c: the 0xF000 block of kind
 * 0xBE..) into out[n..max): the count after it. */
static u32 put_page(u16 *out, u32 n, u32 max)
{
    if (n + 3 < max) {
        out[n++] = TEXT_TAG;
        out[n++] = TEXT_NEW_PAGE;
        out[n++] = 0;
    }
    return n;
}

/* One line into out[n..max): the count after it. */
static u32 put_line(const char *s, const u16 *mon_tag, u32 tag_len, u32 (*type_name)(u32, u16 *, u32), u32 type,
                    u32 number, u16 *out, u32 n, u32 max)
{
    const unsigned char *p;
    u32 k;

    for (p = (const unsigned char *)s; *p != '\0' && n + 24 < max; ) {
        if (*p == '@') {
            for (k = 0; k < tag_len; k++) {
                out[n++] = mon_tag[k];
            }
            p++;
        } else if (*p == '#') {
            n += type_name != NULL ? type_name(type, out + n, 16) : 0;
            p++;
        } else if (*p == '%') {
            if (number >= 10) {
                out[n++] = (u16)('0' + number / 10);
            }
            out[n++] = (u16)('0' + number % 10);
            p++;
        } else if (*p == '|') {
            out[n++] = TEXT_NEW_LINE;
            p++;
        } else if (*p < 0x80) {
            out[n++] = *p++;
        } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            out[n++] = (u16)(((p[0] & 0x1F) << 6) | (p[1] & 0x3F));
            p += 2;
        } else {
            p++;
        }
    }
    return n;
}

int bw_gimmick_item_ability(u32 item)
{
    u32 i;

    for (i = 0; i < g_item_count; i++) {
        if (g_items[i].item == item) {
            return g_items[i].ability;
        }
    }
    return 0;
}

u32 bw_gimmick_ability_line(u32 ability, int language, const u16 *mon_tag, u32 tag_len,
                            u32 (*name)(u32 ability, u16 *out, u32 max), u16 *out, u32 max)
{
    static const char *const k_text[5] = { "@'s Ability became|#!", "Le talent de @|devient # !", "L'abilità di @|diventa #!",
                                           "Die Fähigkeit von @|ist jetzt #!", "¡La habilidad de @|ahora es #!" };

    return put_line(k_text[language == 3 ? 1 : language == 4 ? 2 : language == 5 ? 3 : language == 7 ? 4 : 0], mon_tag, tag_len, name,
                    ability, 0, out, 0, max);
}

u32 bw_gimmick_item_line(u32 item, u32 spare, int language, const u16 *mon_tag, u32 tag_len,
                         u32 (*type_name)(u32 type, u16 *out, u32 max), u16 *out, u32 max)
{
    u32 after = bw_gimmick_item_apply(item, spare), n = 0, lines = 0;
    int column = language == 3 ? 1 : language == 4 ? 2 : language == 5 ? 3 : language == 7 ? 4 : 0;
    const char *const *text = k_item_lines[column];

    if (after == spare) {
        return 0;
    }
    /* each change's line, a page each: the Tera type, the Dynamax level, Gigantamax */
    if (bw_gimmick_mon_tera(after) != bw_gimmick_mon_tera(spare)) {
        n = put_line(text[LINE_TERA], mon_tag, tag_len, type_name, (u32)bw_gimmick_mon_tera(after), 0, out, n, max);
        lines++;
    }
    if (bw_gimmick_mon_dynamax(after) != bw_gimmick_mon_dynamax(spare)) {
        u32 by = bw_gimmick_mon_dynamax(after) - bw_gimmick_mon_dynamax(spare);

        if (lines++ != 0) {
            n = put_page(out, n, max);
        }
        n = put_line(text[by == 1 ? LINE_DYNAMAX : LINE_DYNAMAX_MANY], mon_tag, tag_len, type_name, 0, by, out, n,
                     max);
    }
    if (bw_gimmick_mon_gmax(after) != bw_gimmick_mon_gmax(spare)) {
        if (lines++ != 0) {
            n = put_page(out, n, max);
        }
        n = put_line(text[bw_gimmick_mon_gmax(after) ? LINE_GMAX_ON : LINE_GMAX_OFF], mon_tag, tag_len, type_name, 0,
                     0, out, n, max);
    }
    return n;
}

/*
 * The battle lines (battle_gimmick.h): `@` the Pokemon's name (the tag
 * F000 0102, argument 0), `&` its species' name (F000 010C, argument 1),
 * `|` a line break.  The sentence is the later games' own; "the wild",
 * "the foe's" and their like are worded as this game words them.  `^` is
 * a new page.  Columns:
 * English, French, Italian, German, Spanish; rows: the player's own, a wild
 * one's, a foe's.
 */
extern int bw_mod_text_get(u32 archive, u32 file, u32 entry, u32 block, u16 *out, u32 max_units);
extern int bw_mod_text_set_for(const char *root, u32 archive, u32 file, u32 entry, u32 block, const u16 *units,
                               u32 count);
extern u32 bw_mod_text_language(void);

static const char *const k_battle_lines[5][BW_GIMMICK_LINE_COUNT][3] = {
    { { "@ has Mega Evolved|into Mega &!", "The wild @ has Mega Evolved|into Mega &!",
        "The foe's @ has Mega Evolved|into Mega &!" },
      { "@ surrounded itself|with its Z-Power!", "The wild @ surrounded itself|with its Z-Power!",
        "The foe's @ surrounded itself|with its Z-Power!" },
      { "@ unleashes its|full-force Z-Move!", "The wild @ unleashes its|full-force Z-Move!",
        "The foe's @ unleashes its|full-force Z-Move!" },
      { "The move was blocked|by the power of Dynamax!", "The move was blocked|by the power of Dynamax!",
        "The move was blocked|by the power of Dynamax!" },
      { "@ returned its decreased stats|to normal using its Z-Power!", "The wild @ returned its|decreased stats to normal^using its Z-Power!",
        "The foe's @ returned its|decreased stats to normal^using its Z-Power!" } },
    { { "@ méga-évolue|en Méga-& !", "Le @ sauvage méga-évolue|en Méga-& !", "Le @ ennemi méga-évolue|en Méga-& !" },
      { "@ déploie sa Force Z|comme une aura !", "Le @ sauvage déploie sa Force Z|comme une aura !",
        "Le @ ennemi déploie sa Force Z|comme une aura !" },
      { "@ déploie toute la puissance|de sa Force Z !", "Le @ sauvage déploie toute|la puissance de sa Force Z !",
        "Le @ ennemi déploie toute|la puissance de sa Force Z !" },
      { "La puissance du Dynamax|a bloqué l'attaque !", "La puissance du Dynamax|a bloqué l'attaque !",
        "La puissance du Dynamax|a bloqué l'attaque !" },
      { "@ utilise la Force Z pour|annuler ses baisses de stats !", "Le @ sauvage utilise la Force Z|pour annuler ses baisses de stats !",
        "Le @ ennemi utilise la Force Z|pour annuler ses baisses de stats !" } },
    { { "@ si evolve|in Mega&!", "@ selvatico si evolve|in Mega&!", "@ nemico si evolve|in Mega&!" },
      { "Il Potere Z circonda|@ come un'aura!", "Il Potere Z circonda @|selvatico come un'aura!",
        "Il Potere Z circonda @|nemico come un'aura!" },
      { "@ usa una mossa Z sprigionando|tutta la sua potenza!",
        "@ selvatico usa una mossa Z|sprigionando tutta la sua potenza!",
        "@ nemico usa una mossa Z|sprigionando tutta la sua potenza!" },
      { "La mossa è stata vanificata dalla|potenza del fenomeno Dynamax!", "La mossa è stata vanificata dalla|potenza del fenomeno Dynamax!",
        "La mossa è stata vanificata dalla|potenza del fenomeno Dynamax!" },
      { "Le statistiche di @ che erano|diminuite tornano alla normalità^grazie al Potere Z!", "Le statistiche di @ selvatico|che erano diminuite tornano^alla normalità grazie al Potere Z!",
        "Le statistiche di @ nemico|che erano diminuite tornano^alla normalità grazie al Potere Z!" } },
    { { "@ hat sich zu|Mega-& entwickelt!", "@ (Wild) hat sich zu|Mega-& entwickelt!",
        "@ (Gegner) hat sich zu|Mega-& entwickelt!" },
      { "@ hüllt sich|in Z-Kraft!", "@ (Wild) hüllt sich|in Z-Kraft!", "@ (Gegner) hüllt sich|in Z-Kraft!" },
      { "@ nimmt all seine Kraft zusammen|und setzt eine Z-Attacke ein!",
        "@ (Wild) nimmt all seine Kraft|zusammen und setzt eine Z-Attacke ein!",
        "@ (Gegner) nimmt all seine Kraft|zusammen und setzt eine Z-Attacke ein!" },
      { "Die Wirkung der Attacke wurde durch|die Dynamax-Energie blockiert!", "Die Wirkung der Attacke wurde durch|die Dynamax-Energie blockiert!",
        "Die Wirkung der Attacke wurde durch|die Dynamax-Energie blockiert!" },
      { "Gesenkte Statuswerte von @|wurden durch Z-Kraft zurückgesetzt!", "Gesenkte Statuswerte von|@ (Wild) wurden durch^Z-Kraft zurückgesetzt!",
        "Gesenkte Statuswerte von|@ (Gegner) wurden durch^Z-Kraft zurückgesetzt!" } },
    { { "¡@ ha evolucionado|a Mega-&!", "¡El @ salvaje ha evolucionado|a Mega-&!",
        "¡El @ enemigo ha evolucionado|a Mega-&!" },
      { "¡@ se envuelve en|un halo de Poder Z!", "¡El @ salvaje se envuelve en|un halo de Poder Z!",
        "¡El @ enemigo se envuelve en|un halo de Poder Z!" },
      { "¡@ despliega toda su fuerza|para ejecutar un movimiento Z!",
        "¡El @ salvaje despliega toda su fuerza|para ejecutar un movimiento Z!",
        "¡El @ enemigo despliega toda su fuerza|para ejecutar un movimiento Z!" },
      { "¡La energía Dinamax ha|bloqueado el movimiento!", "¡La energía Dinamax ha|bloqueado el movimiento!",
        "¡La energía Dinamax ha|bloqueado el movimiento!" },
      { "¡Las características de @ que|habían bajado han vuelto a sus^valores originales|gracias al Poder Z!",
        "¡Las características del|@ salvaje que habían bajado^han vuelto a sus valores|originales gracias al Poder Z!",
        "¡Las características del|@ enemigo que habían bajado^han vuelto a sus valores|originales gracias al Poder Z!" } },
};

static u8 g_battle_line_ok[BW_GIMMICK_LINE_COUNT];

static u32 battle_line_units(const char *s, u16 *out, u32 max)
{
    const unsigned char *p = (const unsigned char *)s;
    u32 n = 0;

    while (*p != '\0' && n + 4 <= max) {
        if (*p == '@' || *p == '&') {
            out[n++] = TEXT_TAG;
            out[n++] = *p == '@' ? 0x0102 : 0x010C;     /* the Pokemon's name, its species' name */
            out[n++] = 0x0001;
            out[n++] = *p == '@' ? 0x0000 : 0x0001;     /* the message's argument 0 or 1 */
            p++;
        } else if (*p == '|') {
            out[n++] = TEXT_NEW_LINE;
            p++;
        } else if (*p == '^') {
            n = put_page(out, n, max);
            p++;
        } else if (*p < 0x80) {
            out[n++] = *p++;
        } else if ((*p & 0xE0) == 0xC0 && (p[1] & 0xC0) == 0x80) {
            out[n++] = (u16)(((p[0] & 0x1F) << 6) | (p[1] & 0x3F));
            p += 2;
        } else {
            p++;
        }
    }
    return n;
}

/* One row of a line: a mod's own stays, else the port's is written (its
 * own line, the root ""). */
static int add_battle_row(u32 row, const char *text)
{
    u16 units[192];     /* (the longest line, the Spanish reset line, is about 120 units) */
    u32 n;

    if (bw_mod_text_get(2, BW_GIMMICK_LINE_BANK, row, 0, units, 192) > 0) {
        return 1;
    }
    n = battle_line_units(text, units, 192);
    return bw_mod_text_set_for("", 2, BW_GIMMICK_LINE_BANK, row, 0, units, n) == 0;
}

/* The lines of the kinds some mod's table turns on. */
static void add_battle_lines(void)
{
    u32 lang = bw_mod_text_language();
    int column = lang == 3 ? 1 : lang == 4 ? 2 : lang == 5 ? 3 : lang == 7 ? 4 : 0;
    const char *const (*text)[3] = k_battle_lines[column];
    /* the pair's rows of the Mega line: the two names are one Pokemon's */
    static const u8 k_mega_rows[7] = { 0, 0, 0, 1, 1, 2, 2 };
    int ok;
    u32 i;

    memset(g_battle_line_ok, 0, sizeof g_battle_line_ok);
    if (g_megas.count != 0) {
        ok = 1;
        for (i = 0; i < 7u; i++) {
            ok &= add_battle_row(BW_GIMMICK_ROW_MEGA + i, text[BW_GIMMICK_LINE_MEGA][k_mega_rows[i]]);
        }
        g_battle_line_ok[BW_GIMMICK_LINE_MEGA] = (u8)ok;
    }
    if (g_zs.count != 0) {
        ok = 1;
        for (i = 0; i < 3u; i++) {
            ok &= add_battle_row(BW_GIMMICK_ROW_Z_POWER + i, text[BW_GIMMICK_LINE_Z_POWER][i]);
        }
        g_battle_line_ok[BW_GIMMICK_LINE_Z_POWER] = (u8)ok;
        ok = 1;
        for (i = 0; i < 3u; i++) {
            ok &= add_battle_row(BW_GIMMICK_ROW_Z_MOVE + i, text[BW_GIMMICK_LINE_Z_MOVE][i]);
        }
        g_battle_line_ok[BW_GIMMICK_LINE_Z_MOVE] = (u8)ok;
        ok = 1;
        for (i = 0; i < 3u; i++) {
            ok &= add_battle_row(BW_GIMMICK_ROW_Z_RESET + i, text[BW_GIMMICK_LINE_Z_RESET][i]);
        }
        g_battle_line_ok[BW_GIMMICK_LINE_Z_RESET] = (u8)ok;
    }
    if (bw_gimmick_dynamax_on()) {
        ok = 1;
        for (i = 0; i < 3u; i++) {
            ok &= add_battle_row(BW_GIMMICK_ROW_DYN_BLOCK + i, text[BW_GIMMICK_LINE_DYN_BLOCK][i]);
        }
        g_battle_line_ok[BW_GIMMICK_LINE_DYN_BLOCK] = (u8)ok;
    }
}

u32 bw_gimmick_battle_line(int which)
{
    static const u16 k_rows[BW_GIMMICK_LINE_COUNT] = { BW_GIMMICK_ROW_MEGA, BW_GIMMICK_ROW_Z_POWER,
                                                       BW_GIMMICK_ROW_Z_MOVE, BW_GIMMICK_ROW_DYN_BLOCK,
                                                       BW_GIMMICK_ROW_Z_RESET };

    return which >= 0 && which < BW_GIMMICK_LINE_COUNT && g_battle_line_ok[which] ? k_rows[which] : 0u;
}

/*
 * Dynamax's immunities by move: the later games' list, as far as this game
 * has the moves.  The game's move categories: 9 a one-hit KO move, 12 a
 * status move that forces a switch (Roar, Whirlwind).
 */
#define MOVE_LOW_KICK       67
#define MOVE_SKILL_SWAP     285
#define MOVE_GRASS_KNOT     447
#define MOVE_HEAVY_SLAM     484
#define MOVE_ENTRAINMENT    494
#define MOVE_HEAT_CRASH     535
#define MOVE_CATEGORY_OHKO          9
#define MOVE_CATEGORY_FORCE_SWITCH  12
#define SICK_TORMENT        0x0C
#define SICK_DISABLE        0x0D
#define SICK_ENCORE         0x17

extern int bw_bh_move_in(int move, const u16 *list, int count);

int bw_gimmick_dyn_blocks(u32 move, u32 category)
{
    static const u16 k_weight[4] = { MOVE_LOW_KICK, MOVE_GRASS_KNOT, MOVE_HEAVY_SLAM, MOVE_HEAT_CRASH };
    static const u16 k_ability[2] = { MOVE_SKILL_SWAP, MOVE_ENTRAINMENT };

    if (category == MOVE_CATEGORY_OHKO) {
        return BW_GIMMICK_DYN_UNAFFECTED;
    }
    if (category == MOVE_CATEGORY_FORCE_SWITCH || bw_bh_move_in((int)move, k_weight, 4)) {
        return BW_GIMMICK_DYN_BLOCKED;
    }
    if (bw_bh_move_in((int)move, k_ability, 2)) {
        return BW_GIMMICK_DYN_FAILED;
    }
    return BW_GIMMICK_DYN_PASS;
}

int bw_gimmick_dyn_no_sick(u32 sickId)
{
    return sickId == SICK_TORMENT || sickId == SICK_DISABLE || sickId == SICK_ENCORE;
}

void bw_gimmick_load(void)
{
    u32 m;

    g_megas.count = 0;
    g_zs.count = 0;
    g_maxes.count = 0;
    g_teras.count = 0;
    memset(g_look, 0, sizeof g_look);
    g_tera_on = 0;
    g_item_count = 0;
    for (m = 0; m < bw_mod_count(); m++) {
        load_items(bw_mod_root_at(m));
        (void)load_table(bw_mod_root_at(m), "mega.txt", &g_megas, BW_GIMMICK_MEGA, parse_mega);
        (void)load_table(bw_mod_root_at(m), "z_moves.txt", &g_zs, BW_GIMMICK_Z, parse_z);
        (void)load_table(bw_mod_root_at(m), "max_moves.txt", &g_maxes, BW_GIMMICK_DYNAMAX, parse_max);
        g_tera_on |= load_table(bw_mod_root_at(m), "tera.txt", &g_teras, BW_GIMMICK_TERA, parse_tera);
    }
    add_battle_lines();
}

/* The mega.txt line of a Pokemon, or NULL. */
static const Line *mega_line(u32 species, u32 form, u32 item, const u16 *moves, u32 count)
{
    u32 i, k;

    for (i = 0; i < g_megas.count; i++) {
        const Line *m = &g_megas.rows[i];

        if (m->species != species || (m->form != ANY_FORM && m->form != form) || m->target == form) {
            continue;
        }
        if (m->item != 0 && m->item == item) {
            return m;
        }
        if (m->move != 0) {
            for (k = 0; k < count; k++) {
                if (moves[k] == m->move) {
                    return m;
                }
            }
        }
    }
    return NULL;
}

int bw_gimmick_mega_form(u32 species, u32 form, u32 item, const u16 *moves, u32 count)
{
    const Line *m = mega_line(species, form, item, moves, count);

    return m != NULL ? m->target : -1;
}

u32 bw_gimmick_mega_anim(u32 species, u32 form, u32 item, const u16 *moves, u32 count)
{
    const Line *m = mega_line(species, form, item, moves, count);

    return m != NULL && m->anim != 0 ? m->anim : g_look[BW_GIMMICK_MEGA].anim;
}

int bw_gimmick_is_battle_form(u32 species, u32 form)
{
    u32 i;

    for (i = 0; i < g_megas.count; i++) {
        if (g_megas.rows[i].species == species && g_megas.rows[i].target == form) {
            return 1;
        }
    }
    return 0;
}

/* The z_moves.txt line of a Pokemon's move, or NULL: a species line first,
 * then a type line (a type line takes damaging moves only). */
static const Line *z_line(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging)
{
    u32 i, pass;

    for (pass = 0; pass < 2 && item != 0 && move != 0; pass++) {
        for (i = 0; i < g_zs.count; i++) {
            const Line *z = &g_zs.rows[i];

            if (z->item != item) {
                continue;
            }
            if (pass == 0 && !z->by_type && z->species == species && (z->form == ANY_FORM || z->form == form) &&
                z->move == move) {
                return z;
            }
            if (pass == 1 && z->by_type == 1 && damaging && z->type == type) {
                return z;
            }
        }
    }
    return NULL;
}

u32 bw_gimmick_z_anim_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging)
{
    const Line *z = z_line(species, form, item, move, type, damaging);

    return z != NULL && z->anim != 0 ? z->anim : g_look[BW_GIMMICK_Z].anim;
}

u32 bw_gimmick_z_for(u32 species, u32 form, u32 item, u32 move, u32 type, int damaging, u32 *power)
{
    const Line *z = z_line(species, form, item, move, type, damaging);

    if (power != NULL) {
        *power = 0;
    }
    if (item == 0 || move == 0) {
        return 0;
    }
    if (z != NULL) {
        if (power != NULL) {
            *power = z->power;
        }
        return z->zmove;
    }
    /* a status move with its type's Z-Crystal: the move itself, with its Z-Power effect */
    if (!damaging && bw_gimmick_z_status(item, type)) {
        return move;
    }
    return 0;
}

/* The Z-Power effect of this game's status moves: move, effect, stat,
 * stages, by move number. */
enum { Z_BOOST = BW_Z_BOOST, Z_ALL = BW_Z_ALL, Z_CRIT = BW_Z_CRIT, Z_RESET = BW_Z_RESET, Z_HEAL = BW_Z_HEAL,
       Z_HEAL_NEXT = BW_Z_HEAL_NEXT, Z_CENTER = BW_Z_CENTER, Z_CURSE = BW_Z_CURSE };

static const struct { u16 move; u8 effect, stat, stages; } k_z_status[] = {
/* (made by E:/dev/research/gimmick/gen_zstatus.py from the later games' list: 190 moves) */
    {  14, Z_RESET, 0, 0 },       /* Swords Dance */
    {  18, Z_BOOST, 4, 1 },       /* Whirlwind */
    {  28, Z_BOOST, 7, 1 },       /* Sand-Attack */
    {  39, Z_BOOST, 1, 1 },       /* Tail Whip */
    {  43, Z_BOOST, 1, 1 },       /* Leer */
    {  45, Z_BOOST, 2, 1 },       /* Growl */
    {  46, Z_BOOST, 2, 1 },       /* Roar */
    {  47, Z_BOOST, 5, 1 },       /* Sing */
    {  48, Z_BOOST, 5, 1 },       /* Supersonic */
    {  50, Z_RESET, 0, 0 },       /* Disable */
    {  54, Z_HEAL, 0, 0 },        /* Mist */
    {  73, Z_RESET, 0, 0 },       /* Leech Seed */
    {  74, Z_BOOST, 3, 1 },       /* Growth */
    {  77, Z_BOOST, 2, 1 },       /* PoisonPowder */
    {  78, Z_BOOST, 4, 1 },       /* Stun Spore */
    {  79, Z_BOOST, 5, 1 },       /* Sleep Powder */
    {  81, Z_BOOST, 5, 1 },       /* String Shot */
    {  86, Z_BOOST, 4, 1 },       /* Thunder Wave */
    {  92, Z_BOOST, 2, 1 },       /* Toxic */
    {  95, Z_BOOST, 5, 1 },       /* Hypnosis */
    {  96, Z_BOOST, 1, 1 },       /* Meditate */
    {  97, Z_RESET, 0, 0 },       /* Agility */
    { 100, Z_HEAL, 0, 0 },        /* Teleport */
    { 102, Z_BOOST, 6, 1 },       /* Mimic */
    { 103, Z_BOOST, 1, 1 },       /* Screech */
    { 104, Z_RESET, 0, 0 },       /* Double Team */
    { 105, Z_RESET, 0, 0 },       /* Recover */
    { 106, Z_BOOST, 2, 1 },       /* Harden */
    { 107, Z_RESET, 0, 0 },       /* Minimize */
    { 108, Z_BOOST, 7, 1 },       /* SmokeScreen */
    { 109, Z_BOOST, 3, 1 },       /* Confuse Ray */
    { 110, Z_BOOST, 2, 1 },       /* Withdraw */
    { 111, Z_BOOST, 6, 1 },       /* Defense Curl */
    { 112, Z_RESET, 0, 0 },       /* Barrier */
    { 113, Z_BOOST, 4, 1 },       /* Light Screen */
    { 114, Z_HEAL, 0, 0 },        /* Haze */
    { 115, Z_BOOST, 2, 1 },       /* Reflect */
    { 116, Z_BOOST, 6, 1 },       /* Focus Energy */
    { 119, Z_BOOST, 1, 2 },       /* Mirror Move */
    { 133, Z_RESET, 0, 0 },       /* Amnesia */
    { 134, Z_BOOST, 7, 1 },       /* Kinesis */
    { 135, Z_RESET, 0, 0 },       /* Softboiled */
    { 137, Z_BOOST, 4, 1 },       /* Glare */
    { 139, Z_BOOST, 2, 1 },       /* Poison Gas */
    { 142, Z_BOOST, 5, 1 },       /* Lovely Kiss */
    { 144, Z_HEAL, 0, 0 },        /* Transform */
    { 147, Z_RESET, 0, 0 },       /* Spore */
    { 148, Z_BOOST, 7, 1 },       /* Flash */
    { 150, Z_BOOST, 1, 3 },       /* Splash */
    { 151, Z_RESET, 0, 0 },       /* Acid Armor */
    { 156, Z_RESET, 0, 0 },       /* Rest */
    { 159, Z_BOOST, 1, 1 },       /* Sharpen */
    { 160, Z_ALL, 0, 1 },         /* Conversion */
    { 164, Z_RESET, 0, 0 },       /* Substitute */
    { 166, Z_ALL, 0, 1 },         /* Sketch */
    { 169, Z_BOOST, 2, 1 },       /* Spider Web */
    { 170, Z_BOOST, 3, 1 },       /* Mind Reader */
    { 171, Z_BOOST, 3, 1 },       /* Nightmare */
    { 174, Z_CURSE, 0, 0 },       /* Curse */
    { 176, Z_HEAL, 0, 0 },        /* Conversion 2 */
    { 178, Z_RESET, 0, 0 },       /* Cotton Spore */
    { 180, Z_HEAL, 0, 0 },        /* Spite */
    { 182, Z_RESET, 0, 0 },       /* Protect */
    { 184, Z_BOOST, 5, 1 },       /* Scary Face */
    { 186, Z_BOOST, 3, 1 },       /* Sweet Kiss */
    { 187, Z_HEAL, 0, 0 },        /* Belly Drum */
    { 191, Z_BOOST, 2, 1 },       /* Spikes */
    { 193, Z_CRIT, 0, 0 },        /* Foresight */
    { 194, Z_CENTER, 0, 0 },      /* Destiny Bond */
    { 195, Z_RESET, 0, 0 },       /* Perish Song */
    { 197, Z_BOOST, 7, 1 },       /* Detect */
    { 199, Z_BOOST, 5, 1 },       /* Lock-On */
    { 201, Z_BOOST, 5, 1 },       /* Sandstorm */
    { 203, Z_RESET, 0, 0 },       /* Endure */
    { 204, Z_BOOST, 2, 1 },       /* Charm */
    { 207, Z_RESET, 0, 0 },       /* Swagger */
    { 208, Z_RESET, 0, 0 },       /* Milk Drink */
    { 212, Z_BOOST, 4, 1 },       /* Mean Look */
    { 213, Z_RESET, 0, 0 },       /* Attract */
    { 214, Z_CRIT, 0, 0 },        /* Sleep Talk */
    { 215, Z_HEAL, 0, 0 },        /* Heal Bell */
    { 219, Z_BOOST, 5, 1 },       /* Safeguard */
    { 220, Z_BOOST, 2, 1 },       /* Pain Split */
    { 226, Z_RESET, 0, 0 },       /* Baton Pass */
    { 227, Z_BOOST, 5, 1 },       /* Encore */
    { 230, Z_BOOST, 6, 1 },       /* Sweet Scent */
    { 234, Z_RESET, 0, 0 },       /* Morning Sun */
    { 235, Z_RESET, 0, 0 },       /* Synthesis */
    { 236, Z_RESET, 0, 0 },       /* Moonlight */
    { 240, Z_BOOST, 5, 1 },       /* Rain Dance */
    { 241, Z_BOOST, 5, 1 },       /* Sunny Day */
    { 244, Z_HEAL, 0, 0 },        /* Psych Up */
    { 254, Z_HEAL, 0, 0 },        /* Stockpile */
    { 256, Z_RESET, 0, 0 },       /* Swallow */
    { 258, Z_BOOST, 5, 1 },       /* Hail */
    { 259, Z_BOOST, 2, 1 },       /* Torment */
    { 260, Z_BOOST, 4, 1 },       /* Flatter */
    { 261, Z_BOOST, 1, 1 },       /* Will-O-Wisp */
    { 262, Z_HEAL_NEXT, 0, 0 },   /* Memento */
    { 266, Z_RESET, 0, 0 },       /* Follow Me */
    { 268, Z_BOOST, 4, 1 },       /* Charge */
    { 269, Z_BOOST, 1, 1 },       /* Taunt */
    { 270, Z_RESET, 0, 0 },       /* Helping Hand */
    { 271, Z_BOOST, 5, 2 },       /* Trick */
    { 272, Z_BOOST, 5, 1 },       /* Role Play */
    { 273, Z_BOOST, 4, 1 },       /* Wish */
    { 275, Z_BOOST, 4, 1 },       /* Ingrain */
    { 277, Z_BOOST, 4, 2 },       /* Magic Coat */
    { 278, Z_BOOST, 5, 2 },       /* Recycle */
    { 281, Z_BOOST, 5, 1 },       /* Yawn */
    { 285, Z_BOOST, 5, 1 },       /* Skill Swap */
    { 286, Z_BOOST, 4, 2 },       /* Imprison */
    { 287, Z_HEAL, 0, 0 },        /* Refresh */
    { 288, Z_CENTER, 0, 0 },      /* Grudge */
    { 289, Z_BOOST, 5, 2 },       /* Snatch */
    { 293, Z_BOOST, 7, 1 },       /* Camouflage */
    { 294, Z_RESET, 0, 0 },       /* Tail Glow */
    { 297, Z_BOOST, 2, 1 },       /* FeatherDance */
    { 298, Z_BOOST, 3, 1 },       /* Teeter Dance */
    { 300, Z_BOOST, 4, 1 },       /* Mud Sport */
    { 303, Z_RESET, 0, 0 },       /* Slack Off */
    { 312, Z_HEAL, 0, 0 },        /* Aromatherapy */
    { 313, Z_BOOST, 3, 1 },       /* Fake Tears */
    { 316, Z_BOOST, 1, 1 },       /* Odor Sleuth */
    { 319, Z_BOOST, 3, 1 },       /* Metal Sound */
    { 320, Z_BOOST, 5, 1 },       /* GrassWhistle */
    { 321, Z_BOOST, 2, 1 },       /* Tickle */
    { 322, Z_BOOST, 4, 1 },       /* Cosmic Power */
    { 334, Z_RESET, 0, 0 },       /* Iron Defense */
    { 335, Z_BOOST, 2, 1 },       /* Block */
    { 336, Z_BOOST, 1, 1 },       /* Howl */
    { 339, Z_BOOST, 1, 1 },       /* Bulk Up */
    { 346, Z_BOOST, 4, 1 },       /* Water Sport */
    { 347, Z_RESET, 0, 0 },       /* Calm Mind */
    { 349, Z_RESET, 0, 0 },       /* Dragon Dance */
    { 355, Z_RESET, 0, 0 },       /* Roost */
    { 356, Z_BOOST, 3, 1 },       /* Gravity */
    { 357, Z_BOOST, 3, 1 },       /* Miracle Eye */
    { 366, Z_CRIT, 0, 0 },        /* Tailwind */
    { 367, Z_CRIT, 0, 0 },        /* Acupressure */
    { 373, Z_BOOST, 3, 1 },       /* Embargo */
    { 375, Z_BOOST, 3, 2 },       /* Psycho Shift */
    { 377, Z_BOOST, 3, 2 },       /* Heal Block */
    { 379, Z_BOOST, 1, 1 },       /* Power Trick */
    { 380, Z_BOOST, 5, 1 },       /* Gastro Acid */
    { 381, Z_BOOST, 7, 1 },       /* Lucky Chant */
    { 382, Z_BOOST, 5, 2 },       /* Me First */
    { 383, Z_BOOST, 6, 1 },       /* Copycat */
    { 384, Z_BOOST, 5, 1 },       /* Power Swap */
    { 385, Z_BOOST, 5, 1 },       /* Guard Swap */
    { 388, Z_BOOST, 5, 1 },       /* Worry Seed */
    { 390, Z_BOOST, 2, 1 },       /* Toxic Spikes */
    { 391, Z_CRIT, 0, 0 },        /* Heart Swap */
    { 392, Z_BOOST, 2, 1 },       /* Aqua Ring */
    { 393, Z_BOOST, 7, 1 },       /* Magnet Rise */
    { 397, Z_RESET, 0, 0 },       /* Rock Polish */
    { 415, Z_BOOST, 5, 2 },       /* Switcheroo */
    { 417, Z_RESET, 0, 0 },       /* Nasty Plot */
    { 432, Z_BOOST, 6, 1 },       /* Defog */
    { 433, Z_BOOST, 6, 1 },       /* Trick Room */
    { 445, Z_BOOST, 4, 2 },       /* Captivate */
    { 446, Z_BOOST, 2, 1 },       /* Stealth Rock */
    { 455, Z_BOOST, 2, 1 },       /* Defend Order */
    { 456, Z_RESET, 0, 0 },       /* Heal Order */
    { 464, Z_RESET, 0, 0 },       /* Dark Void */
    { 468, Z_BOOST, 1, 1 },       /* Hone Claws */
    { 469, Z_BOOST, 2, 1 },       /* Wide Guard */
    { 470, Z_BOOST, 5, 1 },       /* Guard Split */
    { 471, Z_BOOST, 5, 1 },       /* Power Split */
    { 472, Z_BOOST, 4, 1 },       /* Wonder Room */
    { 475, Z_RESET, 0, 0 },       /* Autotomize */
    { 476, Z_RESET, 0, 0 },       /* Rage Powder */
    { 477, Z_BOOST, 3, 1 },       /* Telekinesis */
    { 478, Z_BOOST, 4, 1 },       /* Magic Room */
    { 483, Z_RESET, 0, 0 },       /* Quiver Dance */
    { 487, Z_BOOST, 3, 1 },       /* Soak */
    { 489, Z_RESET, 0, 0 },       /* Coil */
    { 493, Z_BOOST, 3, 1 },       /* Simple Beam */
    { 494, Z_BOOST, 4, 1 },       /* Entrainment */
    { 495, Z_BOOST, 5, 1 },       /* After You */
    { 501, Z_BOOST, 2, 1 },       /* Quick Guard */
    { 502, Z_BOOST, 5, 2 },       /* Ally Switch */
    { 504, Z_RESET, 0, 0 },       /* Shell Smash */
    { 505, Z_RESET, 0, 0 },       /* Heal Pulse */
    { 508, Z_RESET, 0, 0 },       /* Shift Gear */
    { 511, Z_BOOST, 5, 1 },       /* Quash */
    { 513, Z_BOOST, 3, 1 },       /* Reflect Type */
    { 516, Z_BOOST, 5, 2 },       /* Bestow */
    { 526, Z_BOOST, 1, 1 },       /* Work Up */
    { 538, Z_RESET, 0, 0 },       /* Cotton Guard */
};

int bw_gimmick_z_status(u32 item, u32 type)
{
    u32 i;

    if (item == 0) {
        return 0;
    }
    for (i = 0; i < g_zs.count; i++) {
        if (g_zs.rows[i].by_type == 1 && g_zs.rows[i].item == item && g_zs.rows[i].type == type) {
            return 1;
        }
    }
    return 0;
}

int bw_gimmick_z_effect(u32 move, u32 *stat, u32 *stages)
{
    u32 i, lo = 0, hi = sizeof k_z_status / sizeof k_z_status[0];

    *stat = 0;
    *stages = 0;
    /* a mod's line, the last one read first */
    for (i = g_zs.count; i-- > 0;) {
        const Line *z = &g_zs.rows[i];

        if (z->by_type == BY_STATUS && z->move == move) {
            *stat = z->type;
            *stages = z->power;
            return z->target;
        }
    }
    while (lo < hi) {
        u32 mid = (lo + hi) / 2;

        if (k_z_status[mid].move == move) {
            *stat = k_z_status[mid].stat;
            *stages = k_z_status[mid].stages;
            return k_z_status[mid].effect;
        }
        if (k_z_status[mid].move < move) {
            lo = mid + 1;
        } else {
            hi = mid;
        }
    }
    return BW_Z_NONE;
}

/* ------------------------------------------------------------------ */
/* The per-Pokemon data (the spare word)                               */
/* ------------------------------------------------------------------ */

int bw_gimmick_mon_tera(u32 spare)
{
    u32 t = (spare >> 8) & 31u;

    return t == 0 ? -1 : (int)(t - 1);
}

u32 bw_gimmick_dynamax_mult(u32 spare)
{
    u32 level = (spare >> 13) & 15u;

    if (level > 10) {
        level = 10;
    }
    return 4096u * (150u + 5u * level) / 100u;
}

int bw_gimmick_mon_gmax(u32 spare)
{
    return (int)((spare >> 17) & 1u);
}

u32 bw_gimmick_mon_dynamax(u32 spare)
{
    u32 level = (spare >> 13) & 15u;

    return level > 10 ? 10 : level;
}

int bw_gimmick_mon_allows(u32 spare, u32 kind)
{
    return kind >= 1 && kind <= 14 && ((spare >> (17 + kind)) & 1u);
}

u32 bw_gimmick_spare_set_tera(u32 spare, u32 type)
{
    return (spare & ~(31u << 8)) | (((type + 1u) & 31u) << 8);
}

u32 bw_gimmick_spare_set_dynamax(u32 spare, u32 level)
{
    return (spare & ~(15u << 13)) | ((level > 10 ? 10u : level) << 13);
}

u32 bw_gimmick_spare_set_gmax(u32 spare, int on)
{
    return (spare & ~(1u << 17)) | ((on ? 1u : 0u) << 17);
}

u32 bw_gimmick_spare_set_allowed(u32 spare, u32 allowed)
{
    return (spare & 0x0003FFFFu) | ((allowed & 0x3FFFu) << 18);
}

int bw_gimmick_tera_on(void)
{
    return g_tera_on;
}

/* The line of a species (and form) in tera.txt, or a species line of max_moves.txt, or NULL. */
static const Line *species_line(const Table *t, u32 species, u32 form)
{
    u32 i;

    for (i = 0; i < t->count; i++) {
        const Line *x = &t->rows[i];

        if (x->by_type == 0 && x->species == species && (x->form == ANY_FORM || x->form == form)) {
            return x;
        }
    }
    return NULL;
}

u32 bw_gimmick_tera_type(u32 species, u32 form, u32 firstType)
{
    const Line *t = species_line(&g_teras, species, form);

    return t != NULL ? t->type : firstType;
}

u32 bw_gimmick_tera_anim(u32 species, u32 form)
{
    const Line *t = species_line(&g_teras, species, form);

    return t != NULL && t->anim != 0 ? t->anim : g_look[BW_GIMMICK_TERA].anim;
}

u32 bw_gimmick_max_look(u32 species, u32 form, int gmax, int which)
{
    const Line *x = gmax ? species_line(&g_maxes, species, form) : NULL;
    const Look *kind = &g_look[BW_GIMMICK_DYNAMAX];

    switch (which) {
    case BW_GIMMICK_LOOK_ANIM:
        return x != NULL && x->anim != 0 ? x->anim : kind->anim;
    case BW_GIMMICK_LOOK_ANIM_END:
        return x != NULL && x->anim_end != 0 ? x->anim_end : kind->anim_end;
    default:
        return x != NULL && x->size != 0 ? x->size : kind->size;
    }
}

int bw_gimmick_dynamax_on(void)
{
    u32 i;

    for (i = 0; i < g_maxes.count; i++) {
        if (g_maxes.rows[i].by_type == 1) {
            return 1;
        }
    }
    return 0;
}

u32 bw_gimmick_gmax_form(u32 species, u32 form)
{
    const Line *x = species_line(&g_maxes, species, form);

    return x != NULL ? x->gmax : 0;
}

u32 bw_gimmick_max_for(u32 species, u32 form, int gmax, u32 type, int damaging)
{
    u32 i;

    if (!damaging) {
        for (i = 0; i < g_maxes.count; i++) {
            if (g_maxes.rows[i].by_type == BY_GUARD) {
                return g_maxes.rows[i].move;
            }
        }
        return 0;
    }
    if (gmax) {
        for (i = 0; i < g_maxes.count; i++) {
            const Line *x = &g_maxes.rows[i];

            if (x->by_type == 0 && x->species == species && (x->form == ANY_FORM || x->form == form) &&
                x->type == type) {
                return x->move;
            }
        }
    }
    for (i = 0; i < g_maxes.count; i++) {
        if (g_maxes.rows[i].by_type == 1 && g_maxes.rows[i].type == type) {
            return g_maxes.rows[i].move;
        }
    }
    return 0;
}

/* The later games' Max Move power from the base move's (Fighting and Poison
 * moves have a table of their own). */
u32 bw_gimmick_max_power(u32 base, int low)
{
    static const struct { u16 upto, power, low; } table[] = {
        { 40, 90, 70 }, { 50, 100, 75 }, { 60, 110, 80 }, { 70, 120, 85 }, { 100, 130, 90 }, { 140, 140, 95 },
    };
    u32 i;

    if (base <= 1) {
        return low ? 70 : 90;   /* (a move whose power the game works out: the first row) */
    }
    for (i = 0; i < sizeof table / sizeof table[0]; i++) {
        if (base <= table[i].upto) {
            return low ? table[i].low : table[i].power;
        }
    }
    return low ? 100 : 150;
}

/* The later games' Z-Move power from the base move's. */
u32 bw_gimmick_z_power(u32 base)
{
    static const struct { u16 upto, power; } table[] = {
        { 55, 100 }, { 65, 120 }, { 75, 140 }, { 85, 160 }, { 95, 175 }, { 100, 180 },
        { 110, 185 }, { 125, 190 }, { 130, 195 },
    };
    u32 i;

    if (base <= 1) {
        return 100;         /* (a move whose power the game works out: the table's first row) */
    }
    for (i = 0; i < sizeof table / sizeof table[0]; i++) {
        if (base <= table[i].upto) {
            return table[i].power;
        }
    }
    return 200;
}

/* ------------------------------------------------------------------ */
/* The battle's state                                                  */
/* ------------------------------------------------------------------ */

/* The kinds each trainer used (the server's record) and sent (the
 * client's), one bit a kind. */
static u32 g_used[BW_GIMMICK_CLIENTS][BW_GIMMICK_KINDS / 32];
static u32 g_sent[BW_GIMMICK_CLIENTS][BW_GIMMICK_KINDS / 32];

/* The kept forms: up to six copies of each Pokemon (the server's and the
 * clients'). */
#define KEEP_COPIES 6

typedef struct Keep {
    const void *poke;
    u16 form;
    u16 ability;
} Keep;

static Keep g_keep[BW_GIMMICK_POKES][KEEP_COPIES];

/* The move screen's choice per battle Pokemon (bw_gimmick_ui_set). */
static u32 g_ui[BW_GIMMICK_POKES];

/* A Z-Move's turn per battle Pokemon: noted by the step (pending), taken by
 * the move's turn (active), its power read while it runs. */
typedef struct ZTurn {
    u16 zmove;
    u16 power;
    u8  pending;
    u8  active;
    u16 anim;           /* its start animation, 0 none */
} ZTurn;

static ZTurn g_z[BW_GIMMICK_POKES];

/* Dynamax: each copy's scaled HP (its max HP before, the ratio in 4096ths),
 * and the turns left of each Pokemon's (the server's count). */
typedef struct Dyn {
    const void *poke;
    u16 base_max;
    u16 mult;
    u8  server;
} Dyn;

static Dyn g_dyn[BW_GIMMICK_POKES][KEEP_COPIES];

/* Terastallization on each copy: the Tera type and the types before. */
typedef struct Tera {
    const void *poke;
    u8 type, orig1, orig2;
} Tera;

/* The size a client's copy is shown at (4096ths, 0 its own), bw_gimmick_size_set. */
typedef struct Size {
    const void *poke;
    u32 size;
} Size;

static Size g_size[BW_GIMMICK_POKES];
static void *g_size_main, *g_size_side; /* bw_gimmick_size_battle_set */
static int (*g_change)(void);           /* bw_gimmick_change_set */

static Tera g_tera[BW_GIMMICK_POKES][KEEP_COPIES];

/* Gigantamax: the form each Pokemon goes back to, +1 (0 none). */
static u16 g_gmax_base[BW_GIMMICK_POKES];
static u8 g_dyn_turns[BW_GIMMICK_POKES];
static void *g_flow;

/* Test switch EIDOS_GIMMICK_LOG=1: the kept forms to the log. */
static int gimmick_log(void)
{
    static int on = -1;

    if (on < 0) {
        const char *s = getenv("EIDOS_GIMMICK_LOG");

        on = s != NULL && s[0] == '1';
    }
    return on;
}

void bw_gimmick_battle_reset(void)
{
    memset(g_used, 0, sizeof g_used);
    memset(g_sent, 0, sizeof g_sent);
    memset(g_keep, 0, sizeof g_keep);
    memset(g_ui, 0, sizeof g_ui);
    memset(g_z, 0, sizeof g_z);
    memset(g_dyn, 0, sizeof g_dyn);
    memset(g_dyn_turns, 0, sizeof g_dyn_turns);
    memset(g_size, 0, sizeof g_size);
    g_size_main = g_size_side = NULL;
    g_change = NULL;
    memset(g_tera, 0, sizeof g_tera);
    memset(g_gmax_base, 0, sizeof g_gmax_base);
    g_flow = NULL;
}

void bw_gimmick_gmax_set(int pokeId, int baseForm)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_gmax_base[pokeId] = (u16)(baseForm < 0 ? 0 : baseForm + 1);
    }
}

int bw_gimmick_gmax_base(int pokeId)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || g_gmax_base[pokeId] == 0) {
        return -1;
    }
    return g_gmax_base[pokeId] - 1;
}

void bw_gimmick_tera_set(int pokeId, const void *poke, u32 type, u32 orig1, u32 orig2)
{
    int i, slot = -1;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_tera[pokeId][i].poke == poke) {
            slot = i;
            break;
        }
        if (slot < 0 && g_tera[pokeId][i].poke == NULL) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = 0;
    }
    g_tera[pokeId][slot].poke = poke;
    g_tera[pokeId][slot].type = (u8)type;
    g_tera[pokeId][slot].orig1 = (u8)orig1;
    g_tera[pokeId][slot].orig2 = (u8)orig2;
    if (gimmick_log()) {
        fprintf(stderr, "eidos: gimmick: Pokemon %d (copy %p) Tera type %u (was %u/%u)\n", pokeId, poke,
                (unsigned)type, (unsigned)orig1, (unsigned)orig2);
    }
}

int bw_gimmick_tera(int pokeId, const void *poke, u32 *type, u32 *orig1, u32 *orig2)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return 0;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_tera[pokeId][i].poke == poke) {
            if (type != NULL) {
                *type = g_tera[pokeId][i].type;
            }
            if (orig1 != NULL) {
                *orig1 = g_tera[pokeId][i].orig1;
            }
            if (orig2 != NULL) {
                *orig2 = g_tera[pokeId][i].orig2;
            }
            return 1;
        }
    }
    return 0;
}

void bw_gimmick_flow_set(void *flow)
{
    g_flow = flow;
}

void *bw_gimmick_flow(void)
{
    return g_flow;
}

void bw_gimmick_dyn_set(int pokeId, const void *poke, u32 baseMax, u32 mult, int server)
{
    int i, slot = -1;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_dyn[pokeId][i].poke == poke) {
            slot = i;
            break;
        }
        if (slot < 0 && g_dyn[pokeId][i].poke == NULL) {
            slot = i;
        }
    }
    if (slot < 0) {
        slot = 0;
    }
    g_dyn[pokeId][slot].poke = poke;
    g_dyn[pokeId][slot].base_max = (u16)baseMax;
    g_dyn[pokeId][slot].mult = (u16)mult;
    g_dyn[pokeId][slot].server = (u8)(server != 0);
    if (gimmick_log()) {
        fprintf(stderr, "eidos: gimmick: Pokemon %d (copy %p) Dynamax, max HP %u x %u/4096%s\n", pokeId, poke,
                (unsigned)baseMax, (unsigned)mult, server ? " (server)" : "");
    }
}

int bw_gimmick_dyn(int pokeId, const void *poke, u32 *baseMax, u32 *mult, int *server)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return 0;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_dyn[pokeId][i].poke == poke) {
            if (baseMax != NULL) {
                *baseMax = g_dyn[pokeId][i].base_max;
            }
            if (mult != NULL) {
                *mult = g_dyn[pokeId][i].mult;
            }
            if (server != NULL) {
                *server = g_dyn[pokeId][i].server;
            }
            return 1;
        }
    }
    return 0;
}

void bw_gimmick_dyn_clear(int pokeId, const void *poke)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES) {
        return;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_dyn[pokeId][i].poke == poke) {
            g_dyn[pokeId][i].poke = NULL;
            if (gimmick_log()) {
                fprintf(stderr, "eidos: gimmick: Pokemon %d (copy %p) Dynamax ends\n", pokeId, poke);
            }
        }
    }
}

int bw_gimmick_dynamaxed(int pokeId)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES) {
        return 0;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_dyn[pokeId][i].poke != NULL && g_dyn[pokeId][i].server) {
            return 1;
        }
    }
    return 0;
}

void bw_gimmick_dyn_turns_set(int pokeId, u32 turns)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_dyn_turns[pokeId] = (u8)turns;
    }
}

int bw_gimmick_dyn_tick(int pokeId)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || g_dyn_turns[pokeId] == 0) {
        return 0;
    }
    return --g_dyn_turns[pokeId] == 0;
}

/* The damage class of the move that runs in the place of the chosen one: a type line's Z-Move or Max Move is physical
 * or special as that one is, a species' own Z-Move as its record says. */
static struct { u16 move; u8 cls; } g_class;

void bw_gimmick_class_set(u32 move, u32 cls)
{
    g_class.move = (u16)move;
    g_class.cls = (u8)cls;
}

u32 bw_gimmick_class_of(u32 move)
{
    return move != 0u && move == g_class.move ? g_class.cls : 0u;
}

int bw_gimmick_z_own(u32 zmove)
{
    u32 i;

    for (i = 0; i < g_zs.count; i++) {
        if (g_zs.rows[i].zmove == zmove && !g_zs.rows[i].by_type) {
            return 1;
        }
    }
    return 0;
}

void bw_gimmick_swap_active(int pokeId, u32 move, u32 power)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_z[pokeId].zmove = (u16)move;
        g_z[pokeId].power = (u16)power;
        g_z[pokeId].pending = 0;
        g_z[pokeId].active = 1;
    }
}

static u16 g_quiet[BW_GIMMICK_POKES];

void bw_gimmick_swap_quiet_set(int pokeId, u32 move)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_quiet[pokeId] = (u16)move;
    }
}

int bw_gimmick_swap_quiet(int pokeId, u32 move, int done)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || g_quiet[pokeId] == 0 || g_quiet[pokeId] != move) {
        return 0;
    }
    if (done) {
        g_quiet[pokeId] = 0;
    }
    return 1;
}

void bw_gimmick_size_set(int pokeId, const void *poke, u32 size)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_size[pokeId].poke = poke;
        g_size[pokeId].size = size == 4096u ? 0 : size;
    }
}

u32 bw_gimmick_size(int pokeId, const void *poke)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || g_size[pokeId].size == 0 || g_size[pokeId].poke != poke) {
        return 4096u;
    }
    return g_size[pokeId].size;
}

void bw_gimmick_size_battle_set(void *main, void *side)
{
    g_size_main = main;
    g_size_side = side;
}

int bw_gimmick_size_battle(void **main, void **side)
{
    int i;

    for (i = 0; i < BW_GIMMICK_POKES; i++) {
        if (g_size[i].size != 0) {
            *main = g_size_main;
            *side = g_size_side;
            return g_size_main != NULL;
        }
    }
    return 0;
}

void bw_gimmick_size_reset(void)
{
    memset(g_size, 0, sizeof g_size);
    g_size_main = g_size_side = NULL;
    g_change = NULL;
}

void bw_gimmick_size_leave(int pokeId, const void *poke)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES && g_size[pokeId].poke == poke) {
        g_size[pokeId].size = 0;
    }
}

void bw_gimmick_change_set(int (*change)(void))
{
    g_change = change;
}

void bw_gimmick_change_now(void)
{
    int (*change)(void) = g_change;

    g_change = NULL;                    /* (once an animation) */
    if (change != NULL) {
        (void)change();
    }
}

void bw_gimmick_anim_missing(u32 move)
{
    static u32 said;

    if (said != move) {
        said = move;
        fprintf(stderr, "eidos: gimmick animation: move %u has no script (a/0/6/6/%u); the gimmick shows as without one\n",
                (unsigned)move, (unsigned)move);
    }
}

void bw_gimmick_z_anim_set(int pokeId, u32 anim)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_z[pokeId].anim = (u16)anim;
    }
}

u32 bw_gimmick_z_anim(int pokeId)
{
    return pokeId >= 0 && pokeId < BW_GIMMICK_POKES ? g_z[pokeId].anim : 0;
}

void bw_gimmick_z_set(int pokeId, u32 zmove, u32 power)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_z[pokeId].zmove = (u16)zmove;
        g_z[pokeId].power = (u16)power;
        g_z[pokeId].pending = 1;
        g_z[pokeId].active = 0;
        if (gimmick_log()) {
            fprintf(stderr, "eidos: gimmick: Pokemon %d uses Z-Move %u, power %u\n", pokeId, (unsigned)zmove,
                    (unsigned)power);
        }
    }
}

int bw_gimmick_z_take(int pokeId, u32 *zmove)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || !g_z[pokeId].pending) {
        return 0;
    }
    g_z[pokeId].pending = 0;
    g_z[pokeId].active = 1;
    *zmove = g_z[pokeId].zmove;
    return 1;
}

u32 bw_gimmick_z_power_of(int pokeId, u32 move)
{
    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || !g_z[pokeId].active || g_z[pokeId].zmove != move) {
        return 0;
    }
    return g_z[pokeId].power;
}

void bw_gimmick_z_turn(void)
{
    memset(g_quiet, 0, sizeof g_quiet);
    memset(g_z, 0, sizeof g_z);
}

int bw_gimmick_used(u32 clientId, u32 kind)
{
    if (clientId >= BW_GIMMICK_CLIENTS || kind >= BW_GIMMICK_KINDS) {
        return 1;
    }
    return (g_used[clientId][kind / 32] >> (kind % 32)) & 1u;
}

void bw_gimmick_mark_used(u32 clientId, u32 kind)
{
    if (clientId < BW_GIMMICK_CLIENTS && kind < BW_GIMMICK_KINDS) {
        g_used[clientId][kind / 32] |= 1u << (kind % 32);
    }
}

int bw_gimmick_sent(u32 clientId, u32 kind)
{
    if (clientId >= BW_GIMMICK_CLIENTS || kind >= BW_GIMMICK_KINDS) {
        return 1;
    }
    return (g_sent[clientId][kind / 32] >> (kind % 32)) & 1u;
}

void bw_gimmick_mark_sent(u32 clientId, u32 kind)
{
    if (clientId < BW_GIMMICK_CLIENTS && kind < BW_GIMMICK_KINDS) {
        g_sent[clientId][kind / 32] |= 1u << (kind % 32);
    }
}

void bw_gimmick_keep(int pokeId, const void *poke, u32 form, u32 ability)
{
    int i, free_slot = -1;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_keep[pokeId][i].poke == poke) {
            free_slot = i;
            break;
        }
        if (free_slot < 0 && g_keep[pokeId][i].poke == NULL) {
            free_slot = i;
        }
    }
    if (free_slot < 0) {
        free_slot = 0;
    }
    g_keep[pokeId][free_slot].poke = poke;
    g_keep[pokeId][free_slot].form = (u16)form;
    g_keep[pokeId][free_slot].ability = (u16)ability;
    if (gimmick_log()) {
        fprintf(stderr, "eidos: gimmick: Pokemon %d (copy %p) keeps form %u ability %u\n", pokeId, poke,
                (unsigned)form, (unsigned)ability);
    }
}

int bw_gimmick_kept(int pokeId, const void *poke, u32 *form, u32 *ability)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || poke == NULL) {
        return 0;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_keep[pokeId][i].poke == poke) {
            if (gimmick_log()) {
                fprintf(stderr, "eidos: gimmick: Pokemon %d (copy %p) back in form %u\n", pokeId, poke,
                        (unsigned)g_keep[pokeId][i].form);
            }
            if (form != NULL) {
                *form = g_keep[pokeId][i].form;
            }
            if (ability != NULL) {
                *ability = g_keep[pokeId][i].ability;
            }
            return 1;
        }
    }
    return 0;
}

void bw_gimmick_keep_clear(int pokeId, const void *poke)
{
    int i;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES) {
        return;
    }
    for (i = 0; i < KEEP_COPIES; i++) {
        if (g_keep[pokeId][i].poke == poke) {
            g_keep[pokeId][i].poke = NULL;
        }
    }
}

u32 bw_gimmick_debug_player(void)
{
    static int read = 0;
    static u32 kind = 0;

    if (!read) {
        const char *s = getenv("EIDOS_DEBUG_GIMMICK");

        read = 1;
        if (s != NULL) {
            unsigned long v = strtoul(s, NULL, 0);

            kind = v < BW_GIMMICK_KINDS ? (u32)v : 0;
        }
    }
    return kind;
}

u32 bw_gimmick_offer(int pokeId, u32 species, u32 form, u32 item, const u16 *moves, const u8 *types,
                     const u8 *damaging, u32 count, int transformed)
{
    u32 clientId, kinds = 0, i, kind;
    int other;

    if (pokeId < 0 || pokeId >= BW_GIMMICK_POKES || transformed) {
        return 0;
    }
    clientId = (u32)pokeId / 6u;
    if (bw_gimmick_mega_form(species, form, item, moves, count) >= 0) {
        kinds |= 1u << BW_GIMMICK_MEGA;
    }
    for (i = 0; i < count; i++) {
        if (bw_gimmick_z_for(species, form, item, moves[i], types[i], damaging[i], NULL) != 0) {
            kinds |= 1u << BW_GIMMICK_Z;
            break;
        }
    }
    if (bw_gimmick_dynamax_on()) {
        kinds |= 1u << BW_GIMMICK_DYNAMAX;
    }
    if (bw_gimmick_tera_on()) {
        kinds |= 1u << BW_GIMMICK_TERA;
    }
    for (kind = 1; kind < 32; kind++) {
        if (!(kinds & (1u << kind))) {
            continue;
        }
        if (bw_gimmick_sent(clientId, kind)) {
            kinds &= ~(1u << kind);
            continue;
        }
        for (other = (int)clientId * 6; other < (int)clientId * 6 + 6; other++) {
            if (other != pokeId && g_ui[other] == kind) {
                kinds &= ~(1u << kind);     /* (once a battle per trainer) */
            }
        }
    }
    return kinds;
}

void bw_gimmick_ui_set(int pokeId, u32 kind)
{
    if (pokeId >= 0 && pokeId < BW_GIMMICK_POKES) {
        g_ui[pokeId] = kind;
    }
}

u32 bw_gimmick_ui(int pokeId)
{
    return pokeId >= 0 && pokeId < BW_GIMMICK_POKES ? g_ui[pokeId] : 0;
}

void bw_gimmick_ui_clear(void)
{
    memset(g_ui, 0, sizeof g_ui);
}
