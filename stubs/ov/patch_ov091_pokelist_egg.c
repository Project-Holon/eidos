/*
 * patches: src/game/ov091/pokelist.c POKELIST_RunContextMenu
 *
 * The party list's menu phase, with the pages RESTORE opens for the egg of
 * the binding move fault (sdk/egg_menu.h): each is the game's menu opened
 * again, as the game opens its ITEM and MAIL menus
 * (POKELIST_DispatchMenuChoice, cases 4 and 5), with the game's own
 * messages.  A species confirmed is written into the party
 * (sdk/egg_repair.h), its plate is made again, icon and all, as after a
 * swap, and the game's "... became healthy." says so.  The rest is the
 * game's function.
 *
 * symbols:
 *   BG_SYS_PushTile                 0x020409B4  arm
 *   PM_VOICE_Play                   0x02006984  thumb
 *   WORDSET_SetSlotSpeciesName      0x0201EE60  thumb
 *   POKE_TOOL_GetPartyValue         0x02017E1C  thumb
 *   POKELIST_EnterMenuPhase         0x021B907C  thumb
 *   POKELIST_CloseContextMenu       0x021B90F8  thumb
 *   POKELIST_DispatchMenuChoice     0x021B916C  thumb
 *   POKELIST_ShowMessage            0x021B9788  thumb
 *   POKELIST_CloseMessageToList     0x021B9E20  thumb
 *   PLIST_MENU_Open                 0x021BBAF8  thumb
 *   PLIST_MENU_Update               0x021BBBD8  thumb
 *   PLIST_MENU_GetSelectedCommand   0x021BBBE4  thumb
 *   PLIST_MESSAGE_OpenWindow        0x021BB714  thumb
 *   PLIST_MESSAGE_PrintText         0x021BB7E8  thumb
 *   PLIST_MESSAGE_CreateWordSet     0x021BB97C  thumb
 *   PLIST_MESSAGE_DestroyWordSet    0x021BB98C  thumb
 *   PLIST_MESSAGE_SetWordSetPokemon 0x021BB99C  thumb
 *   PLIST_PLATE_SetMon              0x021BB200  thumb
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef __UINTPTR_TYPE__ PokeToolArg;   /* (arm9 poke_tool_shared_types.h: an address-sized value off the DS) */

struct WordSet;
struct PokemonParam;
struct PlistMenu;
struct PlistMessage;
struct PlistPlate;
struct PokelistWork;
typedef void (*PokelistFn)(struct PokelistWork *work);

/* PokelistWork and PokelistArg (pokelist_types.h; pointers are four bytes in
 * every build that runs the overlays) */
#define WORK_STAGE(w)    (*(u8 *)((char *)(w) + 0x0E))
#define WORK_SLOT(w)     (*(int *)((char *)(w) + 0x2C))
#define WORK_MON(w)      (*(struct PokemonParam **)((char *)(w) + 0x38))
#define WORK_CHOICE(w)   (*(int *)((char *)(w) + 0x3C))
#define WORK_MESSAGE(w)  (*(struct PlistMessage **)((char *)(w) + 0x150))
#define WORK_MENU(w)     (*(struct PlistMenu **)((char *)(w) + 0x154))
#define WORK_PLATE(w, i) (*(struct PlistPlate **)((char *)(w) + 0x160 + 4 * (i)))
#define WORK_CLOSING(w)  (*(u8 *)(*(char **)((char *)(w) + 0x280) + 0x63))
#define MESSAGE_WORDS(m) (*(struct WordSet **)((char *)(m) + 0x2C))

extern void BG_SYS_PushTile(u32 frame);
extern u32 PM_VOICE_Play(u32 species, u32 form, u32 pan, u32 dual, u32 volumeBiasB, u32 frequencyOffsetB, u32 reverse,
                         void **recordedVoice);
extern void WORDSET_SetSlotSpeciesName(struct WordSet *words, u32 slot, u16 speciesId);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, PokeToolArg arg);

void POKELIST_EnterMenuPhase(struct PokelistWork *work);
void POKELIST_CloseContextMenu(struct PokelistWork *work);
void POKELIST_DispatchMenuChoice(struct PokelistWork *work);
void POKELIST_ShowMessage(struct PokelistWork *work, int messageId, int waitForKey, PokelistFn onDone);
void POKELIST_CloseMessageToList(struct PokelistWork *work);
void PLIST_MENU_Open(struct PokelistWork *work, struct PlistMenu *menu, int *items);
void PLIST_MENU_Update(struct PokelistWork *work, struct PlistMenu *menu);
unsigned int PLIST_MENU_GetSelectedCommand(struct PokelistWork *work, struct PlistMenu *menu);
void PLIST_MESSAGE_OpenWindow(struct PokelistWork *work, struct PlistMessage *msg, u32 kind);
void PLIST_MESSAGE_PrintText(struct PokelistWork *work, struct PlistMessage *msg, u32 messageId);
void PLIST_MESSAGE_CreateWordSet(struct PokelistWork *work, struct PlistMessage *msg);
void PLIST_MESSAGE_DestroyWordSet(struct PokelistWork *work, struct PlistMessage *msg);
void PLIST_MESSAGE_SetWordSetPokemon(struct PokelistWork *work, struct PlistMessage *msg, u32 index, void *mon);
void PLIST_PLATE_SetMon(struct PokelistWork *work, struct PlistPlate *plate, void *mon, int slideX);

