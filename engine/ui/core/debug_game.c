/*
 * engine/ui/core/debug_game.c -- test switches that put the game in a state (the party,
 * the place, an app): EIDOS_DEBUG_*, docs/test-switches.md.
 */

#include "core.h"
#include "game_addr.h"

extern void *GAME_DATA_GetMyParty(const void *gd) __attribute__((weak));
extern void *GAME_DATA_GetMyStatus(void *gd) __attribute__((weak));
extern u32 MYSTATUS_GetId(const void *ms) __attribute__((weak));
extern const u16 *MYSTATUS_GetName(const void *ms) __attribute__((weak));
extern u32 POKEPARTY_GetCount(const void *party) __attribute__((weak));
extern void *POKEPARTY_GetMember(void *party, u32 pos) __attribute__((weak));
extern void POKE_TOOL_SetMoveSlot(void *pp, u16 move, u32 slot) __attribute__((weak));
extern void MISC_SetBadge(void *misc, u32 bit) __attribute__((weak));
extern void *GAME_DATA_GetMiscSave(void *gd) __attribute__((weak));
extern void *GAME_DATA_GetEventWork(const void *gd) __attribute__((weak));
extern void ZONEDATA_SetEventFlag(void *ev, int flagId) __attribute__((weak));
extern u32 POKE_TOOL_GetExpForLevel(u16 species, u16 form, u16 level) __attribute__((weak));
extern void POKE_TOOL_SetPartyValue(void *pp, u32 paramId, uintptr_t value) __attribute__((weak));
extern uintptr_t POKE_TOOL_GetPartyValue(void *pp, u32 paramId, uintptr_t arg) __attribute__((weak));
extern u32 POKE_TOOL_ChangeForm(void *pp, u32 form) __attribute__((weak));
extern u32 POKE_TOOL_GetPlateTypeForwarder(u32 item) __attribute__((weak));
extern u32 POKE_TOOL_GetBoxParamIndex(u32 item) __attribute__((weak));
extern void POKE_TOOL_CalcParam(void *pp) __attribute__((weak));
extern void *POKE_TOOL_Create(u16 species, u16 level, u64 otId, u16 heapId) __attribute__((weak));
extern u32 POKEPARTY_Add(void *party, const void *member) __attribute__((weak));
extern u32 POKEPARTY_RemoveMember(void *party, s32 pos) __attribute__((weak));
extern void *GAME_DATA_GetMyItem(const void *gd) __attribute__((weak));
extern void GAME_DATA_SetSubscreenType(void *gd, u32 type) __attribute__((weak));
extern void *CGEAR_SAVE_GetBlockFromGameData(void *gd) __attribute__((weak));
extern void CGEAR_SAVE_SetObtained(void *cgearSave, u8 value) __attribute__((weak));
extern u32 MYITEM_SAVEDATA_AddItem(void *bag, u16 itemId, u16 quantity, u16 heapId) __attribute__((weak));
#define DEBUG_PARAM_EXP 0x08u           /* POKE_TOOL_PARAM_EXP                  */
#define DEBUG_FIELD_HEAP 0x15u          /* the field's heap                     */

/* How many whiteouts the run has seen (sdk/mod_event_battle.c). */
extern u32 bw_debug_whiteouts __attribute__((weak));

/* The party's size while the field runs; -1 before. */
static int debug_party_count(void)
{
    u8 *gs, *gd;
    void *party;

    if (ui_game_system() == NULL || GAME_DATA_GetMyParty == NULL || POKEPARTY_GetCount == NULL) {
        return -1;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || (gd = *(u8 **)(gs + 0x1C)) == NULL ||
        (party = GAME_DATA_GetMyParty(gd)) == NULL) {
        return -1;
    }
    return (int)POKEPARTY_GetCount(party);
}

/* EIDOS_DEBUG_WHEN (the party, the battle) and EIDOS_DEBUG_MOVE_WHEN (the
 * moves) hold a test switch until the game is there, instead of a frame
 * count: "party:N" the party has N members or more (the starter came:
 * party:1), "whiteout" a whiteout has happened, in battle or in the field,
 * "whiteout:N" N frames have passed since the first one, "whiteout-done"
 * the whiteout's own script (the blackout, the nurse's or the mother's
 * heal) has ended and the field runs with no event (A pressed after that
 * would talk to the nurse again), "field:N" N frames have passed since the
 * field first ran (past its fade-in, when the player can move: field:200).
 * Without the variable the switch is open. */

extern void *GAMESYSTEM_GetEvent(const void *gsys) __attribute__((weak));
int ui_debug_when(const char *env)
{
    static u32 whiteout_frame, field_frame, busy_frame;
    const char *w = ui_getenv(env);    /* (each caller names a literal) */
    unsigned n = 0;
    u32 now = bw_input_frame_number();
    int field = debug_party_count() >= 0;

    if (&bw_debug_whiteouts != NULL && bw_debug_whiteouts > 0u && whiteout_frame == 0u) {
        whiteout_frame = now == 0u ? 1u : now;
    }
    if (field_frame == 0u && field) {
        field_frame = now == 0u ? 1u : now;
    }
    if (!field || (GAMESYSTEM_GetEvent != NULL && ui_game_system() != NULL &&
                   GAMESYSTEM_GetEvent((u8 *)ui_game_system()) != NULL)) {
        busy_frame = now;               /* no field yet, or an event runs */
    }
    if (w == NULL || *w == '\0') {
        return 1;
    }
    if (strcmp(w, "whiteout-done") == 0) {
        return whiteout_frame != 0u && busy_frame > whiteout_frame && now > busy_frame;
    }
    if (strncmp(w, "field", 5) == 0) {
        (void)sscanf(w, "field:%u", &n);
        return field_frame != 0u && now >= field_frame + n;
    }
    if (sscanf(w, "party:%u", &n) == 1) {
        return debug_party_count() >= (int)n;
    }
    if (strncmp(w, "whiteout", 8) == 0) {
        (void)sscanf(w, "whiteout:%u", &n);
        return whiteout_frame != 0u && now >= whiteout_frame + n;
    }
    {
        /* "zone:Z:N": N frames after the player first stood in zone Z with
         * no event running (the Colosseum of a link battle: zone:150:30) */
        static u32 zone_frame;
        unsigned z = 0;

        if (sscanf(w, "zone:%u:%u", &z, &n) == 2) {
            if (zone_frame == 0u && field && now > busy_frame && ui_game_system() != NULL) {
                const u8 *gs = (u8 *)ui_game_system();
                const u8 *gd = gs != NULL ? *(const u8 *const *)(gs + 0x1C) : NULL;
                /* GameData's player work 0 (arm9/game_data.c): the zone id first */
                const u8 *pw = gd != NULL ? gd + 4 + 4 * 0x44 : NULL;

                if (pw != NULL && (unsigned)(pw[0] | (pw[1] << 8)) == z) {
                    zone_frame = now;
                }
            }
            return zone_frame != 0u && now >= zone_frame + n;
        }
    }
    return 0;
}

/* EIDOS_DEBUG_A_UNTIL (a condition as EIDOS_DEBUG_WHEN's): A pressed every
 * 20 frames from EIDOS_DEBUG_A_FROM (a frame, default 0) until the
 * condition opens, through the battles and the texts of a scripted run. */
void ui_debug_a_until(u32 frame)
{
    const char *from = ui_getenv("EIDOS_DEBUG_A_FROM");

    if (ui_getenv("EIDOS_DEBUG_A_UNTIL") == NULL || (from != NULL && frame < (u32)strtoul(from, NULL, 10))) {
        return;
    }
    if (!ui_debug_when("EIDOS_DEBUG_A_UNTIL") && frame % 20u == 0u) {
        eidos_ui_press(BW_KEY_A, 2);
    }
}

/* Tests: EIDOS_DEBUG_SPARE="word,word,...": the spare word of the party's
 * members' records (POKE_TOOL_PARAM 0x72: the battle gimmicks' Tera type,
 * Dynamax level and Gigantamax, sdk/battle_gimmick.h), in the party's order
 * (0: as it is; hex with 0x), set once the field runs. */
void ui_debug_spare(void)
{
    static int done;
    const char *list = ui_getenv("EIDOS_DEBUG_SPARE");
    u8 *gs, *gd;
    void *party;
    u32 n, i;

    if (done || list == NULL || ui_game_system() == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_SetPartyValue == NULL || POKEPARTY_GetMember == NULL || POKEPARTY_GetCount == NULL
        || !ui_debug_when("EIDOS_DEBUG_WHEN")) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL) {
        return;                         /* the field is not running yet    */
    }
    gd = *(u8 **)(gs + 0x1C);
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    done = 1;
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < n && *list != '\0'; i++) {
        u32 word = (u32)strtoul(list, (char **)&list, 0);

        if (word != 0u) {
            POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(party, i), 0x72u, (uintptr_t)word);
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
}

/* Tests: EIDOS_DEBUG_HELD="item,item,...": what the party's members hold, in
 * the party's order (0: as it is), set once the field runs (after
 * EIDOS_DEBUG_PARTY's party, which is made first).  POKE_TOOL_PARAM 6 is the
 * held item. */
void ui_debug_held(void)
{
    static int done;
    static u32 round;
    const char *list = ui_getenv("EIDOS_DEBUG_HELD");
    u8 *gs, *gd;
    void *party;
    u32 n, i;

    if (round != g_ui_debug_round) {
        round = g_ui_debug_round;
        done = 0;
    }
    if (done || list == NULL || ui_game_system() == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_SetPartyValue == NULL || POKEPARTY_GetMember == NULL || POKEPARTY_GetCount == NULL
        || !ui_debug_when("EIDOS_DEBUG_WHEN")) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL) {
        return;                         /* the field is not running yet    */
    }
    gd = *(u8 **)(gs + 0x1C);
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    done = 1;
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < n && *list != '\0'; i++) {
        u32 item = (u32)strtoul(list, (char **)&list, 10);

        if (item != 0u) {
            void *mon = POKEPARTY_GetMember(party, i);
            u32 species;

            POKE_TOOL_SetPartyValue(mon, 6u, (uintptr_t)item);
            /* the form the item gives, as the party menu's give does
             * (ov091 PLIST_MENU_ApplyArceusPlateForm, _ApplyGenesectDriveForm) */
            species = POKE_TOOL_GetPartyValue != NULL ? (u32)POKE_TOOL_GetPartyValue(mon, 5u, 0) : 0u;
            if (POKE_TOOL_ChangeForm != NULL && species == 493u && POKE_TOOL_GetPlateTypeForwarder != NULL) {
                (void)POKE_TOOL_ChangeForm(mon, POKE_TOOL_GetPlateTypeForwarder(item));
            } else if (POKE_TOOL_ChangeForm != NULL && species == 649u && POKE_TOOL_GetBoxParamIndex != NULL) {
                (void)POKE_TOOL_ChangeForm(mon, POKE_TOOL_GetBoxParamIndex(item));
            }
            if (species == 493u || species == 649u) {
                fprintf(stderr, "eidos: debug held: member %u species %u item %u form %u\n", (unsigned)i,
                        (unsigned)species, (unsigned)item, (unsigned)POKE_TOOL_GetPartyValue(mon, 0x6Fu, 0));
            }
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    fprintf(stderr, "eidos: debug held items\n");
}

/* EIDOS_DEBUG_MON="slot:param:value,...": any value of a party member's record (aletheia's PokeToolParam): 0xA0 the
 * HP, 0x9D the condition, 0x3A to 0x3D the PP, 0x4C an Egg, 0x19 on the ribbons, 0x09 the friendship. */
static void debug_mon(void *party)
{
    const char *m = ui_getenv("EIDOS_DEBUG_MON");

    while (m != NULL && *m != '\0' && POKE_TOOL_SetPartyValue != NULL) {
        u32 slot = (u32)strtoul(m, (char **)&m, 0), param, value;

        if (*m != ':') {
            break;
        }
        param = (u32)strtoul(m + 1, (char **)&m, 0);
        if (*m != ':') {
            break;
        }
        value = (u32)strtoul(m + 1, (char **)&m, 0);
        if (slot < POKEPARTY_GetCount(party)) {
            POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(party, slot), param, (uintptr_t)value);
            fprintf(stderr, "eidos: debug mon: member %u value 0x%x = %u\n", (unsigned)slot, (unsigned)param, (unsigned)value);
        }
        if (*m != ',') {
            break;
        }
        m++;
    }
}

