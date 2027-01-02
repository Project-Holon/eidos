/*
 * engine/platform/settings_ui/names.c -- the words of the options, their values and their help.
 */

#include "sui.h"
#include "../ui_styles.h"

/* Short button names for the Controls rows (the backend labels are long). */
static const char *const k_button_short[] = {
    "A", "B", "X", "Y", "L", "R", "Start", "Select", "Up", "Down", "Left", "Right"
};

/* Short gamepad control names: the value column is narrow.  Indexes match
 * the backend's EIDOS_PADBIND_BUTTON order (SDL game controller buttons). */
static const char *const k_pad_short[] = {
    "Pad S", "Pad E", "Pad W", "Pad N", "Back", "Guide", "Start", "LS Click",
    "RS Click", "LB", "RB", "DP Up", "DP Down", "DP Left", "DP Right"
};
static const char *const k_axis_pos_short[] = { "LS Right", "LS Down", "RS Right", "RS Down", "LT", "RT" };
static const char *const k_axis_neg_short[] = { "LS Left", "LS Up", "RS Left", "RS Up", "LT -", "RT -" };

/* Help text (bottom screen).  Two lines per option id, then fixed texts. */
const char *const k_sui_option_help[EIDOS_OPT_COUNT][2] = {
    [EIDOS_OPT_DISPLAY_MODE]        = { "", "" },
    [EIDOS_OPT_DISPLAY_PIXEL_SCALE] = { "",
                                        "Auto fills the window." },
    [EIDOS_OPT_DISPLAY_RESOLUTION]  = { "",
                                        "Auto matches the window." },
    [EIDOS_OPT_LAYOUT_ARRANGEMENT]  = { "", "" },
    [EIDOS_OPT_LAYOUT_SWAP]         = { "", "" },
    [EIDOS_OPT_LAYOUT_GAP]          = { "", "" },
    [EIDOS_OPT_SOUND_VOLUME]        = { "", "" },
    [EIDOS_OPT_EXTRAS_INSTANT_TEXT] = { "",
                                        "" },
    [EIDOS_OPT_BATTLE_BACKDROP]     = { "Overworld map or original",
                                        "battle backgrounds." },
    [EIDOS_OPT_BATTLE_PLATFORMS]    = { "Original platforms under Pokemon.",
                                        "" },
    [EIDOS_OPT_MOVE_COLOURS]        = { "Colour move names by type",
                                        "in battle messages." },
    [EIDOS_OPT_EFFECT_COLOURS]      = { "Colour effectiveness messages",
                                        "by the hit's multiplier." },
    [EIDOS_OPT_WEATHER_HAZE]        = { "Fog, sand and snow also dim",
                                        "the Pokemon in battle." },
    [EIDOS_OPT_PAD_ICONS]           = { "Controller icons in hints.",
                                        "Auto matches the controller." },
    [EIDOS_OPT_OUTLINES]            = { "One screen pixel wide.",
                                        "" },
    [EIDOS_OPT_TRANSITIONS]         = { "Seamless skips the fade to black",
                                        "at doors and map changes." },
    [EIDOS_OPT_GPU_2D]              = { "Off renders on the CPU.",
                                        "" },
    [EIDOS_OPT_RENDERER]            = { "Native: Direct3D, Metal or",
                                        "Vulkan. Applies on restart." },
    [EIDOS_OPT_FRAME_RATE]          = { "Display matches your screen.",
                                        "Game speed stays the same." },
    [EIDOS_OPT_VSYNC]               = { "Syncs frames to display.",
                                        "Off can show torn frames." },
    [EIDOS_OPT_UI_THEME]            = { "Applies to one-screen",
                                        "menus and battles." },
    [EIDOS_OPT_WALK_SOUNDS]         = { "With a screen reader: short tones",
                                        "for walls, doors and ledges." },
    [EIDOS_OPT_FOOTSTEPS]           = { "With a screen reader: a sound for each",
                                        "step, by the ground: grass, water..." },
    [EIDOS_OPT_PROGRESS]            = { "With a screen reader: beeps rise",
                                        "as saving goes on." },
    [EIDOS_OPT_AA]                  = { "Smooths the edges of the 3D.", "" },     /* (sui_option_help: a console's) */
    [EIDOS_OPT_FPS]                 = { "The frames shown each second.", "" },
    [EIDOS_OPT_FAST_MODE]           = { "", "" },
    [EIDOS_OPT_FAST_SPEED]          = { "", "" },
    [EIDOS_OPT_TOUCH_BARS]          = { "Height of the top and", "bottom bars." },
    [EIDOS_OPT_FAST_SOUND]          = { "Normal: music and sound play at 1x.",
                                        "Waiting for sounds slows the game to 1x." },
    [EIDOS_OPT_EXTRAS_EV_IV]        = { "Show EV/IV pages and nature",
                                        "stat deltas in Pokemon Summary." },
    [EIDOS_OPT_SPEECH]              = { "Reads the game aloud through",
                                        "a screen reader." },
    [EIDOS_OPT_SHADOWS]             = { "Soft and Sharp cast outdoor shadows",
                                        "that follow the sun and moon." },
    [EIDOS_OPT_SHADOW_INTENSITY]    = { "How dark Soft and Sharp shadows are.", "" },
    [EIDOS_OPT_LIGHT_COLOUR]        = { "Tints battle sprites with the light",
                                        "of the hour: all of it, or half." },
    [EIDOS_OPT_GLOW]                = { "Flames and lamps light up the Pok\xC3\xA9mon",
                                        "that carries them. Clearest at night." },
    [EIDOS_OPT_UPDATE_CHECK]        = { "Shows new eidos versions", "in the main menu." },
    [EIDOS_OPT_DISCORD]             = { "Shows your game on your profile:",
                                        "version, place, badges and battles." },
};