/* sdk/egg_menu.c, sdk/egg_repair.c */
extern int bw_egg_menu_choose(int id, const void *mon, u16 *species);
extern void bw_egg_menu_close(void);
extern int bw_egg_repair_as(void *record, int party, u16 species);
extern int bw_egg_menu_now(u16 *species);

enum { PAGE_NONE, PAGE_LIST, PAGE_CONFIRM };

/* the list's messages (bank 157) */
#define MSG_DO_WHAT  0x12       /* Do what with <name>? */
#define MSG_CHOOSE   0x57       /* Choose a Pokemon. */
#define MSG_HEALTHY  0x33       /* <name> became healthy. */
#define NONE_YET     0x17
#define CMD_ITEM     4          /* its menu opens another: the screen stays dimmed */

static void open_page(struct PokelistWork *work, int page, u16 species)
{
    static int items[1] = { 16 };
    struct PlistMessage *msg = WORK_MESSAGE(work);

    POKELIST_EnterMenuPhase(work);
    PLIST_MESSAGE_CreateWordSet(work, msg);
    PLIST_MESSAGE_OpenWindow(work, msg, 2);
    if (page == PAGE_CONFIRM) {
        WORDSET_SetSlotSpeciesName(MESSAGE_WORDS(msg), 0, species);
        PLIST_MESSAGE_PrintText(work, msg, MSG_DO_WHAT);
    } else {
        PLIST_MESSAGE_PrintText(work, msg, MSG_CHOOSE);
    }
    PLIST_MESSAGE_DestroyWordSet(work, msg);
    PLIST_MENU_Open(work, WORK_MENU(work), items);
    BG_SYS_PushTile(0);
}

static void restore(struct PokelistWork *work, u16 species)
{
    struct PlistMessage *msg = WORK_MESSAGE(work);
    struct PokemonParam *mon = WORK_MON(work);

    if (!bw_egg_repair_as(mon, 1, species)) {
        POKELIST_DispatchMenuChoice(work);      /* (the choice is QUIT: back to the list) */
        return;
    }
    PLIST_PLATE_SetMon(work, WORK_PLATE(work, WORK_SLOT(work)), mon, 0);
    (void)PM_VOICE_Play(species, POKE_TOOL_GetPartyValue(mon, 0x6F, 0), 0x40, 0, 0, 0, 0, 0);
    PLIST_MESSAGE_CreateWordSet(work, msg);
    PLIST_MESSAGE_SetWordSetPokemon(work, msg, 0, mon);
    POKELIST_ShowMessage(work, MSG_HEALTHY, 1, POKELIST_CloseMessageToList);
    PLIST_MESSAGE_DestroyWordSet(work, msg);
}

void POKELIST_RunContextMenu(struct PokelistWork *work)
{
    int choice, page;
    u16 species;

    switch (WORK_STAGE(work)) {
    case 0:
        POKELIST_EnterMenuPhase(work);
        WORK_STAGE(work) = 1;
        break;
    case 1:
        PLIST_MENU_Update(work, WORK_MENU(work));
        choice = (int)PLIST_MENU_GetSelectedCommand(work, WORK_MENU(work));
        if (choice != NONE_YET) {
            WORK_CHOICE(work) = choice;
            WORK_STAGE(work) = 2;
        }
        if (WORK_CLOSING(work) == 1) {
            WORK_STAGE(work) = 2;
        }
        break;
    case 2:
        if (WORK_CLOSING(work) == 1) {
            bw_egg_menu_close();
            page = PAGE_NONE;
        } else {
            page = bw_egg_menu_choose(WORK_CHOICE(work), WORK_MON(work), &species);
        }
        if (page == PAGE_LIST || page == PAGE_CONFIRM) {
            (void)bw_egg_menu_now(&species);
            WORK_CHOICE(work) = CMD_ITEM;
            POKELIST_CloseContextMenu(work);
            open_page(work, page, species);
            break;
        }
        if (page == -1) {
            WORK_CHOICE(work) = 6;
            POKELIST_CloseContextMenu(work);
            restore(work, species);
            break;
        }
        POKELIST_CloseContextMenu(work);
        POKELIST_DispatchMenuChoice(work);
        break;
    }
}