/* EIDOS_DEBUG_BADEGG=slot: that party member becomes the Bad Egg a player reported (tests/test_egg_repair.c), a
 * Pansage by its moves: the party menu's RESTORE needs one, and a species caught that fits. */
static void debug_bad_egg(void *party)
{
    static const char k_report[] =
        "00000000040019d0"
    "168cd4087a5a2186a593cb9ad5840a9eea4bedba45a6282443fcb815ea1c7b0c"
    "0d1eeff16fddc39fbbae82d50a9d010167d095a2f2eb96fef4499e58586c7b38"
    "5fe837594139c82cae3715f56e591fbabf9dfc050433ebce80deb1729722ef18"
    "3a84392a21229d0b4d61305344bc22ec2327e483bb5042e188427164b3435b2f";
    const char *v = ui_getenv("EIDOS_DEBUG_BADEGG");
    const u32 slot = v != NULL ? (u32)strtoul(v, NULL, 10) : 6u;
    u8 *rec = slot < POKEPARTY_GetCount(party) ? (u8 *)POKEPARTY_GetMember(party, slot) : NULL;
    u32 i;

    for (i = 0; rec != NULL && i < 0x88u; i++) {
        unsigned b = 0;

        (void)sscanf(k_report + i * 2u, "%2x", &b);
        rec[i] = (u8)b;
    }
    if (rec != NULL) {
        fprintf(stderr, "eidos: debug Bad Egg in slot %u\n", (unsigned)slot);
    }
}

/* EIDOS_DEBUG_BOXES=N: Pokemon go into the PC's boxes until only N places are free. */
extern int BOX_SAVEDATA_CountFreeSlots(void *gameData) __attribute__((weak));
extern int BOX_SAVEDATA_AddPokemon(void *gameData, const void *mon) __attribute__((weak));
extern void *POKE_TOOL_GetBoxParam(void *pp) __attribute__((weak));
extern u32 GFL_HEAP_Free(void *block) __attribute__((weak));
extern void *GAME_DATA_GetBoxManager(void *gd) __attribute__((weak));

static void debug_boxes(void *gd)
{
    const char *v = ui_getenv("EIDOS_DEBUG_BOXES");
    void *mon, *boxes = GAME_DATA_GetBoxManager != NULL ? GAME_DATA_GetBoxManager(gd) : NULL;
    int left = 0;

    if (v == NULL || boxes == NULL || BOX_SAVEDATA_CountFreeSlots == NULL || BOX_SAVEDATA_AddPokemon == NULL
        || POKE_TOOL_GetBoxParam == NULL || POKE_TOOL_Create == NULL || GFL_HEAP_Free == NULL) {
        return;
    }
    mon = POKE_TOOL_Create(506, 5, 0, DEBUG_FIELD_HEAP);
    while (mon != NULL && (left = BOX_SAVEDATA_CountFreeSlots(boxes)) > atoi(v)
           && BOX_SAVEDATA_AddPokemon(boxes, POKE_TOOL_GetBoxParam(mon))) {
    }
    GFL_HEAP_Free(mon);
    fprintf(stderr, "eidos: debug boxes: %d places free\n", left);
}

/* EIDOS_DEBUG_ERROR=net: the error screen of a connection that broke; =halt: the one the game stops on for good. */
extern void GFL_NET_ERR_RaiseFatal(unsigned int messageId) __attribute__((weak));
extern void GFL_NET_ERR_ExitAndHalt(void) __attribute__((weak));

static void debug_error(void)
{
    const char *v = ui_getenv("EIDOS_DEBUG_ERROR");

    if (v != NULL && strcmp(v, "net") == 0 && GFL_NET_ERR_RaiseFatal != NULL) {
        GFL_NET_ERR_RaiseFatal(0);
    } else if (v != NULL && strcmp(v, "halt") == 0 && GFL_NET_ERR_ExitAndHalt != NULL) {
        GFL_NET_ERR_ExitAndHalt();
    }
}

/* EIDOS_DEBUG_MONEY=N, EIDOS_DEBUG_BP=N: that much money, that many Battle Points more. */
extern u32 MISC_AddMoney(void *misc, u32 add) __attribute__((weak));
extern u32 MISC_SubMoney(void *misc, u32 sub) __attribute__((weak));
extern u32 MISC_GetMoney(void *misc) __attribute__((weak));
extern void *SAVE_CONTROL_GetBlock(void *save, u32 block) __attribute__((weak));
extern void BSUBWAY_SCOREDATA_AddBattlePoints(void *score, s32 add) __attribute__((weak));
extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));

static void debug_purse(void *gd)
{
    const char *v = ui_getenv("EIDOS_DEBUG_MONEY");

    if (v != NULL && GAME_DATA_GetMiscSave != NULL && MISC_AddMoney != NULL && MISC_SubMoney != NULL && MISC_GetMoney != NULL) {
        void *misc = GAME_DATA_GetMiscSave(gd);

        (void)MISC_SubMoney(misc, MISC_GetMoney(misc));
        (void)MISC_AddMoney(misc, (u32)atoi(v));
        fprintf(stderr, "eidos: debug money: %u\n", (unsigned)MISC_GetMoney(misc));
    }
    v = ui_getenv("EIDOS_DEBUG_BP");
    if (v != NULL && GAME_DATA_GetSaveControl != NULL && SAVE_CONTROL_GetBlock != NULL && BSUBWAY_SCOREDATA_AddBattlePoints != NULL) {
        BSUBWAY_SCOREDATA_AddBattlePoints(SAVE_CONTROL_GetBlock(GAME_DATA_GetSaveControl(gd), 0x3A), atoi(v));
        fprintf(stderr, "eidos: debug Battle Points: %s more\n", v);
    }
}

