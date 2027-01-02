/*
 * engine/platform/settings.h -- the port's settings: a model, a file, and
 * the functions that apply a value to the running platform at once.
 *
 * One model, owned here, for the whole process.  A settings screen reads it
 * through the option table and the binding getters, changes it with the
 * setters (each applies immediately to the platform attached with
 * eidos_settings_attach), and ends with commit (save the file, remember this
 * state) or revert (go back to the last committed state).
 *
 * Start-up order:
 *
 *     eidos_settings_load();                       settings.ini, or defaults
 *     eidos_settings_parse_arg(...) per argument   command-line overrides
 *     eidos_settings_fill_config(&cfg);            window size, mode, layout
 *     eidos_platform_init(&plat, &cfg);
 *     eidos_settings_attach(plat);                 applies everything
 *     ...
 *     eidos_settings_detach(); eidos_platform_quit(plat);
 *
 * Options.  Every option is one row of a table (eidos_settings_option) with a
 * group, a name, a kind, a range and a default, so a screen can be built by
 * walking the table and a new option is one more row.  Values are ints: a
 * CHOICE is an index into its names, an INT is a number in [min, max].
 *
 *     Display   mode (windowed / fullscreen / borderless), pixel scale
 *               (auto: the picture fills the window with sharp pixels; or
 *               exactly 1x..10x), 3D resolution (auto: as many 3D pixels as
 *               the window shows; or 1x..6x, the 3D frame being 256N x 192N
 *               per screen).  Hidden rows width/height remember the window
 *               size.
 *
 * The picture always fills the window (or the screen), aspect preserved; the
 * window is freely resizable and its size is remembered (settings.ini is
 * written at exit when only the size changed).  The renderer asks
 * eidos_settings_internal_scale() each frame for N, produces 256N x 192N
 * frames and gives N to eidos_platform_present_n; "auto" is the smallest N
 * whose frame covers the destination rectangle, re-evaluated on resize.
 *     Layout    arrangement (vertical / horizontal / one), swap_screens, gap
 *     Sound     volume (0..100 percent, 50 by default: the game is loud)
 *     Extras    instant_text (off / on): every page of a message shows at
 *               once, whatever the game's text speed; the wait for a
 *               button at the end of a page is the game's, unchanged
 *
 * Key bindings.  Every DS button has EIDOS_BIND_SLOTS keyboard slots and as
 * many gamepad slots.  A slot is empty (0 / kind -1) or one control.
 * Conflict rule: binding a control that another slot already holds MOVES it:
 * the old slot is cleared.  A control is never bound twice, so one key never
 * presses two buttons.  Escape and F12 belong to the platform layer and
 * cannot be bound; Alt+Enter toggles borderless fullscreen.
 *
 * The file is <home>/settings.ini, beside config.txt (the EIDOS_SETTINGS
 * environment variable names another file).  It is plain text, [section] and
 * key = value, # or ; at the start of a line for comments.  Unknown keys and
 * bad values are reported on stderr and ignored.  Keys are written by name
 * ("Z", "Right Shift"); a list is separated with '|'.  Command-line
 * overrides apply to the run but are never written back unless the player
 * changes that option in the screen.
 */

#ifndef EIDOS_ENGINE_SETTINGS_H
#define EIDOS_ENGINE_SETTINGS_H

#include <stddef.h>

#include "platform.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ------------------------------------------------------------------ */
/* Options                                                             */
/* ------------------------------------------------------------------ */

