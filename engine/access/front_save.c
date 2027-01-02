/*
 * engine/access/front_save.c -- saving: the question with the report, its
 * answers, "Saving".  The event is found by engine/ui/menus/save.c.
 */
#include <stdio.h>
#include <string.h>

#include "front.h"
#include "game_mem.h"
#include "game_text.h"
#include "input.h"
#include "ui_lang.h"

#define WEAK __attribute__((weak))

extern void  *GAME_DATA_GetMiscSave(void *gd) WEAK;
extern u32    MISC_CountBadges(void *misc) WEAK;
extern void  *ZUKAN_SAVE_GetFromGameData(void *gd) WEAK;
extern u32    ZUKAN_SAVE_CountSeen(void *zukan, u32 heap) WEAK;
extern u8    *GAME_DATA_GetEventWork(void *gd) WEAK;
extern u32    ZONEDATA_CheckEventFlag(void *ev, s32 flag) WEAK;
extern void  *GAME_DATA_GetPlayTime(void *gd) WEAK;
extern u16    PLAYTIME_GetHours(const void *t) WEAK;
extern u8     PLAYTIME_GetMinutes(const void *t) WEAK;
extern u32    PLAYTIME_GetStampYear(const void *t) WEAK;
extern u32    PLAYTIME_GetStampMonth(const void *t) WEAK;
extern u32    PLAYTIME_GetStampDay(const void *t) WEAK;
extern u32    PLAYTIME_GetStampHour(const void *t) WEAK;
extern u32    PLAYTIME_GetStampMinute(const void *t) WEAK;
extern void  *GAME_DATA_GetSaveControl(void *gd) WEAK;
extern int    SAVE_CONTROL_WouldOverwriteSave(void *sc) WEAK;
extern u8     SAVE_CONTROL_HasFlashSave(const void *sc) WEAK;
extern void  *SYSTEM_DATA_GetPlayTime(void *sc) WEAK;
extern u8     APP_TASKMENU_GetCursorPos(const void *menu) WEAK;
#include "../ui/core/hooked.h"  /* a mod's hook on these, as on the game's own screen */

const void *eidos_ui_save_now(int *state, char *place, int max);
int eidos_ui_save_percent(void);

/* the save event's steps (REPORT_EVENT_STATE_*, ov010/report_event.c) */
#define RS_YES_NO 4
#define RS_SAVING 5
#define RS_SAVE   9

#define REW_HEAP  0x10u         /* ReportEventWork: heapId (u16), its windows */
#define REW_RES   0x18u
#define RES_MENU  0x40u

#define FLAG_POKEDEX 0x962      /* the player has the Pokedex */

static int g_save_state = -1, g_save_answer = -1, g_save_percent, g_save_beep;
static u32 g_bar_said;

#define BAR_GAP 30u         /* frames */

/* The yes/no's row while it is asked, else -1. */
static int answer_now(const void *work, int state)
{
    const void *res = state == RS_YES_NO ? rdp(work, REW_RES) : NULL;
    const void *menu = res != NULL ? rdp(res, RES_MENU) : NULL;

    return menu != NULL && APP_TASKMENU_GetCursorPos != NULL ? APP_TASKMENU_GetCursorPos(menu) : -1;
}

/* What the report shows: the place, the badges, the Pokedex, the time and
 * the last save. */
