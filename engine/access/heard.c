/*
 * engine/access/heard.c -- what the speech hears of the game as it runs: its
 * lists and yes/no menus, the signs' windows, the texts it prints at once.
 *
 * Each function is the game's own behind a wrap at link time (-Wl,--wrap,
 * CMakeLists.txt): it is called with what it was given and its answer is
 * passed on.  With speech off, that is all that happens (hooks.h).
 * Typed texts are heard in engine/platform/text_instant.c, whose wraps the
 * Instant text setting needs too.
 *
 * Linked into eidos_boot only, beside the wrap options, as text_instant.c is.
 */
#include <stddef.h>
#include <stdint.h>

#include "hooks.h"
#include "offsets.h"

struct Strbuf;
struct GfFont;
struct BmpMenuList;
struct BmpMenu;
struct TaskMenuWork;

/* The game's lists and yes/no menus, heard each time the game runs one
 * (front_choice.c). */
int32_t __real_BMP_MENULIST_Main(struct BmpMenuList *menu);
uint32_t __real_BMP_MENU_ProcessYesNo(struct BmpMenu *menu);
uint32_t __real_BMP_MENU_ProcessInput(struct BmpMenu *menu);
void __real_APP_TASKMENU_UpdateMenu(struct TaskMenuWork *menu);

int32_t __wrap_BMP_MENULIST_Main(struct BmpMenuList *menu)
{
    int32_t r = __real_BMP_MENULIST_Main(menu);

    ACC_HOOK(acc_choice_seen, ACC_CHOICE_LIST, r == -1 ? menu : NULL);
    return r;
}

uint32_t __wrap_BMP_MENU_ProcessYesNo(struct BmpMenu *menu)
{
    uint32_t r = __real_BMP_MENU_ProcessYesNo(menu);

    ACC_HOOK(acc_choice_seen, ACC_CHOICE_MENU, r == 0xFFFFFFFFu ? menu : NULL);
    return r;
}

uint32_t __wrap_BMP_MENU_ProcessInput(struct BmpMenu *menu)
{
    uint32_t r = __real_BMP_MENU_ProcessInput(menu);

    ACC_HOOK(acc_choice_seen, ACC_CHOICE_MENU, r == 0xFFFFFFFFu ? menu : NULL);
    return r;
}

void __wrap_APP_TASKMENU_UpdateMenu(struct TaskMenuWork *menu)
{
    __real_APP_TASKMENU_UpdateMenu(menu);
    ACC_HOOK(acc_choice_seen, ACC_CHOICE_TASK, menu);
}

/* A sign's window (seq, 0x18: 0 on its first run) and the framed one: their
 * text is printed at once, not typed, so it is heard here. */
struct FieldBgWin;
struct FieldSpWin;
uint32_t __real_ov021_FIELD_MSGBG_BgWinMain(struct FieldBgWin *bgWin, struct Strbuf *str);
void __real_ov021_FIELD_MSGBG_SpWinPrintStr(struct FieldSpWin *spWin, uint16_t x, uint16_t y, struct Strbuf *str);

uint32_t __wrap_ov021_FIELD_MSGBG_BgWinMain(struct FieldBgWin *bgWin, struct Strbuf *str)
{
    if (ACC_ASK(acc_on) && ((const uint32_t *)(const void *)bgWin)[SIGN_SEQ / 4] == 0u) {
        ACC_HOOK(acc_text_shown, bgWin, str);
    }
    return __real_ov021_FIELD_MSGBG_BgWinMain(bgWin, str);
}

void __wrap_ov021_FIELD_MSGBG_SpWinPrintStr(struct FieldSpWin *spWin, uint16_t x, uint16_t y, struct Strbuf *str)
{
    ACC_HOOK(acc_text_shown, spWin, str);
    __real_ov021_FIELD_MSGBG_SpWinPrintStr(spWin, x, y, str);
}

/* The small windows of the link features (ov018's Entralink, ov021's comm_entry_menu.c)
 * are written at once and by no text stream: told when they have come to rest
 * (apps_show.c). */
struct FieldMsgWin;
void __real_ov021_FIELD_MSGBG_MsgWinPrintMsg(struct FieldMsgWin *win, int x, int y, uint32_t msgId);
void __real_ov021_FIELD_MSGBG_MsgWinPrintStr(struct FieldMsgWin *win, int x, int y, struct Strbuf *str);

void __wrap_ov021_FIELD_MSGBG_MsgWinPrintMsg(struct FieldMsgWin *win, int x, int y, uint32_t msgId)
{
    __real_ov021_FIELD_MSGBG_MsgWinPrintMsg(win, x, y, msgId);
    ACC_HOOK(acc_small_window, win);
}

