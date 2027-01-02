/*
 * sdk/mon_deeds.c -- what a Pokemon has done (mon_deeds.h).
 *
 * The overlay functions this file calls by name, for the overlay link
 * (tools/ovlink.py):
 *
 * symbols:
 *   BTL_EVENT_TryGetVar                  0x021D778C  thumb  ov093
 *   BTL_POKEPARAM_GetValue               0x021D59B4  thumb  ov093
 *   BTL_SERVER_FLOW_GetPokeParam         0x021C7CF4  thumb  ov093
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "evolutions.h"
#include "mod_api.h"
#include "mod_state.h"
#include "mon_deeds.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

#define FILE_MAGIC 0x31444542u          /* "BED1" */
#define MOST       1024u
#define SPACE_NAME "eidos.deeds"

struct PokemonParam;
struct BtlServerFlow;
struct BtlPokeParam { struct PokemonParam *mon; };      /* (its first word, btl_pokeparam_types.h) */

extern int BTL_EVENT_TryGetVar(int key, int *out) GAME_FN;
extern int BTL_POKEPARAM_GetValue(struct BtlPokeParam *poke, int value) GAME_FN;
extern struct BtlPokeParam *BTL_SERVER_FLOW_GetPokeParam(struct BtlServerFlow *flow, int pokeId) GAME_FN;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 param, __UINTPTR_TYPE__ arg) GAME_FN;
extern const char *bw_mod_savedata_namespace(void) GAME_FN;             /* sdk/mod_savedata.c */
extern void bw_mod_savedata_set_namespace(const char *ns) GAME_FN;
extern int bw_mod_savedata_load(void *buf, u32 size) GAME_FN;
extern int bw_mod_savedata_store(const void *buf, u32 size) GAME_FN;

enum { P_PERSONALITY = 0x00, P_SPECIES = 0x05, P_OT = 0x07, P_FORM = 0x6F };
#define VALUE_HP 0xD
#define EV_DAMAGED BW_BC_DAMAGED        /* ATTACKER, DEFENDER, MOVE, CRITICAL; the damage is taken */
#define EV_RECOIL  0x50
#define EV_OVER    0x27                 /* POKE: its move is over */
#define EV_USED    BW_BC_MOVE_USED

static BwDeed *g_rec;
static u32 g_n, g_cap;
static int g_read;                      /* the save's file was read */
static u32 g_battle;                    /* the battle the crits are of */
static int g_recoil_of = -1, g_recoil_hp;

static BwDeed *find(u32 personality, u32 ot)
{
    u32 i;

    for (i = 0; i < g_n; i++) {
        if (g_rec[i].personality == personality && g_rec[i].ot == ot) {
            return &g_rec[i];
        }
    }
    return NULL;
}

static int io(void *buf, u32 size, int store)
{
    char before[80];
    const char *ns;
    int rc;

    if (bw_mod_savedata_namespace == NULL || bw_mod_savedata_set_namespace == NULL || bw_mod_savedata_load == NULL
        || bw_mod_savedata_store == NULL) {
        return -1;
    }
    ns = bw_mod_savedata_namespace();
    snprintf(before, sizeof before, "%s", ns != NULL ? ns : "");
    bw_mod_savedata_set_namespace(SPACE_NAME);
    rc = store ? bw_mod_savedata_store(buf, size) : bw_mod_savedata_load(buf, size);
    bw_mod_savedata_set_namespace(before);
    return rc;
}

typedef struct Head { u32 magic, count; } Head;