void ui_debug_party(void)
{
    static int done;
    static u32 round;
    const char *list = ui_getenv("EIDOS_DEBUG_PARTY");
    u8 *gs, *gd;
    void *party;
    u32 n, i, id;
    u16 lv;

    if (round != g_ui_debug_round) {
        round = g_ui_debug_round;
        done = 0;
    }
    if (list == NULL && (ui_getenv("EIDOS_DEBUG_ITEMS") != NULL || ui_getenv("EIDOS_DEBUG_PARTY_COUNT") != NULL
                         || ui_getenv("EIDOS_DEBUG_PROPS") != NULL || ui_getenv("EIDOS_DEBUG_DEX_NATIONAL") != NULL
                         || ui_getenv("EIDOS_DEBUG_DEX_AT") != NULL || ui_getenv("EIDOS_DEBUG_PARTY_FORM") != NULL
                         || ui_getenv("EIDOS_DEBUG_MOVES") != NULL || ui_getenv("EIDOS_DEBUG_FLAGS") != NULL
                         || ui_getenv("EIDOS_DEBUG_MON") != NULL || ui_getenv("EIDOS_DEBUG_BOXES") != NULL || ui_getenv("EIDOS_DEBUG_BADEGG") != NULL || ui_getenv("EIDOS_DEBUG_ERROR") != NULL
                         || ui_getenv("EIDOS_DEBUG_MONEY") != NULL || ui_getenv("EIDOS_DEBUG_BP") != NULL)) {
        list = "";                      /* items or the count alone */
    }
    if (done || list == NULL || ui_game_system() == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_SetupPartyParam == NULL || POKEPARTY_GetMember == NULL || !ui_debug_when("EIDOS_DEBUG_WHEN")) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL) {
        return;                         /* the field is not running yet    */
    }
    gd = *(u8 **)(gs + 0x1C);
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    done = 1;
    id = GAME_DATA_GetMyStatus != NULL && MYSTATUS_GetId != NULL ? MYSTATUS_GetId(GAME_DATA_GetMyStatus(gd)) : 0;
    lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
    n = POKEPARTY_GetCount(party);
    for (i = 0; i < 6 && *list != '\0'; i++) {
        u16 sp = (u16)strtoul(list, (char **)&list, 10), mlv = lv;
        long short_by = 0;
        u32 form = 0;
        int shiny = 0;
        void *pp;

        if (*list == '.') {
            form = (u32)strtoul(list + 1, (char **)&list, 10);     /* "species.form" */
        }
        if (*list == 's') {
            shiny = 1;                                              /* "species[.form]s" */
            list++;
        }
        if (*list == ':') {
            mlv = (u16)strtoul(list + 1, (char **)&list, 10);
            if (*list == ':') {
                short_by = -strtol(list + 1, (char **)&list, 10);   /* "-N" */
            }
        }
        if (sp != 0) {
            if (i >= n) {
                if (POKE_TOOL_Create == NULL || POKEPARTY_Add == NULL) {
                    break;
                }
                (void)POKEPARTY_Add(party, POKE_TOOL_Create(sp, mlv, id, DEBUG_FIELD_HEAP));
                n = POKEPARTY_GetCount(party);
            }
            pp = POKEPARTY_GetMember(party, i);
            debug_setup_mon(pp, sp, mlv, id, shiny);
            if (ui_getenv("EIDOS_DEBUG_PARTY_OWN") != NULL && MYSTATUS_GetName != NULL && POKE_TOOL_SetPartyValue != NULL) {
                /* the player's own by name too, so a strong one obeys without badges */
                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_OT_NAME, (uintptr_t)MYSTATUS_GetName(GAME_DATA_GetMyStatus(gd)));
            }
            if (form != 0 && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_FORM, (uintptr_t)form);
                POKE_TOOL_CalcParam(pp);
            }
            if (short_by > 0 && POKE_TOOL_GetExpForLevel != NULL && POKE_TOOL_SetPartyValue != NULL
                && POKE_TOOL_CalcParam != NULL && mlv < 100) {
                u32 next = POKE_TOOL_GetExpForLevel(sp, 0, (u16)(mlv + 1));

                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_EXP, (uintptr_t)(next - (u32)short_by));
                POKE_TOOL_CalcParam(pp);
            }
            fprintf(stderr, "eidos: debug party slot %u = species %u lv %u%s\n", (unsigned)i, (unsigned)sp,
                    (unsigned)mlv, short_by > 0 ? " (short of the next level)" : "");
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    /* EIDOS_DEBUG_PARTY_FORM="slot.form,...": the party member in that slot
     * (the same Pokemon) changes to that form, as a form change does */
    if (ui_getenv("EIDOS_DEBUG_PARTY_FORM") != NULL && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_PARTY_FORM");

        while (*m >= '0' && *m <= '9') {
            u32 slot = (u32)strtoul(m, (char **)&m, 10), form = 0;

            if (*m == '.') {
                form = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            if (slot < POKEPARTY_GetCount(party)) {
                void *pp = POKEPARTY_GetMember(party, slot);

                POKE_TOOL_SetPartyValue(pp, DEBUG_PARAM_FORM, (uintptr_t)form);
                POKE_TOOL_CalcParam(pp);
                fprintf(stderr, "eidos: debug party slot %u to form %u\n", (unsigned)slot, (unsigned)form);
            }
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_PARTY_COUNT=N: the party keeps its first N members (a
     * one-Pokemon party for the whiteout tests: A alone cannot pick the
     * next Pokemon after a faint) */
    if (ui_getenv("EIDOS_DEBUG_PARTY_COUNT") != NULL && POKEPARTY_RemoveMember != NULL && POKEPARTY_GetCount != NULL) {
        u32 keep = (u32)strtoul(ui_getenv("EIDOS_DEBUG_PARTY_COUNT"), NULL, 10);

        while (keep >= 1u && POKEPARTY_GetCount(party) > keep) {
            (void)POKEPARTY_RemoveMember(party, (s32)POKEPARTY_GetCount(party) - 1);
        }
        fprintf(stderr, "eidos: debug party: %u member(s)\n", (unsigned)POKEPARTY_GetCount(party));
    }
    /* EIDOS_DEBUG_MOVES="move,move,move,move": the first member's moves,
     * slot by slot (0 keeps a slot's move), each with its full PP.  (The
     * "member:move:slot,..." form is read below.) */
    if (ui_getenv("EIDOS_DEBUG_MOVES") != NULL && strchr(ui_getenv("EIDOS_DEBUG_MOVES"), ':') == NULL &&
        POKE_TOOL_SetMoveSlot != NULL && POKEPARTY_GetCount(party) > 0) {
        const char *m = ui_getenv("EIDOS_DEBUG_MOVES");
        u32 slot;

        for (slot = 0; slot < 4 && *m != '\0'; slot++) {
            u32 move = (u32)strtoul(m, (char **)&m, 10);

            if (move != 0u) {
                POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, 0), (u16)move, slot);
                fprintf(stderr, "eidos: debug move slot %u = move %u\n", (unsigned)slot, (unsigned)move);
            }
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_ITEMS="item:count,...": into the bag */
    if (ui_getenv("EIDOS_DEBUG_ITEMS") != NULL && GAME_DATA_GetMyItem != NULL && MYITEM_SAVEDATA_AddItem != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_ITEMS");
        unsigned item, count;
        int used;

        while (sscanf(m, "%u:%u%n", &item, &count, &used) == 2) {
            u32 ok = MYITEM_SAVEDATA_AddItem(GAME_DATA_GetMyItem(gd), (u16)item, (u16)count, DEBUG_FIELD_HEAP);

            fprintf(stderr, "eidos: debug item %u x%u %s\n", item, count, ok ? "added" : "refused");
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    /* EIDOS_DEBUG_PROPS=N: the first N Musical props owned (of 100) */
    if (ui_getenv("EIDOS_DEBUG_PROPS") != NULL) {
        extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));
        extern void *MUSICAL_SAVE_GetFromSave(void *save) __attribute__((weak));
        extern void MUSICAL_SAVE_AddProp(void *musical, u32 prop) __attribute__((weak));

        if (GAME_DATA_GetSaveControl != NULL && MUSICAL_SAVE_GetFromSave != NULL && MUSICAL_SAVE_AddProp != NULL) {
            void *ms = MUSICAL_SAVE_GetFromSave(GAME_DATA_GetSaveControl(gd));
            int nprops = atoi(ui_getenv("EIDOS_DEBUG_PROPS")), k;

            for (k = 0; ms != NULL && k < nprops && k < 100; k++) {
                MUSICAL_SAVE_AddProp(ms, (u32)k);
            }
            fprintf(stderr, "eidos: debug props: the first %d owned\n", nprops);
        }
    }
    /* EIDOS_DEBUG_DEX_NATIONAL=1: the National Pokedex obtained and shown */
    if (ui_getenv("EIDOS_DEBUG_DEX_NATIONAL") != NULL && atoi(ui_getenv("EIDOS_DEBUG_DEX_NATIONAL")) != 0) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void *ZUKAN_SAVE_EnableNationalDex(void *pZukan) __attribute__((weak));
        extern void ZUKAN_SAVE_SetViewMode(void *pZukan, u32 value) __attribute__((weak));
        extern void *ZUKAN_SAVE_SetDexObtained(void *pZukan) __attribute__((weak));

        if (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_EnableNationalDex != NULL && ZUKAN_SAVE_SetViewMode != NULL) {
            void *z = ZUKAN_SAVE_GetFromGameData(gd);

            (void)ZUKAN_SAVE_EnableNationalDex(z);
            ZUKAN_SAVE_SetViewMode(z, 1);
            if (ZUKAN_SAVE_SetDexObtained != NULL) {
                (void)ZUKAN_SAVE_SetDexObtained(z);     /* the list's Search */
            }
            fprintf(stderr, "eidos: debug dex: the National Pokedex\n");
        }
    }
    /* EIDOS_DEBUG_DEX_AT=N: the Pokedex opens on species N (the save's last
     * species shown) */
    if (ui_getenv("EIDOS_DEBUG_DEX_AT") != NULL && atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")) > 0) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void ZUKAN_SAVE_SetLastViewedSpecies(void *pZukan, u32 value) __attribute__((weak));

        if (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_SetLastViewedSpecies != NULL) {
            ZUKAN_SAVE_SetLastViewedSpecies(ZUKAN_SAVE_GetFromGameData(gd), (u32)atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")));
            fprintf(stderr, "eidos: debug dex: at species %d\n", atoi(ui_getenv("EIDOS_DEBUG_DEX_AT")));
        }
    }
    /* EIDOS_DEBUG_DEX_SEEN="species.form[-last][s],...": those forms seen
     * (shiny with an "s"), as a sighting marks them (sdk/dex_save.c) */
    if (ui_getenv("EIDOS_DEBUG_DEX_SEEN") != NULL) {
        extern void *ZUKAN_SAVE_GetFromGameData(void *gameData) __attribute__((weak));
        extern void ZUKAN_SAVE_SetSeenGenderFlag(void *pZukan, u32 species, int sel, int half) __attribute__((weak));
        extern void ZUKAN_SAVE_SetSeenFormFlag(void *pZukan, u32 species, u32 sel, u32 shiny, u32 form)
            __attribute__((weak));
        const char *m = ui_getenv("EIDOS_DEBUG_DEX_SEEN");

        while (ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_SetSeenGenderFlag != NULL
               && ZUKAN_SAVE_SetSeenFormFlag != NULL && *m != '\0') {
            void *z = ZUKAN_SAVE_GetFromGameData(gd);
            u32 sp = (u32)strtoul(m, (char **)&m, 10), first = 0, last, f;
            int shiny = 0;

            if (*m == '.') {
                first = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            last = first;
            if (*m == '-') {
                last = (u32)strtoul(m + 1, (char **)&m, 10);
            }
            if (*m == 's') {
                shiny = 1;
                m++;
            }
            if (sp == 0) {
                break;
            }
            ZUKAN_SAVE_SetSeenGenderFlag(z, sp, 0, shiny);
            for (f = first; f <= last; f++) {
                ZUKAN_SAVE_SetSeenFormFlag(z, sp, 0, (u32)shiny, f);
            }
            fprintf(stderr, "eidos: debug dex: species %u forms %u-%u seen%s\n", (unsigned)sp, (unsigned)first,
                    (unsigned)last, shiny ? " (shiny)" : "");
            while (*m == ',' || *m == ' ') {
                m++;
            }
        }
    }
    /* EIDOS_DEBUG_FLAGS="hex,hex": event flags set (0x961 and 0x962 give
     * the field menu its POKEMON and POKEDEX buttons) */
    if (ui_getenv("EIDOS_DEBUG_FLAGS") != NULL && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_FLAGS");
        unsigned flag;
        int used;

        while (sscanf(m, "%x%n", &flag, &used) == 1) {
            ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), (int)flag);
            fprintf(stderr, "eidos: debug flag 0x%x set\n", flag);
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    /* EIDOS_DEBUG_CGEAR: the C-Gear obtained and on the bottom screen of
     * the next field (a warp after it shows it) */
    if (ui_getenv("EIDOS_DEBUG_CGEAR") != NULL && GAME_DATA_SetSubscreenType != NULL
        && CGEAR_SAVE_SetObtained != NULL && CGEAR_SAVE_GetBlockFromGameData != NULL) {
        CGEAR_SAVE_SetObtained(CGEAR_SAVE_GetBlockFromGameData(gd), 1);
        GAME_DATA_SetSubscreenType(gd, 0);
        fprintf(stderr, "eidos: debug C-Gear\n");
    }
    /* EIDOS_DEBUG_MOVES="member:move:slot,...": teach moves */
    if (ui_getenv("EIDOS_DEBUG_MOVES") != NULL && POKE_TOOL_SetMoveSlot != NULL) {
        const char *m = ui_getenv("EIDOS_DEBUG_MOVES");
        unsigned mem, mv, sl;
        int used;

        while (sscanf(m, "%u:%u:%u%n", &mem, &mv, &sl, &used) == 3) {
            if (mem < n) {
                POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, mem), (u16)mv, sl);
                fprintf(stderr, "eidos: debug member %u move %u in slot %u\n", mem, mv, sl);
            }
            m += used;
            if (*m != ',') break;
            m++;
        }
    }
    debug_mon(party);
    debug_bad_egg(party);
    debug_boxes(gd);
    debug_purse(gd);
    debug_error();
    /* EIDOS_DEBUG_UNLOCK: the eight badges and every fly destination (the
     * arrival flags of ov010's warp table d_02170FEC, 17 entries of 0x14
     * bytes: u16 flag, u16 bits (bit 0: a fly destination)) */
    if (ui_getenv("EIDOS_DEBUG_UNLOCK") != NULL && MISC_SetBadge != NULL && GAME_DATA_GetMiscSave != NULL
        && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
        const u8 *tab = (const u8 *)(uintptr_t)GA_OV010_FLY_WARPS;

        for (i = 0; i < 8; i++) {
            MISC_SetBadge(GAME_DATA_GetMiscSave(gd), i);
        }
        for (i = 0; i < 17; i++) {
            const u8 *e = tab + i * 0x14;
            u16 flag = (u16)(e[0] | (e[1] << 8));

            if ((e[2] & 1) != 0) {
                ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), flag);
                fprintf(stderr, "eidos: debug fly destination flag %u (zone %u)\n", flag, (unsigned)(e[4] | (e[5] << 8)));
            }
        }
    }
}

/* The save file cannot be written (a folder the system refuses, a full
 * disk): the game believes it saved, but the progress is only in memory.
 * A warning shows at the top of the window for a few seconds, so the
 * player knows not to quit (sdk/arm7/fs.c retries on its own); it shows
 * again if writes fail again after one succeeds. */

/* Tests: EIDOS_DEBUG_WARP="zone x y z dir" (map units, dir 0 up
 * 1 down 2 left 3 right) warps the player there through the game's own
 * map change, once the field has run 60 frames with no event. */
extern void *EVENT_MAPCHANGE_CreateWarpEventPlain(void *gsys, void *fieldMap, u16 zoneId, const s32 *pos, short dir) __attribute__((weak));
extern void GAMESYSTEM_SetEvent(void *gsys, void *event) __attribute__((weak));
extern u8 GAME_DATA_GetWeatherId(const void *gameData) __attribute__((weak));
extern u8 GAME_DATA_GetSeason(const void *gameData) __attribute__((weak));
extern u8 COMM_PLAYER_SUPPORT_GetSeasonFromClock(void) __attribute__((weak));
extern void COMM_PLAYER_SUPPORT_SetSeason(void *gameData, s32 season) __attribute__((weak));

void ui_debug_warp(void)
{
    static int done, wait, after;
    static u32 round;
    const char *at = ui_getenv("EIDOS_DEBUG_WARP");
    unsigned z, d;
    float x, y, zz;
    s32 pos[3];
    u8 *gs;
    void *ev;

    if (round != g_ui_debug_round) {
        round = g_ui_debug_round;
        done = wait = after = 0;
    }
    if (done && at != NULL && ++after == 240) {
        /* where the player stands once the new map runs: the height the
         * battle tests use (GameData's player work, fx32 x y z at +4) */
        u8 *gd = *(u8 **)((u8 *)ui_game_system() + 0x1C);
        const s32 *p = (const s32 *)(gd + 4 + 4 * 0x44 + 4);

        fprintf(stderr, "eidos: debug warp arrived at (%.1f, %.1f, %.1f)\n", p[0] / 4096.0, p[1] / 4096.0, p[2] / 4096.0);
        if (GAME_DATA_GetWeatherId != NULL && GAME_DATA_GetSeason != NULL && COMM_PLAYER_SUPPORT_GetSeasonFromClock != NULL) {
            /* (the weather the game stored for the place: the calendar's when the two seasons agree) */
            fprintf(stderr, "eidos: debug warp weather %u, season %u (the save's) %u (the clock's)\n", (unsigned)GAME_DATA_GetWeatherId(gd),
                    (unsigned)GAME_DATA_GetSeason(gd), (unsigned)COMM_PLAYER_SUPPORT_GetSeasonFromClock());
        }
    }
    if (done || at == NULL || ui_game_system() == NULL || EVENT_MAPCHANGE_CreateWarpEventPlain == NULL
        || GAMESYSTEM_SetEvent == NULL || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < 60 || sscanf(at, "%u %f %f %f %u", &z, &x, &y, &zz, &d) != 5) {
        return;
    }
    done = 1;
    pos[0] = (s32)(x * 4096.0f);
    pos[1] = (s32)(y * 4096.0f);
    pos[2] = (s32)(zz * 4096.0f);
    if (ui_getenv("EIDOS_DEBUG_WARP_SEASON") != NULL && COMM_PLAYER_SUPPORT_SetSeason != NULL
        && COMM_PLAYER_SUPPORT_GetSeasonFromClock != NULL) {
        /* The plain warp has no season check (the game's own map changes have one,
         * EVENT_MAPCHANGE_CheckSeasonChange): EIDOS_DEBUG_WARP_SEASON=1 takes the season from the clock here, as
         * that check ends, so a test with EIDOS_RTC sees the place in that date's season and calendar weather. */
        COMM_PLAYER_SUPPORT_SetSeason(*(void **)(gs + 0x1C), (s32)COMM_PLAYER_SUPPORT_GetSeasonFromClock());
    }
    ev = EVENT_MAPCHANGE_CreateWarpEventPlain(gs, *(void **)(gs + 0x20), (u16)z, pos, (short)d);
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug warp to zone %u (%.0f, %.0f, %.0f)\n", z, (double)x, (double)y, (double)zz);
    }
}

