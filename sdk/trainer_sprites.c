/*
 * sdk/trainer_sprites.c -- trainer front and back sprite graphics (a/0/7/2 and
 * a/0/7/3 in Black/White; a/0/7/1 and a/0/7/2 in Black 2/White 2).
 *
 * The game's POKEGRA_GetTrainer*ArcIndex functions map a trainer class to a
 * graphic index (8 archive members per graphic).  In Black/White, classes past
 * 0x69 (105) were clamped to 0; in Black 2/White 2, back sprites were limited
 * to a fixed table.
 *
 * A mod can map any trainer class (vanilla or added) to any front or back
 * sprite graphic in eidos/tables/trainer_sprites.txt:
 *
 *     <class> = <front graphic>
 *     back.<class> = <back graphic>
 *
 * A rule can also override the player's own battle back sprite (or front
 * sprite) at runtime via `player_back_sprite` / `player_front_sprite` (-1 for
 * default), enabling multiple playable characters without overwriting vanilla
 * slots.
 */

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "dsmem.h"
#include "types.h"
#include "vfs.h"

#if defined(__GNUC__) || defined(__clang__)
#define GAME_FN __attribute__((weak))
#else
#define GAME_FN
#endif

#ifdef EIDOS_BW2
extern u8 TPOKE_DATA_GetTrainerGraphic(u32 trainerClass, u32 flags) GAME_FN;
#else
#define BW1_TRAINER_GRA_TABLE 0x020A023Cu
#define BW1_TRAINER_CLASS_LAST 0x69u
#endif

typedef struct TrSpriteRow {
    u16 tr_class;
    u16 graphic;
    u8  back;
} TrSpriteRow;

static TrSpriteRow *g_rows;
static u32 g_count, g_cap;
static int g_loaded;
static s32 g_player_back = -1;
static s32 g_player_front = -1;

void bw_trainer_sprites_forget(void)
{
    g_loaded = 0;
}

void bw_trainer_player_sprites_reset(void)
{
    g_player_back = -1;
    g_player_front = -1;
}

s32 bw_trainer_player_back_get(void) { return g_player_back; }
void bw_trainer_player_back_set(s32 g) { g_player_back = g < 0 ? -1 : g; }

s32 bw_trainer_player_front_get(void) { return g_player_front; }
void bw_trainer_player_front_set(s32 g) { g_player_front = g < 0 ? -1 : g; }

static void parse_line(const char *path, u32 line, const char *text)
{
    unsigned cls = 0, gra = 0;
    int back = 0;
    u32 i;

    if (strncmp(text, "back.", 5) == 0) {
        if (sscanf(text + 5, "%u = %u", &cls, &gra) != 2) {
            fprintf(stderr, "eidos: %s:%u: expected `back.<class> = <graphic>`\n", path, (unsigned)line);
            return;
        }
        back = 1;
    } else if (sscanf(text, "%u = %u", &cls, &gra) != 2) {
        fprintf(stderr, "eidos: %s:%u: expected `<class> = <graphic>` or `back.<class> = <graphic>`\n",
                path, (unsigned)line);
        return;
    }
    if (cls > 0xFFFFu || gra > 0xFFFFu) {
        fprintf(stderr, "eidos: %s:%u: a number past 65535\n", path, (unsigned)line);
        return;
    }
    for (i = 0; i < g_count; i++) {
        if (g_rows[i].tr_class == (u16)cls && g_rows[i].back == (u8)back) {
            g_rows[i].graphic = (u16)gra;
            return;
        }
    }
    if (g_count == g_cap) {
        u32 cap = g_cap != 0 ? g_cap * 2u : 32u;
        TrSpriteRow *grown = (TrSpriteRow *)realloc(g_rows, cap * sizeof *grown);

        if (grown == NULL) {
            return;
        }
        g_rows = grown;
        g_cap = cap;
    }
    g_rows[g_count].tr_class = (u16)cls;
    g_rows[g_count].graphic = (u16)gra;
    g_rows[g_count].back = (u8)back;
    g_count++;
}

static void load_table(void)
{
    u32 m;

    g_loaded = 1;
    g_count = 0;
    for (m = 0; m < bw_mod_count(); m++) {
        const char *root = bw_mod_root_at(m);
        char path[1200], line[256];
        FILE *f;
        u32 n = 0;

        if (root == NULL || strlen(root) + 40 > sizeof path) {
            continue;
        }
        (void)bw_mod_table_path(path, sizeof path, root, "trainer_sprites.txt");
        if ((f = fopen(path, "rb")) == NULL) {
            continue;
        }
        while (fgets(line, sizeof line, f) != NULL) {
            char *s = line, *e, *h;

            n++;
            if ((h = strchr(s, '#')) != NULL) {
                *h = '\0';
            }
            while (*s == ' ' || *s == '\t') {
                s++;
            }
            e = s + strlen(s);
            while (e > s && (e[-1] == ' ' || e[-1] == '\t' || e[-1] == '\r' || e[-1] == '\n')) {
                *--e = '\0';
            }
            if (*s != '\0') {
                parse_line(path, n, s);
            }
        }
        fclose(f);
    }
}

static u32 resolve_graphic(u32 trType, u32 flags)
{
    const int is_back = (flags & 1u) != 0u;
    u32 i;

    if (is_back && g_player_back >= 0 && (trType == 0u || trType == 1u)) {
        return (u32)g_player_back;
    }
    if (!is_back && g_player_front >= 0 && (trType == 0u || trType == 1u)) {
        return (u32)g_player_front;
    }
    if (!g_loaded) {
        load_table();
    }
    for (i = 0; i < g_count; i++) {
        if (g_rows[i].tr_class == trType && g_rows[i].back == (u8)is_back) {
            return g_rows[i].graphic;
        }
    }
#ifdef EIDOS_BW2
    if (TPOKE_DATA_GetTrainerGraphic != NULL) {
        return (u32)TPOKE_DATA_GetTrainerGraphic(trType, flags);
    }
    return 0u;
#else
    if (is_back) {
        return trType;
    }
    if (trType <= BW1_TRAINER_CLASS_LAST) {
        const u8 *tbl = (const u8 *)bw_ds_ptr(BW1_TRAINER_GRA_TABLE);

        return tbl != NULL ? (u32)tbl[trType] : 0u;
    }
    return trType;
#endif
}

u32 POKEGRA_GetTrainerCgrArcIndex(u32 trType, u32 flags)  { return resolve_graphic(trType, flags) * 8u; }
u32 POKEGRA_GetTrainerCbrArcIndex(u32 trType, u32 flags)  { return resolve_graphic(trType, flags) * 8u + 1u; }
u32 POKEGRA_GetTrainerCelArcIndex(u32 trType, u32 flags)  { return resolve_graphic(trType, flags) * 8u + 2u; }
u32 POKEGRA_GetTrainerAnmArcIndex(u32 trType, u32 flags)  { return resolve_graphic(trType, flags) * 8u + 3u; }
u32 POKEGRA_GetTrainerMCelArcIndex(u32 trType, u32 flags) { return resolve_graphic(trType, flags) * 8u + 4u; }
u32 POKEGRA_GetTrainerMAnmArcIndex(u32 trType, u32 flags) { return resolve_graphic(trType, flags) * 8u + 5u; }
u32 POKEGRA_GetTrainerNcecArcIndex(u32 trType, u32 flags) { return resolve_graphic(trType, flags) * 8u + 6u; }
u32 POKEGRA_GetTrainerPalArcIndex(u32 trType, u32 flags)  { return resolve_graphic(trType, flags) * 8u + 7u; }