/* Row labels by option id (EIDOS_OPT_*); NULL for hidden options. */
const char *const k_sui_option_labels[EIDOS_OPT_COUNT] = {
    [EIDOS_OPT_DISPLAY_MODE]        = "Window mode",
    [EIDOS_OPT_DISPLAY_PIXEL_SCALE] = "Pixel scale",
    [EIDOS_OPT_DISPLAY_RESOLUTION]  = "3D resolution",
    /* width, height, maximized: hidden, NULL */
    [EIDOS_OPT_LAYOUT_ARRANGEMENT]  = "Screen layout",
    [EIDOS_OPT_LAYOUT_SWAP]         = "Swap screens",
    [EIDOS_OPT_LAYOUT_GAP]          = "Screen gap",
    [EIDOS_OPT_SOUND_VOLUME]        = "Master volume",
    [EIDOS_OPT_MUSIC_VOLUME]        = "Music volume",
    [EIDOS_OPT_CUE_VOLUME]          = "Accessibility cue volume",
    [EIDOS_OPT_MENU_VOLUME]         = "Menu sound volume",
    [EIDOS_OPT_CRY_VOLUME]          = "Pokémon cry volume",
    [EIDOS_OPT_MOVE_VOLUME]         = "Move sound volume",
    [EIDOS_OPT_MUTE_UNFOCUSED]      = "Mute when unfocused",
    [EIDOS_OPT_NAV_DETAIL]           = "Navigation detail",
    [EIDOS_OPT_NAV_GUIDANCE]         = "Navigation guidance",
    [EIDOS_OPT_NAV_DIRECTIONS]       = "Navigation directions",
    [EIDOS_OPT_NAV_HIDE_UNREACHABLE] = "Hide unreachable targets",
    [EIDOS_OPT_EXTRAS_INSTANT_TEXT] = "Instant text",
    [EIDOS_OPT_BATTLE_BACKDROP]     = "Battle backdrop",
    [EIDOS_OPT_BATTLE_PLATFORMS]    = "Battle platforms",
    [EIDOS_OPT_MOVE_COLOURS]        = "Move colours",
    [EIDOS_OPT_EFFECT_COLOURS]      = "Effect colours",
    [EIDOS_OPT_WEATHER_HAZE]        = "Weather haze",
    [EIDOS_OPT_PAD_ICONS]           = "Button icons",
    [EIDOS_OPT_OUTLINES]            = "3D outlines",
    [EIDOS_OPT_SHADOWS]             = "Shadows",
    [EIDOS_OPT_SHADOW_INTENSITY]    = "Shadow intensity",
    [EIDOS_OPT_FRAME_RATE]          = "Frame rate",
    [EIDOS_OPT_LIGHT_COLOUR]        = "Light colour",
    [EIDOS_OPT_GLOW]                = "Glow",
    [EIDOS_OPT_AA]                  = "3D anti-aliasing",
    [EIDOS_OPT_FPS]                 = "FPS counter",
    [EIDOS_OPT_TRANSITIONS]         = "Map transitions",
    [EIDOS_OPT_GPU_2D]              = "GPU drawing",
    [EIDOS_OPT_RENDERER]            = "Renderer",
    [EIDOS_OPT_VSYNC]               = "VSync",
    [EIDOS_OPT_UI_THEME]            = "Interface style",
    [EIDOS_OPT_FAST_MODE]           = "Fast-forward mode",
    [EIDOS_OPT_FAST_SPEED]          = "Fast-forward speed",
    [EIDOS_OPT_TOUCH_BARS]          = "Touch bar size",
    [EIDOS_OPT_FAST_SOUND]          = "Fast-forward sound",
    [EIDOS_OPT_EXTRAS_EV_IV]        = "EV / IV summary",
    [EIDOS_OPT_SPEECH]              = "Speech",
    [EIDOS_OPT_WALK_SOUNDS]         = "Wall and door sounds",
    [EIDOS_OPT_FOOTSTEPS]           = "Footsteps",
    [EIDOS_OPT_PROGRESS]            = "Progress bars",
    [EIDOS_OPT_UPDATE_CHECK]        = "Check for updates",
    [EIDOS_OPT_DISCORD]             = "Discord status",
    /* (the game's own: shown in the game's own words, sui_game_option_text; these are for a program without them) */
    [EIDOS_OPT_GAME_TEXT_SPEED]     = "Text speed",
    [EIDOS_OPT_GAME_BATTLE_SCENE]   = "Battle scene",
    [EIDOS_OPT_GAME_BATTLE_STYLE]   = "Battle style",
    [EIDOS_OPT_GAME_SOUND]          = "Sound",
    [EIDOS_OPT_GAME_BUTTON_MODE]    = "Save before IR",
};