u32 g_ui_debug_round;

/* The test script's `warp`, as often as it likes, and its `work` and `flag`. */
extern void ZONEDATA_ResetEventFlag(void *ev, int flagId) __attribute__((weak));
extern u16 *ZONEDATA_GetEventWorkAddress(void *ev, u32 id) __attribute__((weak));

void ui_debug_warp_to(u32 zone, int x, int height, int z)
{
    u8 *gs = (u8 *)ui_game_system();
    s32 pos[3];
    void *ev;

    if (gs == NULL || *(void **)(gs + 0x20) == NULL || EVENT_MAPCHANGE_CreateWarpEventPlain == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        fprintf(stderr, "eidos: debug warp: not now\n");
        return;
    }
    pos[0] = x * 0x10000 + 0x8000;
    pos[1] = height * 0x1000;
    pos[2] = z * 0x10000 + 0x8000;
    ev = EVENT_MAPCHANGE_CreateWarpEventPlain(gs, *(void **)(gs + 0x20), (u16)zone, pos, 0);
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
    }
}

void ui_debug_event(int flag, u32 id, u32 value)
{
    u8 *gs = (u8 *)ui_game_system();
    void *work = gs != NULL && GAME_DATA_GetEventWork != NULL ? GAME_DATA_GetEventWork(*(void **)(gs + 0x1C)) : NULL;

    if (work == NULL) {
        return;
    }
    if (flag && value != 0u && ZONEDATA_SetEventFlag != NULL) {
        ZONEDATA_SetEventFlag(work, (int)id);
    } else if (flag && value == 0u && ZONEDATA_ResetEventFlag != NULL) {
        ZONEDATA_ResetEventFlag(work, (int)id);
    } else if (!flag && ZONEDATA_GetEventWorkAddress != NULL) {
        u16 *at = ZONEDATA_GetEventWorkAddress(work, id);

        if (at != NULL) {
            *at = (u16)value;
        }
    }
}

extern void *GAME_DATA_GetFieldSave(const void *gameData) __attribute__((weak));
extern s32  *GIMMICK_WORK_GetWork(void *gimmick, u32 id) __attribute__((weak));
extern s32   GIMMICK_WORK_GetId(void *gimmick) __attribute__((weak));

/* Only the state of the map that is up; the models follow at the next way in. */
void ui_debug_gimmick(u32 id, u32 word, u32 value)
{
    u8 *gs = (u8 *)ui_game_system();
    void *save = gs != NULL && GAME_DATA_GetFieldSave != NULL ? GAME_DATA_GetFieldSave(*(void **)(gs + 0x1C)) : NULL;

    if (save == NULL || GIMMICK_WORK_GetWork == NULL || GIMMICK_WORK_GetId == NULL || GIMMICK_WORK_GetId(save) != (s32)id || word >= 32u) {
        fprintf(stderr, "eidos: debug gimmick: not here\n");
        return;
    }
    GIMMICK_WORK_GetWork(save, id)[word] = (s32)value;
}

/*
 * Tests: EIDOS_DEBUG_BEACONS=N puts N passers-by (up to 30, the log's size) in the C-Gear's Tag Log, once the field
 * has run 60 frames with no event.  Each is the player's own beacon (GAME_BEACON_BuildMyInfo) with another trainer
 * number, name, look, game version and news, handed to the game's own receiver (GAME_BEACON_ReceiveInfo) as one
 * heard over the wireless is.  A test run hears none, so its Tag Log is empty without this.
 *
 * The beacon's block is src/game/arm9/game_beacon_types.h's GameBeaconInfo (0x5C bytes): the sex is the top bit
 * of +0x03; the word at +0x0C holds the game version (6 bits), the trainer's look (3), the research rank (3), the
 * favourite colour (4), the play hours (10) and minutes (6); the trainer number is at +0x10, the name at +0x12
 * (7 characters), the news' number at +0x30, its Pokemon at +0x32 and its value or nickname at +0x34.
 */

extern void GAME_BEACON_BuildMyInfo(void *info, void *gameData) __attribute__((weak));
extern int GAME_BEACON_ReceiveInfo(const void *info) __attribute__((weak));

void ui_debug_beacons(void)
{
    static const struct {
        const char *name;
        u8 sex, look, version, rank, colour;
        u16 hours, action, mon, value;
        const char *nick;
    } k_who[8] = {
        { "LENA",    1, 0, 20, 0,  2,  12, 0x01,   0,   0, NULL },      /* (passing by) */
        { "MARCO",   0, 1, 21, 1,  5,  48, 0x0E, 504,   0, NULL },      /* caught a Patrat */
        { "YUI",     1, 2, 21, 2,  9, 120, 0x10,   0,   0, "Momo" },    /* a Pokemon grew a level */
        { "ANTOINE", 0, 3, 20, 3, 12, 301, 0x11, 496,   0, "Leaf" },    /* a Pokemon evolved (into Servine) */
        { "SOFIA",   1, 4, 20, 0,  7,  75, 0x14,   0,  75, NULL },      /* play time */
        { "KENJI",   0, 5, 21, 4,  1, 512, 0x23,   0,  17, NULL },      /* used an item (a Potion) */
        { "NOOR",    1, 6, 21, 5, 14,   3, 0x0E, 519,   0, NULL },      /* caught a Pidove */
        { "OLE",     0, 7, 20, 1,  3, 999, 0x01,   0,   0, NULL }
    };
    static int done, wait;
    const char *n = ui_getenv("EIDOS_DEBUG_BEACONS");
    u8 *gs;
    int count, i;

    if (done || n == NULL || ui_game_system() == NULL || GAME_BEACON_BuildMyInfo == NULL
        || GAME_BEACON_ReceiveInfo == NULL || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 300 : 60)) {
        return;
    }
    done = 1;
    count = atoi(n);
    count = count < 0 ? 0 : count > 30 ? 30 : count;
    for (i = 0; i < count; i++) {
        const unsigned w = (unsigned)i % 8u;
        u8 b[0x5C];
        u32 word;
        unsigned k;

        memset(b, 0, sizeof b);
        GAME_BEACON_BuildMyInfo(b, *(void **)(gs + 0x1C));
        b[0x03] = (u8)((b[0x03] & 0x7Fu) | (k_who[w].sex << 7));
        word = (u32)k_who[w].version | ((u32)k_who[w].look << 6) | ((u32)k_who[w].rank << 9)
               | ((u32)k_who[w].colour << 12) | ((u32)((k_who[w].hours + (unsigned)i / 8u) & 0x3FFu) << 16)
               | ((u32)((unsigned)i * 7u % 60u) << 26);
        memcpy(b + 0x0C, &word, 4);
        b[0x10] = (u8)(1000 + i);
        b[0x11] = (u8)((1000 + i) >> 8);
        for (k = 0; k < 7u; k++) {
            /* (the game's text is UTF-16 with 0xFFFF at its end; a second round of the eight gets a number) */
            const char *s = k_who[w].name;
            const unsigned len = (unsigned)strlen(s);
            u16 ch = k < len ? (u16)(u8)s[k] : (k == len && i >= 8 && len < 6u) ? (u16)('1' + i / 8) : 0xFFFFu;

            memcpy(b + 0x12 + k * 2u, &ch, 2);
            if (ch == 0xFFFFu) {
                break;
            }
        }
        memcpy(b + 0x30, &k_who[w].action, 2);
        memcpy(b + 0x32, &k_who[w].mon, 2);
        memset(b + 0x34, 0, 20);
        if (k_who[w].nick != NULL) {
            const char *s = k_who[w].nick;

            for (k = 0; k < 10u; k++) {
                u16 ch = s[k] != '\0' ? (u16)(u8)s[k] : 0xFFFFu;

                memcpy(b + 0x34 + k * 2u, &ch, 2);
                if (ch == 0xFFFFu) {
                    break;
                }
            }
        } else {
            memcpy(b + 0x34, &k_who[w].value, 2);
        }
        (void)GAME_BEACON_ReceiveInfo(b);
    }
    fprintf(stderr, "eidos: debug beacons: %d passers-by handed to the Tag Log\n", count);
}

/*
 * Tests: EIDOS_DEBUG_CUTIN starts one of the game's field cut-ins (ov021
 * FLD3D_CI) the way its script commands do, once the field has run 90
 * frames with no event (after EIDOS_DEBUG_WARP's map change), or the frames
 * a third number gives ("item 621 300"):
 *   "item N"  a key item's (SCRCMD_StartFld3dCiByTable: the item's row of
 *             the 17-row table; the port is told the item as the patched
 *             command tells it)
 *   "seq N"   a sequence by its id (SCRCMD_StartFld3dCi)
 *   "mon P"   party member P's (SCRCMD_StartFld3dCiByVar: the field moves'
 *             cut-in, Cut and the others)
 */

extern void *ov021_FIELDMAP_GetFld3dCi(void *fieldMap) __attribute__((weak));
extern void *ov021_FLD3D_CI_StartSequence(void *gameSystem, void *ci, int sequenceId) __attribute__((weak));
extern void *ov021_FLD3D_CI_StartPartyMemberSequence(void *gameSystem, void *ci, int partyPos) __attribute__((weak));
extern void bw_ui_cutin_item(u32 item) __attribute__((weak));
/* ov021's 17-row key table, through the pointers the build gives overlay
 * data (rows of two u16: the item, then at +2 the sequence id) */
extern void *bw_dsref_ov021_gFld3dCiKeyTable __attribute__((weak));

