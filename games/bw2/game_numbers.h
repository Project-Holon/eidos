/*
 * games/bw2/game_numbers.h -- sdk/game_numbers.h's numbers for Black 2 and
 * White 2, which are the same in both.
 *
 * 12 more items, and 35 more form records.  The archives of pictures begin
 * their forms later, and the icon archive has one more member at its front.
 */
#ifndef EIDOS_BW2_GAME_NUMBERS_H
#define EIDOS_BW2_GAME_NUMBERS_H

/* The two figures of the player. */
#define GAME_HERO_M "Nate"
#define GAME_HERO_F "Rosa"

#define GAME_ITEM_LAST     638u
#define GAME_MOVE_LAST     559u
#define GAME_SPECIES_LAST  649u

/* The script machines (sdk/mod_script.c): the commands of the field's and of
 * the battle effects', their operands' widths, and the two numbers of a mod's
 * own commands.  This game has commands of
 * its own at 1000 and up, in a second table */
#define GAME_FIELD_COMMANDS   755u
#define GAME_EFFECT_COMMANDS  78u
#define GAME_SCRIPT_WIDTHS    EIDOS_SCRIPT_WIDTHS_H     /* games/bw2/script_widths.h (build.cmake) */
#define GAME_SCRIPT_CMD       2000u
#define GAME_SCRIPT_HAS       2001u
#define GAME_SCRIPT_TWO_TABLES 1

/* The saved variables of the scripts, from 0x4000 on (EventWork.work). */
#define GAME_EVENT_WORKS   0x1AFu

/* a/0/0/4 has 15065 members: sets 0 to 750, then palettes up to where set
 * 753 would begin. */
#define GAME_FIRST_SLOT    754u

#define GAME_SPRITE_SETS   751u
#define GAME_EGG_SET       683u
#define GAME_FORM_SET      685u
#define GAME_FORM_PALETTES 0x3AB9u
#define GAME_ICON_FIRST    8u
#define GAME_EGG_ROW       685u
#define GAME_FORM_ROW      687u
#define GAME_ICON_ROWS     756u

/* Species 652 to 684 are the actors of Pokestar Studios, 650 and 651 the Egg
 * and the Bad Egg, which have no set: an actor's is two below its number. */
#define GAME_FIRST_ACTOR   652u

#define GAME_STATS_BYTES   0x4Cu
#define GAME_REGIONAL      709u

#define GAME_DEX_ARCHIVE   "a/0/9/7"
#define GAME_FIELD_EFFECTS "a/0/7/4"
#define GAME_DEX_RECORDS   733u
/* Its block in the save (arm9 zukan_save.c): the bytes of a row of form bits
 * and of the whole block, whose second bit is the habitat list's; a new block
 * says that the player has the Pokedex */
#define GAME_DEX_FORM_BYTES 11
#define GAME_DEX_SAVE_BYTES 0x4DC
#define GAME_DEX_HABITATS  1

#define GAME_MACHINE_TABLE "sMachineMoves"

/* The sound archive: its name, the sound effects' sequences, the sequence
 * count (a mod's are appended from there), the bytes of the game's sound heap
 * (GFL_USE_InitSound). */
#define GAME_SOUND_ARCHIVE "swan_sound_data.sdat"
#define GAME_SE_FIRST      0x546u
#define GAME_SE_END        0x96Fu
#define GAME_SEQ_COUNT     0x970u
#define GAME_SOUND_HEAP    0x9D000u

/* Cries (arm9 pm_voice.c): the last wave archive that is one of the game's,
 * and an empty slot after them. */
#define GAME_CRY_ARCHIVES  690u
#define GAME_CRY_EMPTY     691u
/* the forms with a cry of their own: { species, form, wave archive } */
#define GAME_CRY_FORMS     bw_dsref__VoiceFormCryTable
#define GAME_CRY_FORM_ROWS 6u
#define GAME_CRY_ACTOR_LAST 684u        /* the last actor with a cry of its own number */

/* The shops' lists (the mart lists, the BP lists) */
#define GAME_SHOP_MARTS    32
#define GAME_SHOP_BP       2

