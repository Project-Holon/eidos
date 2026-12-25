/*
 * engine/access/offsets.h -- the game's records the speech reads in more than
 * one place, or in the middle of a longer read: each number has a name.
 *
 * tools/game_offsets.tsv says which member of which of aletheia's structs each
 * is, and tools/check_game_layout.py compares them with the game's own source.
 * An offset one file alone needs, all in one place, stays at the top of that
 * file, in the same table.
 */
#ifndef EIDOS_ACCESS_OFFSETS_H
#define EIDOS_ACCESS_OFFSETS_H

/* ---- The game's single menus and lists (arm9) ---------------------- */

/* TaskMenuWork */
#define TASK_CURSOR      0x00u
#define TASK_WINS        0x18u    /* BmpWin*, one an entry */
#define TASK_ITEMS       0x1Cu    /* TaskMenuItem, a Strbuf* first */
#define TASK_COUNT       0x24u    /* u8 */
/* BmpMenu */
#define MENU_COLUMNS     0x09u    /* u8 */
#define MENU_ROWS        0x0Au    /* u8 */
#define MENU_SELECTED    0x2Du    /* u8 */
/* BmpMenuList */
#define LIST_ITEMS       0x00u    /* a Strbuf* and a value each */
#define LIST_COUNT       0x10u    /* u16 */
/* Cursor */
#define CM_CUR           0x0Du    /* u8 */
/* FrameList */
#define FL_TOTAL         0x4Cu    /* u16 */
#define FL_CURSOR        0x5Cu    /* s16 */
#define FL_SCROLL        0x62u    /* s16 */
/* PmsWordSys */
#define PWS_BANKS        0x04u    /* MsgBank*[13] */
/* Strbuf */
#define STR_LENGTH       0x02u    /* u16 */
#define STR_MAGIC        0x04u    /* STRBUF_LIVE, until it is freed */
#define STR_CHARS        0x08u    /* u16 */
/* YesNoMenu */
#define YN_STATE         0x98u    /* 2: waits for a choice */
#define YN_CURSOR        0xC0u    /* 0 YES */

/* ---- The walk ------------------------------------------------------ */

/* FieldMap */
#define FIELD_SUBSCREEN  0x24u    /* FieldSubscreen* */
#define FIELD_MAPEFF     0xA0u    /* FieldSkillMapEff*, whose first word is the FieldFlash* of a dark cave */
#define FLASH_STATE      0x1Cu    /* u16, 1: a small circle of light; 2, 3: Flash was used */
/* FieldSubscreen */
#define SUB_MODE         0x00u    /* 1 no C-Gear yet, 4 its Tag Log, 6 the Dowsing Machine, 9 its power question */
#define SUB_WORK         0x20u    /* the mode's own work */
/* DowsingWork */
#define DOWSING_GRID     0x60u    /* u8*, 32 by 24: the side each place around the player is on */
#define DOWSING_LEVEL    0x68u
#define DOWSING_X        0x88u    /* the player's tile at that reading; the height and z after it */
#define DOWSING_SEARCHED 0x94u
/* FieldBgWin */
#define SIGN_SEQ         0x18u    /* a sign's window: 0 on its first run */
#define RAIL_LINE_SIZE   0x48u
/* RailLine */
#define RAIL_LINE_KEY    0x08u
#define RAIL_LINE_LENGTH 0x14u    /* grid cells */
/* FldTradeEvent */
#define TRADE_GIVE       0x48u    /* PokemonParam* */
#define TRADE_GET        0x4Cu    /* PokemonParam* */
/* NameInArgs */
#define NAMEIN_MOST      0x18u    /* letters */

/* ---- A battle (ov093 to ov095, ov197, ov198) ----------------------- */