void ui_debug_cutin(void)
{
    static int done, wait;
    const char *at = ui_getenv("EIDOS_DEBUG_CUTIN");
    char kind[8];
    unsigned n, quiet = 90;
    u8 *gs;
    void *ci, *ev = NULL;

    if (done || at == NULL || ui_game_system() == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov021_FIELDMAP_GetFld3dCi == NULL
        || ov021_FLD3D_CI_StartSequence == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (sscanf(at, "%7s %u %u", kind, &n, &quiet) < 2 || ++wait < (int)quiet) {
        return;
    }
    if (ui_getenv("EIDOS_DEBUG_WARP") != NULL && wait < 200) {
        return;                         /* the warp first, then a settled field */
    }
    done = 1;
    ci = ov021_FIELDMAP_GetFld3dCi(*(void **)(gs + 0x20));
    if (ci == NULL) {
        return;
    }
    if (strcmp(kind, "item") == 0 && &bw_dsref_ov021_gFld3dCiKeyTable != NULL
        && bw_dsref_ov021_gFld3dCiKeyTable != NULL) {
        const unsigned short *tab = (const unsigned short *)bw_dsref_ov021_gFld3dCiKeyTable;
        int i;

        for (i = 0; i < 17; i++) {
            if (tab[i * 2] == n) {
                ev = ov021_FLD3D_CI_StartSequence(gs, ci, (unsigned char)tab[i * 2 + 1]);
                if (ev != NULL && bw_ui_cutin_item != NULL) {
                    bw_ui_cutin_item(n);
                }
                break;
            }
        }
    } else if (strcmp(kind, "seq") == 0) {
        ev = ov021_FLD3D_CI_StartSequence(gs, ci, (int)(n & 0xFFu));
    } else if (strcmp(kind, "mon") == 0 && ov021_FLD3D_CI_StartPartyMemberSequence != NULL) {
        ev = ov021_FLD3D_CI_StartPartyMemberSequence(gs, ci, (int)(n & 0xFFu));
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
    }
    fprintf(stderr, "eidos: debug cut-in %s %u at input frame %u%s\n", kind, n,
            (unsigned)bw_input_frame_number(), ev != NULL ? "" : ": not started");
}

/* Tests: EIDOS_DEBUG_WHERE=1 logs the zone and the place the player stands
 * once the field has run 120 frames with no event, in the form
 * EIDOS_DEBUG_WARP takes, so a test can start from the same spot with any
 * save (GameData's player work: zone at +0, fx32 x y z at +4). */
void ui_debug_where(void)
{
    static int done, wait;
    u8 *gs, *gd;
    const u8 *pw;
    const s32 *p;

    if (done || ui_getenv("EIDOS_DEBUG_WHERE") == NULL || ui_game_system() == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < 120) {
        return;
    }
    done = 1;
    gd = *(u8 **)(gs + 0x1C);
    pw = gd + 4 + 4 * 0x44;
    p = (const s32 *)(pw + 4);
    fprintf(stderr, "eidos: debug where: EIDOS_DEBUG_WARP=\"%u %.0f %.0f %.0f 1\"\n",
            (unsigned)(pw[0] | (pw[1] << 8)), p[0] / 4096.0, p[1] / 4096.0, p[2] / 4096.0);
}

/* Tests: EIDOS_EVENT_LOG=1 logs the running game event's chain (each
 * event's function, innermost first) whenever it changes, as offsets from
 * GAMESYSTEM_GetEvent: `nm` on the program gives that function's address,
 * and the sum names the event's.  To find which code runs a scene. */
void ui_event_log(void)
{
    static uintptr_t last[4];
    uintptr_t now[4] = { 0, 0, 0, 0 };
    const u8 *gs, *ev;
    int i;

    if (ui_getenv("EIDOS_EVENT_LOG") == NULL || ui_game_system() == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    ev = gs != NULL ? (const u8 *)GAMESYSTEM_GetEvent(gs) : NULL;
    for (i = 0; i < 4 && ev != NULL; i++) {
        now[i] = *(const uintptr_t *)(ev + sizeof(void *));      /* GameEvent func */
        ev = *(const u8 * const *)ev;                            /* parent */
    }
    if (memcmp(now, last, sizeof now) != 0) {
        memcpy(last, now, sizeof now);
        fprintf(stderr, "eidos: event at frame %u:", (unsigned)bw_input_frame_number());
        for (i = 0; i < 4 && now[i] != 0; i++) {
            fprintf(stderr, " %+ld", (long)(now[i] - (uintptr_t)GAMESYSTEM_GetEvent));
        }
        fprintf(stderr, "\n");
    }
}

/* Tests: EIDOS_DEBUG_SCRIPT="ID" runs the game's script ID (a global
 * script: the vending machine's 10400, the shared ones from 2000) as the
 * game starts a script, its work values first set from the "VAR=VALUE"
 * pairs after the ID (hex: "2801 8000=11 8001=1" gives a Potion through the
 * shared item script), once the field has run 90 frames with no event
 * (after EIDOS_DEBUG_WARP's arrival when both are set), so a test reaches
 * a screen the story puts far away. */

extern void *ov010_SCRIPT_SYS_CreateScriptEventSimple(void *gsys, u16 scriptId, void *target, int reserved)
    __attribute__((weak));
extern void *ov010_SCRIPT_SYS_GetEventScriptWork(void *event) __attribute__((weak));
extern int ov010_SCRIPT_WORK_SetWorkValue(void *work, u32 id, int value) __attribute__((weak));

void ui_debug_script(void)
{
    static int done, wait;
    const char *what = ui_getenv("EIDOS_DEBUG_SCRIPT");
    u8 *gs;
    void *ev;

    if (done || what == NULL || ui_game_system() == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov010_SCRIPT_SYS_CreateScriptEventSimple == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    if (gs == NULL || *(void **)(gs + 0x20) == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    done = 1;
    ev = ov010_SCRIPT_SYS_CreateScriptEventSimple(gs, (u16)atoi(what), NULL, 0);
    if (ev != NULL && ov010_SCRIPT_SYS_GetEventScriptWork != NULL && ov010_SCRIPT_WORK_SetWorkValue != NULL) {
        const char *p = strchr(what, ' ');
        void *sw = ov010_SCRIPT_SYS_GetEventScriptWork(ev);
        unsigned var, val;
        int n;

        while (p != NULL && sw != NULL && sscanf(p, " %x=%x%n", &var, &val, &n) == 2) {
            ov010_SCRIPT_WORK_SetWorkValue(sw, var, (int)val);
            p += n;
        }
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug script %s\n", what);
    }
}

/* Tests: EIDOS_DEBUG_SHOP=N makes the clerk the player talks to sell what
 * another shop sells: 0 to 19 a clerk's own goods (TMs among them), 253 the
 * Battle Subway's machines and 254 its prizes, both for BP. */
#define SHOPTASK_STATE   0x00u     /* u8: below 4 until the shop screen opens */
#define SHOPTASK_KIND    0x02u     /* u8 */
#define SHOPTASK_VARIANT 0x03u     /* u8 */

extern const u8 *ui_shop_task_now(void); /* recipe_shop.c */

void ui_debug_shop(void)
{
    const char *what = ui_getenv("EIDOS_DEBUG_SHOP");
    u8 *task = what != NULL ? (u8 *)ui_shop_task_now() : NULL;

    if (task != NULL && task[SHOPTASK_STATE] < 4) {
        task[SHOPTASK_KIND] = (u8)atoi(what);
        task[SHOPTASK_VARIANT] = (u8)atoi(what);
    }
}

/* Tests: EIDOS_DEBUG_OPEN opens a screen the story puts far away, through
 * the game's own events, once the field has run 90 frames with no event:
 *   "clear N"     the game clear (EVENT_GAMECLEAR_Create): the Hall of
 *                 Fame, the staff roll and the save after them
 *   "hof N"       the Hall of Fame viewer (SCRCMD_CreateSubProcEvent):
 *                 0 the first entry, 1 the later ones
 *   "trade N S"   in-game trade N for party slot S (FLD_TRADE_CreateEvent)
 *   "relearn S"   the move relearner for party slot S (as
 *                 SCRCMD_PROC_CallMoveRelearn opens it)
 *   "tvt N"       Xtransceiver story call N (as SCRCMD_PROC_CallValueScreen)
 *   "makeegg S"   party slot S becomes an Egg (for a Spin Trade)
 *   "egg S"       party slot S becomes an Egg and hatches (the hatching the
 *                 field's step check starts, SYMBOL_MAP_CreatePokeEventTask)
 *   "box M"       the PC's boxes in mode M (as the PC's script command opens
 *                 them: 0 organize, 1 withdraw, 2 deposit, ...)
 *   "pokesel"     the party list a script opens to take a Pokemon (list
 *                 mode 3, an in-game trade's: EVENT_POKE_STATUS_CreatePokeSelectEvent)
 *   "face N"      a character's close-up over the field (picture N, 0 to 2, as
 *                 FLD_FACEUP_ScrCmdStart opens it), taken down after 5 seconds
 *   "dowsing"     the Dowsing Machine on the lower screen, as using the
 *                 item does (FIELD_SUBSCREEN_RequestMode, mode 6)
 *   "union"       into the Union Room, as its receptionist's script does
 *                 (EVENT_MAPCHANGE_CreateFixedZoneEvent: the room and its
 *                 link; the C-Gear's wireless must be on)
 *   "card"        the Trainer Card, as the field menu opens it (Black)
 *   "psel"        the starter screen, as the story's script opens it
 *                 (Black; the choice is not given)
 *   "pms N"       the easy chat input in mode N (0 one word, 1 two words,
 *                 2 a sentence), as the field's interview scripts start it
 *                 (Black)
 *   "mailbox", "award N", "subway", "manual"
 *                 the PC's mailbox ("mailbox N": with N letters put in it),
 *                 the diploma for the regional (0) or the
 *                 National Pokedex (1), the Battle Subway's map, the game's
 *                 manual, as the script commands open them (Black)
 *   "geonet"      the Geonet globe of the Pokemon Centers (Black)
 *   "survey"      the C-Gear's Survey Radar
 *   "musical P"   the Musical with party slot P, from the dress-up to the show
 *   "ltrade"      the Union Room's link trade with no partner (its own
 *                 offline path: the game takes the first offer as the
 *                 partner's), for the trade screen's tests
 * The save these run on is a test copy: the game clear saves. */

extern void *ov010_EVENT_GAMECLEAR_Create(void *gsys, u32 mode) __attribute__((weak));
extern void *ov010_FIELD_LINK_EVENT_Create(int index, void *gameSystem, void *fieldMap) __attribute__((weak));
extern void *ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent(void *gsys, u16 *retDecided, u16 *retSlot)
    __attribute__((weak));
extern void *ov021_SCRCMD_CreateSubProcEvent(void *gsys, u32 procId, u16 *result) __attribute__((weak));
extern int ov021_FIELD_SUBSCREEN_RequestMode(void *subscreen, u32 mode) __attribute__((weak));
extern void *ov021_FLD_TRADE_CreateEvent(void *gsys, u32 tradeId, u32 partyIndex) __attribute__((weak));
extern void *ov021_EVENT_NAMEIN_Create(void *gsys, void *fieldMap, void *parent, u32 mode, u16 *result)
    __attribute__((weak));
extern void *ov010_WAZA_OSHIE_CreateMoveList(void *mon, u32 heapId) __attribute__((weak));
extern void *ov010_WAZA_OSHIE_Create(u32 heapId) __attribute__((weak));
extern void *FIELD_STATUS_CreateSubProcCallbackEvent(void *gsys, void *fieldMap, u32 overlayId, void *procData,
                                                     void *procWork, void (*callback)(void *), void *callbackWork)
    __attribute__((weak));
extern void *ov010_SYMBOL_MAP_CreatePokeEventTask(void *gsys, void *fieldMap, void *poke) __attribute__((weak));
extern void *bw_dsref_ov010_gMoveRelearnProcData __attribute__((weak));
extern void *bw_dsref_ov010_gDemo3dProcData __attribute__((weak));
extern void *bw_dsref_ov021_d_021EF78C __attribute__((weak));        /* ov170's ProcData */
extern void *GAME_DATA_GetBoxManager(void *gd) __attribute__((weak));
extern void *GFL_HEAP_Alloc(u32 heapId, u32 size, int clear, const char *site, u16 tag) __attribute__((weak));
extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));
extern void *SYSTEM_DATA_GetConfig(void *save) __attribute__((weak));
extern void *ZUKAN_SAVE_GetFromGameData(void *gd) __attribute__((weak));
extern u32 ZUKAN_SAVE_IsNationalDexEnabled(void *zukan) __attribute__((weak));
extern void *bw_dsref_ov010_gLocalTvtSysProcData __attribute__((weak));
extern void *MAIL_Create(int heapId) __attribute__((weak));
extern void  MAIL_InitForPlayer(void *mail, u8 design, u32 unused, void *gameData) __attribute__((weak));
extern void  MAIL_SetWriterName(void *mail, const void *name) __attribute__((weak));
extern void  MAIL_SetGender(void *mail, u8 gender) __attribute__((weak));
extern void  MAIL_SetMessage(void *mail, void *pms, u32 index) __attribute__((weak));
extern void  MAIL_SetMessageId(void *mail, u16 messageId) __attribute__((weak));
extern void *MAIL_GetBox(void *gameData) __attribute__((weak));
extern void  MAIL_SetSlot(void *box, u32 boxKind, int index, const void *src) __attribute__((weak));

/* n letters from people of the story in the PC's mailbox: every paper, sentences with words and picture words. */
static void debug_mails(void *gd, u32 n)
{
    static const char *const from[] = { "Bianca", "Cheren", "Lenora", "Burgh", "Elesa", "Iris", "Hilda" };
    u32 i, k;

    if (MAIL_Create == NULL || MAIL_SetSlot == NULL || MAIL_GetBox == NULL) {
        return;
    }
    for (i = 0; i < n; i++) {
        void *mail = MAIL_Create(4);
        u16 name[8], pms[4];
        const char *s = from[i % 7u];

        MAIL_InitForPlayer(mail, (u8)(i % 12u), 0, gd);
        memset(name, 0xFF, sizeof name);
        for (k = 0; k < 7u && s[k] != 0; k++) {
            name[k] = (u8)s[k];
        }
        MAIL_SetWriterName(mail, name);
        MAIL_SetGender(mail, (u8)(i % 7u == 1u || i % 7u == 3u ? 0 : 1));
        for (k = 0; k < 3u; k++) {
            pms[0] = 5;                 /* the letters' sentences */
            pms[1] = (u16)((3u * i + k) % 21u);
            pms[2] = (u16)(25u * i + 7u * k + 1u);
            pms[3] = (u16)(0x801u + (i + k) % 8u);
            MAIL_SetMessage(mail, pms, k);
        }
        MAIL_SetMessageId(mail, (u16)(30u + i));
        MAIL_SetSlot(MAIL_GetBox(gd), 0, (int)i, mail);
        GFL_HEAP_Free(mail);
    }
}

extern void *PMSI_PARAM_Create(u32 inputMode, u32 unused, void *initialSentence, u32 optionFlag, void *saveControl,
                               u32 heapId) __attribute__((weak));
extern void *POKEPARTY_Create(u32 heap) __attribute__((weak));
extern void *ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent(void *gsys, void *fieldMap) __attribute__((weak));
extern void *ov010_TRCARD_SYS_CreateViewWork(void *gameData, u32 heapId, void *canFly) __attribute__((weak));

static void debug_open_done(void *arg);
struct MusicalLink;
extern struct GameEvent *ov010_MUSICAL_EVENT_Create(void *gameSys, void *gameData, u8 partyIndex, u32 linkMode,
                                                    struct MusicalLink *link) __attribute__((weak));

extern int GF_OVERLAY_Load(s32 handle) __attribute__((weak));
extern void *ov010_EVENT_RESEARCH_RADAR_CreateTopTask(void *gameSystem, void *transitionArg) __attribute__((weak));

/* A program that takes the game data and a number, or one pointer. */
static void *open_program(void *gs, void *fm, u32 overlay, u32 proc, void *first, u32 value)
{
    u32 *param = GFL_HEAP_Alloc != NULL ? (u32 *)GFL_HEAP_Alloc(4, 16, 1, "debug_open", 0) : NULL;

    if (param == NULL || FIELD_STATUS_CreateSubProcCallbackEvent == NULL) {
        return NULL;
    }
    param[0] = (u32)(uintptr_t)first;
    param[1] = value;
    return FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, overlay, (void *)(uintptr_t)proc, param, debug_open_done, NULL);
}

static void debug_open_done(void *arg)
{
    (void)arg;
}

extern int bw_link_wireless_on(void) __attribute__((weak));        /* sdk/link.h */
extern void *GAME_DATA_GetMyPlayerWork(void *gameData) __attribute__((weak));
extern void *GAME_DATA_GetPlayerPosition(void *playerWork) __attribute__((weak));
extern u16 GAME_DATA_GetPlayerZoneId(const void *playerWork) __attribute__((weak));
extern u32 GAME_DATA_GetPlayerDirectionType(const void *playerWork) __attribute__((weak));
extern void ZONEDATA_SetDirectLocation(void *loc, s32 zoneId, s16 dir, u32 x, u32 y, u32 z) __attribute__((weak));
extern void GAME_DATA_SetSpecialLocation(void *gameData, const void *location) __attribute__((weak));

extern int GF_OVERLAY_Load(s32 handle) __attribute__((weak));
extern void *ov082_FLD_FACEUP_Create(int face, int variant, int fadeBoth, void *gsys, void *cmdWork) __attribute__((weak));
extern void *ov082_FLD_FACEUP_StartClose(void *gsys) __attribute__((weak));

void ui_debug_open(void)
{
    static int done, wait, face_left;
    static u32 round;
    static struct { u16 value; u16 pad; void *gameData; } tvt;
    struct BoxParamDbg {
        void *gameData, *boxSave, *party, *myItem, *myStatus;
        int linkMode;
        void *config;
        u32 natDex;
        void *picker;
        int mode;
        u16 result;
        u8 box, slot;
    } *boxp;                            /* BoxParam (ov170/box2_param_types.h) */
    const char *what = ui_getenv("EIDOS_DEBUG_OPEN");
    unsigned a = 0, b2 = 0;
    u8 *gs, *fm, *gd;
    void *ev = NULL;

    if (round != g_ui_debug_round) {
        round = g_ui_debug_round;
        done = wait = 0;
    }
    if (face_left > 0 && --face_left == 0 && GAMESYSTEM_GetEvent(ui_game_system()) == NULL) {
        GAMESYSTEM_SetEvent(ui_game_system(), ov082_FLD_FACEUP_StartClose(ui_game_system()));
    }
    if (done || what == NULL || ui_game_system() == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || GAMESYSTEM_GetEvent(gs) != NULL) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    if (strcmp(what, "union") == 0 && (bw_link_wireless_on == NULL || !bw_link_wireless_on())) {
        /* the receptionist's script asks first whether the console has
         * wireless (APP_ENV_IsWirelessAvailable, which puts the radio on
         * its air); without that the radio's WM_Init fails and the room's
         * pipe (NET_WHPIPE_Create) is left without its beacon work */
        fprintf(stderr, "eidos: debug open union: no wireless (no relay, or EIDOS_NO_LINK)\n");
        done = 1;
        return;
    }
    done = 1;
    gd = *(u8 **)(gs + 0x1C);
    if (sscanf(what, "demo %u", &a) == 1 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
        && &bw_dsref_ov010_gDemo3dProcData != NULL) {
        /* the field closed first (its overlays share the demo's memory: a
         * script closes it before EVENT_FIELD_PROCLINK_CreateCommExitEvent),
         * then the demo with CommProcParam (ov010/event_field_proclink.c):
         * gameSystem 0x00, kind 0x04 (the demo, 1..18), noon */
        static u8 demo_param[0x18];

        memset(demo_param, 0, sizeof demo_param);
        *(void **)(demo_param + 0x00) = gs;
        *(u32 *)(demo_param + 0x04) = a;
        demo_param[0x0D] = 12;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 203, bw_dsref_ov010_gDemo3dProcData, demo_param,
                                                     debug_open_done, NULL);
    } else if (strcmp(what, "bike") == 0 && ov010_FIELD_LINK_EVENT_Create != NULL) {
        ev = ov010_FIELD_LINK_EVENT_Create(0, gs, fm);      /* (the registered Bicycle's) */
    } else if (sscanf(what, "clear %u", &a) == 1 && ov010_EVENT_GAMECLEAR_Create != NULL) {
        ev = ov010_EVENT_GAMECLEAR_Create(gs, a);
    } else if (sscanf(what, "hof %u", &a) == 1 && ov021_SCRCMD_CreateSubProcEvent != NULL) {
        /* the Hall of Fame viewer (overlay 171), as the script command
         * opens it: DendouViewParams.source 0 the first entry (save block
         * 42), 1 the ring of extra save 8 */
        static u16 hof_result;

        ev = ov021_SCRCMD_CreateSubProcEvent(gs, a, &hof_result);
    } else if (sscanf(what, "trade %u %u", &a, &b2) == 2 && ov021_FLD_TRADE_CreateEvent != NULL) {
        ev = ov021_FLD_TRADE_CreateEvent(gs, a, b2);
    } else if (sscanf(what, "relearn %u", &a) == 1 && ov010_WAZA_OSHIE_CreateMoveList != NULL
               && ov010_WAZA_OSHIE_Create != NULL && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL
               && &bw_dsref_ov010_gMoveRelearnProcData != NULL) {
        void *mon = POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a);
        u8 *param = (u8 *)ov010_WAZA_OSHIE_Create(4);

        /* MoveRelearnParam: mon 0x00, myStatus 0x04, flags 0x08,
         * gameSystem 0x0C, relearnMoves 0x10, enabled 0x19 */
        *(void **)(param + 0x00) = mon;
        *(void **)(param + 0x04) = GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(gd) : NULL;
        *(u32 *)(param + 0x08) = 0;
        *(void **)(param + 0x0C) = gs;
        *(void **)(param + 0x10) = ov010_WAZA_OSHIE_CreateMoveList(mon, 4);
        param[0x19] = 1;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 173, bw_dsref_ov010_gMoveRelearnProcData, param,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "tvt %u", &a) == 1 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && &bw_dsref_ov010_gLocalTvtSysProcData != NULL) {
        tvt.value = (u16)a;
        tvt.gameData = gd;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 174, bw_dsref_ov010_gLocalTvtSysProcData, &tvt,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "box %u", &a) == 1 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && &bw_dsref_ov021_d_021EF78C != NULL && GAME_DATA_GetBoxManager != NULL && GAME_DATA_GetMyItem != NULL
               && GAME_DATA_GetSaveControl != NULL && SYSTEM_DATA_GetConfig != NULL && GFL_HEAP_Alloc != NULL) {
        /* on the game's heap, as the PC's script command puts it (the
         * recipes read it as a game pointer) */
        boxp = (struct BoxParamDbg *)GFL_HEAP_Alloc(4, sizeof(*boxp), 1, "debug_open", 0);
        boxp->gameData = gd;
        boxp->boxSave = GAME_DATA_GetBoxManager(gd);
        boxp->party = GAME_DATA_GetMyParty(gd);
        boxp->myItem = GAME_DATA_GetMyItem(gd);
        boxp->myStatus = GAME_DATA_GetMyStatus(gd);
        boxp->config = SYSTEM_DATA_GetConfig(GAME_DATA_GetSaveControl(gd));
        boxp->natDex = ZUKAN_SAVE_GetFromGameData != NULL && ZUKAN_SAVE_IsNationalDexEnabled != NULL
                       ? ZUKAN_SAVE_IsNationalDexEnabled(ZUKAN_SAVE_GetFromGameData(gd)) : 0;
        boxp->mode = (int)a;
        /* (with the fades: the PC's script does its own, and the fade in
         * sets the field's message windows up again) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 170, bw_dsref_ov021_d_021EF78C, boxp, debug_open_done, NULL);
    } else if (strcmp(what, "pokesel") == 0 && ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent != NULL) {
        /* the party list a script opens to take a Pokemon (an in-game
         * trade's, #77: scrcmd_pokemon_fld.c, list mode 3) */
        static u16 decided, slot;

        ev = ov010_EVENT_POKE_STATUS_CreatePokeSelectEvent(gs, &decided, &slot);
    } else if (strcmp(what, "card") == 0 && ov010_TRCARD_SYS_CreateViewWork != NULL
               && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the Trainer Card, as the field menu's entry opens it (the menu's
         * table in ov010 at 0x021712E0: overlay 111, the card's ProcData at
         * 0x02172614 in Black, EVENT_FIELD_PROCLINK_CreateTrainerCardView's
         * view work: TRCARD_SYS_CreateViewWork(gameData, 4, can fly)) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 111, (void *)(uintptr_t)GA_OV010_PROC_CARD,
                                                     ov010_TRCARD_SYS_CreateViewWork(gd, 4, (void *)1),
                                                     debug_open_done, NULL);
    } else if (strcmp(what, "psel") == 0 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the starter screen, as the story's script command opens it (ov010 SCRCMD_PROC_CallStarterScreen: overlay
         * 223, gPselProcData at 0x021BC8C4 in Black).  Its record is a pointer to the answer's work; PSEL_Exit
         * also writes the choice in the word after it, past the script's 4-byte record, so this one has 8. */
        static u16 answer;
        static u32 cfg[2];

        cfg[0] = (u32)(uintptr_t)&answer;
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 223, (void *)(uintptr_t)GA_OV223_PROC_STARTER, cfg,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "pms %u", &a) == 1 && a <= 2u && PMSI_PARAM_Create != NULL
               && GAME_DATA_GetSaveControl != NULL && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* the easy chat input (ov110) in mode N (0 one word, 1 two words, 2 a sentence), as the field's own
         * interview and greeting scripts start it (ov010 symbol_map.c: PMSI_PARAM_Create on heap 1, the input's
         * ProcData at 0x021C39B8 in Black; gPmsInputProcData, 0x021C39D4, is the Trainer Card's word screen,
         * which takes another record) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 110, (void *)(uintptr_t)GA_OV110_PROC_PMS,
                                                     PMSI_PARAM_Create(a, 0, NULL, 0, GAME_DATA_GetSaveControl(gd), 1),
                                                     debug_open_done, NULL);
    } else if (strcmp(what, "mailbox") == 0 || (sscanf(what, "mailbox %u", &a) == 1 && a <= 20u)) {
        if (what[7] == ' ') {
            debug_mails(gd, a);
        }
        ev = open_program(gs, fm, 136, GA_OV136_PROC_MAILBOX, gd, 0);
    } else if (sscanf(what, "award %u", &a) == 1) {
        ev = open_program(gs, fm, a != 0u ? 222 : 221, a != 0u ? GA_OV222_PROC_AWARD : GA_OV221_PROC_AWARD, gd, 0);
    } else if (strcmp(what, "subway") == 0 && GAME_DATA_GetMyStatus != NULL) {
        ev = open_program(gs, fm, 224, GA_OV224_PROC_SUBWAY_MAP, GAME_DATA_GetMyStatus(gd), 0);
    } else if (strcmp(what, "survey") == 0 && ov010_EVENT_RESEARCH_RADAR_CreateTopTask != NULL) {
        ev = ov010_EVENT_RESEARCH_RADAR_CreateTopTask(gs, fm);
    } else if (strcmp(what, "geonet") == 0 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL) {
        /* as SCRCMD_PROC_FLD_CallOv219Event: the program takes the game's data itself */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 219, (void *)(uintptr_t)GA_OV219_PROC_GEONET, gd, debug_open_done, NULL);
    } else if (strcmp(what, "manual") == 0) {
        ev = open_program(gs, fm, 225, GA_OV225_PROC_MANUAL, gd, 0);
    } else if (sscanf(what, "musical %u", &a) == 1 && ov010_MUSICAL_EVENT_Create != NULL && GF_OVERLAY_Load != NULL) {
        (void)GF_OVERLAY_Load(132);         /* (as SCRCMD_MUSICAL_CreateLinkWork) */
        (void)GF_OVERLAY_Load(112);
        /* MusicalLink: the game takes a blank one for a show alone */
        ev = ov010_MUSICAL_EVENT_Create(gs, gd, (u8)a, 0, (struct MusicalLink *)GFL_HEAP_Alloc(4, 0x80, 1, "debug_open", 0));
    } else if (sscanf(what, "face %u", &a) == 1 && ov082_FLD_FACEUP_Create != NULL && ov082_FLD_FACEUP_StartClose != NULL
               && GF_OVERLAY_Load != NULL) {
        GF_OVERLAY_Load(82);
        ev = ov082_FLD_FACEUP_Create((int)a, 0, 0, gs, NULL);
        face_left = 300;
    } else if (strcmp(what, "namein") == 0 && ov021_EVENT_NAMEIN_Create != NULL) {
        /* the game's free-text name entry (the beacon message, mode 7) */
        static u16 result;

        ev = ov021_EVENT_NAMEIN_Create(gs, fm, NULL, 7, &result);
    } else if (strcmp(what, "dowsing") == 0 && ov021_FIELD_SUBSCREEN_RequestMode != NULL) {
        void *sub = *(void **)(fm + 0x24);

        if (sub != NULL) {
            (void)ov021_FIELD_SUBSCREEN_RequestMode(sub, 6);
        }
        fprintf(stderr, "eidos: debug open %s\n", what);
        return;
    } else if (strcmp(what, "union") == 0 && ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent != NULL) {
        /* as the receptionist's script does: the place to come back to
         * (SCRCMD_WORK_CmdSetSpecialLocationHere) and flag 0x966, which a
         * continued game reads to start there and not in the room
         * (EVENT_MAPCHANGE_CreateContinueEvent): a save made in the room (a
         * trade's) then loads in the field */
        if (GAME_DATA_GetMyPlayerWork != NULL && GAME_DATA_GetPlayerPosition != NULL
            && GAME_DATA_GetPlayerZoneId != NULL && GAME_DATA_GetPlayerDirectionType != NULL
            && ZONEDATA_SetDirectLocation != NULL && GAME_DATA_SetSpecialLocation != NULL
            && ZONEDATA_SetEventFlag != NULL && GAME_DATA_GetEventWork != NULL) {
            u32 here[16];               /* Location (arm9/zonedata_types.h), 0x1C bytes */
            void *pw = GAME_DATA_GetMyPlayerWork(gd);
            const s32 *pos = (const s32 *)GAME_DATA_GetPlayerPosition(pw);

            memset(here, 0, sizeof here);
            ZONEDATA_SetDirectLocation(here, GAME_DATA_GetPlayerZoneId(pw), (s16)GAME_DATA_GetPlayerDirectionType(pw),
                                       pos[0], pos[1], pos[2]);
            GAME_DATA_SetSpecialLocation(gd, here);
            ZONEDATA_SetEventFlag(GAME_DATA_GetEventWork(gd), 0x966);
        }
        ev = ov020_EVENT_MAPCHANGE_CreateFixedZoneEvent(gs, fm);
    } else if (strcmp(what, "ltrade") == 0 && FIELD_STATUS_CreateSubProcCallbackEvent != NULL
               && GFL_HEAP_Alloc != NULL
               && POKEPARTY_Create != NULL) {
        /* ClubTradeParam (ov006/event_wificlub_types.h): gameData 0x14,
         * party 0x1C; the trade reads up to 0x40 of it */
        u8 *param = (u8 *)GFL_HEAP_Alloc(4, 0x40, 1, "debug_open", 0);

        *(void **)(param + 0x14) = gd;
        *(void **)(param + 0x1C) = POKEPARTY_Create(4);
        /* gPokemonTradeProcData (ov119 0x021E7608, the Union Room's ProcData:
         * ov012 binds its own name for it only while ov012 is loaded) */
        ev = FIELD_STATUS_CreateSubProcCallbackEvent(gs, fm, 119, (void *)(uintptr_t)GA_OV119_PROC_TRADE, param,
                                                     debug_open_done, NULL);
    } else if (sscanf(what, "makeegg %u", &a) == 1 && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL
               && POKE_TOOL_SetPartyValue != NULL) {
        /* party slot S becomes an Egg, nothing more (a Spin Trade needs one) */
        POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a), 0x4C, 1);
        fprintf(stderr, "eidos: debug open %s\n", what);
        return;
    } else if (sscanf(what, "egg %u", &a) == 1 && ov010_SYMBOL_MAP_CreatePokeEventTask != NULL
               && GAME_DATA_GetMyParty != NULL && POKEPARTY_GetMember != NULL && POKE_TOOL_SetPartyValue != NULL) {
        void *mon = POKEPARTY_GetMember(GAME_DATA_GetMyParty(gd), a);
        POKE_TOOL_SetPartyValue(mon, 0x4C, 1);          /* an Egg */
        ev = ov010_SYMBOL_MAP_CreatePokeEventTask(gs, fm, mon);
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        fprintf(stderr, "eidos: debug open %s\n", what);
    } else {
        fprintf(stderr, "eidos: debug open %s: not available\n", what);
    }
}

