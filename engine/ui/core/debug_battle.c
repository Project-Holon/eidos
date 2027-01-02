/*
 * engine/ui/core/debug_battle.c -- test switches that start a battle: EIDOS_DEBUG_BATTLE and
 * the battle-only rows, docs/test-switches.md.
 */

#include "core.h"
#include "game_numbers.h"

extern void *GAME_DATA_GetMyParty(const void *gd) __attribute__((weak));
extern u32 POKEPARTY_GetCount(const void *party) __attribute__((weak));
extern void *POKEPARTY_GetMember(void *party, u32 pos) __attribute__((weak));
extern void POKE_TOOL_SetMoveSlot(void *pp, u16 move, u32 slot) __attribute__((weak));
extern void MISC_SetBadge(void *misc, u32 bit) __attribute__((weak));
extern void *GAME_DATA_GetMiscSave(void *gd) __attribute__((weak));
extern void POKE_TOOL_SetPartyValue(void *pp, u32 paramId, uintptr_t value) __attribute__((weak));
extern uintptr_t POKE_TOOL_GetPartyValue(void *pp, u32 paramId, uintptr_t arg) __attribute__((weak));
extern void POKE_TOOL_CalcParam(void *pp) __attribute__((weak));
extern void *POKE_TOOL_Create(u16 species, u16 level, u64 otId, u16 heapId) __attribute__((weak));
extern u32 POKEPARTY_Add(void *party, const void *member) __attribute__((weak));
extern void *GAMESYSTEM_GetEvent(const void *gsys) __attribute__((weak));
extern void GAMESYSTEM_SetEvent(void *gsys, void *event) __attribute__((weak));
extern void *GAME_DATA_GetSaveControl(void *gd) __attribute__((weak));
extern void *SYSTEM_DATA_GetConfig(void *save) __attribute__((weak));
extern unsigned int CONFIG_GetBattleScene(const void *config) __attribute__((weak));
extern void CONFIG_SetBattleScene(void *config, unsigned int value) __attribute__((weak));
extern void *POKEPARTY_Create(u32 heap) __attribute__((weak));
extern void *ov021_FIELDMAP_GetEncount(void *fieldMap) __attribute__((weak));
extern void *ov021_FIELD_ENCOUNT_StartScriptedWild(void *encount, u16 species, u8 level, u32 flags) __attribute__((weak));
extern void *ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn(void *gsys, void *fieldMap, int effect, int skipWait, int restoreBg,
                                                      u8 seasonShown, u8 seasonTarget) __attribute__((weak));
extern void ov021_FIELD_ENCOUNT_SetupTrainerBattle(void *encount, void *btlSetup, u32 rule, u32 partnerId, u32 trainerId1,
                                                   u32 trainerId2, u16 heapId) __attribute__((weak));
extern void *BTL_SETUP_Create(u32 heapId) __attribute__((weak));
extern void *ov010_EVENT_BATTLE_CreateScriptedBattle(void *gsys, void *fieldMap, void *btlSetup, int returnImmediately,
                                                     int effectId) __attribute__((weak));
extern int ov010_EVENT_TRAINER_IsDoubleBattle(int trainerId) __attribute__((weak));
extern int ov010_EVENT_TRAINER_GetBattleType(int trainerId) __attribute__((weak));

/* A trainer's battle rule, as the scripts pass it (EVENT_TRAINER_
 * GetBattleType: 0 single, 1 double, 2 triple, 3 rotation). */
static int debug_trainer_rule(unsigned id)
{
    if (ov010_EVENT_TRAINER_GetBattleType != NULL) {
        int t = ov010_EVENT_TRAINER_GetBattleType((int)id);

        return t >= 0 && t <= 3 ? t : 0;
    }
    return ov010_EVENT_TRAINER_IsDoubleBattle != NULL && ov010_EVENT_TRAINER_IsDoubleBattle((int)id);
}
extern void *GAME_EVENT_GetWork(void *event) __attribute__((weak));
extern void *ov010_EVENT_BATTLE_CreateEncounterTask(void *gsys, void *fieldMap, int rule, int partnerId,
                                                    int trainerId1, int trainerId2, int options)
    __attribute__((weak));

static int g_debug_battle_started;

int eidos_ui_debug_battle_started(void)
{
    return g_debug_battle_started;
}