enum {
    EIDOS_OPT_DISPLAY_MODE = 0,
    EIDOS_OPT_DISPLAY_PIXEL_SCALE,  /* 0 = auto, else 1..EIDOS_PIXEL_SCALE_MAX */
    EIDOS_OPT_DISPLAY_RESOLUTION,   /* the 3D: 0 = auto, else
                                       1..EIDOS_RESOLUTION_MAX              */
    EIDOS_OPT_DISPLAY_WIDTH,        /* hidden: remembered window size     */
    EIDOS_OPT_DISPLAY_HEIGHT,       /* hidden; 0 = 1x the layout          */
    EIDOS_OPT_DISPLAY_MAXIMIZED,    /* hidden: the window was maximized   */
    EIDOS_OPT_LAYOUT_ARRANGEMENT,
    EIDOS_OPT_LAYOUT_SWAP,
    EIDOS_OPT_LAYOUT_GAP,
    EIDOS_OPT_SOUND_VOLUME,
    EIDOS_OPT_EXTRAS_INSTANT_TEXT,  /* 0 off, 1 on: a message page shows
                                       at once (engine/platform/text_instant.c) */
    EIDOS_OPT_BATTLE_BACKDROP,      /* 0 real map, 1 original: the one-screen
                                       battle scenery (sdk/battle_view.c)  */
    EIDOS_OPT_BATTLE_PLATFORMS,     /* 0 off, 1 on: the game's two stages  */
    EIDOS_OPT_MOVE_COLOURS,         /* 0 off, 1 on: move names in battle
                                       messages take their type colour     */
    EIDOS_OPT_PAD_ICONS,            /* the gamepad's button icons: 0 the pad
                                       in use, else ui_pad family + 1    */
    EIDOS_OPT_OUTLINES,             /* the 3D's outlines: 0 off (the
                                       default), 1 thin (one window pixel) */
    EIDOS_OPT_TRANSITIONS,          /* doors and map changes: 0 the game's
                                       own, 1 fast, 2 seamless
                                       (sdk/field_fade.c)                  */
    EIDOS_OPT_GPU_2D,               /* the 2D screens composed by the GPU:
                                       0 off (the CPU), 1 on (the default;
                                       docs/gpu-2d.md)                     */
    EIDOS_OPT_RENDERER,             /* the graphics API, at the next start:
                                       0 OpenGL (the default), 1 native
                                       (SDL's GPU: Direct3D 12, Metal or
                                       Vulkan; docs/graphics-backends.md)  */
    EIDOS_OPT_VSYNC,                /* 1 (the default): on a 60 Hz display
                                       the game runs at the display's rate
                                       and each frame waits for its vblank;
                                       0 the DS's 59.83 Hz by the clock    */
    EIDOS_OPT_UI_THEME,             /* the one-screen interface's style
                                       (engine/ui/theme.h): 0 Kosmos (the
                                       default), 1 Plasma, 2 Harmonia, and
                                       the game's own (ui_styles.h)        */
    EIDOS_OPT_WEATHER_HAZE,         /* 0 off (the default), 1 on: in a
                                       real-map battle under a weather with
                                       fog, the Pokemon and the trainers
                                       take the fog too (sdk/battle_view.c) */
    EIDOS_OPT_FAST_MODE,            /* fast forward's control: 0 hold (the
                                       default), 1 toggle: on from one press
                                       to the next (platform.h)            */
    EIDOS_OPT_FAST_SPEED,           /* fast forward's speed: 0 twice (the
                                       default), 1 three times, 2 four
                                       times, 3 as fast as the host can    */
    EIDOS_OPT_FAST_SOUND,           /* fast forward's sound: 0 normal (the
                                       default): the sound plays at its own
                                       speed, and the game's waits on a
                                       sound take their real time; 1 sped
                                       up: the sound moves with the game,
                                       and what the device cannot play in
                                       real time is dropped
                                       (engine/boot/audio.c)              */
    EIDOS_OPT_BATTLE_PREPARE,       /* hidden: the title menu's question about the
                                       battle models (engine/ui/title/):
                                       0 not asked yet, 1 prepared, 2 skipped */
    EIDOS_OPT_EFFECT_COLOURS,       /* 0 off, 1 on: a battle's "super
                                       effective" and "not very effective"
                                       messages take a colour for the hit's
                                       multiplier (engine/ui/battle/) */
    EIDOS_OPT_SHADOWS,              /* the shadows outdoors: 0 soft (the
                                       default) and 1 sharp, cast by the sun
                                       and the moon, 2 the game's own painted
                                       ones (sdk/field_sun.c), the default
                                       with EIDOS_LIGHT_SHADOWS (the Switch) */
    EIDOS_OPT_SHADOW_INTENSITY,     /* how dark the soft and the sharp ones
                                       are, in the field and in a battle:
                                       0 light (the default), 1 dark       */
    EIDOS_OPT_FRAME_RATE,           /* 0 original: the field's
                                       picture changes 30 times a second, as
                                       on the DS; 1 display (the default): a picture for
                                       each refresh (docs/frame-rate.md)   */
    EIDOS_OPT_LIGHT_COLOUR,         /* how much of the hour's colour the
                                       sprites of a battle take from the real
                                       map: 0 full (the default), 1 half
                                       (docs/sprite-shading.md)            */
    EIDOS_OPT_GLOW,                 /* the light a Pokemon's own flames and
                                       lamps throw on it in a battle: 0 off,
                                       1 gentle, 2 stronger (the default)
                                       (docs/sprite-shading.md)            */
    EIDOS_OPT_AA,                   /* the 3D's edge anti-aliasing.  On a
                                       console whose GPU has no time for it in
                                       a battle on the real map
                                       (eidos_settings_aa_auto): 0 auto (the
                                       default: not there), 1 always, 2 never.
                                       Elsewhere 0 off, 1 on (the default).
                                       Ask eidos_settings_aa               */
    EIDOS_OPT_FPS,                  /* the pictures shown a second, in the
                                       corner: 0 off (the default), 1 on   */
    EIDOS_OPT_EXTRAS_EV_IV,         /* 0 off, 1 on: EV/IV pages and nature
                                       stat/delta indicators in Summary */
    EIDOS_OPT_SPEECH,               /* 1: the game speaks through the player's
                                       screen reader (engine/access/); 0 (the
                                       default) not: see
                                       eidos_settings_speech_from          */
    EIDOS_OPT_WALK_SOUNDS,          /* with a screen reader, walls, doors and
                                       ledges beside the player: 0 in words,
                                       1 short tones (the default;
                                       engine/access/nav_tone.c)           */
    EIDOS_OPT_FOOTSTEPS,            /* with a screen reader, a sound for each step:
                                       0 off, 1 on (the default)           */
    EIDOS_OPT_PROGRESS,             /* with a screen reader, how a progress bar is
                                       told: 0 speech (the default), 1 beeps
                                       that rise, 2 both, 3 not            */
    EIDOS_OPT_TOUCH_BARS,           /* 0 normal (the default), 1 large: the top
                                       and bottom bars a little taller, easier
                                       to tap */
    EIDOS_OPT_UPDATE_CHECK,         /* 0 off, 1 on (the default): a game no
                                       launcher manages asks once a run
                                       whether a newer eidos is out
                                       (sdk/update_check.h)                */
    EIDOS_OPT_DISCORD,              /* the status in Discord: 0 off, 1 on (the
                                       default), 2 on, with the player's name
                                       (engine/boot/discord.c)             */
    EIDOS_OPT_MOVE_EFFECT,          /* 0 off (the default), 1 on: show type
                                       effectiveness badges on battle move
                                       buttons (engine/ui/battle/move.c) */
    /* The game's own five options (the Game tab of the settings opened from
     * inside the game).  They are the save's, not settings.ini's: the model
     * holds no value for them, eidos_settings_get and _set go to the save's
     * Config block (sdk/game_options.c), and they are neither saved nor
     * loaded here.  Their values are the game's (gOptionMenuChoices). */
    EIDOS_OPT_GAME_TEXT_SPEED,      /* 0 slow, 1 mid, 2 fast               */
    EIDOS_OPT_GAME_BATTLE_SCENE,    /* 0 on, 1 off                         */
    EIDOS_OPT_GAME_BATTLE_STYLE,    /* 0 shift, 1 set                      */
    EIDOS_OPT_GAME_SOUND,           /* 0 stereo, 1 mono                    */
    EIDOS_OPT_GAME_BUTTON_MODE,     /* the game's fifth row ("Save before
                                       IR"), in the row's order: 0 save,
                                       1 no save                           */
    EIDOS_OPT_MUSIC_VOLUME,
    EIDOS_OPT_CUE_VOLUME,
    EIDOS_OPT_MENU_VOLUME,
    EIDOS_OPT_CRY_VOLUME,
    EIDOS_OPT_MOVE_VOLUME,
    EIDOS_OPT_MUTE_UNFOCUSED,
    EIDOS_OPT_NAV_DETAIL,
    EIDOS_OPT_NAV_GUIDANCE,
    EIDOS_OPT_NAV_DIRECTIONS,
    EIDOS_OPT_NAV_HIDE_UNREACHABLE,
    EIDOS_OPT_COUNT
};

