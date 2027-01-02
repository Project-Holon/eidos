/*
 * sdk/game_numbers.h -- how many species, items and moves the game has, and
 * where its archives keep their pictures and tables.
 *
 * The numbers here are Black's and White's.  Another game names a header
 * with its own in EIDOS_GAME_NUMBERS_H (games/).
 */
#ifndef BW_PORT_GAME_NUMBERS_H
#define BW_PORT_GAME_NUMBERS_H

#ifdef EIDOS_GAME_NUMBERS_H
#include EIDOS_GAME_NUMBERS_H
#else

/* The two figures of the player. */
#define GAME_HERO_M "Hilbert"
#define GAME_HERO_F "Hilda"

#define GAME_ITEM_LAST     626u
#define GAME_MOVE_LAST     559u
#define GAME_SPECIES_LAST  649u

/* The script machines (sdk/mod_script.c): the commands of the field's and of
 * the battle effects', their operands' widths, and the two numbers of a mod's
 * own commands (sdk/mod_api.h, BW_SCRIPT_CMD_OPCODE) */
#define GAME_FIELD_COMMANDS   609u
#define GAME_EFFECT_COMMANDS  78u
#define GAME_SCRIPT_WIDTHS    "script_widths.h"
#define GAME_SCRIPT_CMD       1000u
#define GAME_SCRIPT_HAS       1001u
#define GAME_SCRIPT_TWO_TABLES 0

/* The saved variables of the scripts, from 0x4000 on (EventWork.work). */
#define GAME_EVENT_WORKS   0x13Eu

/* The first number a mod's species or form can have: past the game's stats
 * records, sprites and icons alike.  From here on a slot's sprites are at
 * slot * 20 of a/0/0/4, its icons at slot * 2 + GAME_ICON_FIRST of a/0/0/7
 * and its icon palette in row `slot`. */
#define GAME_FIRST_SLOT    715u

/* The pictures (arm9 pokegra.c, poke_tool_ext.c): sets of 20 sprite members,
 * the Egg's and the first form's set, the first member of the palettes of
 * forms that only change colour, the first icon, and the icon palette
 * table's rows (_IconPaletteTable) of the Egg and of the first form. */
#define GAME_SPRITE_SETS   712u
#define GAME_EGG_SET       650u
#define GAME_FORM_SET      652u
#define GAME_FORM_PALETTES 0x37ADu
#define GAME_ICON_FIRST    7u
#define GAME_EGG_ROW       650u
#define GAME_FORM_ROW      652u
#define GAME_ICON_ROWS     712u

/* a/0/1/6: the bytes of a stats record, the member of the regional Pokedex */
#define GAME_STATS_BYTES   0x3Cu
#define GAME_REGIONAL      668u

/* The Pokedex's archive and its records (sdk/dex_data.c) */
#define GAME_DEX_ARCHIVE   "a/0/9/8"
#define GAME_FIELD_EFFECTS "a/0/7/5"
#define GAME_DEX_RECORDS   727u
/* Its block in the save (arm9 zukan_save.c): the bytes of a row of form bits
 * and of the whole block */
#define GAME_DEX_FORM_BYTES 9
#define GAME_DEX_SAVE_BYTES 0x4D4

/* The name of the table of the moves TMs teach (arm9 file_util.c) */
#define GAME_MACHINE_TABLE "g_0209EAA0"

/* The sound archive: its name, the sound effects' sequences, the sequence
 * count (a mod's are appended from there), the bytes of the game's sound heap
 * (GFL_USE_InitSound). */
#define GAME_SOUND_ARCHIVE "wb_sound_data.sdat"
#define GAME_SE_FIRST      0x546u
#define GAME_SE_END        0x81Bu
#define GAME_SEQ_COUNT     0x81Cu
#define GAME_SOUND_HEAP    0x95AD0u

/* Cries (arm9 pm_voice.c): the last wave archive that is one of the game's,
 * and an empty slot after them. */