/* eidos --preview-move ID (sdk/move_anims.h): once the preview's battle
 * is at its command screen, the move's animation from the first Pokemon
 * on the second, played again each time the battle view is idle for 45
 * frames, until the window closes.  The request is the battle view's own
 * (ov094 BTLV_EFFECT_StartEffectWithRequest, the layout of
 * BtlvEffScriptRequest), so no turn runs: nobody takes damage. */

extern void ov094_BTLV_EFFECT_StartEffectWithRequest(const void *request) __attribute__((weak));
extern int ov094_BTLV_EFFECT_IsBusy(void) __attribute__((weak));

void ui_debug_preview(void)
{
    static u32 idle;
    struct {
        u16 scriptId;
        u8 pad[2];
        int attackerPos, defenderPos;
        u8 variant, option, pad2[2];
        int kind;
    } req;
    u32 move = bw_preview_move();

    if (move == 0 || strcmp(g_ui_scene, "battle_action") != 0 || ov094_BTLV_EFFECT_StartEffectWithRequest == NULL
        || ov094_BTLV_EFFECT_IsBusy == NULL || ov094_BTLV_EFFECT_IsBusy()) {
        idle = 0;
        return;
    }
    if (++idle < 45) {
        return;
    }
    idle = 0;
    memset(&req, 0, sizeof req);
    req.scriptId = (u16)bw_move_anim_request(move);
    req.attackerPos = 0;
    req.defenderPos = 1;
    ov094_BTLV_EFFECT_StartEffectWithRequest(&req);
}