/* The arguments a battle message can hold (hand_common_types.h, BtlStrParam) */
#define GAME_MESSAGE_ARGS  9

/* Archives whose number is not the same in every game */
#define GAME_ARC_MMDL_TABLE      "a/0/4/7"
#define GAME_ARC_MMDL_PICTURES   "a/0/4/8"
#define GAME_ARC_MMDL_KINDS      "a/0/5/7"
#define GAME_ARC_BATTLE_POCKETS  "a/2/2/8"
#define GAME_ARC_FOLLOWERS       "a/2/0/8"     /* the Pokemon with a walking picture (sdk/follow_table.c) */
#define GAME_ARC_BATTLE_SPRITES  "a/0/0/4"     /* 20 files a species */
#define GAME_ARC_PERSONAL        "a/0/1/6"
#define GAME_ARC_BODY_FORMS      "a/0/9/7"     /* file 2: a species' body form, a byte each (ov285/zukan_search_engine.c) */
#define GAME_ARC_TRAINERS        "a/0/9/1"
#define GAME_ARC_FOOTPRINTS      "a/1/6/5"     /* file n + 5 */

/* The player's figures (gFieldPlayerFormTable, ov036): Nate's nine codes from
 * 0xE7 on, Rosa's from 0xF0, and the one of each of the table's ten columns:
 * on foot, the bicycle, the water and under it, six poses */
#define GAME_AVATAR_FORMS        9
#define GAME_AVATAR_CODES \
    { { 0xE7, 0xE8, 0xE9, 0xEA, 0xEB, 0xEC, 0xED, 0xEE, 0xEF }, { 0xF0, 0xF1, 0xF2, 0xF3, 0xF4, 0xF5, 0xF6, 0xF7, 0xF8 } }
#define GAME_AVATAR_CODE_LAST    0xF8u
#define GAME_AVATAR_FORM_OF_SLOT { 0, 1, 2, 2, 3, 4, 5, 7, 8, 6 }

/* The object codes of the field's figures (FLDMMDL_ObjCodeToTableIndex): from
 * 0, from 0x1000 and from 0x2000 up to these, their rows one after another */
#define GAME_OBJCODE_END_0       0x179u
#define GAME_OBJCODE_END_1000    0x126Cu
#define GAME_OBJCODE_END_2000    0x200Bu

/* The overlays that show friends' figures: the Wi-Fi Club and its 2D map */
#define GAME_OV_WIFI_CLUB        173u
#define GAME_OV_WIFI_CLUB_MAP    204u
/* The name page and the World Tournament's table: they draw the player's
 * walking figure as an OBJ. */
#define GAME_OV_NAME_PAGE        280u
#define GAME_OV_TOURNAMENT_TABLE 320u

/* The overlay of the link trade, as its functions' names begin */
#define GAME_OV_LINK_TRADE       ov194

/* The two heroes, as the interface names them */
#define GAME_HERO_NAMES          { "Nate", "Rosa" }

/* The banks of a/0/0/2 the port reads or adds lines to */
#define GAME_TEXT_MOVE_USED      16u
#define GAME_TEXT_BATTLE_SETS    18u
#define GAME_TEXT_BATTLE_LINES   19u
#define GAME_TEXT_ITEMS          64u
#define GAME_TEXT_SPECIES        90u
#define GAME_TEXT_ITEM_ARTICLES  481u
#define GAME_TEXT_ITEM_PLURALS   482u
#define GAME_TEXT_MOVES          403u
#define GAME_TEXT_MOVES_CAPS     488u
#define GAME_TEXT_ABILITIES      374u
#define GAME_TEXT_TRAINERS       382u
#define GAME_TEXT_TYPES          398u
#define GAME_TEXT_DEX_SEARCH     479u
#define GAME_TEXT_DEX_HEIGHTS    451u
#define GAME_TEXT_DEX_WEIGHTS    471u

/* The heaps a game runs in (arm9 gamesystem.c, GAMESYSTEM_ProcInit) and its battle's (btl_main.c). */
#define GAME_HEAP_SYSTEM   0xC000
#define GAME_HEAP_FIELD    0x10000
#define GAME_HEAP_BATTLE   0xAC000

#endif
