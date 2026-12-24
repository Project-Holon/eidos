/*
 * engine/access/world_places.c -- what places are called: a house, a room, an
 * exit, a sign.
 *
 * The game has a name for each town and route, and no name for a house in
 * one: a sighted player reads the sign beside the door.  So does this file.
 * A name is always the game's own text, in the player's language and with the
 * player's name in it ("Ash's House"), never a word of ours.  Where the game
 * says nothing, a plain "house" or "building" is all there is to say.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "access.h"
#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "port.h"
#include "ui_lang.h"
#include "world_map.h"

#define WEAK __attribute__((weak))

extern u32   ZONEDATA_GetPlaceNameId(u32 zone) WEAK;
extern u32   ZONEDATA_GetBgmId(u32 zone, u32 which) WEAK;
extern u32   ZONEDATA_GetScriptArcId(u32 zone) WEAK;
extern u32   ZONEDATA_GetMsgArcId(u32 zone) WEAK;
extern void *GAME_DATA_GetMyStatus(const void *gameData) WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) WEAK;

/* The zone header's area (its models and light) tells a house's kind. */
#define AREA_CENTER    211u     /* the inside of every Pokemon Center        */
#define AREA_GATE      244u     /* the gate houses                           */
#define AREA_STREET    186u     /* Castelia's streets and piers              */
#define AREA_HOUSE     210u     /* houses                                    */
#define AREA_HOUSE_L   256u     /* ... in Lacunosa Town                      */
#define AREA_HOME      212u     /* ... in Nuvema Town                        */
#define BGM_GYM        1062u    /* only the eight gyms have these two        */
#define BGM_GYM_B      1063u

#define ZONE_UNION_ROOM 422
#define ZONE_DUEL 150           /* a battle from there, for two; the next zone is for four */
#define BANK_CGEAR 23           /* the words of the C-Gear's WIRELESS page */
#define CGEAR_UNION_ROOM 2u
#define BANK_PLACES    89       /* a/0/0/2: the names shown on entering      */
#define BANK_TOWNMAP   185      /* ... what the Town Map lists in a town     */
#define TOWNMAP_CENTER 5u       /* "Pokemon Center"                          */

#define ALL_ZONES 700

/* ---- the game's text -------------------------------------------------- */

static const char *player_name(void)
{
    static char name[40];
    void *gd = acc_game_data();
    const void *status = gd != NULL && GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;

    name[0] = 0;
    if (status != NULL && MYSTATUS_GetName != NULL) {
        (void)ui_utf8(MYSTATUS_GetName(status), 8, name, (int)sizeof name, 0);
    }
    return name;
}

/* String `index` of a zone's own messages (a/0/0/3), up to its first pause,
 * the player's name filled in.  Its lines stay apart. */
static int zone_text(int zone, u32 index, char *out, int cap)
{
    UiTextTags t;
    char *stop;

    memset(&t, 0, sizeof t);
    t.name = player_name();
    t.any = "\x01";                     /* a pause, a colour, a number not known */
    (void)ui_bank_text(3, (int)ZONEDATA_GetMsgArcId((u32)zone), index, out, cap, UI_TEXT_LINES, &t);
    stop = strchr(out, '\x01');
    if (stop != NULL) {
        *stop = 0;
        return 2;                       /* more follows */
    }
    return out[0] != 0;
}

/* The name before a line's colon; French sets a space before it.  0: the line has none. */
int wp_speaker(int zone, u32 msg, char *out, int cap)
{
    char text[400], *colon;
    size_t n;

    out[0] = 0;
    if (zone_text(zone, msg, text, (int)sizeof text) == 0 || (colon = strchr(text, ':')) == NULL) {
        return 0;
    }
    n = (size_t)(colon - text);
    while (n > 0 && (text[n - 1] == ' ' || (n > 1 && (u8)text[n - 1] == 0xA0u && (u8)text[n - 2] == 0xC2u))) {
        n -= text[n - 1] == ' ' ? 1u : 2u;
    }
    if (n == 0 || n > 30 || (int)n >= cap || memchr(text, '\n', n) != NULL) {
        return 0;                       /* a sentence: another text than the one that was meant */
    }
    memcpy(out, text, n);
    out[n] = 0;
    return 1;
}

/* The text archive's zone script (a/0/5/7), two kept. */
const u8 *wp_script_file(int zone, long *size)
{
    static struct { u32 gen; int id; long n; u32 used; u8 *d; } kept[2];
    static u32 clock;
    const int id = (int)ZONEDATA_GetScriptArcId((u32)zone);
    int i, at = kept[0].used <= kept[1].used ? 0 : 1;
    BwArcFile arc;

    for (i = 0; i < 2; i++) {
        if (kept[i].d != NULL && kept[i].id == id && kept[i].gen == bw_data_generation()) {
            kept[i].used = ++clock;
            *size = kept[i].n;
            return kept[i].d;
        }
    }
    free(kept[at].d);
    kept[at].d = NULL;
    if (bw_arc_open(&arc, "a/0/5/7") != 0) {
        return NULL;
    }
    kept[at].n = bw_arc_member_size(&arc, (u32)id);
    kept[at].d = kept[at].n > 0 ? malloc((size_t)kept[at].n) : NULL;
    if (kept[at].d != NULL && bw_arc_read_member(&arc, (u32)id, kept[at].d, (u32)kept[at].n) != kept[at].n) {
        free(kept[at].d);
        kept[at].d = NULL;
    }
    bw_arc_close(&arc);
    kept[at].id = id;
    kept[at].gen = bw_data_generation();
    kept[at].used = ++clock;
    *size = kept[at].n;
    return kept[at].d;
}

