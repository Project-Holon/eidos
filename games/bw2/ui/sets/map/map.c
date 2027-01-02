/*
 * games/bw2/ui/sets/map/map.c -- what this game's Town Map (ov144
 * TOWNMAP_DrawSelection) says of Join Avenue: the name its owner gave it, and
 * numbers behind the three things there.
 */

#include "ui.h"
#include <stdio.h>
#include <string.h>

#include "game_mem.h"
#include "game_state.h"
#include "game_text.h"
#include "menus/townmap_page.h"
#include "../../own_text.h"

#define WEAK __attribute__((weak))

#define BANK_PLACES   109       /* a/0/0/2: the places' names                  */
#define BANK_MAP      0x179     /* the map's own words                         */
#define BANK_REGION   0x19B     /* line 0x15: "Unova"                          */
#define TEXT_UNOVA    0x15u
#define NAME_CHARS    32

/* JOIN_AVENUE_GetParam (src/game/arm9/resonance_resort_data.h) */
#define PARAM_NAME     0u
#define PARAM_RANK     2u
#define PARAM_NOT_OPEN 7u
/* records: passers-by and guests served */
#define RECORD_PASS    0x7F
#define RECORD_OWN     0x80

extern void *GAMESYSTEM_GetGameData(const void *gs) WEAK;
extern int   ZONEDATA_IsJoinAvenue(u16 zone) WEAK;
extern u32   ZONEDATA_GetPlaceNameId(u32 zone) WEAK;
extern void *GAME_DATA_GetSaveControl(void *gameData) WEAK;
extern void **GAME_DATA_GetAvenueVisitorList(void *gameData) WEAK;
extern void *JOIN_AVENUE_SAVE_GetFromSave(void *save) WEAK;
extern void *JOIN_AVENUE_SAVE_GetInfo(void *avenue) WEAK;
extern void *JOIN_AVENUE_SAVE_GetPersonList(void *avenue) WEAK;
extern void *JOIN_AVENUE_SAVE_GetEntryList(void *avenue) WEAK;
extern u32   JOIN_AVENUE_GetParam(void *info, u32 param, void *buffer) WEAK;
extern u32   JOIN_AVENUE_PERSON_CountUsed(void *list) WEAK;
extern u32   JOIN_AVENUE_ENTRY_CountUsed(void *list) WEAK;
extern void *RECORD_GetFromSave(void *save) WEAK;
extern u32   RECORD_GetCounterClamped(void *record, int index) WEAK;

static void *avenue_of(u32 zone, void **gd, void **save)
{
    if (ZONEDATA_IsJoinAvenue == NULL || !ZONEDATA_IsJoinAvenue((u16)zone) || ui_game_system() == NULL
        || (*gd = GAMESYSTEM_GetGameData(ui_game_system())) == NULL
        || (*save = GAME_DATA_GetSaveControl(*gd)) == NULL) {
        return NULL;
    }
    return JOIN_AVENUE_SAVE_GetFromSave(*save);
}

const char *townmap_region(void)
{
    return ui_game_text(2, OWN_BANK(BANK_REGION), TEXT_UNOVA);
}

void townmap_place_name(u32 zone, char *out, int max)
{
    void *gd, *save, *avenue = avenue_of(zone, &gd, &save);

    if (avenue != NULL) {
        const u16 *name = (const u16 *)(uintptr_t)JOIN_AVENUE_GetParam(JOIN_AVENUE_SAVE_GetInfo(avenue), PARAM_NAME, NULL);

        (void)ui_utf8(name, NAME_CHARS, out, max, 0);
    } else if (ZONEDATA_GetPlaceNameId != NULL) {
        (void)ui_bank_text(2, OWN_BANK(BANK_PLACES), ZONEDATA_GetPlaceNameId(zone), out, max, 0, NULL);
    }
}

/* The game writes the numbers of the avenue in a second column (things 3 to 5): here they follow the words. */
int townmap_place_fact(u32 zone, int i, u32 text, char *out, int max)
{
    void *gd, *save, *avenue = avenue_of(zone, &gd, &save);
    int n;
    u32 count;

    if (avenue != NULL && (i > 2 || JOIN_AVENUE_GetParam(JOIN_AVENUE_SAVE_GetInfo(avenue), PARAM_NOT_OPEN, NULL) != 0)) {
        return 0;
    }
    n = ui_bank_text(2, OWN_BANK(BANK_MAP), text, out, max, 0, NULL);
    if (avenue == NULL || n <= 0) {
        return n > 0;
    }
    if (i == 0) {
        count = JOIN_AVENUE_GetParam(JOIN_AVENUE_SAVE_GetInfo(avenue), PARAM_RANK, NULL);
    } else if (i == 1) {
        void *record = RECORD_GetFromSave(save);

        count = RECORD_GetCounterClamped(record, RECORD_PASS) + RECORD_GetCounterClamped(record, RECORD_OWN);
    } else {
        void **visitors = GAME_DATA_GetAvenueVisitorList(gd);

        count = JOIN_AVENUE_PERSON_CountUsed(JOIN_AVENUE_SAVE_GetPersonList(avenue))
                + JOIN_AVENUE_ENTRY_CountUsed(JOIN_AVENUE_SAVE_GetEntryList(avenue));
        if (visitors != NULL && *visitors != NULL) {
            count += JOIN_AVENUE_PERSON_CountUsed(*visitors);
        }
    }
    n = (int)strlen(out);
    snprintf(out + n, (size_t)(max - n), ": %u", (unsigned)count);
    return 1;
}