/* Tests: "ltrade" runs the trade's offline path, which the retail game
 * never takes for the Union Room (state 1): it skips the step that loads
 * the box icons' graphics (StepLoadBoxIconGfx, on the linked path only),
 * so the test loads them as that step would before the boxes are drawn.
 * TradeWork: stepFunc 0x5EC, vramBuf 0x1184. */

extern void ov119_POKETRADE_PROC_StepSendBoxInfo(void *p) __attribute__((weak));
extern void ov119_POKETRADE_2D_LoadBoxIconGfx(void *p, int box) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepSendAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepAddSelectedOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepSendApplyAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepApplyAddOffer(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepWipeToBrowse(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepResolveConfirm(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepOpenConfirmMenu(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StepResolveReplies(void *p) __attribute__((weak));
extern void ov119_POKETRADE_PROC_StepWaitCursorSync(void *p) __attribute__((weak));
extern void ov119_POKETRADE_NEGO_StoreRemoteOffer(void *p, int i, void *src) __attribute__((weak));

void ui_debug_ltrade(void)
{
    const char *what = ui_getenv("EIDOS_DEBUG_OPEN");
    u8 *gs, *ps, *cur, *w;
    int b;

    if (what == NULL || strcmp(what, "ltrade") != 0 || ui_game_system() == NULL
        || ov119_POKETRADE_PROC_StepSendBoxInfo == NULL || ov119_POKETRADE_2D_LoadBoxIconGfx == NULL
        || !bw_overlay_is_loaded(119)) {
        return;
    }
    gs = (u8 *)ui_game_system();
    ps = gs != NULL ? *(u8 **)(gs + 0x08) : NULL;
    cur = ps != NULL ? *(u8 **)(ps + 0x08) : NULL;
    if (cur == NULL || *(u32 *)(cur + 0x04) != 119u || (w = *(u8 **)(cur + 0x14)) == NULL) {
        return;
    }
    /* no partner: its name is the player's, its offers the player's own */
    *(void **)(w + 0x834) = *(void **)(w + 0x830);
    if (ov119_POKETRADE_NEGO_StoreRemoteOffer != NULL
        && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_NEGO_StepWipeToBrowse) {
        for (b = 0; b < 3; b++) {
            void *own = *(void **)(w + 0xFD8 + 4u * (u32)b), *peer = *(void **)(w + 0xFD8 + 12u + 4u * (u32)b);

            if (own != NULL && peer == NULL && *(int *)(w + 0xFA4 + 4u * (u32)b) != -1) {
                ov119_POKETRADE_NEGO_StoreRemoteOffer(w, b, own);
            }
        }
    }
    /* the steps that send to the partner wait for the link; offline they
     * go on as a sent message would */
    {
        static void (*const pairs[][2])(void *) = {
            { ov119_POKETRADE_PROC_StepSendAddOffer, ov119_POKETRADE_PROC_StepAddSelectedOffer },
            { ov119_POKETRADE_PROC_StepSendApplyAddOffer, ov119_POKETRADE_PROC_StepApplyAddOffer },
            /* both chose (offline the link's id is not 0 or 1) */
            { ov119_POKETRADE_NEGO_StepResolveConfirm, ov119_POKETRADE_NEGO_StepOpenConfirmMenu },
        };
        u32 i;

        for (i = 0; i < sizeof pairs / sizeof pairs[0]; i++) {
            if (pairs[i][0] != NULL && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)pairs[i][0]) {
                *(uintptr_t *)(w + 0x5EC) = (uintptr_t)pairs[i][1];
            }
        }
    }
    /* both agreed to trade (choice[] 0x11E0: 13 each) */
    if (ov119_POKETRADE_NEGO_StepResolveReplies != NULL && ov119_POKETRADE_PROC_StepWaitCursorSync != NULL
        && *(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_NEGO_StepResolveReplies && w[0x11E0] == 13) {
        *(uintptr_t *)(w + 0x5EC) = (uintptr_t)ov119_POKETRADE_PROC_StepWaitCursorSync;
    }
    if (*(uintptr_t *)(w + 0x5EC) == (uintptr_t)ov119_POKETRADE_PROC_StepSendBoxInfo && *(void **)(w + 0x1184) == NULL) {
        for (b = 0; b <= 24; b++) {
            ov119_POKETRADE_2D_LoadBoxIconGfx(w, b);
        }
    }
}

/* Tests: EIDOS_DEBUG_SEEK=FRAME walks the player, from that frame on, to
 * the nearest other person on the map and talks to them (A), as a player
 * would: one step every few frames toward them, then a turn and A when next
 * to them.  It stops once an event runs (the talk started).  For link
 * tests in the Union Room, where the other players wander. */

extern void *ov021_FIELDMAP_GetMmdlSys(void *fieldMap) __attribute__((weak));
extern int ov010_FLDMMDL_SysSearchUseMmdl(const void *sys, void **out, u32 *iter) __attribute__((weak));
extern void *ov010_FLDMMDL_SysSearchPlayer(void *sys) __attribute__((weak));
extern void ov010_FLDMMDL_GetGridNowPos(const void *mmdl, s16 *out) __attribute__((weak));

/* EIDOS_LIVE_LOG=1: the field's moving objects (their id, object code and place), once in each zone, a few
 * seconds after it is entered.  For finding the object behind something the field shows. */
extern u16 ov010_FLDMMDL_GetObjId(void *mmdl) __attribute__((weak));
extern u16 ov010_FLDMMDL_GetObjCode(void *mmdl) __attribute__((weak));
extern void ov010_FLDMMDL_GetPos(const void *mmdl, s32 *out) __attribute__((weak));

void ui_live_objects_log(void)
{
    static unsigned last_zone = 0xFFFFu;
    static int seen, said;
    unsigned zone;
    u8 *gs, *fm, *gd;
    const u8 *pw;
    void *sys, *o;
    u32 iter = 0;

    if (ui_getenv("EIDOS_LIVE_LOG") == NULL || ov021_FIELDMAP_GetMmdlSys == NULL || ov010_FLDMMDL_SysSearchUseMmdl == NULL
        || ov010_FLDMMDL_GetObjId == NULL || ov010_FLDMMDL_GetObjCode == NULL || ov010_FLDMMDL_GetPos == NULL
        || ui_game_system() == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL) {
        return;                         /* not in the field */
    }
    gd = *(u8 **)(gs + 0x1C);
    pw = gd + 4 + 4 * 0x44;
    zone = (unsigned)(pw[0] | (pw[1] << 8));
    if (zone != last_zone) {
        last_zone = zone;
        seen = 0;
        said = 0;
    }
    if (said || ++seen <= 200) {
        return;
    }
    said = 1;
    while (ov010_FLDMMDL_SysSearchUseMmdl(sys, &o, &iter)) {
        s32 q[3] = { 0, 0, 0 };

        ov010_FLDMMDL_GetPos(o, q);
        fprintf(stderr, "eidos: field object id %u code %u at (%.0f, %.0f, %.0f) zone %u\n", (unsigned)ov010_FLDMMDL_GetObjId(o),
                (unsigned)ov010_FLDMMDL_GetObjCode(o), q[0] / 4096.0, q[1] / 4096.0, q[2] / 4096.0, zone);
    }
}

void ui_debug_seek(u32 frame)
{
    static u32 next;
    static int done;
    const char *at = ui_getenv("EIDOS_DEBUG_SEEK");
    u8 *gs, *fm;
    void *sys, *me, *o, *best = NULL;
    u32 iter = 0;
    s16 p[3], q[3], b[3] = { 0, 0, 0 };
    int bd = 1 << 30, dx, dz;

    if (done || at == NULL || frame < (u32)atoi(at) || frame < next || ov021_FIELDMAP_GetMmdlSys == NULL
        || ov010_FLDMMDL_SysSearchUseMmdl == NULL || ov010_FLDMMDL_SysSearchPlayer == NULL
        || ov010_FLDMMDL_GetGridNowPos == NULL || ui_game_system() == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL || (me = ov010_FLDMMDL_SysSearchPlayer(sys)) == NULL) {
        return;
    }
    if (GAMESYSTEM_GetEvent != NULL && GAMESYSTEM_GetEvent(gs) != NULL) {
        if (next != 0) {
            done = 1;               /* the talk started */
            fprintf(stderr, "eidos: debug seek: talking\n");
        }
        return;
    }
    ov010_FLDMMDL_GetGridNowPos(me, p);
    while (ov010_FLDMMDL_SysSearchUseMmdl(sys, &o, &iter)) {
        int d;

        if (o == me) {
            continue;
        }
        ov010_FLDMMDL_GetGridNowPos(o, q);
        d = abs(q[0] - p[0]) + abs(q[2] - p[2]);
        if (d < bd) {
            bd = d;
            best = o;
            b[0] = q[0];
            b[2] = q[2];
        }
    }
    if (best == NULL) {
        return;
    }
    dx = b[0] - p[0];
    dz = b[2] - p[2];
    if (bd == 1) {
        u32 dir = dx > 0 ? BW_KEY_RIGHT : dx < 0 ? BW_KEY_LEFT : dz > 0 ? BW_KEY_DOWN : BW_KEY_UP;

        eidos_ui_press(dir, 2);     /* face them */
        next = frame + 8;
        done = 0;
        {
            static int turned;

            if (ui_textbox_field_active(fm)) {
                done = 1;           /* the talk is up: its menus follow */
                fprintf(stderr, "eidos: debug seek: talking\n");
                return;
            }
            if (turned++ > 0) {
                eidos_ui_press(BW_KEY_A, 3);
                next = frame + 30;
            }
        }
        return;
    }
    eidos_ui_press(abs(dx) >= abs(dz) ? (dx > 0 ? BW_KEY_RIGHT : BW_KEY_LEFT) : (dz > 0 ? BW_KEY_DOWN : BW_KEY_UP), 8);
    next = frame + 14;
}

/* Tests: EIDOS_DEBUG_MOVE moves the player by the game's own buttons, a
 * comma-separated list of steps run in order, each from its frame on and
 * not before the one before it is done:
 *   "F:face:D"      turn to D (up, down, left, right) without a step
 *   "F:walk:D:N"    walk N tiles toward D
 *   "F:tile:X:Z"    walk to tile (X, Z), the longer axis first
 *   "F:a"           press A (talk to who is in front, read a sign)
 * F 0 means as soon as the step before is done.  Each step logs where the
 * player stands when it ends; a walk the player cannot finish (a wall, a
 * person, an event) stops after 60 frames without a step and says so. */

extern u16 ov010_FLDMMDL_GetDirDisp(const void *mmdl) __attribute__((weak));

typedef struct DebugMove { u32 frame; int kind, dir, n, x, z; } DebugMove;
enum { DM_FACE, DM_WALK, DM_TILE, DM_A };

/* A direction: the word (up, down, left, right) or its letter (U D L R). */
static int dm_dir(const char *s)
{
    if (strncmp(s, "up", 2) == 0 || strncmp(s, "down", 4) == 0 || strncmp(s, "left", 4) == 0 ||
        strncmp(s, "right", 5) == 0) {
        return s[0] == 'u' ? 0 : s[0] == 'd' ? 1 : s[0] == 'l' ? 2 : 3;
    }
    if ((s[0] == 'U' || s[0] == 'D' || s[0] == 'L' || s[0] == 'R') && (s[1] == '\0' || s[1] == ':')) {
        return s[0] == 'U' ? 0 : s[0] == 'D' ? 1 : s[0] == 'L' ? 2 : 3;
    }
    return -1;
}

void ui_debug_move(u32 frame)
{
    static DebugMove steps[64];
    static int nsteps = -1, cur, started, tx, tz, stuck_since;
    static s16 last[3];
    static const u32 keys[4] = { BW_KEY_UP, BW_KEY_DOWN, BW_KEY_LEFT, BW_KEY_RIGHT };
    static const int ddx[4] = { 0, 0, -1, 1 }, ddz[4] = { -1, 1, 0, 0 };
    const char *s = ui_getenv("EIDOS_DEBUG_MOVE");
    u8 *gs, *fm;
    void *sys, *me;
    s16 p[3];
    DebugMove *m;

    if (s == NULL || ov021_FIELDMAP_GetMmdlSys == NULL || ov010_FLDMMDL_SysSearchPlayer == NULL
        || ov010_FLDMMDL_GetGridNowPos == NULL || ov010_FLDMMDL_GetDirDisp == NULL
        || ui_game_system() == NULL) {
        return;
    }
    if (nsteps < 0) {
        char buf[32];

        nsteps = 0;
        while (*s != '\0' && nsteps < 64) {
            const char *e = strchr(s, ',');
            size_t len = e != NULL ? (size_t)(e - s) : strlen(s);
            unsigned f = 0;
            int a = 0, b = 0;

            if (len >= sizeof buf) {
                len = sizeof buf - 1;
            }
            memcpy(buf, s, len);
            buf[len] = '\0';
            m = &steps[nsteps];
            memset(m, 0, sizeof *m);
            if (sscanf(buf, "%u:face:%*s", &f) == 1 && strstr(buf, ":face:") != NULL) {
                m->kind = DM_FACE;
                m->dir = dm_dir(strstr(buf, ":face:") + 6);
            } else if (sscanf(buf, "%u:tile:%d:%d", &f, &a, &b) == 3) {
                m->kind = DM_TILE;
                m->x = a;
                m->z = b;
            } else if (strstr(buf, ":walk:") != NULL && sscanf(buf, "%u", &f) == 1) {
                const char *d = strstr(buf, ":walk:") + 6, *c = strchr(d, ':');

                m->kind = DM_WALK;
                m->dir = dm_dir(d);
                m->n = c != NULL ? atoi(c + 1) : 1;
            } else if (sscanf(buf, "%u:a", &f) == 1 && strstr(buf, ":a") != NULL) {
                m->kind = DM_A;
            } else {
                fprintf(stderr, "eidos: debug move: cannot read '%s'\n", buf);
                f = 0xFFFFFFFFu;
            }
            m->frame = f;
            if (f != 0xFFFFFFFFu && (m->kind == DM_A || m->kind == DM_TILE || m->dir >= 0)) {
                nsteps++;
            } else if (f != 0xFFFFFFFFu) {
                fprintf(stderr, "eidos: debug move: no direction in '%s' (up, down, left, right or U D L R)\n", buf);
            }
            s += len;
            if (*s == ',') {
                s++;
            }
        }
    }
    if (ui_getenv("EIDOS_DEBUG_MOVE_TRACE") != NULL && frame % 500u == 0u) {
        fprintf(stderr, "eidos: debug move trace: input frame %u, step %d of %d (at %u)\n", (unsigned)frame, cur,
                nsteps, cur < nsteps ? (unsigned)steps[cur].frame : 0u);
    }
    /* EIDOS_DEBUG_MOVE_WHEN: the steps' frames count from when it opens */
    if (ui_getenv("EIDOS_DEBUG_MOVE_WHEN") != NULL) {
        static int open;
        static u32 base;

        if (!open) {
            if (!ui_debug_when("EIDOS_DEBUG_MOVE_WHEN")) {
                return;
            }
            open = 1;
            base = frame;
            fprintf(stderr, "eidos: debug move: %s at frame %u\n", ui_getenv("EIDOS_DEBUG_MOVE_WHEN"), (unsigned)frame);
        }
        frame -= base;
    }
    if (cur >= nsteps || frame < steps[cur].frame) {
        return;
    }
    gs = (u8 *)ui_game_system();
    fm = gs != NULL ? *(u8 **)(gs + 0x20) : NULL;
    if (fm == NULL || (sys = ov021_FIELDMAP_GetMmdlSys(fm)) == NULL || (me = ov010_FLDMMDL_SysSearchPlayer(sys)) == NULL) {
        return;
    }
    m = &steps[cur];
    ov010_FLDMMDL_GetGridNowPos(me, p);
    if (!started) {
        started = 1;
        stuck_since = (int)frame;
        last[0] = p[0];
        last[2] = p[2];
        if (m->kind == DM_WALK) {
            tx = p[0] + ddx[m->dir] * m->n;
            tz = p[2] + ddz[m->dir] * m->n;
        } else {
            tx = m->x;
            tz = m->z;
        }
    }
    if (p[0] != last[0] || p[2] != last[2]) {
        last[0] = p[0];
        last[2] = p[2];
        stuck_since = (int)frame;
    }
    switch (m->kind) {
    case DM_A:
        eidos_ui_press(BW_KEY_A, 3);
        break;
    case DM_FACE:
        if ((int)ov010_FLDMMDL_GetDirDisp(me) != m->dir) {
            if ((int)frame - stuck_since > 60) {
                break;
            }
            if (((int)frame - stuck_since) % 8 == 0) {
                eidos_ui_press(keys[m->dir], 2);    /* a tap turns in place */
            }
            return;
        }
        break;
    default: {
        int dx = tx - p[0], dz = tz - p[2], d;

        if ((dx != 0 || dz != 0) && (int)frame - stuck_since <= 60) {
            d = abs(dx) >= abs(dz) ? (dx > 0 ? 3 : 2) : (dz > 0 ? 1 : 0);
            eidos_ui_press(keys[d], 2);
            return;
        }
        break;
    }
    }
    {
        /* the player's own place in the world (a rail map keeps no tile) */
        s32 wp[3] = { 0, 0, 0 };

        if (ov010_FLDMMDL_GetPos != NULL) {
            ov010_FLDMMDL_GetPos(me, wp);
            fprintf(stderr, "eidos: debug move place (%.1f, %.1f, %.1f)\n", wp[0] / 4096.0, wp[1] / 4096.0, wp[2] / 4096.0);
        }
    }
    fprintf(stderr, "eidos: debug move %d at %u: tile (%d, %d) facing %d%s\n", cur, (unsigned)frame, p[0], p[2],
            (int)ov010_FLDMMDL_GetDirDisp(me),
            (m->kind == DM_WALK || m->kind == DM_TILE) && (p[0] != tx || p[2] != tz) ? ", blocked"
            : m->kind == DM_FACE && (int)ov010_FLDMMDL_GetDirDisp(me) != m->dir ? ", could not turn" : "");
    cur++;
    started = 0;
}

/* EIDOS_DEBUG_BATTLE="wild SPECIES LEVEL" or "trainer ID" (the spot
 * editor's Preview in game, tools/spot-editor; EIDOS_DEBUG_FOES replaces
 * the trainer's team, as EIDOS_DEBUG_PARTY the player's): starts that battle through
 * the game's own functions once the field has run 90 frames with no event
 * (after EIDOS_DEBUG_WARP's arrival when both are set). */
