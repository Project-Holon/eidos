/*
 * engine/boot/discord.c -- the player's status in Discord: what the game is
 * doing now, in words (docs/discord-status.md).
 *
 * Four times a second this reads where the game is, from the game's own
 * records as the interface does, and hands Discord's connection
 * (sdk/discord_ipc.h) a new status when it changed.  It writes nothing to the
 * game.  A room's code, an address or another player's name is never in it.
 */

#include <time.h>

#include "boot.h"
#include "battle/battle.h"
#include "discord_ipc.h"
#include "discord_status.h"
#include "game_addr.h"
#include "game_mem.h"
#include "game_numbers.h"
#include "game_state.h"
#include "game_text.h"
#include "mod_v6.h"

#define WEAK __attribute__((weak))

extern void      *GAME_DATA_GetMyStatus(void *gameData) WEAK;
extern const u16 *MYSTATUS_GetName(const void *status) WEAK;
extern u32        MYSTATUS_GetSex(const void *status) WEAK;
extern void      *GAME_DATA_GetMiscSave(void *gameData) WEAK;
extern u32        MISC_CountBadges(void *misc) WEAK;
extern void      *GAME_DATA_GetMyPlayerWork(void *gameData) WEAK;
extern u16        GAME_DATA_GetPlayerZoneId(const void *playerWork) WEAK;
extern u32        ZONEDATA_GetPlaceNameId(u32 zone) WEAK;
extern u32        ZONEDATA_IsUnionRoom(u32 zone) WEAK;
extern u8         TPOKE_DATA_GetTrainerKind(u32 trainerType) WEAK;
extern u32        POKEPARTY_GetCount(const void *party) WEAK;
extern void      *POKEPARTY_GetMember(void *party, u32 pos) WEAK;
extern u32        POKE_TOOL_GetPartyValue(void *mon, u32 param, u32 arg) WEAK;
extern const char *bw_lang_gamecode(void);

#define READ_EVERY_MS 250u

/* The menus' text banks (a/0/0/2). */
#define BANK_PLACES  0x59
#define BANK_CLASSES 0xBF
#define PLACE_FIRST  4u         /* before it: "Mystery Zone" and the like */

#define NAME_CHARS 8
#define PARAM_SPECIES 5u        /* POKE_TOOL_GetPartyValue */

/* Overlay 88, before a game runs. */
#define OV_TITLE 88

/* BattleSetupParam (src/game/arm9/btl_setup_types.h), the parts read here */
#define SETUP_COMPETITOR 0x00u
#define SETUP_RULE       0x04u
#define SETUP_PARTY      0x24u  /* four: the player's, the foe's, the partner's, the second foe's */
#define SETUP_TRAINER    0x48u  /* ... and the trainers                                           */
#define TRAINER_ID       0x00u
#define TRAINER_TYPE     0x04u
#define TRAINER_NAME     0x14u

enum { FOE_WILD, FOE_TRAINER, FOE_SUBWAY, FOE_LINK };
enum { RULE_SINGLE, RULE_DOUBLE, RULE_TRIPLE, RULE_ROTATION };
/* TPOKE_DATA_GetTrainerKind's answers with words of their own */
enum { KIND_LEADER = 2, KIND_ELITE_FOUR = 3, KIND_CHAMPION = 4 };

/* The game's programs that say more than the place does.  The others (the
 * Bag, the party, the options) keep the place. */
static const struct {
    int overlay;
    const char *text;
} k_apps[] = {
    { 119, "Trading Pokémon" },
    { 123, "At the Global Trade Station" },
    { 133, "Dressing up for a Musical" },
    { 170, "Sorting PC Boxes" },
    { 180, "Entering the Hall of Fame" },
    { 181, "Watching the credits" },
    { 182, "Watching the credits" },
    { 195, "A Pokémon is evolving" },
    { 212, "Checking the Pokédex" },
    { 215, "An Egg is hatching" },
    { 223, "Choosing a first Pokémon" },
};

static void set_line(char *line, const char *text)
{
    snprintf(line, BW_DISCORD_LINE_MAX, "%s", text);
    bw_discord_line_clean(line);
}

