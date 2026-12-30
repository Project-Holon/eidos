/*
 * games/bw2/settings_proc.c -- the port's settings screen inside the game: the
 * process that runs in place of the game's Options while the window shows one
 * screen (games/bw2/ov/patch_ov012_event_shortcut_menu.c).
 *
 * Black's is engine/platform/mod_options_proc.c, which also draws the screen
 * on the two DS screens.  Here the interface alone draws it
 * (engine/ui/recipe_settings.c), so the DS screens stay empty, and with two
 * screens OPTIONS is the game's own.  Is the layout changed to two screens on
 * this page, the page closes: it keeps what was set and goes back to the menu.
 * The title menu's SETTINGS opens the same process
 * (games/bw2/ov/patch_ov162_startmenu.c), without the game's own rows.
 */

#include "types.h"

#include "mod_title.h"
#include "settings.h"
#include "settings_ui.h"

struct Proc;

extern int eidos_ui_options_proc_up;    /* engine/ui/recipe_settings.c */

/* arm9: fade.c, bg_sys.c, ui.c, the sounds */
extern void FADE_Start(int screens, int from, int to, int wait);
extern int FADE_IsActive(void);
extern void BG_SYS_DispOn(void);
extern void BG_SYS_ClearMainPlanes(void);
extern void BG_SYS_ClearSubPlanes(void);
extern u32 KEY_GetTrg(void);
extern u32 KEY_GetCont(void);
extern void eidos_ui_sound(u32 seq);
extern void PROCSYS_ReplaceGlobal(u32 overlay, const void *data, void *arg);

#define BOTH 3
#define BLACK 16
#define SE_MOVE   0x548
#define SE_SELECT 0x54C
#define SE_BACK   0x551

enum { STEP_OPEN, STEP_FADE_IN, STEP_RUN, STEP_FADE_OUT };

/* EVENT_FIELD_PROCLINK_CreateConfigParam's block; result 0: back to the menu */
typedef struct ConfigParam {
    u32 result;
} ConfigParam;

static int g_in_game;

/* Opened by the title menu: where it goes back to. */
static int g_title_overlay;
static const void *g_title_proc;

static int one_screen(void)
{
    return eidos_settings_get(EIDOS_OPT_LAYOUT_ARRANGEMENT) == EIDOS_LAYOUT_ONE;
}

int bw_ingame_settings_on(void)
{
    return one_screen();
}

void bw_ingame_settings_begin(void)
{
    g_in_game = 1;
}

void bw_ingame_settings_end(void)
{
    g_in_game = 0;
}

int bw_settings_in_game(void)
{
    return g_in_game;
}

static int settings_init(struct Proc *proc, int *seq, void *param, void *work)
{
    (void)proc; (void)seq; (void)param; (void)work;
    BG_SYS_DispOn();
    BG_SYS_ClearMainPlanes();
    BG_SYS_ClearSubPlanes();
    eidos_ui_options_proc_up = 1;
    eidos_sui_enter();
    return 1;
}

static int settings_main(struct Proc *proc, int *seq, void *param, void *work)
{
    int did;

    (void)proc; (void)param; (void)work;
    switch (*seq) {
    case STEP_OPEN:
        FADE_Start(BOTH, BLACK, 0, 0);
        *seq = STEP_FADE_IN;
        break;
    case STEP_FADE_IN:
        if (FADE_IsActive() == 0) {
            *seq = STEP_RUN;
        }
        break;
    case STEP_RUN:
        did = eidos_sui_input(KEY_GetTrg(), KEY_GetCont());
        if (did & EIDOS_SUI_SFX_MOVE) {
            eidos_ui_sound(SE_MOVE);
        }
        if (did & EIDOS_SUI_SFX_SELECT) {
            eidos_ui_sound(SE_SELECT);
        }
        if (did & EIDOS_SUI_SFX_BACK) {
            eidos_ui_sound(SE_BACK);
        }
        if ((did & EIDOS_SUI_EXIT) != 0 || !one_screen()) {
            FADE_Start(BOTH, 0, BLACK, 0);
            *seq = STEP_FADE_OUT;
        }
        break;
    case STEP_FADE_OUT:
        return FADE_IsActive() == 0;
    }
    return 0;
}

static int settings_exit(struct Proc *proc, int *seq, void *param, void *work)
{
    (void)proc; (void)seq; (void)work;
    eidos_sui_leave();
    eidos_ui_options_proc_up = 0;
    if (param != NULL) {
        ((ConfigParam *)param)->result = 0;
    }
    if (!g_in_game && g_title_proc != NULL) {
        PROCSYS_ReplaceGlobal((u32)g_title_overlay, g_title_proc, NULL);
        g_title_proc = NULL;
    }
    bw_ingame_settings_end();
    return 1;
}

/* mod_title.h: the title menu's row is SETTINGS, not the Wi-Fi settings */
int bw_mod_title_settings_on(void)
{
    return one_screen();
}

/* No network in this program yet: the title's settings have no tab for it. */
int eidos_game_lacks_network(void)
{
    return 1;
}

/* The settings whose work is not in this program yet (docs/bw2.md). */
int eidos_game_lacks_option(int id)
{
    switch (id) {
    case EIDOS_OPT_RENDERER:
    case EIDOS_OPT_FOOTSTEPS:       /* the sounds of the walk: the spoken map is not bound yet (ui/sets/access/no_map.c) */
    case EIDOS_OPT_WALK_SOUNDS:
        return 1;
    }
    return 0;
}

/* Speech: what it reads here, while the map is silent. */
const char *eidos_game_option_help(int id, int line)
{
    if (id != EIDOS_OPT_SPEECH) {
        return NULL;
    }
    return line == 0 ? "Reads menus and battles aloud." : "Walking is silent.";
}

typedef int (*SettingsStep)(struct Proc *proc, int *seq, void *param, void *work);

const void *eidos_opt_proc_table(void)
{
    static const SettingsStep steps[3] = { settings_init, settings_main, settings_exit };

    return steps;
}

const void *bw2_title_settings_proc(int menuOverlay, const void *menuProc)
{
    bw_ingame_settings_end();
    g_title_overlay = menuOverlay;
    g_title_proc = menuProc;
    return eidos_opt_proc_table();
}