static void read_file(void)
{
    const u32 room = (u32)sizeof(Head) + MOST * (u32)sizeof(BwDeed);
    u8 *buf;
    Head h;
    int got;

    if (g_read) {
        return;
    }
    g_read = 1;
    if ((buf = (u8 *)malloc(room)) == NULL) {
        return;
    }
    got = io(buf, room, 0);
    if (got >= (int)sizeof h) {
        memcpy(&h, buf, sizeof h);
        if (h.magic == FILE_MAGIC && h.count <= MOST && (u32)got >= sizeof h + h.count * sizeof(BwDeed) && h.count != 0u
            && (g_rec = (BwDeed *)realloc(g_rec, h.count * sizeof *g_rec)) != NULL) {
            memcpy(g_rec, buf + sizeof h, h.count * sizeof *g_rec);
            g_n = g_cap = h.count;
        }
    }
    free(buf);
}

BwDeed *bw_deed_make(u32 personality, u32 ot)
{
    BwDeed *d = find(personality, ot);

    if (d != NULL) {
        return d;
    }
    if (g_n == MOST) {
        memmove(g_rec, g_rec + 1, (MOST - 1u) * sizeof *g_rec);         /* (the oldest goes) */
        g_n--;
    }
    if (g_n == g_cap) {
        const u32 cap = g_cap != 0u ? g_cap * 2u : 16u;
        BwDeed *grown = (BwDeed *)realloc(g_rec, cap * sizeof *grown);

        if (grown == NULL) {
            return NULL;
        }
        g_rec = grown;
        g_cap = cap;
    }
    d = &g_rec[g_n++];
    memset(d, 0, sizeof *d);
    d->personality = personality;
    d->ot = ot;
    return d;
}

const BwDeed *bw_deed_of(u32 personality, u32 ot)
{
    read_file();
    return find(personality, ot);
}

void bw_deeds_clear(void)
{
    g_n = 0;
    g_read = 1;                         /* (a new game: no file of an older one) */
}

void bw_deeds_save_loaded(void)
{
    g_n = 0;
    g_read = 0;
}

void bw_deeds_save(void)
{
    u8 *buf;
    Head h;

    if (g_n == 0u && !g_read) {
        return;
    }
    h.magic = FILE_MAGIC;
    h.count = g_n;
    if ((buf = (u8 *)malloc(sizeof h + g_n * sizeof *g_rec)) == NULL) {
        return;
    }
    memcpy(buf, &h, sizeof h);
    if (g_n != 0u) {
        memcpy(buf + sizeof h, g_rec, g_n * sizeof *g_rec);
    }
    if (g_n != 0u || io(&h, sizeof h, 0) > 0) {
        h.count = g_n;
        (void)io(buf, (u32)(sizeof h + g_n * sizeof *g_rec), 1);
    }
    free(buf);
}

/* The record of a Pokemon a mod's evolution asks deeds of, NULL for any other. */
static BwDeed *of_mon(struct PokemonParam *pp)
{
    if (pp == NULL || POKE_TOOL_GetPartyValue == NULL
        || !bw_evolution_asks_deeds(POKE_TOOL_GetPartyValue(pp, P_SPECIES, 0), POKE_TOOL_GetPartyValue(pp, P_FORM, 0))) {
        return NULL;
    }
    read_file();
    return bw_deed_make(POKE_TOOL_GetPartyValue(pp, P_PERSONALITY, 0), POKE_TOOL_GetPartyValue(pp, P_OT, 0));
}

static void count(u32 n, u16 (*slots)[2], u32 what)
{
    u32 i, least = 0;

    for (i = 0; i < n; i++) {
        if (slots[i][0] == what || slots[i][1] == 0u) {
            least = i;
            break;
        }
        least = slots[i][1] < slots[least][1] ? i : least;
    }
    if (slots[least][0] != what) {
        slots[least][0] = (u16)what;    /* (a full list: the one counted least goes) */
        slots[least][1] = 0;
    }
    slots[least][1] += slots[least][1] < 0xFFFFu;
}

/* ------------------------------------------------------------------ */
/* Where it is counted                                                 */
/* ------------------------------------------------------------------ */