void ui_debug_battle(void)
{
    static int done, wait, fade_back;
    static u32 round;
    const char *what = ui_getenv("EIDOS_DEBUG_BATTLE");
    unsigned a1 = 0, a2 = 5, second = 0, ally = 0;
    u8 *gs;
    void *fm, *enc, *ev = NULL;

    if (round != g_ui_debug_round) {
        round = g_ui_debug_round;
        done = wait = fade_back = 0;
    }
    /* the style chooser's preview: the same start, asked for by its way to
     * the battle screen (again each time; not once the way is over) */
    if (g_ui_try == 0) {
        g_ui_try_what = NULL;
    } else if (g_ui_try_battle) {
        g_ui_try_battle = 0;
        g_ui_try_what = "trainer 33";
        done = 0;
        fade_back = 0;
        wait = 80;
    } else if (g_ui_try_what != NULL && (!g_ui_try_moving || g_ui_try_goal != TRY_BATTLE)) {
        done = 1;
    }
    if (g_ui_try_what != NULL) {
        what = g_ui_try_what;
    }

    /* A scripted wild battle leaves the screen black: the script that
     * starts one fades the field back in itself.  Without a script, once the
     * battle's events are over, the field fades in the way the game's own
     * battle end does (EVENT_BATTLE_ProcScriptedBattle). */
    if (done && fade_back && ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn != NULL) {
        gs = (u8 *)ui_game_system();
        fm = gs != NULL ? *(void **)(gs + 0x20) : NULL;
        if (fm != NULL && GAMESYSTEM_GetEvent(gs) == NULL) {
            fade_back = 0;
            ev = ov021_EVENT_FIELDMAP_CONTROL_StartFadeIn(gs, fm, 0, 0, 1, 0, 0);
            if (ev != NULL) {
                GAMESYSTEM_SetEvent(gs, ev);
            }
        }
        return;
    }
    {
        /* EIDOS_DEBUG_BATTLE_AGAIN=N (tests): the battle starts N more times, each once the field is quiet again
         * after the one before (a second battle in one session, in the same place) */
        static int again = -1;

        if (again < 0) {
            const char *e = ui_getenv("EIDOS_DEBUG_BATTLE_AGAIN");

            again = e != NULL ? atoi(e) : 0;
        }
        if (done && again > 0 && g_ui_try_what == NULL) {
            again--;
            done = 0;
            wait = 0;
        }
    }

    if (done || what == NULL || ui_game_system() == NULL || GAMESYSTEM_SetEvent == NULL
        || GAMESYSTEM_GetEvent == NULL || ov021_FIELDMAP_GetEncount == NULL) {
        return;
    }
    gs = (u8 *)ui_game_system();
    fm = gs != NULL ? *(void **)(gs + 0x20) : NULL;
    {
        /* EIDOS_DEBUG_BATTLE_SCENE=N: the game's own Battle Scene option
         * (the save's; with it off a battle shows no move animations) */
        static int scene_done;
        const char *sc = ui_getenv("EIDOS_DEBUG_BATTLE_SCENE");

        if (!scene_done && sc != NULL && gs != NULL && *(u8 **)(gs + 0x1C) != NULL
            && GAME_DATA_GetSaveControl != NULL && SYSTEM_DATA_GetConfig != NULL
            && CONFIG_SetBattleScene != NULL && CONFIG_GetBattleScene != NULL) {
            void *cfg = SYSTEM_DATA_GetConfig(GAME_DATA_GetSaveControl(*(u8 **)(gs + 0x1C)));

            scene_done = 1;
            fprintf(stderr, "eidos: debug battle scene: was %u, set %d\n", CONFIG_GetBattleScene(cfg), atoi(sc));
            CONFIG_SetBattleScene(cfg, (unsigned)atoi(sc));
        }
    }
    if (fm == NULL || GAMESYSTEM_GetEvent(gs) != NULL || !ui_debug_when("EIDOS_DEBUG_WHEN")) {
        wait = 0;
        return;
    }
    if (++wait < (ui_getenv("EIDOS_DEBUG_WARP") != NULL ? 330 : 90)) {
        return;
    }
    done = 1;
    enc = ov021_FIELDMAP_GetEncount(fm);
    if (enc == NULL) {
        return;
    }
    if (sscanf(what, "wild %u", &a1) == 1 && ov021_FIELD_ENCOUNT_StartScriptedWild != NULL) {
        unsigned wform = 0;
        int wshiny = 0;
        const char *p = what + 4;

        /* "wild SPECIES[.FORM][s] LEVEL": the wild Pokemon in that form,
         * shiny with an "s" */
        a1 = (unsigned)strtoul(p, (char **)&p, 10);
        if (*p == '.') {
            wform = (unsigned)strtoul(p + 1, (char **)&p, 10);
        }
        if (*p == 's') {
            wshiny = 1;
            p++;
        }
        a2 = (unsigned)strtoul(p, (char **)&p, 10);
        /* the form as a map script gives it (docs/game-tables.md, WildBattle) */
        ev = ov021_FIELD_ENCOUNT_StartScriptedWild(enc, (u16)a1, (u8)a2, wform < 32u ? wform << 9 : 0u);
        fade_back = ev != NULL;
        if (ev != NULL && ui_getenv("EIDOS_DEBUG_FOE_MOVES") != NULL && GAME_EVENT_GetWork != NULL
            && POKEPARTY_GetMember != NULL && POKE_TOOL_SetMoveSlot != NULL) {
            /* EIDOS_DEBUG_FOE_MOVES="move,move,move,move": the wild Pokemon's moves, slot by slot (0 keeps a
             * slot's move), each with its full PP, as EIDOS_DEBUG_MOVES does for the party's first member */
            void *bs = *(void **)((u8 *)GAME_EVENT_GetWork(ev) + 0x04);
            void *party = bs != NULL ? *(void **)((u8 *)bs + 0x28) : NULL;
            const char *m = ui_getenv("EIDOS_DEBUG_FOE_MOVES");
            u32 slot;

            for (slot = 0; party != NULL && slot < 4 && *m != '\0'; slot++) {
                u32 move = (u32)strtoul(m, (char **)&m, 10);

                if (move != 0u) {
                    POKE_TOOL_SetMoveSlot(POKEPARTY_GetMember(party, 0), (u16)move, slot);
                    fprintf(stderr, "eidos: debug foe move slot %u = move %u\n", (unsigned)slot, (unsigned)move);
                }
                while (*m == ',' || *m == ' ') {
                    m++;
                }
            }
        }
        if (ev != NULL && (wform != 0 || wshiny) && GAME_EVENT_GetWork != NULL && POKEPARTY_GetMember != NULL
            && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
            /* ScriptedBattleArgs.btlSetup (+0x04, ov010 event_battle.c), its
             * foes' party (BattleSetupParam.party[1], +0x28) */
            void *bs = *(void **)((u8 *)GAME_EVENT_GetWork(ev) + 0x04);
            void *party = bs != NULL ? *(void **)((u8 *)bs + 0x28) : NULL;

            if (party != NULL) {
                void *mon = POKEPARTY_GetMember(party, 0);

                if (wshiny && POKE_TOOL_GetPartyValue != NULL) {
                    /* made again with a shiny personality for its own trainer id */
                    debug_setup_mon(mon, (u16)a1, (u16)a2, (u32)POKE_TOOL_GetPartyValue(mon, 7u, 0), 1);
                }
                if (wform != 0) {
                    POKE_TOOL_SetPartyValue(mon, DEBUG_PARAM_FORM, (uintptr_t)wform);
                }
                POKE_TOOL_CalcParam(mon);
            }
        }
    } else if (sscanf(what, "trainer %u %u %u", &a1, &second, &ally) >= 1 && ui_getenv("EIDOS_DEBUG_FOES") == NULL &&
               ov010_EVENT_BATTLE_CreateEncounterTask != NULL) {
        /* as a trainer's own battle: the trainer's encounter effect and
         * music (EVENT_BATTLE_CreateEncounterTask), with its own rule:
         * single, double, triple or rotation (its record's type).  A second
         * trainer keeps the rule of the first, as SCRCMD_StartTrainerBattle
         * does; an ally makes it the rule 1 (SCRCMD_StartMultiTrainerBattle) */
        ev = ov010_EVENT_BATTLE_CreateEncounterTask(gs, fm, ally != 0 ? 1 : debug_trainer_rule(a1), (int)ally, (int)a1,
                                                    (int)second, 0);
        /* The encounter task is a script's (BattleTask.isScripted, +0x14,
         * src/game/ov010/event_battle.c): on a loss it hands back to the
         * trainer's script, which blacks the player out.  Started here with
         * no script, a loss would leave no event and no field and the game
         * ends (GAMESYSTEM_ProcEnd resets to the title).  As a wild
         * encounter's task, it runs the whiteout itself. */
        if (ev != NULL && GAME_EVENT_GetWork != NULL) {
            *(u32 *)((u8 *)GAME_EVENT_GetWork(ev) + 0x14) = 0u;
        }
    } else if (sscanf(what, "trainer %u", &a1) == 1 && BTL_SETUP_Create != NULL
               && ov021_FIELD_ENCOUNT_SetupTrainerBattle != NULL && ov010_EVENT_BATTLE_CreateScriptedBattle != NULL) {
        void *bs = BTL_SETUP_Create(4);

        ov021_FIELD_ENCOUNT_SetupTrainerBattle(enc, bs, (u32)debug_trainer_rule(a1), 0, a1, 0, 4);
        /* EIDOS_DEBUG_FOES="species,species,...": the trainer's team becomes
         * fresh Pokemon of those species (BattleSetupParam.party[1], +0x28);
         * "species.form" gives a form */
        if (ui_getenv("EIDOS_DEBUG_FOES") != NULL && POKE_TOOL_SetupPartyParam != NULL &&
            POKEPARTY_GetMember != NULL && POKEPARTY_GetCount != NULL) {
            const char *list = ui_getenv("EIDOS_DEBUG_FOES");
            void *party = *(void **)((u8 *)bs + 0x28);
            u16 lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
            u32 i, n = party != NULL ? POKEPARTY_GetCount(party) : 0;

            for (i = 0; i < n && *list != '\0'; i++) {
                u16 sp = (u16)strtoul(list, (char **)&list, 10);
                u32 form = 0;
                int shiny = 0;

                if (*list == '.') {
                    form = (u32)strtoul(list + 1, (char **)&list, 10);     /* "species.form" */
                }
                if (*list == 's') {
                    shiny = 1;                                              /* "species[.form]s" */
                    list++;
                }
                if (sp != 0) {
                    debug_setup_mon(POKEPARTY_GetMember(party, i), sp, lv, 0, shiny);
                    if (form != 0 && POKE_TOOL_SetPartyValue != NULL && POKE_TOOL_CalcParam != NULL) {
                        POKE_TOOL_SetPartyValue(POKEPARTY_GetMember(party, i), DEBUG_PARAM_FORM, (uintptr_t)form);
                        POKE_TOOL_CalcParam(POKEPARTY_GetMember(party, i));
                    }
                }
                while (*list == ',' || *list == ' ') {
                    list++;
                }
            }
        }
        ev = ov010_EVENT_BATTLE_CreateScriptedBattle(gs, fm, bs, 0, 0);
    }
    if (ev != NULL) {
        GAMESYSTEM_SetEvent(gs, ev);
        g_debug_battle_started = 1;
        fprintf(stderr, "eidos: debug battle: %s (input frame %u)\n", what, (unsigned)bw_input_frame_number());
    }
}