enum {
    EIDOS_GUIDANCE_STEP,
    EIDOS_GUIDANCE_FULL,
    EIDOS_GUIDANCE_ON_DEMAND
};

/* 1 for one of the game's own options (EIDOS_OPT_GAME_*). */
int eidos_settings_option_is_game(int id);

/* eidos_settings_set's answer when the game itself refuses the value of one of
 * its own options ("no save" before IR on a new game that would overwrite an
 * older save: sdk/game_options.c). */
#define EIDOS_SETTINGS_REFUSED (-2)

/* EIDOS_OPT_DISCORD */
#define EIDOS_DISCORD_NAME 2

/* EIDOS_OPT_SHADOWS */
#define EIDOS_SHADOWS_SOFT     0
#define EIDOS_SHADOWS_SHARP    1
#define EIDOS_SHADOWS_ORIGINAL 2

#define EIDOS_OPTKIND_CHOICE 0   /* value indexes `choices`; all of them shown */
#define EIDOS_OPTKIND_INT    1   /* value in [min, max], adjusted by `step`    */

typedef struct EidosOption {
    const char *group;           /* "Display", "Layout", "Sound" (ASCII)     */
    const char *key;             /* ini key and stable id: "scale"           */
    const char *label;           /* for the screen: "Window scale"           */
    int kind;
    int min, max, step, def;
    const char *const *choices;  /* CHOICE: max + 1 lowercase names          */
    const char *unit;            /* INT: "x", "%", "px"; "" for none         */
    int hidden;                  /* non-zero: kept in the file, not shown    */
    const char *zero_name;       /* INT: text for the value 0 ("fit"), or NULL */
} EidosOption;