/* Where the player is, as the game names it; 0 when it has no name. */
static int read_place(void *data, char *out)
{
    const void *player = GAME_DATA_GetMyPlayerWork != NULL ? GAME_DATA_GetMyPlayerWork(data) : NULL;
    u32 zone, place;

    out[0] = '\0';
    if (player == NULL || GAME_DATA_GetPlayerZoneId == NULL || ZONEDATA_GetPlaceNameId == NULL) {
        return 0;
    }
    zone = GAME_DATA_GetPlayerZoneId(player);
    if (ZONEDATA_IsUnionRoom != NULL && ZONEDATA_IsUnionRoom(zone)) {
        set_line(out, ui_tr("Union Room"));
        return 1;
    }
    place = ZONEDATA_GetPlaceNameId(zone);
    if (place < PLACE_FIRST) {
        return 0;
    }
    set_line(out, ui_game_line(2, BANK_PLACES, place));
    return out[0] != '\0';
}

/* A foe of the battle: the trainer, or the wild Pokemon `n`. */
static void read_trainer(const void *trainer, int with_class, char *out)
{
    char name[64] = "", kind[64] = "";

    (void)ui_strbuf_utf8(rdp(trainer, TRAINER_NAME), name, (int)sizeof name, 0);
    if (with_class) {
        snprintf(kind, sizeof kind, "%s ", ui_game_line(2, BANK_CLASSES, rd32(trainer, TRAINER_TYPE)));
    }
    snprintf(out, BW_DISCORD_LINE_MAX, "%s%s", kind, name);
    bw_discord_line_clean(out);
}

static void read_wild(void *party, u32 n, char *out)
{
    const u32 species = POKE_TOOL_GetPartyValue(POKEPARTY_GetMember(party, n), PARAM_SPECIES, 0);

    species_name((int)species, out, BW_DISCORD_LINE_MAX);
    bw_discord_line_clean(out);
}

static const char *battle_words(u32 rule, int leader)
{
    switch (leader) {
    case KIND_LEADER:     return "Gym battle: %s";
    case KIND_ELITE_FOUR: return "Elite Four battle: %s";
    case KIND_CHAMPION:   return "Champion battle: %s";
    default:              break;
    }
    switch (rule) {
    case RULE_DOUBLE:   return "Double battle: %s";
    case RULE_TRIPLE:   return "Triple battle: %s";
    case RULE_ROTATION: return "Rotation battle: %s";
    default:            return NULL;
    }
}

/* The battle in play, into `out`; 0 outside one. */
static int read_battle(char *out)
{
    char foe[2][BW_DISCORD_LINE_MAX] = { "", "" }, foes[BW_DISCORD_LINE_MAX * 2 + 8];
    const char *words;
    u8 *setup;
    u32 competitor, rule;
    int leader = 0;
    Bt b;

    if (!bt_read(&b)) {
        return 0;
    }
    setup = rdp(b.main, 0x00);
    set_line(out, ui_tr("In a battle"));
    if (!gptr_ok(setup)) {
        return 1;
    }
    competitor = rd32(setup, SETUP_COMPETITOR);
    rule = rd32(setup, SETUP_RULE);
    if (competitor == FOE_LINK) {       /* another player's name is not ours to show */
        set_line(out, ui_tr("Link battle"));
        return 1;
    }
    if (competitor == FOE_SUBWAY) {
        set_line(out, ui_tr("Battle Subway battle"));
        return 1;
    }
    if (competitor == FOE_TRAINER) {
        const u8 *first = rdp(setup, SETUP_TRAINER + 4u), *second = rdp(setup, SETUP_TRAINER + 12u);

        if (!gptr_ok(first)) {
            return 1;
        }
        if (TPOKE_DATA_GetTrainerKind != NULL) {
            leader = TPOKE_DATA_GetTrainerKind(rd32(first, TRAINER_TYPE));
        }
        read_trainer(first, leader < KIND_LEADER || leader > KIND_CHAMPION, foe[0]);
        if (gptr_ok(second) && rd32(second, TRAINER_ID) != 0u) {
            read_trainer(second, 1, foe[1]);
        }
    } else if (competitor == FOE_WILD) {
        void *party = rdp(setup, SETUP_PARTY + 4u);

        if (!gptr_ok(party) || POKEPARTY_GetCount == NULL || POKEPARTY_GetMember == NULL
                || POKE_TOOL_GetPartyValue == NULL || POKEPARTY_GetCount(party) == 0u) {
            return 1;
        }
        read_wild(party, 0, foe[0]);
        if (rule == RULE_DOUBLE && POKEPARTY_GetCount(party) > 1u) {
            read_wild(party, 1, foe[1]);
        }
    }
    if (foe[0][0] == '\0') {
        return 1;
    }
    if (foe[1][0] != '\0') {
        snprintf(foes, sizeof foes, ui_trf("%s and %s"), foe[0], foe[1]);
    } else {
        snprintf(foes, sizeof foes, "%s", foe[0]);
    }
    words = battle_words(rule, leader);
    if (words == NULL) {
        words = competitor == FOE_WILD ? "Wild battle: %s" : "Trainer battle: %s";
    }
    snprintf(out, BW_DISCORD_LINE_MAX, ui_trf(words), foes);
    bw_discord_line_clean(out);
    return 1;
}