#define ZONE_MAIN_STREET  28
#define ZONE_NORTH_STREET 32

/* script commands (d_0217062C in ov010/script_sys.c) */
#define CMD_CLOSE_END  0x2Fu        /* the talk ends; 2 after it: the script does */
#define CMD_SYS_MSG    0x34u
#define CMD_PLAIN_MSG  0x38u
#define CMD_TALK_MSG   0x3Cu
#define CMD_BOARD_MSG  0x43u        /* the sign's own window */
#define CMD_BADGE      0xD5u        /* does the player have badge n: a gym's statue */
#define CMD_NEWS       0x17Eu       /* the light board of a gate house */

enum { SIGN_NONE, SIGN_BOARD, SIGN_TEXT, SIGN_STATUE, SIGN_NEWS };

/* The first message a zone's script shows; what kind of thing it is. */
static int script_message(int zone, unsigned script, u32 *msg)
{
    long n = 0, at, p;
    const u8 *f = script > 0u && script < 2000u ? wp_script_file(zone, &n) : NULL;
    u32 first;

    if (f == NULL || (long)script * 4 > n) {
        return SIGN_NONE;
    }
    /* the file starts with a distance for each script */
    at = (long)script * 4 + (long)(s32)le32(f + (script - 1u) * 4u);
    if (at < 0 || at + 8 > n) {
        return SIGN_NONE;
    }
    first = le16(f + at + 2);
    if (first == 0xA6u && at + 8 <= n) {
        first = le16(f + at + 6);
    }
    if (first == CMD_BADGE || first == CMD_NEWS) {
        return first == CMD_BADGE ? SIGN_STATUE : SIGN_NEWS;
    }
    /* Commands have lengths of their own, some an odd one: the first place
     * that reads as a message command with a message there is. */
    for (p = at; p + 4 <= n && p < at + 400; p++) {
        const u32 c = le16(f + p);

        if (c == 2u && p > at + 6 && le16(f + p - 2) == CMD_CLOSE_END) {
            break;
        }
        if (c == CMD_PLAIN_MSG || c == CMD_SYS_MSG || c == CMD_TALK_MSG || c == CMD_BOARD_MSG) {
            char text[8];

            *msg = le16(f + p + 2);
            if (ui_bank_text(3, (int)ZONEDATA_GetMsgArcId((u32)zone), *msg, text, (int)sizeof text, 0, NULL) > 0) {
                return c == CMD_BOARD_MSG ? SIGN_BOARD : SIGN_TEXT;
            }
        }
    }
    return SIGN_NONE;
}

/* A sign's own name: its first line.  "Researching ...:" is only the start
 * of one.  0 when the sign has more to say than a name. */
static const char *object_word(int zone, u32 msg);
static int board_name(int zone, u32 msg, char *out, int cap)
{
    char text[400], *s = text, *end;
    size_t n;

    if (zone_text(zone, msg, text, (int)sizeof text) != 1 || object_word(zone, msg) != NULL) {
        return 0;
    }
    end = strchr(s, '\n');
    if (end != NULL && end > s && end[-1] == ':') {
        s = end + 1;
        end = strchr(s, '\n');
    }
    if (end != NULL) {
        *end = 0;
    }
    n = strlen(s);
    while (n > 0 && (s[n - 1] == '!' || s[n - 1] == ' ')) {
        s[--n] = 0;
    }
    if (n == 0 || n > 40) {
        return 0;
    }
    snprintf(out, (size_t)cap, "%s", s);
    return 1;
}

/* ---- which zone is inside which ---------------------------------------- */

typedef struct Inside {
    u8 depth;                   /* exits from a place outdoors; 0xFF: none    */
    u16 parent, exit;           /* the way in: that zone's exit               */
    u16 area;
    u8 building;                /* the inside of something people built       */
} Inside;
static Inside g_in[ALL_ZONES];
static int g_zones;

static int settlement(int zone);
static void find_insides(void);

/*
 * An exit is a door when one side of it is the inside of a building: a house, a
 * Gym, a station, a tower, a castle, a ship.  All others connect two places: the
 * border of a route, a street, a forest, a bridge, and also a gate house, which
 * one only walks through, and a cave with all its floors.
 */
int wp_exit_kind(int from, int to)
{
    find_insides();
    return (from >= 0 && from < g_zones && g_in[from].building) || (to >= 0 && to < g_zones && g_in[to].building) ? ACC_C_DOOR : ACC_C_CONNECTION;
}