/* The game's own options in the game's own words: the label, the help and the choices of the Options screen's
 * rows (messages of bank 29 of a/0/0/2, as gOptionMenuLabels and gOptionMenuChoices name them), so they are right
 * in every language of the game with no words of the port's.  Read by the one-screen interface's message reader
 * (engine/ui/menus/); with none, the English names above. */
extern int eidos_ui_option_menu_text(unsigned msg, char *out, int n) __attribute__((weak));
static const struct { int label, help, choice[3]; } k_game_opt[5] = {
    { 1, 25, { 10, 11, 12 } },      /* text speed: slow, mid, fast */
    { 2, 26, { 13, 14, 0 } },       /* battle scene: on (0), off (1) */
    { 3, 27, { 15, 16, 0 } },       /* battle style: shift, set */
    { 4, 28, { 17, 18, 0 } },       /* sound: stereo, mono */
    { 7, 31, { 23, 24, 0 } },       /* the fifth row: save (0), no save (1) */
};

/* what: 0 the label, 1 the help, 2 + v the choice of value v, 5 the game's word on a refused value (its message
 * 32, of the fifth row).  1 when the game gave it. */
int sui_game_option_text(int id, int what, char *out, int n)
{
    int k = id - EIDOS_OPT_GAME_TEXT_SPEED, msg;

    if (!eidos_settings_option_is_game(id) || eidos_ui_option_menu_text == NULL || what < 0 || what > 5) {
        return 0;
    }
    msg = what == 0 ? k_game_opt[k].label : what == 1 ? k_game_opt[k].help
        : what == 5 ? 32 : k_game_opt[k].choice[what - 2];
    return msg != 0 && eidos_ui_option_menu_text((unsigned)msg, out, n) && out[0] != '\0';
}