static u32 players_here(void)
{
    BwMpPlayer p;
    u32 i, n = 0;

    for (i = 0; i < bw_mp_player_count(); i++) {
        n += bw_mp_player_at(i, &p) == 0 && p.connected ? 1u : 0u;
    }
    return n;
}

/* The co-op game or the multiworld the player is in, if any. */
static void add_session(char *line)
{
    char s[64] = "";
    const u32 n = players_here();

    switch (bw_mp_state()) {
    case BW_MP_PLAYING:
    case BW_MP_GRACE:
        snprintf(s, sizeof s, ui_trf(bw_mp_is_host() ? "hosting co-op, %d players" : "co-op, %d players"), (int)n);
        bw_discord_line_add(line, BW_DISCORD_LINE_MAX, n > 1u ? s : ui_tr(bw_mp_is_host() ? "hosting co-op" : "co-op"));
        break;
    case BW_MP_PAUSED:
    case BW_MP_HOST_GONE:
    case BW_MP_RECONNECTING:
        bw_discord_line_add(line, BW_DISCORD_LINE_MAX, ui_tr("co-op paused"));
        break;
    default:
        break;
    }
    if (bw_mod_world_session() == BW_WORLD_ARCHIPELAGO) {
        bw_discord_line_add(line, BW_DISCORD_LINE_MAX, "Archipelago");
    } else if (bw_mod_world_session() == BW_WORLD_OPEN) {
        bw_discord_line_add(line, BW_DISCORD_LINE_MAX, "Multiworld");
    }
}

static void read_player(void *data, int with_name, BwDiscordStatus *s)
{
    void *me = GAME_DATA_GetMyStatus != NULL ? GAME_DATA_GetMyStatus(data) : NULL;
    char name[64];

    if (me == NULL || MYSTATUS_GetSex == NULL || MYSTATUS_GetName == NULL) {
        return;
    }
    s->player = MYSTATUS_GetSex(me) == 1u ? 'F' : 'M';
    snprintf(s->look, sizeof s->look, "%s", ui_tr(s->player == 'F' ? GAME_HERO_F : GAME_HERO_M));
    if (with_name) {
        (void)ui_utf8(MYSTATUS_GetName(me), NAME_CHARS, name, (int)sizeof name, 0);
        bw_discord_line_clean(name);
        bw_discord_line_add(s->more, sizeof s->more, name);
    }
}

static void add_badges(void *data, char *line)
{
    void *misc = GAME_DATA_GetMiscSave != NULL ? GAME_DATA_GetMiscSave(data) : NULL;
    char s[48];
    u32 n;

    if (misc == NULL || MISC_CountBadges == NULL) {
        return;
    }
    n = MISC_CountBadges(misc);
    snprintf(s, sizeof s, ui_trf("%d badges"), (int)n);
    bw_discord_line_add(line, BW_DISCORD_LINE_MAX, n == 1u ? ui_tr("1 badge") : s);
}

static const char *app_text(void)
{
    const void *proc = ui_game_proc();
    const int overlay = proc != NULL ? rds32(proc, PROC_OVERLAY) : -1;
    size_t i;

    for (i = 0; i < sizeof k_apps / sizeof k_apps[0]; i++) {
        if (k_apps[i].overlay == overlay) {
            return k_apps[i].text;
        }
    }
    return NULL;
}

