/*
 * sdk/mod_api.h -- the mod ABI: the types, the events and the entry points
 * (docs/mod-abi.md).
 *
 * A mod with code is a native library compiled against this header and
 * sdk/mod_state.h.  Everything a mod compiles against is in those two
 * headers, and nothing else is part of the ABI.  The surface is frozen
 * within an interface version: event names, event ids, payload layouts, the
 * handler type and every state and service call stay as they are, and a
 * change to any of them raises BW_MOD_API_VERSION and the surface hash
 * (docs/mod-abi.md, section 3).
 *
 * The port owns every struct here.  A payload is filled by the port when the
 * event fires; the game's own structs are never exposed, because aletheia
 * restructures them (docs/mod-payloads.md, section 0).
 *
 * This file is under the MIT License (LICENSE-MIT), so that a mod may have any
 * license (LEGAL.md).
 */

#ifndef BW_PORT_MOD_API_H
#define BW_PORT_MOD_API_H

#include "types.h"

#ifdef __cplusplus
extern "C" {
#endif

/*
 * The interface version.  A mod states the version it was built against in
 * its manifest, and the port refuses a mod whose number is outside
 * BW_MOD_API_MIN to BW_MOD_API_VERSION (the rule in docs/mod-abi.md,
 * section 3).
 *
 * Version 2 added the script command hooks: the host table's script call
 * and the command's view.
 *
 * Version 3 gave the command's view the whole operand area: the operands
 * are bytes and the view holds every byte of every command of both script
 * VMs, so a handler can reach an operand past the eighth word.  It added
 * the services table's state_in_step, which answers for the calling mod
 * whether its own saved data was written with the save in force.
 *
 * Version 4 appended the state table's mon_release, item_count and
 * item_add.  Nothing moved, so a
 * version 3 mod still loads.
 *
 * Version 5 appended the services table's event_player, shared_get,
 * shared_set, shared_add and shared_cas (multiplayer).  Nothing moved, so version 3 and 4 mods still
 * load.
 *
 * Version 6 appended, for content and online mods: members in memory, text
 * entries, work variables, badges, field scripts, the type chart, text
 * input, a mod's own files, the metaxy world sessions and the Archipelago
 * link, and other players in the field; and the events script.done to
 * ap.  Nothing moved, so version 3 to 5 mods still load.
 *
 * Version 7 appended the state table's national_dex, national_dex_set
 * and mystery_card_add (the Pokedex's National mode, a Wonder Card from
 * a mod).  Nothing moved, so version 3 to 6 mods still load.
 *
 * Version 8: move.known also asks for the party screen's field moves
 * (BW_MOVE_SITE_PARTY_MENU), of mods that state version 8 alone.  Nothing
 * moved, so version 3 to 7 mods still load.
 *
 * Version 9 appends mon.create's `ability` and the field ids of a Pokemon's
 * numbers past BW_MON_FIELD_PP4, and the rules read a Pokemon's numbers and
 * the battle's counts by name (docs/mod-rules-language.md).  Nothing moved,
 * so version 3 to 8 mods still load.
 */
#define BW_MOD_API_VERSION 9
/* The oldest interface a mod may state: version 3 mods see the same table
 * without the entries version 4 appended. */
#define BW_MOD_API_MIN 3

/*
 * The surface hash: a digest of every struct's size and field offsets,
 * every enum value and every table member in this header and in
 * sdk/mod_state.h.  A test recomputes it and compares; a change to the
 * surface that does not raise BW_MOD_API_VERSION and update this number
 * fails the test (docs/mod-abi.md, section 3).
 *
 * This is the 32-bit number, the port's reference configuration.  The three
 * tables hold function pointers, so their layout follows the pointer width
 * and the hash follows it; the test carries the other width's number, so a
 * change fails on every width the port is built at.
 */
#define BW_MOD_API_HASH 0xC2BE38C7u

/* ------------------------------------------------------------------ */
/* The event header                                                    */
/* ------------------------------------------------------------------ */

/*
 * Every payload starts with this.  A handler reads `kind` to know the event
 * and `size` to know how much of the payload the port filled; a payload only
 * grows at the end within a version.
 */
typedef struct BwEvent {
    u32 size;   /* sizeof the concrete payload, as the port built it */
    u32 kind;   /* the BW_EVENT_* id of the event */
} BwEvent;

/* ------------------------------------------------------------------ */
/* The Pokemon reference                                                */
/* ------------------------------------------------------------------ */

/* Where a Pokemon is. */
enum {
    BW_MON_PARTY  = 0,
    BW_MON_BOX    = 1,
    BW_MON_BATTLE = 2,
    BW_MON_WILD   = 3
};

/*
 * A Pokemon, as a payload names it.  `handle` is the game's own reference (a
 * party or box record, or a battle record) and is only ever passed back to
 * the state calls, so the game's record layout stays out of the ABI.
 */
typedef struct BwMonRef {
    u32 handle;   /* opaque; passed back to the state calls, never read */
    u8  place;    /* BW_MON_PARTY, BW_MON_BOX, BW_MON_BATTLE, BW_MON_WILD */
    u8  side;     /* in battle: 0 the player's side, 1 the opponent's */
    u8  box;      /* in a box: the box number; in battle: the trainer the Pokemon belongs to (0 the player, 1 the
                   * opponent, 2 the player's partner, 3 the opponent's) */
    u8  slot;     /* the position in the party, the box or, in battle, that trainer's team */
} BwMonRef;

/* An empty reference: no Pokemon. */
#define BW_MON_REF_NONE { 0u, (u8)BW_MON_PARTY, 0u, 0u, 0u }

/* ------------------------------------------------------------------ */
/* The handler and its return                                          */
/* ------------------------------------------------------------------ */

/*
 * A handler is one C function per event.  `mod_state` is the mod's own
 * pointer (the value its start-up entry returned) and `event` points at the
 * payload, valid only for the call (docs/mod-events.md, section 2).
 */
typedef int (*BwEventHandler)(void *mod_state, BwEvent *event);

enum {
    BW_EVENT_CONTINUE = 0,   /* the game goes on */
    BW_EVENT_REFUSE   = 1    /* the port produces the event's refused outcome */
};

/* ------------------------------------------------------------------ */
/* The event ids                                                       */
/* ------------------------------------------------------------------ */

/*
 * One constant per stable event, named after the event in upper case:
 * `battle.faint` is BW_EVENT_BATTLE_FAINT.  An id never changes and is
 * never reused.  The list is the one of docs/mod-events.md, section 1, and
 * the bindings are mod/declared_set.txt's fourth column.
 */
enum {
    /* session */
    BW_EVENT_GAME_NEW    = 1,
    BW_EVENT_SAVE_BEGIN  = 2,
    BW_EVENT_SAVE_DONE   = 3,
    BW_EVENT_SAVE_LOAD   = 4,
    BW_EVENT_GAME_CLEARED = 5,

    /* world */
    BW_EVENT_ROUTE_CHANGE = 10,
    BW_EVENT_MAP_WARP     = 11,
    BW_EVENT_PLAYER_STEP  = 12,
    BW_EVENT_TRAINER_SPOTTED = 13,
    BW_EVENT_NPC_TALK     = 14,
    BW_EVENT_MENU_OPEN    = 15,
    BW_EVENT_MENU_BUILD   = 16,
    BW_EVENT_FIELD_MOVE   = 17,
    BW_EVENT_PC_OPEN      = 18,

    /* encounters */
    BW_EVENT_ENCOUNTER_WILD     = 30,
    BW_EVENT_ENCOUNTER_STATIC   = 31,
    BW_EVENT_ENCOUNTER_TRAINER  = 32,

    /* pokemon */
    BW_EVENT_MON_CREATE    = 40,
    BW_EVENT_MON_RECEIVE   = 41,
    BW_EVENT_MON_NICKNAME  = 42,
    BW_EVENT_MON_EVOLVE    = 43,
    BW_EVENT_MON_EXP       = 44,
    BW_EVENT_MON_LEVELUP   = 45,
    BW_EVENT_MOVE_LEARN    = 46,
    BW_EVENT_MON_RELEASE   = 47,
    BW_EVENT_BOX_DEPOSIT   = 48,
    BW_EVENT_BOX_WITHDRAW  = 49,
    BW_EVENT_PARTY_SWAP    = 50,
    BW_EVENT_MON_HELDITEM  = 51,
    BW_EVENT_EGG_HATCH     = 52,
    BW_EVENT_TRADE_INGAME  = 53,
    BW_EVENT_MON_CURE      = 54,    /* version 4 */
    BW_EVENT_MON_PP        = 55,    /* version 4 */
    BW_EVENT_MON_FORM      = 56,    /* version 4 */

    /* battle */
    BW_EVENT_BATTLE_START  = 70,
    BW_EVENT_BATTLE_ACTION = 71,
    BW_EVENT_BATTLE_ITEM   = 72,
    BW_EVENT_BATTLE_SWITCH = 73,
    BW_EVENT_BATTLE_ESCAPE = 74,
    BW_EVENT_BATTLE_MOVE   = 75,
    BW_EVENT_BATTLE_DAMAGE = 76,
    BW_EVENT_BATTLE_FAINT  = 77,
    BW_EVENT_CATCH_ATTEMPT = 78,
    BW_EVENT_CATCH_RESULT  = 79,
    BW_EVENT_BATTLE_END    = 80,
    BW_EVENT_WHITEOUT      = 81,
    BW_EVENT_BATTLE_TRAINER_MON = 82,   /* version 4 */
    BW_EVENT_BATTLE_EXP    = 83,        /* version 4 */
    BW_EVENT_BATTLE_AI     = 84,        /* version 5 */
    BW_EVENT_BATTLE_AI_REPLACE = 85,    /* version 5 */
    BW_EVENT_BATTLE_ABILITY = 86,       /* version 5 */
    BW_EVENT_BATTLE_STAT   = 87,        /* version 5 */
    BW_EVENT_BATTLE_HELD_ITEM = 88,     /* version 5 */
    BW_EVENT_BATTLE_STATUS = 89,        /* version 5 */
    BW_EVENT_BATTLE_TURN   = 113,       /* version 5 */

    /* items, money and healing */
    BW_EVENT_ITEM_ADD     = 90,
    BW_EVENT_ITEM_USE     = 91,
    BW_EVENT_SHOP_BUY     = 92,
    BW_EVENT_MONEY_CHANGE = 93,
    BW_EVENT_HEAL         = 94,
    BW_EVENT_HEAL_HP      = 95,     /* version 4 */
    BW_EVENT_MON_REVIVE   = 96,     /* version 4 */

    /* progress */
    BW_EVENT_BADGE_GET    = 110,
    BW_EVENT_FLAG_SET     = 111,
    BW_EVENT_DEX_REGISTER = 112,

    /* version 6 */
    BW_EVENT_SCRIPT_DONE        = 114,
    BW_EVENT_MOVE_FORGET        = 115,
    BW_EVENT_MON_SHINY          = 116,
    BW_EVENT_ITEM_USABLE        = 117,
    BW_EVENT_SEASON_CHANGE      = 118,
    BW_EVENT_ENCOUNTER_SLOT     = 119,
    BW_EVENT_BATTLE_TYPE_EFFECT = 120,
    BW_EVENT_STARTER_CHOICES    = 121,
    BW_EVENT_EGG_SPECIES        = 122,
    BW_EVENT_TEXT_INPUT_DONE    = 123,
    BW_EVENT_WORLD              = 124,
    BW_EVENT_AP                 = 125,
    BW_EVENT_MOVE_KNOWN         = 126,
    BW_EVENT_WEB                = 127,
    BW_EVENT_SETTING_BUTTON     = 128,
    BW_EVENT_CONFIRM_DONE       = 129,
    BW_EVENT_TRADE_LINK         = 130,     /* version 7 */
    BW_EVENT_BATTLE_LINK        = 131,     /* version 7 */
    BW_EVENT_BATTLE_GIMMICK     = 132,     /* version 7 */
    BW_EVENT_BATTLE_GIMMICK_END = 133,     /* version 7 */
    BW_EVENT_BATTLE_CODE        = 134      /* version 7 */
};

/* Version 6: where the game asks whether a Pokemon knows a move
 * (move.known). */
enum {
    BW_MOVE_SITE_FRONT_TILE = 0,     /* A on the field (Surf's water, Waterfall) */
    BW_MOVE_SITE_SCRIPT     = 1,     /* a script (Cut's tree, Strength's boulder,
                                      * the people who ask about a move) */
    BW_MOVE_SITE_PARTY_MENU = 2      /* the party screen's field moves (version 8) */
};

/* ------------------------------------------------------------------ */
/* The small enums                                                     */
/* ------------------------------------------------------------------ */

/* Version 6: the wild slot table an encounter.slot pick is from. */
enum {
    BW_ENCOUNTER_SLOT_GROUND  = 0,   /* grass, dark grass, caves: 12 slots */
    BW_ENCOUNTER_SLOT_WATER   = 1,   /* surfing and rippling water: 5 */
    BW_ENCOUNTER_SLOT_FISHING = 2    /* fishing: 5 */
};

/* Version 6: the battle's affinity classes (battle.type_effect). */
enum {
    BW_TYPE_EFFECT_NONE      = 0,
    BW_TYPE_EFFECT_QUARTER   = 1,
    BW_TYPE_EFFECT_HALF      = 2,
    BW_TYPE_EFFECT_NORMAL    = 3,
    BW_TYPE_EFFECT_DOUBLE    = 4,
    BW_TYPE_EFFECT_QUADRUPLE = 5
};

/* Version 6: the egg rules the game applies after the base species
 * (egg.species; all set by default). */
enum {
    BW_EGG_RULE_NIDORAN  = 0x01u,   /* Nidoran female: either Nidoran */
    BW_EGG_RULE_VOLBEAT  = 0x02u,   /* Illumise: Volbeat or Illumise */
    BW_EGG_RULE_MANAPHY  = 0x04u,   /* Manaphy: Phione */
    BW_EGG_RULE_INCENSE  = 0x08u,   /* the baby needs its incense */
    BW_EGG_RULE_SHELLOS  = 0x10u,   /* Shellos and Gastrodon: the mother's form */
    BW_EGG_RULE_BURMY    = 0x20u,   /* Burmy: the mother's form */
    BW_EGG_RULE_BASCULIN = 0x40u    /* Basculin: the mother's form */
};

/* Version 6: what text_input accepts. */
enum {
    BW_TEXT_INPUT_NAME = 0,   /* the game's letters */
    BW_TEXT_INPUT_CODE = 1,   /* letters and digits */
    BW_TEXT_INPUT_LINK = 2    /* every printable character: room links */
};

/* Version 6: the owner actions of world_owner. */
enum {
    BW_WORLD_OWNER_START  = 0,
    BW_WORLD_OWNER_CLOSE  = 1,
    BW_WORLD_OWNER_DELETE = 2
};

/* Version 6: what a world event is (BwWorld.kind). */
enum {
    BW_WORLD_GENERATED = 0,   /* bytes: "<code> <owner key>" */
    BW_WORLD_WAIT      = 1,   /* bytes: the place in the queue */
    BW_WORLD_JOINED    = 2,   /* bytes: "<player> <player key>\n<player data JSON>" */
    BW_WORLD_ITEMS     = 3,   /* bytes: "<index> <item id> <from player> ..." */
    BW_WORLD_POSITION  = 4,   /* bytes: "<player> <zone> <x> <y> <z> <dir>" */
    BW_WORLD_PLAYER_IN = 5,   /* another player came */
    BW_WORLD_PLAYER_OUT = 6,  /* another player left */
    BW_WORLD_ERROR     = 7,   /* bytes: the reason (docs/mod-services.md) */
    BW_WORLD_CLOSED    = 8,   /* the link to metaxy ended */
    BW_WORLD_OWNER_DONE = 9   /* an owner action was done */
};

/* Version 6: what an ap event is (BwAp.kind). */
enum {
    BW_AP_LINKED  = 0,   /* the room answered */
    BW_AP_MESSAGE = 1,   /* bytes: one Archipelago JSON message */
    BW_AP_ERROR   = 2,   /* bytes: the reason */
    BW_AP_CLOSED  = 3
};

/* How an encounter was rolled (encounter.wild). */
enum {
    BW_ENCOUNTER_GRASS       = 0,
    BW_ENCOUNTER_DARK_GRASS   = 1,
    BW_ENCOUNTER_SURF        = 2,
    BW_ENCOUNTER_FISHING     = 3,
    BW_ENCOUNTER_SHAKING     = 4,
    BW_ENCOUNTER_RIPPLING    = 5,
    BW_ENCOUNTER_DUST        = 6
};

/* How a Pokemon reached the player (mon.receive). */
enum {
    BW_RECEIVE_CATCH      = 0,
    BW_RECEIVE_GIFT       = 1,
    BW_RECEIVE_STATIC     = 2,
    BW_RECEIVE_EGG        = 3,
    BW_RECEIVE_TRADE      = 4
};

/* The battle format (battle.start, encounter.trainer). */
enum {
    BW_FORMAT_SINGLE   = 0,
    BW_FORMAT_DOUBLE   = 1,
    BW_FORMAT_TRIPLE   = 2,
    BW_FORMAT_ROTATION = 3,
    BW_FORMAT_MULTI    = 4
};

/* What the player chose in battle (battle.action). */
enum {
    BW_ACTION_FIGHT  = 0,
    BW_ACTION_SWITCH = 1,
    BW_ACTION_RUN    = 2
};

/* How a battle ended (battle.end). */
enum {
    BW_OUTCOME_WIN    = 0,
    BW_OUTCOME_LOSS   = 1,
    BW_OUTCOME_FLED   = 2,
    BW_OUTCOME_CAUGHT = 3,
    BW_OUTCOME_DRAW   = 4
};

/* How a Pokemon learns a move (move.learn). */
enum {
    BW_MOVE_SOURCE_LEVEL      = 0,
    BW_MOVE_SOURCE_TM         = 1,
    BW_MOVE_SOURCE_TUTOR      = 2,
    BW_MOVE_SOURCE_RELEARNER = 3
};

/* How a Pokemon evolves (mon.evolve). */
enum {
    BW_EVOLVE_LEVEL      = 0,
    BW_EVOLVE_ITEM       = 1,
    BW_EVOLVE_TRADE      = 2,
    BW_EVOLVE_FRIENDSHIP = 3,
    BW_EVOLVE_OTHER      = 4
};

/* Where a heal came from (heal). */
enum {
    BW_HEAL_CENTRE = 0,
    BW_HEAL_SCRIPT = 1,
    BW_HEAL_POWER  = 2
};

/* Where experience comes from (mon.exp). */
enum {
    BW_EXP_BATTLE  = 0,
    BW_EXP_DAYCARE = 1
};

/* What cures a status (mon.cure), restores PP (mon.pp) or changes a form
 * (mon.form). */
enum {
    BW_CURE_FIELD_ITEM = 0,     /* an item on the party screen */
    BW_CURE_BATTLE     = 1,     /* anything in a battle: item, move, ability, berry */
    BW_CURE_PARTY      = 2      /* a party heal: a Centre or another script, a power */
};
enum {
    BW_PP_FIELD_ITEM = 0,       /* an item on the party screen */
    BW_PP_BATTLE     = 1        /* anything in a battle */
};
enum {
    BW_FORM_FIELD  = 0,         /* outside a battle: an item, the season, a script */
    BW_FORM_BATTLE = 1          /* in a battle: an ability, a move, a held item */
};

/* How the player got into a zone (route.change). */
enum {
    BW_ZONE_WARP = 0,   /* a map change: a door, stairs, a warp tile, Fly, Dig,
                         * an Escape Rope, a whiteout, a script */
    BW_ZONE_WALK = 1    /* walking over a zone border on the same map */
};

/* What raised the level (mon.levelup). */
enum {
    BW_LEVELUP_BATTLE = 0,  /* experience from a battle */
    BW_LEVELUP_ITEM   = 1   /* an item used on the party screen */
};

/* Where an item comes from (item.add). */
enum {
    BW_ITEM_FROM_OTHER    = 0,  /* a caller the port does not name */
    BW_ITEM_FROM_SCRIPT   = 1,  /* a script: an item on the ground, a gift from a person */
    BW_ITEM_FROM_GIFT     = 2,  /* a gift the game hands out outside a script (the postman, a gift item) */
    BW_ITEM_FROM_PURCHASE = 3,  /* a shop, or a stall in a link room */
    BW_ITEM_FROM_BATTLE   = 4,  /* a battle puts it in the bag */
    BW_ITEM_FROM_RETURN   = 5,  /* a held item or mail goes back to the bag */
    BW_ITEM_FROM_REWARD   = 6   /* a link or minigame reward */
};

/* Why the money changes (money.change). */
enum {
    BW_MONEY_OTHER    = 0,  /* a caller the port does not name */
    BW_MONEY_SCRIPT   = 1,  /* a script gives or takes it */
    BW_MONEY_PURCHASE = 2,  /* a shop, or a stall in a link room */
    BW_MONEY_SALE     = 3,  /* the bag sells an item */
    BW_MONEY_BATTLE   = 4   /* after a battle: a prize when it goes up, a loss when it goes down */
};

/* What brought a fainted Pokemon back (mon.revive). */
enum {
    BW_REVIVE_FIELD_ITEM  = 0,  /* Revive, Max Revive, Revival Herb, Sacred Ash */
    BW_REVIVE_BATTLE_ITEM = 1,  /* the same from the battle bag */
    BW_REVIVE_MOVE        = 2,  /* a move or an ability */
    BW_REVIVE_CENTRE      = 3,  /* a Pokemon Centre */
    BW_REVIVE_POWER       = 4,  /* the Entralink HP-restore power */
    BW_REVIVE_SCRIPT      = 5   /* any other script heal */
};

/* Where an HP restore happens (heal.hp). */
enum {
    BW_HEAL_HP_FIELD  = 0,  /* an item used from the bag or the party screen */
    BW_HEAL_HP_BATTLE = 1,  /* any HP restore in a battle: a bag item, a held
                             * item, a move or an ability */
    BW_HEAL_HP_PARTY  = 2   /* a party heal: a Centre or another script, the
                             * HP-restore power (one event per member) */
};

/* ------------------------------------------------------------------ */
/* The payloads                                                        */
/* ------------------------------------------------------------------ */

/*
 * One struct per stable event, BwEvent first (docs/mod-payloads.md,
 * section 2).  The fields marked *mod* in that document may be written by a
 * handler; the port reads them back and applies them before the game
 * function continues.  A write to any other field has no effect.
 */

/* session */

/*
 * game.new: the player starts a new game, when the first map is set up.
 */
typedef struct BwGameNew {
    BwEvent h;
} BwGameNew;

/*
 * save.begin: the game starts writing a save.
 */
typedef struct BwSaveBegin {
    BwEvent h;
    u32 play_seconds;   /* play time */
    u16 zone;           /* where the player saves */
} BwSaveBegin;

/*
 * save.done: a save has been written (or failed: ok says which).
 */
typedef struct BwSaveDone {
    BwEvent h;
    u32 play_seconds;
    u16 zone;
    u8  ok;             /* the save was written */
} BwSaveDone;

/*
 * save.load: a save has been read and the game is about to run from it.
 */
typedef struct BwSaveLoad {
    BwEvent h;
    u32 play_seconds;
    u16 zone;
    u8  state_in_step;  /* the port's own saved data; the port does not
                         * fill it, and a mod's own file is per mod, so the
                         * mod asks the services table's state_in_step */
} BwSaveLoad;

/*
 * game.cleared: the player beat the Champion; the ending (Hall of Fame,
 * credits, the save screen) starts.
 */
typedef struct BwGameCleared {
    BwEvent h;
    u32 play_seconds;
    u8  team_count;
    BwMonRef team[6];
} BwGameCleared;

/* world */

/*
 * route.change: the player is in a new zone, by any way in: a map change
 * (a door, stairs, a warp tile, Fly, Dig, an Escape Rope, a whiteout, a
 * script) or a walk over a zone border on the same map.
 */
typedef struct BwRouteChange {
    BwEvent h;
    u16 zone;       /* the new zone */
    u16 prev_zone;  /* the zone left */
    u8  season;
    /* Version 4. */
    u8  how;        /* BW_ZONE_* */
} BwRouteChange;

/*
 * map.warp: the player is about to warp to another map (a door, stairs,
 * Fly, a cave exit); the destination can be changed.
 */
typedef struct BwMapWarp {
    BwEvent h;
    u16 zone;       /* where the warp starts */
    u16 dest_zone;  /* *mod: where it leads */
    s16 dest_x;     /* *mod: the arrival cell */
    s16 dest_z;     /* *mod */
} BwMapWarp;

/*
 * player.step: the player stands or walks on the field.  It fires every
 * frame the player has control, not once a step: compare the cell with the
 * one before to count steps.
 */
typedef struct BwPlayerStep {
    BwEvent h;
    u16 zone;
    s16 x, y, z;    /* the cell after the step */
    u8  dir;        /* the facing */
    u8  mode;       /* walking, running, cycling, surfing */
} BwPlayerStep;

/*
 * trainer.spotted: a trainer saw the player and is about to walk up for a
 * battle; refused, the trainer does not see the player.
 */
typedef struct BwTrainerSpotted {
    BwEvent h;
    u16 trainer_id;
    u16 partner_id; /* the second trainer of a double, or 0 */
    u8  distance;   /* cells between them */
} BwTrainerSpotted;

/*
 * npc.talk: the player pressed A at a person or object; refused, nothing
 * happens.
 */
typedef struct BwNpcTalk {
    BwEvent h;
    u16 zone;
    u16 object_id;  /* the person or object talked to */
    u16 script_id;  /* the script the talk runs */
} BwNpcTalk;

/*
 * menu.open: the player opened the field menu (X); refused, it does not
 * open.
 */
typedef struct BwMenuOpen {
    BwEvent h;
} BwMenuOpen;

/*
 * menu.build: the field menu lists its entries; the list can be changed.
 */
typedef struct BwMenuBuild {
    BwEvent h;
    u32 entries;    /* *mod: one bit per menu entry shown */
} BwMenuBuild;

/*
 * field.move: the game checks whether one of its ten field action slots is
 * allowed here (FIELD_SKILL_CHECK_FillUseFlags asks for each, slot 0 to 9).
 * The bag and the Y shortcut menu read these slots: slot 0 is the bicycle;
 * the other slots are zone and tile checks whose items are not mapped yet.
 * Refused, the slot answers "not allowed".  `move` is the slot number, not
 * a move id.  The party screen's field moves (Cut, Surf, Fly, Dig,
 * Teleport...) do not go through this check and do not fire it yet.
 */
typedef struct BwFieldMove {
    BwEvent h;
    u16 move;       /* the field move */
    BwMonRef user;  /* the Pokemon using it */
} BwFieldMove;

/*
 * pc.open: a script opens the Pokemon storage system: a PC (in a Pokemon
 * Centre or anywhere else) or the Battle Box.  It is the only way into the
 * box screen.  Refused, it does not open.
 */
typedef struct BwPcOpen {
    BwEvent h;
} BwPcOpen;

/* encounters */

/*
 * encounter.wild: a wild Pokemon was rolled on the field, before the battle
 * starts; species, level and shiny can be changed, or the roll done again;
 * refused, there is no encounter.
 */
typedef struct BwEncounterWild {
    BwEvent h;
    u16 zone;
    u8  method;     /* BW_ENCOUNTER_* */
    u8  slot;       /* the encounter table slot rolled */
    u16 species;    /* *mod */
    u8  level;      /* *mod */
    u8  shiny;      /* *mod: 1 forces shiny, 0 leaves the roll */
    u8  double_;    /* a double wild battle */
    /* Version 4. */
    u8  reroll;     /* *mod: 1 rolls the encounter again and fires again */
    u8  level2;     /* *mod: the second Pokemon of a double (dark grass) */
    u16 species2;   /* *mod: the same; 0 when there is no second */
} BwEncounterWild;

/*
 * encounter.static: a story or fixed battle with a wild Pokemon is about to
 * start (a legendary, a gift battle); species, level and the battle's song
 * can be changed.
 */
typedef struct BwEncounterStatic {
    BwEvent h;
    u16 zone;
    u16 species;    /* *mod */
    u8  level;      /* *mod */
    u8  kind;       /* static, legendary, scripted */
    /* Version 7. */
    u16 music;      /* *mod: the battle's song, a sequence id */
} BwEncounterStatic;

/*
 * encounter.trainer: a trainer battle is about to be set up; the battle's
 * song can be changed.
 */
typedef struct BwEncounterTrainer {
    BwEvent h;
    u16 trainer_id;
    u16 partner_id; /* the second trainer, or 0 */
    u8  format;     /* BW_FORMAT_* */
    /* Version 7. */
    u16 music;      /* *mod: the battle's song, a sequence id */
} BwEncounterTrainer;

/* pokemon */

/*
 * mon.create: the game creates a Pokemon (wild, gift, egg, a trainer's);
 * species, level, shiny and nature can be changed.
 */
typedef struct BwMonCreate {
    BwEvent h;
    u16 species;    /* *mod */
    u8  level;      /* *mod */
    u8  shiny;      /* *mod */
    u8  nature;     /* *mod: the nature, or 0xFF to leave the roll */
    u32 personality; /* the personality value the game rolled */
    /* Version 7.  A shiny lock reads BW_SHINY_NEVER, and BW_SHINY_ROLL
     * lifts it; `shiny` 1 still forces a shiny one. */
    u8  shiny_mode; /* *mod: BW_SHINY_*, the mode the game asked for */
    /* The game's own roll is 1 in 8192; with N from 1 to 8191 here and the
     * mode BW_SHINY_ROLL, the port adds a draw so the whole is 1 in N. */
    u16 shiny_odds; /* *mod: 1 in N at this roll, 0 for the game's own */
    /* Version 9: an ability id for the new Pokemon, its hidden one or any
     * other; 0 leaves the one the game gives it.  For a wild Pokemon and a
     * script's gift, as `nature`. */
    u16 ability;    /* *mod */
} BwMonCreate;

/* mon.create's shiny_mode: the game's own modes of the personality roll
 * (POKE_TOOL_CreatePersonalRnd's last argument). */
enum {
    BW_SHINY_NEVER  = 0,    /* never shiny: a shiny lock */
    BW_SHINY_ALWAYS = 1,    /* always shiny */
    BW_SHINY_ROLL   = 2     /* the game's own 1 in 8192 */
};

/*
 * mon.receive: the player gets a Pokemon (a catch, a gift, a static
 * encounter, an egg, a trade), when it is stored.
 */
typedef struct BwMonReceive {
    BwEvent h;
    BwMonRef mon;
    u8  source;     /* BW_RECEIVE_* */
    u8  to_box;     /* it goes to a box because the party is full */
    u16 species;
    u8  level;
    u8  shiny;
    u16 zone;
} BwMonReceive;

/*
 * mon.nickname: the nickname screen opens for a Pokemon (after a catch or
 * from a person).
 */
typedef struct BwMonNickname {
    BwEvent h;
    BwMonRef mon;
    u8  force;      /* *mod: 1 opens the prompt even when the game would skip it */
} BwMonNickname;

/*
 * mon.cure (version 4): a Pokemon's status is about to be cured, by an
 * item, a move, an ability, a berry or a party heal. status is the game's
 * own number: 1 paralysis, 2 sleep, 3 freeze, 4 burn, 5 poison; in a
 * battle, 6 and up are the battle's own conditions (confusion and the
 * others).  A refusal keeps the status (on the party screen the item is not
 * used; in a battle the game's text may still say it was cured).
 */
typedef struct BwMonCure {
    BwEvent h;
    BwMonRef mon;
    u8  status;
    u8  source;     /* BW_CURE_* */
    u16 item;       /* the item, or 0 */
} BwMonCure;

/*
 * mon.pp (version 4): a move is about to get PP back, from an Ether or an
 * Elixir or in a battle. amount is the PP it gets, before the cap at its
 * max.  A refusal gives none.
 */
typedef struct BwMonPp {
    BwEvent h;
    BwMonRef mon;
    u8  slot;       /* the move slot, 0 to 3 */
    u8  source;     /* BW_PP_* */
    u16 move;       /* the move, or 0 when the port cannot read it */
    u16 amount;     /* *mod */
} BwMonPp;

/*
 * mon.form (version 4): a Pokemon is about to change form, outside a battle
 * or in one. A refusal keeps the form it has; `to` can be changed.
 */
typedef struct BwMonForm {
    BwEvent h;
    BwMonRef mon;
    u16 species;
    u8  from;
    u8  to;         /* *mod */
    u8  source;     /* BW_FORM_* */
} BwMonForm;

/*
 * mon.evolve: the game found that a Pokemon evolves (level, item, trade,
 * friendship), before the evolution scene; refused, it does not evolve.
 */
typedef struct BwMonEvolve {
    BwEvent h;
    BwMonRef mon;
    u16 from;       /* its species */
    u16 to;         /* *mod: the species it evolves into */
    u8  method;     /* BW_EVOLVE_* */
} BwMonEvolve;

/*
 * mon.exp: a party Pokemon is about to gain experience (once per member in
 * a battle, or at the day care); the amount can be changed.
 */
typedef struct BwMonExp {
    BwEvent h;
    BwMonRef mon;
    u32 amount;     /* *mod: the experience to add */
    u32 exp;        /* its experience before */
    u8  level;      /* its level before */
    /* Version 4. */
    u8  source;     /* BW_EXP_* */
    u8  wild;       /* a battle source: 1 the battle is a wild one */
} BwMonExp;

/*
 * mon.levelup: a Pokemon reached a new level.
 */
typedef struct BwMonLevelup {
    BwEvent h;
    BwMonRef mon;
    u8  from;       /* the level before */
    u8  to;         /* the level reached */
    /* Version 4. */
    u8  source;     /* BW_LEVELUP_* */
    u16 item;       /* BW_LEVELUP_ITEM: the item (a Rare Candy) */
} BwMonLevelup;

/*
 * move.learn: a Pokemon is about to learn a move (level-up, the day care, a
 * tutor); refused, it does not learn it.
 */
typedef struct BwMoveLearn {
    BwEvent h;
    BwMonRef mon;
    u16 move;
    u8  source;     /* BW_MOVE_SOURCE_* */
    u8  slot;       /* the move slot it goes into, or 0xFF for a free one */
    u16 replaced;   /* the move it replaces, or 0 */
} BwMoveLearn;

/*
 * mon.release: the player releases a Pokemon in the storage system;
 * refused, it stays.
 */
typedef struct BwMonRelease {
    BwEvent h;
    BwMonRef mon;
    u16 species;
} BwMonRelease;

/*
 * box.deposit: the player moves a party Pokemon into a box; refused, it
 * stays in the party.
 */
typedef struct BwBoxDeposit {
    BwEvent h;
    BwMonRef mon;   /* the Pokemon, where it is now */
    u8  box;        /* the box it moves into or out of */
    u8  slot;       /* the box slot */
} BwBoxDeposit;

/*
 * box.withdraw: the player moves a box Pokemon into the party; refused, it
 * stays in the box.
 */
typedef struct BwBoxWithdraw {
    BwEvent h;
    BwMonRef mon;
    u8  box;
    u8  slot;
} BwBoxWithdraw;

/*
 * party.swap: two party positions are swapped (the party screen, the
 * storage system); refused, the order stays.
 */
typedef struct BwPartySwap {
    BwEvent h;
    u8  slot_a, slot_b;  /* the two party positions */
} BwPartySwap;

/*
 * mon.helditem: a party Pokemon's held item changes on the party screen.
 */
typedef struct BwMonHelditem {
    BwEvent h;
    BwMonRef mon;
    u16 item;       /* the item given */
    u16 previous;   /* the item it held, or 0 */
} BwMonHelditem;

/*
 * egg.hatch: an egg hatches.
 */
typedef struct BwEggHatch {
    BwEvent h;
    BwMonRef mon;
    u16 species;
} BwEggHatch;

/*
 * trade.ingame: a trade with a person in the game is about to happen;
 * refused, there is no trade.
 */
typedef struct BwTradeIngame {
    BwEvent h;
    u16 trade_id;
    BwMonRef given;        /* the player's Pokemon */
    u16 received_species;  /* the species offered */
} BwTradeIngame;

/* battle */

/*
 * battle.start: a battle is set up and about to start; the format and a
 * level change for the opposing Pokemon can be set.
 */
typedef struct BwBattleStart {
    BwEvent h;
    u8  wild;
    u8  format;     /* *mod: BW_FORMAT_* */
    u16 trainer_id[2];  /* the opposing trainers, or 0 */
    s8  level_adjust;   /* *mod: added to every opposing Pokemon's level */
    u32 opponent_party; /* a handle to the opposing party */
} BwBattleStart;

/*
 * battle.action: a Pokemon of either side picks its action for the turn
 * (fight, item, switch, run); refused, the choice is not allowed.
 */
typedef struct BwBattleAction {
    BwEvent h;
    BwMonRef mon;   /* the Pokemon choosing */
    u8  side;       /* 0 the player's, 1 the opponent's */
    u8  action;     /* BW_ACTION_* */
    u16 move;       /* for fight: the move checked */
    u8  switch_to;  /* for switch: the party position */
} BwBattleAction;

/*
 * battle.switch: a Pokemon is sent into battle (by choice, after a faint,
 * or forced).
 */
typedef struct BwBattleSwitch {
    BwEvent h;
    BwMonRef out;   /* the Pokemon leaving, or empty after a faint */
    BwMonRef in;    /* the Pokemon sent out */
    u8  forced;     /* the switch follows a faint or a move that forces it */
} BwBattleSwitch;

/*
 * battle.escape: a Pokemon tries to run from a wild battle; refused, it
 * cannot escape.
 */
typedef struct BwBattleEscape {
    BwEvent h;
    BwMonRef mon;   /* the Pokemon trying to flee */
} BwBattleEscape;

/*
 * battle.move: a move is about to deal its damage.  A move that deals none
 * (Growl, Toxic) does not fire it.
 */
typedef struct BwBattleMove {
    BwEvent h;
    BwMonRef user;
    u16 move;
    BwMonRef target;  /* the first target */
    u16 turn;
} BwBattleMove;

/*
 * battle.damage: a move's damage on one target was worked out, before it is
 * dealt; the damage can be changed.
 */
typedef struct BwBattleDamage {
    BwEvent h;
    BwMonRef attacker;
    BwMonRef target;
    u16 move;
    u32 amount;      /* *mod: the damage */
    u16 target_hp;   /* the target's HP before the hit */
    u16 target_max_hp;
    u8  critical;
    u8  effectiveness;
} BwBattleDamage;

/*
 * battle.faint: a Pokemon fainted in a battle.
 */
typedef struct BwBattleFaint {
    BwEvent h;
    BwMonRef mon;       /* the Pokemon that fainted */
    u8  side;           /* 0 the player's, 1 the opponent's */
    BwMonRef cause;     /* the last attacker, or empty */
    u16 cause_move;     /* the last move, or 0 */
    u32 cause_damage;   /* the last damage, or 0 */
    u16 turn;
} BwBattleFaint;

/*
 * battle.item: the player picked an item from the battle bag; refused, the
 * item is not used.
 */
typedef struct BwBattleItem {
    BwEvent h;
    u16 item;       /* the item chosen from the bag */
    BwMonRef mon;   /* the Pokemon whose turn it is */
    u8  ball;       /* the item is a ball */
    u8  revive;     /* the item revives a fainted Pokemon */
} BwBattleItem;

/*
 * catch.attempt: the player throws a ball; the catch rate can be changed;
 * refused, the throw does nothing.
 */
typedef struct BwCatchAttempt {
    BwEvent h;
    BwMonRef target;
    u16 species;
    u8  level;
    u8  shiny;
    u16 ball;
    u8  rate;       /* *mod: the catch rate the roll uses */
    /* Version 4. */
    u8  static_;    /* 1 for a story or static encounter (encounter.static
                     * started the battle), 0 for a wild roll */
} BwCatchAttempt;

/*
 * catch.result: a thrown ball shook and the catch succeeded or failed.
 */
typedef struct BwCatchResult {
    BwEvent h;
    BwMonRef target;
    u16 species;
    u16 ball;
    u8  caught;     /* the catch succeeded */
    u8  shakes;     /* the shakes shown */
} BwCatchResult;

/*
 * battle.end: a battle ended (won, lost, ran, caught).
 */
typedef struct BwBattleEnd {
    BwEvent h;
    u8  outcome;    /* BW_OUTCOME_* */
    u8  wild;
    u16 trainer_id[2];
    u16 turns;
} BwBattleEnd;

/*
 * battle.exp (version 4): the battle is about to hand out experience to the
 * party after an opposing Pokemon fainted. It fires before mon.exp fires
 * for each member that gains.  A refusal gives nobody any experience (and
 * mon.exp does not fire); scale changes every member's share.
 *
 * Version 5 appends share: when a handler sets it, every party member
 * that would gain nothing (it did not fight and holds no Exp. Share) and
 * can battle gets that percentage of what it would have gained had it
 * fought, with its own level, Lucky Egg, trade bonus and effort values,
 * as the later games' Exp. Share does.  scale applies after it.
 */
typedef struct BwBattleExp {
    BwEvent h;
    u8  members;    /* bit i: party position i gains experience */
    u8  wild;       /* 1 in a wild battle */
    u16 scale;      /* *mod: a percentage of every share, 100 to leave them */
    u32 total;      /* the experience of every share together */
    u8  share;      /* *mod (version 5): the bench's percentage, 0 for none */
    u8  share_pad[3];
} BwBattleExp;

/* battle.ai's stages: the three choices a trainer's Pokemon makes in turn. */
enum {
    BW_AI_ITEM   = 0,   /* use one of the trainer's items */
    BW_AI_SWITCH = 1,   /* switch to a member of the bench */
    BW_AI_MOVE   = 2    /* the move and its target */
};

/*
 * battle.ai (version 5): a Pokemon the game controls (a trainer's, or a
 * wild one for the move stage) has made one of its choices for the turn.
 * It fires at each stage the game goes through, after the game's own
 * choice, and a handler may replace that choice:
 * - item: `item` is the item the trainer uses (0 none).  Writing another
 *   item uses that one; writing 0 uses none (the trainer's item the game
 *   picked is spent either way).
 * - switch: `switch_to` is the party position switched to, 6 for none
 *   (only with a trainer).  A position of a Pokemon that cannot battle or is
 *   already out is ignored.
 * - move: `move` is the move slot (0 to 3; 4 to run, for a wild one),
 *   `target_pos` the battle position aimed at; `scores` are the game's own
 *   points for each slot after its AI scripts (moves with no PP score 0).
 * The stages follow each other: a Pokemon that uses an item or switches
 * does not reach the move stage.
 */
typedef struct BwBattleAi {
    BwEvent  h;
    BwMonRef mon;        /* the Pokemon choosing */
    BwMonRef target;     /* move stage: the Pokemon the scripts aimed at */
    u8  stage;           /* BW_AI_* */
    u8  switch_to;       /* *mod: switch stage */
    u8  move;            /* *mod: move stage */
    u8  target_pos;      /* *mod: move stage */
    u16 item;            /* *mod: item stage */
    u16 pad;
    s32 scores[4];       /* *mod: move stage */
} BwBattleAi;

/*
 * battle.ai_replace (version 5): a trainer sends in Pokemon after a faint.
 * `order` lists the party positions that can battle, the game's own
 * preference first (the one that hits the foe hardest); the first ones are
 * sent.  A handler may reorder the list; positions not in it are ignored.
 */
typedef struct BwBattleAiReplace {
    BwEvent  h;
    BwMonRef foe;        /* the Pokemon the game measured against */
    u8  count;           /* entries of order */
    u8  order[6];        /* *mod */
    u8  pad;
} BwBattleAiReplace;

/*
 * battle.ability (version 5): an ability shows itself (the game's ability
 * banner): Intimidate on entry, Contrary turning a drop, and so on.
 */
typedef struct BwBattleAbility {
    BwEvent  h;
    BwMonRef mon;
    u16 ability;
    u8  side;
    u8  pad;
} BwBattleAbility;

/*
 * battle.stat (version 5): a stat stage changes, after the abilities that
 * turn or block it.  `stat` is the game's stat id (1 attack, 2 defense,
 * 3 special attack, 4 special defense, 5 speed, 6 accuracy, 7 evasion),
 * `delta` the stages it moves by.
 */
typedef struct BwBattleStat {
    BwEvent  h;
    BwMonRef mon;
    u8  stat;
    s8  delta;
    u8  side;
    u8  pad;
} BwBattleStat;

/*
 * battle.held_item (version 5): a held item takes effect (a berry eaten,
 * Leftovers, a Focus Sash...).  `item` is the item, also when it was used
 * up by its effect.
 */
typedef struct BwBattleHeldItem {
    BwEvent  h;
    BwMonRef mon;
    u16 item;
    u8  side;
    u8  pad;
} BwBattleHeldItem;

/*
 * battle.status (version 5): a condition is put on a Pokemon, or fails to
 * be.  `status` is the game's condition id (the major statuses 1 paralysis,
 * 2 sleep, 3 freeze, 4 burn, 5 poison, then confusion and the others of the
 * battle's own list), `applied` whether it took.
 */
typedef struct BwBattleStatus {
    BwEvent  h;
    BwMonRef mon;
    BwMonRef source;     /* the Pokemon that caused it, or empty */
    u16 status;
    u8  applied;
    u8  side;
} BwBattleStatus;

/* battle.turn (version 5): a turn starts. */
typedef struct BwBattleTurn {
    BwEvent  h;
    u16 turn;
    u8  weather;         /* the game's weather id, 0 none */
    u8  pad;
} BwBattleTurn;

/*
 * whiteout: the player lost a battle with no Pokemon left (the battle half)
 * and is taken back to heal (the field half).
 */
typedef struct BwWhiteout {
    BwEvent h;
    u8  in_battle;  /* 1 the battle half, 0 the field half */
    u32 money_lost;
} BwWhiteout;

/*
 * battle.trainer_mon (version 4): a trainer battle is about to start: once
 * for each Pokemon of the opposing trainer's party. It fires once per
 * member, in party order.  A refusal takes the member out of the party (the
 * last one always stays).  A changed field is written to the Pokemon with
 * the game's own setters: a new species or level works out the stats again,
 * a new move gets its full PP.  0 in a *mod field leaves the game's value.
 */
typedef struct BwBattleTrainerMon {
    BwEvent h;
    u16 trainer_id; /* the trainer the party belongs to */
    u8  index;      /* the position in the party, 0 first */
    u8  level;      /* *mod */
    u16 species;    /* *mod */
    u16 item;       /* *mod: the held item */
    u16 move1;      /* *mod */
    u16 move2;      /* *mod */
    u16 move3;      /* *mod */
    u16 move4;      /* *mod */
    u16 ability;    /* *mod */
    u8  form;       /* *mod: the form, written when species is written */
} BwBattleTrainerMon;

/* items, money and healing */

/*
 * item.add: an item is about to go into the bag; the count can be changed.
 * It also fires for an item that goes back: the game takes an item chosen in
 * battle out of the bag at once and puts it back before the turn uses it
 * (BW_ITEM_FROM_BATTLE), and a held item it cannot give returns
 * (BW_ITEM_FROM_RETURN).  Leave the count of those alone.
 */
typedef struct BwItemAdd {
    BwEvent h;
    u16 item;
    u16 count;      /* *mod: how many */
    u8  pocket;     /* the bag pocket */
    /* Version 4. */
    u8  source;     /* BW_ITEM_FROM_* */
} BwItemAdd;

/*
 * item.use: the party screen checks whether an item works on a Pokemon,
 * before it is used; refused, the item has no effect and stays in the bag.
 * Items used straight from the bag on the field (Escape Rope, Repel, the
 * bicycle, the Dowsing Machine) do not go through the party screen and do
 * not fire this event yet.
 */
typedef struct BwItemUse {
    BwEvent h;
    u16 item;
    BwMonRef target;  /* the Pokemon it is used on, or empty */
} BwItemUse;

/*
 * shop.buy: the player picked an item in a shop, before choosing how many;
 * the price of one can be changed; refused, the shop goes back to its list.
 */
typedef struct BwShopBuy {
    BwEvent h;
    u16 item;
    u32 price;      /* *mod: the price of one */
} BwShopBuy;

/*
 * money.change: the player's money is about to go up or down; the change
 * can be changed.
 */
typedef struct BwMoneyChange {
    BwEvent h;
    s32 delta;      /* *mod: the change, positive or negative */
    u32 before;     /* the money before */
    /* Version 4. */
    u8  source;     /* BW_MONEY_* */
} BwMoneyChange;

/*
 * heal: the whole party is about to be healed (a Pokemon Centre or another
 * script, the HP-restore power); refused, nobody is healed.
 */
typedef struct BwHeal {
    BwEvent h;
    u8  source;     /* BW_HEAL_* */
    u8  mask;       /* *mod: one bit per party position to heal */
    /* Version 4. */
    u16 script_id;  /* BW_HEAL_SCRIPT: the id of the script that heals (the
                     * Centre's nurse runs her own); 0 otherwise */
} BwHeal;

/*
 * mon.revive (version 4): a fainted Pokemon is about to come back, from a
 * revive item, Sacred Ash or a party heal. A refusal keeps it fainted; for
 * an item, the item is not used up.  The hp is what it comes back with, at
 * least 1, at most max_hp.
 */
typedef struct BwMonRevive {
    BwEvent h;
    BwMonRef mon;
    u16 hp;         /* *mod: the HP it comes back with */
    u16 max_hp;
    u16 item;       /* the item, or 0 */
    u16 move;       /* the move, or 0 */
    u8  source;     /* BW_REVIVE_* */
} BwMonRevive;

/*
 * heal.hp (version 4): a Pokemon that has HP is about to get more, from an
 * item, a move, an ability, a held item or a party heal. The amount is the
 * HP the game is about to add, before the cap at max_hp; a handler changes
 * it, or refuses the event and the Pokemon gets nothing.  A fainted Pokemon
 * coming back is mon.revive, not this event.  On the field the item is
 * still used up: a mod that wants the item kept refuses item.use instead.
 */
typedef struct BwHealHp {
    BwEvent h;
    BwMonRef mon;
    u16 hp;         /* the HP before the restore */
    u16 max_hp;
    u16 amount;     /* *mod: the HP to add */
    u8  source;     /* BW_HEAL_HP_* */
} BwHealHp;

/* progress */

/*
 * badge.get: the player gets a gym badge.
 */
typedef struct BwBadgeGet {
    BwEvent h;
    u8  badge;      /* the badge, 0 to 7 */
    u8  count;      /* badges held after it */
} BwBadgeGet;

/*
 * flag.set: a story flag is set or cleared.
 */
typedef struct BwFlagSet {
    BwEvent h;
    u16 flag;       /* the event flag */
    u8  value;      /* set or cleared */
} BwFlagSet;

/*
 * dex.register: a species is registered in the Pokedex as seen or caught.
 */
typedef struct BwDexRegister {
    BwEvent h;
    u16 species;
    u8  caught;     /* 1 caught, 0 seen */
} BwDexRegister;

/* ------------------------------------------------------------------ */
/* Version 6                                                           */
/* ------------------------------------------------------------------ */

/*
 * script.done (version 6): a field script a mod started with script_run
 * has ended.  `ticket` is the number script_run gave.
 */
typedef struct BwScriptDone {
    BwEvent h;
    u32 ticket;
    u16 script_id;
    u16 pad;
} BwScriptDone;

/*
 * move.forget (version 6): the game asks whether a move may be forgotten
 * (FILE_UTIL_IsHmMove; the forget-move screens, the release and deposit
 * checks).  `allowed` is writable: the game's answer is "not an HM".
 * `species` reads 0: the check is given the move only.
 */
typedef struct BwMoveForget {
    BwEvent h;
    u16 species;
    u16 move;
    u8  allowed;    /* *mod */
    u8  pad[3];
} BwMoveForget;

/*
 * mon.shiny (version 6): the game decides whether a Pokemon is shiny
 * (POKE_TOOL_IsShinyOtIdPersonality).  Shiny when value < threshold; the
 * game's threshold is 8.  The same Pokemon gives the same answer each
 * time, so a mod keeps it a function of the two numbers.
 */
typedef struct BwMonShiny {
    BwEvent h;
    u32 ot_id;
    u32 personality;
    u32 value;      /* the xor the game computes, 0 to 65535 */
    u32 threshold;  /* *mod */
} BwMonShiny;

/*
 * item.usable (version 6): the party screen asks whether a field item can
 * be used here (PLIST_DEMO_CanUseGracidea first).  `usable` is writable.
 */
typedef struct BwItemUsable {
    BwEvent h;
    u16 item;
    u8  slot;       /* the party slot, 0xFF when not known */
    u8  usable;     /* *mod */
} BwItemUsable;

/*
 * season.change (version 6): the game sets the season from the clock
 * (COMM_PLAYER_SUPPORT_SetSeason).  `season` is writable: 0 spring,
 * 1 summer, 2 autumn, 3 winter.
 */
typedef struct BwSeasonChange {
    BwEvent h;
    u8  clock_season;   /* the season the clock gives */
    u8  season;         /* *mod */
    u16 pad;
} BwSeasonChange;

/*
 * encounter.slot (version 6): the wild slot the game picks
 * (FIELD_ENCOUNT_Pick*Slot).  `slot` is writable; a slot past the table
 * is refused and the game's own pick stands.
 */
typedef struct BwEncounterSlot {
    BwEvent h;
    u8  method;     /* BW_ENCOUNTER_SLOT_* */
    u8  roll;       /* the game's roll, 0 to 99 */
    u8  slot;       /* *mod */
    u8  slot_count; /* the slots the table has for the method */
} BwEncounterSlot;

/*
 * battle.type_effect (version 6): one lookup of the type chart
 * (BTL_CALC_GetTypeAffinity), after type_chart_set.  `effect` is the
 * battle's affinity class (BW_TYPE_EFFECT_*), writable.
 */
typedef struct BwBattleTypeEffect {
    BwEvent h;
    u8  atk_type;
    u8  def_type;
    u8  effect;     /* *mod */
    u8  pad;
} BwBattleTypeEffect;

/*
 * starter.choices (version 6): the starter screen is set up (PSEL_Init).
 * The three species shown are writable; the species given is the
 * script's, which the mod changes too.
 */
typedef struct BwStarterChoices {
    BwEvent h;
    u16 species[3]; /* *mod */
    u16 pad;
} BwStarterChoices;

/*
 * egg.species (version 6): the Day Care builds an egg
 * (SODATEYA_BuildEgg).  `species` and `rules` are writable.
 */
typedef struct BwEggSpecies {
    BwEvent h;
    u16 mother;
    u16 father;
    u16 species;    /* *mod: what hatches */
    u16 pad;
    u32 rules;      /* *mod: BW_EGG_RULE_* bits the game applies */
} BwEggSpecies;

/* The longest answer text_input gives, in code units. */
#define BW_TEXT_INPUT_MAX 48

/*
 * text_input.done (version 6): the player closed the text entry a mod
 * opened with text_input.  `units` are the game's code units, with no end
 * code.
 */
typedef struct BwTextInputDone {
    BwEvent h;
    u32 ticket;
    u16 count;
    u8  cancelled;  /* 1 when the player left with nothing */
    u8  pad;
    u16 units[BW_TEXT_INPUT_MAX];
} BwTextInputDone;

/*
 * world (version 6): a message of the metaxy world session.  The bytes are
 * read with world_read inside the handler; `kind` is BW_WORLD_*.
 */
typedef struct BwWorld {
    BwEvent h;
    u32 kind;
    u32 size;       /* the bytes world_read gives */
    u32 ticket;     /* the call it answers, 0 for none */
    u32 player;     /* the player it is about, when there is one */
} BwWorld;

/*
 * ap (version 6): a message of the Archipelago link.  The bytes (one
 * Archipelago JSON message, or an error reason) are read with ap_read
 * inside the handler; `kind` is BW_AP_*.
 */
typedef struct BwAp {
    BwEvent h;
    u32 kind;
    u32 size;
    u32 ticket;
    u32 pad;
} BwAp;

/*
 * move.known (version 6): the game asks whether a party Pokemon knows a
 * move, once for each Pokemon it asks about, in party order (the field's
 * A check for Surf and Waterfall stops at the first that does; a script
 * asks one slot, or each slot until one does).  `known` is the game's own
 * answer and writable: 1 lets that Pokemon use the move from there (the
 * prompt, the cut-in and "X used Cut!" name it), 0 does not.  It never
 * fires for an egg, so "the first Pokemon" in a mod is the first that can
 * act.  Nothing is kept between asks: one rule gives one answer everywhere.
 */
typedef struct BwMoveKnown {
    BwEvent h;
    u8  slot;       /* the party slot, 0 to 5 */
    u8  site;       /* BW_MOVE_SITE_* */
    u16 species;
    u16 move;
    u8  known;      /* *mod */
    u8  pad;
} BwMoveKnown;

/*
 * web (version 7): the answer to a web request a mod made (services table,
 * web_request).  Every mod with a handler sees it; only the mod that made
 * the request reads its bytes (web_read, inside the handler), so another
 * mod never sees what a server answered it.  `status` is the server's HTTP
 * status, or BW_WEB_FAILED when no answer came (no connection, the
 * certificate, a timeout, too large).
 */
typedef struct BwWeb {
    BwEvent h;
    u32 ticket;     /* the request it answers (web_request's *ticket) */
    s32 status;     /* the HTTP status, or BW_WEB_FAILED */
    u32 size;       /* the bytes web_read gives: the body, or a short reason */
    u32 pad;
} BwWeb;

enum {
    BW_WEB_FAILED = -1              /* web: no answer came */
};

/*
 * setting.button (version 7): the player chose a `button` row of a mod's
 * settings (docs/mod-services.md, "Mod settings").  Every mod with a
 * handler sees it; `key` is the button's key, so a mod acts on its own.
 */
typedef struct BwSettingButton {
    BwEvent h;
    u8  key[64];    /* the button's key, NUL-terminated */
} BwSettingButton;

/*
 * confirm.done (version 7): the player answered a question a mod asked with
 * confirm_ask (docs/mod-services.md, "Messages").  Every code mod with a
 * handler sees it and knows its own by the ticket; a rule sees only its own
 * mod's answers and knows them by the tag it gave.
 */
typedef struct BwConfirmDone {
    BwEvent h;
    u32 ticket;     /* the question (confirm_ask's *ticket) */
    u32 tag;        /* the asker's own number for it (confirm_ask's tag) */
    u8  answer;     /* 1 yes, 0 no */
    u8  pad[3];
} BwConfirmDone;

/*
 * trade.link (version 7): the player said yes to a trade with another
 * player (the Union Room's trade, or any link trade), and the game is about
 * to tell the partner.  Refused, the trade does not happen: both players
 * see the game's own line for a Pokemon that cannot be traded and choose
 * again.  Each game asks its own mods about its own side.
 */
typedef struct BwTradeLink {
    BwEvent h;
    BwMonRef given;             /* the player's Pokemon, in the party or a box */
    u16 given_species;
    u16 received_species;       /* the partner's Pokemon */
    u8  received_level;
    u8  received_form;
    u8  partner;                /* the partner's player number in a
                                   multiplayer game (1 the host), 0 outside one */
    u8  pad;
    u32 received_personality;
    u32 received_trainer_id;    /* the partner Pokemon's original trainer */
} BwTradeLink;

/*
 * battle.link (version 7): the player chose or accepted a battle with
 * another player (the Union Room's battles), and the game checks the party
 * against the battle's rules.  Refused, the game answers as for a party
 * that does not meet them (its own line), and there is no battle.
 */
typedef struct BwBattleLink {
    BwEvent h;
    u8  kind;                   /* the Union Room's battle choice (the game's
                                   own number: single, double, triple, rotation,
                                   multi and their rules) */
    u8  partner;                /* as trade.link's */
    u8  pad[2];
} BwBattleLink;

/*
 * battle.gimmick (version 7): a Pokemon is about to use a battle gimmick
 * its trainer chose with its move (docs/battle-gimmicks.md).  `kind` is
 * 1 Mega Evolution, 2 Z-Move, 3 Dynamax, 4 Terastallization, past 4 a mod's
 * own.  `value` is what it gives: for Mega Evolution the form it takes.
 * Refused, the Pokemon uses its move as it is and the trainer keeps the
 * gimmick.  A changed `value` is the form taken.
 *
 * battle.gimmick_end (version 7): a gimmick that lasts ends (its turns are
 * over or the Pokemon leaves the field).  The same payload.
 */
typedef struct BwBattleGimmick {
    BwEvent  h;
    BwMonRef mon;
    u16 kind;
    u16 species;
    u16 value;
    u8  side;
    u8  pad;
} BwBattleGimmick;

/*
 * battle.code (version 7): a battle event reached a move, an ability or a
 * held item whose battle code is a mod's (docs/battle-code.md).  The mod's
 * handler table line names the id with `code` and the points it answers
 * (`300 = code entry turn_end`); the event goes to that mod only, the mod
 * whose line it is.  A field or side effect a mod added with
 * battle_field_add answers the same way, with `kind` BW_BC_FIELD or
 * BW_BC_SIDE.
 *
 * During the handler the battle_* services read and change the event's
 * values (BW_BVAR_*) and queue effects the game shows with its own text and
 * animation, in the order they are called.
 */
typedef struct BwBattleCode {
    BwEvent  h;
    BwMonRef mon;       /* the Pokemon the move, ability or item belongs to */
    u16 point;          /* the game's battle event: BW_BC_* */
    u16 id;             /* the move, ability or item (or the effect's id) */
    u8  kind;           /* BW_BC_MOVE, BW_BC_ABILITY, BW_BC_ITEM, BW_BC_FIELD, BW_BC_SIDE */
    u8  owner;          /* the Pokemon's battle id (0 to 23), as the values name Pokemon */
    u8  side;           /* the side of a side effect, else the Pokemon's */
    u8  pad;
} BwBattleCode;

/* battle.code's kinds: the game's own factor types. */
enum {
    BW_BC_MOVE    = 0,
    BW_BC_FIELD   = 1,
    BW_BC_SIDE    = 2,
    BW_BC_ABILITY = 4,
    BW_BC_ITEM    = 5,
    BW_BC_MON     = 6,  /* an effect on one Pokemon, `side` its battle id: gone when it leaves the field */
    BW_BC_WEATHER = 7,  /* a weather of weathers.txt, `id` its number, while it is up */
    BW_BC_TERRAIN_UP = 8        /* a terrain of terrains.txt, the same way */
};

/*
 * battle.code's points: the game's own battle event ids, so any of them can
 * be named by number in a table line (`0x5B`).  These have names because
 * the game's own handlers answer them.
 */
enum {
    BW_BC_PRIORITY        = 0x11,  /* a move's priority: ATTACKER, MOVE; PRIORITY */
    BW_BC_SPEED           = 0x13,  /* a Pokemon's speed: POKE; RATIO */
    BW_BC_ACCURACY        = 0x34,  /* ATTACKER, DEFENDER, MOVE; ACCURACY, RATIO */
    BW_BC_HIT_COUNT       = 0x35,  /* a multi-hit move: ATTACKER; HIT_COUNT */
    BW_BC_CRITICAL        = 0x36,  /* ATTACKER, DEFENDER; CRIT_RANK, BLOCK (no critical hit) */
    BW_BC_POWER           = 0x37,  /* ATTACKER, DEFENDER, MOVE, MOVE_TYPE; POWER */
    BW_BC_POWER_RATIO     = 0x38,  /* ATTACKER, DEFENDER, MOVE, MOVE_TYPE, CATEGORY; POWER_RATIO */
    BW_BC_ATTACK_STAT     = 0x39,  /* ATTACKER, DEFENDER; RESULT (ignore the stat stages) */
    BW_BC_DEFENSE_STAT    = 0x3A,  /* ATTACKER, DEFENDER; RESULT (ignore the stat stages) */
    BW_BC_AFFINITY        = 0x3E,  /* DEFENDER, DEFENDER_TYPE, MOVE_TYPE; IMMUNITY_OFF */
    BW_BC_SAME_TYPE       = 0x41,  /* POKE, SAME_TYPE; RATIO (the same-type bonus) */
    BW_BC_HIT             = 0x45,  /* a move hit: ATTACKER, DEFENDER, MOVE, MOVE_TYPE */
    BW_BC_FIXED_DAMAGE    = 0x46,  /* ATTACKER, DEFENDER, MOVE; FIXED_DAMAGE */
    BW_BC_DAMAGE_RATIO    = 0x47,  /* ATTACKER, DEFENDER, MOVE_TYPE, AFFINITY; RATIO */
    BW_BC_DAMAGED         = 0x4B,  /* the target's reaction to the damage: ATTACKER, DEFENDER, MOVE */
    BW_BC_DAMAGE_DEALT    = 0x4D,  /* ATTACKER, MOVE, MOVE_TYPE, DAMAGE */
    BW_BC_SWITCH_OUT      = 0x54,  /* POKE */
    BW_BC_ENTRY           = 0x55,  /* POKE */
    BW_BC_STAT_BLOCK      = 0x5B,  /* a stat change is about to happen: POKE, ATTACKER, STAT, STAGES; BLOCK */
    BW_BC_STAT_CHANGED    = 0x5D,  /* POKE, ATTACKER, STAT, STAGES */
    BW_BC_STATUS_BLOCK    = 0x65,  /* ATTACKER, DEFENDER, STATUS; BLOCK */
    BW_BC_STATUS_ADDED    = 0x69,  /* ATTACKER, DEFENDER, STATUS */
    BW_BC_FLINCH_CHANCE   = 0x6C,  /* ATTACKER; EFFECT_CHANCE */
    BW_BC_ITEM_USE        = 0x72,  /* a held item is used: POKE */
    BW_BC_ENDURE          = 0x74,  /* DEFENDER; ENDURE (1: keeps 1 HP) */
    BW_BC_TURN_END        = 0x76,  /* POKE (the Leftovers step) */
    BW_BC_TURN_END_LATE   = 0x77,  /* POKE (the Flame Orb and Speed Boost step) */
    BW_BC_TURN_FORMS      = 0x78,  /* the last step of a turn's end (forms) */
    BW_BC_MOVE_USED       = 0x81,  /* ATTACKER, MOVE, MOVE_TYPE */
    BW_BC_MOVE_DONE       = 0x88,  /* ATTACKER, MOVE */
    BW_BC_STATUS_MOVE     = 0xA0,  /* a move with no damage acts on its targets: ATTACKER, TARGET, DEFENDER_COUNT */
    BW_BC_STATUS_MOVE_ALL = 0xA1,  /* the same for a move with no target (a side or the field): ATTACKER */
    BW_BC_MOVE_TYPE       = 0xA2,  /* ATTACKER, MOVE; MOVE_TYPE */
    BW_BC_LEAVE           = 0xA3,  /* POKE: it leaves the field (a faint, a switch) */
    BW_BC_TERRAIN         = 0x100  /* eidos's own: a terrain started, ended or gave way: TERRAIN, TERRAIN_OLD */
};

/* The terrains (battle_terrain_get, BW_BVAR_TERRAIN). */
enum {
    BW_TERRAIN_NONE       = 0,
    BW_TERRAIN_MISTY      = 1,
    BW_TERRAIN_GRASSY     = 2,
    BW_TERRAIN_ELECTRIC   = 3,
    BW_TERRAIN_PSYCHIC    = 4
};

/* The values of a battle event (battle_var): the game's own keys. */
enum {
    BW_BVAR_POKE          = 0x02,
    BW_BVAR_ATTACKER      = 0x03,
    BW_BVAR_DEFENDER      = 0x04,
    BW_BVAR_DEFENDER_COUNT = 0x05,
    BW_BVAR_TARGET        = 0x06,  /* the first target */
    BW_BVAR_MOVE          = 0x12,
    BW_BVAR_DEFENDER_TYPE = 0x15,
    BW_BVAR_MOVE_TYPE     = 0x16,
    BW_BVAR_PRIORITY      = 0x18,
    BW_BVAR_CATEGORY      = 0x1A,  /* 0 status, 1 physical, 2 special */
    BW_BVAR_STATUS        = 0x1D,
    BW_BVAR_STATUS_TURNS  = 0x1E,
    BW_BVAR_STAT          = 0x1F,  /* 1 attack .. 7 evasion */
    BW_BVAR_STAGES        = 0x20,
    BW_BVAR_EFFECT_CHANCE = 0x26,
    BW_BVAR_HIT_COUNT     = 0x2A,
    BW_BVAR_ACCURACY      = 0x2B,
    BW_BVAR_CRIT_RANK     = 0x2C,
    BW_BVAR_NEW_ITEM      = 0x2D,
    BW_BVAR_POWER         = 0x30,
    BW_BVAR_POWER_RATIO   = 0x31,
    BW_BVAR_DAMAGE        = 0x32,
    BW_BVAR_RATIO         = 0x35,  /* 4096 is 1 */
    BW_BVAR_FIXED_DAMAGE  = 0x37,
    BW_BVAR_AFFINITY      = 0x38,
    BW_BVAR_WEATHER       = 0x39,
    BW_BVAR_ENDURE        = 0x3A,
    BW_BVAR_FAIL          = 0x40,  /* 1: the move fails */
    BW_BVAR_BLOCK         = 0x41,  /* 1: the change, status or critical hit is blocked */
    BW_BVAR_SAME_TYPE     = 0x44,
    BW_BVAR_CRITICAL      = 0x45,
    BW_BVAR_SUBSTITUTE    = 0x46,
    BW_BVAR_IMMUNITY_OFF  = 0x4B,  /* 1: the type's immunity does not apply */
    BW_BVAR_RESULT        = 0x51,  /* the yes/no answer of many events */
    BW_BVAR_TERRAIN       = 0x100, /* at BW_BC_TERRAIN: the terrain that is up now (BW_TERRAIN_*) */
    BW_BVAR_TERRAIN_OLD   = 0x101  /* and the one that was up before */
};

/* game_hash (version 7): the hashes the port gives of the game in force. */
enum {
    BW_GAME_HASH_RA = 1             /* RetroAchievements' hash of the cartridge */
};

/* popup (version 7): the small picture beside a pop-up's text. */
enum {
    BW_POPUP_NONE    = 0,
    BW_POPUP_TROPHY  = 1,           /* an achievement, a goal reached */
    BW_POPUP_INFO    = 2,
    BW_POPUP_WARNING = 3            /* something did not work (offline, a refusal) */
};

/* ------------------------------------------------------------------ */
/* The script commands                                                 */
/* ------------------------------------------------------------------ */

/*
 * The two script VMs a mod can hook (docs/mod-events.md, section 5).  The
 * field script VM dispatches every command through one table, and the battle
 * effect VM through another; the port hooks both, so a mod can observe or
 * replace a command by its opcode without one declared row per command.
 */
enum {
    BW_SCRIPT_VM_FIELD  = 0,   /* the field script VM */
    BW_SCRIPT_VM_BATTLE = 1    /* the battle effect VM */
};

/* What a script handler answers. */
enum {
    BW_SCRIPT_CONTINUE = 0,   /* the game's own handler runs too */
    BW_SCRIPT_REPLACE  = 1    /* the game's own handler does not run */
};

/* How many operand bytes a command may carry in the view.
 *
 * The port's own width table (sdk/mod_script.c) gives the width of every
 * command of both script VMs, in bytes, and the widest of them is this
 * many: the battle effect VM's opcode 8 carries 60 bytes of operands and
 * the field VM's widest (its opcode 323) carries 22.  The view is sized
 * from that table, so no command's operand falls outside it.
 */
#define BW_SCRIPT_ARGS_MAX 60

/*
 * One command, as the port's hook sees it.
 *
 *   opcode    the command's opcode;
 *   nargs     how many operand bytes the command carries;
 *   args      the operands, as the bytes they are in the game's script.
 *             A handler writes them to change the command the game runs,
 *             and the game's own handler reads what the handlers left;
 *   pc        the program counter before the command;
 *   next_pc   the program counter after it; the hook writes it.
 *
 * The operands are bytes: the game's script holds them as bytes and the
 * game's own handler reads them off the VM's cursor a u16 or a u32 at a
 * time (eighteen of the field VM's commands carry an odd number of bytes,
 * so some commands read a
 * byte or two straight off the cursor).  The view holds them as they
 * are, so a handler reads and writes the bytes and the port writes them
 * back into the script exactly, with nothing rounded to a word.
 *
 * The view holds every byte of every command: the width table above gives
 * the width of every command of both VMs, and the widest of them is
 * BW_SCRIPT_ARGS_MAX bytes, so a handler reaches the last operand of the
 * widest command as well as the first of the narrowest.
 *
 * The program counter is a number, not a pointer: it is the hook's own
 * count of where the command sits in the script, so the view carries no
 * host pointer and reads the same at every pointer width.
 *
 * The view is valid only for the call.
 */
typedef struct BwScriptCommand {
    u16 opcode;
    u16 nargs;
    u8  args[BW_SCRIPT_ARGS_MAX];
    u32 pc;
    u32 next_pc;
} BwScriptCommand;

/*
 * The operands, read and written a word at a time.
 *
 * The index is a byte index into the operand area: the operand at 0 is the
 * first byte the command carries, and the words are little-endian, as the
 * bytes in the game's script are.  A word that reaches past the command's
 * own operands is cut short: the bytes past them read as zero and are
 * not written, so a handler cannot reach into the next command.
 *
 * These are conveniences: a handler may read and write the bytes of
 * cmd->args itself.  They are not part of the frozen surface (the hash
 * covers the structs, the enums and the tables), and they change nothing
 * a mod compiled against another version relies on.
 */
static inline u32 bw_script_arg_u16(const BwScriptCommand *cmd, u32 index)
{
    u32 limit = cmd->nargs;
    u32 v = 0;
    u32 i;

    if (limit > (u32)BW_SCRIPT_ARGS_MAX) {
        limit = (u32)BW_SCRIPT_ARGS_MAX;
    }
    for (i = 0; i < 2u; i++) {
        if (index + i >= limit) {
            break;
        }
        v |= (u32)cmd->args[index + i] << (8u * i);
    }
    return v;
}

static inline u32 bw_script_arg_u32(const BwScriptCommand *cmd, u32 index)
{
    u32 limit = cmd->nargs;
    u32 v = 0;
    u32 i;

    if (limit > (u32)BW_SCRIPT_ARGS_MAX) {
        limit = (u32)BW_SCRIPT_ARGS_MAX;
    }
    for (i = 0; i < 4u; i++) {
        if (index + i >= limit) {
            break;
        }
        v |= (u32)cmd->args[index + i] << (8u * i);
    }
    return v;
}

static inline void bw_script_set_arg_u16(BwScriptCommand *cmd, u32 index,
                                          u32 value)
{
    u32 limit = cmd->nargs;
    u32 i;

    if (limit > (u32)BW_SCRIPT_ARGS_MAX) {
        limit = (u32)BW_SCRIPT_ARGS_MAX;
    }
    for (i = 0; i < 2u; i++) {
        if (index + i >= limit) {
            break;
        }
        cmd->args[index + i] = (u8)((value >> (8u * i)) & 0xFFu);
    }
}

static inline void bw_script_set_arg_u32(BwScriptCommand *cmd, u32 index,
                                          u32 value)
{
    u32 limit = cmd->nargs;
    u32 i;

    if (limit > (u32)BW_SCRIPT_ARGS_MAX) {
        limit = (u32)BW_SCRIPT_ARGS_MAX;
    }
    for (i = 0; i < 4u; i++) {
        if (index + i >= limit) {
            break;
        }
        cmd->args[index + i] = (u8)((value >> (8u * i)) & 0xFFu);
    }
}

/*
 * A mod's handler for one command of one VM.  `mod_state` is the mod's own
 * pointer, the value its start-up entry returned, and `cmd` points at the
 * command, valid only for the call.
 */
typedef int (*BwScriptHandler)(void *mod_state, BwScriptCommand *cmd);

/*
 * A mod's own field script commands (version 7, docs/mod-events.md,
 * "A mod's own commands").  The game's field VM has 609 commands; a script
 * a mod ships calls the mod's own through two more, which the game's table
 * does not have:
 *
 *   BW_SCRIPT_CMD_OPCODE (1000):  u16 1000 | u16 L | u32 key | u16 arg[argc]
 *                                 L = 4 + 2 * argc, argc at most
 *                                 BW_SCRIPT_CMD_ARGS_MAX
 *   BW_SCRIPT_HAS_OPCODE (1001):  u16 1001 | u32 key | u16 var
 *
 * The key is the FNV-1a hash (seed 2166136261, multiplier 16777619) of
 * "<namespace>:<name>": the mod's state namespace and the command's name,
 * so two mods' commands never meet.  An argument under 0x4000 is a number,
 * any other a variable, as the game reads its own commands' arguments.  A
 * command no loaded mod binds is stepped over.  1001 writes 1 to `var`
 * when a loaded mod binds the key, else 0.
 */
#define BW_SCRIPT_CMD_OPCODE   1000u
#define BW_SCRIPT_HAS_OPCODE   1001u
#define BW_SCRIPT_CMD_ARGS_MAX 32

/* What a mod's command handler answers. */
enum {
    BW_SCRIPT_CMD_DONE  = 0,   /* done: the next command runs in this frame */
    BW_SCRIPT_CMD_YIELD = 1,   /* done, and the frame ends here */
    BW_SCRIPT_CMD_WAIT  = 2    /* not done: the command runs again next frame */
};

/* One call of a mod's command, valid only for the call. */
typedef struct BwScriptCmd {
    u32 key;                              /* the command's key */
    u32 vm;                               /* the running script machine: the same on every call of a waiting command */
    u16 argc;                             /* how many arguments the call carries */
    u16 call;                             /* 0 at the first call, then the frames waited */
    u16 args[BW_SCRIPT_CMD_ARGS_MAX];     /* the arguments as written */
    u16 values[BW_SCRIPT_CMD_ARGS_MAX];   /* the same, variables read */
} BwScriptCmd;

typedef int (*BwScriptCmdHandler)(void *mod_state, BwScriptCmd *cmd);

/* ------------------------------------------------------------------ */
/* The host table and the entry points                                 */
/* ------------------------------------------------------------------ */

/*
 * The table the port fills and hands to a mod at start-up.  It is the only
 * way into the port, so a mod links against nothing but the host's exported
 * table (docs/mod-abi.md, section 1).
 */
typedef struct BwModHost {
    u32  api;                                   /* the port's interface version */
    int  (*on)(u32 kind, BwEventHandler fn);    /* bind a handler to an event */
    int  (*script)(u32 vm, u16 opcode, BwScriptHandler fn);  /* to a command */
    const struct BwModState    *state;          /* sdk/mod_state.h */
    const struct BwModServices *services;       /* sdk/mod_state.h */
} BwModHost;

/*
 * A mod library exports these two (docs/mod-abi.md, section 1).
 *
 * eidos_mod_start runs once when the port loads the mod, after the save is
 * chosen and before the game runs.  It receives the host table and stores its
 * own state pointer; that pointer is the `mod_state` every handler receives.
 * It returns 0, or a non-zero value to tell the port to unload the mod.
 *
 * eidos_mod_stop runs when the port unloads the mod or exits.
 */
#if defined(_WIN32) && defined(BW_MOD_LIBRARY)
/* a mod's own build (BW_MOD_LIBRARY): the two entry points are its exports,
 * and cl.exe wants the declaration to say so as the definition does */
#define BW_MOD_ENTRY __declspec(dllexport)
#else
#define BW_MOD_ENTRY
#endif
BW_MOD_ENTRY int  eidos_mod_start(const BwModHost *host, void **mod_state);
BW_MOD_ENTRY void eidos_mod_stop(void *mod_state);

#ifdef __cplusplus
}
#endif
#endif /* BW_PORT_MOD_API_H */