int eidos_settings_option_count(void);
/* NULL when out of range. */
const EidosOption *eidos_settings_option(int id);
int eidos_settings_get(int id);
/* Whether a frame's edges are anti-aliased by the player's choice (EIDOS_OPT_AA); backdrop: a battle on the real map.
 * _auto: this console has the three choices, the others two. */
int eidos_settings_aa(int backdrop);
int eidos_settings_aa_auto(void);
/* Clamp to the range, apply to the platform now.  0 on success, -1 when the
 * host refused the change (the value is left as it was). */
int eidos_settings_set(int id, int value);
/* Whether the player has chosen an interface style (EIDOS_OPT_UI_THEME was
 * in the file, or was set since): until then the title menu asks. */
int eidos_settings_style_chosen(void);
/* Who gave EIDOS_OPT_SPEECH its value: nobody yet (engine/access/speech.c then
 * looks whether a screen reader runs), the player in the settings or their
 * file, or the command line for this run (--speech, the launcher's switch). */
enum { EIDOS_SPEECH_OPEN, EIDOS_SPEECH_CHOSEN, EIDOS_SPEECH_TOLD };
int eidos_settings_speech_from(void);
/* A screen reader runs: speech is on as long as nobody chose, and the file
 * does not say so. */
void eidos_settings_speech_found(void);
/* The value as text for the screen: a choice's name or "3x", "80%". */
const char *eidos_settings_value_text(int id, char *buf, size_t n);

/* Undo every uncommitted change (options and bindings), applying it. */
void eidos_settings_revert(void);
/* All options and bindings to their defaults, applied, not yet committed. */
void eidos_settings_defaults(void);
/* Non-zero when the model differs from the last committed state. */
int  eidos_settings_dirty(void);
/* Save the file atomically and make this state the one revert returns to.
 * 0 on success; -1 when it could not be written (the model is kept). */
