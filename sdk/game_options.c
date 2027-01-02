/*
 * sdk/game_options.c -- the game's own five options, for the port's settings
 * screen (its Game tab, shown when the screen is opened from inside the game:
 * docs/archive/settings-design.md).
 *
 * The options live in the save: the Config block of the system data
 * (src/game/arm9/config.c), which the game's Options screen reads when it
 * opens and writes at every change (src/game/ov068/option_menu.c,
 * OPTION_MENU_InitSettings and OPTION_MENU_WriteSettings).  This file does the
 * same through the game's own accessors, one option at a time, and applies what
 * that screen applies besides: the sound output when the sound option changes
 * (OPTION_MENU_ApplySoundMode).  Nothing of it is in settings.ini.
 *
 * `which`: 0 text speed (0 slow, 1 mid, 2 fast), 1 battle scene (0 on, 1 off),
 * 2 battle style (0 shift, 1 set), 3 sound (0 stereo, 1 mono), 4 the game's
 * fifth row ("Save before IR": 0 save, 1 no save).  The values are the rows'
 * choices in the order the game's screen lists them (gOptionMenuChoices); the
 * fifth row's word in the save, the button mode, is 1 for its first choice and
 * 0 for its second.
 *
 * bw_game_option_set answers 0 when the value was written, -1 with no game or
 * no such option, and BW_GAME_OPTION_REFUSED (-2) when the game's own screen
 * refuses the value.
 *
 * The game's functions are weak: a program without the game (a test) has no
 * options to show, and the getters answer -1.
 */

#include "types.h"

#define GAME_FN __attribute__((weak))

struct SaveControl;
struct Config;

extern struct SaveControl *SAVE_CONTROL_Get(void) GAME_FN;
extern struct Config *SYSTEM_DATA_GetConfig(struct SaveControl *saveControl) GAME_FN;
extern unsigned int CONFIG_GetTextSpeed(const struct Config *config) GAME_FN;
extern void CONFIG_SetTextSpeed(struct Config *config, unsigned int value) GAME_FN;
extern unsigned int CONFIG_GetSoundMode(const struct Config *config) GAME_FN;
extern void CONFIG_SetSoundMode(struct Config *config, unsigned int value) GAME_FN;
extern unsigned int CONFIG_GetBattleScene(const struct Config *config) GAME_FN;
extern void CONFIG_SetBattleScene(struct Config *config, unsigned int value) GAME_FN;
extern unsigned int CONFIG_GetBattleStyle(const struct Config *config) GAME_FN;
extern void CONFIG_SetBattleStyle(struct Config *config, unsigned int value) GAME_FN;
extern int CONFIG_GetButtonMode(const struct Config *config) GAME_FN;
extern void CONFIG_SetButtonMode(struct Config *config, unsigned int value) GAME_FN;
extern void GFL_USE_SetStereoOutput(u32 stereo) GAME_FN;
extern int SAVE_CONTROL_WouldOverwriteSave(struct SaveControl *saveControl) GAME_FN;

/* bw_game_option_set's answer when the game itself refuses the value (the settings screen then says why in the
 * game's words: engine/platform/settings.h, EIDOS_SETTINGS_REFUSED) */
#define BW_GAME_OPTION_REFUSED (-2)

int bw_game_option_get(int which);
int bw_game_option_set(int which, int value);

static struct Config *config(void)
{
    struct SaveControl *save;

    if (SAVE_CONTROL_Get == NULL || SYSTEM_DATA_GetConfig == NULL || CONFIG_GetTextSpeed == NULL
        || CONFIG_SetTextSpeed == NULL || CONFIG_GetSoundMode == NULL || CONFIG_SetSoundMode == NULL
        || CONFIG_GetBattleScene == NULL || CONFIG_SetBattleScene == NULL || CONFIG_GetBattleStyle == NULL
        || CONFIG_SetBattleStyle == NULL || CONFIG_GetButtonMode == NULL || CONFIG_SetButtonMode == NULL) {
        return NULL;
    }
    save = SAVE_CONTROL_Get();
    return save != NULL ? SYSTEM_DATA_GetConfig(save) : NULL;
}

int bw_game_option_get(int which)
{
    const struct Config *c = config();

    if (c == NULL) {
        return -1;
    }
    switch (which) {
    case 0: return (int)CONFIG_GetTextSpeed(c);
    case 1: return (int)CONFIG_GetBattleScene(c);
    case 2: return (int)CONFIG_GetBattleStyle(c);
    case 3: return (int)CONFIG_GetSoundMode(c);
    case 4: return CONFIG_GetButtonMode(c) == 0 ? 1 : 0;
    }
    return -1;
}

int bw_game_option_set(int which, int value)
{
    struct Config *c = config();

    if (c == NULL || value < 0) {
        return -1;
    }
    switch (which) {
    case 0:
        CONFIG_SetTextSpeed(c, (unsigned int)value);
        return 0;
    case 1:
        CONFIG_SetBattleScene(c, (unsigned int)value);
        return 0;
    case 2:
        CONFIG_SetBattleStyle(c, (unsigned int)value);
        return 0;
    case 3:
        CONFIG_SetSoundMode(c, (unsigned int)value);
        if (GFL_USE_SetStereoOutput != NULL) {
            GFL_USE_SetStereoOutput(value == 0 ? 1u : 0u);      /* (OPTION_MENU_ApplySoundMode) */
        }
        return 0;
    case 4:
        /* The game's screen refuses "no save" on a new game that would overwrite an older save: it prints its
         * message 32 and puts the row back on "save" (OPTION_MENU_StateMain, state 0 to 1). */
        if (value != 0 && SAVE_CONTROL_WouldOverwriteSave != NULL
            && SAVE_CONTROL_WouldOverwriteSave(SAVE_CONTROL_Get()) != 0) {
            CONFIG_SetButtonMode(c, 1u);
            return BW_GAME_OPTION_REFUSED;
        }
        CONFIG_SetButtonMode(c, value == 0 ? 1u : 0u);
        return 0;
    }
    return -1;
}
