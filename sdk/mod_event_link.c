/*
 * sdk/mod_event_link.c -- trade.link and battle.link (mod API version 7,
 * docs/mod-events.md): a trade or a battle with another player, asked of
 * this game's mods before the game tells the partner.
 *
 * The game's own checks answer through the port: the trade's last yes
 * (stubs/ov/patch_ov119_pokemontrade_nego.c, POKETRADE_NEGO_StepSendReply)
 * and the Union Room's party check for a battle
 * (stubs/ov/patch_ov019_union_oneself.c, UNION_ONESELF_CheckEntryParties).
 * Each answers 1 when a mod refused; the patch then takes the game's own
 * path for a Pokemon or a party the rules do not allow.
 */
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "link.h"
#include "mod_api.h"
#include "mod_event.h"

/* src/game/arm9/poke_tool_param.h */
#define LINK_PARAM_PERSONALITY 0x00u
#define LINK_PARAM_SPECIES     0x05u
#define LINK_PARAM_OT_ID       0x07u
#define LINK_PARAM_FORM        0x6Fu
#define LINK_PARAM_LEVEL       0x9Eu

struct PokemonParam;
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *mon, u32 paramId, u32 arg) __attribute__((weak));

static u32 value_of(void *mon, u32 id)
{
    if (mon == NULL || POKE_TOOL_GetPartyValue == NULL)
        return 0u;
    return POKE_TOOL_GetPartyValue((struct PokemonParam *)mon, id, 0u);
}

int bw_mod_link_trade_refused(void *given, int box, int slot, int in_party, void *received)
{
    BwEventPayload p;
    int refused;

    memset(&p, 0, sizeof p);
    p.trade_link.given.handle = (u32)(uintptr_t)given;
    p.trade_link.given.place = (u8)(in_party ? BW_MON_PARTY : BW_MON_BOX);
    p.trade_link.given.box = (u8)(in_party ? 0 : box);
    p.trade_link.given.slot = (u8)slot;
    p.trade_link.given_species = (u16)value_of(given, LINK_PARAM_SPECIES);
    p.trade_link.received_species = (u16)value_of(received, LINK_PARAM_SPECIES);
    p.trade_link.received_level = (u8)value_of(received, LINK_PARAM_LEVEL);
    p.trade_link.received_form = (u8)value_of(received, LINK_PARAM_FORM);
    p.trade_link.partner = (u8)bw_link_partner_peer();
    p.trade_link.received_personality = value_of(received, LINK_PARAM_PERSONALITY);
    p.trade_link.received_trainer_id = value_of(received, LINK_PARAM_OT_ID);
    refused = bw_mod_event_fire(BW_EVENT_TRADE_LINK, &p);
    fprintf(stderr, "eidos: trade.link: gives %s %u slot %u species %u (personality %08x, trainer %08x); "
                    "gets species %u form %u level %u (personality %08x, trainer %08x); partner %u%s\n",
            in_party ? "party" : "box", (unsigned)p.trade_link.given.box, (unsigned)p.trade_link.given.slot,
            (unsigned)p.trade_link.given_species, (unsigned)value_of(given, LINK_PARAM_PERSONALITY),
            (unsigned)value_of(given, LINK_PARAM_OT_ID), (unsigned)p.trade_link.received_species,
            (unsigned)p.trade_link.received_form, (unsigned)p.trade_link.received_level,
            (unsigned)p.trade_link.received_personality, (unsigned)p.trade_link.received_trainer_id,
            (unsigned)p.trade_link.partner, refused ? ": refused" : "");
    return refused;
}

int bw_mod_link_battle_refused(int kind)
{
    BwEventPayload p;
    int refused;

    memset(&p, 0, sizeof p);
    p.battle_link.kind = (u8)kind;
    p.battle_link.partner = (u8)bw_link_partner_peer();
    refused = bw_mod_event_fire(BW_EVENT_BATTLE_LINK, &p);
    fprintf(stderr, "eidos: battle.link: kind %d (partner %u)%s\n", kind, (unsigned)p.battle_link.partner,
            refused ? ": refused" : "");
    return refused;
}