int  eidos_settings_commit(void);

/* ------------------------------------------------------------------ */
/* The network settings                                                */
/* ------------------------------------------------------------------ */

/*
 * The relay the peer sessions reach, the port it listens on, the port the
 * external control listens on (0 is off), and the name the player is
 * known by.  They are the port's own: the network service reads them from
 * the port's calls (sdk/mod_net.h), and the port hands them over at its
 * start-up.
 */
const char *eidos_settings_net_relay(void);
void        eidos_settings_net_set_relay(const char *host);
int         eidos_settings_net_relay_port(void);
void        eidos_settings_net_set_relay_port(int port);
int         eidos_settings_net_control_port(void);
void        eidos_settings_net_set_control_port(int port);
const char *eidos_settings_net_name(void);
void        eidos_settings_net_set_name(const char *name);
#define AVATAR_SETTINGS 6            /* (avatar.h's AVATAR_LOOK_BYTES) */
/* The player's look ([avatar], engine/avatar/avatar.h): body (0 Hilbert,
 * 1 Hilda), then the hair, accent, trousers, skin and visor choices (0: the
 * game's own). */
void        eidos_settings_avatar(int out[AVATAR_SETTINGS]);
void        eidos_settings_avatar_set(const int v[AVATAR_SETTINGS]);
/* The relay sessions use: the player's own, else the build's public relay
 * (EIDOS_DEFAULT_RELAY); "" when there is neither. */
const char *eidos_settings_net_relay_in_use(void);
/* Text onto the system clipboard (the lobby's code).  0, or -1. */
int         eidos_settings_clipboard_set(const char *text);
/* The system clipboard's text into `out`, cut to fit.  0, or -1 when it
 * holds no text. */
int         eidos_settings_clipboard_get(char *out, int n);
/* 1 when the system has a clipboard other programs share: not on a console
 * (the Switch's SDL gives back "", the Vita's keeps text inside the game),
 * so the multiplayer screens show no Copy or Paste there. */
int         eidos_settings_has_clipboard(void);

/* The two text settings are edited a character at a time: the screen calls
 * the begin, then a key for every stroke, and either keeps the value
 * (Enter) or drops it (Escape). */
void        eidos_settings_net_relay_text_begin(void);
void        eidos_settings_net_name_text_begin(void);
int         eidos_settings_net_text_editing(void);
/* A port typed as digits (control 0: the relay's, 1: the control's); the
 * digits typed so far, or NULL when that port is not being typed. */
void        eidos_settings_net_port_text_begin(int control);
const char *eidos_settings_net_port_text(int control);
int         eidos_settings_net_text_key(int scancode);
void        eidos_settings_net_text_cancel(void);

/* The network settings on their own: the defaults, the undo of an
 * uncommitted change, and whether they differ from the committed state. */
void        eidos_settings_net_defaults(void);
void        eidos_settings_net_revert(void);
int         eidos_settings_net_dirty(void);

/* The character a host key stands for, or 0 when it stands for none. */
int         eidos_settings_scancode_char(int scancode);

/* ------------------------------------------------------------------ */
/* The input injection's limit                                         */
/* ------------------------------------------------------------------ */

/*
 * The longest press the port's input injection allows, in frames.  The
 * port's own ceiling is a minute at the DS's 60 fps; the player may lower
 * it, and 0 turns the injection off.  The setting lives in the file's
 * [input] section (max_press).
 */
int         eidos_settings_input_inject_max(void);
void        eidos_settings_input_set_inject_max(int frames);
void        eidos_settings_input_defaults(void);

/* ------------------------------------------------------------------ */
/* The run-status panel                                                */
/* ------------------------------------------------------------------ */

/*
 * Whether the port shows the run-status panel.  A hidden panel takes no
 * space at all, so the window's arrangement follows the player's choice.
 * The setting lives in the file's [panel] section (visible = on|off).
 */
int         eidos_settings_panel_visible(void);
void        eidos_settings_panel_set_visible(int visible);
void        eidos_settings_panel_revert(void);