static void report_parts(AccLine *l, const void *work, const char *place)
{
    void *gd = acc_game_data(), *misc, *ev, *t, *sc;

    acc_part(l, "%s", place);
    if (gd == NULL) {
        return;
    }
    misc = GAME_DATA_GetMiscSave != NULL ? GAME_DATA_GetMiscSave(gd) : NULL;
    if (misc != NULL && MISC_CountBadges != NULL) {
        acc_part(l, "%s %u", ui_tr("GYM BADGES"), (unsigned)MISC_CountBadges(misc));
    }
    ev = GAME_DATA_GetEventWork != NULL ? GAME_DATA_GetEventWork(gd) : NULL;
    if (ev != NULL && ZONEDATA_CheckEventFlag != NULL && ZONEDATA_CheckEventFlag(ev, FLAG_POKEDEX) == 1u
        && ZUKAN_SAVE_CountSeen != NULL && ZUKAN_SAVE_GetFromGameData != NULL) {
        acc_part(l, "%s %u", ui_tr("POK\xC3\x89" "DEX"),
                 (unsigned)ZUKAN_SAVE_CountSeen(ZUKAN_SAVE_GetFromGameData(gd), rd16(work, REW_HEAP)));
    }
    t = GAME_DATA_GetPlayTime != NULL ? GAME_DATA_GetPlayTime(gd) : NULL;
    if (t != NULL && PLAYTIME_GetHours != NULL && PLAYTIME_GetMinutes != NULL) {
        acc_part(l, "%s %u:%02u", ui_tr("TIME"), (unsigned)PLAYTIME_GetHours(t), (unsigned)PLAYTIME_GetMinutes(t));
    }
    sc = GAME_DATA_GetSaveControl != NULL ? GAME_DATA_GetSaveControl(gd) : NULL;
    if (sc != NULL && SAVE_CONTROL_WouldOverwriteSave != NULL && SAVE_CONTROL_HasFlashSave != NULL
        && SYSTEM_DATA_GetPlayTime != NULL && PLAYTIME_GetStampYear != NULL
        && SAVE_CONTROL_WouldOverwriteSave(sc) == 0 && SAVE_CONTROL_HasFlashSave(sc) == 1
        && (t = SYSTEM_DATA_GetPlayTime(sc)) != NULL) {
        acc_part(l, ui_trf("Last saved %u/%u/20%02u  %02u:%02u"), 
                 ui_date_first(PLAYTIME_GetStampMonth(t), PLAYTIME_GetStampDay(t)),
                 ui_date_second(PLAYTIME_GetStampMonth(t), PLAYTIME_GetStampDay(t)), (unsigned)PLAYTIME_GetStampYear(t),
                 (unsigned)PLAYTIME_GetStampHour(t), (unsigned)PLAYTIME_GetStampMinute(t));
    }
}

static int save_match(void)
{
    char place[64];
    int state;

    return eidos_ui_save_now(&state, place, (int)sizeof place) != NULL;
}

/* The question and the results are typed texts, said by message.c; "Saving"
 * is not typed, and the answers and the report are said here. */
static void save_poll(int entering)
{
    char place[64];
    int state, answer, percent;
    const void *work = eidos_ui_save_now(&state, place, (int)sizeof place);
    const int fresh = g_save_answer < 0;

    if (work == NULL) {
        return;
    }
    answer = answer_now(work, state);
    if (answer >= 0 && (entering || answer != g_save_answer)) {
        AccLine l;

        acc_line_start(&l);
        acc_part(&l, "%s", ui_game_line(2, 168, answer == 0 ? 8u : 9u));
        acc_position(&l, answer + 1, 2);
        acc_line_say(&l, fresh ? ACC_QUEUE : ACC_NOW);
    }
    if (state >= RS_SAVING && state <= RS_SAVE && (g_save_state < RS_SAVING || entering)) {
        acc_say(ACC_NOW, ui_game_line(3, 0x9E, 4));
        g_save_percent = 0;
    }
    /* The bar.  It often runs through most of its steps within half a second: a step is
     * said at once when the last one is long enough ago, else the newest one is, later. */
    percent = eidos_ui_save_percent();
    if (percent > g_save_beep) {
        acc_progress_beep(percent);
    }
    g_save_beep = percent > 0 ? percent : 0;
    if (percent > g_save_percent && bw_input_frame_number() - g_bar_said >= BAR_GAP) {
        acc_progress_say(percent);
        g_save_percent = percent;
        g_bar_said = bw_input_frame_number();
    }
    g_save_answer = answer;
    g_save_state = state;
}

static void save_leave(void)
{
    g_save_answer = g_save_state = -1;
}

/* The question, then the report beside it. */
static void save_lines(void)
{
    char place[64];
    int state;
    const void *work = eidos_ui_save_now(&state, place, (int)sizeof place);

    if (work != NULL && g_save_answer >= 0) {
        acc_lines_text(acc_message_last());
        report_parts(acc_lines_each(), work, place);
    }
}

const AccScreen acc_screen_save = { "save", save_match, save_poll, save_leave, save_lines };