/* The area table (a/0/1/3, 10 bytes each): is the area the inside of something?
 * (ZONEDATA_GetAreaInnerOuter; 1 is under the sky.) */
#define AREA_BYTES 10u
#define AREAS      400u
#define CHANGE_CAVE 1u          /* the zone header's mapChangeType: caves     */

static int read_areas(u8 *out)
{
    char path[1024];
    FILE *f = bw_data_path(path, sizeof path, "a/0/1/3") == 0 ? fopen(path, "rb") : NULL;
    int n = 0;

    if (f != NULL) {
        n = (int)(fread(out, AREA_BYTES, AREAS, f));
        fclose(f);
    }
    return n;
}

/* Shows its name on entering, and is no house (one house in Striaton does). */
static int outdoors(int zone)
{
    const u32 area = zone >= 0 && zone < g_zones ? g_in[zone].area : 0u;

    return zone >= 0 && zone < g_zones && g_in[zone].depth == 0u && area != AREA_HOUSE;
}

/* Reads every zone's exits once: how one comes into each. */
static void find_insides(void)
{
    static u32 gen = ~0u;
    static struct { u16 from, to, exit; } way[4000];
    static u8 file[0x4000], areas[AREAS * AREA_BYTES];
    BwArcFile heads, events;
    int nareas, nway = 0, i, depth, more;

    if (gen == bw_data_generation()) {
        return;
    }
    gen = bw_data_generation();
    nareas = read_areas(areas);
    g_zones = 0;
    memset(g_in, 0xFF, sizeof g_in);
    if (bw_arc_open(&heads, "a/0/1/2") != 0) {
        return;
    }
    if (bw_arc_open(&events, "a/1/2/5") == 0) {
        const long size = bw_arc_member_size(&heads, 0);
        u8 *h = size > 0 ? malloc((size_t)size) : NULL;

        g_zones = h != NULL && bw_arc_read_member(&heads, 0, h, (u32)size) == size ? (int)(size / 0x30) : 0;
        g_zones = g_zones > ALL_ZONES ? ALL_ZONES : g_zones;
        for (i = 0; i < g_zones; i++) {
            const u8 *z = h + i * 0x30;             /* ZoneHeader (arm9/zonedata.c) */
            const long n = bw_arc_member_size(&events, le16(z + 0x16));
            const u8 *c;
            int k;

            g_in[i].area = (u16)le16(z + 2);
            if (le16(z + 0x1A) >> 10 != 0u && g_in[i].area != AREA_HOUSE) {
                g_in[i].depth = 0;
            }
            /* a cave is no building, but Driftveil's market hall changes maps as caves do;
             * the yard in Dragonspiral Tower's walls and the League's halls have no roof */
            g_in[i].building = g_in[i].area < nareas && areas[g_in[i].area * AREA_BYTES + 6u] == 0u && g_in[i].area != AREA_GATE
                            && ((le16(z + 0x1C) >> 6 & 7u) != CHANGE_CAVE || settlement(i));
            g_in[i].building |= i == 206 || (i >= 137 && i <= 139);
            if (n < 8 || n > (long)sizeof file || bw_arc_read_member(&events, le16(z + 0x16), file, (u32)n) != n
                || 8 + file[4] * WZ_BG + file[5] * WZ_NPC + file[6] * WZ_CON > n) {
                continue;
            }
            c = file + 8 + file[4] * WZ_BG + file[5] * WZ_NPC;
            for (k = 0; k < file[6] && nway < (int)(sizeof way / sizeof way[0]); k++, c += WZ_CON) {
                if ((int)le16(c) < g_zones) {
                    way[nway].from = (u16)i;
                    way[nway].exit = (u16)k;
                    way[nway++].to = (u16)le16(c);
                }
            }
        }
        free(h);
        bw_arc_close(&events);
    }
    bw_arc_close(&heads);
    for (depth = 0, more = 1; more && depth < 60; depth++) {
        more = 0;
        for (i = 0; i < nway; i++) {
            if (g_in[way[i].from].depth == depth && g_in[way[i].to].depth == 0xFFu) {
                g_in[way[i].to].depth = (u8)(depth + 1);
                g_in[way[i].to].parent = way[i].from;
                g_in[way[i].to].exit = way[i].exit;
                more = 1;
            }
        }
    }
    /* A door that opens late in the story is a short cut into the Champion's room
     * (zone 144): the way in is up the League's long stairs (138). */
    if (g_zones > 144 && g_in[138].depth != 0xFFu) {
        g_in[144].depth = (u8)(g_in[138].depth + 1);
    }
}

int wp_depth(int zone)
{
    find_insides();
    return zone >= 0 && zone < g_zones ? g_in[zone].depth : 0xFF;
}

int wp_zones(void)
{
    find_insides();
    return g_zones;
}

/* ---- names -------------------------------------------------------------- */