static const ValueName k_value_names[] = {
#define STYLE_ROW(tag, id, name, caps) { EIDOS_OPT_UI_THEME, EIDOS_UI_STYLE_##tag, name },
    EIDOS_UI_STYLES(STYLE_ROW)
#undef STYLE_ROW
    { EIDOS_OPT_RENDERER,            0, "OpenGL" },
    { EIDOS_OPT_RENDERER,            1, "Native" },
    { EIDOS_OPT_VSYNC,               0, "Off" },
    { EIDOS_OPT_VSYNC,               1, "On" },
    { EIDOS_OPT_GPU_2D,              0, "Off" },
    { EIDOS_OPT_GPU_2D,              1, "On" },
    { EIDOS_OPT_DISPLAY_MODE,        0, "Windowed" },
    { EIDOS_OPT_DISPLAY_MODE,        1, "Fullscreen" },
    { EIDOS_OPT_DISPLAY_MODE,        2, "Borderless" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  0, "Stacked" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  1, "Side by side" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  2, "One screen" },
    { EIDOS_OPT_LAYOUT_SWAP,         0, "Off" },
    { EIDOS_OPT_LAYOUT_SWAP,         1, "On" },
    { EIDOS_OPT_EXTRAS_INSTANT_TEXT, 0, "Off" },
    { EIDOS_OPT_EXTRAS_INSTANT_TEXT, 1, "On" },
    { EIDOS_OPT_BATTLE_BACKDROP,     0, "Real map" },
    { EIDOS_OPT_BATTLE_BACKDROP,     1, "Original" },
    { EIDOS_OPT_BATTLE_PLATFORMS,    0, "Off" },
    { EIDOS_OPT_BATTLE_PLATFORMS,    1, "On" },
    { EIDOS_OPT_MOVE_COLOURS,        0, "Off" },
    { EIDOS_OPT_MOVE_COLOURS,        1, "On" },
    { EIDOS_OPT_EFFECT_COLOURS,      0, "Off" },
    { EIDOS_OPT_EFFECT_COLOURS,      1, "On" },
    { EIDOS_OPT_WEATHER_HAZE,        0, "Off" },
    { EIDOS_OPT_WEATHER_HAZE,        1, "On" },
    { EIDOS_OPT_PAD_ICONS,           0, "Auto" },
    { EIDOS_OPT_PAD_ICONS,           1, "Xbox 360" },
    { EIDOS_OPT_PAD_ICONS,           2, "Xbox One" },
    { EIDOS_OPT_PAD_ICONS,           3, "PS3" },
    { EIDOS_OPT_PAD_ICONS,           4, "PS4" },
    { EIDOS_OPT_PAD_ICONS,           5, "PS5" },
    { EIDOS_OPT_PAD_ICONS,           6, "Switch" },
    { EIDOS_OPT_PAD_ICONS,           7, "GameCube" },
    { EIDOS_OPT_PAD_ICONS,           8, "Steam Deck" },
    { EIDOS_OPT_AA,                  0, "Off" },     /* (k_auto_aa_names: a console's) */
    { EIDOS_OPT_AA,                  1, "On" },
    { EIDOS_OPT_FPS,                 0, "Off" },
    { EIDOS_OPT_FPS,                 1, "On" },
    { EIDOS_OPT_OUTLINES,            0, "Off" },
    { EIDOS_OPT_OUTLINES,            1, "Thin" },
    { EIDOS_OPT_SHADOWS,             0, "Soft" },
    { EIDOS_OPT_SHADOWS,             1, "Sharp" },
    { EIDOS_OPT_SHADOWS,             2, "Original" },
    { EIDOS_OPT_SHADOW_INTENSITY,    0, "Light" },
    { EIDOS_OPT_SHADOW_INTENSITY,    1, "Dark" },
    { EIDOS_OPT_FRAME_RATE,          0, "Original" },
    { EIDOS_OPT_FRAME_RATE,          1, "Display" },
    { EIDOS_OPT_LIGHT_COLOUR,        0, "Full colour" },
    { EIDOS_OPT_LIGHT_COLOUR,        1, "Half colour" },
    { EIDOS_OPT_GLOW,                0, "Off" },
    { EIDOS_OPT_GLOW,                1, "Gentle" },
    { EIDOS_OPT_GLOW,                2, "Stronger" },
    { EIDOS_OPT_TRANSITIONS,         0, "Original" },
    { EIDOS_OPT_TRANSITIONS,         1, "Fast" },
    { EIDOS_OPT_TRANSITIONS,         2, "Seamless" },
    { EIDOS_OPT_FAST_MODE,           0, "Hold" },
    { EIDOS_OPT_FAST_MODE,           1, "Toggle" },
    { EIDOS_OPT_FAST_SPEED,          0, "2x" },
    { EIDOS_OPT_FAST_SPEED,          1, "3x" },
    { EIDOS_OPT_FAST_SPEED,          2, "4x" },
    { EIDOS_OPT_FAST_SPEED,          3, "Max" },
    { EIDOS_OPT_FAST_SOUND,          0, "Normal" },
    { EIDOS_OPT_FAST_SOUND,          1, "Sped up" },
    { EIDOS_OPT_TOUCH_BARS,          0, "Normal" },
    { EIDOS_OPT_TOUCH_BARS,          1, "Large" },
    { EIDOS_OPT_EXTRAS_EV_IV,        0, "Off" },
    { EIDOS_OPT_EXTRAS_EV_IV,        1, "On" },
    { EIDOS_OPT_SPEECH,              0, "Off" },
    { EIDOS_OPT_SPEECH,              1, "On" },
    { EIDOS_OPT_WALK_SOUNDS,         0, "Off" },
    { EIDOS_OPT_WALK_SOUNDS,         1, "On" },
    { EIDOS_OPT_MUTE_UNFOCUSED,      0, "Off" },
    { EIDOS_OPT_MUTE_UNFOCUSED,      1, "On" },
    { EIDOS_OPT_NAV_DETAIL,           0, "Brief" },
    { EIDOS_OPT_NAV_DETAIL,           1, "Detailed" },
    { EIDOS_OPT_NAV_GUIDANCE,         0, "Step by step" },
    { EIDOS_OPT_NAV_GUIDANCE,         1, "Full route" },
    { EIDOS_OPT_NAV_GUIDANCE,         2, "On demand" },
    { EIDOS_OPT_NAV_HIDE_UNREACHABLE,  0, "Off" },
    { EIDOS_OPT_NAV_HIDE_UNREACHABLE,  1, "On" },
    { EIDOS_OPT_NAV_DIRECTIONS,       0, "Up, down, left, right" },
    { EIDOS_OPT_NAV_DIRECTIONS,       1, "Cardinal" },
    { EIDOS_OPT_FOOTSTEPS,           0, "Off" },
    { EIDOS_OPT_FOOTSTEPS,           1, "On" },
    { EIDOS_OPT_PROGRESS,            0, "Speech" },
    { EIDOS_OPT_PROGRESS,            1, "Beeps" },
    { EIDOS_OPT_PROGRESS,            2, "Speech and beeps" },
    { EIDOS_OPT_PROGRESS,            3, "Off" },
    { EIDOS_OPT_UPDATE_CHECK,        0, "Off" },
    { EIDOS_OPT_UPDATE_CHECK,        1, "On" },
    { EIDOS_OPT_DISCORD,             0, "Off" },
    { EIDOS_OPT_DISCORD,             1, "On" },
    { EIDOS_OPT_DISCORD,             2, "On, with name" },
};