/* BtlvCore */
#define CORE_CLIENT      0x04u    /* BtlClient* */
#define CORE_YES         0x2Cu    /* the running task's work, BtlvYesNoWork: Strbuf* */
#define CORE_NO          0x30u
#define CORE_POKE        0xBCu    /* BtlPokeParam*: who chooses */
#define CORE_SCU         0x17Cu   /* BtlvScu* */
/* BtlClient */
#define CLIENT_PREV_SLOT 0x11Eu   /* s8 */
/* BtlvScu */
#define SCU_WORDS        0x38u    /* Strbuf* */
#define SCU_PLATES       0x90u    /* two */
#define SCU_LEVEL_POKE   0x16Cu   /* while the level window is up: whose */
#define SCU_LEVEL_STATS  0x172u   /* and its six numbers, u16 */
#define PLATE_SIZE       0x24u
/* BtlvScuNamePlate */
#define PLATE_SPECIES    0x08u    /* u16: an Ability plate has the Ability here */
#define PLATE_POKE       0x0Cu    /* u8 */
#define PLATE_SHOWN      0x22u    /* bit 0: isShown */
/* BtlvEff */
#define EFFECT_MCSS      0x190u   /* BtlvMcssWork* */
#define EFFECT_GAUGE     0x1A4u   /* BtlvGaugeWork* */
/* BtlvMcssWork: the pictures of the Pokemon */
#define MCSS_SPRITES     0x08u    /* BtlvMcssSprite, 14 */
#define MCSS_SPRITE_SIZE 0x5Cu
#define MCSS_SPRITE_MAX  14
/* BtlvMcssSprite */
#define SPRITE_MCSS      0x00u    /* NULL: not in use */
#define SPRITE_ARCHIVE   0x04u
#define SPRITE_PALETTE   0x0Cu    /* the member with its colours */
#define SPRITE_SPECIES   0x2Cu    /* what it shows, a Transform's or an Illusion's too */
#define SPRITE_FORM      0x30u
#define SPRITE_POS       0x48u    /* gauge_index's number */
/* BtlvGaugeWork */
#define GAUGE_SLOTS      0x40u    /* BtlvGaugeSlot each */
#define GAUGE_SLOT_SIZE  0x80u
/* BtlvGaugeSlot */
#define GAUGE_HP         0x48u    /* s32 */
#define GAUGE_MAX_HP     0x4Cu    /* s32 */
#define GAUGE_HP_DELTA   0x68u    /* s32 */
/* BtlvInput */
#define IN_FLAGS         0x68u    /* BtlvInputFlags: busy and tasks 0 to 3, redraw 13, slotIndex 19 and 20, inputLock 31 */
#define IN_STRUGGLE      0x220u   /* 1: no usable move */
#define IN_ENABLED       0x25Au   /* u8[8] */
#define IN_POKES         0x2A4u   /* BtlPokeParam*[3] */
/* BtlvAuxView */
#define AUX_ACTION       0x70u    /* BtlAction* */
#define AUX_TARGETS      0x80u    /* BtlvTargetSet */
#define AUX_CAN_BACK     0x8Bu    /* u8 */
/* BtlPokeParam */
#define BPP_HP           0x10u    /* u16 */
#define BPP_ID           0x19u    /* u8, its number in the battle */
#define BPP_MOVES        0x104u   /* BattleMoveSlot, four */
#define BPP_MOVE_SIZE    14
/* BagWork */
#define BAG_MENU         0x00u    /* BtlvBagWork* */
#define BAG_CURSOR       0x144u   /* Cursor* */
#define BAG_ROWS         0x150u   /* u16 id and count, 36 a pocket */
#define BAG_STATE        0x530u   /* u8 */
#define BAG_PAGE         0x532u   /* u8 */
#define BAG_POCKET       0x533u   /* u8 */
#define BAG_COUNTS       0x535u   /* u8[4] */
#define BAG_PAGES        0x539u   /* u8[4]: the last page */
#define BAG_KEY_ITEM     0x540u   /* u16 */
/* BtlvBagWork */
#define BM_POCKET_SLOT   0x30u    /* s16[4] */
#define BM_POCKET_PAGE   0x38u    /* s16[4] */
/* B_PlistWork */
#define BPL_HOST         0x00u    /* B_PlistHost* */
#define BPL_SLOTS        0x04u    /* B_PlistSlot[6] */
#define BPL_ORDER        0x1CCu   /* u8[8]: which slot a row shows */
#define BPL_STATE        0x2178u
#define BPL_PAGE         0x2180u  /* u8 */
#define BPL_CURSOR       0x2184u  /* Cursor* */
/* B_PlistHost */
#define BPH_KIND         0x1Fu    /* u8 */
#define BPH_ROW          0x20u    /* u8 */
#define BPH_BATTLING     0x22u    /* u8: so many rows are in battle */
#define BPH_MOVE         0x26u    /* u16: the new move */
#define BPH_SHOWN        0x4Bu    /* u8: the move on the page */
#define BPS_SIZE         0x4Cu    /* B_PlistSlot */
/* B_PlistSlot */
#define BPS_ATTACK       0x06u    /* u16, the others too */
#define BPS_DEFENSE      0x08u
#define BPS_SPEED        0x0Au
#define BPS_SP_ATTACK    0x0Cu
#define BPS_SP_DEFENSE   0x0Eu
#define BPS_HP           0x10u
#define BPS_MAX_HP       0x12u
#define BPS_LEVEL        0x16u    /* level : 7, an Egg : 1 */
#define BPS_STATUS       0x17u    /* the gender : 3, the condition : 4 from bit 3 */
#define BPS_ITEM         0x1Au
#define BPS_FORM         0x28u    /* u32 */
#define BPS_MOVES        0x2Cu    /* B_PlistMove[4], 8 bytes each */

