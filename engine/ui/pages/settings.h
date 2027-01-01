/*
 * engine/ui/pages/settings.h -- eidos' own settings as a page a theme draws
 * (theme_pages.h).  The model is the port's (engine/platform/settings_ui.h):
 * the page gets every row of the open tab and shows as many as it has room
 * for, in one column or more.
 *
 * Keys: UP and DOWN go through the rows in their order, LEFT and RIGHT change
 * the chosen one, L and R go to the next tab.
 */
#ifndef EIDOS_UI_PAGES_SETTINGS_H
#define EIDOS_UI_PAGES_SETTINGS_H

#define UI_SETTINGS_TABS 32
#define UI_SETTINGS_VALUES 12

/* What a row sets, for a theme that shows it as a picture. */
enum {
    UI_SET_OTHER,               /* a mod's, or none of these */
    UI_SET_TEXT_SPEED, UI_SET_BATTLE_SCENE, UI_SET_BATTLE_STYLE, UI_SET_GAME_SOUND, UI_SET_SAVE_BEFORE_IR,
    UI_SET_WINDOW_MODE, UI_SET_PIXEL_SCALE, UI_SET_RESOLUTION, UI_SET_OUTLINES, UI_SET_SHADOWS, UI_SET_SHADOW_INTENSITY,
    UI_SET_GPU_DRAWING, UI_SET_RENDERER, UI_SET_FRAME_RATE, UI_SET_VSYNC, UI_SET_ANTIALIASING, UI_SET_FPS,
    UI_SET_LAYOUT, UI_SET_SWAP, UI_SET_GAP, UI_SET_STYLE,
    UI_SET_BUTTON_ICONS, UI_SET_FAST_MODE, UI_SET_FAST_SPEED, UI_SET_FAST_SOUND, UI_SET_TOUCH_BARS,
    UI_SET_VOLUME,
    UI_SET_INSTANT_TEXT, UI_SET_TRANSITIONS, UI_SET_BACKDROP, UI_SET_PLATFORMS, UI_SET_MOVE_COLOURS, UI_SET_EFFECT_COLOURS,
    UI_SET_EV_IV, UI_SET_WEATHER_HAZE,
    UI_SET_SPEECH, UI_SET_FOOTSTEPS, UI_SET_WALK_SOUNDS, UI_SET_PROGRESS,
    UI_SET_UPDATE_CHECK, UI_SET_DISCORD
};

/* What a row is. */
enum {
    UI_SETTING_CHOICE,          /* one of value[]                                  */
    UI_SETTING_NUMBER,          /* `text`, a step at a time                        */
    UI_SETTING_BAR,             /* a number from min to max, shown as a bar        */
    UI_SETTING_KEY,             /* a button's binding: `key` and `pad`             */
    UI_SETTING_TEXT,            /* `text`, typed                                   */
    UI_SETTING_INFO,            /* `text`, only read                               */
    UI_SETTING_HEADING,         /* a title over the rows after it, never chosen    */
    UI_SETTING_ACTION           /* A does it ("Restore defaults")                  */
};

typedef struct UiSettingsValue {
    char label[40];
    const UiImage *picture;     /* a piece of the game with this value, or NULL    */
    UiSpot spot;                /* out: a click sets it                            */
} UiSettingsValue;

typedef struct UiSettingsRow {
    int kind, set;              /* UI_SETTING_*, UI_SET_*                          */
    int sub;                    /* it belongs to the mod above it                  */
    int off;                    /* shown, and does nothing                         */
    int busy;                   /* KEY: it waits for the key; TEXT, NUMBER: it is being typed, the cursor stands behind
                                   the last letter */
    char label[96], text[96];   /* its name; what it is set to in words ("Off", "35%", "None"; busy: "Press a key") */
    int n, at;                  /* CHOICE: its values, the one that is set         */
    UiSettingsValue value[UI_SETTINGS_VALUES];
    int min, max, now;          /* BAR, NUMBER; min = max: the ends are not known  */
    char key[48];               /* KEY: the keyboard's, "": none                   */
    int pad;                    /* KEY: the controller's (padglyph.h), -1: none    */
    const UiImage *icon;        /* a mod's picture, or NULL                        */
    UiSpot spot;                /* out: all of it                                  */
    UiSpot less, more;          /* out: the arrows beside the value                */
    UiSpot bar;                 /* out: BAR: a click or a drag sets it, its left end is min */
} UiSettingsRow;

typedef struct UiSettingsPage {
    UiPageIn in;
    UiPageTop top;              /* title: "SETTINGS"                               */
    int n_tab, tab;             /* the tabs, the one that is open                  */
    int tab_first;              /* out, kept: the first tab the row of tabs shows  */
    const char *tab_label[UI_SETTINGS_TABS];
    const char *tab_owner[UI_SETTINGS_TABS];    /* the mod a tab belongs to, or NULL */
    UiSpot tab_spot[UI_SETTINGS_TABS];          /* out */
    UiSpot tab_before, tab_after;               /* out: the arrows of a longer row of tabs */
    int n_row;
    UiSettingsRow *row;         /* every row of the open tab                       */
    int cur;                    /* the chosen row                                  */
    u32 cur_age;
    int first, show;            /* the first row in view (ui_settings_window keeps it), how many fit */
    int step;                   /* out: the rows of one column, what the wheel moves by; 0: 1 */
    int number, numbers;        /* the chosen row's number and how many there are, headings not counted */
    const char *count;          /* "3 of 6"; hints.right is the same               */
    const char *help_title, *help;              /* of the chosen row               */
    const char *question;       /* "": none.  Else it lies over the page, with     */
    UiAnswers ask;              /* ... its answers                                 */
    UiPageHints hints;
    UiSpot panel;               /* out: as UiSavePage's; w 0: the page covers all  */
} UiSettingsPage;

/* The rows in view: `show` of them fit, in columns of `step`.  Sets m->show,
 * m->step and m->first (a whole column at a time, the chosen row in view). */
void ui_settings_window(UiSettingsPage *m, int show, int step);

#endif /* EIDOS_UI_PAGES_SETTINGS_H */