/* ------------------------------------------------------------------ */
/* The peer session                                                    */
/* ------------------------------------------------------------------ */

/*
 * The session's code: the code the relay handed out when the player
 * hosted a session, and the code the player types to join one.  It is a
 * setting of the port's own, so it is read, changed, reverted and
 * committed with the rest, and the file keeps it ([session], code).
 */
const char *eidos_settings_session_code(void);
void        eidos_settings_session_set_code(const char *code);
void        eidos_settings_session_code_text_begin(void);
/* The code the player is typing, which is not the code in force: hosting a
 * session must not overwrite what the player typed to join one.  The file
 * keeps it ([session], join_code). */
const char *eidos_settings_session_join_code(void);
void        eidos_settings_session_set_join_code(const char *code);
void        eidos_settings_session_join_code_text_begin(void);
void        eidos_settings_session_defaults(void);
void        eidos_settings_session_revert(void);
int         eidos_settings_session_dirty(void);

/* ------------------------------------------------------------------ */
/* Key bindings                                                        */
/* ------------------------------------------------------------------ */

#define EIDOS_BIND_SLOTS 4

typedef struct EidosButtonInfo {
    u32 mask;                    /* EIDOS_PAD_*                              */
    const char *key;             /* ini key: "a", "start"                    */
    const char *label;           /* "A", "Start", "D-Pad Up"                 */
} EidosButtonInfo;

/* 1: "Speech commands" is on nothing, and the left trigger does it (eidos_platform_speech_trigger). */
int eidos_settings_speech_trigger(void);
/* Controllers the player set up by ear, each a mapping of SDL's kind (engine/access/
 * pad_learn.c); "" past the last.  One more, in place of an older one of the same make. */
#define EIDOS_CONTROLLERS 4
const char *eidos_settings_controller(int i);
void eidos_settings_controller_add(const char *mapping);
/* 1: button `b` is the one that holds the speech commands, and what was
 * pressed for it is the game's A, B or a direction, which nobody can do without. */
int  eidos_settings_speech_takes_needed(int b, int is_key, const EidosCaptured *c);
/* 1: button `b` is that one and Delete or Backspace was pressed for it: it is on nothing
 * now, and the game has back what was taken from it. */
int  eidos_settings_speech_cleared(int b, const EidosCaptured *c);
int eidos_settings_pads(void);                      /* the gamepads plugged in                  */
int eidos_settings_button_count(void);              /* the twelve DS buttons, then fast forward's control */
const EidosButtonInfo *eidos_settings_button(int index);

/* Keyboard.  scancode 0 is an empty slot. */
int  eidos_settings_get_key(int button, int slot);
/* slot -1: the first empty slot (the last one when none is).  scancode 0
 * clears the slot.  Moves the key from any slot that holds it.  0 on
 * success, -1 bad button/slot, -2 reserved key. */
int  eidos_settings_set_key(int button, int slot, int scancode);

/* Gamepad.  kind is EIDOS_PADBIND_*, or -1 for an empty slot. */
int  eidos_settings_get_pad(int button, int slot, int *kind, int *index);
int  eidos_settings_set_pad(int button, int slot, int kind, int index);
/* Non-zero once the player has bound the pad ([pad] custom = 1): the shipped
 * A/B swap for pads that confirm with the bottom button is off from then on,
 * until the bindings are reset. */
int  eidos_settings_pad_custom(void);

/* Bindings (keyboard and gamepad) back to the defaults, applied. */
void eidos_settings_reset_bindings(void);
void eidos_settings_reset_speech_binds(void);     /* "Speech commands" alone */

/* ASCII names for display.  Always NUL-terminated in buf. */
const char *eidos_scancode_name(int scancode, char *buf, size_t n);
const char *eidos_pad_control_name(int kind, int index, char *buf, size_t n);

/* Capture the next control pressed (forwards to the attached platform;
 * see eidos_platform_capture_*).  Typical use: begin on "press a key for A",
 * poll once a frame; on KEY call eidos_settings_set_key(button, slot, sc).
 * While armed the game receives no input and Escape cancels. */
