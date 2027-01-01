/*
 * patches: src/game/ov091/plist_menu.c PLIST_MENU_BuildCommandList
 *
 * The party list's menu, with RESTORE for the egg of the binding move fault
 * (sdk/egg_repair.h) in the plain list: between the game's own entries and
 * the last one, QUIT.  The menu it opens, the species that fit the egg and
 * then CONFIRM, is built here too (patch_ov091_pokelist_egg.c says which:
 * bw_egg_menu).  They are entries of the game's menu, so the keys, the
 * stylus, the mouse and the one-screen list (engine/ui/party/) take
 * them as they take the others.  A normal Egg and any other Bad Egg keep
 * their menu.  After the field moves the Pokemon knows come those a mod lets
 * it use (sdk/party_moves.h), as many as there is room for.  The rest is the
 * game's function.
 *
 * symbols:
 *   POKE_TOOL_GetPartyValue         0x02017E1C  thumb
 *   MSGDATA_AllocString             0x02045EC0  arm
 *   MSGDATA_CreateFromArchive       0x02045B38  arm
 *   MSGDATA_Delete                  0x02045C04  arm
 *   STRBUF_Create                   0x020457B0  arm
 *   STRBUF_SetStringN               0x02045994  arm
 *   POKELIST_GetFieldMoveMenuIndex  0x021B99E4  thumb
 *   PLIST_PLATE_GetLabelState       0x021BB43C  thumb
 *   PLIST_MENU_CreateCommandLabel   0x021BBD98  thumb
 *   gSpeciesNameBank                0x020A7370  data
 */

typedef unsigned char u8;
typedef unsigned short u16;
typedef unsigned int u32;
typedef __UINTPTR_TYPE__ PokeToolArg;   /* (arm9 poke_tool_shared_types.h: an address-sized value off the DS) */

struct Strbuf;
struct MsgData;
struct PokemonParam;
struct PlistPlate;
struct PokelistWork;

/* plist_menu_types.h */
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

/* PokelistWork (pokelist_types.h; pointers are four bytes in every build
 * that runs the overlays) */
#define WORK_HEAP(w)     (*(u16 *)(w))
#define WORK_SLOT(w)     (*(int *)((char *)(w) + 0x2C))
#define WORK_MON(w)      (*(struct PokemonParam **)((char *)(w) + 0x38))
#define WORK_PLATE(w, i) (*(struct PlistPlate **)((char *)(w) + 0x160 + 4 * (i)))
#define WORK_MODE(w)     (*(int *)(*(char **)((char *)(w) + 0x280) + 0x34))

extern u32 POKE_TOOL_GetPartyValue(struct PokemonParam *pp, u32 paramId, PokeToolArg arg);
extern struct Strbuf *MSGDATA_AllocString(void *bank, u32 index);
extern void *MSGDATA_CreateFromArchive(u32 resident, u32 arcId, u16 fileId, u32 heapId);
extern void MSGDATA_Delete(void *bank);
extern struct Strbuf *STRBUF_Create(u32 capacity, u32 heapId);
extern void STRBUF_SetStringN(struct Strbuf *strbuf, const u16 *srcChars, u32 charCount);
extern void *gSpeciesNameBank;

int POKELIST_GetFieldMoveMenuIndex(void *mon, int moveSlot);
int PLIST_PLATE_GetLabelState(struct PlistPlate *plate);
struct Strbuf *PLIST_MENU_CreateCommandLabel(struct PokelistWork *work, PlistMenu *menu, int id);

/* sdk/egg_menu.c */
extern int bw_egg_menu_page(u16 *ids, u16 *species, int cap);
extern int bw_egg_menu_offered(const void *mon);
extern int bw_egg_menu_label(int id, u16 *units, int cap);

/* sdk/party_moves.c */
extern int bw_party_moves(void *mon, u16 *ids, int cap);
extern int bw_party_moves_move(int id);

#define MOVE_NAMES  0xCB        /* (the bank PLIST_MENU_CreateCommandLabel opens) */
#define EGG_RESTORE 0x60
#define ITEM_END    16
#define CMD_CANCEL  6

static void append(PlistMenu *menu, int id)
{
    if (menu->count < MENU_MAX) {
        menu->ids[menu->count] = (u16)id;
        menu->count++;
    }
}

static struct Strbuf *egg_label(struct PokelistWork *work, PlistMenu *menu, int id, u16 species)
{
    u16 units[32];
    struct Strbuf *s;
    int n;

    if (species != 0) {
        return MSGDATA_AllocString(gSpeciesNameBank, species);
    }
    n = bw_egg_menu_label(id, units, 32);
    if (n <= 0) {
        return PLIST_MENU_CreateCommandLabel(work, menu, id);
    }
    s = STRBUF_Create((u32)n + 1u, WORK_HEAP(work));
    STRBUF_SetStringN(s, units, (u32)n + 1u);
    return s;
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
    u16 species[MENU_MAX] = { 0 };
    int n, i, j, v;

    menu->count = (u8)bw_egg_menu_page(menu->ids, species, MENU_MAX);
    if (menu->count == 0) {
        n = 0;
        while (items[n] != ITEM_END) {
            n++;
            if (n >= 8)
                break;
        }
        for (i = 0; i < n; i++) {
            switch (items[i]) {
            case 1:
                for (j = 0; j < 4; j++) {
                    if (POKELIST_GetFieldMoveMenuIndex(WORK_MON(work), j))
                        append(menu, j + 16);
                }
                /* (what follows keeps its place, RESTORE too) */
                j = MENU_MAX - menu->count - (n - i - 1) - (bw_egg_menu_offered(WORK_MON(work)) != 0);
                menu->count = (u8)(menu->count + bw_party_moves(WORK_MON(work), &menu->ids[menu->count], j));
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
            case CMD_CANCEL:
                if (WORK_MODE(work) == 0 && bw_egg_menu_offered(WORK_MON(work)))
                    append(menu, EGG_RESTORE);
                append(menu, CMD_CANCEL);
                break;
            default:
                if (items[i] >= 0 && items[i] <= 15)
                    append(menu, items[i]);
                break;
            }
        }
    }
    for (i = 0; i < menu->count; i++) {
        v = bw_party_moves_move(menu->ids[i]);
        menu->entries[i].label = v != 0 ? move_label(work, v) : menu->ids[i] >= EGG_RESTORE || species[i] != 0
                                     ? egg_label(work, menu, menu->ids[i], species[i])
                                     : PLIST_MENU_CreateCommandLabel(work, menu, menu->ids[i]);
        if (v != 0 || (menu->ids[i] >= 16 && menu->ids[i] <= 19 && WORK_MODE(work) != 5))
            menu->entries[i].color = 0x35e0;
        else
            menu->entries[i].color = 0x39e0;
        menu->entries[i].disabled = menu->ids[i] == CMD_CANCEL;
    }
}