void __wrap_ov021_FIELD_MSGBG_MsgWinPrintStr(struct FieldMsgWin *win, int x, int y, struct Strbuf *str)
{
    __real_ov021_FIELD_MSGBG_MsgWinPrintStr(win, x, y, str);
    ACC_HOOK(acc_small_window, win);
}

/* The game's buttons that stand alone (arm9/app_taskmenu.c, TaskMenuWin: its
 * window 0x00): made, and lit or not as the keys go over them. */
struct TaskMenuWin;
struct TaskMenuRes;
struct TaskMenuItem;
struct TaskMenuWin *__real_APP_TASKMENU_WIN_Create(struct TaskMenuRes *res, const struct TaskMenuItem *item, uint16_t x,
                                                   uint16_t y, uint8_t width, uint16_t heapId);
struct TaskMenuWin *__real_APP_TASKMENU_WIN_CreateEx(struct TaskMenuRes *res, const struct TaskMenuItem *item, uint16_t x,
                                                     uint16_t y, uint8_t width, uint8_t height, uint32_t anmSpeed,
                                                     uint32_t isCenter, uint16_t heapId);
void __real_APP_TASKMENU_WIN_SetActive(struct TaskMenuWin *win, uint32_t isActive);

static const void *button_window(const struct TaskMenuWin *win)
{
    return win != NULL ? (const void *)(uintptr_t)*(const uint32_t *)(const void *)win : NULL;
}

struct TaskMenuWin *__wrap_APP_TASKMENU_WIN_Create(struct TaskMenuRes *res, const struct TaskMenuItem *item, uint16_t x,
                                                   uint16_t y, uint8_t width, uint16_t heapId)
{
    struct TaskMenuWin *win = __real_APP_TASKMENU_WIN_Create(res, item, x, y, width, heapId);

    ACC_HOOK(acc_button_made, button_window(win));
    return win;
}

struct TaskMenuWin *__wrap_APP_TASKMENU_WIN_CreateEx(struct TaskMenuRes *res, const struct TaskMenuItem *item, uint16_t x,
                                                     uint16_t y, uint8_t width, uint8_t height, uint32_t anmSpeed,
                                                     uint32_t isCenter, uint16_t heapId)
{
    struct TaskMenuWin *win = __real_APP_TASKMENU_WIN_CreateEx(res, item, x, y, width, height, anmSpeed, isCenter, heapId);

    ACC_HOOK(acc_button_made, button_window(win));
    return win;
}

void __wrap_APP_TASKMENU_WIN_SetActive(struct TaskMenuWin *win, uint32_t isActive)
{
    ACC_HOOK(acc_button_lit, button_window(win), isActive != 0u);
    __real_APP_TASKMENU_WIN_SetActive(win, isActive);
}

/* The news board in a gate: the letters of light of one line (ov020
 * el_scoreboard.c), and the end of one. */
struct ElLamp;
struct ElLamp *__real_ov020_EL_SCOREBOARD_CreateLamp(void *archive, const char *texName, const char *plttName,
                                                     struct Strbuf *text, uint16_t xPos, uint16_t yPos, uint16_t heapId);
void __real_ov020_EL_SCOREBOARD_DeleteLamp(struct ElLamp *lamp);

struct ElLamp *__wrap_ov020_EL_SCOREBOARD_CreateLamp(void *archive, const char *texName, const char *plttName,
                                                     struct Strbuf *text, uint16_t xPos, uint16_t yPos, uint16_t heapId)
{
    ACC_HOOK(acc_board_line, text);
    return __real_ov020_EL_SCOREBOARD_CreateLamp(archive, texName, plttName, text, xPos, yPos, heapId);
}

void __wrap_ov020_EL_SCOREBOARD_DeleteLamp(struct ElLamp *lamp)
{
    ACC_HOOK(acc_board_gone);
    __real_ov020_EL_SCOREBOARD_DeleteLamp(lamp);
}

/* A bitmap shown as a sprite (arm9/bmp_oam.c): the buttons of a screen that
 * takes touch alone (apps_touch.c).  BmpOamParam: the bitmap 0x00. */
struct BmpOamSys;
struct BmpOam;
struct BmpOamParam;
struct BmpOam *__real_BMP_OAM_Create(struct BmpOamSys *sys, const struct BmpOamParam *param);
void __real_BMP_OAM_Delete(struct BmpOam *bmpOam);

struct BmpOam *__wrap_BMP_OAM_Create(struct BmpOamSys *sys, const struct BmpOamParam *param)
{
    struct BmpOam *made = __real_BMP_OAM_Create(sys, param);

    ACC_HOOK(acc_sprite_made, made);
    return made;
}

