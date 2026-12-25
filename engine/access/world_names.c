/*
 * engine/access/world_names.c -- what the figures of the field look like.
 *
 * The game has no name for most people before they speak.  A sighted player
 * sees a man, a nurse, a hiker: that word, from the object code (the picture
 * the game draws, a/0/4/8 and a/0/4/9), is what is said.  A trainer has a
 * class, and the class is what its picture shows.  Only the four the
 * player knows from the start have a name here; the others of the story get theirs in
 * world_cast.c.
 */
#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "game_text.h"
#include "port.h"
#include "ui_lang.h"
#include "world_map.h"

typedef struct Look { u16 first, last; u8 kind; const char *word; } Look;

extern const char *bw_lang_gamecode(void) __attribute__((weak));

static long member(const char *path, u32 id, u8 *out, long cap);

static const Look k_look[] = {
    { 8, 8, WN_PERSON, "little boy" },
    { 9, 9, WN_PERSON, "little girl" },
    { 10, 12, WN_PERSON, "boy" },
    { 14, 16, WN_PERSON, "girl" },
    { 24, 25, WN_PERSON, "man" },
    { 26, 26, WN_PERSON, "woman" },     /* (a man in the game's table) */
    { 28, 28, WN_PERSON, "old man" },
    { 29, 29, WN_PERSON, "old woman" },
    { 34, 34, WN_PERSON, "boy" },
    { 36, 37, WN_PERSON, "hiker with a red hat" },
    { 38, 39, WN_PERSON, "cyclist" },
    { 40, 41, WN_PERSON, "swimmer" },
    { 42, 42, WN_PERSON, "waiter" },
    { 43, 43, WN_PERSON, "waitress" },
    { 45, 45, WN_PERSON, "old woman" },
    { 46, 46, WN_PERSON, "martial artist" },
    { 52, 52, WN_PERSON, "man in a suit" },
    { 54, 54, WN_PERSON, "clown" },
    { 56, 56, WN_PERSON, "guitarist" },
    { 57, 57, WN_PERSON, "baseball player" },
    { 59, 59, WN_PERSON, "football player" },
    { 64, 64, WN_PERSON, "hiker" },
    { 65, 66, WN_PERSON, "baker" },
    { 71, 71, WN_PERSON, "policeman" },
    { 73, 74, WN_PERSON, "scientist" },
    { 77, 77, WN_PERSON, "clerk" },
    { 78, 78, WN_PERSON, "nurse" },
    { 79, 82, WN_PERSON, "receptionist" },
    { 187, 187, WN_PERSON, "Gym guide" },
    { 108, 108, WN_TREE, "small tree" },
    { 109, 109, WN_NOTHING, "" },
    /* 210 and 216 are the same ball as 110: one word, as nothing in the picture tells which of
     * them is a Foongus or an Amoonguss lying in wait (scripts 10510 and 10511) */
    { 110, 110, WN_ITEM, "item" },
    { 148, 148, WN_THING, "spider web" },
    { 150, 150, WN_PERSON, "man" },
    { 153, 153, WN_PERSON, "little boy" },
    { 154, 154, WN_PERSON, "little girl" },
    { 155, 155, WN_PERSON, "worker" },
    { 181, 181, WN_THING, "traffic cone" },
    { 186, 186, WN_THING, "Pok\xC3\xA9mon statue" },   /* in the Desert Resort: stone, until it is woken */
    { 197, 199, WN_THING, "trophy" },
    { 200, 201, WN_THING, "certificate" },
    { 204, 204, WN_THING, "banner" },
    { 206, 206, WN_THING, "round stone" },
    { 208, 208, WN_THING, "gift box" },
    { 210, 210, WN_ITEM, "item" },
    { 216, 216, WN_ITEM, "item" },
    { 0x2003, 0x2003, WN_BOULDER, "boulder" },
    { 0x2005, 0x2005, WN_BOULDER, "boulder" },
    { 0x2006, 0x2006, WN_THING, "large skeleton" },
    /* looked at one by one: the game's table has these the wrong way round, or for people */
    { 60, 60, WN_PERSON, "woman" },
    { 143, 144, WN_THING, "round stone" },
    { 221, 222, WN_NOTHING, "" },
    { 0x2007, 0x2007, WN_BOULDER, "mossy mound" },
    { 0x2008, 0x2008, WN_BOULDER, "heap of earth" },
    { 0x2009, 0x2009, WN_THING, "purple block with writing" },
};