/*
 * EIDOS_BATTLE_ONLY (the spot editor's Preview): no logos, no title, no
 * save, no field: on the first frame a battle is built in memory and the
 * battle module runs on top of everything else, the way an encounter starts
 * it (GAME_EVENT_CallProc of ov093 with a battle setup).  The player is
 * fresh game data with the party EIDOS_DEBUG_PARTY names (at
 * EIDOS_DEBUG_LEVEL); EIDOS_DEBUG_BATTLE is "trainer N" (single or double
 * as the trainer is) or "wild SPECIES LEVEL"; EIDOS_DEBUG_BMAP_AT gives the
 * place (its zone, season and hour go to the battle's situation).
 */
struct BoSituation {                    /* src/game/arm9/btl_setup_types.h's FieldSituation */
    int bgType, bgAttr;
    u8 weather, season;
    u16 zoneId;
    u8 hour, minute;
};
extern void GFL_HEAP_CreateChildHeap(u32 parent, u32 heapId, u32 size) __attribute__((weak));
extern void *GAME_DATA_Create(u16 heapId) __attribute__((weak));
extern void ZONEDATA_Init(u16 heapId) __attribute__((weak));
extern void POKEPARTY_Init(void *party) __attribute__((weak));
extern void BTL_SETUP_InitFieldSituation(struct BoSituation *sit) __attribute__((weak));
extern void BTL_SETUP_SetupTrainerSingle(void *bs, void *gd, const struct BoSituation *sit, u32 trainerId,
                                         u16 heapId) __attribute__((weak));