/* Short names for the side-by-side choices (a choice has about 48 pixels). */
static const ValueName k_choice_names[] = {
    { EIDOS_OPT_DISCORD,             2, "+ Name" },
    { EIDOS_OPT_DISPLAY_MODE,        0, "Window" },
    { EIDOS_OPT_DISPLAY_MODE,        1, "Full" },
    { EIDOS_OPT_DISPLAY_MODE,        2, "Border" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  0, "Stacked" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  1, "Wide" },
    { EIDOS_OPT_LAYOUT_ARRANGEMENT,  2, "One" },
};

#define COUNT_OF(a) ((int)(sizeof (a) / sizeof (a)[0]))

static const char *name_in(const ValueName *t, int count, int id, int index)
{
    int i;

    for (i = 0; i < count; i++) {
        if (t[i].id == id && t[i].index == index) {
            return t[i].text;
        }
    }
    return NULL;
}

/* An option's help, two lines. */
const char *const *sui_option_help(int id)
{
    static const char *const k_auto_aa[2] = { "Auto: not in real-map battles.", "Always makes those slower." };

    return id == EIDOS_OPT_AA && eidos_settings_aa_auto() ? k_auto_aa : k_sui_option_help[id];
}

/* A choice's value in words, and its short name side by side; NULL: it has none. */
const char *sui_value_name(int id, int index)
{
    static const char *const k_auto_aa_names[] = { "Auto", "Always", "Never" };

    if (id == EIDOS_OPT_AA && eidos_settings_aa_auto()) {
        return index >= 0 && index < COUNT_OF(k_auto_aa_names) ? k_auto_aa_names[index] : NULL;
    }
    return name_in(k_value_names, COUNT_OF(k_value_names), id, index);
}

const char *sui_choice_name(int id, int index)
{
    return name_in(k_choice_names, COUNT_OF(k_choice_names), id, index);
}

/* A DS button's short name, and a gamepad control's (EIDOS_PADBIND_*); NULL: it has none. */
const char *sui_button_short(int index)
{
    return index >= 0 && index < COUNT_OF(k_button_short) ? k_button_short[index] : NULL;
}

const char *sui_pad_short(int kind, int index)
{
    if (kind == EIDOS_PADBIND_BUTTON) {
        return index >= 0 && index < COUNT_OF(k_pad_short) ? k_pad_short[index] : NULL;
    }
    if (index < 0 || index >= COUNT_OF(k_axis_pos_short)) {
        return NULL;
    }
    return kind == EIDOS_PADBIND_AXIS_POS ? k_axis_pos_short[index] : k_axis_neg_short[index];
}