/* The place name the game shows on entering. */
const char *acc_world_zone_name(int zone)
{
    u32 id;
    const char *s;

    if (zone < 0 || ZONEDATA_GetPlaceNameId == NULL) {
        return "";
    }
    if (zone < ALL_ZONES) {
        static u16 kept[ALL_ZONES];         /* + 1; the game reads a header's file for each question */
        static u32 gen;

        if (gen != bw_data_generation()) {
            gen = bw_data_generation();
            memset(kept, 0, sizeof kept);
        }
        if (kept[zone] == 0u) {
            kept[zone] = (u16)(ZONEDATA_GetPlaceNameId((u32)zone) + 1u);
        }
        id = kept[zone] - 1u;
    } else {
        id = ZONEDATA_GetPlaceNameId((u32)zone);
    }
    if (id == 0u || id == 3u) {         /* a line of dashes; "...'s ..." */
        return "";
    }
    s = ui_game_line(2, BANK_PLACES, id);
    return s != NULL ? s : "";
}

/*
 * Buildings the Town Map lists, by the line of its bank, and Castelia's
 * streets, by the signs on the main street ("Ahead: Mode Street, Ocean Side:
 * Prime Pier": line 0 or 1 of a message of zone 28, after its colon).  Which
 * building a line speaks of is known from what is said inside it.
 */
typedef struct Known { u16 zone; u8 line; s8 street; } Known;
static const Known k_known[] = {
    { 396, 3, -1 },                 /* Nuvema: the professor's lab */
    { 7, 7, -1 }, { 15, 9, -1 }, { 10, 10, -1 },                    /* Striaton: gym, school, Fennel */
    { 18, 12, -1 }, { 19, 12, -1 }, { 17, 14, -1 }, { 26, 15, -1 }, /* Nacrene: gym, museum, cafe */
    { 29, 17, -1 }, { 42, 19, -1 }, { 49, 20, -1 }, { 54, 21, -1 }, /* Castelia: gym, surveys, names, massage */
    { 63, 24, -1 }, { 79, 28, -1 }, { 80, 28, -1 }, { 84, 29, -1 }, { 85, 29, -1 },   /* Nimbasa: gym, stadium, court */
    { 97, 31, -1 }, { 98, 31, -1 }, { 105, 33, -1 }, { 102, 34, -1 },   /* Driftveil: gym, market, move tutor */
    { 108, 36, -1 }, { 112, 38, -1 }, { 111, 39, -1 },              /* Mistralton: gym, moves, cargo */
    { 114, 41, -1 }, { 119, 43, -1 },                               /* Icirrus: gym, fan club */
    { 121, 46, -1 }, { 125, 48, -1 }, { 126, 48, -1 },              /* Opelucid: gym, battle house */
    { 34, 15, 0 }, { 39, 15, 1 }, { 33, 16, 0 }, { 38, 16, 1 }, { 35, 17, 0 }, { 37, 17, 1 }, { 36, 18, 1 },
};

static int known_name(int zone, char *out, int cap)
{
    unsigned i;

    for (i = 0; i < sizeof k_known / sizeof k_known[0]; i++) {
        const Known *k = &k_known[i];

        if (k->zone != zone) {
            continue;
        }
        if (k->street < 0) {
            snprintf(out, (size_t)cap, "%s", ui_game_line(2, BANK_TOWNMAP, k->line));
        } else {
            char text[200], *s = text, *end;
            const char *colon;

            if (zone_text(ZONE_MAIN_STREET, k->line, text, (int)sizeof text) == 0) {
                return 0;
            }
            end = strchr(s, '\n');
            if (k->street == 1 && end != NULL) {
                s = end + 1;
            } else if (end != NULL) {
                *end = 0;
            }
            colon = strstr(s, ": ");
            snprintf(out, (size_t)cap, "%s", colon != NULL ? colon + 2 : s);
        }
        return out[0] != 0;
    }
    return 0;
}

/* Towns and routes have houses of all sorts in them; the inside of any other
 * place (a cave, a tower) is that place.  By the place names' own order. */
static int settlement(int zone)
{
    const u32 id = ZONEDATA_GetPlaceNameId((u32)zone);

    return (id >= 4u && id <= 31u) || (id >= 41u && id <= 43u) || id == 50u || id == 51u;
}

static int is_house(u32 area)
{
    return area == AREA_HOUSE || area == AREA_HOUSE_L || area == AREA_HOME;
}

/* Tiles from a door to a place; on a curved place along the line. */
static int away(const WzExit *door, int x, int z)
{
    if (door->rail) {
        return (x < door->x ? door->x - x : x >= door->x + door->w ? x - (door->x + door->w - 1) : 0)
             + (z < door->z ? door->z - z : z >= door->z + door->d ? z - (door->z + door->d - 1) : 0);
    }
    return abs(door->x - x) + abs(door->z - z);
}

/* The board beside the door that leads into a zone.  A board is the nearest
 * door's, so a door takes only a board that is nearer to no other. */