/* The screens before a game runs; 0 when none is up. */
static int read_title(BwDiscordStatus *s)
{
    const void *root = ui_procsys_top(ui_root_procsys());
    const void *proc = root != NULL ? rdp_ds(root, PROC_DATA) : NULL;
    const u32 players = players_here();

    if (root == NULL || rds32(root, PROC_OVERLAY) != OV_TITLE) {
        return 0;
    }
    if (bw_mp_state() == BW_MP_LOBBY) {
        set_line(s->doing, ui_tr("In a co-op lobby"));
        if (players > 1u) {
            snprintf(s->more, sizeof s->more, ui_trf("%d players"), (int)players);
        } else {
            set_line(s->more, ui_tr("Waiting for players"));
        }
        return 1;
    }
    set_line(s->doing, ui_tr(proc != NULL && proc == bw_ds_try_ptr(GA_OV088_PROC_INTRO) ? "Starting a new game"
                             : "On the title screen"));
    add_session(s->more);
    return 1;
}

/* The running game's data, or NULL.  The game system's variable is set before
 * its parts are made and keeps its value after them, so its program has to be
 * the one that runs, past its start and before its end. */
static void *game_data(void)
{
    const void *root = ui_procsys_top(ui_root_procsys());
    const void *gs = ui_game_system();

    if (root == NULL || gs == NULL || rds32(root, PROC_SEQ) != (int)PROC_SEQ_MAIN || rdp_ds(root, PROC_WORK) != gs) {
        return NULL;
    }
    return rdp_ds(gs, GAMESYS_GAMEDATA);
}

/* The game now; 0 while none runs and the title does not either: a game that
 * starts or ends, or a screen of the title's menu. */
static int read_game(int with_name, BwDiscordStatus *s, BwDiscordStatus *unknown)
{
    const char *code = bw_lang_gamecode();
    char place[BW_DISCORD_LINE_MAX];
    const char *app;
    void *data;

    memset(s, 0, sizeof *s);
    s->game = strncmp(code, "IRA", 3) == 0 ? 'W' : 'B';
    *unknown = *s;
    set_line(unknown->doing, ui_tr("On the title screen"));
    if (read_title(s)) {
        return 1;
    }
    if (ui_game_system() == NULL) {     /* a screen of the title's menu, and no game has run yet */
        *s = *unknown;
        return 1;
    }
    data = game_data();
    if (data == NULL) {
        return 0;
    }
    read_player(data, with_name, s);
    app = app_text();
    if (!read_place(data, place)) {
        place[0] = '\0';
    }
    if (read_battle(s->doing)) {
        bw_discord_line_add(s->more, sizeof s->more, place);
    } else if (app != NULL) {
        set_line(s->doing, ui_tr(app));
        bw_discord_line_add(s->more, sizeof s->more, place);
    } else {
        set_line(s->doing, place[0] != '\0' ? place : ui_tr("Exploring Unova"));
    }
    add_badges(data, s->more);
    add_session(s->more);
    return 1;
}

void boot_discord_frame(void)
{
    static BwDiscordHold hold;
    static u64 next_ms;
    static long long start;
    static int on;
    const int choice = eidos_settings_get(EIDOS_OPT_DISCORD);
    BwDiscordStatus now, unknown;
    char json[BW_DISCORD_ACTIVITY_MAX];
    u64 ms;

    if (choice == 0) {
        if (on) {
            on = 0;
            bw_discord_set("");
        }
        return;
    }
    ms = bw_clock_ns() / 1000000u;
    if (ms < next_ms) {
        return;
    }
    next_ms = ms + READ_EVERY_MS;
    if (!bw_discord_available()) {
        return;
    }
    if (start == 0) {
        start = (long long)time(NULL);
    }
    if (!on) {
        on = 1;
        memset(&hold, 0, sizeof hold);
    }
    if (bw_discord_hold(&hold, read_game(choice == EIDOS_DISCORD_NAME, &now, &unknown) ? &now : NULL, &unknown, ms)
            && bw_discord_status_json(&hold.shown, start, json, sizeof json) != 0u) {
        bw_discord_set(json);
    }
}