void eidos_settings_capture_begin(void);
void eidos_settings_capture_cancel(void);
int  eidos_settings_capture_poll(EidosCaptured *out);

/* A test's key of the PC's keyboard by its SDL scancode name (the UI
 * script's `pckey`: eidos_platform_test_key).  -1: no such name. */
int  eidos_settings_test_key(const char *name);

/* The buttons the platform's keyboard and pads hold now (0 without a
 * platform).  The game sees them a frame later. */
u32  eidos_settings_host_buttons(void);

/* ------------------------------------------------------------------ */
/* Start-up and the platform                                           */
/* ------------------------------------------------------------------ */

/* Where the file is (the path last used).  eidos_settings_set_path names a
 * different file, for tests and for a launcher; NULL restores the default. */
const char *eidos_settings_path(void);
void eidos_settings_set_path(const char *path);
/* One more file that every save of the settings also writes, so all of them
 * keep the same settings: a standalone game's game profiles (Pokemon Black's,
 * White's, Black 2's and White 2's, engine/boot/), whose player has one set of
 * settings whichever game is played.  Its folder is not made here.  NULL: none
 * from here on. */
void eidos_settings_share_with(const char *path);

/* Defaults, then the file.  0 loaded, 1 no file (defaults), -1 unreadable
 * (defaults; the file is left alone).  Resets the committed state too. */
int  eidos_settings_load(void);

/* One command-line argument.  Returns 0 when it is not a settings option,
 * 1 when consumed (*i advanced past a value), -1 for a bad value (reported):
 *   --windowed --fullscreen --borderless  --resolution N|fit   (the old
 *   --scale and --scaling are gone)
 *   --layout vertical|horizontal|one  --swap-screens  --gap N  --volume N     */
int  eidos_settings_parse_arg(int argc, char **argv, int *i);

/* The multiple N the renderer should produce this frame: the Resolution
 * option, or for "fit" the smallest N covering the destination rectangle of
 * each screen in the attached platform's window, clamped to the maximum
 * (1 with no platform).  Present the frame with eidos_platform_present_n. */
int  eidos_settings_internal_scale(void);
int  eidos_settings_touch(int *x, int *y);   /* the stylus, 0 without a window */

/* Window size, mode, layout and tables for eidos_platform_init. */
void eidos_settings_fill_config(EidosPlatformConfig *cfg);

/* Bind the model to a platform and apply all of it.  The pointer must stay
 * valid until eidos_settings_detach (eidos_platform_quit also detaches). */
void eidos_settings_attach(EidosPlatform *p);
void eidos_settings_detach(void);

/* Used by the platform layer for Alt+Enter: toggles windowed/borderless in
 * the model, commits, and returns 1; 0 when `p` is not the attached one. */
int  eidos_settings_on_toggle(EidosPlatform *p);
void eidos_settings_on_quit(EidosPlatform *p);
/* Platform to settings: the windowed size changed (remembered, not dirty). */
void eidos_settings_on_resize(EidosPlatform *p, int w, int h);
/* Platform to settings: the window was maximized (1) or restored (0). */
void eidos_settings_on_maximize(EidosPlatform *p, int maximized);
/* Platform to settings, once per pump: writes a remembered size or
 * maximized state once the window has been still for a moment, so that it
 * survives a run that does not end through the window's close. */
void eidos_settings_idle(EidosPlatform *p, u32 now_ms);

/* Atomically replace `to` with `from` (plat_replace.c). */
int  eidos_replace_file(const char *from, const char *to);

/*
 * Whether the one-screen interface runs: the interface marks every frame it
 * runs (eidos_ui_mark_active), and game-side patches that exist for that
 * layout only ask eidos_ui_active, so the two-screen layout stays the game
 * as it is.  It lives here, in a file the overlay link scans, so a patch
 * can call it.
 */
void eidos_ui_mark_active(void);
int  eidos_ui_active(void);

#ifdef __cplusplus
}
#endif

#endif /* EIDOS_ENGINE_SETTINGS_H */