static int sign_name(int parent, int exit, char *out, int cap)
{
    const WzZone *z = wz_get(parent);
    WzExit door, other;
    int i, k, best = 11;

    if (!wz_exit(z, exit, &door)) {
        return 0;
    }
    for (i = 0; i < z->nbg; i++) {
        const u8 *b = z->bg + i * WZ_BG;
        const int rail = rd16(b, 6) == 1u;
        const int x = rail ? (int)rd16(b, 10) : rds32(b, 8), sz = rail ? rds16(b, 12) : rds32(b, 12);
        const int far = away(&door, x, sz);
        u32 msg = 0;
        int kind;
        char name[96];

        if (rd16(b, 2) == 2u || rail != door.rail || (rail && (int)rd16(b, 8) != door.line) || far >= best) {
            continue;
        }
        kind = script_message(parent, rd16(b, 0), &msg);
        if ((kind != SIGN_BOARD && !(rail && kind == SIGN_TEXT))
            || !board_name(parent, msg, name, (int)sizeof name) || strstr(name, acc_world_zone_name(parent)) != NULL) {
            continue;
        }
        for (k = 0; k < z->ncon; k++) {
            if (k != exit && wz_exit(z, k, &other) && other.to_zone != door.to_zone && other.rail == rail
                && (!rail || other.line == door.line) && away(&other, x, sz) < far
                && strcmp(acc_world_zone_name(other.to_zone), acc_world_zone_name(parent)) == 0
                && g_in[other.to_zone].area != AREA_CENTER) {
                break;
            }
        }
        if (k == z->ncon) {
            snprintf(out, (size_t)cap, "%s", name);
            best = far;
        }
    }
    return best < 11;
}

static int is_gym(int zone)
{
    const u32 b = ZONEDATA_GetBgmId((u32)zone, 0);

    return b == BGM_GYM || b == BGM_GYM_B;
}

/*
 * Parts of one place that the game has no name for, or only the whole place's:
 * where they are and what they lead to.  Castelia's streets, and the two maps of
 * Pinwheel Forest, told apart only from each other.
 */
static const char *part_word(int zone)
{
    return zone == ZONE_MAIN_STREET ? ui_tr("main street, by the piers") : zone == ZONE_NORTH_STREET ? ui_tr("north street, to Route 4")
         : zone == 31 ? ui_tr("street with the Pok\xC3\xA9mon Gym")
         : zone == 64 ? ui_tr("fairground, with the Ferris wheel and the Pok\xC3\xA9mon Gym") : NULL;     /* Nimbasa */
}

/* Gear Station is a ring: there a board stands as near to the platform behind it
 * as to its own.  The script of the board that is a platform's (zone 66). */
static int platform_name(int zone, char *out, int cap)
{
    static const u8 script[3] = { 9, 13, 11 };         /* zones 69 to 71 */
    u32 msg = 0;

    return zone >= 69 && zone <= 71 && script_message(66, script[zone - 69], &msg) != 0 && board_name(66, msg, out, cap);
}

/* The name the game gives this very zone, or the building it is in; 0 none. */
static int find_name(int zone, char *out, int cap, int deep)
{
    const Inside *in = &g_in[zone];

    out[0] = 0;
    if (zone == ZONE_UNION_ROOM) {
        snprintf(out, (size_t)cap, "%s", ui_game_line(2, BANK_CGEAR, CGEAR_UNION_ROOM));
    } else if (zone == ZONE_DUEL || zone == ZONE_DUEL + 1) {
        snprintf(out, (size_t)cap, "%s", ui_tr("battle room"));
    } else if (part_word(zone) != NULL) {
        snprintf(out, (size_t)cap, "%s", part_word(zone));
    } else if (in->area == AREA_CENTER) {
        snprintf(out, (size_t)cap, "%s", ui_game_line(2, BANK_TOWNMAP, TOWNMAP_CENTER));
    } else if (known_name(zone, out, cap) || platform_name(zone, out, cap)) {
        return 1;
    } else if (outdoors(zone) || in->depth == 0xFFu
               || strcmp(acc_world_zone_name(zone), acc_world_zone_name(in->parent)) != 0) {
        snprintf(out, (size_t)cap, "%s", acc_world_zone_name(zone));
    } else if (sign_name(in->parent, in->exit, out, cap)) {
        return 1;
    } else if (is_gym(zone)) {
        snprintf(out, (size_t)cap, "%s", ui_tr("Gym"));
    } else if (!settlement(zone) && !is_house(in->area)) {
        snprintf(out, (size_t)cap, "%s", acc_world_zone_name(zone));
    } else if (deep < 40 && !outdoors(in->parent) && in->area != AREA_STREET && g_in[in->parent].area != AREA_STREET) {
        return find_name(in->parent, out, cap, deep + 1);       /* another floor of it */
    }
    return out[0] != 0;
}

