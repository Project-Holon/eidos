/*
 * patches: src/game/ov165/plist_menu.c PLIST_MENU_BuildCommandList
 *
 * The party list's menu with the field moves a mod lets a Pokemon use
 * (sdk/party_moves.h) after those it knows, as many as there is room for.
 * The rest is the game's function.
 *
 * symbols:
 *   MSGDATA_AllocString             0x0204898C  arm  arm9
 *   MSGDATA_CreateFromArchive       0x0204875C  arm  arm9
 *   MSGDATA_Delete                  0x020487D4  arm  arm9
 *   PLIST_MENU_CreateCommandLabel   0x0219FE10  thumb  ov165
 *   PLIST_PLATE_GetLabelState       0x0219F48C  thumb  ov165
 *   POKELIST_GetFieldMoveMenuIndex  0x0219D9B8  thumb  ov165
 *   POKE_TOOL_GetPartyValue         0x0201CCF8  thumb  arm9
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef __UINTPTR_TYPE__ PokeToolArg;   /* (an address-sized value off the DS) */

struct Strbuf;
struct PokemonParam;
struct PlistPlate;
struct PokelistWork;

/* ov165/plist_menu_types.h */
#define MENU_MAX 8

typedef struct PlistMenuEntry {
    struct Strbuf *label;
    u16 color;
    u8 pad06[2];
    int disabled;
} PlistMenuEntry;

typedef struct PlistMenu {
    u8 count;
    u8 pad01;
    u16 ids[MENU_MAX];
    u8 pad12[2];
    PlistMenuEntry entries[MENU_MAX];
} PlistMenu;

/* PokelistWork (ov165/pokelist_types.h) */
#define WORK_HEAP(w)     (*(u16 *)(w))
#define WORK_SLOT(w)     (*(int *)((char *)(w) + 0x30))
#define WORK_MON(w)      (*(struct PokemonParam **)((char *)(w) + 0x3C))
#define WORK_PLATE(w, i) (*(struct PlistPlate **)((char *)(w) + 0x164 + 4 * (i)))
#define WORK_MODE(w)     (*(int *)(*(char **)((char *)(w) + 0x28C) + 0x44))

extern struct Strbuf *MSGDATA_AllocString(void *bank, u32 index);
extern void *MSGDATA_CreateFromArchive(u32 resident, u32 arcId, u16 fileId, u32 heapId);
extern void MSGDATA_Delete(void *bank);
extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, PokeToolArg arg);

int POKELIST_GetFieldMoveMenuIndex(void *mon, int moveSlot);
int PLIST_PLATE_GetLabelState(struct PlistPlate *plate);
struct Strbuf *PLIST_MENU_CreateCommandLabel(struct PokelistWork *work, PlistMenu *menu, int id);

/* sdk/party_moves.c */
extern int bw_party_moves(void *mon, u16 *ids, int cap);
extern int bw_party_moves_move(int id);

#define MOVE_NAMES 0x193        /* (the bank PLIST_MENU_CreateCommandLabel opens) */
#define ITEM_END   16
#define CMD_CANCEL 6

static void append(PlistMenu *menu, int id)
{
    if (menu->count < MENU_MAX) {
        menu->ids[menu->count] = (u16)id;
        menu->count++;
    }
}

static struct Strbuf *move_label(struct PokelistWork *work, int move)
{
    void *bank = MSGDATA_CreateFromArchive(0, 2, MOVE_NAMES, WORK_HEAP(work));
    struct Strbuf *s = MSGDATA_AllocString(bank, (u32)move);

    MSGDATA_Delete(bank);
    return s;
}

void PLIST_MENU_BuildCommandList(struct PokelistWork *work, PlistMenu *menu, int *items)
{
    int n = 0, i, j, v;

    while (items[n] != ITEM_END) {
        n++;
        if (n >= 8)
            break;
    }
    menu->count = 0;
    for (i = 0; i < n; i++) {
        switch (items[i]) {
        case 1:
            for (j = 0; j < 4; j++) {
                if (POKELIST_GetFieldMoveMenuIndex(WORK_MON(work), j))
                    append(menu, j + 16);
            }
            /* (what follows keeps its place) */
            menu->count = (u8)(menu->count + bw_party_moves(WORK_MON(work), &menu->ids[menu->count], MENU_MAX - menu->count - (n - i - 1)));
            break;
        case 2:
            for (j = 0; j < 4; j++) {
                if (POKE_TOOL_GetPartyValue(WORK_MON(work), (u32)j + 0x36, 0))
                    append(menu, j + 16);
            }
            break;
        case 8:
            v = PLIST_PLATE_GetLabelState(WORK_PLATE(work, WORK_SLOT(work)));
            if (v == 6)
                append(menu, 20);
            else if (v <= 5)
                append(menu, 21);
            break;
        default:
            if ((items[i] >= 0 && items[i] <= 15) || items[i] == 22 || items[i] == 23)
                append(menu, items[i]);
            break;
        }
    }
    for (i = 0; i < menu->count; i++) {
        v = bw_party_moves_move(menu->ids[i]);
        menu->entries[i].label = v != 0 ? move_label(work, v) : PLIST_MENU_CreateCommandLabel(work, menu, menu->ids[i]);
        if (v != 0 || (menu->ids[i] >= 16 && menu->ids[i] <= 19 && WORK_MODE(work) != 5))
            menu->entries[i].color = 0x35e0;
        else
            menu->entries[i].color = 0x39e0;
        menu->entries[i].disabled = menu->ids[i] == CMD_CANCEL;
    }
}