void bw_deeds_frame(void)
{
    static s16 at[2];
    static u32 zone;
    const BwModState *st;
    s16 x = 0, y = 0, z = 0;
    u32 now;
    BwDeed *d;

    if (!bw_evolution_asks_deeds(0u, 0u) || (st = bw_mod_state_table()) == NULL || st->player_pos == NULL
        || st->player_pos(&x, &y, &z) != 0) {
        return;
    }
    now = bw_state_zone();
    if (now == zone && (x != at[0] || z != at[1]) && abs(x - at[0]) + abs(z - at[1]) <= 2
        && (d = of_mon((struct PokemonParam *)bw_state_lead())) != NULL) {
        d->steps += d->steps < 0xFFFFFFFFu;
    }
    zone = now;
    at[0] = x;
    at[1] = z;
}

void bw_deeds_battle_start(void)
{
    u32 i;

    g_battle++;
    g_recoil_of = -1;
    for (i = 0; i < g_n; i++) {
        g_rec[i].crits = 0;
    }
}

static struct BtlPokeParam *poke(void *flow, int key, int *id)
{
    return BTL_EVENT_TryGetVar != NULL && BTL_SERVER_FLOW_GetPokeParam != NULL && BTL_EVENT_TryGetVar(key, id) && *id >= 0
                   && *id < 24 ? BTL_SERVER_FLOW_GetPokeParam((struct BtlServerFlow *)flow, *id) : NULL;
}

/* A Pokemon of the player's party (battle ids 0 to 5), with its record. */
static BwDeed *mine(struct BtlPokeParam *p, int id)
{
    return p != NULL && id < 6 ? of_mon(p->mon) : NULL;
}

void bw_deeds_battle_event(void *flow, int event)
{
    struct BtlPokeParam *a, *b;
    int ia, ib, v;
    BwDeed *d;

    if ((event != EV_DAMAGED && event != EV_RECOIL && event != EV_OVER && event != EV_USED)
        || !bw_evolution_asks_deeds(0u, 0u) || BTL_POKEPARAM_GetValue == NULL) {
        return;
    }
    if (event == EV_OVER) {
        a = poke(flow, BW_BVAR_POKE, &ia);
        if (a != NULL && g_recoil_of == ia && (d = mine(a, ia)) != NULL) {
            v = g_recoil_hp - BTL_POKEPARAM_GetValue(a, VALUE_HP);
            d->recoil = (u16)(d->recoil + v > 0xFFFF ? 0xFFFF : v > 0 ? d->recoil + v : d->recoil);
            d->recoil = BTL_POKEPARAM_GetValue(a, VALUE_HP) == 0 ? 0u : d->recoil;
        }
        g_recoil_of = -1;
        return;
    }
    a = poke(flow, BW_BVAR_ATTACKER, &ia);
    d = mine(a, ia);
    if (event == EV_RECOIL) {
        g_recoil_of = a != NULL ? ia : -1;
        g_recoil_hp = a != NULL ? BTL_POKEPARAM_GetValue(a, VALUE_HP) : 0;
    } else if (event == EV_USED) {
        if (d != NULL && BTL_EVENT_TryGetVar(BW_BVAR_MOVE, &v) && v > 0) {
            count(4u, (u16 (*)[2])d->used, (u32)v);
        }
    } else {
        b = poke(flow, BW_BVAR_DEFENDER, &ib);
        if (d != NULL && BTL_EVENT_TryGetVar(BW_BVAR_CRITICAL, &v) && v != 0) {
            d->crits++;
        }
        if (b != NULL && BTL_POKEPARAM_GetValue(b, VALUE_HP) == 0) {
            if (d != NULL && ib != ia && POKE_TOOL_GetPartyValue != NULL) {
                count(2u, (u16 (*)[2])d->ko, POKE_TOOL_GetPartyValue(b->mon, P_SPECIES, 0));
            }
            if ((d = mine(b, ib)) != NULL) {
                d->recoil = 0;
            }
        }
    }
}