/* "Ash's House", "Pokemon Center", "Route 1"; "" when the game has none. */
const char *wp_name(int zone)
{
    static char *name[ALL_ZONES];
    static char who[40], town[64];
    static u32 gen;
    char text[96];
    const char *now;
    int i;

    find_insides();
    if (zone < 0 || zone >= g_zones) {
        return "";
    }
    now = player_name();
    if (gen != bw_data_generation() || strcmp(who, now) != 0 || strcmp(town, ui_game_line(2, BANK_PLACES, 4)) != 0) {
        gen = bw_data_generation();     /* another game, name or language */
        snprintf(who, sizeof who, "%s", now);
        snprintf(town, sizeof town, "%s", ui_game_line(2, BANK_PLACES, 4));
        for (i = 0; i < ALL_ZONES; i++) {
            free(name[i]);
            name[i] = NULL;
        }
    }
    if (name[zone] == NULL) {
        (void)find_name(zone, text, (int)sizeof text, 0);
        name[zone] = malloc(strlen(text) + 1);
        if (name[zone] == NULL) {
            return "";
        }
        strcpy(name[zone], text);
    }
    return name[zone];
}

static const char *plain_word(int zone)
{
    if (is_house(g_in[zone].area)) {
        return ui_tr("house");
    }
    if (g_in[zone].area == AREA_STREET) {
        /* Castelia: the round place in the middle, the pier with no ship */
        return zone == 30 ? ui_tr("plaza") : zone == 40 ? ui_tr("pier") : ui_tr("side street");
    }
    return ui_tr("building");
}

/* Two parts of a place one walks between: the streets of a town, the floors of
 * one of its buildings, a cave with its doorstep; not a street and a shop. */
int wp_alike(int a, int b)
{
    const int out_a = outdoors(a) || g_in[a].area == AREA_STREET, out_b = outdoors(b) || g_in[b].area == AREA_STREET;

    return !settlement(a) || !settlement(b) || out_a == out_b;
}

int wp_named(int from, int to)
{
    const char *there = wp_name(to);

    char name[64];

    snprintf(name, sizeof name, "%s", acc_world_zone_name(from));
    return there[0] != 0 && !is_house(g_in[to].area)
        && (outdoors(to) || strcmp(name, acc_world_zone_name(to)) != 0 || strcmp(there, name) != 0);
}

/* Where the player is, for the walk to say. */
const char *acc_world_place(int zone)
{
    if (part_word(zone) != NULL) {
        static char both[128];

        snprintf(both, sizeof both, "%s, %s", acc_world_zone_name(zone), part_word(zone));
        return both;
    }
    const char *s = wp_name(zone);

    return s[0] != 0 ? s : zone >= 0 && zone < g_zones ? plain_word(zone) : "";
}

/* An unnamed building with a place in it that has a name. */
static const char *named_inside(int zone)
{
    int i;

    for (i = 0; i < g_zones; i++) {
        if (g_in[i].depth != 0xFFu && g_in[i].depth > g_in[zone].depth && g_in[i].parent == zone && !outdoors(i)
            && wp_name(i)[0] != 0 && strcmp(wp_name(i), acc_world_zone_name(zone)) != 0) {
            return wp_name(i);
        }
    }
    return NULL;
}

/* The step onto stairs already goes up or down: 1, -1, 0 for level ground. */
static int slope(const WzExit *e)
{
    WmHit on, side;
    const int dx = e->dir == ACC_LEFT ? 1 : e->dir == ACC_RIGHT ? -1 : 0, dz = e->dir == ACC_UP ? 1 : e->dir == ACC_DOWN ? -1 : 0;
    s32 up;

    if (e->rail || e->dir < 0 || !wm_near(e->x, e->z, e->y * 0x1000, &on) || !wm_near(e->x + dx, e->z + dz, e->y * 0x1000, &side)) {
        return 0;
    }
    up = on.height - side.height;
    return up >= 0x2000 ? 1 : up <= -0x2000 ? -1 : 0;
}