/* The Pokemon among the figures, each looked at (the texture its model in a/0/4/9 has). */
static const struct { u16 look, species; } k_pokemon[] = {
    { 111, 25 },    /* Pikachu   */  { 113, 641 },   /* Tornadus  */  { 114, 642 },   /* Thundurus */
    { 115, 638 },   /* Cobalion  */  { 116, 639 },   /* Terrakion */  { 117, 640 },   /* Virizion  */
    { 120, 645 },   /* Landorus  */  { 121, 646 },   /* Kyurem    */  { 122, 647 },   /* Keldeo    */
    { 123, 648 },   /* Meloetta  */  { 124, 637 },   /* Volcarona */  { 125, 494 },   /* Victini   */
    { 126, 517 },   /* Munna     */  { 127, 518 },   /* Musharna  */  { 128, 504 },   /* Patrat    */
    { 129, 548 },   /* Petilil   */  { 130, 572 },   /* Minccino  */  { 131, 552 },   /* Krokorok  */
    { 195, 570 },   /* Zorua     */  { 209, 546 },   /* Cottonee  */
    { 211, 643 },   { 212, 643 },   /* Reshiram */   { 213, 644 },   { 214, 644 },   /* Zekrom */
    { 217, 585 },   { 218, 585 },   { 219, 585 },   { 220, 585 },   /* Deerling, of the four seasons */
};

/* Its species, or 0.  From 0x1000 on the figures are those of the older Pokemon, which a file
 * of the game lists (a/2/1/1: species, gender, form, figure; TPOKE_DATA_Create). */
static u32 species_of(unsigned look)
{
    static u8 list[8 * 600];
    static long size;
    static u32 gen = ~0u;
    unsigned i;

    for (i = 0; i < sizeof k_pokemon / sizeof k_pokemon[0]; i++) {
        if (k_pokemon[i].look == look) {
            return k_pokemon[i].species;
        }
    }
    if (look < 0x1000u || look > 0x1FFFu) {
        return 0;
    }
    if (gen != bw_data_generation()) {
        gen = bw_data_generation();
        size = member("a/2/1/1", 0, list, (long)sizeof list);
    }
    for (i = 0; 8 * ((long)i + 1) <= size; i++) {
        if (rd16(list, 8u * i + 6u) == look) {
            return rd16(list, 8u * i);
        }
    }
    return 0;
}

static long member(const char *path, u32 id, u8 *out, long cap)
{
    BwArcFile arc;
    long n;

    if (bw_arc_open(&arc, path) != 0) {
        return 0;
    }
    n = bw_arc_member_size(&arc, id);
    if (n > 0 && n <= cap) {
        n = bw_arc_read_member(&arc, id, out, (u32)n);
    } else {
        n = 0;
    }
    bw_arc_close(&arc);
    return n;
}

/* A class of Trainers without " \xE2\x91\xAD" and " \xE2\x91\xAE", the font's signs for a
 * man and a woman, which no voice can say. */
static void cut_sign(char *out, const char *s, int cap)
{
    char *sign;

    snprintf(out, (size_t)cap, "%s", s);
    sign = strstr(out, " \xE2\x91\xAD");
    sign = sign != NULL ? sign : strstr(out, " \xE2\x91\xAE");
    if (sign != NULL) {
        memmove(sign, sign + 4, strlen(sign + 4) + 1u);
    }
}