/* ---- Apps ---------------------------------------------------------- */

/* TrainerCardProfile */
#define CARD_BADGES      0x08u    /* u16 */
#define CARD_TIME        0x1Cu    /* PlayTime* */
#define CARD_NAME        0x0Au    /* u16[8] */
#define CARD_MONEY       0x20u
#define CARD_POKEDEX     0x24u
#define CARD_ID          0x28u    /* u16 */
#define CARD_NATURE      0x48u
/* Ov208AreaWork */
#define AREA_MODE        0x6Cu    /* 5: the town in focus is told */
#define AREA_SEASON      0x78u    /* u8 */
#define AREA_TOWN        0x79u    /* u8 */
#define AREA_SEASONAL    0x8Cu
#define AREA_KNOWN       0x90u
#define AREA_ENTRIES     0x94u    /* 0x3E bytes a season */
#define AREA_MARKERS     0x1E0u   /* a state and an actor each */
#define AREA_INFO        0x3C8u   /* TownMapInfoRow* */
#define AREA_ORDER       0x3CCu   /* u8 */
/* ZknSearchWork */
#define ZS_SAVE          0x00u    /* ZknSearchSave* */
#define ZS_STATE         0x10u
#define ZS_WINS          0x14Cu   /* 8 bytes each */
#define ZS_LIST          0x1E0u   /* FrameList* */
#define ZS_ENTRIES       0x1E4u   /* Strbuf*[50] */
#define ZS_CURSOR        0x2B0u   /* Cursor* */
#define ZS_PAGE          0x2B9u   /* u8 */
/* ZknSearchSave */
#define ZSS_RECORD       0x08u    /* u8* */
/* CgHelpWork */
#define CGHELP_PAGE      0x18u    /* u8 */
/* PokeSummaryWork */
#define PSW_MON          0x00u    /* PokeSummaryMon* */
/* StaffRoll */
#define ROLL_TABLE       0x2D4u   /* StaffRollEntry* */
#define ROLL_AT          0x2D8u   /* u16 */
#define ROLL_ENTRY       0x10u
/* StaffRollEntry */
#define RE_TEXT          0x00u
#define RE_KIND          0x06u    /* u8: 0 and 1 are lines of text */
/* HallOfFameWork */
#define HOF_ARGS         0x00u    /* HallOfFameArgs* */
#define HOF_MODE         0x08u    /* 1 the Pokemon, 2 the player */
#define HOF_MONS         0x9140u  /* PokemonParam*[6] */
#define HOF_AT           0x915Du  /* u8 */
#define HOF_COUNT        0x915Eu  /* u8 */
#define HOF_STEP         0x9190u
/* HallOfFameArgs */
#define HOFA_STATUS      0x04u    /* MyStatus* */
#define HOFA_TIME        0x08u    /* PlayTime* */
/* LocalTvtSys */
#define TVT_CHARAS       0x1Cu    /* LocalTvtChara*[4] */
#define TVT_WINDOW       0x5Cu    /* BmpWin* */
#define TVT_WHO          0x88u    /* u8 */
/* LocalTvtChara */
#define TVTC_WINDOW      0x18u    /* BmpWin*: the label with the name */
/* MusicalStageWork */
#define STAGE_UI         0x04u    /* ActingScene* */
/* ActingScene */
#define SCENE_BUTTON     0xA4u    /* StaActTaskObj* */
/* StaActTaskObj */
#define PROP_SCENE       0x04u    /* ActingScene* */
#define PROP_ENABLED     0x0Cu
#define PROP_USED        0x40u    /* two */
#define PROP_IDS         0x48u    /* u16[2], 255 none */
/* PokeSummaryMon */
#define PSM_MOVES        0x10u    /* u16* */
#define PSM_ROW          0x14u    /* u16, of the rows shown */
#define PSM_SCROLL       0x16u    /* u16 */
/* EggDemoWork */
#define EGG_ASKS         0x20u    /* 1 while YES and NO are up */
#define EGG_MENU         0x78u    /* BmpMenu* */