void wz_exit_name(int from, const WzExit *e, char *out, int cap)
{
    const int to = e->to_zone;
    const char *here, *there, *inner;

    find_insides();
    out[0] = 0;
    if (to < 0 || to >= g_zones || from < 0 || from >= g_zones) {
        return;
    }
    if (e->sand) {
        snprintf(out, (size_t)cap, "%s", ui_tr("quicksand, down to the next floor"));
        return;
    }
    if (part_word(to) != NULL && g_in[from].area == AREA_GATE) {
        snprintf(out, (size_t)cap, "%s", acc_world_zone_name(to));      /* coming in from outside: the city */
        return;
    }
    if ((from == 154 && to == 155) || (from == 155 && to == 154)) {
        snprintf(out, (size_t)cap, to == 154 ? ui_trf("%s, outside") : ui_trf("%s, inside"), acc_world_zone_name(to));
        return;
    }
    here = wp_name(from);
    there = wp_name(to);
    if (g_in[to].area == AREA_GATE && there[0] != 0) {
        /* a gate stands between two places: the other one is what matters */
        const WzZone *g = wz_get(to);
        int i;

        snprintf(out, (size_t)cap, "%s", there);
        for (i = 0; g != NULL && i < g->ncon; i++) {
            WzExit on;

            if (wz_exit(g, i, &on) && on.to_zone != from && acc_world_zone_name(on.to_zone)[0] != 0
                && strcmp(acc_world_zone_name(on.to_zone), there) != 0
                && strcmp(acc_world_zone_name(on.to_zone), acc_world_zone_name(from)) != 0) {
                snprintf(out, (size_t)cap, "%s, ", there);
                snprintf(out + strlen(out), (size_t)cap - strlen(out), ui_trf("to %s"), acc_world_zone_name(on.to_zone));
                return;
            }
        }
        return;
    }
    if (there[0] != 0 && strcmp(there, here) != 0) {
        snprintf(out, (size_t)cap, "%s", there);
        return;
    }
    if (outdoors(from) != outdoors(to) && there[0] != 0) {
        /* a cave or a tower has one name for its doorstep and its inside */
        snprintf(out, (size_t)cap, outdoors(to) ? ui_trf("%s, outside") : ui_trf("%s, inside"), there);
        return;
    }
    if (outdoors(from) || g_in[from].area == AREA_STREET) {
        inner = there[0] == 0 ? named_inside(to) : NULL;
        if (there[0] != 0) {
            snprintf(out, (size_t)cap, "%s", there);
        } else if (inner != NULL) {
            snprintf(out, (size_t)cap, "%s, ", plain_word(to));
            snprintf(out + strlen(out), (size_t)cap - strlen(out), ui_trf("to %s"), inner);
        } else {
            snprintf(out, (size_t)cap, "%s", plain_word(to));
        }
        return;
    }
    {
        const int way = slope(e);
        const char *word = way > 0 ? ui_tr("stairs up") : way < 0 ? ui_tr("stairs down") : e->type == 2 ? ui_tr("stairs")
                         : e->type == 3 ? ui_tr("door") : ui_tr("passage");

        inner = to != from ? named_inside(to) : NULL;
        if (inner != NULL && (strcmp(inner, here) == 0 || g_in[to].depth < g_in[from].depth)) {
            inner = NULL;
        }
        {
            const char *whither = e->index >= WZ_FALL && g_in[from].area == g_in[to].area ? ui_tr("farther in")
                                : g_in[to].depth < g_in[from].depth ? ui_tr("the way out")
                                : g_in[to].depth > g_in[from].depth && way == 0 ? ui_tr("farther in") : NULL;

            snprintf(out, (size_t)cap, "%s%s%s%s%s", word, whither != NULL ? ", " : "", whither != NULL ? whither : "",
                     inner != NULL ? ", " : "", inner != NULL ? inner : "");
        }
    }
}

/*
 * What a thing is whose words are a sentence.  By the message's number, which
 * is the same in every language and in both versions (zones: words BANK MESSAGE
 * in the trace of EIDOS_ACCESS_WORLD=zones).  "sign": a board whose first line
 * is the start of a sentence, no name.
 */
typedef struct Object { u16 bank, first, last; const char *word; } Object;
static const Object k_object[] = {
    { 20, 25, 25, "blackboard" },
    { 22, 31, 31, "skeleton" }, { 22, 32, 32, "Fossil" }, { 22, 33, 33, "meteorite" }, { 22, 34, 34, "round stone" },
    { 22, 35, 35, "stone plate" }, { 22, 36, 36, "mask" }, { 22, 37, 37, "bones" },
    { 23, 33, 35, "bookshelf" }, { 24, 10, 10, "shelf" }, { 24, 11, 11, "bones" },
    { 48, 2, 7, "book" }, { 49, 4, 4, "company board" },
    { 71, 26, 26, "closed platform" }, { 72, 0, 0, "subway map" }, { 73, 0, 0, "subway map" }, { 74, 0, 0, "subway map" },
    { 75, 0, 0, "subway map" }, { 76, 0, 0, "subway map" }, { 77, 0, 0, "subway map" }, { 78, 0, 0, "subway map" },
    { 79, 0, 0, "subway map" }, { 81, 117, 117, "subway map" }, { 457, 2, 2, "subway map" },
    { 82, 28, 28, "photo" }, { 82, 35, 35, "poster" }, { 102, 7, 7, "elevator, up button" }, { 102, 8, 8, "elevator, down button" },
    { 103, 4, 4, "elevator, up button" }, { 142, 0, 0, "statue" }, { 143, 0, 0, "door" }, { 162, 6, 6, "challenge rock" },
    { 163, 41, 41, "mossy rock" }, { 211, 0, 0, "icy rock" }, { 243, 18, 18, "sign" }, { 243, 20, 20, "sign" }, { 247, 16, 16, "computer" },
    { 297, 0, 0, "basketball" }, { 297, 1, 1, "basketball hoop" }, { 297, 2, 2, "toy box" }, { 297, 3, 3, "skateboard" },
    { 297, 4, 4, "halfpipe" }, { 297, 5, 5, "art panel" }, { 297, 6, 6, "dartboard" }, { 297, 7, 7, "toy trains" }, { 297, 8, 8, "toy box" },
    { 358, 15, 15, "sign" }, { 364, 19, 19, "glass case" }, { 364, 23, 23, "thermometer" }, { 374, 7, 7, "bell" }, { 382, 22, 22, "poster" },
    { 408, 0, 0, "shrine" }, { 430, 59, 59, "game console" }, { 430, 60, 60, "television" }, { 430, 62, 62, "bed" }, { 430, 63, 63, "PC" },
    { 432, 0, 0, "PC" }, { 434, 0, 0, "PC" }, { 435, 47, 47, "photo" }, { 435, 51, 52, "bookshelf" }, { 451, 12, 12, "sign" },
};

