/*
 * patches: src/game/ov091/plist_menu.c PLIST_MENU_GetSelectedCommand
 *
 * The party list's menu with the field moves a mod lets a Pokemon use
 * (sdk/party_moves.h): one of those that is chosen is carried out as the
 * first move slot's entry (patch_ov091_pokelist_moves.c has its move).  The
 * rest is the game's function.
 *
 * symbols:
 *   APP_TASKMENU_IsFinish      0x020279E8  thumb
 *   APP_TASKMENU_GetCursorPos  0x02027A04  thumb
 */

typedef unsigned char u8;
typedef unsigned short u16;

struct PokelistWork;
struct PlistMenu;

/* PlistMenu (plist_menu_types.h) */
#define MENU_IDS(m)  ((u16 *)((char *)(m) + 0x02))
#define MENU_TASK(m) (*(void **)((char *)(m) + 0x74))
#define NONE_YET     23

extern int APP_TASKMENU_IsFinish(void *work);
extern u8 APP_TASKMENU_GetCursorPos(void *work);

/* sdk/party_moves.c */
extern int bw_party_moves_chosen(int id);

unsigned int PLIST_MENU_GetSelectedCommand(struct PokelistWork *work, struct PlistMenu *menu)
{
    (void)work;
    if (APP_TASKMENU_IsFinish(MENU_TASK(menu)) == 0) {
        return NONE_YET;
    }
    return (unsigned int)bw_party_moves_chosen(MENU_IDS(menu)[APP_TASKMENU_GetCursorPos(MENU_TASK(menu))]);
}