void __wrap_BMP_OAM_Delete(struct BmpOam *bmpOam)
{
    ACC_HOOK(acc_sprite_gone, bmpOam);
    __real_BMP_OAM_Delete(bmpOam);
}

/* A text window put on the screen (arm9/bmp_win.c), for the same file. */
struct BmpWin;
struct BmpWin *__real_BMP_WIN_Create(uint32_t bgLayer, uint32_t posX, uint32_t posY, uint8_t width, uint8_t height,
                                     uint8_t palette, uint8_t allocDir);

struct BmpWin *__wrap_BMP_WIN_Create(uint32_t bgLayer, uint32_t posX, uint32_t posY, uint8_t width, uint8_t height,
                                     uint8_t palette, uint8_t allocDir)
{
    struct BmpWin *win = __real_BMP_WIN_Create(bgLayer, posX, posY, width, height, palette, allocDir);

    ACC_HOOK(acc_window_made, win);
    return win;
}

/* The table of areas a screen looks for the stylus in (arm9/touchpanel.c),
 * asked each frame it waits (apps_touch.c). */
struct TouchHitTable;
int32_t __real_TOUCHPANEL_HitTrg(const struct TouchHitTable *table);

int32_t __wrap_TOUCHPANEL_HitTrg(const struct TouchHitTable *table)
{
    ACC_HOOK(acc_touch_areas, table);
    return __real_TOUCHPANEL_HitTrg(table);
}

/*
 * The texts the game prints at once into a bitmap, and the bitmaps it empties
 * (apps_words.h): many screens keep their words nowhere else.
 */
struct Bmp;
struct PrintQueue;

void __real_PRINTSYS_PrintQue(void *queue, struct Bmp *bmp, uint32_t x, int16_t y, void *str, struct GfFont *font);
void __real_PRINTSYS_PrintQueColor(struct PrintQueue *queue, struct Bmp *bmp, uint32_t x, int16_t y, struct Strbuf *str,
                                   struct GfFont *font, uint16_t color);
void __real_PRINTSYS_Print(struct Bmp *bmp, int16_t x, int16_t y, struct Strbuf *str, struct GfFont *font);
void __real_PRINTSYS_PrintColor(struct Bmp *bmp, uint32_t x, int16_t y, struct Strbuf *str, struct GfFont *font,
                                uint16_t color);
void __real_BMP_Clear(struct Bmp *bmp, uint8_t value);
void __real_BMP_FillRect(struct Bmp *bmp, uint32_t x, uint32_t y, uint32_t w, uint16_t h, uint8_t value);
void __real_BMP_Delete(struct Bmp *bmp);

void __wrap_PRINTSYS_PrintQue(void *queue, struct Bmp *bmp, uint32_t x, int16_t y, void *str, struct GfFont *font)
{
    ACC_HOOK(acc_print_heard, bmp, (int16_t)x, y, str);
    __real_PRINTSYS_PrintQue(queue, bmp, x, y, str, font);
}

void __wrap_PRINTSYS_PrintQueColor(struct PrintQueue *queue, struct Bmp *bmp, uint32_t x, int16_t y, struct Strbuf *str,
                                   struct GfFont *font, uint16_t color)
{
    ACC_HOOK(acc_print_heard, bmp, (int16_t)x, y, str);
    __real_PRINTSYS_PrintQueColor(queue, bmp, x, y, str, font, color);
}

void __wrap_PRINTSYS_Print(struct Bmp *bmp, int16_t x, int16_t y, struct Strbuf *str, struct GfFont *font)
{
    ACC_HOOK(acc_print_heard, bmp, x, y, str);
    __real_PRINTSYS_Print(bmp, x, y, str, font);
}

void __wrap_PRINTSYS_PrintColor(struct Bmp *bmp, uint32_t x, int16_t y, struct Strbuf *str, struct GfFont *font,
                                uint16_t color)
{
    ACC_HOOK(acc_print_heard, bmp, (int16_t)x, y, str);
    __real_PRINTSYS_PrintColor(bmp, x, y, str, font, color);
}

void __wrap_BMP_Clear(struct Bmp *bmp, uint8_t value)
{
    ACC_HOOK(acc_print_cleared, bmp);
    __real_BMP_Clear(bmp, value);
}

void __wrap_BMP_FillRect(struct Bmp *bmp, uint32_t x, uint32_t y, uint32_t w, uint16_t h, uint8_t value)
{
    ACC_HOOK(acc_print_box_cleared, bmp, (int)x, (int)y, (int)w, h);
    __real_BMP_FillRect(bmp, x, y, w, h, value);
}

void __wrap_BMP_Delete(struct Bmp *bmp)
{
    ACC_HOOK(acc_print_cleared, bmp);
    __real_BMP_Delete(bmp);
}
