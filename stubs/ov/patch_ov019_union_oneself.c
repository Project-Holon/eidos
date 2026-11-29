/*
 * patches: src/game/ov019/union_oneself.c UNION_ONESELF_CheckEntryParties
 * keeps declarations
 *
 * A battle with another player asks the mods (battle.link,
 * sdk/mod_event_link.c, docs/mod-events.md).  The Union Room checks the
 * party against the battle's rules where a player chooses a battle (the
 * battle menu), accepts one (the yes to "would you like to battle?") and
 * accepts a multi battle.  Each caller takes an answer of 0 as a party that
 * may not enter: the game's own line that the party cannot take part, and
 * no battle.  When the game's own check lets the party in and a mod
 * refuses, the answer is 0 with no Pokemon marked.
 *
 * Without a refusal this is the game's own check.
 *
 * symbols:
 *   UNION_ONESELF_IsBattleStatus  0x0217B9BC  thumb ov019
 *   UNION_ONESELF_LoadRegulation  0x0217BA10  thumb ov019
 *   UNION_ONESELF_CheckMyParty  0x0217BA48  thumb  ov019
 *   UNION_ONESELF_CheckBattleTeamParty  0x0217BA6C  thumb  ov019
 */

struct UnionRoomWork;

/* sdk/mod_event_link.c, spelled out (docs/hooks.md). */
extern int bw_mod_link_battle_refused(int kind);

int UNION_ONESELF_IsBattleStatus(int status);
void UNION_ONESELF_LoadRegulation(struct UnionRoomWork *work, int status);
int UNION_ONESELF_CheckMyParty(struct UnionRoomWork *work, unsigned int *violationMask);
int UNION_ONESELF_CheckBattleTeamParty(struct UnionRoomWork *work, unsigned int *violationMask);

int UNION_ONESELF_CheckEntryParties(struct UnionRoomWork *work, int status, unsigned int *myPartyMask,
                                    unsigned int *battleTeamMask)
{
    int myPartyResult, battleTeamResult;

    *myPartyMask = 0;
    *battleTeamMask = 0;
    if (UNION_ONESELF_IsBattleStatus(status) == 0)
        return 1;
    UNION_ONESELF_LoadRegulation(work, status);
    myPartyResult = UNION_ONESELF_CheckMyParty(work, myPartyMask);
    battleTeamResult = UNION_ONESELF_CheckBattleTeamParty(work, battleTeamMask);
    if (myPartyResult == 0 || battleTeamResult == 0) {
        if (bw_mod_link_battle_refused(status)) {
            *myPartyMask = 0;
            *battleTeamMask = 0;
            return 0;
        }
        return 1;
    }
    return 0;
}