extern void BTL_SETUP_SetupTrainerDouble(void *bs, void *gd, const struct BoSituation *sit, u32 trainerId,
                                         u16 heapId) __attribute__((weak));
extern void BTL_SETUP_SetupWild(void *bs, void *gd, void *wildParty, const struct BoSituation *sit, u32 rule,
                                u16 heapId) __attribute__((weak));
extern void PROCSYS_PushGlobal(u32 overlayId, const void *procData, void *param) __attribute__((weak));
extern void *bw_dsref_ov010_d_021EFDAC __attribute__((weak));   /* the battle's ProcData (ov093) */
extern void *bw_dsref_ov010_ov093_id __attribute__((weak));     /* its overlay */

static int g_battle_only_done;

/* The proc on show (the global ProcSys's current one, +0x08): its overlay. */

static int current_overlay(void)
{
    const void *proc = ui_procsys_top(ui_root_procsys());

    return proc != NULL ? rds32(proc, PROC_OVERLAY) : -1;
}

/* Battle only: the battle is over when its module gives the screen back;
 * the game ends there (the logos under it are not wanted). */
void ui_battle_only_watch(void)
{
    static int seen;
    int ov;

    if (!g_battle_only_done || !g_debug_battle_started) {
        return;
    }
    ov = current_overlay();
    if (ov == 93) {
        seen = 1;
    } else if (seen && ov >= 0) {
        fprintf(stderr, "eidos: battle only: the battle is over\n");
        fflush(stderr);
        exit(0);
    }
}

int eidos_ui_battle_only(void)
{
    const char *v = ui_getenv("EIDOS_BATTLE_ONLY");

    return v != NULL && *v != '\0' && strcmp(v, "0") != 0;
}