int wn_object(unsigned code, char *out, int cap)
{
    static u8 param[0x1C * 1200 + 4];   /* a/0/4/8 member 0: one record a code */
    static long size;
    static u32 gen = ~0u;
    const u8 *r;
    unsigned i;

    out[0] = 0;
    if (code == 7u || code == 134u || code == 105u || code == 147u) {
        /* the player's two friends, the professor and the mother: known from the first minute,
         * and the Xtransceiver's list of names has them (message bank 198) */
        const char *s = ui_game_line(2, 198, code == 7u ? 1u : code == 134u ? 2u : code == 105u ? 3u : 4u);

        if (s != NULL && s[0] != 0) {
            snprintf(out, (size_t)cap, "%s", s);
            return WN_PERSON;
        }
    }
    if (code == 98u || code == 99u) {
        /* Team Plasma's uniform, worn by nobody else and known from the first town on:
         * their Trainers' class (message bank 191), a man's and a woman's */
        const char *s = ui_game_line(2, 191, code == 98u ? 39u : 77u);

        if (s != NULL && s[0] != 0) {
            cut_sign(out, s, cap);
            return WN_PERSON;
        }
    }
    if ((code >= 0x1000u && code <= 0x1FFFu) || species_of(code) != 0u) {
        const u32 species = species_of(code);
        const char *s = species != 0u ? ui_game_line(2, 70, species) : NULL;

        snprintf(out, (size_t)cap, "%s", s != NULL && s[0] != 0 ? s : ui_tr("Pok\xC3\xA9mon"));
        return WN_POKEMON;
    }
    for (i = 0; i < sizeof k_look / sizeof k_look[0]; i++) {
        if (code >= k_look[i].first && code <= k_look[i].last) {
            snprintf(out, (size_t)cap, "%s", ui_tr(k_look[i].word));
            return k_look[i].kind;
        }
    }
    if (gen != bw_data_generation()) {
        gen = bw_data_generation();
        size = member("a/0/4/8", 0, param, (long)sizeof param);
    }
    r = param + 4 + code * 0x1Cu;       /* FLDMMDL_ObjCodeToTableIndex, its first part */
    if (code >= 0xDFu || 4 + (long)(code + 1u) * 0x1C > size || rd8(r, 2) != 1u) {
        return WN_NOTHING;              /* not drawn */
    }
    snprintf(out, (size_t)cap, "%s", rd8(r, 10) == 1u ? ui_tr("woman") : rd8(r, 10) == 0u ? ui_tr("man") : ui_tr("person"));
    return WN_PERSON;
}

/* A trainer's class, from the talk script that is its number (3000 up; 5000
 * up the second of a pair): a/0/9/2 byte 1, message bank 191. */
int wn_trainer(unsigned script, char *out, int cap)
{
    const unsigned id = script >= 5000u && script < 7000u ? script - 5000u : script >= 3000u && script < 5000u ? script - 3000u : 0u;
    static struct { u32 gen; u16 id; u8 cls; } kept[64];
    u8 t[64];
    const char *s;
    const unsigned at = id % 64u;

    out[0] = 0;
    if (id == 0u) {
        return 0;
    }
    if (kept[at].id == id && kept[at].gen == bw_data_generation()) {
        t[1] = kept[at].cls;
    } else if (member("a/0/9/2", id, t, (long)sizeof t) < 2) {
        return 0;
    }
    kept[at].gen = bw_data_generation();
    kept[at].id = (u16)id;
    kept[at].cls = t[1];
    s = ui_game_line(2, 191, t[1]);
    cut_sign(out, s != NULL ? s : "", cap);
    return out[0] != 0;
}

/* The cartridge's game code is IRB? for Black, IRA? for White. */
int wn_white(void)
{
    const char *code = bw_lang_gamecode != NULL ? bw_lang_gamecode() : NULL;

    return code != NULL && code[0] != 0 && code[1] != 0 && code[2] == 'A';
}

/* "Leader Burgh": the class and the name (message bank 190). */
void wn_trainer_name(unsigned trainer, char *out, int cap)
{
    const char *name = ui_game_line(2, 190, trainer);

    (void)wn_trainer(3000u + trainer, out, cap);
    if (name != NULL && name[0] != 0) {
        const size_t n = strlen(out);

        snprintf(out + n, (size_t)cap - n, "%s%s", n > 0 ? " " : "", name);
    }
}

/* The furniture that is part of the ground: the terrain ids whose tile
 * answers to A (data_021D3CE8 in ov021/field_event_check.c, and what each of
 * its scripts says: message banks 8, 314, 462 and 464 of a/0/0/3). */
const char *wn_furniture(u32 terrain, int *from_below)
{
    *from_below = terrain == 0xD6u || terrain == 0xD8u || terrain == 0xE2u;
    switch (terrain) {
    case 0xD6u: return ui_tr("PC");
    case 0xD8u: return ui_tr("television");
    case 0xD9u: case 0xDAu: case 0xDBu: case 0xDCu: return ui_tr("bookshelf");
    case 0xDDu: case 0xDEu: return ui_tr("trash can");
    case 0xDFu: case 0xE0u: case 0xE1u: return ui_tr("shelf");
    case 0xE2u: return ui_tr("vending machine");
    default: return NULL;
    }
}