/* ---- Easy chat and mail (ov110, ov136) ----------------------------- */

/* PmsInput */
#define PI_MODE          0x04u    /* 0 one word, 1 two, 2 a sentence */
#define PI_SENTENCE      0x08u    /* PmsData */
#define PI_WORDS         0x10u    /* u16[2] */
#define PI_DATA          0x18u    /* PmsInputData* */
#define PI_SEARCH        0x1Cu    /* PmsInputSearch* */
#define PI_STATE         0x20u
#define PI_HANDLER       0x24u
#define PI_SUBHANDLER    0x30u
#define PI_CANCEL        0x48u    /* u16 */
#define PI_SLOT          0x4Au    /* u16 */
#define PI_CURSOR        0x4Cu    /* u16 */
#define PI_LIST_ROW      0x54u    /* u16, the first row shown */
#define PI_LIST_CELLS    0x58u    /* u16 */
#define PI_LIST_X        0x5Au    /* u8 */
#define PI_LIST_Y        0x5Bu    /* u8 */
#define PI_LIST_BACK     0x60u    /* u16 */
#define PI_SLOTS         0x68u    /* u8 */
#define PI_BROWSE        0x69u    /* u8: 0 by group, else by letters */
/* PmsInputData */
#define PID_WORDSYS      0x04u    /* PmsWordSys* */
#define PID_COUNTS       0x08u    /* s32[12] */
#define PID_STARTS       0x38u    /* s32[12] */
#define PID_WORDS        0x68u    /* u16 */
/* MailEditProc */
#define ME_STEP          0x04u
#define ME_MODE          0x0Bu    /* u8: 0 reading, 1 writing */
#define ME_CURSOR        0x16u    /* u8 */
#define ME_DRAFT         0x1Cu    /* MailDraft* */
/* MailDraft */
#define MD_WRITER        0x0Cu    /* Strbuf* */
#define MD_MESSAGE       0x16u    /* PmsData[3] */
#define MD_CLOSING       0x32u    /* u16 */
/* MailToolProc */
#define MTP_PROCSYS      0x1Cu
/* MailBoxProc */
#define MB_VIEW          0x08u    /* MailBoxView* */
#define MB_PAGE          0x1Cu    /* u16 */
#define MB_PROCSYS       0x30u
/* MailBoxView */
#define MBV_WINS         0x44u    /* BmpWin* */
#define MBV_SELECT       0x294u   /* Cursor* */
#define MBV_COUNT        0x2FCu   /* u16 */

/* Strbuf.magic of a string that lives (arm9/strbuf.c). */
#define STRBUF_LIVE 0xB6F8D2ECu

#endif