void ui_battle_only(void)
{
    const char *what = ui_getenv("EIDOS_DEBUG_BATTLE"), *list = ui_getenv("EIDOS_DEBUG_PARTY");
    const char *at = ui_getenv("EIDOS_DEBUG_BMAP_AT");
    u16 lv = (u16)(ui_getenv("EIDOS_DEBUG_LEVEL") ? atoi(ui_getenv("EIDOS_DEBUG_LEVEL")) : 50);
    struct BoSituation sit;
    unsigned a1 = 0, a2 = 5, zone, season, hour;
    float x, z;
    void *gd, *party, *bs;

    if (g_battle_only_done || !eidos_ui_battle_only() || what == NULL) {
        return;
    }
    g_battle_only_done = 1;
    if (GFL_HEAP_CreateChildHeap == NULL || GAME_DATA_Create == NULL || GAME_DATA_GetMyParty == NULL
        || POKE_TOOL_Create == NULL || POKEPARTY_Add == NULL || BTL_SETUP_Create == NULL
        || BTL_SETUP_InitFieldSituation == NULL || PROCSYS_PushGlobal == NULL
        || &bw_dsref_ov010_d_021EFDAC == NULL || bw_dsref_ov010_d_021EFDAC == NULL) {
        fprintf(stderr, "eidos: battle only: the battle calls are not in this build\n");
        return;
    }
    /* the game system's own heaps (GAMESYSTEM_ProcInit makes them the same way) */
    GFL_HEAP_CreateChildHeap(1, 3, GAME_HEAP_SYSTEM);
    GFL_HEAP_CreateChildHeap(1, 4, GAME_HEAP_FIELD);
    gd = GAME_DATA_Create(3);
    if (ZONEDATA_Init != NULL) {
        ZONEDATA_Init(3);               /* the zone table (the battle's lights read it) */
    }
    party = gd != NULL ? GAME_DATA_GetMyParty(gd) : NULL;
    if (party == NULL) {
        return;
    }
    /* the player's party: the species named, at the level asked (the game
     * data starts from the save's: emptied first) */
    if (POKEPARTY_Init != NULL) {
        POKEPARTY_Init(party);
    }
    while (list != NULL && *list != '\0' && (POKEPARTY_GetCount == NULL || POKEPARTY_GetCount(party) < 6)) {
        u16 sp = (u16)strtoul(list, (char **)&list, 10);

        if (sp != 0) {
            (void)POKEPARTY_Add(party, POKE_TOOL_Create(sp, lv, 0, 4));
        }
        /* (to the next member: a ":level" the other switch's form has is passed over, not read; the loop stood
         * still on it for ever) */
        while (*list != '\0' && *list != ',') {
            list++;
        }
        while (*list == ',' || *list == ' ') {
            list++;
        }
    }
    if (POKEPARTY_GetCount != NULL && POKEPARTY_GetCount(party) == 0) {
        (void)POKEPARTY_Add(party, POKE_TOOL_Create(500, lv, 0, 4));
    }
    /* EIDOS_DEBUG_UNLOCK (the spot editor's Preview sets it): the eight badges, so a Pokemon of any level obeys
     * and the trainer card's rules are a finished game's (ui_debug_party gives them when the field runs, and a
     * battle-only start has no field) */
    if (ui_getenv("EIDOS_DEBUG_UNLOCK") != NULL && MISC_SetBadge != NULL && GAME_DATA_GetMiscSave != NULL) {
        unsigned bi;

        for (bi = 0; bi < 8u; bi++) {
            MISC_SetBadge(GAME_DATA_GetMiscSave(gd), bi);
        }
        fprintf(stderr, "eidos: battle only: the eight badges\n");
    }
    memset(&sit, 0, sizeof sit);
    BTL_SETUP_InitFieldSituation(&sit);
    if (at != NULL && sscanf(at, "%u %f %f %*u %u %u", &zone, &x, &z, &season, &hour) == 5) {
        sit.zoneId = (u16)zone;
        sit.season = (u8)season;
        sit.hour = (u8)hour;
    }
    bs = BTL_SETUP_Create(4);
    if (bs == NULL) {
        return;
    }
    if (sscanf(what, "trainer %u", &a1) == 1) {
        int dbl = ov010_EVENT_TRAINER_IsDoubleBattle != NULL && ov010_EVENT_TRAINER_IsDoubleBattle((int)a1);

        if (dbl && BTL_SETUP_SetupTrainerDouble != NULL) {
            BTL_SETUP_SetupTrainerDouble(bs, gd, &sit, a1, 4);
        } else if (BTL_SETUP_SetupTrainerSingle != NULL) {
            BTL_SETUP_SetupTrainerSingle(bs, gd, &sit, a1, 4);
        }
    } else if (sscanf(what, "wild %u %u", &a1, &a2) >= 1 && BTL_SETUP_SetupWild != NULL && POKEPARTY_Create != NULL) {
        /* "wild SPECIES LEVEL 2": a double, two of the species (dark grass,
         * FIELD_ENCOUNT_InitParam's rule) */
        void *wild = POKEPARTY_Create(4);
        unsigned count = 1;

        (void)sscanf(what, "wild %*u %*u %u", &count);
        (void)POKEPARTY_Add(wild, POKE_TOOL_Create((u16)a1, (u16)a2, 0, 4));
        if (count == 2u) {
            (void)POKEPARTY_Add(wild, POKE_TOOL_Create((u16)a1, (u16)a2, 0, 4));
        }
        BTL_SETUP_SetupWild(bs, gd, wild, &sit, count == 2u ? 1u : 0u, 4);
    } else {
        return;
    }
    PROCSYS_PushGlobal(&bw_dsref_ov010_ov093_id != NULL && bw_dsref_ov010_ov093_id != NULL
                           ? (u32)(uintptr_t)bw_dsref_ov010_ov093_id : 93u,
                       bw_dsref_ov010_d_021EFDAC, bs);
    g_debug_battle_started = 1;
    fprintf(stderr, "eidos: battle only: %s\n", what);
}