static const char *object_word(int zone, u32 msg)
{
    const u32 bank = ZONEDATA_GetMsgArcId((u32)zone);
    size_t i;

    for (i = 0; i < sizeof k_object / sizeof k_object[0]; i++) {
        if (k_object[i].bank == bank && msg >= k_object[i].first && msg <= k_object[i].last) {
            return ui_tr(k_object[i].word);
        }
    }
    return NULL;
}

/* Is a text a name or a title, and no sentence?  One short line without a
 * sentence's end, in any of the game's languages. */
static int is_title(const char *s)
{
    static const char *const ends[] = { ".", "!", "?", ":", "\xE2\x80\xA6", "\xE3\x80\x82", "\xEF\xBC\x81", "\xEF\xBC\x9F" };
    size_t n = strlen(s), i;

    while (n > 0 && s[n - 1] == ' ') {
        n--;
    }
    if (n == 0 || n > 40 || strchr(s, '\n') != NULL) {
        return 0;
    }
    for (i = 0; i < sizeof ends / sizeof ends[0]; i++) {
        const size_t m = strlen(ends[i]);

        if (n >= m && memcmp(s + n - m, ends[i], m) == 0) {
            return 0;
        }
    }
    return 1;
}

int wp_tell;                    /* EIDOS_ACCESS_WORLD=zones: each sign's words and their number */

/* ---- signs and things to look at ---------------------------------------- */

/*
 * What a sign record (BgEventData) is.  A board: "sign" and its first line.
 * A thing that says something when looked at has no name in the game: a word
 * for it (k_object), its text where that is a title, else "something to look
 * at".  A name is a short noun, never a sentence.
 */
void wp_sign(int zone, unsigned script, unsigned type, char *out, int cap)
{
    char text[400], *s;
    u32 msg = 0;
    int kind;

    if (script >= 10405u && script <= 10418u) {
        snprintf(out, (size_t)cap, "%s", ui_tr("elevator panel"));     /* message bank 261: a list of floors */
        return;
    }
    if (script == 2108u) {
        snprintf(out, (size_t)cap, "%s", ui_tr("globe"));       /* upstairs in every Pokemon Center: the Geonet */
        return;
    }
    if (script == 10315u) {
        snprintf(out, (size_t)cap, "%s", ui_tr("cardboard boxes"));     /* a room of a mall (message bank 421) */
        return;
    }
    kind = script_message(zone, script, &msg);
    if (wp_tell && (kind == SIGN_BOARD || kind == SIGN_TEXT) && zone_text(zone, msg, text, (int)sizeof text) != 0) {
        for (s = text; *s != 0; s++) {
            *s = *s == '\n' ? '/' : *s;
        }
        fprintf(stderr, "zones: words %u %u %s %s\n", (unsigned)ZONEDATA_GetMsgArcId((u32)zone), (unsigned)msg, kind == SIGN_BOARD ? "board" : "text", text);
    }
    if (kind == SIGN_STATUE) {
        snprintf(out, (size_t)cap, "%s", ui_tr("gym statue"));
        return;
    }
    if (kind == SIGN_NEWS) {
        snprintf(out, (size_t)cap, "%s", ui_tr("news board"));
        return;
    }
    if (kind == SIGN_BOARD || kind == SIGN_TEXT) {
        const char *word = object_word(zone, msg);

        (void)zone_text(zone, msg, text, (int)sizeof text);
        if (word != NULL) {
            /* a book has a title, in quotes */
            char *title = ZONEDATA_GetMsgArcId((u32)zone) == 48u ? strstr(text, "\xE2\x80\x9C") : NULL;
            size_t n = title != NULL ? strcspn(title + 3, "\"\n") : 0;

            snprintf(out, (size_t)cap, n > 0 ? "%s, %.*s" : "%s", word, (int)n, n > 0 ? title + 3 : "");
            return;
        }
    }
    if (kind == SIGN_BOARD) {
        char *end;

        s = strchr(text, '\n');
        if (s != NULL) {
            *s = 0;
        }
        for (end = text + strlen(text); end > text && strchr("!. :", end[-1]) != NULL; ) {
            *--end = 0;                 /* "Trainer Tips!" */
        }
        snprintf(out, (size_t)cap, text[0] != 0 ? "%s, %s" : "%s", ui_tr("sign"), text);
        return;
    }
    if (kind == SIGN_TEXT && is_title(text)) {
        snprintf(out, (size_t)cap, "%s", text);
        return;
    }
    snprintf(out, (size_t)cap, "%s", type == 1u ? ui_tr("sign") : ui_tr("something to look at"));
}