#define GAME_CRY_ARCHIVES  650u
#define GAME_CRY_EMPTY     651u

/* The shops' lists (the mart lists, the BP lists) */
#define GAME_SHOP_MARTS    26
#define GAME_SHOP_BP       3

/* The arguments a battle message can hold (hand_common_types.h, BtlStrParam) */
#define GAME_MESSAGE_ARGS  8

/* Archives whose number is not the same in every game */
#define GAME_ARC_MMDL_TABLE      "a/0/4/8"
#define GAME_ARC_MMDL_PICTURES   "a/0/4/9"
#define GAME_ARC_MMDL_KINDS      "a/0/5/8"
#define GAME_ARC_BATTLE_POCKETS  "a/2/3/2"
#define GAME_ARC_FOLLOWERS       "a/2/1/1"     /* the Pokemon with a walking picture (sdk/follow_table.c) */
#define GAME_ARC_BATTLE_SPRITES  "a/0/0/4"     /* 20 files a species */
#define GAME_ARC_PERSONAL        "a/0/1/6"
#define GAME_ARC_BODY_FORMS      "a/0/9/8"     /* file 2: a species' body form, a byte each (ov212/zukan_search_engine.c) */
#define GAME_ARC_TRAINERS        "a/0/9/2"
#define GAME_ARC_FOOTPRINTS      "a/1/6/7"     /* file n + 5 */

/* The player's figures another player is shown with, each in a look of its
 * own (engine/avatar/avatar_field.c): how many forms, their object codes by
 * body, the last of them, and the form of each column of the game's table of
 * the player's figures (0 on foot, 1 the bicycle, 2 the water, ...) */
#define GAME_AVATAR_FORMS        1
#define GAME_AVATAR_CODES        { { 1 }, { 4 } }
#define GAME_AVATAR_CODE_LAST    4u
#define GAME_AVATAR_FORM_OF_SLOT { 0 }

/* The overlay of the link trade, as its functions' names begin */
#define GAME_OV_LINK_TRADE       ov119

/* The two heroes, as the interface names them (engine/ui/ui_lang.tsv has the other languages) */
#define GAME_HERO_NAMES          { "Hilbert", "Hilda" }

/* The object codes of the field's figures (FLDMMDL_ObjCodeToTableIndex): from
 * 0, from 0x1000 and from 0x2000 up to these, their rows one after another */
#define GAME_OBJCODE_END_0       0xDFu
#define GAME_OBJCODE_END_1000    0x1236u
#define GAME_OBJCODE_END_2000    0x200Au

/* The overlays that show friends' figures: the Wi-Fi Club and its 2D map */
#define GAME_OV_WIFI_CLUB        99u
#define GAME_OV_WIFI_CLUB_MAP    128u

/* The banks of a/0/0/2 the port reads or adds lines to */
#define GAME_TEXT_MOVE_USED      13u
#define GAME_TEXT_BATTLE_SETS    14u
#define GAME_TEXT_BATTLE_LINES   15u
#define GAME_TEXT_ITEMS          54u
#define GAME_TEXT_SPECIES        70u
#define GAME_TEXT_ITEM_ARTICLES  279u
#define GAME_TEXT_ITEM_PLURALS   280u
#define GAME_TEXT_MOVES          203u
#define GAME_TEXT_MOVES_CAPS     286u
#define GAME_TEXT_ABILITIES      182u
#define GAME_TEXT_TRAINERS       190u
#define GAME_TEXT_TYPES          199u
#define GAME_TEXT_DEX_SEARCH     277u
#define GAME_TEXT_DEX_HEIGHTS    245u
#define GAME_TEXT_DEX_WEIGHTS    268u

#endif

/* The heaps a game runs in (arm9 gamesystem.c, GAMESYSTEM_ProcInit) and its battle's (btl_main.c). */
#define GAME_HEAP_SYSTEM   0xA000
#define GAME_HEAP_FIELD    0x10000
#define GAME_HEAP_BATTLE   0xAB000

#endif
